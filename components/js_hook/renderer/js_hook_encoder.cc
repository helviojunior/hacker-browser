// Ver js_hook_encoder.h (#0009 / #6). Usa a API pública do V8 (159) e constrói
// um base::Value, serializado com base::WriteJson no fim. Deep-parse de cert
// (X.509/PKCS#12 via BoringSSL) é aditivo e fica para um passo futuro — aqui
// detectamos JWK, PEM e DER e preservamos o material em base64.
#include "components/hacker_js_hook/renderer/js_hook_encoder.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "base/base64.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/json/json_writer.h"
#include "base/memory/stack_allocated.h"
#include "base/values.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-date.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-regexp.h"
#include "v8/include/v8-typed-array.h"
#include "v8/include/v8-value.h"

namespace hacker_js_hook {

namespace {

base::DictValue Tag(const char* t) {
  base::DictValue d;
  d.Set("__t", t);
  return d;
}

base::Value Truncated(const char* why) {
  base::DictValue d = Tag("truncated");
  d.Set("why", why);
  return base::Value(std::move(d));
}

base::Value NumTag(const char* v) {
  base::DictValue d = Tag("num");
  d.Set("v", v);
  return base::Value(std::move(d));
}

// Converte uma v8::String em UTF-8 (sem disparar JS). O Local PODE vir vazio —
// GetConstructorName()/GetSource()/GetName()/Description() retornam Local vazio
// para objetos exóticos (Proxy, proto nulo, etc.); chamar ->Utf8Length() num
// Local vazio é null-deref (AV). Trata vazio como string vazia (#0009).
std::string Utf8(v8::Isolate* isolate, v8::Local<v8::String> s) {
  if (s.IsEmpty()) {
    return std::string();
  }
  size_t len = s->Utf8Length(isolate);
  std::string out(len, '\0');
  s->WriteUtf8(isolate, out.data(), len);
  return out;
}

const char* TypedArrayName(v8::Local<v8::Value> v) {
  if (v->IsUint8Array()) return "Uint8Array";
  if (v->IsUint8ClampedArray()) return "Uint8ClampedArray";
  if (v->IsInt8Array()) return "Int8Array";
  if (v->IsUint16Array()) return "Uint16Array";
  if (v->IsInt16Array()) return "Int16Array";
  if (v->IsUint32Array()) return "Uint32Array";
  if (v->IsInt32Array()) return "Int32Array";
  if (v->IsFloat32Array()) return "Float32Array";
  if (v->IsFloat64Array()) return "Float64Array";
  if (v->IsBigInt64Array()) return "BigInt64Array";
  if (v->IsBigUint64Array()) return "BigUint64Array";
  if (v->IsDataView()) return "DataView";
  return "TypedArray";
}

std::string RegExpFlags(v8::RegExp::Flags f) {
  std::string s;
  if (f & v8::RegExp::kGlobal) s += 'g';
  if (f & v8::RegExp::kIgnoreCase) s += 'i';
  if (f & v8::RegExp::kMultiline) s += 'm';
  if (f & v8::RegExp::kSticky) s += 'y';
  if (f & v8::RegExp::kUnicode) s += 'u';
  if (f & v8::RegExp::kDotAll) s += 's';
  return s;
}

class Encoder {
  STACK_ALLOCATED();  // só na pilha: isola v8::Local/ponteiros do raw_ptr plugin

 public:
  Encoder(v8::Isolate* isolate,
          v8::Local<v8::Context> context,
          const EncodeOptions& opts)
      : isolate_(isolate), context_(context), opts_(opts), budget_(opts.budget) {}

