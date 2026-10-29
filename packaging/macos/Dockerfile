# syntax=docker/dockerfile:1
# Builder do .dmg do Hacker Browser — MESMA mecânica do ../photo_indexer
# (packaging/macos/Dockerfile), reduzida ao que o .dmg precisa:
#
#   mkfs.hfsplus (hfsprogs) + libdmg-hfsplus (hfsplus + dmg)  →  monta o volume
#   HFS+ e comprime (UDZO), SEM hdiutil;
#   ds_store + mac_alias  →  escrevem a janela (.DS_Store) do volume;
#   Pillow  →  desenha o fundo/ícone (packaging/macos/art.py).
#
# NÃO há osxcross/Qt/rcodesign aqui: o Chromium.app é compilado e assinado no
# próprio macOS; este container só EMBALA o .app pronto no .dmg.
#
# Uso: pelo Makefile da raiz — `make dmg-builder` cria a imagem; `make mac-x64`
# / `make mac-arm64` a usam.

ARG BASE=ubuntu:noble-20260905

# libdmg-hfsplus (hfsplus + dmg): revisão fixa, o build sempre roda a mesma.
FROM ${BASE} AS libdmg
ARG LIBDMG_REVISION=ec239599c1f234a4e01ae3fe51214d0c77e5baa3
RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates curl build-essential cmake zlib1g-dev libbz2-dev libssl-dev \
 && curl -fsSL "https://github.com/mozilla/libdmg-hfsplus/archive/${LIBDMG_REVISION}.tar.gz" \
      | tar -xz -C /tmp \
 && cmake -S /tmp/libdmg-hfsplus-${LIBDMG_REVISION} -B /tmp/libdmg-build -DCMAKE_BUILD_TYPE=Release \
 && cmake --build /tmp/libdmg-build --target dmg-bin hfsplus -j"$(nproc)" \
 && install -m 755 /tmp/libdmg-build/dmg/dmg /tmp/libdmg-build/hfs/hfsplus /usr/local/bin/

FROM ${BASE}
RUN apt-get update && apt-get install -y --no-install-recommends \
        python3 python3-pip hfsprogs fonts-liberation2 \
 && rm -rf /var/lib/apt/lists/*
COPY --from=libdmg /usr/local/bin/dmg /usr/local/bin/hfsplus /usr/local/bin/
RUN pip3 install --no-cache-dir --break-system-packages \
        "Pillow>=10" "ds_store==1.3.3" "mac_alias==2.2.3"
ENV HOME=/tmp PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1
WORKDIR /work
