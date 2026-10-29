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

STAGE="$OUT/stage"
rm -rf "$STAGE"; mkdir -p "$STAGE"

FILES="chrome.exe chrome_proxy.exe chrome_pwa_launcher.exe elevation_service.exe
       chrome_100_percent.pak chrome_200_percent.pak resources.pak icudtl.dat
       snapshot_blob.bin v8_context_snapshot.bin
       libEGL.dll libGLESv2.dll vk_swiftshader.dll vulkan-1.dll
       vk_swiftshader_icd.json d3dcompiler_47.dll"
for f in $FILES; do
    [ -e "$OUT/$f" ] && cp -a "$OUT/$f" "$STAGE/" || true
done
# DLLs versionadas (chrome_<versao>.dll etc.) e pastas de runtime.
for p in "$OUT"/chrome_*.dll; do [ -e "$p" ] && cp -a "$p" "$STAGE/" || true; done
for d in locales resources MEIPreload; do
    [ -d "$OUT/$d" ] && cp -a "$OUT/$d" "$STAGE/" || true
done

mkdir -p "$DIST"
ZIP="$DIST/$PKG_NAME-$VERSION-windows-$CPU.zip"
rm -f "$ZIP"
( cd "$OUT" && zip -qr "$ZIP" stage )
rm -rf "$STAGE"
echo "==> $ZIP"

if [ -e "$OUT/mini_installer.exe" ]; then
    SETUP="$DIST/$PKG_NAME-$VERSION-windows-$CPU-setup.exe"
    cp -a "$OUT/mini_installer.exe" "$SETUP"
    echo "==> $SETUP"
fi
ls -lh "$DIST"/*windows-"$CPU"* 2>/dev/null || true