  base::Value Encode(v8::Local<v8::Value> v, int depth) {
    if (budget_ <= 0) {
      return Truncated("budget");
    }
    if (v.IsEmpty() || v->IsNull()) {
      return base::Value();
    }
    if (v->IsUndefined()) {
      return base::Value(Tag("undef"));
    }
    if (v->IsBoolean()) {
      return base::Value(v->IsTrue());
    }
    if (v->IsNumber()) {
      return EncodeNumber(v);
    }
    if (v->IsString()) {
      return EncodeString(v.As<v8::String>());
    }
    if (v->IsBigInt()) {
      return base::Value(EncodeBigInt(v));
    }
    if (v->IsSymbol()) {
      base::DictValue d = Tag("symbol");
      v8::Local<v8::Value> desc = v.As<v8::Symbol>()->Description(isolate_);
      d.Set("v", desc->IsString() ? ("Symbol(" + Utf8(isolate_, desc.As<v8::String>()) + ")")
                                  : "Symbol()");
      return base::Value(std::move(d));
    }
    if (v->IsFunction()) {
      base::DictValue d = Tag("fn");
      v8::Local<v8::Function> fn = v.As<v8::Function>();
      d.Set("name", Utf8(isolate_, fn->GetName()->IsString()
                                       ? fn->GetName().As<v8::String>()
                                       : v8::String::Empty(isolate_)));
      return base::Value(std::move(d));
    }
    if (v->IsObject()) {
      return EncodeObject(v.As<v8::Object>(), depth);
    }
    // Fallback improvável.
    return base::Value(Tag("obj"));
  }

 private:
  bool Charge(size_t n) {
    budget_ -= static_cast<int>(n);
    return budget_ > 0;
  }

  base::Value EncodeNumber(v8::Local<v8::Value> v) {
    double d = v.As<v8::Number>()->Value();
    if (std::isnan(d)) return NumTag("NaN");
    if (std::isinf(d)) return NumTag(d > 0 ? "Infinity" : "-Infinity");
    if (d == 0 && std::signbit(d)) return NumTag("-0");
    if (v->IsInt32()) return base::Value(v.As<v8::Int32>()->Value());
    return base::Value(d);
  }

  base::Value EncodeString(v8::Local<v8::String> s) {
    std::string str = Utf8(isolate_, s);
    if (IsPem(str)) {
      return base::Value(EncodePem(str));
    }
    if (static_cast<int>(str.size()) > opts_.max_string) {
      base::DictValue d = Tag("str");
      d.Set("trunc", true);
      d.Set("len", static_cast<int>(str.size()));
      str.resize(opts_.max_string);
      Charge(str.size());
      d.Set("v", std::move(str));
      return base::Value(std::move(d));
    }
    Charge(str.size());
    return base::Value(std::move(str));
  }

  std::string EncodeBigInt(v8::Local<v8::Value> v) {
    v8::Local<v8::String> s;
    if (v->ToString(context_).ToLocal(&s)) {
      return Utf8(isolate_, s);
    }
    return "0";
  }

