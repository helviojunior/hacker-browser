# Compilando o Hacker Browser

Este documento descreve como compilar o Hacker Browser (um Chromium
customizado, base **159.0.8132.0**) por **SO/arquitetura**. Para o objetivo do
projeto e a lista de customizações, veja o [`README.md`](README.md) e
[`docs/CUSTOM.md`](docs/CUSTOM.md).

## A realidade do Chromium (leia primeiro)

Ao contrário de um app comum, o **Chromium não cross-compila para todos os SOs
a partir de um único host**. Cada SO compila no seu próprio host — ou num runner
de CI, um por plataforma:

| SO | Artefato | Onde compila | Arquiteturas |
| -- | -------- | ------------ | ------------ |
| **macOS** | `.dmg` (com `.app` nativo assinado) | **só num Mac** | `x64`, `arm64` |
| **Linux** | `.tar.gz` | host Linux (arm64 por cross do x64) | `x64`, `arm64` |
| **Windows** | `.zip` + `mini_installer` | Windows nativo, **ou** cross a partir do Linux | `x64`, `arm64` |

- **macOS** só compila em macOS (precisa do Xcode/`actool`).
- **Linux→Windows** cross-compila, mas exige **empacotar a toolchain MSVC a
  partir de uma máquina Windows** (a toolchain interna do Google não é pública —
  ver [§ Windows via Docker/Linux](#windows-b-cross-compile-via-dockerlinux)).
- A build **completa das 3 plataformas** sai da **CI** (ver [§ CI](#ci-todas-as-plataformas)).

Por isso `make all` monta só o que o **host atual** suporta e avisa o resto.

## Requisitos comuns a todos os SOs

- **Python 3**, **Git** e **~100 GB livres** (checkout + build). Use **NTFS** no
  Windows (FAT32 falha: alguns packfiles do Git passam de 4 GB).
- **Dependências Python do host** (só **Pillow**, para ícones/NTP) — listadas em
  [`packaging/requirements.txt`](packaging/requirements.txt) e instaladas
  automaticamente pelo `make bootstrap`/`make pydeps` e pelos builds
  (`packaging/build.sh` e `build.ps1` só instalam se faltar). Manual:
  `make pydeps` ou `python3 -m pip install -r packaging/requirements.txt`.
- **RAM:** mínimo 8 GB; **>16 GB recomendado** (64 GB "não é exagero" para links
  rápidos).
- O **`depot_tools`** (traz `gn`, `autoninja`/`siso`, `gclient`, `fetch`) é
  baixado pelo `make bootstrap` em `./.depot_tools` — **não** precisa instalar à
  parte. (No Windows nativo, você o clona manualmente; ver abaixo.)
- A **primeira** compilação leva **horas** (é o navegador inteiro). As seguintes
  são incrementais — o `siso` reaproveita o que já compilou e **retoma de onde
  parou**.

## Fluxo geral (Makefile)

```sh
make bootstrap     # depot_tools + `fetch chromium` → popula ./src (dezenas de GB)
make local         # compila SÓ este SO/arquitetura (build DEV rápido; ver abaixo)
make all           # compila o que ESTE host suporta (ex.: macOS x64 + arm64)
make <alvo>        # alvo explícito: mac-x64 mac-arm64 linux-x64 linux-arm64 win-x64 win-arm64
make sync          # atualiza o checkout (gclient sync -D)
make customize     # (re)aplica as customizações no fonte em ./src
make help          # lista todos os alvos
```

- **`make local` é o build de desenvolvimento** e usa o **modo FAST por padrão**
  (component build + `sccache` se presente): relinks incrementais em segundos.
  Os builds de release/CI (`make all`, `make mac-x64`, …) usam component **off**
  (framework monolítico). Força o modo lento com `FAST=0 make local`.
- `make bootstrap` aceita **`NO_HISTORY=1`** para um checkout raso (~metade do
  download; suficiente para compilar a última versão).
- Toda build roda `packaging/customize.py` antes do `autoninja` (reaplica as
  customizações; pule com `SKIP_CUSTOMIZE=1`).

---

## macOS (`.dmg`) — só num Mac

Gera `x64` e `arm64` (ambos num Mac, via `target_cpu`). O build produz o
`Chromium.app` assinado; o `.dmg` é montado num container
(`packaging/macos/Dockerfile` + `libdmg-hfsplus`, sem `hdiutil`).

### Pré-requisitos (macOS)

O build exige o **Xcode completo** — as *Command Line Tools* sozinhas **não**
bastam (o `gn gen` chama `xcodebuild -version`; a build usa o `actool`, que não
existe nas CLT).

```sh
# Opção A — App Store: instale o "Xcode".
# Opção B — via CLI (precisa do Homebrew):
#   brew install xcodesorg/made/xcodes && xcodes install --latest

# Aponte o toolchain e aceite a licença:
sudo xcode-select -s /Applications/Xcode.app/Contents/Developer
sudo xcodebuild -license accept
sudo xcodebuild -runFirstLaunch

# Xcode 26+ NÃO traz o toolchain Metal por padrão; o ANGLE/Metal do Chromium
# precisa do compilador `metal` (senão: "missing Metal Toolchain").
# IMPORTANTE: baixe SEM sudo — com sudo ele vai para o home do root (/var/root)
# e o build, que roda como você, não consegue montá-lo ("Failed to remount").
xcodebuild -downloadComponent MetalToolchain
xcrun metal --version        # deve imprimir a versão, sem erro
# Se já baixou com sudo antes, limpe o resíduo do root e rebaixe sem sudo:
#   sudo rm -rf /var/root/Library/Developer/DVTDownloads
#   xcodebuild -downloadComponent MetalToolchain
# Se persistir "Failed to remount", reinicie o Mac e repita.

xcodebuild -version          # confirma (deve imprimir a versão, sem erro)
```

**Macs Intel (x86_64):** o **Xcode 27+ é só Apple Silicon** (`xcodebuild` dá
`Bad CPU type in executable`). Use o **Xcode 26.6** (último universal) — o
Chromium 159 seleciona o SDK universal (26.5) quando o Xcode é < 27:

```sh
xcodes install 26.6 && xcodes select 26.6
```

O `.dmg` é montado num container, então também é preciso o **Docker** (o
Makefile já adiciona `/Applications/Docker.app/...` ao PATH).

### Build (macOS)

```sh
make bootstrap           # uma vez
make local               # build DEV do host (mac-<arch> em modo FAST)
# ou release, por arquitetura:
make mac-x64
make mac-arm64
```

Confira a arte do `.dmg` sem compilar o navegador:

```sh
make preview-dmg         # PNGs em .cache/dmg-preview
```

Coloque um `assets/logo/logo.png` (fundo transparente) para usar o seu logo; sem
ele, uma marca-placeholder é desenhada. Os artefatos saem em `./dist`.

---

## Linux (`.tar.gz`)

`x64` compila nativo num host Linux; `arm64` sai por **cross a partir do host
x64** (a toolchain vem no checkout).

### Pré-requisitos (Linux)

- As dependências de build do próprio Chromium. Após o `make bootstrap`, rode o
  script oficial a partir do checkout (uma vez; precisa de `sudo`):

  ```sh
  ./src/build/install-build-deps.sh                 # x64
  ./src/build/install-build-deps.sh --arm           # também libs de cross p/ arm64
  ```

- `zip`/`tar` no PATH (para o empacotamento).

### Build (Linux)

```sh
make bootstrap           # uma vez
make local               # build DEV do host (linux-<arch> em modo FAST)
# ou release, por arquitetura:
make linux-x64
make linux-arm64         # cross a partir de um host x64
```

Artefatos em `./dist/<pkg>-<versao>-linux-<cpu>.tar.gz`.

### Linux via Docker (a partir de OUTRO SO, ex.: macOS)

Sem um host Linux à mão, dá para compilar o alvo Linux **num container Docker**
neste próprio host (Mac/Windows). Comando único:

```sh
./packaging/linux/docker-build.sh x64      # ou:  make linux-docker
```

- O checkout do Chromium, o `depot_tools` e a saída de build ficam em
  **`./linux_build`** (bind-mount **persistente** → `/work` no container), então
  re-execuções são **incrementais** e ocupam o disco do **host** (não a VM do
  Docker). O artefato sai em `./dist`.
- A **1ª execução** baixa dezenas de GB e compila por **horas**. Rode com log:
  `./packaging/linux/docker-build.sh x64 2>&1 | tee linux_build/build.log`.
- `FAST=1 ./packaging/linux/docker-build.sh` usa component build (DEV, link
  rápido). `IMAGE=...`/`PKG_NAME=...`/`GN_ARGS=...` são repassados ao build.
- Dê **RAM suficiente** ao Docker Desktop (≥ 16 GB; o link final do `chrome`
  com component off é pesado) — Settings → Resources.
- Peças: [`Dockerfile`](packaging/linux/Dockerfile) (imagem builder enxuta),
  [`docker-build.sh`](packaging/linux/docker-build.sh) (orquestra no host) e
  [`in-container-build.sh`](packaging/linux/in-container-build.sh) (checkout +
  `customize.py` + `build.sh` + `package.sh`, dentro do container).

---

## Windows (`.zip` + `mini_installer`)

Há dois caminhos: **(A) numa máquina Windows nativa** (recomendado — mais
simples e produz `chrome.exe` + `mini_installer.exe` completos) e **(B)
cross-compile a partir do Linux/Docker** (exige um passo one-time **numa máquina
Windows** para empacotar a toolchain MSVC).

> **Nota de versão (importante):** a base deste projeto —
> **Chromium 159.0.8132.0** (ver [`CHROMIUM_VERSION`](CHROMIUM_VERSION)) — já
> exige **Visual Studio 2026 (≥18.0.0)** e a **Windows 11 SDK 10.0.28000.2270**.
> Isso é afirmado pelo próprio fonte em `src/build/vs_toolchain.py`
> (`SDK_VERSION = '10.0.28000.0'`, comentário "VS 2026 18 with 10.0.28000.2270
> SDK"). ⚠️ O VS 2026 instala por padrão a SDK **10.0.26100** — você precisa
> adicionar a **10.0.28000** explicitamente, senão o `gn gen` falha com
> `include\10.0.28000.0\um does not exist`. Para outra versão de Chromium,
> confira o `SDK_VERSION` do checkout (o `build.ps1 -CheckOnly` faz essa
> verificação automaticamente).

### Windows (A): máquina Windows nativa

> 🚀 **Atalho:** o script [`packaging/windows/build.ps1`](packaging/windows/build.ps1)
> cobre o fluxo no Windows — inclusive o **bootstrap** (`make bootstrap` é só
> Unix). Depois de instalar o VS + SDK (passos 1–2):
>
> ```powershell
> .\packaging\windows\build.ps1 -Bootstrap          # clona depot_tools + fetch chromium (horas, ~100 GB)
> .\packaging\windows\build.ps1 -CheckOnly          # só verifica a toolchain
> .\packaging\windows\build.ps1 -Cpu x64            # verifica, compila E empacota (.zip + setup.exe em dist\)
> .\packaging\windows\build.ps1 -Cpu x64 -NoPackage # só compila (sem empacotar)
> .\packaging\windows\build.ps1 -Cpu arm64 -Fast    # build DEV (component) p/ arm64
> ```
>
> O empacotamento (`.zip` portátil **+** `setup.exe`/instalador em `dist\`) roda
> por **padrão** ao final do build; use `-NoPackage` para só compilar. (A flag
> antiga `-Package` virou no-op, aceita por compatibilidade.)
>
> `-Bootstrap` e o build podem ser encadeados: `... -Bootstrap -Cpu x64` faz
> tudo de ponta a ponta. Aceita `-NoHistory` para um checkout raso.

Passo a passo completo, do zero, num Windows 10/11 x64 (ou arm64).

**1. Visual Studio 2022 (≥17.0.0)** — a Community Edition serve. O Chromium
compila com `clang-cl`, mas ainda precisa dos headers/libs/ferramentas do VS.
Instale a workload C++ e o ATL/MFC (não-interativo, a partir do instalador):

```bat
PATH_TO_INSTALLER.EXE ^
  --add Microsoft.VisualStudio.Workload.NativeDesktop ^
  --add Microsoft.VisualStudio.Component.VC.ATLMFC ^
  --includeRecommended
```

Para **Windows on ARM64**, adicione também:
`Microsoft.VisualStudio.Component.VC.Tools.ARM64` e
`Microsoft.VisualStudio.Component.VC.MFC.ARM64`.

**2. Windows 11 SDK + Debugging Tools** — a base 159.0.8132.0 exige a **Windows
11 SDK `10.0.28000.2270`** (ver a nota de versão acima). Instale essa versão
**completa** (não só as Debugging Tools) — standalone pela Microsoft ou pela VS
Installer (componente individual `Microsoft.VisualStudio.Component.Windows11SDK.28000`).
O VS 2026 traz a `10.0.26100` por padrão, que **não** basta.

As **"Debugging Tools for Windows" são OBRIGATÓRIAS** (o Chrome usa PDBs com
*large pages*). Se a SDK já estiver instalada sem elas:

```
Painel de Controle → Programas e Recursos → "Windows Software Development Kit [versão]"
  → Alterar → marque "Debugging Tools for Windows" → Alterar/Modify.
```

> ARM64: o diretório `Debuggers\x64` **não** é instalado no Windows ARM64 —
> copie-o de outra máquina.
> Windows 1909 ou anterior: uma SDK 26100+ pode dar erro de D3D; nesse caso use
> o `d3dcompiler_47.dll` da SDK 22621.

**3. depot_tools e variáveis de ambiente.** Baixe o `depot_tools` e coloque-o
**no início** do `PATH` (antes de qualquer outro Python/Git):

```bat
cd C:\src
git clone https://chromium.googlesource.com/chromium/tools/depot_tools.git
set PATH=C:\src\depot_tools;%PATH%
where python3                         :: deve apontar para o python3.bat do depot_tools

:: Usa o Visual Studio LOCAL em vez da toolchain interna do Google:
set DEPOT_TOOLS_WIN_TOOLCHAIN=0
set vs2022_install=C:\Program Files\Microsoft Visual Studio\2022\Community
```

Ajustes recomendados:

- Desative os **App Execution Aliases** de `python.exe`/`python3.exe`
  (Configurações → "Gerenciar aliases de execução de aplicativos").
- `git config --global core.autocrlf false` e `core.filemode false`
  (e opcionalmente `core.longpaths true`).
- Rode `gclient` uma vez pelo **cmd.exe** (não PowerShell) para fazer o bootstrap
  das ferramentas.

**4. Buscar o fonte** (o Hacker Browser versiona só o ferramental; o fonte do
Chromium é baixado). No Windows, use o `-Bootstrap` do script (o `make
bootstrap` é só Unix) — ele clona o `depot_tools` (se faltar), roda o `gclient`
e faz o `fetch` dentro de `.\src`:

```powershell
.\packaging\windows\build.ps1 -Bootstrap          :: use -NoHistory p/ um checkout raso (mais rápido)
```

Ou manualmente, se preferir controlar os passos:

```bat
fetch --nohooks chromium  :: cria .\src e o .gclient; ~1h+ numa conexão rápida
gclient runhooks
:: se um sub-repo falhar:  gclient sync
```

> O `-Bootstrap` já **fixa o checkout na tag** de [`CHROMIUM_VERSION`](CHROMIUM_VERSION)
> (159.0.8132.0), igual ao Mac. Para fazer à mão:
> `git fetch --tags && git checkout -f tags/159.0.8132.0` e, da raiz,
> `gclient sync -D --with_branch_heads --with_tags`.

**5. Aplicar as customizações do Hacker Browser.** Copie este repositório para
dentro/ao lado do checkout e rode o patcher sobre o `src` (ele é idempotente):

```bat
python packaging\customize.py
```

**6. `gn gen` + build.** O `mini_installer` é o instalador; `chrome` é o
navegador:

```bat
gn gen out\win-x64 --args="is_debug=false is_component_build=false target_os=\"win\" target_cpu=\"x64\" symbol_level=0 blink_symbol_level=0 enable_nacl=false"
autoninja -C out\win-x64 chrome mini_installer
out\win-x64\chrome.exe          :: roda
```

> Para iteração rápida (DEV), use `is_component_build=true` e `symbol_level=1`.
> As flags base do projeto estão em
> [`packaging/gn/args.gn`](packaging/gn/args.gn).

**7. Empacotar** (opcional — gera o `.zip` portátil + o `setup.exe` em `dist/`).
Num shell POSIX (Git Bash/MSYS) com `zip` no PATH e as variáveis do Makefile
exportadas:

```sh
SRC=.../src DIST=.../dist PKG_NAME=hacker-browser VERSION=$(cat VERSION) \
  sh packaging/windows/package.sh x64
```

Isso produz `dist/hacker-browser-<versao>-windows-x64.zip` e, se o
`mini_installer.exe` existir, `...-windows-x64-setup.exe`.

### Windows (B): cross-compile via Docker/Linux

Compilar o alvo Windows num host **Linux** (inclusive dentro de um container
Docker) **funciona** e gera `chrome.exe` + `mini_installer` — **mas** depende de
um detalhe incontornável:

> ⚠️ **A toolchain MSVC empacotada do Google NÃO é pública.** Googlers recebem a
> SDK automaticamente no `gclient sync`; **todo mundo mais precisa empacotar a
> própria toolchain a partir de uma máquina Windows real** (com VS + SDK
> instalados). Ou seja: o cross-compile **não elimina** a necessidade de um
> Windows — ele só move o Windows para um passo **one-time** de empacotamento.

**Passo 1 — NA MÁQUINA WINDOWS (uma vez): empacotar a toolchain.** Com o VS e a
SDK já instalados (ver Windows (A), passos 1–2):

```bat
cd path\to\depot_tools\win_toolchain
python package_from_installed.py 2022 -w 10.0.22621.0
:: <ano do VS> e -w <versão da SDK>; use --noarm se não tiver os componentes ARM64.
:: Saída: um arquivo  <hash>.zip
```

Copie esse `<hash>.zip` para o host Linux/container e coloque-o num **diretório**
(o "base url" aponta para o diretório que **contém** o zip; um caminho simples
basta, não precisa de `file://`).

**Passo 2 — NO HOST LINUX/CONTAINER: apontar e sincronizar.**

```sh
# Dependências de build do Chromium no container (Debian/Ubuntu):
./src/build/install-build-deps.sh

# Aponta para a toolchain empacotada:
export DEPOT_TOOLS_WIN_TOOLCHAIN_BASE_URL=/caminho/para/o/diretorio-do-zip
export GYP_MSVS_HASH_<toolchain_hash>=<hash>
#   o <hash> é o nome do zip; o <toolchain_hash> (desired_hash) aparece na saída
#   do hook ao rodar `gclient sync` com a BASE_URL setada, e está hardcoded em
#   src/build/vs_toolchain.py.

# Habilita as deps de Windows no checkout: adicione 'win' ao .gclient
#   target_os = ['win']            (ou acrescente 'win' à lista existente)
gclient sync        # roda src/build/vs_toolchain.py update --force
```

**Passo 3 — `gn gen` + build (no Linux):**

```sh
gn gen out/gnwin --args='is_debug=false is_component_build=false target_os="win" target_cpu="x64" symbol_level=0 blink_symbol_level=0 enable_nacl=false'
# Em host Linux ARM, acrescente target_cpu="x64".
autoninja -C out/gnwin chrome mini_installer
```

**Limitações conhecidas do cross-build** (documentadas pelo upstream):

- O `mini_installer` cross **não** embute os PDBs → stack traces não
  simbolizam corretamente.
- Arquivos `.asm` são *stubbed* → **o Crashpad não reporta crashes**.
- **NaCl é desabilitado** e não pode ser religado em cross-build (já desligamos
  em `args.gn`, então sem impacto aqui).
- Em host **macOS**, cross p/ Windows não faz build de 32 bits; RBE só funciona
  em host Linux.

Para rodar/testar o `chrome.exe` e o `mini_installer.exe` gerados, copie-os para
uma máquina Windows.

---

## CI (todas as plataformas)

Não há como cross-compilar os **3 SOs num host só** (macOS só em macOS). A build
completa sai da **CI**:
[`.github/workflows/build.yml`](.github/workflows/build.yml) tem uma matriz com
um runner **nativo** por SO/arquitetura, cada um chamando `make <alvo>`. Ela
dispara **ao publicar uma Release** no GitHub e anexa os instaladores à própria
Release.

> Requer **runners self-hosted** (o Chromium não cabe nos runners hospedados do
> GitHub) com os labels de `runs-on` correspondentes.

---

## Variáveis e flags úteis

| Variável / flag | Efeito |
| --------------- | ------ |
| `FAST=0 make local` | build DEV lento (component off, igual ao release) |
| `NO_HISTORY=1 make bootstrap` | checkout raso (download menor/mais rápido) |
| `SKIP_CUSTOMIZE=1` | pula o `packaging/customize.py` antes do build |
| `GN_ARGS='...'` | flags GN extras (ex.: `proprietary_codecs=true ffmpeg_branding="Chrome"`) |
| `APP_NAME="..."` / `PKG_NAME=...` | nome de exibição / nome de arquivo dos artefatos |
| `sccache` no PATH | cache de compilação (ligado no modo FAST; acelera rebuilds limpos) |

As flags GN base de **todos** os alvos ficam em
[`packaging/gn/args.gn`](packaging/gn/args.gn). Customizações de **código** do
navegador ficam no fonte (`./src`) e são registradas em
[`docs/CUSTOM.md`](docs/CUSTOM.md) para sobreviver a cada `make sync`.

## Limpeza

```sh
make clean          # apaga os instaladores de ./dist
make clean-out      # apaga as saídas de build (src/out/*), mantém o checkout
make distclean      # clean + clean-out + imagem do builder do .dmg
```
