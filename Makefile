# MKDS-PS2 phase 1 - standard PS2SDK Makefile (+ gsKit from the ps2dev toolchain)
# Usage: export PS2DEV=/path/to/ps2dev PS2SDK=$PS2DEV/ps2sdk GSKIT=$PS2DEV/gsKit
#       export PATH=$PS2DEV/bin:$PS2DEV/ee/bin:$PS2DEV/iop/bin:$PATH
#       make            -> mkds-ps2.elf
#       make clean
EE_BIN = mkds-ps2.elf
EE_OBJS = src/main.o src/menu.o src/hud.o src/pad_input.o src/save_mc.o src/modes.o src/assets.o src/mesh.o src/scene.o src/race.o src/audio.o src/ui_assets.o src/items.o src/fase6.o src/font.o src/asset_stream.o src/perf.o src/mem_blocks.o src/diag_overlay.o src/drift_fx.o src/lakitu.o src/pause_menu.o

EE_INCS += -Iinclude -I$(GSKIT)/include
EE_LDFLAGS += -L$(GSKIT)/lib
EE_LIBS = -lgskit -ldmakit -lpad -lmc -laudsrv -lpatches -lfileXio -lkernel -lc -lm

all: $(EE_BIN)

clean:
	rm -f $(EE_BIN) $(EE_OBJS)

run: $(EE_BIN)
	ps2client execee host:$(EE_BIN)

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
