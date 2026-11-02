// Ver js_hook_collector.h (#0009).
#include "third_party/blink/renderer/bindings/core/v8/js_hook_collector.h"

#include <tuple>
#include <utility>

#include "base/command_line.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/strings/pattern.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "components/hacker_js_hook/common/js_hook_switches.h"
#include "components/hacker_js_hook/renderer/js_hook_encoder.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/public/platform/task_type.h"
#include "base/location.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"
#include "third_party/blink/renderer/platform/wtf/functional.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-debug.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-hackerbrowser.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-script.h"

namespace blink {

namespace {

// Config lida uma vez da linha de comando (empurrada pelo browser conforme as
// prefs de chrome://settings/hook).
bool g_config_loaded = false;
bool g_export_keys = false;
std::vector<std::string>* g_allow = nullptr;
std::vector<std::string>* g_exclude = nullptr;  // exclusion-list (#0009)
std::vector<std::string>* g_exclude_scripts = nullptr;  // por script_url (#0009)
bool g_native_hooks = false;  // hook de funções nativas (shim JS) (#0009)
// Profundidade do stacktrace: >0 captura N frames; 0 desliga. Default 5.
int g_stack_depth = 5;

// Nome de recurso sintético do shim nativo: usamos p/ pular os frames do shim
// ao achar o script_url do CHAMADOR real da página.
constexpr char kNativeShimResource[] = "hacker-browser://native-shim";

void LoadConfig() {
  if (g_config_loaded) {
    return;
  }
  g_config_loaded = true;
  const base::CommandLine* cl = base::CommandLine::ForCurrentProcess();
  g_export_keys = cl->HasSwitch(hacker_js_hook::switches::kJsHookExportKeys);
  g_allow = new std::vector<std::string>();
  std::string patterns =
      cl->GetSwitchValueASCII(hacker_js_hook::switches::kJsHookAllow);
  for (const auto& p : base::SplitString(patterns, ",", base::TRIM_WHITESPACE,
                                         base::SPLIT_WANT_NONEMPTY)) {
    g_allow->push_back(p);
  }
  g_exclude = new std::vector<std::string>();
  std::string excl =
      cl->GetSwitchValueASCII(hacker_js_hook::switches::kJsHookExclude);
  for (const auto& p : base::SplitString(excl, ",", base::TRIM_WHITESPACE,
                                         base::SPLIT_WANT_NONEMPTY)) {
    g_exclude->push_back(p);
  }
  g_exclude_scripts = new std::vector<std::string>();
  std::string excl_scripts =
      cl->GetSwitchValueASCII(hacker_js_hook::switches::kJsHookExcludeScripts);
  for (const auto& p : base::SplitString(excl_scripts, ",",
                                         base::TRIM_WHITESPACE,
                                         base::SPLIT_WANT_NONEMPTY)) {
    g_exclude_scripts->push_back(p);
  }
  g_native_hooks = cl->HasSwitch(hacker_js_hook::switches::kJsHookNative);
  // Stacktrace: valor da flag = profundidade (0 desliga). Ausente => default 5.
  if (cl->HasSwitch(hacker_js_hook::switches::kJsHookStackDepth)) {
    int depth = 0;
    if (base::StringToInt(
            cl->GetSwitchValueASCII(
                hacker_js_hook::switches::kJsHookStackDepth),
            &depth)) {
      g_stack_depth = depth < 0 ? 0 : (depth > 64 ? 64 : depth);
    }
  }
}

// true => a chamada veio de um script cuja URL casa a exclusion-list de
// scripts. Barato e sem estado: descarta ANTES de codificar os argumentos.
bool ScriptExcluded(const std::string& script_url) {
  LoadConfig();
  if (g_exclude_scripts->empty() || script_url.empty()) {
    return false;
  }
  for (const std::string& pat : *g_exclude_scripts) {
    if (base::MatchPattern(script_url, pat)) {
      return true;
    }
  }
  return false;
}

bool HostAllowed(const std::string& host) {
  LoadConfig();
  if (g_allow->empty() || host.empty()) {
    return false;  // sem allowlist => não instrumenta nada (seguro).
  }
  for (const std::string& pat : *g_allow) {
    if (base::MatchPattern(host, pat)) {
      return true;
    }
  }
  return false;
}

std::string Utf8(v8::Isolate* isolate, v8::Local<v8::Value> v) {
  if (v.IsEmpty() || !v->IsString()) {
    return std::string();
  }
  v8::String::Utf8Value value(isolate, v);
  return *value ? std::string(*value, value.length()) : std::string();
}

// Teto absoluto de frames que o V8 captura por chamada (limita custo/tamanho);
// a profundidade efetiva vem da config (g_stack_depth).
constexpr int kStackMaxFrames = 64;

// Serializa uma v8::StackTrace no formato "função@url:linha:coluna", um frame
// por linha (estilo do stack de console do SpiderMonkey/Firefox), limitado a
// `max_frames` frames de SAÍDA. Frames do shim nativo (#0009) são pulados
// quando skip_shim=true, pra stack refletir só o código da página (quem
// realmente chamou a função). Não executa JS.
std::string FormatStackTrace(v8::Isolate* isolate,
                             v8::Local<v8::StackTrace> trace,
                             bool skip_shim,
                             int max_frames) {
  if (trace.IsEmpty() || max_frames <= 0) {
    return std::string();
  }
  std::string out;
  int emitted = 0;
  const int n = trace->GetFrameCount();
  for (int i = 0; i < n && emitted < max_frames; ++i) {
    v8::Local<v8::StackFrame> frame = trace->GetFrame(isolate, i);
    if (frame.IsEmpty()) {
      continue;
    }
    std::string url = Utf8(isolate, frame->GetScriptNameOrSourceURL());
    if (skip_shim && url == kNativeShimResource) {
      continue;  // frames internos do shim não interessam
    }
    const std::string fn = Utf8(isolate, frame->GetFunctionName());
    if (!out.empty()) {
      out += '\n';
    }
    out += fn.empty() ? "<anonymous>" : fn;
    out += '@';
    out += url;
    out += ':';
    out += base::NumberToString(frame->GetLineNumber());
    out += ':';
    out += base::NumberToString(frame->GetColumn());
    ++emitted;
  }
  return out;
}

// Nome da classe (constructor) de um objeto JS. Vazio p/ não-objetos
// (primitivos, null, undefined). É o que a exclusion-list casa (HTMLMetaElement,
// CSSStyleDeclaration, ...).
std::string ClassNameOf(v8::Isolate* isolate, v8::Local<v8::Value> v) {
  if (v.IsEmpty() || !v->IsObject()) {
    return std::string();
  }
  return Utf8(isolate, v.As<v8::Object>()->GetConstructorName());
}

bool NameExcluded(const std::string& name) {
  if (name.empty()) {
    return false;
  }
  for (const std::string& pat : *g_exclude) {
    if (base::MatchPattern(name, pat)) {
      return true;
    }
  }
  return false;
}

// true => descarta a chamada (não grava). Casa a exclusion-list contra o nome
// da função e contra a classe (ctor) do receiver + argumentos (entrada) ou do
// valor de retorno (saída). Como o ruído de DOM/render opera SOBRE ou RETORNA
// objetos DOM, isso pega as duas metades (entrada e retorno) sem estado.
bool ShouldExclude(v8::Isolate* isolate,
                   bool is_return,
                   const std::string& function_name,
                   v8::Local<v8::Value> value,
                   v8::Local<v8::Value>* argv,
                   int argc) {
  LoadConfig();
  if (g_exclude->empty()) {
    return false;
  }
  if (NameExcluded(function_name)) {
    return true;
  }
  if (NameExcluded(ClassNameOf(isolate, value))) {
    return true;
  }
  if (!is_return && argv && argc > 0) {
    // SAFETY: o V8 passa argv com `argc` elementos válidos.
    auto args = UNSAFE_BUFFERS(base::span(argv, static_cast<size_t>(argc)));
    for (const v8::Local<v8::Value>& a : args) {
      if (NameExcluded(ClassNameOf(isolate, a))) {
        return true;
      }
    }
  }
  return false;
}

void TraceCallback(v8::Isolate* isolate,
                   bool is_return,
                   v8::Local<v8::Value> value,
                   v8::Local<v8::Value>* argv,
                   int argc) {
  // Guarda de teardown (#0009). O encoder roda getters JS (volta ao JS); fazer
  // isso num isolate/contexto em término ou já destruído é use-after-free e
  // derruba o renderer com STATUS_ACCESS_VIOLATION. É a corrida que mata páginas
  // que navegam/redirecionam (ex.: telas de login) com crypto/rede async em voo:
  // a operação async resolve e re-dispara o hook sobre um contexto que está
  // sendo desmontado. Abortar cedo é sempre seguro (só deixamos de gravar uma
  // chamada no fim da vida do contexto).
  if (isolate->IsExecutionTerminating()) {
    return;
  }
  v8::HandleScope scope(isolate);
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  if (context.IsEmpty()) {
    return;
  }
  ExecutionContext* ec = ExecutionContext::From(context);
  if (!ec || ec->IsContextDestroyed()) {
    return;
  }
  const SecurityOrigin* origin = ec->GetSecurityOrigin();
  if (!origin || !HostAllowed(origin->Host().Utf8())) {
    return;
  }
  JsHookCollector::From(*ec)->Record(is_return, isolate, value, argv, argc);
}

// ----- Hook de funções NATIVAS (shim JS + binding) (#0009) -----------------

// Guarda de reentrância do binding nativo (o encoder não roda JS — tem
// DisallowJavascriptExecutionScope — mas mantemos por segurança).
thread_local bool g_hb_in_native = false;

// Shim injetado no mundo principal ANTES dos scripts da página: envolve as
// funções nativas e reporta args+retorno via __hbNative (que some logo após
// ser capturado). Erros são sempre engolidos (nunca quebra a página).
constexpr char kNativeShim[] = R"JS(
(function(){
  'use strict';
  var N = globalThis.__hbNative;
  var EXP = !!globalThis.__hbExp;   // export_keys: libera tabela keys + material
  try { delete globalThis.__hbNative; } catch(e){}
  try { delete globalThis.__hbExp; } catch(e){}
  if (typeof N !== 'function' || globalThis.__hbN_) return;
  try { Object.defineProperty(globalThis, '__hbN_', {value: 1}); }
  catch(e){ try { globalThis.__hbN_ = 1; } catch(e2){} }
  // Um ÚNICO report por chamada: N(nome, argsArray, retArray). retArray tem 0
  // elementos (sem retorno/erro) ou 1 (o valor de retorno; p/ async, o resolvido).
  function rep(name, args, ret){ try { N(name, args, ret); } catch(e){} }

  // originais (p/ o próprio shim não se auto-capturar)
  var oBtoa = globalThis.btoa;
  var oStringify = (globalThis.JSON && JSON.stringify) || null;
  function b64(buf){
    try {
      var b;
      if (buf instanceof ArrayBuffer) b = new Uint8Array(buf);
      else if (buf && buf.buffer instanceof ArrayBuffer)
        b = new Uint8Array(buf.buffer, buf.byteOffset||0, buf.byteLength);
      else return null;
      var s='', CH=0x8000;
      for (var i=0;i<b.length;i+=CH)
        s += String.fromCharCode.apply(null, b.subarray(i, i+CH));
      return oBtoa(s);
    } catch(e){ return null; }
  }
  function utf8(buf){
    try {
      var b;
      if (buf instanceof ArrayBuffer) b = new Uint8Array(buf);
      else if (buf && buf.buffer instanceof ArrayBuffer)
        b = new Uint8Array(buf.buffer, buf.byteOffset||0, buf.byteLength);
      else return null;
      var t = new TextDecoder('utf-8', {fatal:true}).decode(b);
      if (/[\u0000-\u0008\u000B\u000C\u000E-\u001F]/.test(t)) return null;
      return t;
    } catch(e){ return null; }
  }
  function send(marker, obj){
    try { if (oStringify) rep(marker, [oStringify(obj)], []); } catch(e){}
  }

  // ---- rastreio de chaves: id por CryptoKey (= id_handshake) ----------------
  var CK = globalThis.CryptoKey;
  var keyMap = (typeof WeakMap!=='undefined') ? new WeakMap() : null;
  var keySeq = 0;
  var oExportKey = (globalThis.crypto && crypto.subtle && crypto.subtle.exportKey)
                   ? crypto.subtle.exportKey.bind(crypto.subtle) : null;
  function keyClass(n){
    if(!n) return null;
    if(n.indexOf('RSA')===0) return 'RSA';
    if(n.indexOf('AES')===0) return 'AES';
    if(n==='ECDSA'||n==='ECDH'||n.indexOf('EC')===0) return 'EC';
    if(n.indexOf('HMAC')===0) return 'HMAC';
    if(n.indexOf('Ed')===0||n.indexOf('X25519')===0||n.indexOf('X448')===0) return 'EdDSA';
    if(n.indexOf('PBKDF')===0||n.indexOf('HKDF')===0) return 'KDF';
    return n;
  }
  function keyMeta(id, k){
    var alg = k.algorithm || {};
    var h = alg.hash ? (alg.hash.name || alg.hash) : null;
    return { id:id, key_type:k.type||null, algorithm:alg.name||null,
      key_class:keyClass(alg.name),
      has_private_key:(k.type==='private'||k.type==='secret')?1:0,
      extractable:k.extractable?1:0, usages:(k.usages||[]).join(','),
      key_size:alg.modulusLength||alg.length||null, curve:alg.namedCurve||null,
      hash:h };
  }
  function regKey(k, rawMaterial){
    if (!CK || !(k instanceof CK)) return 0;
    var id = keyMap ? keyMap.get(k) : 0;
    if (id) return id;
    id = ++keySeq;
    if (keyMap) { try { keyMap.set(k, id); } catch(e){} }
    if (EXP) {
      var meta = keyMeta(id, k);
      if (rawMaterial != null) {
        if (typeof rawMaterial === 'string') meta.raw_b64 = null, meta.jwk = rawMaterial;
        else if (rawMaterial && rawMaterial.kty) { try { meta.jwk = oStringify(rawMaterial); } catch(e){} }
        else meta.raw_b64 = b64(rawMaterial);
        send('__hbkey__', meta);
      } else if (k.extractable && oExportKey) {
        var fmt = (k.type==='public'||k.type==='private') ? 'jwk' : 'raw';
        try {
          oExportKey(fmt, k).then(function(ex){
            if (fmt==='jwk') { try { meta.jwk = oStringify(ex); } catch(e){} }
            else meta.raw_b64 = b64(ex);
            send('__hbkey__', meta);
          }, function(){ send('__hbkey__', meta); });
        } catch(e){ send('__hbkey__', meta); }
      } else {
        send('__hbkey__', meta);
      }
    }
    return id;
  }

  // ---- heurística PEM: chaves de libs JS (JSEncrypt/forge) sem WebCrypto -----
  // Muitos apps cifram com RSA em JS puro (lib bundlada/minificada) usando uma
  // chave em PEM. O material da chave passa, visível, pelo atob (decode do PEM)
  // e/ou pelo setPublicKey da lib. Aqui registramos essa chave na tabela keys.
  var pemMap = (typeof Map!=='undefined') ? new Map() : null;
  function pemBody(s){
    try {
      return s.replace(/-----BEGIN[^-]*-----/,'').replace(/-----END[^-]*-----/,'')
              .replace(/[\r\n\t ]/g,'');
    } catch(e){ return null; }
  }
  // classe a partir do OID no DER (base64): rsaEncryption / id-ecPublicKey.
  function classFromB64(b){
    if(!b) return null;
    if(b.indexOf('GCSqGSIb3DQEBAQ')>=0) return 'RSA';      // 1.2.840.113549.1.1.1
    if(b.indexOf('BgcqhkjOPQ')>=0 || b.indexOf('BggqhkjOPQ')>=0) return 'EC'; // ecPublicKey
    return null;
  }
  function pemInfo(s){
    var m = /-----BEGIN ([A-Z0-9 ]+?)-----/.exec(s);
    if(!m) return null;
    var kind = m[1];
    var type = /PRIVATE/.test(kind) ? 'private'
             : (/PUBLIC/.test(kind) ? 'public'
             : (/CERTIFICATE/.test(kind) ? 'certificate' : null));
    var cls = /RSA/.test(kind) ? 'RSA'
            : (/\bEC\b/.test(kind) ? 'EC'
            : (/CERTIFICATE/.test(kind) ? 'X509' : null));
    return { kind:kind, key_type:type, key_class:cls };
  }
  // registra uma chave em PEM; retorna id estável (dedup por conteúdo do PEM).
  function regPEM(pem, roleHint){
    try {
      if (typeof pem!=='string' || pem.indexOf('-----BEGIN')<0) return 0;
      var id = pemMap ? pemMap.get(pem) : 0;
      if (id) return id;
      var info = pemInfo(pem); if(!info) return 0;
      id = ++keySeq;
      if (pemMap) { try { pemMap.set(pem, id); } catch(e){} }
      if (EXP) {
        var body = pemBody(pem);
        var cls = info.key_class || classFromB64(body);
        send('__hbkey__', {
          id:id, key_type:(info.key_type||roleHint||null), key_class:cls,
          algorithm:cls, has_private_key:(info.key_type==='private')?1:0,
          extractable:1, usages:null, key_size:null, curve:null, hash:null,
          jwk:null, raw_b64:body
        });
      }
      return id;
    } catch(e){ return 0; }
  }

  // ---- tabela crypto: uma linha por operação --------------------------------
  function algName(a){ return (typeof a==='string') ? a : (a && a.name) || null; }
  function algIv(a){ if(!a||typeof a==='string') return null; var v=a.iv||a.counter||a.nonce; return v?b64(v):null; }
  function algHash(a){ var h=a&&a.hash; return h?(h.name||h):null; }
  var OPS = {
    encrypt:{flow:'enc',  key:1, data:2, alg:0, out:'cipher'},
    decrypt:{flow:'dec',  key:1, data:2, alg:0, out:'clear'},
    sign:   {flow:'sign', key:1, data:2, alg:0, out:'cipher'},
    verify: {flow:'verify',key:1, data:3, alg:0, out:'bool'},
    digest: {flow:'digest',key:-1,data:1, alg:0, out:'cipher'},
    deriveBits:{flow:'derive',key:1,data:-1,alg:0, out:'cipher'},
    wrapKey:{flow:'wrap', key:2, data:-1, alg:3, out:'cipher'},
    unwrapKey:{flow:'unwrap',key:2,data:1, alg:3, out:'cipher', retKey:true}
  };
  function cryptoReport(method, args, ret){
    try {
      var spec = OPS[method]; if (!spec) return;
      var alg = args[spec.alg];
      var kid = (spec.key>=0) ? regKey(args[spec.key]) : 0;
      if (spec.retKey && ret) regKey(ret);
      var inBuf = (spec.data>=0) ? args[spec.data] : null;
      var clearBuf=null, cipherBuf=null;
      if (spec.out==='clear') { cipherBuf=inBuf; clearBuf=ret; }
      else if (spec.out==='bool') { clearBuf=inBuf; }
      else { clearBuf=inBuf; cipherBuf=ret; }
      send('__hbcrypto__', {
        id_handshake: kid||0, algorithm: algName(alg)||method,
        init_key: kid?('key#'+kid):'none', iv: algIv(alg), hashcode: algHash(alg),
        flow: spec.flow, key: null,
        clear_text: (clearBuf!=null)?utf8(clearBuf):null,
        clear_text_b64: (clearBuf!=null)?b64(clearBuf):null,
        cipher_data: (cipherBuf!=null)?b64(cipherBuf):(spec.out==='bool'&&ret!=null?String(ret):null)
      });
    } catch(e){}
  }

  function wrap(obj, name, label){
    try {
      var orig = obj[name];
      if (typeof orig !== 'function') return;
      var lab = label || name;
      function w(){
        var a = []; for (var i=0;i<arguments.length;i++) a.push(arguments[i]);
        var r, ex, threw=false;
        try { r = orig.apply(this, arguments); }
        catch(e){ threw=true; ex=e; }
        try {
          if (threw) { rep(lab, a, []); }
          else if (r && typeof r.then === 'function') {
            r.then(function(v){ rep(lab, a, [v]); }, function(){ rep(lab, a, []); });
          } else { rep(lab, a, [r]); }
        } catch(e){}
        if (threw) throw ex;
        return r;
      }
      try { Object.defineProperty(w, 'name',
            {value: orig.name, configurable: true}); } catch(e){}
      try { w.toString = function(){ return orig.toString(); }; } catch(e){}
      obj[name] = w;
    } catch(e){}
  }
  // crypto.subtle.*: registra chaves (generate/import/derive) e reporta ops
  function onCrypto(method, args, ret){
    try {
      if (method==='generateKey') {
        if (ret){ if (ret.privateKey||ret.publicKey){ regKey(ret.privateKey); regKey(ret.publicKey);} else regKey(ret); }
        return;
      }
      if (method==='importKey') { if (ret) regKey(ret, args[1]); return; }
      if (method==='deriveKey') { if (ret) regKey(ret); return; }
      if (method==='exportKey') { return; }
      cryptoReport(method, args, ret);
    } catch(e){}
  }
  function wrapCrypto(subtle, method){
    try {
      var orig = subtle[method];
      if (typeof orig !== 'function') return;
      function w(){
        var a = []; for (var i=0;i<arguments.length;i++) a.push(arguments[i]);
        var r = orig.apply(this, arguments);
        try {
          if (r && typeof r.then === 'function') {
            r.then(function(v){ onCrypto(method, a, v); }, function(){ onCrypto(method, a, null); });
          } else { onCrypto(method, a, r); }
        } catch(e){}
        return r;
      }
      try { w.toString = function(){ return orig.toString(); }; } catch(e){}
      subtle[method] = w;
    } catch(e){}
  }

  wrap(globalThis, 'fetch');
  wrap(globalThis, 'btoa'); wrap(globalThis, 'atob');
  try { if (globalThis.JSON) wrap(JSON, 'stringify', 'JSON.stringify'); } catch(e){}
  try {
    var c = globalThis.crypto;
    if (c) {
      wrap(c, 'getRandomValues', 'crypto.getRandomValues');
      if (c.subtle) {
        var ms = ['encrypt','decrypt','sign','verify','digest','generateKey',
                  'deriveKey','deriveBits','importKey','exportKey','wrapKey',
                  'unwrapKey'];
        for (var j=0;j<ms.length;j++) wrapCrypto(c.subtle, ms[j]);
      }
    }
  } catch(e){}
  try {
    var X = globalThis.XMLHttpRequest;
    if (X && X.prototype) {
      wrap(X.prototype, 'open', 'XHR.open');
      wrap(X.prototype, 'send', 'XHR.send');
      wrap(X.prototype, 'setRequestHeader', 'XHR.setRequestHeader');
    }
  } catch(e){}

  // Scan de PEM no retorno do atob: captura a chave (ex.: JSEncrypt/forge que
  // decodificam o PEM via atob) mesmo quando a lib é bundlada/minificada e não
  // expõe global. O atob já é reportado pelo wrap acima; aqui só escaneamos.
  try {
    var aw = globalThis.atob;
    if (typeof aw === 'function') {
      var scan = function(x){
        var r = aw.apply(this, arguments);
        try { if (typeof r==='string' && r.indexOf('-----BEGIN')>=0) regPEM(r, null); }
        catch(e){}
        return r;
      };
      try { scan.toString = function(){ return aw.toString(); }; } catch(e){}
      globalThis.atob = scan;
    }
  } catch(e){}

  // ---- libs JS de cripto (quando expõem global) -----------------------------
  // emite uma linha na tabela crypto p/ uma operação de lib JS (RSA etc.).
  function emitCrypto(kid, algorithm, flow, clear, cipher){
    try {
      send('__hbcrypto__', {
        id_handshake: kid||0, algorithm: algorithm||'RSA',
        init_key: kid?('key#'+kid):'none', iv:null, hashcode:null,
        flow: flow, key:null,
        clear_text: (typeof clear==='string')?clear:null, clear_text_b64:null,
        cipher_data: (typeof cipher==='string')?cipher:null
      });
    } catch(e){}
  }
  // JSEncrypt: setPublicKey/setPrivateKey(pem) -> chave; encrypt/decrypt/sign/
  // verify(data) -> operação (encrypt/sign retornam base64; decrypt retorna texto).
  function hookJSEncrypt(J){
    try {
      if (typeof J!=='function' || !J.prototype) return;
      var P = J.prototype;
      var jseKey = (typeof WeakMap!=='undefined') ? new WeakMap() : null;
      function patchSet(name, role){
        var o = P[name]; if (typeof o!=='function') return;
        P[name] = function(pem){
          try { var id = regPEM(pem, role); if (jseKey && id) jseKey.set(this, id); }
          catch(e){}
          return o.apply(this, arguments);
        };
      }
      patchSet('setPublicKey','public'); patchSet('setPublicKeyB64','public');
      patchSet('setPrivateKey','private'); patchSet('setPrivateKeyB64','private');
      patchSet('setKey', null);
      function patchOp(name, flow){
        var o = P[name]; if (typeof o!=='function') return;
        P[name] = function(data){
          var r = o.apply(this, arguments);
          try {
            var kid = (jseKey && jseKey.get(this)) || 0;
            if (flow==='dec') emitCrypto(kid,'RSA','dec', r, data);
            else if (flow==='verify') emitCrypto(kid,'RSA','verify', data,
                        (r!=null?String(r):null));
            else emitCrypto(kid,'RSA',flow, data, r);  // enc|sign
          } catch(e){}
          return r;
        };
      }
      patchOp('encrypt','enc'); patchOp('decrypt','dec');
      patchOp('sign','sign'); patchOp('verify','verify');
    } catch(e){}
  }
  // forge: registra chaves lidas de PEM (pki.*FromPem). A cifra do forge é feita
  // por objetos cipher dinâmicos (sem ponto estável), então só a chave aqui.
  function hookForge(f){
    try {
      var pki = f && f.pki; if (!pki) return;
      ['publicKeyFromPem','certificateFromPem'].forEach(function(m){
        var o = pki[m]; if (typeof o==='function')
          pki[m] = function(pem){ try{ regPEM(pem,'public'); }catch(e){} return o.apply(this, arguments); };
      });
      ['privateKeyFromPem','decryptRsaPrivateKey'].forEach(function(m){
        var o = pki[m]; if (typeof o==='function')
          pki[m] = function(pem){ try{ regPEM(pem,'private'); }catch(e){} return o.apply(this, arguments); };
      });
    } catch(e){}
  }
  // ---- TweetNaCl (nacl.*): captura material p/ remontar a cadeia -----------
  // Registra uma chave NaCl (secret 32B box / 64B sign) na tabela keys. Dedup
  // por conteúdo. Material só com Export Key material (EXP). Retorna id estável.
  var naclKeyMap = (typeof Map!=='undefined') ? new Map() : null;
  function naclRegKey(secret, pub, cls, usages){
    try {
      var sb = b64(secret); if (!sb) return 0;
      var id = naclKeyMap ? naclKeyMap.get(sb) : 0;
      if (id) return id;
      id = ++keySeq;
      if (naclKeyMap) { try { naclKeyMap.set(sb, id); } catch(e){} }
      if (EXP) {
        var slen = (secret && (secret.length||secret.byteLength)) || 0;
        var pb = pub ? b64(pub) : null;
        send('__hbkey__', {
          id:id, key_type:'secret', key_class:cls||'X25519',
          algorithm:(cls==='Ed25519'?'Ed25519':'X25519'),
          has_private_key:1, extractable:1, usages:usages||null,
          key_size:slen*8, curve:(cls==='Ed25519'?'ed25519':'curve25519'),
          hash:null,
          // guarda a pública no jwk (JSON) p/ correlação; raw_b64 = secret.
          jwk: pb ? ('{"nacl_public_b64":"'+pb+'"}') : null,
          raw_b64: sb
        });
      }
      return id;
    } catch(e){ return 0; }
  }
  function naclEmit(kid, alg, flow, clear, clearB64, cipher, nonce, peerPub){
    try {
      send('__hbcrypto__', {
        id_handshake: kid||0, algorithm: alg,
        init_key: kid?('key#'+kid):'none',
        iv: nonce||null, hashcode:null, flow: flow,
        key: peerPub||null,
        clear_text: clear||null, clear_text_b64: clearB64||null,
        cipher_data: cipher||null
      });
    } catch(e){}
  }
  function naclKP(ret, cls){               // registra um keyPair {publicKey,secretKey}
    try { if (ret && ret.secretKey) naclRegKey(ret.secretKey, ret.publicKey, cls,
              (cls==='Ed25519'?'sign':'box')); } catch(e){}
    return ret;
  }
  // instrumenta um objeto nacl (global UMD ou descoberto no bundle).
  var naclHooked = (typeof WeakSet!=='undefined') ? new WeakSet() : null;
  function hookNacl(nacl){
    try {
      if (!nacl || typeof nacl!=='object') return;
      if (naclHooked){ if (naclHooked.has(nacl)) return; try{ naclHooked.add(nacl);}catch(e){} }
      // --- nacl.sign (FOCO: captura a signing secret key Ed25519) ---
      if (typeof nacl.sign==='function'){
        var oSign = nacl.sign;
        function signWrap(detached){
          return function(msg, sk){
            var r = (detached?oSign.detached:oSign).apply(this, arguments);
            try {
              var kid = naclRegKey(sk, null, 'Ed25519', 'sign');
              var sig = detached ? r : (r && r.subarray ? r.subarray(0, 64) : r);
              naclEmit(kid, 'Ed25519', 'sign',
                       utf8(msg), b64(msg), b64(sig), null, null);
            } catch(e){}
            return r;
          };
        }
        var newSign = signWrap(false);
        // preserva sub-API (detached, keyPair, ...)
        for (var kk in oSign){ try { newSign[kk]=oSign[kk]; } catch(e){} }
        if (typeof oSign.detached==='function') newSign.detached = signWrap(true);
        if (oSign.detached && typeof oSign.detached.verify==='function')
          newSign.detached.verify = oSign.detached.verify;
        if (oSign.keyPair){
          var oKP = oSign.keyPair;
          newSign.keyPair = function(){ return naclKP(oKP.apply(this, arguments),'Ed25519'); };
          for (var k2 in oKP){ try{ newSign.keyPair[k2]=oKP[k2]; }catch(e){} }
          if (typeof oKP.fromSeed==='function')
            newSign.keyPair.fromSeed = function(s){ return naclKP(oKP.fromSeed.apply(this,arguments),'Ed25519'); };
          if (typeof oKP.fromSecretKey==='function')
            newSign.keyPair.fromSecretKey = function(s){ return naclKP(oKP.fromSecretKey.apply(this,arguments),'Ed25519'); };
        }
        try { nacl.sign = newSign; } catch(e){}
      }
      // --- nacl.box ---
      if (typeof nacl.box==='function'){
        var oBox = nacl.box;
        var newBox = function(msg, nonce, theirPub, mySecret){
          var r = oBox.apply(this, arguments);
          try {
            var kid = naclRegKey(mySecret, null, 'X25519', 'box');
            naclEmit(kid, 'NaCl-box', 'enc', utf8(msg), b64(msg),
                     b64(r), b64(nonce), b64(theirPub));
          } catch(e){}
          return r;
        };
        for (var k3 in oBox){ try{ newBox[k3]=oBox[k3]; }catch(e){} }
        if (typeof oBox.open==='function'){
          var oOpen=oBox.open;
          newBox.open = function(box, nonce, theirPub, mySecret){
            var r = oOpen.apply(this, arguments);
            try {
              var kid = naclRegKey(mySecret, null, 'X25519', 'box');
              naclEmit(kid, 'NaCl-box', 'dec', utf8(r), b64(r),
                       b64(box), b64(nonce), b64(theirPub));
            } catch(e){}
            return r;
          };
          for (var k4 in oOpen){ try{ newBox.open[k4]=oOpen[k4]; }catch(e){} }
        }
        if (typeof oBox.before==='function')
          newBox.before = function(theirPub, mySecret){
            var r=oBox.before.apply(this,arguments);
            try { naclRegKey(r, null, 'X25519-shared', 'box'); } catch(e){}
            return r;
          };
        if (oBox.keyPair){
          var oBKP=oBox.keyPair;
          newBox.keyPair=function(){ return naclKP(oBKP.apply(this,arguments),'X25519'); };
          for (var k5 in oBKP){ try{ newBox.keyPair[k5]=oBKP[k5]; }catch(e){} }
          if (typeof oBKP.fromSecretKey==='function')
            newBox.keyPair.fromSecretKey=function(s){ return naclKP(oBKP.fromSecretKey.apply(this,arguments),'X25519'); };
        }
        try { nacl.box = newBox; } catch(e){}
      }
      // --- nacl.secretbox ---
      if (typeof nacl.secretbox==='function'){
        var oSb=nacl.secretbox;
        var newSb=function(msg, nonce, key){
          var r=oSb.apply(this,arguments);
          try { var kid=naclRegKey(key,null,'XSalsa20','secretbox');
            naclEmit(kid,'NaCl-secretbox','enc',utf8(msg),b64(msg),b64(r),b64(nonce),null);
          } catch(e){}
          return r;
        };
        for (var k6 in oSb){ try{ newSb[k6]=oSb[k6]; }catch(e){} }
        if (typeof oSb.open==='function'){
          var oSbO=oSb.open;
          newSb.open=function(box, nonce, key){
            var r=oSbO.apply(this,arguments);
            try { var kid=naclRegKey(key,null,'XSalsa20','secretbox');
              naclEmit(kid,'NaCl-secretbox','dec',utf8(r),b64(r),b64(box),b64(nonce),null);
            } catch(e){}
            return r;
          };
          for (var k7 in oSbO){ try{ newSb.open[k7]=oSbO[k7]; }catch(e){} }
        }
        try { nacl.secretbox=newSb; } catch(e){}
      }
    } catch(e){}
  }
  // descobre um nacl bundlado (sem global): procura por objeto com a forma
  // {sign,box,secretbox} em globalThis e nos módulos webpack (SPA/Angular).
  function naclShape(o){ return o && typeof o==='object'
      && typeof o.sign==='function' && typeof o.box==='function'
      && typeof o.secretbox==='function'; }
  function findBundledNacl(){
    try {
      // 1) varredura rasa de globalThis
      var names = Object.getOwnPropertyNames(globalThis);
      for (var i=0;i<names.length;i++){
        try { var v = globalThis[names[i]]; if (naclShape(v)) { hookNacl(v); } } catch(e){}
      }
      // 2) módulos webpack (window.webpackChunk*): injeta um módulo p/ obter o require
      for (var j=0;j<names.length;j++){
        var nm = names[j];
        if (nm.indexOf('webpackChunk')!==0) continue;
        try {
          var chunk = globalThis[nm];
          chunk.push([['hbnacl_'+Math.random().toString(36).slice(2)], {}, function(req){
            try {
              var cache = req && req.c; if (!cache) return;
              for (var id in cache){
                try { var ex = cache[id] && cache[id].exports;
                  if (naclShape(ex)) hookNacl(ex);
                  else if (ex && naclShape(ex.default)) hookNacl(ex.default);
                } catch(e){}
              }
            } catch(e){}
          }]);
        } catch(e){}
      }
    } catch(e){}
  }

  // observa a 1ª atribuição de um global (lib UMD carregada depois do shim).
  function watchGlobal(name, cb){
    try {
      if (globalThis[name]) { cb(globalThis[name]); return; }
      var cur;
      Object.defineProperty(globalThis, name, {
        configurable:true,
        get:function(){ return cur; },
        set:function(v){
          cur = v;
          try { cb(v); } catch(e){}
          try { Object.defineProperty(globalThis, name,
                  {value:v, writable:true, configurable:true}); } catch(e){}
        }
      });
    } catch(e){}
  }
  watchGlobal('JSEncrypt', hookJSEncrypt);
  watchGlobal('forge', hookForge);
  watchGlobal('nacl', hookNacl);
  // nacl costuma estar bundlado (sem global): varre window + módulos webpack
  // algumas vezes, pois os chunks da SPA carregam após o shim.
  try {
    findBundledNacl();
    if (typeof setTimeout==='function')
      [300,1000,3000,8000,15000].forEach(function(d){
        try { setTimeout(findBundledNacl, d); } catch(e){} });
  } catch(e){}
})();
)JS";

// Binding __hbNative(name:string, args:Array, ret:Array) -> grava UM registro.
// `ret` tem 0 elementos (sem retorno/erro) ou 1 (o valor de retorno).
void HbNativeCallback(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Isolate* isolate = info.GetIsolate();
  if (isolate->IsExecutionTerminating() || g_hb_in_native) {
    return;
  }
  if (info.Length() < 3 || !info[0]->IsString()) {
    return;
  }
  v8::HandleScope scope(isolate);
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  if (context.IsEmpty()) {
    return;
  }
  ExecutionContext* ec = ExecutionContext::From(context);
  if (!ec || ec->IsContextDestroyed()) {
    return;
  }
  const SecurityOrigin* origin = ec->GetSecurityOrigin();
  if (!origin || !HostAllowed(origin->Host().Utf8())) {
    return;
  }
  g_hb_in_native = true;
  std::string name = Utf8(isolate, info[0]);
  // Registros ESTRUTURADOS (tabelas crypto/keys): o shim já montou o JSON e o
  // passa como única string em args[0]; gravamos cru (sem re-encode).
  if (name == "__hbcrypto__" || name == "__hbkey__") {
    std::string payload;
    if (info[1]->IsArray()) {
      v8::Local<v8::Array> arr = info[1].As<v8::Array>();
      v8::Local<v8::Value> el;
      if (arr->Length() > 0 && arr->Get(context, 0).ToLocal(&el) &&
          el->IsString()) {
        payload = Utf8(isolate, el);
      }
    }
    if (!payload.empty()) {
      JsHookCollector::From(*ec)->RecordStructured(name, isolate, payload);
    }
    g_hb_in_native = false;
    return;
  }
  std::vector<v8::Local<v8::Value>> argvec;
  if (info[1]->IsArray()) {
    v8::Local<v8::Array> arr = info[1].As<v8::Array>();
    uint32_t n = arr->Length();
    for (uint32_t i = 0; i < n; ++i) {
      v8::Local<v8::Value> el;
      if (arr->Get(context, i).ToLocal(&el)) {
        argvec.push_back(el);
      }
    }
  }
  bool has_ret = false;
  v8::Local<v8::Value> ret;
  if (info[2]->IsArray()) {
    v8::Local<v8::Array> rarr = info[2].As<v8::Array>();
    if (rarr->Length() > 0 && rarr->Get(context, 0).ToLocal(&ret)) {
      has_ret = true;
    }
  }
  JsHookCollector::From(*ec)->RecordNative(
      name, isolate, argvec.empty() ? nullptr : argvec.data(),
      static_cast<int>(argvec.size()), has_ret, ret);
  g_hb_in_native = false;
}

}  // namespace

