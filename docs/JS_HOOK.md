# JS Call Hook (#0009) — design

Instrumentar **toda chamada de função JavaScript** em todos os contextos (frames
+ workers) e gravar num **SQLite** no working dir, com: (1) host da URL, (2) URL
do script, (3) stacktrace, (4) todos os parâmetros, (5) retorno, (6) encode de
objetos conhecidos.

> Status: **Estágios 1 e 2 implementados — todas as TUs compilam** (validadas
> com `autoninja <arquivo.cc>^`), aplicados por `customize.py` →
> `customize_js_hook()`:
> - serviço SQLite + Mojo `JsHookRecorder` + prefs (estágio 1);
> - encoder de valores #6 (`renderer/js_hook_encoder.*`);
> - fork do V8: intrinsics `Runtime_HackerBrowserTrace{Enter,Exit}` +
>   prólogo/epílogo no bytecode-generator, atrás de `--hacker_js_hook_trace`;
> - binders dos 4 contextos (frame, service, dedicated, shared worker);
> - collector no Blink (`bindings/core/v8/js_hook_collector.*`): registra o
>   callback, filtra pela allowlist, monta o registro e manda em lote via Mojo;
> - propagação da config: prefs → switches/`--js-flags` em
>   `AppendExtraCommandLineSwitchesFromPrefs`.
>
> Falta: **1b** (página `chrome://settings/hook`) e a **validação em build
> completo** (link + execução real). O deep-parse de cert (X.509/PKCS#12 via
> BoringSSL) e um timer de flush do collector são melhorias aditivas.

## Decisões (confirmadas)

- **Mecanismo = C (fork do V8).** Não há API pública para hook por função (o
  `v8::Isolate::SetFunctionEntryHook` foi removido). Pega até `eval`/código
  gerado. Instrumentação na **geração de bytecode** (não no trampolim em
  assembly), por ser o ponto mais sustentável.
- **Contextos = todos:** main frame, iframes (inclusive cross-origin), Dedicated/
  Shared/Service Workers.

## Arquitetura

```
  RENDERER / WORKER (V8)                         BROWSER PROCESS
  ─────────────────────                          ───────────────
  BytecodeGenerator (fork)                        JsHookRecorder impl
    emite prólogo/epílogo  ──> Runtime intrinsic      │
      %HackerBrowserTrace       (C++ no V8)           │ grava em lote
        │ coleta: fn, args, ret, script, host, stack  ▼
        ▼                                         SQLite (//sql)
    Collector (nosso módulo no renderer)          <working dir>/hacker-js-hook.sqlite
        │ serializa + encode (#6) + filtra host
        ▼  Mojo (batch assíncrono)
    ─────────────────────────────────────────────>  Record(batch)
```

- O **módulo** (nosso código) vive em `src/components/hacker_js_hook/` (overlay
  feito pelo `customize.py` a partir de `components/js_hook/` deste repo).
- O **upstream** é tocado só no mínimo: (a) 1–2 pontos no V8 (emitir as chamadas
  ao intrinsic + registrar o `Runtime_HackerBrowserTrace`), (b) registro do
  binding Mojo em cada tipo de contexto, (c) `deps` de GN. Todos via
  `customize.py` com âncoras verificadas (idempotente, falha ruidosa no sync).

## Estágio 1 — módulo, Mojo e SQLite (buildável/testável isolado)

1. **`.mojom`**: interface renderer→browser.
   ```
   struct JsCallRecord {
     int64 ts_ms;
     string url_host;        // #1
     string script_url;      // #2
     string function_name;
     int32  function_line;
     string stacktrace;      // #3 (JSON de frames)
     string args_json;       // #4 (+ #6)
     string return_json;     // #5
     string context_type;    // frame|iframe|dedicated|shared|service
   };
   interface JsHookRecorder { Record(array<JsCallRecord> batch); };
   ```
2. **Browser service** (`//sql`): abre o DB uma vez, cria o schema, grava em
   lote numa thread própria (writes assíncronos, WAL).
   ```sql
   CREATE TABLE IF NOT EXISTS calls (
     id INTEGER PRIMARY KEY,
     ts INTEGER NOT NULL,
     url_host TEXT, script_url TEXT,
     function_name TEXT, function_line INTEGER,
     stacktrace TEXT, args_json TEXT, return_json TEXT,
     context_type TEXT
   );
   CREATE INDEX IF NOT EXISTS idx_calls_host ON calls(url_host);
   CREATE INDEX IF NOT EXISTS idx_calls_script ON calls(script_url);
   ```
3. **Collector** (renderer): acumula e manda em lote; aplica a **allowlist** e o
   **toggle**.

## Estágio 1b — página no Settings (gerenciar URLs monitoradas)

A allowlist é configurada por uma **página no `chrome://settings`** (não só por
flag), persistida numa **pref** e empurrada aos renderers/workers.

- **Prefs:** `hacker_browser.js_hook.enabled` (toggle global),
  `hacker_browser.js_hook.monitored_urls` (lista de padrões, ex. `*.alvo.com/*`)
  e `hacker_browser.js_hook.export_keys` (exportar material de CryptoKeys
  extraíveis — segredos).
