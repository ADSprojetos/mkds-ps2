#!/usr/bin/env python3
"""Workstream 32 - selective clean 2x upscale of title/background art (MK2U).

Same finish as the models (workstream 28): bilinear 2x + snap to the
ORIGINAL palette (zero new colors, flat stays flat, diagonal on the
middle texel) and NEAREST sampling at runtime - without LINEAR blur
and without the uneven NEAREST blocks at non-integer scale
(background 256x192 -> 640x448 = 2.5x2.33: checkerboard squares of
2 or 3 px alternating).

Only the large art drawn full-screen / as a title rectangle:
title_top, title_sub_bg, press_a0/1/2 (title.mk2u), back_s/back_m
(menu.mk2u), emblem_m_bg (emblem.mk2u). Small icons/buttons/pixel-font
are NOT upscaled: already clean in NEAREST, and it would quadruple the
resident bundle VRAM/RAM with no visible gain.

Format: the image record's u32 reserved field (offset 60, previously
zero) becomes log2 of the upscale factor (1 = 2x). w/h/ox/oy/tex_w/tex_h
store PHYSICAL pixels (doubled); ui_assets.c divides by the factor and
returns DS logical geometry to every caller - layout/PAR/anchors do not
change. The new asset requires the workstream 32 ui_assets.c (without
it, the art would draw at double size).

Usage: upscale_ui.py <assets_ui_in> <assets_ui_out> [--upscale]
Default (shipped): marks title/background for LINEAR filtering
(reserved=2), same file size - no RAM/VRAM cost and no change to the
menu arena. --upscale: true clean 2x upscale (+1,007,808 B across the
3 bundles); requires a larger menu arena, which today brings forward
the latent selection crash on PCSX2 (see include/mem_blocks.h) - use
only after that is fixed.
Writes only the transformed .mk2u files to the destination.
"""
import struct, sys
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).parent))
from upscale import upscale2x_limpo, encode, footprint

ALVOS = {
    'title.mk2u': {'title_top', 'title_sub_bg',
                   'press_a0', 'press_a1', 'press_a2'},
    # press_a* only enters in the --upscale (pixel-font not becomes LINEAR)
    'menu.mk2u': {'back_s', 'back_m'},
    'emblem.mk2u': {'emblem_m_bg'},
}
IMG, LAY = 64, 32

def rd16(d, o): return struct.unpack_from('<H', d, o)[0]
def rds16(d, o): return struct.unpack_from('<h', d, o)[0]
def rd32(d, o): return struct.unpack_from('<I', d, o)[0]

def decode(d, e):
    """Record MK2U -> (h,w,4) uint8 alpha GS, only a area useful."""
    ox, oy = rds16(e, 24), rds16(e, 26)
    w, h, tw, th = rd16(e, 28), rd16(e, 30), rd16(e, 32), rd16(e, 34)
    fmt = e[36]; doff, dsz = rd32(e, 40), rd32(e, 44)
    coff, csz = rd32(e, 48), rd32(e, 52)
    if fmt == 2:
        img = np.frombuffer(d[doff:doff+dsz], np.uint8).reshape(th, tw, 4)
        return img[:h, :w].copy(), (ox, oy, w, h, tw, th, fmt)
    raw_clut = np.frombuffer(d[coff:coff+csz], np.uint8).reshape(-1, 4)
    if fmt == 0:
        clut = np.zeros((256, 4), np.uint8)
        for j, c in enumerate(raw_clut):
            clut[(j & 0xE7) | ((j & 0x08) << 1) | ((j & 0x10) >> 1)] = c
        idx = np.frombuffer(d[doff:doff+dsz], np.uint8).reshape(th, tw)
    else:
        clut = np.zeros((16, 4), np.uint8); clut[:len(raw_clut)] = raw_clut
        raw = np.frombuffer(d[doff:doff+dsz], np.uint8)
        idx = np.empty(len(raw)*2, np.uint8)
        idx[0::2] = raw & 15; idx[1::2] = raw >> 4
        idx = idx[:tw*th].reshape(th, tw)
    return clut[idx[:h, :w]].copy(), (ox, oy, w, h, tw, th, fmt)

