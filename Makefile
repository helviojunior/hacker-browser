# Hacker Browser — compilador de um Chromium customizado.
#
#   make bootstrap     baixa o depot_tools e o fonte do Chromium em ./src
#   make sync          atualiza o checkout (gclient sync)
#   make all           compila TUDO que ESTE host consegue gerar, em ./dist
#   make linux-x64 | linux-arm64 | win-x64 | win-arm64 | mac-x64 | mac-arm64
#   make preview-dmg   só a arte do .dmg (PNG) em .cache/dmg-preview
#   make help          lista os alvos
#
# -- Realidade do Chromium (IMPORTANTE) ------------------------------------
# Ao contrário de um app Qt (como o ../photo_indexer, que o osxcross cross-
# compila), o Chromium NÃO se cross-compila para todos os SOs num mesmo host.
# Cada SO compila no seu próprio host — ou num runner da CI, um por plataforma:
#
#   macOS    .dmg     SÓ num Mac. O build gera o Chromium.app nativo (assinado);
#                     o .dmg sai EXATAMENTE como no ../photo_indexer
#                     (packaging/macos/dmg.py + libdmg-hfsplus, via Docker).
#                     x64 e arm64: ambos num Mac (target_cpu).
#   Linux    .tar.gz  x64 nativo num host Linux; arm64 por cross a partir do x64.
#   Windows  .zip +   x64/arm64 nativo no Windows, OU cross a partir do Linux
#            setup    (a toolchain MSVC vem empacotada pelo gclient).
#
# Por isso `make all` monta só o que o host atual suporta e avisa o resto.
# Toda customização de CÓDIGO do navegador vai registrada em docs/CUSTOM.md.
#
# Compatível com o GNU Make 3.81 do macOS.

# depot_tools (gn, autoninja, gclient, fetch) e o Docker do macOS no PATH.
export PATH := $(CURDIR)/.depot_tools:$(PATH):/Applications/Docker.app/Contents/Resources/bin

DOCKER ?= docker
PYTHON ?= python3

ROOT        := $(CURDIR)
SRC         := $(ROOT)/src
DIST        := $(ROOT)/dist
DEPOT_TOOLS := $(ROOT)/.depot_tools
DEPOT_URL   := https://chromium.googlesource.com/chromium/tools/depot_tools.git

# Nome de exibição (app/volume): fonte única no arquivo BRAND da raiz.
APP_NAME  ?= $(shell cat $(ROOT)/BRAND 2>/dev/null || echo Hacker Browser)
# Nome de arquivo dos artefatos (sem espaços).
PKG_NAME  ?= hacker-browser
BUNDLE_ID ?= com.hackerbrowser.app
DMG_IMAGE ?= hacker-browser-dmg
VERSION   := $(shell cat $(ROOT)/VERSION 2>/dev/null || echo 0.0.0-dev)

# Argumentos GN extras (ex.: GN_ARGS='proprietary_codecs=true ffmpeg_branding="Chrome"').
GN_ARGS ?=

HOST_OS   := $(shell uname -s)
HOST_ARCH := $(shell uname -m | sed -e 's/aarch64/arm64/' -e 's/x86_64/x64/')

# Os scripts de build/empacotamento leem estas variáveis do ambiente.
export ROOT SRC DIST APP_NAME PKG_NAME BUNDLE_ID DMG_IMAGE VERSION GN_ARGS DOCKER FAST

# O que `make all` consegue neste host (ver a nota acima).
ifeq ($(HOST_OS),Darwin)
ALL_TARGETS := mac-x64 mac-arm64
OTHER_HINT  := Linux e Windows precisam ser compilados nos próprios hosts (ou na CI).
else ifeq ($(HOST_OS),Linux)
ALL_TARGETS := linux-x64 linux-arm64 win-x64 win-arm64
OTHER_HINT  := macOS (.dmg) precisa ser compilado num Mac.
else
ALL_TARGETS := win-x64 win-arm64
OTHER_HINT  := Linux e macOS precisam ser compilados nos próprios hosts.
endif

.PHONY: help default bootstrap sync check-src customize pydeps all local \
        linux-x64 linux-arm64 linux-docker win-x64 win-arm64 mac-x64 mac-arm64 \
        dmg-builder preview-dmg clean clean-out distclean

default: help

help:			## Mostra esta ajuda
	@echo "Hacker Browser $(VERSION)  (host: $(HOST_OS)/$(HOST_ARCH))"
	@echo
	@grep -E '^[a-zA-Z0-9_-]+:.*## ' $(MAKEFILE_LIST) | sed -e 's/:[^#]*## */|/' \
		| awk -F'|' '{ printf "  make %-14s %s\n", $$1, $$2 }'
	@echo
	@echo "make all neste host: $(ALL_TARGETS)"
	@echo "Variáveis: APP_NAME=\"...\"  PKG_NAME=...  GN_ARGS='...'  DMG_IMAGE=..."

# --------------------------------------------------------------------------
# Código-fonte (depot_tools + gclient)
# --------------------------------------------------------------------------

# NO_HISTORY=1 → checkout raso (`fetch --no-history`): ~metade do download e
# bem mais rápido; suficiente para compilar a última versão. Vazio = histórico
# completo (melhor para `git log`/bisect e syncs incrementais).
NO_HISTORY ?=
FETCH_HIST := $(if $(NO_HISTORY),--no-history,)

