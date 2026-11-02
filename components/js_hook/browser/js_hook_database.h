// Banco SQLite do JS Call Hook (#0009). Ver docs/JS_HOOK.md.
// Overlay para src/components/hacker_js_hook/browser/.
//
// Dono do sql::Database. Roda inteiramente numa sequência bloqueante (o
// JsHookRecorderImpl o conduz via base::SequenceBound) — nenhum método aqui
// deve ser chamado na UI/IO thread.
#ifndef COMPONENTS_HACKER_JS_HOOK_BROWSER_JS_HOOK_DATABASE_H_
#define COMPONENTS_HACKER_JS_HOOK_BROWSER_JS_HOOK_DATABASE_H_

#include <vector>

#include "base/files/file_path.h"
#include "components/hacker_js_hook/mojom/js_hook.mojom.h"
#include "sql/database.h"

namespace hacker_js_hook {

class JsHookDatabase {
 public:
  explicit JsHookDatabase(base::FilePath db_path);
  JsHookDatabase(const JsHookDatabase&) = delete;
  JsHookDatabase& operator=(const JsHookDatabase&) = delete;
  ~JsHookDatabase();

  // Abre (criando se preciso) e aplica o schema. Idempotente — no-op depois de
  // aberto. Retorna true se o DB está utilizável.
  bool EnsureOpen();

  // Insere um lote de registros numa única transação (abre preguiçosamente).
  void InsertBatch(std::vector<mojom::JsCallRecordPtr> batch);

  // Insere linhas ESTRUTURADAS (tabelas crypto/keys). O JSON montado pelo shim
  // (#0009) vem em args_json; host/script/ts seguem no registro. Parse
  // best-effort; abre preguiçosamente.
  void InsertCrypto(std::vector<mojom::JsCallRecordPtr> rows);
  void InsertKeys(std::vector<mojom::JsCallRecordPtr> rows);

 private:
  bool InitSchema();

  const base::FilePath db_path_;
  sql::Database db_;
  bool open_ = false;
};

}  // namespace hacker_js_hook

#endif  // COMPONENTS_HACKER_JS_HOOK_BROWSER_JS_HOOK_DATABASE_H_
