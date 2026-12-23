#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
ui_assets.py - MKDS-PS2 phase 5 (workstream A): ORIGINAL menu/HUD graphics.

Decodes the NitroSystem 2D formats the game uses on menu/HUD screens
and generates `assets/ui/*.mk2u` bundles ready for the PS2 GS:

  NCGR (RGCN/RAHC)  tiles 4bpp (depth=3) or 8bpp (depth=4), 8x8
  NCLR (RLCN/TTLP)  palette(s) BGR555 (256 entries; 16 palettes of 16
                    in the mode 4bpp)
  NSCR (RCSN/NRCS)  tilemap BG: input u16 = tile(0-9) flipX(10)
                    flipY(11) palette(12-15); index of color 0 =
                    transparent (DS hardware rule for BG and OBJ)
  NCER (RECN/KBEC)  OBJ cells: list of OAMs (DS attr0/1/2).
                    Tile mapping: 1D (NCER mapping=0, stride =
                    OBJ width in tiles) or 2D (mapping=4, stride
                    fixed at 32 tiles - the race_m/race_s/emblem case,
                    validated visually: without it the item icons
                    come out scrambled)
  BNCL (JNCL)       button/cell layout: entries (x, y, cell)
                    with s12 coordinates + flags in the high nibble
                    (validated: mode buttons at y=22,56,90,124,158;
                    kart icons at 16,16). BNLL (JNLL, text labels)
                    is not decoded here - see docs/FIDELIDADE-UI.md.

File pairing (validated by rendering PNGs from the European ROM):
the suffix-less .carc files store the common parts (palettes _a/_b, NCER, backgrounds) and the
`_us` ones store the English text (cell NCGR, NSCR). E.g.: mode cells
= Menu_us/single_play_select_mode_s.nce.* + palette
Menu/common/single_play_select_mode_s_o.NCLR.

Each generated image stores an ORIGIN (origin_x/y): for OBJ cells it is the
top-left corner relative to the cell anchor point
(OAMs have signed coordinates around the origin); for BG backgrounds it is the
crop corner (crop of the opaque rectangle) inside the 256x192 DS screen.
So the integration draws in DS coordinates and scales to 640x448.

MK2U FORMAT v1 (little-endian, blobs aligned to 16 bytes)
  Header 64B:
    0  char[4] magic "MK2U"
    4  u16 version=1        6  u16 header_size=64
    8  u32 flags (0)
    12 u32 num_images       16 u32 num_layouts
    20 u32 ofs_images       24 u32 ofs_layouts
    28 u32 ofs_data         32 u32 total_size
    36 char[28] bundle_name (NUL-padded, ex. "hud")
  Image 64B:
    0  char[24] name (NUL-padded, ASCII, ex. "item_mushroom")
    24 s16 origin_x         26 s16 origin_y   (coords DS)
    28 u16 width            30 u16 height     (pixels uteis)
    32 u16 tex_width        34 u16 tex_height (power of 2, with pad)
    36 u8  gs_format (0=PSMT8, 1=PSMT4, 2=CT32 - same convention MK2M)
    37 u8  flags (bit0 has pixel transparent, bit1 colors exact)
    38 u16 clut_entries
    40 u32 data_offset      44 u32 data_size
    48 u32 clut_offset      52 u32 clut_size
    56 u32 vram_bytes (data+CLUT, without arredondar for page)
    60 u32 reserved
    Data: indices linear row-major on tex_width x tex_height
    (PSMT8 1B/texel; PSMT4 nibble low = texel of the left; CT32
    RGBA8888 with alpha 0..128). CLUT RGBA8888 alpha 0..128; PSMT8 already
    in the order CSM1 of the GS (equal to the MK2M/scene.c), PSMT4 linear.
  Layout 32B (a input by item of BNCL):
    0  char[16] group (ex. "mode_s", "title_s", "cup_m")
    16 u16 image_index      18 s16 x          20 s16 y   (coords DS)
    22 u16 flags (nibbles altos raw of the BNCL: fx | fy<<4)
    24 u16 reserved         28 u32 reserved2
    Semantics: draw a image (with your origin) anchored in (x,y),
    in the order of the file; entries repetidas = states (normal/
    selected) - who integra chooses. Flags not decoded
    beyond of the coordinate s12.

