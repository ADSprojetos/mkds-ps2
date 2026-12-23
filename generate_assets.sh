#!/bin/sh
# MKDS-PS2 - generate assets from YOUR ROM with one command (Linux/macOS)
# Usage: ./generate_assets.sh "Mario Kart DS (Europe).nds"
# With no argument, looks for a .nds in this folder. Writes assets/ next to it.
set -e
cd "$(dirname "$0")"
ROM="$1"
if [ -z "$ROM" ]; then
    ROM=$(ls *.nds 2>/dev/null | head -1)
fi
if [ -z "$ROM" ]; then
    echo "No .nds ROM found. Usage: ./generate_assets.sh \"your-rom.nds\""
    exit 1
fi
echo "ROM: $ROM"
python3 -c "import numpy, PIL" 2>/dev/null || {
    echo "Installing numpy and Pillow (first time only)..."
    python3 -m pip install numpy pillow
}
python3 tools/extractor/converter.py "$ROM" --output assets
# audsrv.irx inside assets: audio route 1 (file) works
# even if only the assets folder is copied (HDD/ISO/host:assets)
if [ -f audsrv.irx ]; then cp audsrv.irx assets/audsrv.irx; fi
echo
echo "DONE! Assets generated: 32 tracks, 6 battle arenas, 27 karts, per-track audio, voices (audio/voice*.mk2a), original font (font.mk2f) and original UI (ui/*.mk2u)."
echo "PCSX2: assets folder NEXT TO mkds-ps2.elf + enable"
echo "  Settings > Emulation > Host filesystem."
echo "OPL/real PS2: copy the WHOLE assets folder to MKDSPS2/assets/ at the HDD root."
