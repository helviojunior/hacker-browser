// Ver js_hook_database.h (#0009). API do //sql conforme Chromium 159.
#include "components/hacker_js_hook/browser/js_hook_database.h"

#include <optional>
#include <string>
#include <tuple>
#include <utility>

#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/values.h"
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

// Liga uma coluna a um campo do dict (NULL se ausente/tipo errado).
void BindOptString(sql::Statement& s, int col, const base::DictValue& d,
                   const char* key) {
  const std::string* v = d.FindString(key);
  if (v) {
    s.BindString(col, *v);
  } else {
    s.BindNull(col);
  }
}
void BindOptInt(sql::Statement& s, int col, const base::DictValue& d,
                const char* key) {
  std::optional<int> v = d.FindInt(key);
  if (v) {
    s.BindInt(col, *v);
  } else {
    s.BindNull(col);
  }
}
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

  // Tabela crypto (#0009): uma linha por operação de cripto. `flow` é o sentido
  // (enc/dec/sign/verify/digest/derive/wrap/unwrap). id_handshake = id da chave
  // (correlaciona com keys.id). url_host/script_url/ts são contexto adicional.
  static constexpr char kCreateCrypto[] =
      "CREATE TABLE IF NOT EXISTS crypto("
      "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
      "  id_handshake INTEGER NOT NULL,"
      "  algorithm TEXT NOT NULL,"
      "  init_key TEXT NOT NULL,"
      "  iv TEXT NULL,"
      "  hashcode TEXT NULL,"
      "  flow TEXT NULL,"
      "  key TEXT NULL,"
      "  clear_text TEXT NULL,"
      "  clear_text_b64 TEXT NULL,"
      "  cipher_data TEXT NULL,"
      "  status TEXT NULL DEFAULT ('open'),"
      "  created_date datetime not null DEFAULT (datetime('now','localtime')),"
      "  url_host TEXT, script_url TEXT, ts INTEGER)";
  // Tabela keys (#0009): material/metadados de chave (só com Export Key material
  // ligado). id = id da chave (= crypto.id_handshake). has_private_key: 1 se a
  // chave contém segredo (private/secret).
  static constexpr char kCreateKeys[] =
      "CREATE TABLE IF NOT EXISTS keys("
      "  id INTEGER PRIMARY KEY,"
      "  key_type TEXT,"
      "  key_class TEXT,"
      "  algorithm TEXT,"
      "  has_private_key INTEGER,"
      "  extractable INTEGER,"
      "  usages TEXT,"
      "  key_size INTEGER,"
      "  curve TEXT,"
      "  hash TEXT,"
      "  jwk TEXT,"
      "  raw_b64 TEXT,"
      "  url_host TEXT, script_url TEXT,"
      "  created_date datetime not null DEFAULT (datetime('now','localtime')))";
  if (!db_.Execute(kCreateCrypto) || !db_.Execute(kCreateKeys)) {
    return false;
  }
  if (!db_.Execute("CREATE INDEX IF NOT EXISTS idx_crypto_hs ON "
                   "crypto(id_handshake)")) {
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

void JsHookDatabase::InsertCrypto(std::vector<mojom::JsCallRecordPtr> rows) {
  if (rows.empty() || !EnsureOpen()) {
    return;
  }
  sql::Transaction transaction(&db_);
  if (!transaction.Begin()) {
    return;
  }
  static constexpr char kSql[] =
      "INSERT INTO crypto(id_handshake,algorithm,init_key,iv,hashcode,flow,key,"
      "clear_text,clear_text_b64,cipher_data,url_host,script_url,ts) "
      "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)";
  for (const mojom::JsCallRecordPtr& rec : rows) {
    std::optional<base::DictValue> parsed =
        base::JSONReader::ReadDict(rec->args_json, base::JSON_PARSE_RFC);
    if (!parsed) {
      continue;
    }
    const base::DictValue& d = *parsed;
    sql::Statement s(db_.GetCachedStatement(SQL_FROM_HERE, kSql));
    s.BindInt64(0, d.FindInt("id_handshake").value_or(0));
    const std::string* alg = d.FindString("algorithm");
    s.BindString(1, alg ? *alg : std::string());        // NOT NULL
    const std::string* ik = d.FindString("init_key");
    s.BindString(2, ik ? *ik : std::string("none"));    // NOT NULL
    BindOptString(s, 3, d, "iv");
    BindOptString(s, 4, d, "hashcode");
    BindOptString(s, 5, d, "flow");
    BindOptString(s, 6, d, "key");
    BindOptString(s, 7, d, "clear_text");
    BindOptString(s, 8, d, "clear_text_b64");
    BindOptString(s, 9, d, "cipher_data");
    s.BindString(10, rec->url_host);
    s.BindString(11, rec->script_url);
    s.BindInt64(12, rec->ts_ms);
    s.Run();  // best-effort
  }
  std::ignore = transaction.Commit();
}

void JsHookDatabase::InsertKeys(std::vector<mojom::JsCallRecordPtr> rows) {
  if (rows.empty() || !EnsureOpen()) {
    return;
  }
  sql::Transaction transaction(&db_);
  if (!transaction.Begin()) {
    return;
  }
  // OR REPLACE: um re-report da mesma chave (ex.: material chega depois via
  // export async) atualiza a linha.
  static constexpr char kSql[] =
      "INSERT OR REPLACE INTO keys(id,key_type,key_class,algorithm,"
      "has_private_key,extractable,usages,key_size,curve,hash,jwk,raw_b64,"
      "url_host,script_url) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
  for (const mojom::JsCallRecordPtr& rec : rows) {
    std::optional<base::DictValue> parsed =
        base::JSONReader::ReadDict(rec->args_json, base::JSON_PARSE_RFC);
    if (!parsed) {
      continue;
    }
    const base::DictValue& d = *parsed;
    sql::Statement s(db_.GetCachedStatement(SQL_FROM_HERE, kSql));
    s.BindInt64(0, d.FindInt("id").value_or(0));
    BindOptString(s, 1, d, "key_type");
    BindOptString(s, 2, d, "key_class");
    BindOptString(s, 3, d, "algorithm");
    BindOptInt(s, 4, d, "has_private_key");
    BindOptInt(s, 5, d, "extractable");
    BindOptString(s, 6, d, "usages");
    BindOptInt(s, 7, d, "key_size");
    BindOptString(s, 8, d, "curve");
    BindOptString(s, 9, d, "hash");
    BindOptString(s, 10, d, "jwk");
    BindOptString(s, 11, d, "raw_b64");
    s.BindString(12, rec->url_host);
    s.BindString(13, rec->script_url);
    s.Run();  // best-effort
  }
  std::ignore = transaction.Commit();
}

}  // namespace hacker_js_hook
