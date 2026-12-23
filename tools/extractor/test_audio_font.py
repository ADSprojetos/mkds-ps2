#!/usr/bin/env python3
# test_audio_font.py - phase 6 step B: tests with a user ROM.
# Usage: python3 tools/extractor/test_audio_font.py ROM.nds|ROM.zip
# Without a ROM: skips (exit 0). Writes no assets.
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import audio_sdat
import converter
import font_assets

fails = []


def check(cond, msg):
    print(('ok: ' if cond else 'FAILURE: ') + msg)
    if not cond:
        fails.append(msg)


def main():
    if len(sys.argv) < 2 or not Path(sys.argv[1]).exists():
        print('no ROM: test skipped')
        return 0
    fs = converter.nitrofs(converter.read_rom(sys.argv[1]))
    sdat = fs['data/Sound/sound_data.sdat']
    sd = audio_sdat.Sdat(sdat)
    check(len(sd.ssar) == 5, f'5 SSAR (found {len(sd.ssar)})')
    # item SSAR0 ids exist and render with sound
    for name, sid, _loop, _max in audio_sdat.SFX_IDS:
        r = audio_sdat.render_ssar(sd, 0, sid, 11025)
        check(r is not None and r['peak'] > 0.01,
              f'{name} SSAR0 0x{sid:02x} peak '
              f"{r['peak']:.3f}" if r else f'{name} missing')
    # voices: 13 sets x 14, none silent, reserve for the 8 largest
    spu = []
    for vs in range(13):
        _blob, rep = audio_sdat.build_voice_set(sdat, vs)
        check(rep['count'] == 14 and not rep['silent'],
              f"voice {audio_sdat.VOICE_SETS[vs]}: 14 samples, "
              f"silent={rep['silent']}")
        spu.append(rep['spu2_bytes'])
    reserve = sum(sorted(spu, reverse=True)[:8])
    print(f'voice reserve (8 sets): {reserve} B')
    check(audio_sdat.MENU_CHAR_VOICE_SET ==
          [4, 3, 5, 7, 1, 0, 6, 2, 8, 10, 9, 11],
          'menu->voice set map matches audio.c')
    # track SEQ74 + voices fit in SPU2 (lowering the music rate if needed)
    rate = 18000
    while True:
        _blob, rep = audio_sdat.build_audio(
            sdat, music_seq=74, music_rate=rate, reserve_bytes=reserve)
        if rep['spu2']['fits'] or rate <= 10000:
            break
        rate -= 2000
    check(rep['spu2']['fits'],
          f"SEQ74 @{rate}Hz + SFX items + star + voices: SPU2 "
          f"{rep['spu2']['total']}/{rep['spu2']['limit']}")
    check(rep['star']['seq'] == 0x49 and rep['star']['sec'] > 5,
          f"star music SEQ73 {rep['star']['sec']}s loop")
    names = [s['name'] for s in rep['samples']]
    check(len(names) == len(set(names)), 'MK2A names without duplicates')
    check(not any(n.startswith('sfx_menu') for n in names),
          'workstream22: track MK2A without menu SFX (SPU2 slack)')
    # workstream 22: menu SFX render with sound
    for name, sid, _loop, _max in audio_sdat.MENU_SFX_IDS:
        r = audio_sdat.render_ssar(sd, 0, sid, 11025)
        check(r is not None and r['peak'] > 0.01,
              f'{name} SSAR0 {sid} peak '
              f"{r['peak']:.3f}" if r else f'{name} missing')
    # workstream 22: jingle SEQ75 is not silent (rendered with tail)
    mono, sec = audio_sdat._render_boot_jingle(sd, 11025)
    check(sec > 2 and float(abs(mono).max()) > 0.1,
          f'sfx_boot SEQ75 {sec:.2f}s peak '
          f'{float(abs(mono).max()):.3f}')
    check(converter.RESULT_AUDIO_SEQS == {63, 64, 65, 66, 67, 68},
          'workstream22: results/ceremony SEQ 63..68')
    # font/text
    blob, frep = font_assets.build_font(fs, converter.open_carc)
    check(blob[:4] == b'MK2F', 'font.mk2f magic')
    for fname, fi in frep['fonts'].items():
        check(fi['glyphs'] > 400 and fi['cmap'] > 400,
              f"NFTR {fname}: {fi['glyphs']} glyphs {fi['cell']}")
    check(frep['strings'] > 700, f"BMG: {frep['strings']} strings")
    check(frep['labels'] > 300, f"BNLL: {frep['labels']} labels")
    main2d, _ = converter.open_carc(fs['data/Main2D_us.carc'])
    strs, _esc = font_assets.parse_bmg(main2d['common.bmg'])
    check(strs[45] == 'FIGURE-8 CIRCUIT' and strs[37] == 'MUSHROOM CUP',
          'BMG common: cup[37]/track[45] as in the original')
    menu, _ = converter.open_carc(fs['data/Scene/Menu_us.carc'])
    labs = font_assets.parse_bnll(menu['common/select_cup_m.bnll'])
    check(len(labs) == 4 and labs[0]['x'] == 5 and labs[0]['y'] == 151,
          'BNLL select_cup_m: 4 labels, first at (5,151)')
    print('FAILURES:', len(fails)) if fails else print('ALL OK')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
