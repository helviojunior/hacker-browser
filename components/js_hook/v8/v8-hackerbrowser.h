// Hacker Browser (#0009) — API pública do V8 para o hook de chamadas JS.
// customize.py copia este arquivo para src/v8/include/v8-hackerbrowser.h.
//
// O embedder (Blink, via nosso collector) registra UM callback global; o
// bytecode-generator forkado emite chamadas aos intrinsics
// Runtime_HackerBrowserTrace{Enter,Exit} (atrás da flag --hacker_js_hook_trace),
// que repassam a este callback. Mantido como ponteiro de função C puro para não
// acoplar o V8 ao embedder.
#ifndef INCLUDE_V8_HACKERBROWSER_H_
#define INCLUDE_V8_HACKERBROWSER_H_

#include "v8-local-handle.h"  // NOLINT(build/include_directory)
#include "v8config.h"         // NOLINT(build/include_directory)

namespace v8 {

class Isolate;
class Value;

// Chamado na ENTRADA (is_return=false; `value`=receiver; argv/argc=parâmetros
// formais) e no RETORNO (is_return=true; `value`=valor de retorno; argv=nullptr)
// de cada função JS instrumentada. Roda no meio da execução de JS — o
// implementador DEVE evitar reentrância (o V8 já segura um guard por thread,
// mas o callback não deve assumir nada além disso).
using HackerBrowserTraceCallback = void (*)(Isolate* isolate,
                                            bool is_return,
                                            Local<Value> value,
                                            Local<Value>* argv,
                                            int argc);

// Registra (ou limpa, com nullptr) o callback global. Idempotente, thread-safe.
V8_EXPORT void SetHackerBrowserTraceCallback(HackerBrowserTraceCallback cb);

}  // namespace v8

#endif  // INCLUDE_V8_HACKERBROWSER_H_
