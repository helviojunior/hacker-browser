#!/bin/sh
# Compila o Hacker Browser para LINUX via Docker, a partir deste host (ex.: um
# Mac). É o COMANDO ÚNICO — cuida da imagem builder e roda o build no container.
#
#   ./packaging/linux/docker-build.sh [x64]
#
# O checkout do Chromium + depot_tools + saída de build ficam em ./linux_build
# (bind-mount PERSISTENTE), então re-execuções são INCREMENTAIS. O artefato sai
# em ./dist/hacker-browser-<versao>-linux-<cpu>.tar.gz.
#
# Dicas:
#   - 1ª execução baixa dezenas de GB e compila por HORAS. Rode com log:
#       ./packaging/linux/docker-build.sh x64 2>&1 | tee linux_build/build.log
#   - FAST=1 usa component build (link incremental rápido; artefato de DEV).
#   - O Docker Desktop precisa de RAM suficiente (>= 16 GB recomendado) e disco
#     para o bind-mount (o checkout vai no disco do host, não na VM do Docker).
set -eu

CPU=${1:-x64}
case "$CPU" in x64|arm64) ;; *) echo "cpu inválido: $CPU (use x64|arm64)" >&2; exit 1 ;; esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
CACHE="$ROOT/linux_build"
IMAGE=${IMAGE:-hacker-browser-linux-builder}

command -v docker >/dev/null 2>&1 || { echo "docker não encontrado no PATH" >&2; exit 1; }
mkdir -p "$CACHE" "$ROOT/dist"

echo "==> imagem builder: $IMAGE"
docker build -t "$IMAGE" -f "$ROOT/packaging/linux/Dockerfile" "$ROOT/packaging/linux"

echo "==> build Linux ($CPU) no container"
echo "    repo:   $ROOT  (ro)"
echo "    cache:  $CACHE (bind-mount persistente -> /work)"
echo "    dist:   $ROOT/dist"
exec docker run --rm \
    -v "$ROOT":/repo:ro \
    -v "$CACHE":/work \
    -v "$ROOT/dist":/dist \
    --shm-size=2g \
    -e CPU="$CPU" \
    -e FAST="${FAST:-}" \
    -e GN_ARGS="${GN_ARGS:-}" \
    -e PKG_NAME="${PKG_NAME:-hacker-browser}" \
    "$IMAGE" sh /repo/packaging/linux/in-container-build.sh "$CPU"