void InstallHackerBrowserJsHook() {
  v8::SetHackerBrowserTraceCallback(&TraceCallback);
}

void HackerBrowserMaybeInstallNativeHooks(v8::Isolate* isolate,
                                          v8::Local<v8::Context> context) {
  LoadConfig();
  if (!g_native_hooks || !isolate || context.IsEmpty() ||
      isolate->IsExecutionTerminating()) {
    return;
  }
  v8::HandleScope scope(isolate);
  v8::Context::Scope context_scope(context);
  ExecutionContext* ec = ExecutionContext::From(context);
  if (!ec || ec->IsContextDestroyed()) {
    return;
  }
  const SecurityOrigin* origin = ec->GetSecurityOrigin();
  std::string hb_host = origin ? origin->Host().Utf8() : std::string();
  if (!HostAllowed(hb_host)) {
    return;
  }
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Object> global = context->Global();
  v8::Local<v8::Function> fn;
  if (!v8::Function::New(context, HbNativeCallback).ToLocal(&fn)) {
    return;
  }
  if (global->Set(context, V8String(isolate, "__hbNative"), fn).IsNothing()) {
    return;
  }
  // Passa export_keys ao shim (libera a tabela keys + material).
  std::ignore = global->Set(context, V8String(isolate, "__hbExp"),
                            v8::Boolean::New(isolate, g_export_keys));
  v8::ScriptOrigin shim_origin(V8String(isolate, kNativeShimResource));
  v8::Local<v8::Script> script;
  if (!v8::Script::Compile(context, V8String(isolate, kNativeShim),
                           &shim_origin)
           .ToLocal(&script)) {
    return;
  }
  std::ignore = script->Run(context);  // erros engolidos pelo TryCatch
}

