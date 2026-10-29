# Hacker Browser

Compilador de um **Chromium customizado**. Este repositório não guarda o fonte
do Chromium (ele é baixado pelo `depot_tools`); guarda o **ferramental de
build e empacotamento** e o **registro das customizações** aplicadas ao
navegador.

## Estrutura

```
.
├── Makefile              # orquestra bootstrap, build e empacotamento
├── VERSION               # versão do produto (nome dos artefatos)
├── src/                  # checkout do Chromium (NÃO versionado; `make bootstrap`)
├── dist/                 # instaladores gerados (.dmg / .tar.gz / .zip)
├── assets/logo/          # logo.png opcional (usado na arte do .dmg)
├── docs/
│   └── CUSTOM.md         # registro de TODAS as customizações do navegador
└── packaging/
    ├── build.sh          # gn gen + autoninja para um alvo <os> <cpu>
    ├── gn/args.gn        # argumentos GN base (customizações de build)
    ├── linux/package.sh  # → dist/*.tar.gz
    ├── windows/package.sh# → dist/*.zip (+ mini_installer)
    └── macos/            # → dist/*.dmg  (mesma mecânica do ../photo_indexer)
        ├── art.py        #   arte (ícone/fundo) desenhada em código
        ├── dmg.py        #   monta o .dmg sem hdiutil (libdmg-hfsplus)
        ├── package.sh    #   .app (do build) → .dmg
        └── Dockerfile    #   builder do .dmg
```

## Primeiros passos

```sh
make bootstrap     # depot_tools + `fetch chromium` → popula ./src (dezenas de GB)
make all           # compila o que ESTE host suporta, em ./dist
make help          # lista todos os alvos
```

## Plataformas e arquiteturas

`make all` gera o que o **host atual** consegue — o Chromium, ao contrário de um
app Qt, **não** cross-compila todas as plataformas de uma só máquina:

| SO | Artefato | Onde compila | Arquiteturas |
| -- | -------- | ------------ | ------------ |
| **macOS** | `.dmg` (com `.app` nativo assinado) | só num Mac | `x64`, `arm64` |
| **Linux** | `.tar.gz` | host Linux (arm64 por cross do x64) | `x64`, `arm64` |
| **Windows** | `.zip` + `mini_installer` | Windows nativo, ou cross do Linux | `x64`, `arm64` |

Alvos individuais: `make mac-arm64`, `make linux-x64`, `make win-x64`, etc.
Para builds de todas as plataformas, use uma matriz de CI (um runner por SO).

### macOS: `.app` e `.dmg`

O build do Chromium no macOS já produz o `Chromium.app` (assinado). O `.dmg` é
montado **exatamente como no `../photo_indexer`**: `packaging/macos/dmg.py` cria
um volume HFS+ com `mkfs.hfsplus` + `libdmg-hfsplus` (sem `hdiutil`), desenha a
janela "arraste para Aplicativos" (`art.py`) e comprime em UDZO — tudo dentro de
um container (`packaging/macos/Dockerfile`). Confira a arte sem compilar nada:

```sh
make preview-dmg       # PNGs em .cache/dmg-preview
```

Coloque um `assets/logo/logo.png` (fundo transparente) para usar o seu logo; sem
ele, uma marca-placeholder é desenhada.

## Customizações

Toda alteração no fonte do Chromium **deve** ser registrada em
[`docs/CUSTOM.md`](docs/CUSTOM.md) — é o que permite replicá-las após cada
`make sync` (atualização do upstream). Customizações de build ficam em
[`packaging/gn/args.gn`](packaging/gn/args.gn).