  base::Value EncodeObject(v8::Local<v8::Object> obj, int depth) {
    if (depth >= opts_.max_depth) {
      return Truncated("depth");
    }
    // Objeto global (window/globalThis): o receiver da maioria das chamadas em
    // escopo global é o proxy global. Percorrê-lo recursivamente dispara
    // centenas de getters nativos de DOM/Web API por chamada instrumentada —
    // custo enorme e uma superfície de crash grande (getters nativos podem
    // faultar em estados exóticos). Não tem valor de captura; só o marcamos.
    if (!context_.IsEmpty() && obj->StrictEquals(context_->Global())) {
      return base::Value(Tag("global"));
    }
    // Ciclos.
    for (const auto& seen : visited_) {
      if (seen->StrictEquals(obj)) {
        return base::Value(Tag("circular"));
      }
    }

    // --- tipos conhecidos (lidos via API, sem rodar JS) ---
    if (obj->IsDate()) {
      base::DictValue d = Tag("Date");
      d.Set("ms", obj.As<v8::Date>()->ValueOf());
      return base::Value(std::move(d));
    }
    if (obj->IsRegExp()) {
      v8::Local<v8::RegExp> re = obj.As<v8::RegExp>();
      base::DictValue d = Tag("RegExp");
      d.Set("src", Utf8(isolate_, re->GetSource()));
      d.Set("flags", RegExpFlags(re->GetFlags()));
      return base::Value(std::move(d));
    }
    if (obj->IsNativeError()) {
      base::DictValue d = Tag("Error");
      d.Set("name", GetStringProp(obj, "name"));
      d.Set("message", GetStringProp(obj, "message"));
      d.Set("stack", GetStringProp(obj, "stack"));
      return base::Value(std::move(d));
    }
    if (obj->IsMapIterator() || obj->IsSetIterator()) {
      return base::Value(Tag("iterator"));
    }
    if (obj->IsMap()) {
      return base::Value(EncodeArrayLike("Map", obj.As<v8::Map>()->AsArray(),
                                         depth));
    }
    if (obj->IsSet()) {
      return base::Value(EncodeArrayLike("Set", obj.As<v8::Set>()->AsArray(),
                                         depth));
    }
    if (obj->IsPromise()) {
      v8::Local<v8::Promise> p = obj.As<v8::Promise>();
      base::DictValue d = Tag("Promise");
      switch (p->State()) {
        case v8::Promise::kPending: d.Set("state", "pending"); break;
        case v8::Promise::kFulfilled:
          d.Set("state", "fulfilled");
          d.Set("v", Encode(p->Result(), depth + 1));
          break;
        case v8::Promise::kRejected:
          d.Set("state", "rejected");
          d.Set("v", Encode(p->Result(), depth + 1));
          break;
      }
      return base::Value(std::move(d));
    }
    if (obj->IsArrayBuffer()) {
      return base::Value(EncodeArrayBuffer("ArrayBuffer",
                                           obj.As<v8::ArrayBuffer>()));
    }
    if (obj->IsTypedArray() || obj->IsDataView()) {
      return base::Value(EncodeView(TypedArrayName(obj),
                                    obj.As<v8::ArrayBufferView>()));
    }
    if (obj->IsArray()) {
      return base::Value(EncodeArrayLike("", obj.As<v8::Array>(), depth,
                                         /*bare=*/true));
    }

    // --- objeto comum / JWK / fallback ---
    return base::Value(EncodePlainObject(obj, depth));
  }

  base::DictValue EncodeArrayLike(const char* tag,
                                    v8::Local<v8::Array> arr,
                                    int depth,
                                    bool bare = false) {
    base::ListValue list;
    uint32_t n = arr->Length();
    uint32_t limit = std::min<uint32_t>(n, opts_.max_entries);
    visited_.push_back(arr);
    for (uint32_t i = 0; i < limit && budget_ > 0; ++i) {
      v8::Local<v8::Value> el;
      v8::TryCatch tc(isolate_);
      if (arr->Get(context_, i).ToLocal(&el)) {
        list.Append(Encode(el, depth + 1));
      } else {
        list.Append(base::Value(Tag("throws")));
      }
    }
    visited_.pop_back();
    if (n > limit) {
      base::DictValue t = Tag("truncated");
      t.Set("why", "len");
      t.Set("total", static_cast<int>(n));
      list.Append(base::Value(std::move(t)));
    }
    base::DictValue d;
    if (!bare) {
      d.Set("__t", tag);
    }
    d.Set("v", std::move(list));
    return d;
  }

  base::DictValue EncodePlainObject(v8::Local<v8::Object> obj, int depth) {
    base::DictValue props;
    bool is_jwk = false;
    visited_.push_back(obj);
    v8::Local<v8::Array> names;
    v8::TryCatch tc(isolate_);
    if (obj->GetOwnPropertyNames(context_).ToLocal(&names)) {
      uint32_t n = std::min<uint32_t>(names->Length(), opts_.max_entries);
      for (uint32_t i = 0; i < n && budget_ > 0; ++i) {
        v8::Local<v8::Value> key, val;
        if (!names->Get(context_, i).ToLocal(&key) || !key->IsString()) {
          continue;
        }
        std::string k = Utf8(isolate_, key.As<v8::String>());
        if (k == "kty") is_jwk = true;
        v8::TryCatch tc2(isolate_);
        if (obj->Get(context_, key).ToLocal(&val)) {
          props.Set(k, Encode(val, depth + 1));
        } else {
          props.Set(k, base::Value(Tag("throws")));
        }
      }
    }
    visited_.pop_back();

    base::DictValue d;
    if (is_jwk) {
      d.Set("__t", "JWK");
      for (auto&& [k, v] : props) {
        d.Set(k, std::move(v));
      }
      return d;
    }
    d.Set("__t", "obj");
    std::string ctor = Utf8(isolate_, obj->GetConstructorName());
    if (!ctor.empty()) d.Set("ctor", ctor);
    d.Set("v", std::move(props));
    return d;
  }

