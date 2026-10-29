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
├── assets/logo/          # logo.png → ícones do app/.exe/janela/Sobre + arte do .dmg
├── assets/images/        # background_image.png → fundo da New Tab Page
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

## Pré-requisitos

A build do Chromium tem requisitos próprios (ver a documentação oficial por SO).
Em especial:

- **macOS**: exige o **Xcode completo** — as *Command Line Tools* sozinhas não
  bastam. Dois motivos: o `gn gen` chama `xcodebuild -version` (falha com
  `tool 'xcodebuild' requires Xcode`), e a build usa o `actool` (compila o
  *asset catalog* do ícone do `.app`), que **não existe nas CLT**. Instale o
  Xcode e aponte para ele:

  ```sh
  # Opção A — App Store: instale o "Xcode".
  # Opção B — via CLI (precisa do Homebrew):
  #   brew install xcodesorg/made/xcodes && xcodes install --latest

  # Depois, aponte o toolchain e aceite a licença:
  sudo xcode-select -s /Applications/Xcode.app/Contents/Developer
  sudo xcodebuild -license accept
  sudo xcodebuild -runFirstLaunch

  # Xcode 26+ NÃO traz o toolchain Metal por padrão; o ANGLE/Metal do Chromium
  # precisa do compilador `metal` (senão: "missing Metal Toolchain").
  # IMPORTANTE: baixe SEM sudo — com sudo ele vai para o home do root
  # (/var/root) e o build, que roda como você, não consegue montá-lo
  # ("Failed to remount ... permission to view it").
  xcodebuild -downloadComponent MetalToolchain
  xcrun metal --version        # deve imprimir a versão, sem erro
  # Se já baixou com sudo antes, limpe o resíduo do root e rebaixe sem sudo:
  #   sudo rm -rf /var/root/Library/Developer/DVTDownloads
  #   xcodebuild -downloadComponent MetalToolchain
  # Se persistir "Failed to remount", reinicie o Mac e repita.

  # Verifique (deve imprimir a versão, sem erro):
  xcodebuild -version
  ```

  **Macs Intel (x86_64):** o **Xcode 27+ é só Apple Silicon** (`xcodebuild` dá
  `Bad CPU type in executable`). Use o **Xcode 26.6** (último universal) — o
  Chromium 159 já seleciona o SDK universal (26.5) quando o Xcode é < 27:

  ```sh
  xcodes install 26.6 && xcodes select 26.6
  ```

- **Todos os SOs**: Python 3, Git e ~100 GB livres para o checkout + build.
  O `depot_tools` é baixado pelo `make bootstrap` (não precisa instalar à parte).

## Primeiros passos

```sh
make bootstrap     # depot_tools + `fetch chromium` → popula ./src (dezenas de GB)
make local         # compila SÓ este SO/arquitetura, em ./dist (mais rápido p/ testar)
make all           # compila o que ESTE host suporta (ex.: macOS x64 + arm64)
make help          # lista todos os alvos
```

> ⏱️ A **primeira** compilação do Chromium leva **horas** (é o navegador
> inteiro) e usa ~100 GB. As seguintes são incrementais — o `siso` reaproveita o
> que já compilou. Se o build parar por falta de um componente do Xcode (ex.:
> *Metal Toolchain*), resolva pelos **Pré-requisitos** acima e rode `make local`
> de novo: ele **retoma de onde parou**, não recompila tudo.

## Plataformas e arquiteturas

`make all` gera o que o **host atual** consegue — o Chromium, ao contrário de um
app Qt, **não** cross-compila todas as plataformas de uma só máquina:

| SO | Artefato | Onde compila | Arquiteturas |
| -- | -------- | ------------ | ------------ |
| **macOS** | `.dmg` (com `.app` nativo assinado) | só num Mac | `x64`, `arm64` |
| **Linux** | `.tar.gz` | host Linux (arm64 por cross do x64) | `x64`, `arm64` |
| **Windows** | `.zip` + `mini_installer` | Windows nativo, ou cross do Linux | `x64`, `arm64` |

Alvos individuais: `make mac-arm64`, `make linux-x64`, `make win-x64`, etc.

**Todas as plataformas:** não há como cross-compilar os 3 SOs num host só
(macOS só compila em macOS). A build completa sai da **CI**:
[`.github/workflows/build.yml`](.github/workflows/build.yml) tem uma matriz com
um runner **nativo** por SO/arquitetura, cada um chamando `make <alvo>`. Ela
dispara **ao publicar uma Release** no GitHub e anexa os instaladores à própria
Release. Requer **runners self-hosted** (o Chromium não cabe nos hospedados do
GitHub) com os labels de `runs-on`.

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
