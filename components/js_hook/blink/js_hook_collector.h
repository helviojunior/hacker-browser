// Hacker Browser (#0009) — collector no renderer (Blink). customize.py copia
// este arquivo para src/third_party/blink/renderer/bindings/core/v8/.
//
// É o callback global do V8 (registrado em InitializeV8Common). Por chamada:
// acha o ExecutionContext/host, filtra pela allowlist, monta o JsCallRecord
// (via o encoder do componente) e manda em lote via Mojo (JsHookRecorder).
// Estado por-ExecutionContext num Supplement (dono do mojo::Remote + lote).
#ifndef THIRD_PARTY_BLINK_RENDERER_BINDINGS_CORE_V8_JS_HOOK_COLLECTOR_H_
#define THIRD_PARTY_BLINK_RENDERER_BINDINGS_CORE_V8_JS_HOOK_COLLECTOR_H_

#include <string>
#include <vector>

#include "components/hacker_js_hook/mojom/js_hook.mojom.h"
#include "third_party/blink/renderer/core/execution_context/execution_context_lifecycle_observer.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/mojo/heap_mojo_remote.h"
#include "third_party/blink/renderer/platform/allow_discouraged_type.h"
#include "third_party/blink/renderer/platform/supplementable.h"
#include "v8/include/v8-forward.h"

namespace blink {

class ExecutionContext;

// Registra (uma vez, processo-global) o callback de trace no V8. Chamado de
// V8Initializer::InitializeV8Common — idempotente.
void InstallHackerBrowserJsHook();

// Hook de FUNÇÕES NATIVAS (#0009): injeta, no contexto do mundo principal, um
// shim JS (antes dos scripts da página) que envolve fetch, crypto.getRandomValues,
// btoa/atob, JSON.stringify, crypto.subtle.* e XHR, capturando args+retorno via
// um binding nativo. Independente do hook de bytecode (funciona com "Monitor
// JavaScript calls" desligado). No-op se a flag --hacker-js-hook-native não
// estiver presente ou o host não casar a allowlist. Chamado de
// LocalWindowProxy::Initialize (mundo principal).
void HackerBrowserMaybeInstallNativeHooks(v8::Isolate* isolate,
                                          v8::Local<v8::Context> context);

class JsHookCollector final : public GarbageCollected<JsHookCollector>,
                              public Supplement<ExecutionContext>,
                              public ExecutionContextLifecycleObserver {
 public:
  static const char kSupplementName[];
  static JsHookCollector* From(ExecutionContext&);

  explicit JsHookCollector(ExecutionContext&);

  JsHookCollector(const JsHookCollector&) = delete;
  JsHookCollector& operator=(const JsHookCollector&) = delete;

  // Um evento de entrada (is_return=false; value=receiver; argv/argc=params) ou
  // de retorno (is_return=true; value=valor de retorno).
  void Record(bool is_return,
              v8::Isolate* isolate,
              v8::Local<v8::Value> value,
              v8::Local<v8::Value>* argv,
              int argc);

  // Grava uma chamada de FUNÇÃO NATIVA (hook via shim JS) como UM único
  // registro: args de entrada (argv/argc) + valor de retorno (ret, se has_ret;
  // p/ async é o valor resolvido da Promise). `name` é o nome nativo (ex.:
  // "fetch", "crypto.subtle.encrypt"); o script_url/stack são do CHAMADOR da
  // página (pulando os frames do shim).
  void RecordNative(const std::string& name,
                    v8::Isolate* isolate,
                    v8::Local<v8::Value>* argv,
                    int argc,
                    bool has_ret,
                    v8::Local<v8::Value> ret);

  // Grava um registro ESTRUTURADO já serializado em JSON pelo shim (tabelas
  // crypto/keys). `name` é o marcador ("__hbcrypto__"/"__hbkey__"); `payload` é
  // o JSON cru — vai direto em args_json (o browser faz o demux e o parse).
  void RecordStructured(const std::string& name,
                        v8::Isolate* isolate,
                        const std::string& payload);

  void Trace(Visitor*) const override;

  // ExecutionContextLifecycleObserver:
  void ContextDestroyed() override;

 private:
  void EnsureRemote();
  void Flush();
  // Agenda um Flush atrasado (~1s) se ainda não houver um agendado. Garante que
  // capturas de BAIXO volume (ex.: só hook nativo) cheguem ao DB sem depender de
  // encher o lote (32) nem do ContextDestroyed (que um kill abrupto pula).
  void ScheduleFlush();
  void OnFlushTimer();

  std::string host_;
  std::string context_type_;
  std::vector<hacker_js_hook::mojom::JsCallRecordPtr> batch_
      ALLOW_DISCOURAGED_TYPE("lote de StructPtr mojo (move-only, off-heap)");
  HeapMojoRemote<hacker_js_hook::mojom::JsHookRecorder> remote_;
  bool flush_scheduled_ = false;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_BINDINGS_CORE_V8_JS_HOOK_COLLECTOR_H_
