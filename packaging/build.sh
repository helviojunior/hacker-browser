#!/bin/sh
# Compila o Chromium (Hacker Browser) para um alvo <os> <cpu>.
#
#   packaging/build.sh <os> <cpu>
#       os  = linux | win | mac
#       cpu = x64   | arm64
#
# Roda `gn gen` + `autoninja` dentro do checkout em $SRC, com a saída em
# $SRC/out/<os>-<cpu>. Os argumentos GN saem de packaging/gn/args.gn (base) +
# o que este script fixa por alvo + a variável de ambiente GN_ARGS.
#
# Requer o depot_tools no PATH (o Makefile o adiciona) e o checkout já populado
# (`make bootstrap`). Chamado pelos alvos do Makefile da raiz.
set -eu

OS=${1:?uso: build.sh <os> <cpu>}
CPU=${2:?uso: build.sh <os> <cpu>}
: "${ROOT:?defina ROOT (raiz do repo)}"
: "${SRC:?defina SRC (checkout do Chromium)}"

case "$OS" in linux|win|mac) ;; *) echo "os inválido: $OS" >&2; exit 1 ;; esac
case "$CPU" in x64|arm64) ;; *) echo "cpu inválido: $CPU" >&2; exit 1 ;; esac

OUT="out/$OS-$CPU"
mkdir -p "$SRC/$OUT"

# args.gn do alvo: base comum (build.sh) + arquivo do projeto + GN_ARGS.
{
    echo '# GERADO por packaging/build.sh — não edite à mão.'
    echo 'is_debug = false'
    echo 'is_component_build = false'
    echo 'symbol_level = 0'
    echo "target_os = \"$OS\""
    echo "target_cpu = \"$CPU\""
    if [ -f "$ROOT/packaging/gn/args.gn" ]; then
        echo "# --- packaging/gn/args.gn ---"
        cat "$ROOT/packaging/gn/args.gn"
    fi
    if [ -n "${GN_ARGS:-}" ]; then
        echo "# --- GN_ARGS (ambiente) ---"
        printf '%s\n' "$GN_ARGS"
    fi
} > "$SRC/$OUT/args.gn"

# Customizações do navegador (branding/UA) a partir dos arquivos da raiz.
# Reaplicadas a cada build para sobreviver a um `make sync`. SKIP_CUSTOMIZE=1 pula.
if [ -z "${SKIP_CUSTOMIZE:-}" ]; then
    echo "==> [$OS-$CPU] aplicando customizações (packaging/customize.py)"
    python3 "$ROOT/packaging/customize.py"
fi

cd "$SRC"
echo "==> [$OS-$CPU] gn gen"
gn gen "$OUT"

echo "==> [$OS-$CPU] autoninja"
case "$OS" in
    win) autoninja -C "$OUT" chrome mini_installer ;;
    *)   autoninja -C "$OUT" chrome ;;
esac

echo "==> [$OS-$CPU] pronto: $SRC/$OUT"
