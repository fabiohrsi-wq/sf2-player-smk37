# SF2 Player para a M-Vave SMK-37

Versão 1.0. Transforma a SMK-37 (Pro, Elite ou MKE-P37) em um player de SoundFont, com 16 timbres na memória e
mais 160 KB para os seus.

**Estado:** testado no simulador. Ainda não rodou em um teclado de verdade.

## O que tem

- 24 notas ao mesmo tempo, dois sons somados ou divididos no teclado, toque sensível
- Attack, Decay, Sustain, Release, corte, ressonância, envelope do filtro e vibrato, guardados por timbre
- Reverb Room, Stage, Hall e Plate; chorus, delay, equalizador de 3 bandas, compressor e limitador
- Seus SF2 pelo USB, com a página `meus-sons.html`
- MIDI pelo USB e pelo conector do teclado, pedal, pitch bend e modulação

## O que ainda não tem

- Ler pendrive. Depende de provar no teclado que a porta USB consegue alimentar e ler um.
- Abrir o `.sf2` direto no teclado. A página converte antes, porque ele não cabe na memória.
- Bluetooth.

## 1. Gerar o firmware

O resultado é um arquivo `.fwsc` para cada modelo. Escolha um caminho.

**GitHub.** Crie um repositório, envie esta pasta inteira (inclusive `.github`) e abra a aba **Actions**. Quando
"compilar" terminar, baixe `sf2-player-smk37`.

**WSL ou Linux x86-64.**

    pip install pillow numpy
    ./compilar.sh

Os arquivos saem em `pronto/`. Na primeira vez ele baixa o compilador da JieLi.

## 2. Instalar

No Mac, abra `Instalar no Mac.command`: ele acha o firmware, ou compila se o Docker Desktop estiver aberto, e abre a
página de instalação. Nos outros computadores:

1. Baixe em <https://www.m-vave.com/download> o firmware original do seu modelo e o M-UPGRADE. Guarde os dois: é
   assim que o teclado volta ao original.
2. Abra `paginas/instalar.html` no Chrome ou no Edge.
3. Escolha o `.fwsc` do seu modelo e grave. Não tire o cabo.

O que estiver salvo no firmware original pode se perder. O firmware não grava na área de calibração.

Se a gravação parar, o teclado espera em modo de atualização: religue o cabo e grave de novo.

Não segure OCTAVE- e OCTAVE+ juntos por 5 segundos sem querer: isso entra no modo de recuperação do chip.

## 3. Colocar os seus sons

Abra `paginas/meus-sons.html`, escolha o `.sf2`, marque os timbres e envie. O arquivo não sai do computador. O banco
só passa a valer depois de conferido inteiro; se o envio parar, os 16 timbres de fábrica continuam funcionando.

## Controles

| Controle | O que faz |
| --- | --- |
| K1 | Volume |
| K2 | Timbre |
| K3 | Família |
| K4 | Tipo de reverb |
| K5 a K8 | Os quatro valores no pé da tela |
| Faders | Attack, Decay, Sustain, Release |
| FADER BANK | Troca os faders para chorus, delay, reverb e compressor |
| KNOB BANK | Equalizador |
| PATCH | Lista de timbres |
| PARA | Envelope e filtro. Segurar volta aos valores do SF2 |
| FX | Reverb, equalizador e efeitos |
| CHORD | Dividir ou somar dois sons: K2 o principal, K3 o segundo, K4 o modo. Segurar CHORD e tocar uma tecla marca o corte |
| BT | Banco do usuário |
| GLOBE | Ajustes: toque, luz, afinação, pedal, processador |
| < e > | Timbre anterior e próximo |
| OCTAVE | Oitava |
| SEQ REC | Silêncio |
| Pads | Favoritos. Segurar guarda o timbre atual |

Depois de trocar de timbre, o fader só pega quando passa pelo valor guardado, para o som não pular. Tudo é
gravado sozinho quando você para de mexer.

MIDI: CC 1, 64, 70 a 75, 91, 93, 94, 120, 121 e 123, program change e pitch bend.

## Primeiro teste no teclado

1. Ele liga, mostra a abertura e toca.
2. As 37 teclas, os 16 pads, os 8 knobs e os 4 faders respondem, cada um no seu lugar.
3. Toque muitas notas com pedal e todos os efeitos. Em GLOBE, o processador deve ficar abaixo de 90% e as falhas de
   áudio em 0.
4. Mude algo, espere 5 segundos, desligue e ligue: a mudança continua lá.
5. Envie dois timbres por `meus-sons.html`.
6. Volte ao firmware original uma vez, para saber que o caminho funciona.

## Para mexer no código

| Pasta | Conteúdo |
| --- | --- |
| `app/dsp/` | motor SF2 e efeitos |
| `app/` | controles (`app.c`), telas (`ui.c`), banco do usuário (`bank.c`) |
| `ferramentas/` | conversor de SF2, banco de fábrica, páginas |
| `app/tests/` | testes: `app/tests/run_tests.sh` |
| `base/` | a plataforma do teclado (fm1-base), com os knobs remapeados |

Trocar os timbres de fábrica: `node ferramentas/banco-fabrica.js ARQUIVO.sf2 app/assets/fabrica.bank` (a lista
de timbres está no próprio arquivo; cabem 402 KB).

Licenças e créditos: `LICENCAS/LEIA.md`.

## Publicar

1. Envie o projeto para um repositório chamado `sf2-player-smk37`. O "compilar" gera os `.fwsc` na aba Actions.
2. Instale o do seu modelo e faça o primeiro teste.
3. Em Settings > Pages, escolha **GitHub Actions**. Crie a tag `v1.0`: saem a release e o site de download.
4. No Wix, use Adicionar > Incorporar código > Incorporar HTML e cole `site/bloco-wix.html`, com o endereço do seu
   GitHub Pages na linha `BASE`. A instalação abre em outra aba, porque dentro do Wix o navegador bloqueia o MIDI.