bootstrap:		## Baixa o depot_tools e o fonte do Chromium em ./src (demora/gigante; NO_HISTORY=1 p/ raso)
	@if [ ! -d "$(DEPOT_TOOLS)/.git" ]; then \
		echo "==> clonando depot_tools em $(DEPOT_TOOLS)"; \
		git clone --depth 1 $(DEPOT_URL) "$(DEPOT_TOOLS)"; \
	else echo "==> depot_tools já presente"; fi
	@if [ ! -f "$(SRC)/BUILD.gn" ]; then \
		echo "==> fetch chromium $(FETCH_HIST) (cria ./src e ./.gclient)"; \
		cd "$(ROOT)" && fetch --nohooks $(FETCH_HIST) chromium; \
	else echo "==> ./src já populado"; fi
	cd "$(ROOT)" && gclient runhooks
	$(MAKE) pydeps

# Dependências Python do host (Pillow p/ ícones/NTP). Instala no mesmo python3
# usado pelo customize.py. Idempotente (pip pula o que já está satisfeito).
pydeps:			## Instala as dependências Python do host (packaging/requirements.txt)
	$(PYTHON) -m pip install -r packaging/requirements.txt

sync:			## Atualiza o checkout (gclient sync -D)
	cd "$(ROOT)" && gclient sync -D

customize: check-src pydeps	## (Re)aplica as customizações (branding/UA) no fonte em ./src
	$(PYTHON) packaging/customize.py

check-src:
	@test -f "$(SRC)/BUILD.gn" || { \
		echo "==> ./src está vazio. Rode 'make bootstrap' primeiro."; exit 1; }

# --------------------------------------------------------------------------
# Alvos de build (um por SO/arquitetura)
# --------------------------------------------------------------------------

all:			## Compila tudo que ESTE host suporta, em ./dist
	@echo "==> make all em $(HOST_OS)/$(HOST_ARCH): $(ALL_TARGETS)"
	@echo "==> Nota: $(OTHER_HINT)"
	@echo "==> Todas as plataformas: via CI (.github/workflows/build.yml, na Release)."
	$(MAKE) $(ALL_TARGETS)

local:			## Build DEV do host — component OFF por PADRÃO (.app/.exe
			## autossuficiente e distribuível, igual a release). Opte pelo modo
			## rápido com FAST=1 make local (component build + sccache: relinks
			## em segundos), mas o artefato daí NÃO é distribuível — depende das
			## dylibs soltas em src/out/<alvo>, logo quebra fora dali.
	@FAST=$${FAST:-0}; case "$(HOST_OS)" in \
		Darwin) echo "==> local (FAST=$$FAST): mac-$(HOST_ARCH)"; FAST=$$FAST $(MAKE) mac-$(HOST_ARCH) ;; \
		Linux)  echo "==> local (FAST=$$FAST): linux-$(HOST_ARCH)"; FAST=$$FAST $(MAKE) linux-$(HOST_ARCH) ;; \
		MINGW*|MSYS*|CYGWIN*|Windows*) echo "==> local (FAST=$$FAST): win-$(HOST_ARCH)"; FAST=$$FAST $(MAKE) win-$(HOST_ARCH) ;; \
		*) echo "SO não reconhecido: $(HOST_OS) (use um alvo explícito)"; exit 1 ;; \
	esac

linux-x64: check-src	## Linux x64 (.tar.gz)
	sh packaging/build.sh linux x64
	sh packaging/linux/package.sh x64

linux-arm64: check-src	## Linux arm64 (.tar.gz; cross a partir de um host x64)
	sh packaging/build.sh linux arm64
	sh packaging/linux/package.sh arm64

linux-docker:		## Linux x64 (.tar.gz) via Docker neste host (cache em ./linux_build)
	sh packaging/linux/docker-build.sh x64

win-x64: check-src	## Windows x64 (.zip + setup)
	sh packaging/build.sh win x64
	sh packaging/windows/package.sh x64

win-arm64: check-src	## Windows arm64 (.zip + setup)
	sh packaging/build.sh win arm64
	sh packaging/windows/package.sh arm64

mac-x64: check-src dmg-builder	## macOS x64 (.app + .dmg) — só num Mac
	@[ "$(HOST_OS)" = "Darwin" ] || { echo "mac-x64 exige um host macOS."; exit 1; }
	sh packaging/build.sh mac x64
	sh packaging/macos/package.sh x64

mac-arm64: check-src dmg-builder	## macOS arm64 (.app + .dmg) — só num Mac
	@[ "$(HOST_OS)" = "Darwin" ] || { echo "mac-arm64 exige um host macOS."; exit 1; }
	sh packaging/build.sh mac arm64
	sh packaging/macos/package.sh arm64

# --------------------------------------------------------------------------
# macOS: builder do .dmg (idêntico ao ../photo_indexer) e prévia da arte
# --------------------------------------------------------------------------

dmg-builder:		## Cria/atualiza a imagem Docker que monta o .dmg
	$(DOCKER) build -t $(DMG_IMAGE) -f packaging/macos/Dockerfile packaging/macos

preview-dmg: dmg-builder	## Gera só a arte do .dmg (PNG) em .cache/dmg-preview
	@mkdir -p "$(ROOT)/.cache/dmg-preview"
	$(DOCKER) run --rm -v "$(ROOT)":/work -w /work $(DMG_IMAGE) \
		python3 packaging/macos/dmg.py --preview .cache/dmg-preview --name "$(APP_NAME)"
	@echo "==> .cache/dmg-preview"

# --------------------------------------------------------------------------
# Limpeza
# --------------------------------------------------------------------------

clean:			## Apaga os instaladores de ./dist
	rm -rf "$(DIST)"/* && touch "$(DIST)/.gitkeep"

clean-out:		## Apaga as saídas de build (src/out/*) mantendo o checkout
	rm -rf "$(SRC)/out"

distclean: clean clean-out	## clean + clean-out + imagem do builder do .dmg
	-$(DOCKER) image rm $(DMG_IMAGE)
	rm -rf "$(ROOT)/.cache"
