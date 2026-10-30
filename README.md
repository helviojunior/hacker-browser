# Hacker Browser

Um **Chromium customizado** voltado para **pesquisa de segurança e testes de
intrusão (pentest) autorizados**. Este repositório **não** guarda o fonte do
Chromium (ele é baixado pelo `depot_tools`); guarda o **ferramental de build e
empacotamento** e o **registro das customizações** aplicadas ao navegador.

## Objetivo

Fornecer um navegador de instrumentação local para analisar páginas que o
operador **tem autorização** para testar. Além do rebranding (nome, ícone,
New Tab Page), o Hacker Browser agrega recursos pensados para esse fim — todos
documentados em [`docs/CUSTOM.md`](docs/CUSTOM.md):

- **Hook de chamadas JavaScript** (`chrome://settings/hook`): captura chamadas,
  argumentos e retornos de funções da página em um banco SQLite, com
  *allowlist* de hosts, *exclusion-list* de ruído de DOM/render e extração
  opcional de material criptográfico. Ver [`docs/JS_HOOK.md`](docs/JS_HOOK.md).
- **Extensão de proxy embutida**, habilitada e fixada na barra por padrão.
- **Opções de teste** que deliberadamente relaxam verificações de transporte
  (certificados/HSTS) para inspeção de tráfego.

> ⚠️ Vários recursos tornam o navegador **intencionalmente inseguro** e/ou
> **extraem segredos** que a página manipula. Isso é proposital e serve
> **exclusivamente** para testes de segurança autorizados. Não use contra
> sistemas que você não tem permissão para testar.

## Estrutura do repositório

```
.
├── Makefile              # orquestra bootstrap, build e empacotamento
├── VERSION               # versão do produto (nome dos artefatos)
├── BRAND                 # nome de exibição do produto
├── BUILD.md              # COMO COMPILAR (por SO/arquitetura)
├── src/                  # checkout do Chromium (NÃO versionado; `make bootstrap`)
├── dist/                 # instaladores gerados (.dmg / .tar.gz / .zip)
├── assets/logo/          # logo.png → ícones do app/.exe/janela/Sobre + arte do .dmg
├── assets/images/        # background_image.png → fundo da New Tab Page
├── components/           # módulos de customização (ex.: js_hook) copiados p/ o src
├── docs/
│   ├── CUSTOM.md         # registro de TODAS as customizações do navegador
│   ├── JS_HOOK.md        # desenho do hook de chamadas JS
│   └── JS_HOOK_ENCODER.md
└── packaging/
    ├── build.sh          # gn gen + autoninja para um alvo <os> <cpu>
    ├── customize.py      # (re)aplica as customizações no fonte em ./src
    ├── gn/args.gn        # argumentos GN base (customizações de build)
    ├── linux/package.sh  # → dist/*.tar.gz
    ├── windows/package.sh# → dist/*.zip (+ mini_installer)
    └── macos/            # → dist/*.dmg (art.py, dmg.py, package.sh, Dockerfile)
```

## Como compilar

O procedimento de build — pré-requisitos, passo a passo por **SO/arquitetura**
(macOS, Linux e Windows, inclusive **cross-compile via Docker**) e a matriz de
CI — está em **[`BUILD.md`](BUILD.md)**.

Atalho para quem já tem o ambiente pronto:

```sh
make bootstrap     # depot_tools + fonte do Chromium em ./src (gigante; uma vez)
make local         # compila SÓ este SO/arquitetura (build DEV rápido)
make help          # lista todos os alvos
```

## Customizações

Toda alteração no fonte do Chromium **deve** ser registrada em
[`docs/CUSTOM.md`](docs/CUSTOM.md) — é o que permite reaplicá-las
(`packaging/customize.py`) após cada `make sync` (atualização do upstream).
Customizações de **build** (flags GN) ficam em
[`packaging/gn/args.gn`](packaging/gn/args.gn).
