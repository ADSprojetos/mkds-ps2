# MKDS-PS2 — Mario Kart DS, native on PlayStation 2

> **⚠️ Highly experimental.** This is an early test build by a Systems Analysis and Development student, built with AI assistance and tested on real hardware. Expect bugs, rough edges and frequent changes. Feedback and help are very welcome.

A native, 100% offline port of **Mario Kart DS** for real PlayStation 2 hardware — no DS emulator. The game logic is rewritten in C for the PS2 Emotion Engine, using the Mario Kart DS decompilation and recompilation projects as specification, and every asset (tracks, karts, menus, music, voices) is generated on your own PC from your own European ROM dump.

## Highlights

- **Single 4:3 screen** at 640×448i for a real CRT TV, 60 FPS target, HUD inside the CRT safe area
- **Full DualShock 2 control** — no touchscreen, no microphone (balloon inflation on a button)
- **All offline modes**: Grand Prix (8 cups, 32 tracks), Time Trials with ghosts, VS against 7 CPU racers, Battle (Balloon + Shine Runners, 6 arenas), Mission Mode (63 missions + bosses)
- **Faithful presentation**: original menu/HUD graphics, item roulette, font, music, voices and sound effects extracted from the ROM
- **Memory Card save**, emblem editor, records, unlocks, trophies and rankings
- **Runs everywhere a PS2 homebrew should**: PCSX2, OPL (Apps or ISO in the `DVD` folder) and uLaunchELF on real hardware
- **One-click ISO builder** (`gerar_iso.bat`) producing a native disc image (`SYSTEM.CNF` + `SLUS_989.99` + assets)

## How it works

```
Your European ROM (.nds)
        │  drag onto gerar_assets.bat
        ▼
   assets/  (tracks, karts, UI, audio — generated locally, never bundled)
        │
        ▼
mkds-ps2.elf  ──►  PCSX2 (assets next to the ELF, host filesystem on)
              └─►  Real PS2 via OPL Apps (APPS/MKDSPS2 + MKDSPS2/assets)
              └─►  ISO in OPL's DVD folder (gerar_iso.bat)
```

The converter in `tools/extrator/` decodes the ROM formats (NSBMD/NSBTX models and textures, KCL collision, NKM course data, SDAT audio sequences, NCGR/NCLR/NSCR/NCER/BNCL UI graphics, NFTR font, BMG text) and emits compact PS2-ready assets. Music sequences are rendered offline with the original instruments into Sony ADPCM for the SPU2.

## PS2 limits respected

| Resource | Budget |
|---|---|
| EE RAM | 32 MB |
| GS VRAM | 4 MB (640×448i, double buffer + Z16 + palettized textures) |
| SPU2 RAM | 2 MB (one music track + voices/SFX at a time) |

No PC excess: no 120 FPS, no 4K, no widescreen — only what the console does well.

## Building

Requirements: [ps2dev](https://github.com/ps2dev/ps2dev) toolchain, ps2sdk and gsKit.

```sh
./build.sh        # builds mkds-ps2.elf (MIPS R5900, 0 warnings)
```

Host tests (no console needed) live in `tests/` and cover menus, modes, items, race simulation, audio/font parsing and track loading against generated assets.

## Generating assets

1. Dump your own European Mario Kart DS ROM.
2. Drag the `.nds` file onto `gerar_assets.bat` (Windows) or run `gerar_assets.sh` (Linux).
3. Wait for the progress percentage to reach the final `PRONTO` message. The `assets/` folder is ready.

## Playing

- **PCSX2**: put `assets/` next to `mkds-ps2.elf`, enable *Settings → Emulation → Enable Host Filesystem*, then *System → Start File*.
- **Real PS2 (OPL Apps)**: copy `APPS/MKDSPS2/` (ELF + `title.cfg` + `audsrv.irx`) and `MKDSPS2/assets/` to the root of your HDD/USB, open OPL → Apps → MKDS-PS2.
- **Real PS2 (ISO)**: run `gerar_iso.bat`, copy `mkds-ps2.iso` into OPL's `DVD` folder.

Controls: **X** accelerate/confirm, **Square** brake/reverse, **R1 + direction** drift, **L1/Circle** use item, **SELECT** minimap mode, **START** pause/skip.

## Project layout

```
src/        Game code in C for the Emotion Engine
include/    Headers
tools/      ROM asset converter (Python)
tests/      Host tests
docs/       Reverse-engineering notes and UI fidelity documentation
Makefile    PS2 build
gerar_*     One-click asset and ISO generation scripts
```

## Status

Work in progress, developed iteratively with real-hardware testing. Known remaining items include bit-exact staff ghosts, per-pixel fog (a GS hardware limit), and final visual/audio confirmation on real hardware. See `docs/` for the detailed, honest status of every subsystem.

## Legal

This is a clean-room-style homebrew port for personal use. **No Nintendo assets, ROMs or copyrighted data are included in this repository** — everything game-specific is generated locally from a ROM you dump yourself. Mario Kart is a trademark of Nintendo. This project is not affiliated with or endorsed by Nintendo or Sony.

## Credits and references

This project was built with AI assistance, directed and tested on real hardware by a beginner learning programming. It stands on the shoulders of:

- **mkds-main** — Mario Kart DS decompilation (logic and constants reference)
- **DS-Kart-Recompiled** — C recompilation project (strategy reference)
- **MKDSrust** — Rust PC version (single-screen HUD/minimap layout reference)
- **ps2sdk / gsKit / ps2dev** — PlayStation 2 homebrew toolchain and libraries
- Spriters Resource / Models Resource — appearance comparison only; no assets taken

No Nintendo assets are included. Everything game-specific is generated from your own European ROM.