// static
const char JsHookCollector::kSupplementName[] = "JsHookCollector";

// static
JsHookCollector* JsHookCollector::From(ExecutionContext& ec) {
  JsHookCollector* c = Supplement<ExecutionContext>::From<JsHookCollector>(&ec);
  if (!c) {
    c = MakeGarbageCollected<JsHookCollector>(ec);
    Supplement<ExecutionContext>::ProvideTo(ec, c);
  }
  return c;
}

JsHookCollector::JsHookCollector(ExecutionContext& context)
    : Supplement<ExecutionContext>(context),
      ExecutionContextLifecycleObserver(&context),
      remote_(&context) {
  const SecurityOrigin* origin = context.GetSecurityOrigin();
  host_ = origin ? origin->Host().Utf8() : std::string();
  if (context.IsServiceWorkerGlobalScope()) {
    context_type_ = "service";
  } else if (context.IsSharedWorkerGlobalScope()) {
    context_type_ = "shared";
  } else if (context.IsDedicatedWorkerGlobalScope()) {
    context_type_ = "dedicated";
  } else {
    context_type_ = "frame";
  }
}

void JsHookCollector::Record(bool is_return,
                             v8::Isolate* isolate,
                             v8::Local<v8::Value> value,
                             v8::Local<v8::Value>* argv,
                             int argc) {
  // Defesa em profundidade: a mesma guarda de teardown do TraceCallback. O
  // encoder abaixo roda getters JS, então nunca pode operar sobre um contexto
  // em término/destruído (UAF -> AV). Ver TraceCallback (#0009).
  if (isolate->IsExecutionTerminating()) {
    return;
  }
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  if (context.IsEmpty()) {
    return;
  }
  ExecutionContext* ec = GetExecutionContext();
  if (!ec || ec->IsContextDestroyed()) {
    return;
  }
  EnsureRemote();  // liga o pipe durante a execução (nunca no teardown).

  std::string script_url, function_name;
  int function_line = 0;
  // Precisamos SEMPRE do frame 0 (script_url/função), mesmo com stacktrace
  // desligado -> captura pelo menos 1 frame; se ligado, g_stack_depth frames.
  const int hb_cap = g_stack_depth > 0 ? g_stack_depth : 1;
  v8::Local<v8::StackTrace> trace = v8::StackTrace::CurrentStackTrace(
      isolate, hb_cap, v8::StackTrace::kDetailed);
  if (!trace.IsEmpty() && trace->GetFrameCount() > 0) {
    v8::Local<v8::StackFrame> frame = trace->GetFrame(isolate, 0);
    script_url = Utf8(isolate, frame->GetScriptNameOrSourceURL());
    function_name = Utf8(isolate, frame->GetFunctionName());
    function_line = frame->GetLineNumber();
  }

  // O hook de bytecode NÃO deve instrumentar o nosso próprio shim de funções
  // nativas (#0009): senão cada wrapper do shim vira um registro duplicado
  // (script_url=hacker-browser://native-shim) sobre a mesma chamada que o
  // RecordNative já grava com o chamador real.
  if (script_url == kNativeShimResource) {
    return;
  }

  // Exclusion-list por SCRIPT (mais barata: descarta sem olhar args/classes).
  // Corta frameworks/terceiros que vivem em .js separados (polyfills, Zone.js,
  // GTM, Dynatrace, Adobe, Hotjar, ...).
  if (ScriptExcluded(script_url)) {
    return;
  }

  // Exclusion-list por classe/função: pula ruído de render HTML/DOM/CSSOM/eventos
  // e plumbing (Zone.js/_0x*/webpack) dentro de bundles.
  if (ShouldExclude(isolate, is_return, function_name, value, argv, argc)) {
    return;
  }

  hacker_js_hook::EncodeOptions opts;
  opts.export_keys = g_export_keys;

  // CRÍTICO: o encoder percorre objetos e pode disparar getters de acessores e
  // traps de Proxy, que são código JS. Executar JS ANINHADO aqui — o hook roda
  // no prólogo da função instrumentada, antes do corpo dela — corrompe o estado
  // de execução/IC da função externa e causa AV (STATUS_ACCESS_VIOLATION) em JS
  // normal logo depois (visto em callbacks de Array.some/reduce). Proibimos a
  // execução de JS durante o encode: um getter/trap passa a LANÇAR, o que os
  // TryCatch do encoder capturam (registrando "throws"), em vez de rodar. Reads
  // de dados simples (sem acessor), Utf8, nomes de construtor e enumeração de
  // objetos comuns não executam JS e seguem funcionando.
  v8::Isolate::DisallowJavascriptExecutionScope no_js(
      isolate,
      v8::Isolate::DisallowJavascriptExecutionScope::THROW_ON_FAILURE);

  auto rec = hacker_js_hook::mojom::JsCallRecord::New();
  rec->ts_ms = (base::Time::Now() - base::Time::UnixEpoch()).InMilliseconds();
  rec->url_host = host_;
  rec->script_url = script_url;
  rec->function_name = function_name;
  rec->function_line = function_line;
  rec->stacktrace =
      FormatStackTrace(isolate, trace, /*skip_shim=*/false, g_stack_depth);
  if (is_return) {
    rec->return_json =
        hacker_js_hook::EncodeValue(isolate, context, value, opts);
  } else {
    // SAFETY: o V8 passa argv com `argc` elementos válidos.
    auto args = UNSAFE_BUFFERS(
        base::span(argv, static_cast<size_t>(argc < 0 ? 0 : argc)));
    std::vector<v8::Local<v8::Value>> argvec(args.begin(), args.end());
    rec->args_json =
        hacker_js_hook::EncodeArgs(isolate, context, argvec, opts);
  }
  rec->context_type = context_type_;

  batch_.push_back(std::move(rec));
  if (batch_.size() >= 32) {
    Flush();  // lote cheio: envia já
  } else {
    ScheduleFlush();  // baixo volume: garante envio em ~1s
  }
}

