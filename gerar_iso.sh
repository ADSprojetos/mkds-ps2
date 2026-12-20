#!/bin/sh
# MKDS-PS2 - gerar a ISO do jogo com um comando (Linux/macOS)
# Uso: ./gerar_iso.sh [pasta-assets]
# Sem argumento usa a pasta assets e o mkds-ps2.elf aqui do lado.
# Cria mkds-ps2.iso aqui do lado. Antes, gere os assets da sua ROM
# com o gerar_assets.sh.
set -e
cd "$(dirname "$0")"
ASSETS="${1:-$PWD/assets}"
if [ ! -f "$ASSETS/manifest.txt" ] && [ -f "$ASSETS/assets/manifest.txt" ]; then
    ASSETS="$ASSETS/assets"
fi
if [ ! -f "$ASSETS/manifest.txt" ]; then
    echo "Nao achei a pasta assets (com manifest.txt dentro): $ASSETS"
    echo "Primeiro rode ./gerar_assets.sh com a sua ROM .nds."
    exit 1
fi
if [ ! -f "$PWD/mkds-ps2.elf" ]; then
    echo "Nao achei o mkds-ps2.elf aqui do lado do gerar_iso.sh."
    exit 1
fi
if [ ! -f "$PWD/audsrv.irx" ] && [ ! -f "$ASSETS/audsrv.irx" ]; then
    echo "Nao achei o audsrv.irx aqui do lado do gerar_iso.sh."
    echo "Sem ele a ISO abre SEM SOM. Extraia o zip inteiro de novo"
    echo "(o audsrv.irx fica ao lado do mkds-ps2.elf) e tente outra vez."
    exit 1
fi
echo "Gerando a ISO com os assets de: $ASSETS"
python3 tools/empacotar_iso.py --assets "$ASSETS" \
    --elf "$PWD/mkds-ps2.elf" --saida "$PWD/mkds-ps2.iso"
echo
echo "PRONTO! Criado: mkds-ps2.iso (aqui do lado)"
echo "PCSX2: Sistema > Iniciar disco > mkds-ps2.iso"
echo "OPL/PS2 real: copie o mkds-ps2.iso para a pasta DVD do HD e"
echo "  abra ele na lista de jogos do OPL."
echo "Uso pessoal: a ISO contem assets da sua ROM, nao distribua."