  base::DictValue MakeBytes(const char* tag, base::span<const uint8_t> bytes,
                            size_t full_len) {
    base::DictValue d = Tag(tag);
    d.Set("len", static_cast<int>(full_len));
    if (!bytes.empty() && bytes[0] == 0x30) d.Set("der", true);  // ASN.1 SEQ
    if (!bytes.empty()) {
      d.Set("b64", base::Base64Encode(bytes));
      Charge(bytes.size());
    }
    if (full_len > bytes.size()) d.Set("trunc", true);
    return d;
  }

  base::DictValue EncodeArrayBuffer(const char* tag,
                                    v8::Local<v8::ArrayBuffer> ab) {
    size_t len = ab->ByteLength();
    size_t cap = std::min(len, static_cast<size_t>(opts_.max_binary));
    if (cap == 0 || !ab->Data()) {
      return MakeBytes(tag, {}, len);
    }
    // SAFETY: o V8 garante que Data() referencia >= ByteLength() bytes e
    // cap <= len, então a span de `cap` bytes está dentro dos limites.
    auto bytes = UNSAFE_BUFFERS(
        base::span(static_cast<const uint8_t*>(ab->Data()), cap));
    return MakeBytes(tag, bytes, len);
  }

  base::DictValue EncodeView(const char* tag,
                             v8::Local<v8::ArrayBufferView> view) {
    size_t len = view->ByteLength();
    size_t cap = std::min(len, static_cast<size_t>(opts_.max_binary));
    std::vector<uint8_t> buf(cap);
    if (cap > 0) {
      view->CopyContents(buf.data(), cap);  // v8 copia, sem ponteiro cru nosso
    }
    return MakeBytes(tag, buf, len);
  }

  std::string GetStringProp(v8::Local<v8::Object> obj, const char* name) {
    v8::Local<v8::Value> val;
    v8::TryCatch tc(isolate_);
    v8::Local<v8::String> key =
        v8::String::NewFromUtf8(isolate_, name).ToLocalChecked();
    if (obj->Get(context_, key).ToLocal(&val) && val->IsString()) {
      return Utf8(isolate_, val.As<v8::String>());
    }
    return std::string();
  }

  static bool IsPem(const std::string& s) {
    return s.find("-----BEGIN ") != std::string::npos &&
           s.find("-----END ") != std::string::npos;
  }

  base::DictValue EncodePem(const std::string& s) {
    base::DictValue d = Tag("PEM");
    size_t a = s.find("-----BEGIN ");
    size_t b = s.find("-----", a + 11);
    if (a != std::string::npos && b != std::string::npos) {
      d.Set("kind", s.substr(a + 11, b - (a + 11)));
    }
    std::string body = s.size() > static_cast<size_t>(opts_.max_string)
                           ? s.substr(0, opts_.max_string)
                           : s;
    Charge(body.size());
    d.Set("pem", std::move(body));
    return d;
  }

  v8::Isolate* isolate_;
  v8::Local<v8::Context> context_;
  const EncodeOptions& opts_;
  int budget_;
  std::vector<v8::Local<v8::Object>> visited_;
};

}  // namespace

std::string EncodeValue(v8::Isolate* isolate,
                        v8::Local<v8::Context> context,
                        v8::Local<v8::Value> value,
                        const EncodeOptions& options) {
  Encoder enc(isolate, context, options);
  std::string out;
  base::JSONWriter::Write(enc.Encode(value, 0), &out);
  return out;
}

std::string EncodeArgs(v8::Isolate* isolate,
                       v8::Local<v8::Context> context,
                       const std::vector<v8::Local<v8::Value>>& args,
                       const EncodeOptions& options) {
  Encoder enc(isolate, context, options);
  base::ListValue list;
  for (const auto& a : args) {
    list.Append(enc.Encode(a, 0));
  }
  std::string out;
  base::JSONWriter::Write(base::Value(std::move(list)), &out);
  return out;
}

}  // namespace hacker_js_hook