- **UI:** uma subpágina própria em **`chrome://settings/hook`** (WebUI
  Polymer/TS): switch de liga/desliga, campo para adicionar padrão de URL +
  lista com remover, e um switch **"Exportar material de chaves (CryptoKey)"**
  com aviso de que captura segredos. Precisa de: um `settings-hook-page` em
  `chrome/browser/resources/settings/hook_page/`, a rota `HOOK` em
  `router.ts`/`routes`, entrada no menu lateral (`settings_menu`), strings
  (`settings_strings.grdp`) e um handler (`HookHandler`) que lê/escreve as prefs.
- As flags `--hacker-js-hook-allow` e `--hacker-js-hook-export-keys` seguem como
  override/CI.
- **Propagação:** ao mudar a pref, o browser envia a allowlist atual a cada
  contexto (direção browser→renderer do `JsHookRecorder`, ou leitura na criação
  do contexto). O renderer só instrumenta se o host casar — senão o prólogo do
  V8 é no-op barato.
- A flag `--hacker-js-hook-allow="*.a.com,b.com"` continua como override/CI.

> **Local do DB (decidido):** no **macOS**, o padrão é o **home do usuário**
> (`base::DIR_HOME` → `~/hacker-js-hook.sqlite`) — num `.app` o CWD é `/`, então
> "working dir" não serve. A flag `--hacker-js-hook-db=<path>` sobrescreve.
> (Outros SOs: idem home do usuário por padrão.)

## Estágio 2 — instrumentação do V8 (o grande)

- **Onde:** `v8/src/interpreter/bytecode-generator.cc` — no início do corpo de
  cada `FunctionLiteral`, emitir uma chamada ao intrinsic passando a função e os
  parâmetros; em cada ponto de `return` (e no fim implícito), emitir a chamada
  de saída com o valor de retorno.
- **Runtime intrinsic:** `Runtime_HackerBrowserTrace(...)` (`v8/src/runtime/`),
  que repassa ao Collector via uma interface fina (um `v8::Isolate` data slot
  aponta para o nosso objeto no embedder).
- **Dados no C++:**
  - args: lidos do frame/registradores da função.
  - retorno: valor nos pontos de saída.
  - nome/linha: `SharedFunctionInfo`.
  - script URL: `Script::name`/`source_url`.
  - host: do `ExecutionContext`/`SecurityOrigin` do embedder.
  - stacktrace: `v8::StackTrace::CurrentStackTrace` (profundidade limitada).
- **Guardas de performance (obrigatórias):**
  - instrumentação só ativa se o host do contexto casar a **allowlist** (senão o
    prólogo vira no-op barato ou nem é emitido);
  - **toggle** global em runtime (flag + talvez `chrome://`/devtools);
  - limites: profundidade de stack, tamanho/qtd de args serializados,
    amostragem opcional.

## #6 — encode de objetos conhecidos

> Especificação completa (envelope, taxonomia de tipos, limites, ciclos e
> estratégia de implementação): **[JS_HOOK_ENCODER.md](JS_HOOK_ENCODER.md)**.

Serialização em envelope `{"__t":"<tipo>","v":<...>}`. Tipos tratados:
`URL`, `Request`, `Response`, `Headers`, `FormData`, `URLSearchParams`, `Blob`/
`File`, `ArrayBuffer`/`TypedArray`/`DataView` (base64 + metadados), `Date`,
`RegExp`, `Map`/`Set`, `Error`, `Event`, `Node`/`Element` (seletor/outerHTML
curto), `Promise` (estado). Primitivos: diretos. Objetos desconhecidos:
structured-clone raso + nome da classe. Ciclos: marcados (`{"__t":"ref"}`).

## Pontos de toque no upstream (resumo p/ customize.py #0009)

| Arquivo | Mudança |
|---|---|
| `components/hacker_js_hook/*` | **novos** (overlay do nosso módulo) |
| `v8/src/interpreter/bytecode-generator.cc` | emitir prólogo/epílogo |
| `v8/src/runtime/runtime-*.{cc,h}` + `runtime.h` | `Runtime_HackerBrowserTrace` |
| `*/BUILD.gn` (v8, components) | `deps` do módulo |
| registro do binding Mojo (renderer + cada worker) | expor `JsHookRecorder` |
| `chrome/browser/resources/settings/hook_page/*` | **novos** (UI de `chrome://settings/hook`) |
| `settings` route/menu/strings | rota `HOOK`, item no menu, strings |
| `chrome/browser/ui/webui/settings/hook_handler.*` | **novo** handler (lê/escreve a pref) |
| registro de prefs | `hacker_browser.js_hook.{monitored_urls,enabled}` |

## Riscos / abertos

- Perf/volume (mitigado por allowlist+toggle, mas ainda caro).
- Service Workers: ciclo de vida e binding próprios.
- `eval`/`new Function`: cobertos (é no bytecode-gen), mas inflam o volume.
- Merge a cada `make sync`: é a customização mais frágil — manter os âncoras do
  `customize.py` revisados a cada atualização do Chromium/V8.
