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
