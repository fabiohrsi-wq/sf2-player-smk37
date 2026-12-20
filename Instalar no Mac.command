#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# SF2 Player para a SMK-37: dois cliques no Mac. Acha (ou compila) o firmware e abre a pagina que grava no teclado.
# Nada e instalado no Mac e nada e gravado no teclado sem voce escolher o modelo e clicar em Gravar.
cd "$(dirname "$0")" || exit 1
fim() { echo; printf 'Aperte Enter para fechar. '; read -r _; exit "$1"; }
tem() { ls pronto/*.fwsc >/dev/null 2>&1; }
echo "SF2 Player para a SMK-37"; echo
[ -f paginas/instalar.html ] && [ -f compilar.sh ] || { echo "Este arquivo precisa ficar dentro da pasta sf2-player-smk37."; fim 1; }
mkdir -p pronto || { echo "Nao consegui gravar nesta pasta."; fim 1; }
if ! tem; then                           # o zip baixado do GitHub, ou .fwsc soltos, nesta pasta
    for z in ./sf2-player-smk37*.zip; do
        [ -f "$z" ] && unzip -qjo "$z" '*.fwsc' -d pronto 2>/dev/null
    done
    for f in ./*.fwsc; do [ -f "$f" ] && cp "$f" pronto/; done
fi
if ! tem; then
    if command -v docker >/dev/null 2>&1 && docker info >/dev/null 2>&1; then
        echo "Compilando com o Docker. Na primeira vez demora e baixa o compilador da JieLi."
        T="$(mktemp -d "$HOME/sf2-compilar.XXXXXX")" || fim 1
        cp -R app base ferramentas paginas sdk compilar.sh "$T"/
        find "$T" -name '._*' -delete               # (restos que o macOS cria em HD exFAT)
        docker run --rm --platform linux/amd64 -v "$T":/w -w /w python:3.13-slim-bookworm sh -c \
            'apt-get update -qq && apt-get install -y -qq curl xz-utils >/dev/null && pip install -q pillow==13.0.0 numpy==2.5.3 && sh compilar.sh' \
            2>&1 | tee pronto/compilar.log
        cp "$T"/pronto/*.fwsc "$T"/pronto/SHA256SUMS pronto/ 2>/dev/null
        rm -rf "$T"
        tem || { echo; echo "A compilacao falhou. Mande ao Claude o arquivo pronto/compilar.log."; fim 1; }
    else
        echo "Falta o firmware compilado (.fwsc)."
        echo "Baixe sf2-player-smk37.zip da aba Actions do GitHub, ponha nesta pasta e abra este instalador de novo."
        echo "Se tiver o Docker Desktop, deixe ele aberto e este instalador compila sozinho."
        fim 1
    fi
fi
echo "Firmware encontrado:"; for f in pronto/*.fwsc; do echo "  $f"; done
echo
echo "1. Tenha guardados o firmware original do seu modelo e o M-UPGRADE (m-vave.com/download)."
echo "2. Ligue o teclado direto no Mac e feche outros programas de musica."
echo "3. Na pagina, escolha o .fwsc do seu modelo, na pasta pronto, e grave. Nao tire o cabo."
open -a "Google Chrome" paginas/instalar.html 2>/dev/null || open -a "Microsoft Edge" paginas/instalar.html 2>/dev/null || { echo; echo "Instale o Google Chrome ou o Edge: o Safari nao fala com o teclado."; fim 1; }
fim 0
