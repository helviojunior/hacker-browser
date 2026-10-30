// Encoder de valores do JS Call Hook (#0009, item #6). Ver
// docs/JS_HOOK_ENCODER.md. Overlay para src/components/hacker_js_hook/renderer/.
//
// Transforma um v8::Value (um argumento ou o retorno) numa string JSON. Usa só
// a API pública do V8 (sem acoplar ao Blink). Objetos conhecidos viram um
// envelope com tag {"__t":"<tipo>",...}; primitivos JSON ficam nus. Respeita
// limites de profundidade/tamanho e detecta ciclos.
//
// IMPORTANTE (reentrância): roda dentro do runtime intrinsic, i.e. no meio da
// execução de JS. Ler propriedades de objetos comuns PODE disparar getters
// (volta ao JS). O chamador (collector) DEVE segurar um guard de reentrância
// para que as chamadas instrumentadas disparadas aqui não re-entrem no hook.
#ifndef COMPONENTS_HACKER_JS_HOOK_RENDERER_JS_HOOK_ENCODER_H_
#define COMPONENTS_HACKER_JS_HOOK_RENDERER_JS_HOOK_ENCODER_H_

#include <string>
#include <vector>

#include "v8/include/v8-forward.h"

namespace hacker_js_hook {

struct EncodeOptions {
  int max_depth = 6;
  int max_entries = 100;      // entradas de array/coleção
  int max_string = 8192;      // chars
  int max_binary = 4096;      // bytes (material cripto ignora este cap)
  int budget = 256 * 1024;    // orçamento total aproximado por registro
  bool export_keys = false;   // libera export de material de chave (segredos)
};

// Um valor -> string JSON (elemento de args ou o retorno).
std::string EncodeValue(v8::Isolate* isolate,
                        v8::Local<v8::Context> context,
                        v8::Local<v8::Value> value,
                        const EncodeOptions& options);

// Vetor de argumentos -> string JSON de um array.
std::string EncodeArgs(v8::Isolate* isolate,
                       v8::Local<v8::Context> context,
                       const std::vector<v8::Local<v8::Value>>& args,
                       const EncodeOptions& options);

}  // namespace hacker_js_hook

#endif  // COMPONENTS_HACKER_JS_HOOK_RENDERER_JS_HOOK_ENCODER_H_
