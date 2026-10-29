# components/js_hook — módulo do JS Call Hook (#0009)

Código **auto-contido** do hook de chamadas JavaScript (ver
[`../../docs/JS_HOOK.md`](../../docs/JS_HOOK.md) para o design). Fica aqui, no
repositório, e o `packaging/customize.py` faz o **overlay** para
`src/components/hacker_js_hook/` a cada build/`make sync`, além de aplicar os
poucos engates no upstream (V8 + registro Mojo + `deps` de GN).

Manter o grosso da lógica aqui (e só âncoras mínimas no fonte do Chromium) é o
que torna essa customização — a mais invasiva do projeto — sobrevivível a
atualizações do Chromium/V8.

## Layout previsto

```
components/js_hook/
├── README.md
├── mojom/
│   └── js_hook.mojom          # JsHookRecorder (renderer → browser)
├── browser/
│   ├── js_hook_recorder_impl.*# recebe lotes e grava no SQLite (//sql)
│   └── js_hook_database.*     # abre/migra o schema; writes assíncronos (WAL)
├── renderer/
│   ├── js_hook_collector.*    # acumula, aplica allowlist/toggle, manda em lote
│   └── js_hook_encoder.*      # #6: encode de objetos conhecidos
├── common/
│   ├── js_hook_switches.*     # --hacker-js-hook-db, --hacker-js-hook-allow
│   └── js_hook_prefs.*        # hacker_browser.js_hook.{monitored_urls,enabled}
├── settings/                  # UI de chrome://settings/hook (overlay p/ resources)
│   ├── hook_page.ts / .html.ts / .css
│   └── hook_handler.*         # browser-side (lê/escreve a pref)
└── v8/                        # fragmentos aplicados no V8 (estágio 2)
    ├── bytecode_generator.inc # prólogo/epílogo por FunctionLiteral
    └── runtime_trace.inc      # Runtime_HackerBrowserTrace
```

> O DB fica em `~/hacker-js-hook.sqlite` (home do usuário) por padrão no macOS;
> `--hacker-js-hook-db` sobrescreve. As URLs monitoradas são geridas em
> **`chrome://settings/hook`** (pref), com `--hacker-js-hook-allow` como override.

## Estágios

1. **Módulo + Mojo + SQLite** (buildável/testável isolado): schema, serviço no
   browser, collector e encoder.
2. **Instrumentação do V8** (o grande): bytecode-generator + runtime intrinsic.
   Só validável num build real.

Nada aqui é versionado dentro de `src/` — o canônico é este diretório.
