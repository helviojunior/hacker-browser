// Hacker Browser (#0009) — intrinsics do hook de chamadas JS.
// customize.py copia este arquivo para src/v8/src/runtime/runtime-hackerbrowser.cc
// e o adiciona ao alvo v8_base_without_compiler em v8/BUILD.gn.
//
// Runtime_HackerBrowserTraceEnter(receiver, p0..pN) e
// Runtime_HackerBrowserTraceExit(retval) são emitidos pelo bytecode-generator
// forkado (atrás de v8_flags.hacker_js_hook_trace). Aqui só convertemos os
// args para a API pública e repassamos ao callback global do embedder.
#include "include/v8-hackerbrowser.h"

#include <atomic>
#include <vector>

#include "include/v8-isolate.h"
#include "include/v8-local-handle.h"
#include "src/api/api-inl.h"
#include "src/execution/arguments-inl.h"
#include "src/execution/frames-inl.h"
#include "src/execution/isolate.h"
#include "src/handles/handles-inl.h"
#include "src/objects/objects-inl.h"
#include "src/roots/roots-inl.h"

namespace v8 {

namespace {
std::atomic<HackerBrowserTraceCallback> g_hb_trace_cb{nullptr};
// Guard de reentrância por thread: se o callback rodar JS (getters etc.), as
// chamadas instrumentadas resultantes não re-entram no hook.
thread_local bool g_hb_in_trace = false;

class ReentryGuard {
 public:
  ReentryGuard() { g_hb_in_trace = true; }
  ~ReentryGuard() { g_hb_in_trace = false; }
  ReentryGuard(const ReentryGuard&) = delete;
  ReentryGuard& operator=(const ReentryGuard&) = delete;
};
}  // namespace

void SetHackerBrowserTraceCallback(HackerBrowserTraceCallback cb) {
  g_hb_trace_cb.store(cb, std::memory_order_relaxed);
}

namespace internal {

RUNTIME_FUNCTION(Runtime_HackerBrowserTraceEnter) {
  // NÃO recebe argumentos pelo bytecode (o ENTER espelha o kTraceEnter stock:
  // um CallRuntime sem args — marshalar registradores no prólogo corrompe o
  // register frame do interpretador e gera AV/ZAP). O receiver e os argumentos
  // reais da função instrumentada são lidos aqui, do frame JS do chamador, que
  // é a fonte autoritativa e sempre válida.
  HackerBrowserTraceCallback cb =
      g_hb_trace_cb.load(std::memory_order_relaxed);
  if (cb && !g_hb_in_trace) {
    ReentryGuard guard;
    HandleScope scope(isolate);
    v8::Isolate* api_isolate = reinterpret_cast<v8::Isolate*>(isolate);

    JavaScriptStackFrameIterator it(isolate);
    if (!it.done()) {
      JavaScriptFrame* frame = it.frame();
      // Contagem de argumentos REALMENTE passados (não a formal): slots de
      // parâmetros declarados mas não passados contêm o valor ZAP do V8. Ver
      // kHbZap abaixo como rede extra.
      constexpr Address kHbZap = static_cast<Address>(0xdeadbeedbeadbeef);
      int argc = static_cast<int>(frame->GetActualArgumentCount());
      if (argc < 0) argc = 0;
      if (argc > 256) argc = 256;  // teto defensivo
      std::vector<v8::Local<v8::Value>> locals;
      locals.reserve(argc);
      for (int i = 0; i < argc; ++i) {
        Tagged<Object> p = frame->GetParameter(i);
        if (p.ptr() == kHbZap) continue;
        locals.push_back(
            Utils::Convert<Object, v8::Value>(Handle<Object>(p, isolate)));
      }
      Tagged<Object> recv_obj = frame->receiver();
      v8::Local<v8::Value> recv =
          recv_obj.ptr() == kHbZap
              ? v8::Local<v8::Value>()
              : Utils::Convert<Object, v8::Value>(
                    Handle<Object>(recv_obj, isolate));
      cb(api_isolate, /*is_return=*/false, recv,
         locals.empty() ? nullptr : locals.data(),
         static_cast<int>(locals.size()));
    }
  }
  return ReadOnlyRoots(isolate).undefined_value();
}

RUNTIME_FUNCTION(Runtime_HackerBrowserTraceExit) {
  // Devolve o valor de retorno (args[0]) para preservar o acumulador (igual ao
  // Runtime_TraceExit stock).
  //
  // CRÍTICO (causa de AV/ZAP): NÃO cachear args[0] num Tagged<Object> cru ANTES
  // do callback. O encoder aloca na heap do V8 e pode disparar GC, que MOVE os
  // objetos; um ponteiro cru capturado antes fica OBSOLETO (stale) e devolvê-lo
  // ao acumulador faz a função retornar lixo -> STATUS_ACCESS_VIOLATION na
  // execução seguinte. `args` é raiz de GC: re-ler `args[0]` DEPOIS do encoder
  // devolve o ponteiro já atualizado pelo GC.
  HackerBrowserTraceCallback cb =
      g_hb_trace_cb.load(std::memory_order_relaxed);
  if (cb && !g_hb_in_trace) {
    ReentryGuard guard;
    HandleScope scope(isolate);
    v8::Isolate* api_isolate = reinterpret_cast<v8::Isolate*>(isolate);
    v8::Local<v8::Value> ret =
        Utils::Convert<Object, v8::Value>(args.at<Object>(0));
    cb(api_isolate, /*is_return=*/true, ret, nullptr, 0);
  }
  return args[0];  // re-lido após o encoder (GC-safe)
}

}  // namespace internal
}  // namespace v8
