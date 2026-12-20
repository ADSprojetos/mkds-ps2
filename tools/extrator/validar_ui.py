#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
validar_ui.py - valida assets/ui/*.mk2u relendo o binario (MK2U v1).

Confere estrutura (magic/versao/offsets/dimensoes pot. de 2/tamanho
dos dados por formato/nomes unicos/layouts validos), decodifica as
imagens de volta p/ RGBA (PSMT8 com CLUT CSM1, PSMT4, CT32) e,
com --preview-dir, gera PNGs de conferencia: folha por bundle e
telas compostas (titulo/modo/motor/copa/personagem/kart/recordes/
opcoes/resultados/caixa de item) montadas so com imagens do bundle.

Uso: python3 tools/extrator/validar_ui.py assets [--preview-dir DIR]
Sai com codigo != 0 se algo falhar.
"""
import argparse
import struct
import sys
from pathlib import Path

import numpy as np


def u16(b, o):
    return struct.unpack_from('<H', b, o)[0]


def s16(b, o):
    return struct.unpack_from('<h', b, o)[0]


def u32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def decode_image(b, e):
    """Entrada de imagem MK2U -> RGBA (h,w,4) recortado."""
    w, h, tw, th = u16(e, 28), u16(e, 30), u16(e, 32), u16(e, 34)
    fmt = e[36]
    data = b[u32(e, 40):u32(e, 40) + u32(e, 44)]
    clut = b[u32(e, 48):u32(e, 48) + u32(e, 52)]
    if fmt == 2:  # CT32, alpha 0..128 -> 0..255
        img = np.frombuffer(data, dtype=np.uint8).reshape(th, tw, 4).copy()
        img[..., 3] = np.minimum(255, img[..., 3].astype(int) * 2)
        return img[:h, :w]
    pal = np.frombuffer(clut, dtype=np.uint8).reshape(-1, 4).copy()
    pal[:, 3] = np.minimum(255, pal[:, 3].astype(int) * 2)
    if fmt == 0:  # PSMT8: CLUT em ordem CSM1, desfaz o swizzle
        linear = np.zeros_like(pal)
        for i in range(len(pal)):
            j = (i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)
            linear[i] = pal[j]
        pal = linear
        idx = np.frombuffer(data, dtype=np.uint8).reshape(th, tw)
    else:  # PSMT4
        raw = np.frombuffer(data, dtype=np.uint8)
        idx = np.empty(len(raw) * 2, dtype=np.uint8)
        idx[0::2] = raw & 15
        idx[1::2] = raw >> 4
        idx = idx.reshape(th, tw)
    return pal[idx][:h, :w]


def load_bundle(path):
    b = Path(path).read_bytes()
    assert b[:4] == b'MK2U', f'{path}: magic {b[:4]!r}'
    assert u16(b, 4) == 1 and u16(b, 6) == 64, f'{path}: versao/header'
    total = u32(b, 32)
    assert total == len(b), f'{path}: total {total} != arquivo {len(b)}'
    ni, nl = u32(b, 12), u32(b, 16)
    ofs_img, ofs_lay = u32(b, 20), u32(b, 24)
    images, names = [], set()
    for i in range(ni):
        e = b[ofs_img + i * 64:ofs_img + (i + 1) * 64]
        name = e[:24].split(b'\0')[0].decode('ascii')
        assert name and name not in names, f'{path}: nome {name!r} duplicado/vazio'
        names.add(name)
        w, h, tw, th = u16(e, 28), u16(e, 30), u16(e, 32), u16(e, 34)
        fmt = e[36]
        assert 0 < w <= tw and 0 < h <= th, f'{path}/{name}: dimensoes'
        assert tw & (tw - 1) == 0 and th & (th - 1) == 0, \
            f'{path}/{name}: textura nao e potencia de 2'
        expect = {0: tw * th, 1: tw * th // 2, 2: tw * th * 4}[fmt]
        assert u32(e, 44) == expect, \
            f'{path}/{name}: data_size {u32(e, 44)} != {expect}'
        assert u32(e, 40) + u32(e, 44) <= total, f'{path}/{name}: data fora'
        if u32(e, 52):
            assert u32(e, 48) + u32(e, 52) <= total, f'{path}/{name}: clut fora'
        rgba = decode_image(b, e)
        images.append(dict(name=name, w=w, h=h, tw=tw, th=th, fmt=fmt,
                           ox=s16(e, 24), oy=s16(e, 26),
                           exact=bool(e[37] & 2), vram=u32(e, 56),
                           rgba=rgba, opaque=int((rgba[..., 3] > 0).sum())))
    layouts = []
    for i in range(nl):
        l = b[ofs_lay + i * 32:ofs_lay + (i + 1) * 32]
        group = l[:16].split(b'\0')[0].decode('ascii')
        img = u16(l, 16)
        assert img < ni, f'{path}: layout {group} imagem {img} invalida'
        layouts.append(dict(group=group, image=images[img]['name'],
                            x=s16(l, 18), y=s16(l, 20), flags=u16(l, 22)))
    return dict(name=b[36:64].split(b'\0')[0].decode('ascii'),
                bytes=len(b), images=images, layouts=layouts,
                by_name={i['name']: i for i in images})


def paste(canvas, img, x, y):
    """Cola imagem (com origem) ancorada em (x,y) DS sobre o canvas."""
    if img is None:
        return
    rgba = img['rgba']
    dx, dy = x + img['ox'], y + img['oy']
    x0, y0 = max(0, dx), max(0, dy)
    x1 = min(canvas.shape[1], dx + rgba.shape[1])
    y1 = min(canvas.shape[0], dy + rgba.shape[0])
    if x1 <= x0 or y1 <= y0:
        return
    sub = rgba[y0 - dy:y1 - dy, x0 - dx:x1 - dx]
    region = canvas[y0:y1, x0:x1]
    m = sub[..., 3] > 0
    region[m] = sub[m]
    canvas[y0:y1, x0:x1] = region


def screen(bundle, bg_name, items):
    """Canvas DS 256x192: fundo + [(nome, x, y)] ancorados."""
    canvas = np.zeros((192, 256, 4), dtype=np.uint8)
    canvas[:] = (24, 60, 120, 255)
    if bg_name:
        paste(canvas, bundle['by_name'].get(bg_name), 0, 0)
    for name, x, y in items:
        paste(canvas, bundle['by_name'].get(name), x, y)
    return canvas


def composed_screens(bundles):
    """Telas compostas de conferencia (posicoes inferidas do layout
    original/BNCL; nao e' a integracao final do menu.c)."""
    out = {}
    t, m, e = bundles['title'], bundles['menu'], bundles['engine']
    c, k, cup = bundles['char'], bundles['kart'], bundles['cup']
    hud, rec = bundles['hud'], bundles['record']
    opt, res = bundles['option'], bundles['result']
    # titulo: tela de cima (arte+logo) e de baixo (fundo+botoes)
    top = screen(t, 'title_top', [])
    sub = screen(t, 'title_sub_bg', [
        ('btn_single_on', 128, 24), ('btn_multi_off', 128, 70),
        ('btn_wfc_off', 128, 116), ('press_a0', 128, 168)])
    out['tela_titulo'] = np.hstack([top, sub])
    # modo: fundo sub + 5 botoes (BNCL y=22,56,90,124,158; barra 208
    # centrada => ancora x=128)
    out['tela_modo'] = screen(m, 'back_s', [
        ('btn_gp_on', 128, 38), ('btn_tt_off', 128, 72),
        ('btn_vs2_off', 128, 106), ('btn_battle_off', 128, 140),
        ('btn_mission_off', 128, 174)])
    # motor: titulo + botoes engine_s + rotulos cc
    # botoes engine_s sao 136x72: grade 2x2 na tela de baixo original
    out['tela_motor'] = screen(e, None, [
        ('engine_title', 128, 20), ('engine_s01', 64, 84),
        ('engine_s03', 192, 84), ('engine_s07', 64, 156),
        ('engine_s10', 192, 156)])
    # copa: painel + titulo + nome + picture da pista
    out['tela_copa'] = screen(cup, None, [
        ('cup_panel', 0, 0), ('cup_title', 128, 16),
        ('cup_name0', 88, 58), ('pic_nitro01', 0, 0),
        ('cup_mark00', 16, 160), ('trophy00', 48, 160)])
    # personagem: titulo + nome + grade de icones L
    items = [('char_title', 88, 16), ('name_mario', 72, 48)]
    for i in range(12):
        items.append((f'player_l{i:02d}', 32 + (i % 4) * 56,
                      104 + (i // 4) * 40))
    out['tela_personagem'] = screen(c, None, items)
    # kart: fundo sub + icones dos karts do Mario e grade
    items = [(f'kart_icona{i:02d}', 48 + i * 80, 176) for i in range(3)]
    out['tela_kart'] = screen(k, 'kart_s_bg', items)
    # recordes / opcoes: fundo main + botoes sub
    out['tela_recordes'] = screen(rec, 'record_top_m', [
        ('record_top_s01', 128, 96), ('record_top_s03', 96, 96),
        ('record_top_s00', 128, 136), ('record_top_s04', 96, 136),
        ('record_top_s00', 128, 176), ('record_top_s05', 96, 176)])
    out['tela_opcoes'] = screen(opt, 'option_top_m', [
        ('option_top_s01', 128, 80), ('option_top_s03', 96, 80),
        ('option_top_s00', 128, 120), ('option_top_s04', 96, 120),
        ('option_top_s00', 128, 160), ('option_top_s05', 96, 160)])
    # resultados: fundo + congrats + rank
    out['tela_resultados'] = screen(res, 'result_m1', [
        ('congrats', 128, 24), ('result_m04', 64, 64),
        ('cupname_left00', 88, 88)])
    # caixa de item: moldura vazia, com item, roleta (2 icones), pos/lap
    canvas = np.zeros((192, 256, 4), dtype=np.uint8)
    canvas[:] = (70, 140, 70, 255)
    paste(canvas, hud['by_name'].get('itembox_frame'), 32, 32)
    paste(canvas, hud['by_name'].get('itembox_frame'), 96, 32)
    paste(canvas, hud['by_name'].get('item_mushroom'), 96, 32)
    paste(canvas, hud['by_name'].get('itembox_frame'), 160, 32)
    paste(canvas, hud['by_name'].get('item_star'), 160, 20)
    paste(canvas, hud['by_name'].get('item_red_shell'), 160, 44)
    paste(canvas, hud['by_name'].get('pos2'), 32, 160)
    # LAP: celulas ancoradas pela direita (origem -102/-37/...)
    paste(canvas, hud['by_name'].get('lap_label'), 248, 32)
    paste(canvas, hud['by_name'].get('lap_digit1'), 248, 32)
    paste(canvas, hud['by_name'].get('lap_slash3'), 248, 32)
    out['tela_hud_item'] = canvas
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('assets', help='pasta de assets (contem ui/)')
    ap.add_argument('--preview-dir', default=None)
    args = ap.parse_args()
    ui_dir = Path(args.assets) / 'ui'
    bundles = {}
    for path in sorted(ui_dir.glob('*.mk2u')):
        b = load_bundle(path)
        bundles[b['name']] = b
        exact = sum(1 for i in b['images'] if i['exact'])
        print(f"{path.name}: {len(b['images'])} imagens "
              f"({exact} cores exatas), {len(b['layouts'])} layouts, "
              f"{b['bytes']} B, VRAM se tudo subir "
              f"{sum(i['vram'] for i in b['images'])} B")
    assert bundles, f'nenhum .mk2u em {ui_dir}'
    # checagens semanticas minimas (caixa de item fiel e prioridade)
    hud = bundles['hud']['by_name']
    for name in ['itembox_frame', 'itembox_blue', 'itembox_red',
                 'item_mushroom', 'item_red_shell', 'item_green_shell',
                 'item_banana', 'item_fake_box', 'item_star',
                 'item_lightning', 'item_blue_shell', 'item_bullet',
                 'item_blooper', 'item_boo', 'item_bobomb',
                 'item_golden_mush', 'pos1', 'pos8', 'lap_label']:
        assert name in hud and hud[name]['opaque'] > 50, \
            f'hud: {name} ausente/vazio'
    assert hud['itembox_frame']['w'] == 38 and hud['itembox_frame']['h'] == 38
    assert bundles['title']['by_name']['title_top']['opaque'] > 40000
    assert bundles['cup']['by_name']['pic_nitro01']['opaque'] > 1000
    print(f"OK: {len(bundles)} bundles, "
          f"{sum(len(b['images']) for b in bundles.values())} imagens")
    if args.preview_dir:
        from PIL import Image
        out = Path(args.preview_dir)
        out.mkdir(parents=True, exist_ok=True)
        for name, canvas in composed_screens(bundles).items():
            im = Image.fromarray(canvas, 'RGBA').convert('RGB')
            im = im.resize((im.width * 2, im.height * 2), Image.NEAREST)
            im.save(out / f'{name}.png')
            print(f'preview {out / (name + ".png")}')


if __name__ == '__main__':
    main()