None asset Nintendo and redistributed: everything and generated locally of the
ROM of the user. Requires numpy and Pillow (previews).
"""
import argparse
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import converter as C  # read_rom/nitrofs/open_carc/quantize/clut/pack

u16, s16, u32 = C.u16, C.s16, C.u32


# ------------------------------------------------------------------ Nitro 2D
def _sections(b):
    out, p = [], 16
    for _ in range(u16(b, 14)):
        if p + 8 > len(b):
            break
        size = u32(b, p + 4)
        out.append((b[p:p + 4].decode('latin1'), p, size))
        p += size
    return out


def parse_ncgr(b):
    """NCGR -> dict(depth 3=4bpp/4=8bpp, mapping, data, w/h in tiles)."""
    sec = {m: (o, s) for m, o, s in _sections(b)}
    o, _ = sec['RAHC']
    return dict(h_tiles=u16(b, o + 8), w_tiles=u16(b, o + 10),
                depth=u32(b, o + 12), mapping=u32(b, o + 16),
                data=b[o + 32:o + 32 + u32(b, o + 24)])


def parse_nclr(b):
    """NCLR -> list of colors RGBA (BGR555 expanded, alpha=255)."""
    sec = {m: (o, s) for m, o, s in _sections(b)}
    o, _ = sec['TTLP']
    size = u32(b, o + 16)
    raw = b[o + 24:o + 24 + size]
    return [C.rgb555(u16(raw, i * 2) & 0x7fff) for i in range(len(raw) // 2)]


def parse_nscr(b):
    """NSCR -> dict(w, h, cmode, entries) of the tilemap."""
    sec = {m: (o, s) for m, o, s in _sections(b)}
    o, _ = sec['NRCS']
    size = u32(b, o + 16)
    return dict(w=u16(b, o + 8), h=u16(b, o + 10), cmode=b[o + 12],
                entries=[u16(b, o + 20 + i * 2) for i in range(size // 2)])


OBJ_SIZES = {0: [(8, 8), (16, 16), (32, 32), (64, 64)],
             1: [(16, 8), (32, 8), (32, 16), (64, 32)],
             2: [(8, 16), (8, 32), (16, 32), (32, 64)]}


def parse_ncer(b):
    """NCER -> dict(n, attr, mapping, cells=[{noam,attr,bounds,oams}]).

    Header CEBK: numCells u16, attr u16 (bit0 = bounding rect by
    cell), cellDataOffset u32 (relative a section+8), mapping u32.
    Input: numOAM u16, attr u16, offset u32 [+ maxX,maxY,minX,minY
    s16 if attr&1]. OAMs (6B each) start after as entries."""
    sec = {m: (o, s) for m, o, s in _sections(b)}
    o, _ = sec['KBEC']
    n, attr = u16(b, o + 8), u16(b, o + 10)
    p = o + 8 + u32(b, o + 12)
    entries = []
    for _ in range(n):
        noam, cattr, off = u16(b, p), u16(b, p + 2), u32(b, p + 4)
        p += 8
        bounds = None
        if attr & 1:
            bounds = tuple(s16(b, p + j * 2) for j in range(4))
            p += 8
        entries.append(dict(noam=noam, attr=cattr, off=off, bounds=bounds))
    cells = []
    for e in entries:
        oams = [struct.unpack_from('<HHH', b, p + e['off'] + j * 6)
                for j in range(e['noam'])]
        cells.append(dict(noam=e['noam'], attr=e['attr'],
                          bounds=e['bounds'], oams=oams))
    return dict(n=n, attr=attr, mapping=u32(b, o + 16), cells=cells)


def parse_bncl(b):
    """BNCL (JNCL) -> [(x, y, cell, flags)]; coordinate s12 + flags
    in the nibble high of each u16."""
    if b[:4] != b'JNCL':
        raise ValueError(f'BNCL magic {b[:4]!r}')
    def coord(v):
        c = v & 0xfff
        return c - 0x1000 if c & 0x800 else c
    n = u16(b, 6)
    out = []
    for i in range(n):
        vx, vy, cell, _pad = struct.unpack_from('<HHHH', b, 8 + i * 8)
        out.append((coord(vx), coord(vy), cell, (vx >> 12) | ((vy >> 12) << 4)))
    return out


def _tile_indices(ncgr, tile):
    """Indices 8x8 of a tile (4bpp: nibble low = left)."""
    d = ncgr['data']
    if ncgr['depth'] == 4:
        return np.frombuffer(d, dtype=np.uint8, count=64,
                             offset=tile * 64).reshape(8, 8).copy()
    raw = np.frombuffer(d, dtype=np.uint8, count=32, offset=tile * 32)
    idx = np.empty(64, dtype=np.uint8)
    idx[0::2] = raw & 15
    idx[1::2] = raw >> 4
    return idx.reshape(8, 8)


def _pal_array(colors):
    pal = np.zeros((512, 4), dtype=np.uint8)
    pal[:, 3] = 255
    pal[:len(colors)] = np.array(colors, dtype=np.uint8)
    return pal


def render_bg(nscr, ncgr, colors):
    """Tilemap BG -> RGBA (h,w,4); color 0 transparent.

    Case special validated (CupPicture): if the larger tile referenced
    and' exactly the number of tiles of the data, the tile 0 and' the empty and
    the data start in the tile 1 (picture loaded with offset of 1
    tile in the VRAM of the DS). Tiles outside of the alcance become transparent and
    are contados in nscr['bad_tiles']."""
    w, h = nscr['w'], nscr['h']
    img = np.zeros((h, w, 4), dtype=np.uint8)
    pal = _pal_array(colors)
    tile_bytes = 64 if ncgr['depth'] == 4 else 32
    ntiles = len(ncgr['data']) // tile_bytes
    refs = [e & 0x3ff for e in nscr['entries']]
    shift = 1 if refs and max(refs) == ntiles else 0
    nscr['tile_shift'] = shift
    nscr['bad_tiles'] = 0
    tw = w // 8
    for i, e in enumerate(nscr['entries']):
        tile = (e & 0x3ff) - shift
        if tile < 0:
            continue  # empty (shift) 
        if tile >= ntiles:
            nscr['bad_tiles'] += 1
            continue
        px = _tile_indices(ncgr, tile)
        if (e >> 10) & 1:
            px = px[:, ::-1]
        if (e >> 11) & 1:
            px = px[::-1, :]
        if ncgr['depth'] == 3:
            cols = pal[((e >> 12) & 15) * 16 + px]
        else:
            cols = pal[px]
        cols = np.where((px == 0)[..., None], 0, cols)
        ty, tx = divmod(i, tw)
        if ty * 8 + 8 <= h:
            img[ty * 8:ty * 8 + 8, tx * 8:tx * 8 + 8] = cols
    return img


def render_cell(cell, ncgr, colors, mapping):
    """Cell OBJ -> (RGBA, origin_x, origin_y).

    mapping=4 => tiles 2D (stride 32); otherwise 1D (stride = width of the
    OBJ). OAM with mode=2 (window OBJ) and' drawn as image common
    (in the DS it mask other layer; here becomes sprite opaque - only
    affects a cell 12 of race_m, documented). Rotation/scale of OAM
    not appears in the cells used; if aparecer, draws without rotation
    and marks cell['rotscale']=True."""
    pal = _pal_array(colors)
    items = []
    cell['rotscale'] = False
    for a0, a1, a2 in cell['oams']:
        shape, size = (a0 >> 14) & 3, (a1 >> 14) & 3
        if shape == 3:
            continue
        y = a0 & 0xff
        y = y - 256 if y >= 128 else y
        x = a1 & 0x1ff
        x = x - 512 if x >= 256 else x
        rotscale = (a0 >> 8) & 1
        if rotscale:
            cell['rotscale'] = True
        w, h = OBJ_SIZES[shape][size]
        items.append(dict(x=x, y=y, w=w, h=h, tile=a2 & 0x3ff,
                          paln=(a2 >> 12) & 15, cmode=(a0 >> 13) & 1,
                          fx=0 if rotscale else (a1 >> 12) & 1,
                          fy=0 if rotscale else (a1 >> 13) & 1))
    if not items:
        return np.zeros((1, 1, 4), dtype=np.uint8), 0, 0
    minx = min(i['x'] for i in items)
    miny = min(i['y'] for i in items)
    maxx = max(i['x'] + i['w'] for i in items)
    maxy = max(i['y'] + i['h'] for i in items)
    img = np.zeros((maxy - miny, maxx - minx, 4), dtype=np.uint8)
    tile_bytes = 64 if ncgr['depth'] == 4 else 32
    ntiles = len(ncgr['data']) // tile_bytes
    for it in reversed(items):  # first OAM = front
        tw, th = it['w'] // 8, it['h'] // 8
        stride = 32 if mapping == 4 else tw
        sub = np.zeros((it['h'], it['w'], 4), dtype=np.uint8)
        for ty in range(th):
            for tx in range(tw):
                if it['cmode'] == 1:  # OBJ 256 colors: tile in units. 32B
                    t = (it['tile'] + (ty * stride + tx) * 2) // 2
                else:
                    t = it['tile'] + ty * stride + tx
                if t >= ntiles:
                    continue
                px = _tile_indices(ncgr, t)
                cols = pal[px] if it['cmode'] == 1 else pal[it['paln'] * 16 + px]
                cols = np.where((px == 0)[..., None], 0, cols)
                sub[ty * 8:ty * 8 + 8, tx * 8:tx * 8 + 8] = cols
        if it['fx']:
            sub = sub[:, ::-1]
        if it['fy']:
            sub = sub[::-1, :]
        ox, oy = it['x'] - minx, it['y'] - miny
        region = img[oy:oy + it['h'], ox:ox + it['w']]
        m = sub[..., 3] > 0
        region[m] = sub[m]
        img[oy:oy + it['h'], ox:ox + it['w']] = region
    return img, minx, miny


# ------------------------------------------------------------------ bundles
class Source:
    """Acesso a files of the ROM: 'caminho.carc:membro' or path NitroFS."""
    def __init__(self, fs):
        self.fs = fs
        self._carc = {}

    def get(self, spec):
        if ':' in spec and spec.split(':', 1)[0].endswith('.carc'):
            carc, member = spec.split(':', 1)
            if carc not in self._carc:
                self._carc[carc] = C.open_carc(self.fs[carc])[0]
            return self._carc[carc][member]
        return self.fs[spec]


class Bundle:
    def __init__(self, name):
        self.name = name
        self.images = []    # dict(name, rgba, ox, oy, source)
        self.layouts = []   # dict(group, image_name, x, y, flags)
        self.warnings = []

    def add_image(self, name, rgba, ox, oy, source):
        if len(name) > 23:
            raise ValueError(f'name of image >23: {name}')
        if any(i['name'] == name for i in self.images):
            raise ValueError(f'image duplicated {self.name}/{name}')
        self.images.append(dict(name=name, rgba=rgba, ox=int(ox), oy=int(oy),
                                source=source))

    def add_bg(self, src, name, nscr_spec, ncgr_spec, nclr_spec,
               screen_crop=True, over=None):
        """Background BG (NSCR+NCGR+NCLR), cropped for the rectangle opaque.
        over=(nscr,ncgr,nclr): compoe is layer on other (title:
        soon m1 on art m2, same palette)."""
        ncgr = parse_ncgr(src.get(ncgr_spec))
        colors = parse_nclr(src.get(nclr_spec))
        nscr = parse_nscr(src.get(nscr_spec))
        img = render_bg(nscr, ncgr, colors)
        if nscr['bad_tiles']:
            self.warnings.append(
                f'{name}: {nscr["bad_tiles"]} tiles outside of the data '
                f'({nscr_spec}) became transparent')
        if over:
            base_nscr = parse_nscr(src.get(over[0]))
            base = render_bg(base_nscr, parse_ncgr(src.get(over[1])),
                             parse_nclr(src.get(over[2])))
            hh = min(img.shape[0], base.shape[0])
            ww = min(img.shape[1], base.shape[1])
            comp = base[:hh, :ww].copy()
            m = img[:hh, :ww, 3] > 0
            comp[m] = img[:hh, :ww][m]
            img = comp
        if screen_crop:
            img = img[:192, :256]
        ys, xs = np.where(img[..., 3] > 0)
        if len(xs) == 0:
            self.warnings.append(f'{name}: background all transparent, skipped')
            return
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        self.add_image(name, img[y0:y1, x0:x1].copy(), x0, y0,
                       f'{nscr_spec} + {ncgr_spec}')

    def add_cells(self, src, prefix, ncer_spec, ncgr_spec, nclr_spec,
                  aliases=None, only=None):
        """All as cells of a NCER as images '<prefix>NN'.
        aliases: {index: nome_semantico} generates input extra (same
        data) with the name semantic."""
        ncer = parse_ncer(src.get(ncer_spec))
        ncgr = parse_ncgr(src.get(ncgr_spec))
        colors = parse_nclr(src.get(nclr_spec))
        for i, cell in enumerate(ncer['cells']):
            if only is not None and i not in only:
                continue
            img, ox, oy = render_cell(cell, ncgr, colors, ncer['mapping'])
            if cell.get('rotscale'):
                self.warnings.append(f'{prefix}{i:02d}: OAM with rotation/'
                                     'scale drawn without rotation')
            self.add_image(f'{prefix}{i:02d}', img, ox, oy,
                           f'{ncer_spec} cell {i}')
            if aliases and i in aliases:
                self.add_image(aliases[i], img, ox, oy,
                               f'{ncer_spec} cell {i} (alias)')
        return ncer

    def add_layout(self, src, group, bncl_spec, prefix):
        """BNCL -> entries of layout apontando for images '<prefix>NN'."""
        for (x, y, cell, flags) in parse_bncl(src.get(bncl_spec)):
            self.layouts.append(dict(group=group,
                                     image_name=f'{prefix}{cell:02d}',
                                     x=x, y=y, flags=flags))


def _pow2(n):
    p = 8
    while p < n:
        p *= 2
    return p


def pack_bundle(bundle):
    """Bundle -> (bytes MK2U, info dict with VRAM by image)."""
    packed = []       # by image: dict with format/data/clut
    blob_cache = {}   # (data, clut) -> index in blobs
    blobs = []
    for im in bundle.images:
        rgba = im['rgba']
        h, w = rgba.shape[:2]
        tw, th = _pow2(w), _pow2(h)
        padded = np.zeros((th, tw, 4), dtype=np.uint8)
        padded[:h, :w] = rgba
        uniq = len(np.unique(padded.reshape(-1, 4), axis=0))
        if uniq > 256 and tw * th <= 16384:
            gs_format = 2  # CT32 without loss (image small)
            data_rgba = padded.copy()
            data_rgba[..., 3] = np.round(
                data_rgba[..., 3].astype(float) * 128 / 255).astype(np.uint8)
            data, clut, exact, ncolors = data_rgba.tobytes(), b'', True, uniq
        else:
            indices, palette, qstats = C.quantize_rgba(padded, 256)
            gs_format = 1 if len(palette) <= 16 else 0
            if gs_format == 1 and not qstats['exact']:
                indices, palette, qstats = C.quantize_rgba(padded, 16)
            data = C.pack_indices(indices, gs_format)
            clut = C.clut_ps2(palette, gs_format)
            exact, ncolors = qstats['exact'], len(palette)
        key = (data, clut)
        if key not in blob_cache:
            blob_cache[key] = len(blobs)
            blobs.append((data, clut))
        packed.append(dict(gs_format=gs_format, tw=tw, th=th, w=w, h=h,
                           exact=bool(exact), colors=int(ncolors),
                           uniq=int(uniq), blob=blob_cache[key],
                           has_alpha=bool((rgba[..., 3] < 255).any()),
                           vram=len(data) + len(clut)))
    name_to_idx = {im['name']: i for i, im in enumerate(bundle.images)}
    layouts = [l for l in bundle.layouts if l['image_name'] in name_to_idx]
    skipped_layouts = len(bundle.layouts) - len(layouts)

    def align(x):
        return (x + 15) // 16 * 16
    ofs_images = 64
    ofs_layouts = ofs_images + 64 * len(bundle.images)
    ofs_data = align(ofs_layouts + 32 * len(layouts))
    cursor = ofs_data
    blob_offsets = []
    for data, clut in blobs:
        cursor = align(cursor)
        data_off = cursor
        cursor += len(data)
        if clut:
            cursor = align(cursor)
            clut_off = cursor
            cursor += len(clut)
        else:
            clut_off = 0
        blob_offsets.append((data_off, clut_off))
    total = cursor
    out = bytearray(total)
    struct.pack_into('<4sHHIIIIIII', out, 0, b'MK2U', 1, 64, 0,
                     len(bundle.images), len(layouts), ofs_images,
                     ofs_layouts, ofs_data, total)
    out[36:36 + len(bundle.name)] = bundle.name.encode('ascii')
    for i, (im, pk) in enumerate(zip(bundle.images, packed)):
        o = ofs_images + 64 * i
        out[o:o + len(im['name'])] = im['name'].encode('ascii')
        data, clut = blobs[pk['blob']]
        data_off, clut_off = blob_offsets[pk['blob']]
        struct.pack_into('<hhHHHHBBHIIIII', out, o + 24, im['ox'], im['oy'],
                         pk['w'], pk['h'], pk['tw'], pk['th'],
                         pk['gs_format'],
                         (1 if pk['has_alpha'] else 0) | (2 if pk['exact'] else 0),
                         pk['colors'] if pk['gs_format'] != 2 else 0,
                         data_off, len(data), clut_off, len(clut), pk['vram'])
        # u32 reserved in the+60 stays 0
    for (data, clut), (data_off, clut_off) in zip(blobs, blob_offsets):
        out[data_off:data_off + len(data)] = data
        if clut:
            out[clut_off:clut_off + len(clut)] = clut
    for i, l in enumerate(layouts):
        o = ofs_layouts + 32 * i
        out[o:o + len(l['group'])] = l['group'].encode('ascii')
        struct.pack_into('<HhhHH', out, o + 16, name_to_idx[l['image_name']],
                         l['x'], l['y'], l['flags'], 0)
    info = dict(bundle=bundle.name, images=len(bundle.images),
                layouts=len(layouts), skipped_layouts=skipped_layouts,
                bytes=total,
                vram_all=sum(pk['vram'] for pk in packed),
                vram_unique=sum(len(d) + len(c) for d, c in blobs),
                warnings=bundle.warnings,
                image_rows=[dict(name=im['name'], w=pk['w'], h=pk['h'],
                                 tex_w=pk['tw'], tex_h=pk['th'],
                                 ox=im['ox'], oy=im['oy'],
                                 gs_format=pk['gs_format'],
                                 colors=pk['colors'], uniq=pk['uniq'],
                                 exact=pk['exact'], vram=pk['vram'],
                                 source=im['source'])
                            for im, pk in zip(bundle.images, packed)])
    return bytes(out), info


# ------------------------------------------------------------------ screens
# Aliases semanticos validated visually nodes previews (see
# docs/FIDELIDADE-UI.md). Order of the items = cells 13..30 of race_m.
ITEM_ALIASES = {
    8: 'itembox_frame', 9: 'itembox_blue', 10: 'itembox_red',
    13: 'item_mushroom', 14: 'item_mushroom2', 15: 'item_mushroom3',
    16: 'item_red_shell', 17: 'item_red_shell3', 18: 'item_green_shell',
    19: 'item_green_shell3', 20: 'item_fake_box', 21: 'item_boo',
    22: 'item_bobomb', 23: 'item_banana', 24: 'item_banana3',
    25: 'item_lightning', 26: 'item_star', 27: 'item_blue_shell',
    28: 'item_bullet', 29: 'item_blooper', 30: 'item_golden_mush',
    32: 'lap_label', 38: 'lap_slash3', 39: 'lap_slash5',
}
ITEM_ALIASES.update({i: f'pos{i + 1}' for i in range(8)})
ITEM_ALIASES.update({33 + i: f'lap_digit{i + 1}' for i in range(5)})

CHAR_NAME_ALIASES = {i: f'name_{n}' for i, n in enumerate(
    ['mario', 'luigi', 'peach', 'yoshi', 'toad', 'dk', 'wario',
     'bowser', 'daisy', 'drybones', 'waluigi', 'rob'])}
PLAYER_ICON_ALIASES = {i: f'icon_{n}' for i, n in enumerate(
    ['mario', 'dk', 'toad', 'bowser', 'peach', 'wario', 'yoshi',
     'luigi', 'drybones', 'daisy', 'waluigi', 'rob', 'shyguy'])}
CUP_NAME_ALIASES = {i: f'cup_name{i}' for i in range(8)}


def build_bundles(fs):
    """Returns list of Bundle from the NitroFS of the ROM."""
    src = Source(fs)
    bundles = []

    def bundle(name):
        b = Bundle(name)
        bundles.append(b)
        return b

    def safe(b, fn, *args, **kw):
        try:
            return fn(*args, **kw)
        except Exception as e:  # file absent/unexpected: not crashes
            b.warnings.append(f'FAILURE {fn.__name__}{args[1:3]}: '
                              f'{type(e).__name__}: {e}')

    # ---- title
    b = bundle('title')
    T, Tb = 'data/Scene/Title_us.carc:', 'data/Scene/Title.carc:'
    safe(b, b.add_bg, src, 'title_top', T + 'title_m1.NSCR',
         T + 'title_m_b.NCGR', T + 'title_m_b.NCLR',
         over=(Tb + 'title_m2.NSCR', T + 'title_m_b.NCGR',
               T + 'title_m_b.NCLR'))
    safe(b, b.add_bg, src, 'title_true_top', T + 'title_true_m1.NSCR',
         T + 'title_true_m_b.NCGR', T + 'title_true_m_b.NCLR',
         over=(Tb + 'title_true_m2.NSCR', T + 'title_true_m_b.NCGR',
               T + 'title_true_m_b.NCLR'))
    safe(b, b.add_bg, src, 'title_sub_bg', Tb + 'title_s_bg.NSCR',
         Tb + 'title_s_b.NCGR', Tb + 'title_s_b.NCLR')
    safe(b, b.add_cells, src, 'title_s', T + 'title_s.nce.ncer',
         T + 'title_s.nce.ncgr', Tb + 'title_s_o.NCLR',
         aliases={0: 'press_a0', 1: 'press_a1', 2: 'press_a2',
                  3: 'btn_single_off', 4: 'btn_single_on',
                  5: 'btn_multi_off', 6: 'btn_multi_on',
                  7: 'btn_wfc_off', 8: 'btn_wfc_on'})
    safe(b, b.add_layout, src, 'title_s', T + 'title_s.bncl', 'title_s')

    # ---- menu main / mode
    b = bundle('menu')
    G = 'data/GeneralMenu.carc:'
    M, Mb = 'data/Scene/Menu_us.carc:', 'data/Scene/Menu.carc:'
    safe(b, b.add_bg, src, 'back_m', G + 'back_screen_m_bg_00.NSCR',
         G + 'back_screen_m_b_00.NCGR', G + 'back_screen_m_b_00.NCLR')
    safe(b, b.add_bg, src, 'back_s', G + 'back_screen_s_bg_00.NSCR',
         G + 'back_screen_s_b_00.NCGR', G + 'back_screen_s_b_00.NCLR')
    safe(b, b.add_bg, src, 'select_game_single',
         M + 'common/select_game_m_single.NSCR',
         M + 'common/select_game_m_b.NCGR', Mb + 'common/select_game_m_b.NCLR')
    safe(b, b.add_bg, src, 'select_game_multi',
         M + 'common/select_game_m_multi.NSCR',
         M + 'common/select_game_m_b.NCGR', Mb + 'common/select_game_m_b.NCLR')
    safe(b, b.add_cells, src, 'game_s', M + 'common/select_game_s.nce.ncer',
         M + 'common/select_game_s.nce.ncgr', Mb + 'common/select_game_s_o.NCLR',
         aliases={0: 'btn_vs_off', 1: 'btn_vs_on',
                  2: 'btn_balloon_off', 3: 'btn_balloon_on',
                  4: 'btn_shine_off', 5: 'btn_shine_on'})
    safe(b, b.add_cells, src, 'mode_s',
         M + 'common/single_play_select_mode_s.nce.ncer',
         M + 'common/single_play_select_mode_s.nce.ncgr',
         Mb + 'common/single_play_select_mode_s_o.NCLR',
         aliases={0: 'btn_gp_off', 1: 'btn_gp_on', 2: 'btn_tt_off',
                  3: 'btn_tt_on', 4: 'btn_vs2_off', 5: 'btn_vs2_on',
                  6: 'btn_battle_off', 7: 'btn_battle_on',
                  8: 'btn_mission_off', 9: 'btn_mission_on'})
    safe(b, b.add_layout, src, 'mode_s',
         M + 'common/single_play_select_mode_s.bncl', 'mode_s')
    safe(b, b.add_cells, src, 'mode_m',
         M + 'common/single_play_select_mode_m.nce.ncer',
         M + 'common/single_play_select_mode_m.nce.ncgr',
         Mb + 'common/single_play_select_mode_m_o.NCLR')
    safe(b, b.add_bg, src, 'choises_s', G + 'select_choises_s_bg.NSCR',
         G + 'select_choises_s_b.NCGR', G + 'select_choises_s_b.NCLR')
    safe(b, b.add_bg, src, 'return_s', G + 'select_return_s_bg_00.NSCR',
         G + 'select_return_s_b_00.NCGR', G + 'select_return_s_b_00.NCLR')
    safe(b, b.add_bg, src, 'txt_system', G + 'txt_system_bg_00.NSCR',
         G + 'txt_system_b_00.NCGR', G + 'txt_system_b_00.NCLR')

    # ---- cilindrada
    b = bundle('engine')
    safe(b, b.add_bg, src, 'engine_m_bg', Mb + 'gp/select_engine_m.NSCR',
         Mb + 'gp/select_engine_m_b.NCGR', Mb + 'gp/select_engine_m_b.NCLR')
    safe(b, b.add_cells, src, 'engine_m', M + 'gp/select_engine_m.nce.ncer',
         M + 'gp/select_engine_m.nce.ncgr', Mb + 'gp/select_engine_m_o.NCLR',
         aliases={0: 'engine_title', 1: 'cc50', 2: 'cc100', 3: 'cc150',
                  4: 'cc150_mirror'})
    safe(b, b.add_layout, src, 'engine_m', M + 'gp/select_engine_m.bncl',
         'engine_m')
    safe(b, b.add_cells, src, 'engine_s', M + 'gp/select_engine_s.nce.ncer',
         M + 'gp/select_engine_s.nce.ncgr', Mb + 'gp/select_engine_s_o.NCLR')

    # ---- character
    b = bundle('char')
    CK, CKu = 'data/CharacterKartSelect.carc:', 'data/CharacterKartSelect_us.carc:'
    MDu = 'data/Main2D_us.carc:'
    safe(b, b.add_bg, src, 'etc_bg00', CK + 'select_menu_etc_m_bg_00.NSCR',
         CK + 'select_menu_etc_m_b.NCGR', CK + 'select_menu_etc_m_b.NCLR')
    safe(b, b.add_bg, src, 'etc_bg01', CK + 'select_menu_etc_m_bg_01.NSCR',
         CK + 'select_menu_etc_m_b.NCGR', CK + 'select_menu_etc_m_b.NCLR')
    safe(b, b.add_cells, src, 'etc_m', CKu + 'select_menu_etc_m.nce.ncer',
         CKu + 'select_menu_etc_m.nce.ncgr', CK + 'select_menu_etc_m_o.NCLR',
         aliases={3: 'char_title'})
    safe(b, b.add_layout, src, 'etc_m', CKu + 'select_menu_etc_m.bncl', 'etc_m')
    safe(b, b.add_cells, src, 'etc_title',
         CKu + 'select_menu_etc_title_m.nce.ncer',
         CKu + 'select_menu_etc_title_m.nce.ncgr', CK + 'select_menu_etc_m_o.NCLR')
    safe(b, b.add_cells, src, 'char_gp',
         CKu + 'select_character_gp_m.nce.ncer',
         CKu + 'select_character_gp_m.nce.ncgr',
         CK + 'select_character_gp_m_o.NCLR')
    safe(b, b.add_layout, src, 'char_gp',
         CKu + 'select_character_gp_m.bncl', 'char_gp')
    safe(b, b.add_cells, src, 'char_name',
         CKu + 'select_character_gp_name_m.nce.ncer',
         CKu + 'select_character_gp_name_m.nce.ncgr',
         CK + 'select_character_gp_m_o.NCLR', aliases=CHAR_NAME_ALIASES)
    safe(b, b.add_cells, src, 'char_title',
         CKu + 'select_character_gp_title_m.nce.ncer',
         CKu + 'select_character_gp_title_m.nce.ncgr',
         CK + 'select_character_gp_m_o.NCLR')
    safe(b, b.add_cells, src, 'char_s', CK + 'select_character_s.nce.ncer',
         CK + 'select_character_s.nce.ncgr', CK + 'select_character_s_o.NCLR')
    safe(b, b.add_layout, src, 'char_s', CK + 'select_character_s.bncl', 'char_s')
    safe(b, b.add_cells, src, 'player_l', MDu + 'player_character_L.nce.ncer',
         MDu + 'player_character_L.nce.ncgr', MDu + 'player_character_L_o.NCLR',
         aliases=PLAYER_ICON_ALIASES)
    safe(b, b.add_cells, src, 'player_m', MDu + 'player_character_M.nce.ncer',
         MDu + 'player_character_M.nce.ncgr', MDu + 'player_character_M_o.NCLR')

    # ---- kart
    b = bundle('kart')
    safe(b, b.add_bg, src, 'kart_s_bg', CK + 'select_kart_s.NSCR',
         CK + 'select_kart_s_b.NCGR', CK + 'select_kart_s_b.NCLR')
    safe(b, b.add_cells, src, 'kart_s', CK + 'select_kart_s.nce.ncer',
         CK + 'select_kart_s.nce.ncgr', CK + 'select_kart_s_o.NCLR')
    safe(b, b.add_layout, src, 'kart_s', CKu + 'select_kart_s.bncl', 'kart_s')
    for pal in 'ABC':
        safe(b, b.add_cells, src, f'kart_icon{pal.lower()}',
             Mb + 'common/Kart_icon_o_all.nce.ncer',
             Mb + 'common/Kart_icon_o_all.nce.ncgr',
             M + f'common/Kart_icon_o_{pal}.NCLR')
    safe(b, b.add_layout, src, 'kart_icon', M + 'common/Kart_icon_all.bncl',
         'kart_icona')

    # ---- cup + pictures of the tracks
    b = bundle('cup')
    safe(b, b.add_bg, src, 'cup_panel', Mb + 'common/select_cup_m.NSCR',
         Mb + 'common/select_cup_m_b.NCGR', Mb + 'common/select_cup_m_b.NCLR')
    safe(b, b.add_cells, src, 'cup_m', M + 'common/select_cup_m.nce.ncer',
         M + 'common/select_cup_m.nce.ncgr', Mb + 'common/select_cup_m_o.NCLR',
         aliases={0: 'cup_title', 1: 'cup_name_mushroom'})
    safe(b, b.add_layout, src, 'cup_m', M + 'common/select_cup_m.bncl', 'cup_m')
    safe(b, b.add_cells, src, 'cupname', M + 'common/select_cup_name_m.nce.ncer',
         M + 'common/select_cup_name_m.nce.ncgr',
         Mb + 'common/select_cup_m_o.NCLR', aliases=CUP_NAME_ALIASES)
    safe(b, b.add_cells, src, 'cup_s', M + 'common/select_cup_s.nce.ncer',
         M + 'common/select_cup_s.nce.ncgr', Mb + 'common/select_cup_s_o.NCLR')
    safe(b, b.add_layout, src, 'cup_s', M + 'common/select_cup_s.bncl', 'cup_s')
    safe(b, b.add_cells, src, 'cup_mark', Mb + 'common/cup_mark.nce.ncer',
         Mb + 'common/cup_mark.nce.ncgr', Mb + 'common/cup_mark_o.NCLR')
    safe(b, b.add_cells, src, 'trophy', Mb + 'common/trophy_icon.nce.ncer',
         Mb + 'common/trophy_icon.nce.ncgr', Mb + 'common/trophy_icon_o.NCLR')
    safe(b, b.add_bg, src, 'cup_course_ta',
         Mb + 'common/select_cup_course_ta_m.NSCR',
         Mb + 'common/select_cup_course_ta_m_b.NCGR',
         Mb + 'common/select_cup_course_ta_m_b.NCLR')
    safe(b, b.add_bg, src, 'cup_course_vs',
         Mb + 'common/select_cup_course_vs_m.NSCR',
         Mb + 'common/select_cup_course_vs_m_b.NCGR',
         Mb + 'common/select_cup_course_vs_m_b.NCLR')
    for kind in ('nitro', 'retro'):
        for i in range(1, 17):
            base = f'data/CupPicture/select_cup_{kind}{i:02d}_m'
            safe(b, b.add_bg, src, f'pic_{kind}{i:02d}',
                 base + '_picture.NSCR', base + '_b.NCGR', base + '_b.NCLR')

    # ---- battle / mission / time trials (selection)
    b = bundle('select2')
    for i in range(3):
        safe(b, b.add_bg, src, f'battle_stage_bg{i}',
             Mb + f'mg/select_battle_stage_m_0{i}.NSCR',
             Mb + 'mg/select_battle_stage_m_b.NCGR',
             Mb + 'mg/select_battle_stage_m_b.NCLR')
    safe(b, b.add_cells, src, 'battle_m',
         M + 'mg/select_battle_stage_m.nce.ncer',
         M + 'mg/select_battle_stage_m.nce.ncgr',
         Mb + 'mg/select_battle_stage_m_o.NCLR')
    safe(b, b.add_cells, src, 'battle_s',
         M + 'mg/select_battle_stage_s.nce.ncer',
         M + 'mg/select_battle_stage_s.nce.ncgr',
         Mb + 'mg/select_battle_stage_s_o.NCLR')
    safe(b, b.add_bg, src, 'mission_lv_m', M + 'mr/Mission_run_LVsel_m.NSCR',
         M + 'mr/Mission_run_LVsel_m_b.NCGR', Mb + 'mr/Mission_run_LVsel_m_b.NCLR')
    safe(b, b.add_cells, src, 'mission_lv_s',
         M + 'mr/Mission_run_LVsel_s.nce.ncer',
         M + 'mr/Mission_run_LVsel_s.nce.ncgr',
         Mb + 'mr/Mission_run_LVsel_s_o.NCLR')
    safe(b, b.add_bg, src, 'mission_ms_m', M + 'mr/Mission_run_MSsel_m.NSCR',
         M + 'mr/Mission_run_MSsel_m_b.NCGR', Mb + 'mr/Mission_run_MSsel_m_b.NCLR')
    safe(b, b.add_cells, src, 'mission_ms_s',
         M + 'mr/Mission_run_MSsel_s.nce.ncer',
         M + 'mr/Mission_run_MSsel_s.nce.ncgr',
         Mb + 'mr/Mission_run_MSsel_s_o.NCLR')
    safe(b, b.add_cells, src, 'boss_icon',
         Mb + 'mr/Mission_run_BOSS_icon_s.nce.ncer',
         Mb + 'mr/Mission_run_BOSS_icon_s.nce.ncgr',
         Mb + 'mr/Mission_run_BOSS_icon_s_o.NCLR')
    safe(b, b.add_bg, src, 'ta_top_m', M + 'ta/TimeAttack_top_menu_m.NSCR',
         M + 'ta/TimeAttack_top_menu_m_b.NCGR',
         Mb + 'ta/TimeAttack_top_menu_m_b.NCLR')
    safe(b, b.add_cells, src, 'ta_top_s',
         M + 'ta/TimeAttack_top_menu_s.nce.ncer',
         M + 'ta/TimeAttack_top_menu_s.nce.ncgr',
         Mb + 'ta/TimeAttack_top_menu_s_o.NCLR')
    safe(b, b.add_bg, src, 'ghost_s', Mb + 'ta/select_ghost_s.NSCR',
         Mb + 'ta/select_ghost_s_b.NCGR', Mb + 'ta/select_ghost_s_b.NCLR')
    safe(b, b.add_cells, src, 'ghost_s_o',
         Mb + 'ta/select_ghost_s_o.nce.ncer',
         Mb + 'ta/select_ghost_s_o.nce.ncgr', Mb + 'ta/select_ghost_s_o.NCLR')

    # ---- HUD of race (priority: item box faithful)
    b = bundle('hud')
    R, Ru = 'data/Scene/Race.carc:', 'data/Scene/Race_us.carc:'
    safe(b, b.add_cells, src, 'race_m', R + 'race_m.NCER',
         Ru + 'race_m_o.NCGR', R + 'race_m_o.NCLR', aliases=ITEM_ALIASES)
    safe(b, b.add_cells, src, 'race_s', R + 'race_s.NCER',
         Ru + 'race_s_o.NCGR', R + 'race_s_o.NCLR')
    # soon uses the tiles OBJ race_m_o as BG (validated: with race_m_b
    # exits all transparent)
    safe(b, b.add_bg, src, 'race_m_logo', R + 'race_m_logo.NSCR',
         Ru + 'race_m_o.NCGR', R + 'race_m_b.NCLR')
    safe(b, b.add_bg, src, 'race_m_pause', R + 'race_m_pause.NSCR',
         Ru + 'race_m_b.NCGR', R + 'race_m_b.NCLR')
    safe(b, b.add_bg, src, 'race_m_goal', R + 'race_m_goal.NSCR',
         Ru + 'race_m_b.NCGR', R + 'race_m_b.NCLR')
    for i in range(1, 7):
        safe(b, b.add_bg, src, f'choises_s{i}', R + f'choises_s_{i}.NSCR',
             R + 'choises_s_b.NCGR', R + 'choises_s_b.NCLR')
    safe(b, b.add_cells, src, 'goal_m', R + 'race_goal_m.NCER',
         Ru + 'race_goal_m_o.NCGR', R + 'race_goal_m_o.NCLR')
    safe(b, b.add_cells, src, 'goal_s', R + 'race_goal_s.NCER',
         Ru + 'race_goal_s_o.NCGR', R + 'race_goal_s_o.NCLR')
    safe(b, b.add_bg, src, 'goal_s_bg', R + 'race_goal_s_bg.NSCR',
         R + 'race_goal_s_b.NCGR', R + 'race_goal_s_b.NCLR')
    # phase 13: note of mission of the goal (DrawRaceGoalMMissionRun,
    # race_goal_m.c): 8 cells, cell = 7-grid (0=3*, 1=2*,
    # 2=1*, 3=A, 4=B, 5=C, 6=D, 7=E), origin (-120,56), anchor
    # original (128,96) DS with slide of -128 in 20 frames. NCER
    # stays in the _us and NCGR/NCLR in the carc base (inverse of the default).
    safe(b, b.add_cells, src, 'goal_mr',
         'data/Scene/Race_mr_us.carc:race_goal_mr_m.NCER',
         'data/Scene/Race_mr.carc:race_goal_mr_m_o.NCGR',
         'data/Scene/Race_mr.carc:race_goal_mr_m_o.NCLR')
    safe(b, b.add_cells, src, 'start_gp',
         'data/Scene/Race_gp.carc:race_start_gp_m.NCER',
         'data/Scene/Race_gp.carc:race_start_gp_m_o.NCGR',
         'data/Scene/Race_gp.carc:race_start_gp_m_o.NCLR')
    safe(b, b.add_cells, src, 'battle_hud',
         'data/Scene/Race_mg.carc:race_battle_m.NCER',
         'data/Scene/Race_mg.carc:race_start_battle_m_o.NCGR',
         'data/Scene/Race_mg.carc:race_battle_m_o.NCLR')
    safe(b, b.add_cells, src, 'ta_hud', 'data/Scene/Race_ta.carc:race_ta_m.NCER',
         'data/Scene/Race_ta.carc:race_ta_m_o.NCGR', R + 'race_m_o.NCLR')
    safe(b, b.add_cells, src, 'new_record',
         'data/Scene/Race_ta.carc:race_new_record_ta_s.NCER',
         'data/Scene/Race_ta_us.carc:race_new_record_ta_s_o.NCGR',
         'data/Scene/Race_ta.carc:race_new_record_ta_s_o.NCLR')
    safe(b, b.add_bg, src, 'new_record_bg',
         'data/Scene/Race_ta.carc:race_new_record_ta_s_bg.NSCR',
         'data/Scene/Race_ta.carc:race_new_record_ta_s_b.NCGR',
         'data/Scene/Race_ta.carc:race_new_record_ta_s_b.NCLR')

    # ---- records
    b = bundle('record')
    Rec, Recu = 'data/Scene/Record.carc:', 'data/Scene/Record_us.carc:'
    safe(b, b.add_bg, src, 'record_top_m', Recu + 'Record_top_menu_m.NSCR',
         Recu + 'Record_top_menu_m_b.NCGR', Rec + 'Record_top_menu_m_b.NCLR')
    safe(b, b.add_cells, src, 'record_top_m_o',
         Recu + 'Record_top_menu_m.nce.ncer',
         Recu + 'Record_top_menu_m.nce.ncgr', Rec + 'Record_top_menu_m_o.NCLR')
    safe(b, b.add_cells, src, 'record_top_s',
         Recu + 'Record_top_menu_s.nce.ncer',
         Recu + 'Record_top_menu_s.nce.ncgr', Rec + 'Record_top_menu_s_o.NCLR')
    safe(b, b.add_layout, src, 'record_top_s',
         Recu + 'Record_top_menu_s.bncl', 'record_top_s')
    safe(b, b.add_bg, src, 'record_gpx_m', Recu + 'Record_Gpx_m.NSCR',
         Recu + 'Record_Gpx_m_b.NCGR', Rec + 'Record_Gpx_m_b.NCLR')
    safe(b, b.add_cells, src, 'record_gpx_s',
         Recu + 'Record_Gpx_s.nce.ncer', Recu + 'Record_Gpx_s.nce.ncgr',
         Rec + 'Record_Gpx_s_o.NCLR')
    safe(b, b.add_bg, src, 'record_tatt_m', Recu + 'Record_T_att_m.NSCR',
         Recu + 'Record_T_att_m_b.NCGR', Rec + 'Record_T_att_m_b.NCLR')
    safe(b, b.add_cells, src, 'record_tatt_s',
         Recu + 'Record_T_att_s.nce.ncer', Recu + 'Record_T_att_s.nce.ncgr',
         Rec + 'Record_T_att_s_o.NCLR')
    safe(b, b.add_bg, src, 'record_vs_m', Rec + 'Record_VS_m.NSCR',
         Rec + 'Record_VS_m_b.NCGR', Rec + 'Record_VS_m_b.NCLR',
         screen_crop=False)
    safe(b, b.add_cells, src, 'record_vs_s', Rec + 'Record_VS_s.nce.ncer',
         Rec + 'Record_VS_s.nce.ncgr', Rec + 'Record_VS_s_o.NCLR')
    safe(b, b.add_bg, src, 'record_all_m', Rec + 'Record_all_m_b.NSCR',
         Rec + 'Record_all_m_b.NCGR', Rec + 'Record_Gpx_m_b.NCLR')
    safe(b, b.add_bg, src, 'record_all_s', Rec + 'Record_all_s_b.NSCR',
         Rec + 'Record_all_s_b.NCGR', Rec + 'Record_all_s_b.NCLR',
         screen_crop=False)
    safe(b, b.add_cells, src, 'record_trophy',
         Rec + 'Record_trophy_o.nce.ncer', Rec + 'Record_trophy_o.nce.ncgr',
         Rec + 'Record_trophy_s_o.NCLR')

    # ---- options
    b = bundle('option')
    Opt, Optu = 'data/Scene/Option.carc:', 'data/Scene/Option_us.carc:'
    safe(b, b.add_bg, src, 'option_top_m', Optu + 'Option_top_menu_m.NSCR',
         Optu + 'Option_top_menu_m_b.NCGR', Opt + 'Option_top_menu_m_b.NCLR')
    safe(b, b.add_cells, src, 'option_top_s',
         Optu + 'Option_top_menu_s.nce.ncer',
         Optu + 'Option_top_menu_s.nce.ncgr', Opt + 'Option_top_menu_s_o.NCLR')
    safe(b, b.add_layout, src, 'option_top_s',
         Optu + 'Option_top_menu_s.bncl', 'option_top_s')
    safe(b, b.add_bg, src, 'option_select_m', Opt + 'Option_select_menu_m.NSCR',
         Opt + 'Option_select_menu_m_b.NCGR', Opt + 'Option_select_menu_m_b.NCLR')
    safe(b, b.add_cells, src, 'option_select_s',
         Optu + 'Option_select_menu_s.nce.ncer',
         Optu + 'Option_select_menu_s.nce.ncgr',
         Opt + 'Option_select_menu_s_o.NCLR')
    safe(b, b.add_cells, src, 'option_hensyu_s',
         Optu + 'Option_hensyu_menu_s.nce.ncer',
         Optu + 'Option_hensyu_menu_s.nce.ncgr',
         Opt + 'Option_hensyu_menu_s_o.NCLR')
    safe(b, b.add_cells, src, 'option_emblem_s',
         Optu + 'Option_embrem_select_s.nce.ncer',
         Optu + 'Option_embrem_select_s.nce.ncgr',
         Opt + 'Option_embrem_select_s_o.NCLR')

    # ---- emblem
    b = bundle('emblem')
    Emb, Embu = 'data/Scene/Emblem.carc:', 'data/Scene/Emblem_us.carc:'
    safe(b, b.add_bg, src, 'emblem_m_bg', Emb + 'emblem_m_bg.NSCR',
         Emb + 'emblem_m_b.NCGR', Emb + 'emblem_m_b.NCLR')
    safe(b, b.add_bg, src, 'emblem_s_bg', Emb + 'emblem_s_bg.NSCR',
         Emb + 'emblem_s_b.NCGR', Emb + 'emblem_s_b.NCLR')
    safe(b, b.add_bg, src, 'emblem_m_scr', Emb + 'emblem_m.NSCR',
         Emb + 'emblem_m_b.NCGR', Emb + 'emblem_m_b.NCLR')
    safe(b, b.add_bg, src, 'emblem_tool', Emb + 'emblem_s_tool.NSCR',
         Emb + 'emblem_s_b.NCGR', Emb + 'emblem_s_b.NCLR')
    safe(b, b.add_bg, src, 'emblem_template', Emb + 'emblem_s_template_frame.NSCR',
         Emb + 'emblem_template_b.NCGR', Emb + 'emblem_s_b.NCLR',
         screen_crop=False)
    safe(b, b.add_cells, src, 'emblem_m', Emb + 'emblem_m.NCER',
         Embu + 'emblem_m_o.NCGR', Emb + 'emblem_m_o.NCLR')
    safe(b, b.add_cells, src, 'emblem_s', Emb + 'emblem_s.NCER',
         Embu + 'emblem_s_o.NCGR', Emb + 'emblem_s_o.NCLR')

    # ---- results
    b = bundle('result')
    Res, Resu = 'data/Scene/Result.carc:', 'data/Scene/Result_us.carc:'
    safe(b, b.add_bg, src, 'result_m1', Res + 'results_gp_m1.NSCR',
         Res + 'results_gp_m_b.NCGR', Res + 'results_gp_m_b.NCLR')
    safe(b, b.add_bg, src, 'result_m2', Res + 'results_gp_m2.NSCR',
         Res + 'results_gp_m_b.NCGR', Res + 'results_gp_m_b.NCLR')
    safe(b, b.add_cells, src, 'result_m', Resu + 'results_gp_m.nce.ncer',
         Resu + 'results_gp_m.nce.ncgr', Res + 'results_gp_m_o.NCLR',
         aliases={0: 'congrats', 2: 'try_trophy'})
    safe(b, b.add_layout, src, 'result_m', Resu + 'results_gp_m.bncl', 'result_m')
    safe(b, b.add_cells, src, 'result_s', Res + 'results_gp_s.nce.ncer',
         Res + 'results_gp_s.nce.ncgr', Res + 'results_gp_s_o.NCLR')
    # palette of the name of the cup and' a of the select_cup (with results_gp_m_o
    # exits silhueta preta - validated)
    safe(b, b.add_cells, src, 'cupname_left', Resu + 'cup_name_left.nce.ncer',
         Resu + 'cup_name_left.nce.ncgr',
         'data/Scene/Menu.carc:common/select_cup_m_o.NCLR')
    # phase 13: a screen of results of the menu draws a note of
    # mission and the header NEW RECORD of the TT; copy here (same
    # default of the cupname_left) for not load the hud.mk2u whole
    # in the menu. Without estas images (asset old) the menu falls for a
    # sign RANK of the screens of selection / text NEW RECORD.
    safe(b, b.add_cells, src, 'goal_mr',
         'data/Scene/Race_mr_us.carc:race_goal_mr_m.NCER',
         'data/Scene/Race_mr.carc:race_goal_mr_m_o.NCGR',
         'data/Scene/Race_mr.carc:race_goal_mr_m_o.NCLR')
    safe(b, b.add_cells, src, 'new_record',
         'data/Scene/Race_ta.carc:race_new_record_ta_s.NCER',
         'data/Scene/Race_ta_us.carc:race_new_record_ta_s_o.NCGR',
         'data/Scene/Race_ta.carc:race_new_record_ta_s_o.NCLR',
         only={0})
    return bundles


def generate_ui(fs, out_dir, preview_dir=None):
    """Generates assets/ui/*.mk2u (+ ui_manifest.json). Returns info list."""
    out_dir = Path(out_dir)
    ui_dir = out_dir / 'ui'
    ui_dir.mkdir(parents=True, exist_ok=True)
    infos = []
    for bundle in build_bundles(fs):
        data, info = pack_bundle(bundle)
        (ui_dir / f'{bundle.name}.mk2u').write_bytes(data)
        info['file'] = f'ui/{bundle.name}.mk2u'
        infos.append(info)
        print(f"ui/{bundle.name}.mk2u {len(data)} B, {info['images']} images, "
              f"{info['layouts']} layouts, unique VRAM {info['vram_unique']} B"
              + (f", warnings: {len(info['warnings'])}" if info['warnings'] else ''),
              flush=True)
        for w in info['warnings']:
            print(f'  WARNING ui/{bundle.name}: {w}', flush=True)
        if preview_dir:
            write_preview(bundle, Path(preview_dir) / f'preview_ui_{bundle.name}.png')
    manifest = dict(format='MK2U v1', bundles=infos)
    (ui_dir / 'ui_manifest.json').write_text(
        json.dumps(manifest, indent=1, ensure_ascii=False), encoding='utf-8')
    return infos


def write_preview(bundle, path):
    """PNG contact sheet of the bundle images (PC check)."""
    from PIL import Image, ImageDraw
    imgs = bundle.images
    if not imgs:
        return
    cols = 6
    cw = max(i['rgba'].shape[1] for i in imgs) + 6
    ch = max(i['rgba'].shape[0] for i in imgs) + 16
    # large images (256 background) dominate the sheet: cap the cell
    cw = min(cw, 262)
    ch = min(ch, 220)
    rows = (len(imgs) + cols - 1) // cols
    sheet = Image.new('RGBA', (cols * cw, rows * ch), (40, 40, 60, 255))
    draw = ImageDraw.Draw(sheet)
    for k, im in enumerate(imgs):
        x, y = (k % cols) * cw + 3, (k // cols) * ch + 13
        pic = Image.fromarray(im['rgba'], 'RGBA')
        if pic.width > cw - 6 or pic.height > ch - 16:
            pic.thumbnail((cw - 6, ch - 16), Image.NEAREST)
        sheet.alpha_composite(pic, (x, y))
        draw.text((x, y - 11), im['name'][:30], fill=(255, 255, 0, 255))
    path.parent.mkdir(parents=True, exist_ok=True)
    sheet.convert('RGB').save(path)


def main():
    ap = argparse.ArgumentParser(description='Generate assets/ui/*.mk2u from the ROM')
    ap.add_argument('rom', help='.nds file, or .zip containing the .nds')
    ap.add_argument('--output', '--saida', dest='output', default='assets',
                    help='assets folder')
    ap.add_argument('--preview-dir', default=None,
                    help='folder for check PNGs (optional)')
    args = ap.parse_args()
    fs = C.nitrofs(C.read_rom(args.rom))
    infos = generate_ui(fs, args.output, args.preview_dir)
    total = sum(i['bytes'] for i in infos)
    print(f'TOTAL UI: {len(infos)} bundles, '
          f'{sum(i["images"] for i in infos)} images, {total} B')


if __name__ == '__main__':
    main()
