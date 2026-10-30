// Implementação (browser process) do mojom::JsHookRecorder (#0009).
// Ver docs/JS_HOOK.md. Overlay para src/components/hacker_js_hook/browser/.
//
// Singleton por processo-browser: aceita N receivers (um por renderer/worker)
// e encaminha os lotes ao JsHookDatabase numa sequência bloqueante.
#ifndef COMPONENTS_HACKER_JS_HOOK_BROWSER_JS_HOOK_RECORDER_IMPL_H_
#define COMPONENTS_HACKER_JS_HOOK_BROWSER_JS_HOOK_RECORDER_IMPL_H_

#include <vector>

#include "base/files/file_path.h"
#include "base/no_destructor.h"
#include "base/threading/sequence_bound.h"
#include "components/hacker_js_hook/browser/js_hook_database.h"
#include "components/hacker_js_hook/mojom/js_hook.mojom.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/receiver_set.h"

namespace hacker_js_hook {

class JsHookRecorderImpl : public mojom::JsHookRecorder {
 public:
  static JsHookRecorderImpl* GetInstance();

  JsHookRecorderImpl(const JsHookRecorderImpl&) = delete;
  JsHookRecorderImpl& operator=(const JsHookRecorderImpl&) = delete;

  // Liga um novo receiver (chamado pelo binder do renderer/worker).
  void Bind(mojo::PendingReceiver<mojom::JsHookRecorder> receiver);

  // mojom::JsHookRecorder:
  void Record(std::vector<mojom::JsCallRecordPtr> batch) override;

 private:
  friend class base::NoDestructor<JsHookRecorderImpl>;
  JsHookRecorderImpl();
  ~JsHookRecorderImpl() override;

  // Resolve o caminho do DB: --hacker-js-hook-db=<path> ou, por padrão,
  // ~/hacker-js-hook.sqlite (home do usuário).
  static base::FilePath ResolveDbPath();

  base::SequenceBound<JsHookDatabase> db_;
  mojo::ReceiverSet<mojom::JsHookRecorder> receivers_;
};

}  // namespace hacker_js_hook

#endif  // COMPONENTS_HACKER_JS_HOOK_BROWSER_JS_HOOK_RECORDER_IMPL_H_
