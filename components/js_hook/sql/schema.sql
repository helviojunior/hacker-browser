-- Schema do JS Call Hook (#0009). Referência — o schema é aplicado em C++ por
-- js_hook_database.cc (sql::Database). Ver docs/JS_HOOK.md.
--
-- DB padrão: ~/hacker-js-hook.sqlite (home do usuário no macOS);
-- --hacker-js-hook-db=<path> sobrescreve.

PRAGMA journal_mode = WAL;        -- writes não bloqueiam leituras
PRAGMA synchronous  = NORMAL;

CREATE TABLE IF NOT EXISTS calls (
  id            INTEGER PRIMARY KEY,
  ts            INTEGER NOT NULL,   -- epoch ms
  url_host      TEXT,               -- #1 host do contexto
  script_url    TEXT,               -- #2 URL do script da função
  function_name TEXT,
  function_line INTEGER,
  stacktrace    TEXT,               -- #3 JSON (frames)
  args_json     TEXT,               -- #4 JSON (+ #6 encode de objetos conhecidos)
  return_json   TEXT,               -- #5 JSON
  context_type  TEXT                -- frame|iframe|dedicated|shared|service
);

CREATE INDEX IF NOT EXISTS idx_calls_host   ON calls(url_host);
CREATE INDEX IF NOT EXISTS idx_calls_script ON calls(script_url);
CREATE INDEX IF NOT EXISTS idx_calls_ts     ON calls(ts);

-- Tabela crypto (#0009): uma linha por operação de WebCrypto (crypto.subtle.*).
-- Alimentada pelo hook de funções nativas. `flow` é o sentido:
--   enc|dec|sign|verify|digest|derive|wrap|unwrap.
-- id_handshake = id da CHAVE usada (correlaciona com keys.id); 0 p/ ops sem
-- chave (digest). Para encrypt: clear_text=entrada, cipher_data=saída; para
-- decrypt: cipher_data=entrada, clear_text=saída.
CREATE TABLE IF NOT EXISTS crypto (
  id             INTEGER PRIMARY KEY AUTOINCREMENT,
  id_handshake   INTEGER NOT NULL,              -- = keys.id (0 = sem chave)
  algorithm      TEXT NOT NULL,                 -- AES-GCM, RSA-OAEP, ...
  init_key       TEXT NOT NULL,                 -- ref da chave ("key#<id>"/"none")
  iv             TEXT NULL,                     -- base64 (iv/counter/nonce)
  hashcode       TEXT NULL,                     -- hash do algoritmo (SHA-256...)
  flow           TEXT NULL,                     -- enc|dec|sign|verify|digest|...
  key            TEXT NULL,                     -- material (vive em keys; join)
  clear_text     TEXT NULL,                     -- texto claro (se imprimível)
  clear_text_b64 TEXT NULL,                     -- texto claro em base64
  cipher_data    TEXT NULL,                     -- cifra/saída em base64
  status         TEXT NULL DEFAULT ('open'),
  created_date   datetime NOT NULL DEFAULT (datetime('now','localtime')),
  url_host       TEXT, script_url TEXT, ts INTEGER
);
CREATE INDEX IF NOT EXISTS idx_crypto_hs ON crypto(id_handshake);

-- Tabela keys (#0009): metadados e material de CryptoKeys. Só é populada com o
-- "Export Key material" (export_keys) LIGADO. id = id da chave (= id_handshake
-- na tabela crypto). has_private_key=1 p/ chaves private/secret. Material:
-- raw_b64 (chaves simétricas/raw) ou jwk (assimétricas), quando disponível
-- (chave importada de bytes/JWK, ou extractable via export).
CREATE TABLE IF NOT EXISTS keys (
  id              INTEGER PRIMARY KEY,
  key_type        TEXT,                 -- public|private|secret
  key_class       TEXT,                 -- RSA|AES|EC|HMAC|EdDSA|KDF|...
  algorithm       TEXT,                 -- AES-GCM, RSASSA-PKCS1-v1_5, ...
  has_private_key INTEGER,              -- 1 se contém segredo
  extractable     INTEGER,
  usages          TEXT,                 -- encrypt,decrypt,sign,...
  key_size        INTEGER,              -- modulusLength / length (bits)
  curve           TEXT,                 -- namedCurve (EC)
  hash            TEXT,                 -- hash associado
  jwk             TEXT,                 -- material em JWK (JSON)
  raw_b64         TEXT,                 -- material cru em base64
  url_host        TEXT, script_url TEXT,
  created_date    datetime NOT NULL DEFAULT (datetime('now','localtime'))
);
