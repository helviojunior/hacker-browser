#!/bin/sh
# Empacota a build Windows em $DIST: um .zip portátil + o mini_installer.
#
#   packaging/windows/package.sh <cpu>     cpu = x64 | arm64
#
# Gera:
#   $DIST/<pkg>-<versao>-windows-<cpu>.zip        (runtime "portátil")
#   $DIST/<pkg>-<versao>-windows-<cpu>-setup.exe  (mini_installer, se existir)
#
# A lista de runtime é um ponto de partida para um Chromium release; ajuste
# conforme as flags GN. Precisa de `zip` no PATH (cross a partir do Linux tem).
set -eu

CPU=${1:?uso: package.sh <cpu>}
: "${SRC:?}"; : "${DIST:?}"; : "${PKG_NAME:?}"; : "${VERSION:?}"

OUT="$SRC/out/win-$CPU"
[ -e "$OUT/chrome.exe" ] || { echo "sem $OUT/chrome.exe — rode o build antes" >&2; exit 1; }

# Staging numa pasta-raiz com nome limpo (o .zip extrai em <pkg>/..., não em
# "stage/...").
STAGE="$OUT/stage/$PKG_NAME"
rm -rf "$OUT/stage"; mkdir -p "$STAGE"

# Conjunto mínimo que roda um Chromium release portátil. Inclui chrome.dll (o
# binário principal — NÃO casa com o glob chrome_*.dll) e o runtime VC++, sem o
# qual o portátil quebra em máquinas sem o redistribuível instalado.
FILES="chrome.exe chrome_proxy.exe chrome_pwa_launcher.exe notification_helper.exe
       chrome.dll chrome_elf.dll chrome_wer.dll
       msvcp140.dll msvcp140_atomic_wait.dll vccorlib140.dll
       vcruntime140.dll vcruntime140_1.dll
       libEGL.dll libGLESv2.dll d3dcompiler_47.dll
       vk_swiftshader.dll vulkan-1.dll vk_swiftshader_icd.json dxcompiler.dll
       chrome_100_percent.pak chrome_200_percent.pak resources.pak icudtl.dat
       snapshot_blob.bin v8_context_snapshot.bin"
for f in $FILES; do
    [ -e "$OUT/$f" ] && cp -a "$OUT/$f" "$STAGE/" || true
done
# DLLs versionadas (chrome_<versao>.dll etc.) e pastas de runtime.
for p in "$OUT"/chrome_*.dll; do [ -e "$p" ] && cp -a "$p" "$STAGE/" || true; done
for d in locales resources MEIPreload; do
    [ -d "$OUT/$d" ] && cp -a "$OUT/$d" "$STAGE/" || true
done
# Manifesto do assembly SxS da versao (ex.: 159.0.8132.0.manifest). O chrome.exe
# declara dependencia de um assembly privado win32 cujo nome e a versao do
# Chromium; o loader o resolve procurando "<versao>.manifest" ao lado do exe.
# Sem ele o processo nem inicia ("side-by-side configuration is incorrect").
# Nome dinamico -> copia todo *.manifest do topo do out.
mf=0
for p in "$OUT"/*.manifest; do [ -e "$p" ] && { cp -a "$p" "$STAGE/"; mf=1; } || true; done
[ "$mf" = 1 ] || { echo "sem *.manifest em $OUT (assembly SxS da versao) — build incompleto; o zip nao iniciaria" >&2; exit 1; }

mkdir -p "$DIST"
ZIP="$DIST/$PKG_NAME-$VERSION-windows-$CPU.zip"
rm -f "$ZIP"
( cd "$OUT/stage" && zip -qr "$ZIP" "$PKG_NAME" )
rm -rf "$OUT/stage"
echo "==> $ZIP"

if [ -e "$OUT/mini_installer.exe" ]; then
    SETUP="$DIST/$PKG_NAME-$VERSION-windows-$CPU-setup.exe"
    cp -a "$OUT/mini_installer.exe" "$SETUP"
    echo "==> $SETUP"
fi
ls -lh "$DIST"/*windows-"$CPU"* 2>/dev/null || true