void JsHookCollector::RecordNative(const std::string& name,
                                   v8::Isolate* isolate,
                                   v8::Local<v8::Value>* argv,
                                   int argc,
                                   bool has_ret,
                                   v8::Local<v8::Value> ret) {
  if (isolate->IsExecutionTerminating()) {
    return;
  }
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  if (context.IsEmpty()) {
    return;
  }
  ExecutionContext* ec = GetExecutionContext();
  if (!ec || ec->IsContextDestroyed()) {
    return;
  }
  EnsureRemote();

  // script_url do CHAMADOR da página: pula os frames do shim (nome sintético)
  // e frames sem URL, achando o primeiro script real que invocou a função.
  std::string script_url;
  int function_line = 0;
  // Capturamos frames suficientes p/ PULAR os do shim e achar o chamador real,
  // mesmo com stacktrace desligado (mín. 10); se ligado, depth + margem p/ os
  // frames do shim, teto 64.
  int hb_cap = g_stack_depth > 0 ? g_stack_depth + 6 : 0;
  if (hb_cap < 10) {
    hb_cap = 10;
  } else if (hb_cap > kStackMaxFrames) {
    hb_cap = kStackMaxFrames;
  }
  v8::Local<v8::StackTrace> trace = v8::StackTrace::CurrentStackTrace(
      isolate, hb_cap, v8::StackTrace::kDetailed);
  if (!trace.IsEmpty()) {
    int n = trace->GetFrameCount();
    for (int i = 0; i < n; ++i) {
      v8::Local<v8::StackFrame> frame = trace->GetFrame(isolate, i);
      std::string u = Utf8(isolate, frame->GetScriptNameOrSourceURL());
      if (u.empty() || u == kNativeShimResource) {
        continue;
      }
      script_url = u;
      function_line = frame->GetLineNumber();
      break;
    }
  }

  // NÃO aplicar ScriptExcluded aqui: a função NATIVA interessa independente de
  // qual script a chamou (num SPA, fetch/XHR saem do HttpClient/Zone.js, que
  // estão na exclusion-list de scripts). Só respeitamos NameExcluded (p/ excluir
  // um nome nativo específico, ex.: "JSON.stringify").
  if (NameExcluded(name)) {
    return;
  }

  hacker_js_hook::EncodeOptions opts;
  opts.export_keys = g_export_keys;
  v8::Isolate::DisallowJavascriptExecutionScope no_js(
      isolate,
      v8::Isolate::DisallowJavascriptExecutionScope::THROW_ON_FAILURE);

  // UM único registro por chamada: args de ENTRADA + valor de RETORNO juntos
  // (p/ funções async, o retorno é o valor resolvido da Promise). Facilita
  // correlacionar o que entrou com o que saiu (ex.: texto -> btoa -> base64).
  auto rec = hacker_js_hook::mojom::JsCallRecord::New();
  rec->ts_ms = (base::Time::Now() - base::Time::UnixEpoch()).InMilliseconds();
  rec->url_host = host_;
  rec->script_url = script_url;
  rec->function_name = name;
  rec->function_line = function_line;
  // Pula os frames do shim p/ a stack refletir só o código da página (quem
  // chamou fetch/crypto/etc.).
  rec->stacktrace =
      FormatStackTrace(isolate, trace, /*skip_shim=*/true, g_stack_depth);
  // SAFETY: argv tem `argc` elementos válidos (montado pelo HbNativeCallback).
  auto args = UNSAFE_BUFFERS(
      base::span(argv, static_cast<size_t>(argc < 0 ? 0 : argc)));
  std::vector<v8::Local<v8::Value>> argvec(args.begin(), args.end());
  rec->args_json = hacker_js_hook::EncodeArgs(isolate, context, argvec, opts);
  if (has_ret) {
    rec->return_json = hacker_js_hook::EncodeValue(isolate, context, ret, opts);
  }
  rec->context_type = context_type_;

  batch_.push_back(std::move(rec));
  if (batch_.size() >= 32) {
    Flush();  // lote cheio: envia já
  } else {
    ScheduleFlush();  // baixo volume: garante envio em ~1s
  }
}

