// Ver js_hook_database.h (#0009). API do //sql conforme Chromium 159.
#include "components/hacker_js_hook/browser/js_hook_database.h"

#include <tuple>
#include <utility>

#include "base/files/file_util.h"
#include "base/logging.h"
#include "sql/meta_table.h"
#include "sql/recovery.h"
#include "sql/statement.h"
#include "sql/transaction.h"

namespace hacker_js_hook {

namespace {
// Tag do sql::Database — precisa estar registrado em sql/histograms.xml
// (customize.py faz esse patch no #0009). Validado em tempo de compilação.
constexpr char kDatabaseTag[] = "HackerJsHook";
constexpr int kCurrentVersion = 1;
constexpr int kCompatibleVersion = 1;
}  // namespace

JsHookDatabase::JsHookDatabase(base::FilePath db_path)
    : db_path_(std::move(db_path)),
      // locking NÃO-exclusivo + WAL: permite que OUTROS processos (ex.: um
      // visualizador de SQLite) abram e LEIAM o .sqlite simultaneamente
      // enquanto o browser grava. Em WAL há 1 escritor + N leitores entre
      // processos; leitores não bloqueiam a escrita. (O default do Chromium é
      // exclusive_locking=true, que travaria o arquivo p/ outros processos.)
      db_(sql::DatabaseOptions()
              .set_wal_mode(true)
              .set_exclusive_locking(false),
          kDatabaseTag) {}

JsHookDatabase::~JsHookDatabase() = default;

bool JsHookDatabase::EnsureOpen() {
  if (open_) {
    return true;
  }
  // Garante o diretório pai (ex.: home do usuário já existe, mas um
  // --hacker-js-hook-db=<path> pode apontar para uma subpasta).
  const base::FilePath dir = db_path_.DirName();
  if (!dir.empty() && !base::DirectoryExists(dir)) {
    base::CreateDirectory(dir);
  }
  db_.set_error_callback(base::BindRepeating([](int error, sql::Statement*) {
    LOG(ERROR) << "[hacker_js_hook] erro no SQLite: " << error;
  }));
  if (!db_.Open(db_path_)) {
    LOG(ERROR) << "[hacker_js_hook] não abriu o DB em " << db_path_;
    return false;
  }
  if (!InitSchema()) {
    LOG(ERROR) << "[hacker_js_hook] falha ao aplicar o schema";
    db_.Close();
    return false;
  }
  open_ = true;
  return true;
}

bool JsHookDatabase::InitSchema() {
  sql::Transaction transaction(&db_);
  if (!transaction.Begin()) {
    return false;
  }
  sql::MetaTable meta_table;
  if (!meta_table.Init(&db_, kCurrentVersion, kCompatibleVersion)) {
    return false;
  }
  static constexpr char kCreateCalls[] =
      "CREATE TABLE IF NOT EXISTS calls("
      "  id INTEGER PRIMARY KEY,"
      "  ts INTEGER NOT NULL,"
      "  url_host TEXT,"
      "  script_url TEXT,"
      "  function_name TEXT,"
      "  function_line INTEGER,"
      "  stacktrace TEXT,"
      "  args_json TEXT,"
      "  return_json TEXT,"
      "  context_type TEXT)";
  if (!db_.Execute(kCreateCalls)) {
    return false;
  }
  if (!db_.Execute("CREATE INDEX IF NOT EXISTS idx_calls_host ON "
                   "calls(url_host)") ||
      !db_.Execute("CREATE INDEX IF NOT EXISTS idx_calls_script ON "
                   "calls(script_url)") ||
      !db_.Execute("CREATE INDEX IF NOT EXISTS idx_calls_ts ON calls(ts)")) {
    return false;
  }
  return transaction.Commit();
}

void JsHookDatabase::InsertBatch(std::vector<mojom::JsCallRecordPtr> batch) {
  if (batch.empty() || !EnsureOpen()) {
    return;
  }
  sql::Transaction transaction(&db_);
  if (!transaction.Begin()) {
    return;
  }
  static constexpr char kInsertSql[] =
      "INSERT INTO calls(ts,url_host,script_url,function_name,function_line,"
      "stacktrace,args_json,return_json,context_type) "
      "VALUES(?,?,?,?,?,?,?,?,?)";
  for (const mojom::JsCallRecordPtr& rec : batch) {
    sql::Statement stmt(db_.GetCachedStatement(SQL_FROM_HERE, kInsertSql));
    stmt.BindInt64(0, rec->ts_ms);
    stmt.BindString(1, rec->url_host);
    stmt.BindString(2, rec->script_url);
    stmt.BindString(3, rec->function_name);
    stmt.BindInt(4, rec->function_line);
    stmt.BindString(5, rec->stacktrace);
    stmt.BindString(6, rec->args_json);
    stmt.BindString(7, rec->return_json);
    stmt.BindString(8, rec->context_type);
    stmt.Run();  // best-effort; um registro ruim não derruba o lote
  }
  std::ignore = transaction.Commit();
}

}  // namespace hacker_js_hook
