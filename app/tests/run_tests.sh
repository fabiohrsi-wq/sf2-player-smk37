#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Todos os testes do SF2 Player que rodam no computador (Linux), sem teclado e sem o compilador da JieLi.
#   app/tests/run_tests.sh          SF2=/caminho/FluidR3_GM.sf2 acrescenta o teste do banco do usuario
set -eu
cd "$(dirname "$0")/../.."
find . -name '._*' -type f -delete    # (restos do macOS em HD exFAT)
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
SAN="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
echo "== simulador"; BOARD=smk37 python3 base/tools/build.py app --host | tail -1
SIM=app/build/smk37/host/sf2player-smk37_host
echo "== som"; python3 app/tests/som.py | tail -1
echo "== telas"; mkdir "$T/t"; "$SIM" app/tests/telas.txt "$T/t" > "$T/telas.log" 2>&1; ! grep FAIL "$T/telas.log"; echo ok
echo "== bancos corrompidos"
gcc -g -O1 $SAN -Iapp -Iapp/dsp app/tests/fuzz.c -o "$T/fuzz" -lm; "$T/fuzz" app/assets/fabrica.bank 1500 | tail -1
if [ -n "${SF2:-}" ]; then
    echo "== controles e banco do usuario"; mkdir "$T/syx" "$T/c"
    node app/tests/quadros.js "$SF2" "$T/syx"
    sed "s#SYX/#$T/syx/#" app/tests/controles.txt > "$T/c.txt"
    "$SIM" "$T/c.txt" "$T/c" > "$T/c.log" 2>&1 || true
    ! grep FAIL "$T/c.log"; echo "ok ($(grep -c -i ok "$T/c.log" || true) verificacoes)"
fi
echo "TUDO CERTO"