void JsHookCollector::RecordStructured(const std::string& name,
                                       v8::Isolate* isolate,
                                       const std::string& payload) {
  if (isolate->IsExecutionTerminating()) {
    return;
  }
  ExecutionContext* ec = GetExecutionContext();
  if (!ec || ec->IsContextDestroyed()) {
    return;
  }
  EnsureRemote();

  // script_url do CHAMADOR real (pula frames do shim), p/ contexto.
  std::string script_url;
  v8::Local<v8::StackTrace> trace = v8::StackTrace::CurrentStackTrace(
      isolate, 10, v8::StackTrace::kScriptId);
  if (!trace.IsEmpty()) {
    int n = trace->GetFrameCount();
    for (int i = 0; i < n; ++i) {
      v8::Local<v8::StackFrame> frame = trace->GetFrame(isolate, i);
      std::string u = Utf8(isolate, frame->GetScriptNameOrSourceURL());
      if (u.empty() || u == kNativeShimResource) {
        continue;
      }
      script_url = u;
      break;
    }
  }

  auto rec = hacker_js_hook::mojom::JsCallRecord::New();
  rec->ts_ms = (base::Time::Now() - base::Time::UnixEpoch()).InMilliseconds();
  rec->url_host = host_;
  rec->script_url = script_url;
  rec->function_name = name;         // marcador: demux no browser
  rec->args_json = payload;          // JSON cru montado pelo shim
  rec->context_type = context_type_;

  batch_.push_back(std::move(rec));
  if (batch_.size() >= 32) {
    Flush();
  } else {
    ScheduleFlush();
  }
}

