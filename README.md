# MKDS-PS2

**A native PlayStation 2 port of Mario Kart DS, written in C for the Emotion Engine with gsKit.**

![Platform](https://img.shields.io/badge/platform-PlayStation%202-003791)
![Language](https://img.shields.io/badge/language-C%20%7C%20Python-555555)
![Toolchain](https://img.shields.io/badge/toolchain-ps2dev%20v2.0.0-2ea44f)
![Status](https://img.shields.io/badge/status-advanced%20alpha-orange)

> [!IMPORTANT]
> **Bring your own ROM.** This repository ships **no ROM, BIOS or Nintendo asset files**. Game assets are generated locally from a Mario Kart DS ROM that you dumped from your own copy.
> This is an unofficial fan project, not affiliated with or endorsed by Nintendo.

## Contents

- [Overview](#overview)
- [Features](#features)
- [Technical overview](#technical-overview)
- [Getting started](#getting-started)
- [Controls](#controls)
- [Testing](#testing)
- [Tooling](#tooling)
- [Known issues](#known-issues)
- [Contributing](#contributing)
- [Credits](#credits)
- [Legal](#legal)

## Overview

MKDS-PS2 is **not an emulator**. The game runs as a native PS2 executable: logic is reimplemented in C, using community decompilation and recompilation projects as behavioural references, while a Python pipeline converts data from your ROM into PS2-friendly formats.

It targets real hardware (via OPL or uLaunchELF) and the PCSX2 emulator, with a single-screen 4:3 presentation designed with CRT televisions in mind.

**Project status: advanced alpha.** The full game loop is playable, from the title screen through menus, character and kart selection, and racing. See [Known issues](#known-issues) before reporting a bug.

## Features

- **Game modes:** Grand Prix, Time Trial, VS, Battle and Missions.
- **Content:** 32 race tracks, 6 battle arenas, 27 karts and animated drivers.
- **Single-screen layout:** the two DS screens are merged into one TV picture, with the map and HUD overlaid inside the CRT safe area.
- **ROM-sourced assets:** models, textures, UI, font, music and voices are converted from your own copy.
- **Native saves:** versioned save data on the PS2 Memory Card (not compatible with DS saves).
- **Built-in diagnostics:** on-screen FPS, frame time, RAM and VRAM overlay.
- **Offline, single-player:** no multiplayer or online services. All content is unlocked from the start.

## Technical overview

### Pipeline

```mermaid
flowchart LR
    ROM["Your .nds ROM"] --> CONV["converter.py"]
    CONV --> ASSETS["assets/"]
    SRC["src/ + include/"] --> TC["ps2dev toolchain"]
    TC --> ELF["mkds-ps2.elf"]
    ASSETS --> RUN["PS2 / PCSX2"]
    ELF --> RUN
```

### Runtime

| Subsystem | Implementation |
| --- | --- |
| Video | gsKit, NTSC 640×448 interlaced, 32-bit color, 16-bit Z-buffer |
| Geometry | Transform and clipping on the EE, textured primitives submitted to the GS |
| Timing | Fixed 60 Hz simulation, rendering every second VSync (~29.97 FPS target) |
| Physics | Native fixed-point physics with collision against track triangle data |
| Audio | `audsrv` on the SPU2 with Sony ADPCM samples, loaded off the main thread |
| Input | DualShock 2 through `libpad` |
| Storage | Embedded BDM driver stack for USB mass storage; ISO9660 for disc images |
| Memory | Cooperative asset streaming, separate menu and race memory blocks, content cache |

The design is bounded by the console's **32 MB of EE RAM**, **4 MB of GS VRAM** and **2 MB of SPU2 RAM**.

### Source layout

```
mkds-ps2/
├── src/                Game and platform code
├── include/            Module interfaces
├── tests/              Host-side test suites and PS2SDK shims
├── tools/
│   ├── extractor/      ROM asset conversion pipeline
│   └── package_iso.py  PS2 ISO builder
├── build.sh            Release build script
├── generate_assets.*   One-step asset generation (.sh / .bat)
└── Makefile
```

| Modules | Responsibility |
| --- | --- |
| `main.c` | Entry point, game flow and frame loop |
| `race.c`, `items.c`, `lakitu.c` | Physics, collision, opponents, laps, items and race events |
| `menu.c`, `modes.c`, `pause_menu.c` | Menu state machine and offline game modes |
| `fase6.c` | CPU behaviour, scoring, missions and staff ghosts |
| `mesh.c`, `scene.c`, `drift_fx.c` | 3D pipeline, model loading and particle effects |
| `hud.c`, `font.c`, `ui_assets.c` | HUD, text and UI textures |
| `audio.c` | Music, sound effects and voices |
| `assets.c`, `asset_stream.c`, `mem_blocks.c` | File access, streaming and memory budgets |
| `save_mc.c`, `pad_input.c` | Memory Card saves and controller input |
| `perf.c`, `diag_overlay.c` | Frame pacing and diagnostics |

## Getting started

### Prerequisites

| Requirement | Needed for |
| --- | --- |
| [ps2dev](https://github.com/ps2dev/ps2dev) v2.0.0 (PS2SDK + gsKit) | Building the ELF |
| Python 3 with `numpy` and `Pillow` | Generating assets |
| A Mario Kart DS ROM dumped from your own copy (`.nds`, or `.zip` containing it) | Generating assets |

**Required ROM: European (EUR) release only.** This project depends exclusively on the European version of *Mario Kart DS*. ROMs from other regions (USA, Japan, etc.) are not supported and may cause asset extraction or runtime failures.

| ROM identification | Required value |
| --- | --- |
| Region | Europe (EUR) |
| Game ID | `AMCP` |
| SHA-1 | `ce97d9b43f0d3ca0d48b781983e8a16f6393378f` |

Before generating assets, verify that your legally dumped ROM matches **both** the Game ID and SHA-1 above. The European release is the project's required development reference; a ROM from another region is not a substitute.

### 1. Build

```sh
export PS2DEV=/path/to/ps2dev
sh build.sh
```

| Output | Description |
| --- | --- |
| `mkds-ps2.elf` | Stripped release executable |
| `mkds-ps2-debug.elf` | Executable with symbols |
| `audsrv.irx` | Audio driver module |
| `opl/APPS/MKDSPS2/` | OPL-ready copy of the ELF and audio driver |

The build is expected to finish with **zero warnings**. It does not require a ROM.

### 2. Generate assets

**Linux / macOS**

```sh
./generate_assets.sh "path/to/your-rom.nds"
```

**Windows:** drag the `.nds` file onto `generate_assets.bat`.

The scripts install missing Python packages on first run and write everything to `assets/`. To run the converter directly:

```sh
python3 tools/extractor/converter.py "your-rom.nds" --output assets
```

### 3. Run

<details>
<summary><b>OPL (real hardware)</b></summary>

Arrange the files on your USB drive or HDD as follows:

```
APPS/MKDSPS2/
├── MKDSPS2.ELF
├── title.cfg
├── audsrv.irx
└── assets/
```

`title.cfg` registers the game in OPL's APPS menu:

```ini
title=MKDS-PS2
boot=MKDSPS2.ELF
```

</details>

<details>
<summary><b>uLaunchELF (real hardware)</b></summary>

```
MKDSPS2/
├── mkds-ps2.elf
├── audsrv.irx
└── assets/
```

Launch `mkds-ps2.elf` from the file browser.

</details>

<details>
<summary><b>PCSX2</b></summary>

1. Place `assets/` next to `mkds-ps2.elf`.
2. Enable **Settings → Emulation → Host filesystem**.
3. Select **System → Start File…** and open `mkds-ps2.elf`.

</details>

<details>
<summary><b>ISO image</b></summary>

```sh
python3 tools/package_iso.py
```

This packs the ELF and your generated assets into `mkds-ps2.iso`. The image contains data from your ROM: it is for personal use only and must not be distributed.

</details>

## USB drive folder structure

In the trees below, `PENDRIVE/` is the root of your USB drive. Use the layout that matches your loader.

**OPL**

```
PENDRIVE/
└── APPS/
    └── MKDSPS2/
        ├── MKDSPS2.ELF
        ├── title.cfg
        ├── audsrv.irx
        └── assets/
```

**uLaunchELF**

```
PENDRIVE/
└── MKDSPS2/
    ├── mkds-ps2.elf
    ├── audsrv.irx
    └── assets/
```

- **PCSX2:** the PCSX2 folder is for use on your PC only. Do not copy it to the USB drive.
- **Updating:** replace the whole `MKDSPS2/` folder. Never mix an old ELF with new assets, or a new ELF with old assets.
- **Assets:** `assets/` must be generated from your own ROM (see [Generate assets](#2-generate-assets)).

## Controls

Face buttons follow the DS **positional** layout.

| PS2 | DS | Action |
| --- | --- | --- |
| Left stick / D-pad | Control Pad | Steering and menu navigation |
| ○ Circle | A | Accelerate / confirm |
| ✕ Cross | B | Brake, reverse / back |
| △ Triangle | X | Look back (hold) |
| □ Square / SELECT | Y | Toggle minimap |
| R1 / R2 | R | Hop and drift |
| L1 | L | Use item (hold / release) |
| L2 | SELECT / mic | Inflate balloon (Battle) |
| Right stick up / down | — | Alternative accelerate / reverse |
| START | START | Pause |
| L3 + R3 | — | Toggle diagnostics overlay |

## Testing

Core logic is kept separate from the hardware layer where possible, so it can be tested on a PC with `gcc`. Each file in `tests/` documents its own compile command in its header. For example:

```sh
gcc -Wall -Wextra -Iinclude tests/kart_collision_host_test.c \
    -lm -o /tmp/kart_collision_host_test && /tmp/kart_collision_host_test
```

Some suites also require generated assets.

## Tooling

| Tool | Purpose |
| --- | --- |
| `tools/extractor/converter.py` | Main ROM → `assets/` converter, with manifest and reports |
| `tools/extractor/extract_assets.py` | Raw NitroFS extraction and ROM inventory |
| `tools/extractor/validate_ui.py` | Validates converted UI files, with optional PNG previews |
| `tools/extractor/upscale.py` | Selective 2× upscaling and VRAM repacking of model bundles |
| `tools/extractor/upscale_ui.py` | Selective 2× upscaling of title and background art |
| `tools/package_iso.py` | PS2 ISO builder for personal use |

## Known issues

| Area | Description |
| --- | --- |
| Audio | Music can overlap between scenes; some voices and effects do not yet match the original in every situation. |
| Performance | High CPU and RAM load with full grids; frame rate may drop with many karts on screen. |
| Rendering | Artifacts in drift flame and smoke effects and minimap markers. |
| Race start | Countdown and start behaviour need refinement. |
| Battle | The DS balloon-battle track has a known bug. |
| Hardware | The latest build still needs validation on a real PS2 (sound, wheels, camera). PCSX2 is the current reference. |

## Contributing

Bug reports and pull requests are welcome.

- **Reports:** state whether you used PCSX2 or real hardware, the loader, and the steps to reproduce. A photo or video with the diagnostics overlay (L3 + R3) helps.
- **Pull requests:** keep the build at zero warnings and run the relevant host tests.
- **Never commit** ROMs, BIOS files, generated assets or ISO images.

## Credits

- [ps2dev](https://github.com/ps2dev), PS2SDK and gsKit for the toolchain and libraries.
- **DS-Kart-Recompiled**, **MKDSrust** and the **mkds-main** decompilation, used as format and behaviour references.

## Legal

This is an unofficial, non-commercial fan project. It is not affiliated with, sponsored or endorsed by Nintendo or Sony. Mario Kart is a trademark of Nintendo; PlayStation is a trademark of Sony Interactive Entertainment. You must supply your own legally obtained copy of Mario Kart DS, and nothing generated from it may be redistributed.