def pow2(n):
    p = 1
    while p < n: p *= 2
    return p

def transform(path, alvos, upscale=False):
    d = bytearray(path.read_bytes())
    assert d[:4] == b'MK2U', path
    ni, nl = rd32(d, 12), rd32(d, 16)
    ofs_img, ofs_lay = rd32(d, 20), rd32(d, 24)
    header = bytearray(d[:64])
    entries, blobs, log = [], [], []
    # layouts copied byte a byte (positions DS not change)
    layouts = bytes(d[ofs_lay:ofs_lay + nl*LAY])
    for i in range(ni):
        e = bytearray(d[ofs_img + i*IMG: ofs_img + (i+1)*IMG])
        name = bytes(e[:24]).split(b'\0')[0].decode()
        doff, dsz = rd32(e, 40), rd32(e, 44)
        coff, csz = rd32(e, 48), rd32(e, 52)
        data, clut = bytes(d[doff:doff+dsz]), bytes(d[coff:coff+csz])
        if name in alvos and not upscale and not name.startswith('press_a'):
            assert rd32(e, 60) == 0, f'{name} already marked'
            struct.pack_into('<I', e, 60, 2)  # LINEAR (front 32)
            log.append(f'{path.name}:{name} filter LINEAR')
        elif name in alvos and upscale:
            assert rd32(e, 60) == 0, f'{name} already has upscale'
            img, (ox, oy, w, h, tw, th, fmt) = decode(d, e)
            up = upscale2x_limpo(img, False, False)
            ntw, nth = pow2(2*w), pow2(2*h)
            pad = np.pad(up, ((0, nth-2*h), (0, ntw-2*w), (0, 0)), mode='edge')
            data, clut, ncolors, mae = encode(pad, fmt)
            assert mae == 0.0
            struct.pack_into('<hhHHHH', e, 24, ox*2, oy*2, w*2, h*2, ntw, nth)
            struct.pack_into('<I', e, 60, 1)  # log2 of the factor (front 32)
            struct.pack_into('<I', e, 56, footprint(ntw, nth, fmt))
            log.append(f'{path.name}:{name} {w}x{h}->{2*w}x{2*h} '
                       f'tex {tw}x{th}->{ntw}x{nth} fmt{fmt} colors{ncolors} '
                       f'vram {footprint(tw, th, fmt)}->{footprint(ntw, nth, fmt)}')
        entries.append(e); blobs.append((data, clut, (doff, dsz, coff, csz), upscale and name in alvos))
    out = bytearray(header)
    struct.pack_into('<I', out, 20, 64)
    struct.pack_into('<I', out, 24, 64 + ni*IMG)
    out += b'\0' * (ni*IMG) + layouts
    seen = {}
    for e, (data, clut, orig_key, changed) in zip(entries, blobs):
        # alias in the file original (same offsets) continues alias:
        # not duplicate blob nor fatten a arena of the menu
        if not changed and orig_key in seen:
            noff, ncoff = seen[orig_key]
            struct.pack_into('<II', e, 40, noff, len(data))
            struct.pack_into('<II', e, 48, ncoff, len(clut))
            continue
        noff = len(out)
        struct.pack_into('<II', e, 40, noff, len(data)); out += data
        ncoff = len(out) if clut else 0
        struct.pack_into('<II', e, 48, ncoff, len(clut)); out += clut
        if not changed:
            seen[orig_key] = (noff, ncoff)
    for i, e in enumerate(entries):
        out[64 + i*IMG:64 + (i+1)*IMG] = e
    struct.pack_into('<I', out, 32, len(out))
    return bytes(out), log

def main():
    upscale = '--upscale' in sys.argv
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    src, dst = Path(args[0]), Path(args[1])
    dst.mkdir(parents=True, exist_ok=True)
    for fname, alvos in ALVOS.items():
        blob, log = transform(src/fname, alvos, upscale)
        (dst/fname).write_bytes(blob)
        print('\n'.join(log))
        print(f'{fname}: {(src/fname).stat().st_size} -> {len(blob)} B')

if __name__ == '__main__':
    main()
