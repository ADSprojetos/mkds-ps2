#!/bin/sh
# MKDS-PS2 - gerar assets da SUA ROM com um comando (Linux/macOS)
# Uso: ./gerar_assets.sh "Mario Kart DS (Europe).nds"
# Sem argumento, procura um .nds nesta pasta. Gera assets/ aqui do lado.
set -e
cd "$(dirname "$0")"
ROM="$1"
if [ -z "$ROM" ]; then
    ROM=$(ls *.nds 2>/dev/null | head -1)
fi
if [ -z "$ROM" ]; then
    echo "Nao achei nenhuma ROM .nds. Uso: ./gerar_assets.sh \"sua-rom.nds\""
    exit 1
fi
echo "ROM: $ROM"
python3 -c "import numpy, PIL" 2>/dev/null || {
    echo "Instalando numpy e Pillow (so na primeira vez)..."
    python3 -m pip install numpy pillow
}
python3 tools/extrator/converter.py "$ROM" --saida assets
# audsrv.irx dentro dos assets: rota 1 do audio (arquivo) funciona
# mesmo se so a pasta assets for copiada (HD/ISO/host:assets)
if [ -f audsrv.irx ]; then cp audsrv.irx assets/audsrv.irx; fi
echo
echo "PRONTO! Assets gerados: 32 pistas, 6 batalhas, 27 karts, audio por pista, vozes (audio/voice*.mk2a), fonte original (font.mk2f) e UI original (ui/*.mk2u)."
echo "PCSX2: pasta assets AO LADO do mkds-ps2.elf + ativar"
echo "  Configuracoes > Emulacao > Host filesystem."
echo "OPL/PS2 real: copie a pasta assets INTEIRA para MKDSPS2/assets/ na raiz do HD."
