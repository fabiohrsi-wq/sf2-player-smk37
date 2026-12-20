#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Compila o SF2 Player para os tres modelos da SMK-37. Linux x86-64 ou WSL (Ubuntu), com python3 e pip.
#   ./compilar.sh            os tres modelos, em pronto/
#   ./compilar.sh pro        so um (pro, elite ou mke)
# Baixa uma vez o compilador da JieLi (~/.jieli/toolchain); usa o que ja estiver em JIELI_TOOLCHAIN, se houver.
set -eu
cd "$(dirname "$0")"
find . -name '._*' -type f -delete    # (restos do macOS em HD exFAT atrapalham o build)
PY="${PYTHON:-python3}"
"$PY" -c 'import PIL, numpy' 2>/dev/null || { echo "Faltam pacotes: $PY -m pip install pillow numpy"; exit 1; }
export AC79_SDK="$PWD/sdk"
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
[ -d "$JIELI_TOOLCHAIN" ] || sh base/tools/get_toolchain.sh "$(dirname "$JIELI_TOOLCHAIN")"
rm -rf pronto; mkdir -p pronto
for m in ${1:-pro elite mke}; do BOARD=smk37 MODEL=$m "$PY" base/tools/build.py app; done
find app/build -name '*.fwsc' -exec cp {} pronto/ \;
for f in pronto/*.fwsc; do "$PY" base/tests/smk_pkg_test.py "$f"; done
if command -v node >/dev/null; then node ferramentas/montar-pagina.js pronto; else cp paginas/*.html pronto/; fi
(cd pronto && sha256sum *.fwsc > SHA256SUMS && cat SHA256SUMS)
echo "Pronto: os arquivos estao na pasta pronto/"
