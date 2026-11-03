#!/bin/sh
# Roda DENTRO do container builder (ubuntu). NÃO rode no host — use
# packaging/linux/docker-build.sh.
#
# Monta/atualiza o checkout do Chromium em /work (bind-mount ./linux_build),
# aplica as customizações do Hacker Browser e compila/empacota o alvo Linux.
#
# Espera: /repo = repo (ro), /work = cache persistente, /dist = saída.
set -eu

CPU=${1:-x64}
VER=$(cat /repo/CHROMIUM_VERSION)
export PYTHONDONTWRITEBYTECODE=1

# Robustez de rede nos fetches do git/gclient (servidor googlesource pode
# cortar conexões): força HTTP/1.1 (evita o bug de HTTP/2 do git), buffers
# maiores e silencia o aviso de versão do git.
export GCLIENT_SUPPRESS_GIT_VERSION_WARNING=1
git config --global http.version HTTP/1.1
git config --global http.postBuffer 1048576000
git config --global fetch.retry 5

echo "==> [linux-$CPU] Chromium $VER | checkout em /work (bind-mount ./linux_build)"

# 1) depot_tools (persistido em /work). Clone COMPLETO (não raso): o
#    update_depot_tools/bootstrap faz rebase e precisa do histórico.
if [ ! -d /work/.depot_tools/.git ]; then
    echo "==> clonando depot_tools"
    git clone \
        https://chromium.googlesource.com/chromium/tools/depot_tools.git \
        /work/.depot_tools
fi
export PATH="/work/.depot_tools:$PATH"

# 1b) Bootstrap do depot_tools na 1ª vez: baixa o Python+cipd empacotado
#     (vpython). Sem isso, `fetch` aborta com
#     "python3_bin_reldir.txt not found. need to initialize depot_tools".
#     Precisa de DEPOT_TOOLS_UPDATE habilitado (o default); só depois travamos.
if [ ! -f /work/.depot_tools/python3_bin_reldir.txt ]; then
    echo "==> bootstrap do depot_tools (Python/cipd empacotado; 1ª vez)"
    update_depot_tools || gclient --version >/dev/null 2>&1 || true
fi
# Daqui em diante, não deixe o depot_tools se auto-atualizar no meio do build.
export DEPOT_TOOLS_UPDATE=0

# 2) fetch do fonte (persistido). Cria /work/.gclient e /work/src. Só na 1ª vez;
#    é o passo mais demorado/pesado (download de dezenas de GB).
#    --no-history: clone RASO (sem histórico do .git). O .git completo do
#    Chromium passa de 65 GB; o raso fica em poucos GB. Suficiente para compilar
#    uma tag fixa e essencial para caber em disco (um checkout+build completo
#    não cabe em ~150 GB junto do swap). Vazio p/ histórico total.
if [ ! -f /work/src/BUILD.gn ]; then
    echo "==> fetch chromium RASO (--no-history; 1ª vez; demora bastante)"
    cd /work
    fetch --nohooks --no-history chromium
fi

# 3) fixa na tag do projeto + sincroniza as deps.
#    Busca SÓ a tag, rasa (--depth=1): num checkout --no-history, um
#    `git fetch --tags` baixaria o histórico/tags inteiros e estoura a conexão.
#    Com retry, porque o googlesource às vezes derruba a conexão no meio.
cd /work/src
echo "==> checkout tags/$VER (fetch raso só da tag, com retry)"
n=0
until git fetch --depth=1 origin "refs/tags/$VER:refs/tags/$VER"; do
    n=$((n + 1))
    [ "$n" -ge 6 ] && { echo "ERRO: falha ao buscar a tag $VER após $n tentativas" >&2; exit 1; }
    echo "   ...retry do fetch da tag ($n); aguardando ${n}0s"; sleep "${n}0"
done
git checkout -f "tags/$VER"
cd /work
echo "==> gclient sync (deps do checkout, raso)"
gclient sync -D --with_branch_heads --with_tags --no-history

# 4) dependências de build do Chromium (apt) — uma única vez
if [ ! -f /work/.deps_installed ]; then
    echo "==> install-build-deps (apt; uma vez)"
    if [ -x /work/src/build/install-build-deps.sh ]; then
        /work/src/build/install-build-deps.sh --no-prompt --no-arm --no-nacl \
            || /work/src/build/install-build-deps.sh --no-prompt
    else
        python3 /work/src/build/install-build-deps.py --no-prompt || true
    fi
    touch /work/.deps_installed
fi
cd /work/src && gclient runhooks && cd /work

# 5) customizações + build + empacotamento (reusa o ferramental do repo).
#    ROOT = repo (ferramental/customizações); SRC = checkout; DIST = saída.
echo "==> customize.py (reaplica as customizações no checkout)"
ROOT=/repo SRC=/work/src python3 /repo/packaging/customize.py

echo "==> build.sh linux $CPU (gn gen + autoninja; horas na 1ª vez)"
ROOT=/repo SRC=/work/src FAST="${FAST:-}" GN_ARGS="${GN_ARGS:-}" \
    sh /repo/packaging/build.sh linux "$CPU"

echo "==> package.sh ($CPU -> .tar.gz)"
ROOT=/repo SRC=/work/src DIST=/dist \
    APP_NAME="$(cat /repo/BRAND 2>/dev/null || echo 'Hacker Browser')" \
    PKG_NAME="${PKG_NAME:-hacker-browser}" \
    VERSION="$(cat /repo/VERSION 2>/dev/null || echo '0.0.0-dev')" \
    sh /repo/packaging/linux/package.sh "$CPU"

echo "==> OK — artefato em ./dist (linux-$CPU)"
