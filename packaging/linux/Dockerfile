# Builder para compilar o Hacker Browser (Chromium) para LINUX via Docker.
#
# A imagem traz SÓ o ferramental (git, python, deps base). O pesado — depot_tools,
# o checkout do Chromium (~tens de GB) e a saída de build — vive FORA da imagem,
# num bind-mount persistente (./linux_build), montado em /work. Assim a imagem é
# leve e re-execuções do build são INCREMENTAIS.
#
# Usada por packaging/linux/docker-build.sh (não chame docker diretamente).
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive \
    TZ=UTC \
    DEPOT_TOOLS_UPDATE=0 \
    PYTHONDONTWRITEBYTECODE=1 \
    LANG=en_US.UTF-8 \
    LC_ALL=en_US.UTF-8

# Ferramental base. O resto das dependências de build do Chromium é instalado
# na 1ª execução por src/build/install-build-deps.sh (precisa do checkout).
RUN apt-get update && apt-get install -y --no-install-recommends \
      git curl wget python3 python3-pip python-is-python3 \
      lsb-release sudo xz-utils zip unzip file ca-certificates \
      pkg-config build-essential tzdata locales \
    && pip3 install --no-cache-dir "Pillow>=10" \
    && locale-gen en_US.UTF-8 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
