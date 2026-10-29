#!/bin/sh
# Empacota a build Linux num .tar.gz em $DIST.
#
#   packaging/linux/package.sh <cpu>      cpu = x64 | arm64
#
# Copia o conjunto de runtime do out/linux-<cpu> para um stage e gera
# $DIST/<pkg>-<versao>-linux-<cpu>.tar.gz. A lista de arquivos é um ponto de
# partida razoável para um Chromium release (is_component_build=false); ajuste
# conforme as features ligadas em packaging/gn/args.gn.
set -eu

CPU=${1:?uso: package.sh <cpu>}
: "${SRC:?}"; : "${DIST:?}"; : "${PKG_NAME:?}"; : "${VERSION:?}"

OUT="$SRC/out/linux-$CPU"
[ -x "$OUT/chrome" ] || { echo "sem $OUT/chrome — rode o build antes" >&2; exit 1; }

STAGE="$OUT/stage"
rm -rf "$STAGE"; mkdir -p "$STAGE"

# Runtime essencial. Itens ausentes (dependem das flags GN) são ignorados.
FILES="chrome chrome_crashpad_handler chrome_sandbox chrome_100_percent.pak
       chrome_200_percent.pak resources.pak icudtl.dat snapshot_blob.bin
       v8_context_snapshot.bin libEGL.so libGLESv2.so libvulkan.so.1
       libvk_swiftshader.so vk_swiftshader_icd.json product_logo_48.png"
for f in $FILES; do
    [ -e "$OUT/$f" ] && cp -a "$OUT/$f" "$STAGE/" || true
done
for d in locales resources MEIPreload; do
    [ -d "$OUT/$d" ] && cp -a "$OUT/$d" "$STAGE/" || true
done
# chrome_sandbox precisa ser setuid root ao instalar; renomeia como o pacote oficial.
[ -e "$STAGE/chrome_sandbox" ] && mv "$STAGE/chrome_sandbox" "$STAGE/chrome-sandbox" || true

mkdir -p "$DIST"
TARBALL="$DIST/$PKG_NAME-$VERSION-linux-$CPU.tar.gz"
tar -C "$OUT" -czf "$TARBALL" -s /^stage/$PKG_NAME/ stage 2>/dev/null \
  || tar -C "$OUT" --transform "s/^stage/$PKG_NAME/" -czf "$TARBALL" stage
rm -rf "$STAGE"
echo "==> $TARBALL"
ls -lh "$TARBALL"
