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
  HackerBrowserTraceCallback cb =
      g_hb_trace_cb.load(std::memory_order_relaxed);
  if (cb && !g_hb_in_trace) {
    ReentryGuard guard;
    HandleScope scope(isolate);
    v8::Isolate* api_isolate = reinterpret_cast<v8::Isolate*>(isolate);
    int argc = args.length();
    std::vector<v8::Local<v8::Value>> locals;
    locals.reserve(argc);
    for (int i = 0; i < argc; ++i) {
      locals.push_back(Utils::Convert<Object, v8::Value>(args.at<Object>(i)));
    }
    v8::Local<v8::Value> recv =
        argc > 0 ? locals[0] : v8::Local<v8::Value>();
    cb(api_isolate, /*is_return=*/false, recv,
       argc > 1 ? locals.data() + 1 : nullptr, argc > 1 ? argc - 1 : 0);
  }
  return ReadOnlyRoots(isolate).undefined_value();
}

RUNTIME_FUNCTION(Runtime_HackerBrowserTraceExit) {
  // args[0] é o valor de retorno; devolvemos o mesmo para preservar o
  // acumulador (igual ao Runtime_TraceExit).
  Tagged<Object> result = args[0];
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
  return result;
}

}  // namespace internal
}  // namespace v8
