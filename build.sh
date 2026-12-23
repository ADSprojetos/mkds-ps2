#!/bin/sh
# Build MKDS-PS2 with the ps2dev toolchain (v2.0.0)
set -e
: "${PS2DEV:?set PS2DEV=/path/to/ps2dev}"
export PS2SDK="$PS2DEV/ps2sdk" GSKIT="$PS2DEV/gsKit"
export PATH="$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PS2DEV/dvp/bin:$PATH"
make clean
make
cp mkds-ps2.elf mkds-ps2-debug.elf
mips64r5900el-ps2-elf-strip mkds-ps2.elf
mkdir -p opl/APPS/MKDSPS2
cp mkds-ps2.elf opl/APPS/MKDSPS2/MKDSPS2.ELF
# audsrv.irx as a file (audio route 2, phase 3.7): next to the ELF
# (PCSX2/host) and in the OPL folder (real PS2)
cp "$PS2SDK/iop/irx/audsrv.irx" audsrv.irx
cp audsrv.irx opl/APPS/MKDSPS2/audsrv.irx
ls -lh mkds-ps2.elf
