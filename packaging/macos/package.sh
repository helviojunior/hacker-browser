#!/bin/sh
# Gera o .app e o .dmg do macOS, exatamente como o ../photo_indexer:
#
#   packaging/macos/package.sh <cpu>      cpu = x64 | arm64
#
# 1) Localiza o Chromium.app que o build gerou em out/mac-<cpu> (já assinado
#    pelo build do Chromium no macOS) e o copia como "<APP_NAME>.app";
# 2) Monta o .dmg rodando packaging/macos/dmg.py DENTRO do container
#    (packaging/macos/Dockerfile) — mkfs.hfsplus + libdmg-hfsplus, sem hdiutil,
#    igual ao photo_indexer.
#
# Saída: $DIST/<pkg>-<versao>-macos-<cpu>.dmg  (e o .app em out/mac-<cpu>/stage).
set -eu

CPU=${1:?uso: package.sh <cpu>}
: "${ROOT:?}"; : "${SRC:?}"; : "${DIST:?}"
: "${APP_NAME:?}"; : "${PKG_NAME:?}"; : "${VERSION:?}"
DOCKER=${DOCKER:-docker}
DMG_IMAGE=${DMG_IMAGE:-hacker-browser-dmg}

OUT="$SRC/out/mac-$CPU"
# O build emite o app principal com o nome do produto ("$APP_NAME.app", pós
# branding #0001) além de vários "<produto> Helper*.app". Preferimos o app
# principal pelo nome; depois Chromium/Google Chrome; e, no fallback por glob,
# NUNCA um bundle "Helper" (o glob ordena " Helper" (0x20) antes de ".app"
# (0x2E), então um glob ingênuo pegaria o helper — foi o bug do DMG de 3 MB).
APP=""
for cand in "$OUT/$APP_NAME.app" "$OUT/Chromium.app" "$OUT/Google Chrome.app"; do
    [ -d "$cand" ] && { APP="$cand"; break; }
done
if [ -z "$APP" ]; then
    for cand in "$OUT"/*.app; do
        case "$(basename "$cand")" in
            *" Helper"*) continue ;;
        esac
        [ -d "$cand" ] && { APP="$cand"; break; }
    done
fi
[ -n "$APP" ] || { echo "nenhum .app principal em $OUT — rode o build antes" >&2; exit 1; }

STAGE="$OUT/stage"
rm -rf "$STAGE"; mkdir -p "$STAGE"
STAGED_APP="$STAGE/$APP_NAME.app"
echo "==> [mac-$CPU] copiando $(basename "$APP") -> $APP_NAME.app"
cp -a "$APP" "$STAGED_APP"

# Caminhos relativos à raiz do repo, que é o diretório montado no container.
REL_APP="src/out/mac-$CPU/stage/$APP_NAME.app"
REL_WORK="src/out/mac-$CPU/dmgwork"
REL_OUT="dist/$PKG_NAME-$VERSION-macos-$CPU.dmg"

mkdir -p "$DIST"
echo "==> [mac-$CPU] montando o .dmg (container $DMG_IMAGE)"
"$DOCKER" run --rm -v "$ROOT":/work -w /work "$DMG_IMAGE" \
    python3 packaging/macos/dmg.py \
        --app "$REL_APP" --work "$REL_WORK" --out "$REL_OUT" --name "$APP_NAME"

echo "==> $DIST/$PKG_NAME-$VERSION-macos-$CPU.dmg"
ls -lh "$DIST/$PKG_NAME-$VERSION-macos-$CPU.dmg"