void JsHookCollector::EnsureRemote() {
  if (remote_.is_bound()) {
    return;
  }
  ExecutionContext* ec = GetExecutionContext();
  if (!ec) {
    return;
  }
  ec->GetBrowserInterfaceBroker().GetInterface(
      remote_.BindNewPipeAndPassReceiver(
          ec->GetTaskRunner(TaskType::kMiscPlatformAPI)));
}

void JsHookCollector::Flush() {
  if (batch_.empty() || !remote_.is_bound()) {
    return;
  }
  remote_->Record(std::move(batch_));
  batch_.clear();
}

void JsHookCollector::ScheduleFlush() {
  if (flush_scheduled_) {
    return;
  }
  ExecutionContext* ec = GetExecutionContext();
  if (!ec || ec->IsContextDestroyed()) {
    return;
  }
  flush_scheduled_ = true;
  ec->GetTaskRunner(TaskType::kInternalDefault)
      ->PostDelayedTask(
          FROM_HERE,
          BindOnce(&JsHookCollector::OnFlushTimer, WrapWeakPersistent(this)),
          base::Seconds(1));
}

void JsHookCollector::OnFlushTimer() {
  flush_scheduled_ = false;
  Flush();
}

void JsHookCollector::ContextDestroyed() {
  Flush();
  remote_.reset();
}

void JsHookCollector::Trace(Visitor* visitor) const {
  visitor->Trace(remote_);
  Supplement<ExecutionContext>::Trace(visitor);
  ExecutionContextLifecycleObserver::Trace(visitor);
}

}  // namespace blink
