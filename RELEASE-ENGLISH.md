# mkds-ps2 — English build (advanced alpha)

Native offline Mario Kart DS port to PlayStation 2, based on the approved
old build (menu, camera, scale and gameplay preserved) with proven fixes
on top. This package contains **no ROM, no BIOS and no Nintendo assets**:
bring your own legally dumped ROM and generate assets locally with
`generate_assets.sh` / `generate_assets.bat`.

## Controls (DS positional layout)

| PS2 pad | DS | Action |
| --- | --- | --- |
| Circle | A | Accelerate / confirm |
| Cross | B | Brake / reverse / back |
| Triangle | X | Look back (hold) |
| Square | Y | Toggle minimap (SELECT also toggles) |
| R1 / R2 | R | Drift (hop) |
| L1 | L | Use item (hold/release) |
| Right stick up/down | — | Alternative accelerate / reverse |
| START | START | Pause |
| L2 | SELECT/mic | Inflate balloon (Battle) |
| L3 + R3 | — | Diagnostics overlay |

## Verified
- EE build with ps2dev: 0 warnings.
- Host tests: pad mapping (DS layout + right stick), pause menu.
- Menu host test: navigation/emblem pass; 7 pre-existing failures about
  locked content (this build ships with everything unlocked).
- PCSX2 server capture: title, menu, selection, cup and race in English.

## Not verified
- Real PS2 hardware this round (sound by ear, peloton FPS, USB load times).
- Known issues carried over: music overlap between scenes, character
  voices/effects still being corrected, DS battle track bug, start
  countdown timing, high CPU/RAM load, some visual bugs.
- Baked UI textures inside generated assets may still show original
  artwork text; code-drawn text is English.

Rollback: `mkds-ps2-som-personagem.zip` (last build with sound proven
on real hardware). Replace the whole folder when installing; do not mix
ELF and assets from different builds.
