#!/usr/bin/env python3
# test_audio_font.py - fase 6 etapa B: prova com a ROM do usuario.
# Uso: python3 tools/extrator/test_audio_font.py ROM.nds|ROM.zip
# Sem ROM: pula (exit 0). Nao grava asset nenhum.
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import audio_sdat
import converter
import font_assets

fails = []


def check(cond, msg):
    print(('ok: ' if cond else 'FALHA: ') + msg)
    if not cond:
        fails.append(msg)


def main():
    if len(sys.argv) < 2 or not Path(sys.argv[1]).exists():
        print('sem ROM: teste pulado')
        return 0
    fs = converter.nitrofs(converter.read_rom(sys.argv[1]))
    sdat = fs['data/Sound/sound_data.sdat']
    sd = audio_sdat.Sdat(sdat)
    check(len(sd.ssar) == 5, f'5 SSAR (achei {len(sd.ssar)})')
    # ids SSAR0 dos itens existem e renderizam com som
    for name, sid, _loop, _max in audio_sdat.SFX_IDS:
        r = audio_sdat.render_ssar(sd, 0, sid, 11025)
        check(r is not None and r['peak'] > 0.01,
              f'{name} SSAR0 0x{sid:02x} peak '
              f"{r['peak']:.3f}" if r else f'{name} ausente')
    # vozes: 13 sets x 14, nenhuma muda, reserva dos 8 piores
    spu = []
    for vs in range(13):
        _blob, rep = audio_sdat.build_voice_set(sdat, vs)
        check(rep['count'] == 14 and not rep['silent'],
              f"voz {audio_sdat.VOICE_SETS[vs]}: 14 amostras, "
              f"mudas={rep['silent']}")
        spu.append(rep['spu2_bytes'])
    reserve = sum(sorted(spu, reverse=True)[:8])
    print(f'reserva vozes (8 sets): {reserve} B')
    check(audio_sdat.MENU_CHAR_VOICE_SET ==
          [4, 3, 5, 7, 1, 0, 6, 2, 8, 10, 9, 11],
          'mapa menu->set de voz igual ao audio.c')
    # pista SEQ74 + vozes cabem na SPU2 (baixando a musica se preciso)
    rate = 18000
    while True:
        _blob, rep = audio_sdat.build_audio(
            sdat, music_seq=74, music_rate=rate, reserve_bytes=reserve)
        if rep['spu2']['fits'] or rate <= 10000:
            break
        rate -= 2000
    check(rep['spu2']['fits'],
          f"SEQ74 @{rate}Hz + SFX itens + estrela + vozes: SPU2 "
          f"{rep['spu2']['total']}/{rep['spu2']['limit']}")
    check(rep['star']['seq'] == 0x49 and rep['star']['sec'] > 5,
          f"musica da estrela SEQ73 {rep['star']['sec']}s loop")
    names = [s['name'] for s in rep['samples']]
    check(len(names) == len(set(names)), 'nomes MK2A sem duplicata')
    # fonte/textos
    blob, frep = font_assets.build_font(fs, converter.open_carc)
    check(blob[:4] == b'MK2F', 'font.mk2f magic')
    for fname, fi in frep['fonts'].items():
        check(fi['glyphs'] > 400 and fi['cmap'] > 400,
              f"NFTR {fname}: {fi['glyphs']} glifos {fi['cell']}")
    check(frep['strings'] > 700, f"BMG: {frep['strings']} textos")
    check(frep['labels'] > 300, f"BNLL: {frep['labels']} rotulos")
    main2d, _ = converter.open_carc(fs['data/Main2D_us.carc'])
    strs, _esc = font_assets.parse_bmg(main2d['common.bmg'])
    check(strs[45] == 'FIGURE-8 CIRCUIT' and strs[37] == 'MUSHROOM CUP',
          'BMG common: copa[37]/pista[45] originais')
    menu, _ = converter.open_carc(fs['data/Scene/Menu_us.carc'])
    labs = font_assets.parse_bnll(menu['common/select_cup_m.bnll'])
    check(len(labs) == 4 and labs[0]['x'] == 5 and labs[0]['y'] == 151,
          'BNLL select_cup_m: 4 rotulos, primeiro em (5,151)')
    print('FALHAS:', len(fails)) if fails else print('TODOS OK')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
