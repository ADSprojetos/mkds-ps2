#!/usr/bin/env python3
# font_assets.py - MKDS-PS2 phase 6 step B: original font/labels/text
# from your ROM -> assets/font.mk2f.
#
# What it decodes (everything from your European ROM, nothing in the package):
#  - NFTR (Main2D.carc): marioFont + LC_Font_m + LC_Font_s.
#    FINF/CGLP (glyphs 1-2bpp), CWDH (left/width/advance by glyph),
#    CMAP (Unicode code -> glyph; types 0 direct, 1 table,
#    2 sparse pairs). PSMT8 atlas: index = level*5 (0,5,10,15),
#    white CLUT with increasing alpha, generated at runtime.
#  - BMG (MESG/bmg1, INF1/DAT1, UTF-16LE with escapes 0x001a):
#    all *_us.bmg from the _us .carc files (common has character/
#    cup/track names, menu/mission/rule/option/record...).
#    Escapes become \\x01<type> markers in the Latin-1 text (counted).
#  - BNLL (JNLL): dynamic labels of all _us screens (+Ending).
#    12 B entries: x/y s12 with flags in the high nibble, field3,
#    field4 (raw, partial semantics), UTF-16 string offset.
#    NOTE: the BNLL string is usually a Japanese placeholder
#    ("course name") swapped at runtime for the BMG text; the
#    layout (position) is the faithful data; the string is kept for tests.
#
# MK2F v1: 64 B header, font/string/label tables, data.
# Runtime: src/font.c (draws with the atlas, FontM fallback with no asset).
import struct

FONTS = [('mario', 'data/Main2D.carc', 'marioFont.NFTR'),
         ('lc_m', 'data/Main2D.carc', 'LC_Font_m.NFTR'),
         ('lc_s', 'data/Main2D.carc', 'LC_Font_s.NFTR')]


def _u16(b, o):
    return struct.unpack_from('<H', b, o)[0]


def _u32(b, o):
    return struct.unpack_from('<I', b, o)[0]


# ---------------------------------------------------------------- NFTR
def parse_nftr(b):
    assert b[:4] == b'RTFN', b[:4]
    # FINF in 16: FNIF, size, type, lineFeed, altChar u16,
    # defaultWidth(3B), encoding, ofs CGLP/CWDH/CMAP (relative a
    # FINF+8, checked nodes 3 files of the ROM European)
    assert b[16:20] == b'FNIF'
    line_feed = b[21]
    cglp, cwdh, cmap = struct.unpack_from('<III', b, 32)
    cglp, cwdh, cmap = cglp - 8, cwdh - 8, cmap - 8
    assert b[cglp:cglp + 4] == b'PLGC'
    cell_w, cell_h = b[cglp + 8], b[cglp + 9]
    cell_bytes = _u16(b, cglp + 10)
    baseline, max_w, bpp = b[cglp + 12], b[cglp + 13], b[cglp + 14]
    n_glyphs = (_u32(b, cglp + 4) - 16) // cell_bytes
    glyphs = []
    for i in range(n_glyphs):
        raw = b[cglp + 16 + i * cell_bytes:
                cglp + 16 + (i + 1) * cell_bytes]
        px = []
        if bpp == 2:
            for byte in raw:
                px += [(byte >> 6) & 3, (byte >> 4) & 3,
                       (byte >> 2) & 3, byte & 3]
        elif bpp == 1:
            for byte in raw:
                px += [(byte >> k) & 1 for k in range(7, -1, -1)]
        else:
            raise ValueError(f'NFTR bpp {bpp} not supported')
        glyphs.append(px[:cell_w * cell_h])
    # CWDH in chain: start,end,next; 3 B/glyph (left i8,width,advance)
    metrics = [(0, cell_w, cell_w)] * n_glyphs
    o = cwdh
    while o:
        assert b[o:o + 4] == b'HDWC', b[o:o + 4]
        start, end = _u16(b, o + 8), _u16(b, o + 10)
        nxt = _u32(b, o + 12)
        for i in range(start, end + 1):
            p = o + 16 + (i - start) * 3
            left = b[p] - 256 if b[p] >= 128 else b[p]
            metrics[i] = (left, b[p + 1], b[p + 2])
        o = nxt - 8 if nxt else 0
    # CMAP in chain: codeBegin,codeEnd,type,res,next; data:
    # type0: initial u16 index; type1: u16 per code (0xffff=none);
    # tipo2: u16 nPares + pairs (code,index)
    cmap_map = {}
    o = cmap
    while o:
        assert b[o:o + 4] == b'PAMC', b[o:o + 4]
        cb, ce, mtype = _u16(b, o + 8), _u16(b, o + 10), _u16(b, o + 12)
        nxt = _u32(b, o + 16)
        if mtype == 0:
            base = _u16(b, o + 20)
            for c in range(cb, ce + 1):
                cmap_map[c] = base + (c - cb)
        elif mtype == 1:
            for c in range(cb, ce + 1):
                idx = _u16(b, o + 20 + (c - cb) * 2)
                if idx != 0xffff:
                    cmap_map[c] = idx
        elif mtype == 2:
            n = _u16(b, o + 20)
            for i in range(n):
                c, idx = struct.unpack_from('<HH', b, o + 22 + i * 4)
                cmap_map[c] = idx
        else:
            raise ValueError(f'CMAP type {mtype}')
        o = nxt - 8 if nxt else 0
    cmap_map = {c: i for c, i in cmap_map.items() if i < n_glyphs}
    return dict(cell_w=cell_w, cell_h=cell_h, line_feed=line_feed,
                baseline=baseline, max_w=max_w, bpp=bpp,
                glyphs=glyphs, metrics=metrics, cmap=cmap_map)


def _atlas(font):
    cols = 16
    rows = (len(font['glyphs']) + cols - 1) // cols
    w = 1
    while w < cols * font['cell_w']:
        w *= 2
    h = 1
    while h < rows * font['cell_h']:
        h *= 2
    max_level = 3 if font['bpp'] == 2 else 1
    atlas = bytearray(w * h)
    for i, px in enumerate(font['glyphs']):
        gx, gy = (i % cols) * font['cell_w'], (i // cols) * font['cell_h']
        for y in range(font['cell_h']):
            for x in range(font['cell_w']):
                lvl = px[y * font['cell_w'] + x]
                atlas[(gy + y) * w + gx + x] = lvl * 15 // max_level
    return bytes(atlas), w, h, cols


# ----------------------------------------------------------------- BMG
def parse_bmg(b):
    """Returns (strings Latin-1, n_escapes). Escape 0x001a + u16 len
    (bytes, incluindo the 4 of the header) becomes \\x01 + type."""
    assert b[:4] == b'MESG' and b[4:8] == b'bmg1', b[:8]
    n_blocks = _u32(b, 12)
    secs = {}
    off = 32
    for _ in range(n_blocks):
        secs[b[off:off + 4]] = (off, _u32(b, off + 4))
        off += _u32(b, off + 4)
    io, _isz = secs[b'INF1']
    count, esz = _u16(b, io + 8), _u16(b, io + 10)
    offs = [_u32(b, io + 16 + i * esz) for i in range(count)]
    do, _dsz = secs[b'DAT1']
    base = do + 8
    strings, escapes = [], 0
    for o in offs:
        chars, p = [], base + o
        while p + 2 <= len(b):
            c = _u16(b, p)
            p += 2
            if c == 0:
                break
            if c == 0x1a:
                ln = _u16(b, p)
                tipo = b[p + 2] if p + 2 < len(b) else 0
                chars.append('\x01' + chr(tipo))
                escapes += 1
                p += max(2, ln - 2)
            elif c < 256:
                chars.append(chr(c))
            else:
                chars.append('?')
        strings.append(''.join(chars))
    return strings, escapes


# ---------------------------------------------------------------- BNLL
def parse_bnll(b):
    assert b[:4] == b'JNLL', b[:4]
    count = _u16(b, 6)
    labels = []
    for i in range(count):
        xw, yw, f3, f4, soff = struct.unpack_from('<HHHHI', b, 8 + i * 12)
        x = xw & 0x0fff
        y = yw & 0x0fff
        if x >= 0x800:
            x -= 0x1000
        if y >= 0x800:
            y -= 0x1000
        chars, p = [], soff
        while p + 2 <= len(b):
            c = _u16(b, p)
            p += 2
            if c == 0:
                break
            chars.append(chr(c))
        labels.append(dict(x=x, y=y, xflags=xw >> 12, yflags=yw >> 12,
                           f3=f3, f4=f4, text=''.join(chars)))
    return labels


# ------------------------------------------------------------- MK2F v1
# header 64 B: magic, see u16, n_fonts u16, n_strings u32,
#   n_labels u32, ofs_fonts/strings/labels/total u32, pad
# font 64 B: name[16], cell_w/h/line/baseline/max_w/cols u8 x6,
#   n_glyphs u16, atlas_w/h u16, cmap_count u16, ofs_atlas u32,
#   atlas_bytes u32, ofs_metrics u32, ofs_cmap u32, pad
# string 32 B: src[16], idx u16, len u16, ofs u32, pad
# label 48 B: file[24], x i16, y i16, xflags/yflags u8, f3/f4 u16,
#   idx u16, len u16, ofs u32 (text UTF-16LE), pad
def build_font(fs, open_carc):
    fonts, strings, labels = [], [], []
    report = {'fonts': {}, 'bmg': {}, 'bnll_files': 0, 'bnll_labels': 0}
    carc_cache = {}

    def carc(path):
        if path not in carc_cache:
            carc_cache[path] = open_carc(fs[path])[0]
        return carc_cache[path]

    for name, path, fname in FONTS:
        f = parse_nftr(carc(path)[fname])
        atlas, aw, ah, cols = _atlas(f)
        fonts.append(dict(name=name, font=f, atlas=atlas, aw=aw, ah=ah,
                          cols=cols))
        report['fonts'][name] = dict(
            cell=f"{f['cell_w']}x{f['cell_h']}", bpp=f['bpp'],
            glyphs=len(f['glyphs']), cmap=len(f['cmap']),
            atlas=f'{aw}x{ah}', atlas_bytes=len(atlas),
            ascii=all(c in f['cmap'] for c in range(0x20, 0x7f)))
    # BMG + BNLL of all the .carc _us (+ Ending, without language)
    for path in sorted(fs):
        if not (path.endswith('_us.carc') or path == 'data/Scene/Ending.carc'):
            continue
        for fname in sorted(carc(path)):
            low = fname.lower()
            if low.endswith('.bmg'):
                src = fname.rsplit('/', 1)[-1][:-4]
                strs, esc = parse_bmg(carc(path)[fname])
                for i, s in enumerate(strs):
                    strings.append((src, i, s))
                report['bmg'][f'{path}:{fname}'] = dict(
                    strings=len(strs), escapes=esc)
            elif low.endswith('.bnll'):
                labs = parse_bnll(carc(path)[fname])
                report['bnll_files'] += 1
                report['bnll_labels'] += len(labs)
                for i, lab in enumerate(labs):
                    labels.append((fname.rsplit('/', 1)[-1][:-5], i, lab))
    # builds the binary
    hdr = 64
    ofs_fonts = hdr
    ofs_strings = ofs_fonts + len(fonts) * 64
    ofs_labels = ofs_strings + len(strings) * 32
    data_off = ofs_labels + len(labels) * 48
    out = bytearray(data_off)
    blobs = []          # (offset, bytes) for attach in order

    def put(blob):
        nonlocal data_off
        off = data_off
        blobs.append(blob)
        data_off += len(blob)
        if data_off % 16:
            pad = 16 - data_off % 16
            blobs.append(b'\0' * pad)
            data_off += pad
        return off

    for i, fd in enumerate(fonts):
        f = fd['font']
        o_atlas = put(fd['atlas'])
        metrics = b''.join(struct.pack('<bBBx', *m) for m in f['metrics'])
        o_metrics = put(metrics)
        cmap_blob = b''.join(struct.pack('<HH', c, idx)
                             for c, idx in sorted(f['cmap'].items()))
        o_cmap = put(cmap_blob)
        o = ofs_fonts + i * 64
        out[o:o + 16] = fd['name'].encode().ljust(16, b'\0')
        struct.pack_into('<BBBBBBHHHHIII', out, o + 16,
                         f['cell_w'], f['cell_h'], f['line_feed'],
                         f['baseline'], f['max_w'], fd['cols'],
                         len(f['glyphs']), fd['aw'], fd['ah'],
                         len(f['cmap']), o_atlas, len(fd['atlas']),
                         o_metrics)
        struct.pack_into('<I', out, o + 16 + 6 + 8 + 12, o_cmap)
    for i, (src, idx, s) in enumerate(strings):
        raw = s.encode('latin-1', 'replace')
        o_data = put(raw + b'\0')
        o = ofs_strings + i * 32
        out[o:o + 16] = src.encode().ljust(16, b'\0')[:16]
        struct.pack_into('<HHI', out, o + 16, idx, len(raw), o_data)
    for i, (fname, idx, lab) in enumerate(labels):
        raw = lab['text'].encode('utf-16-le')
        o_data = put(raw + b'\0\0')
        o = ofs_labels + i * 48
        out[o:o + 24] = fname.encode().ljust(24, b'\0')[:24]
        struct.pack_into('<hhBBHHHHI', out, o + 24, lab['x'], lab['y'],
                         lab['xflags'], lab['yflags'], lab['f3'],
                         lab['f4'], idx, len(lab['text']), o_data)
    for blob in blobs:
        out += blob
    out[0:4] = b'MK2F'
    struct.pack_into('<HHIIIII', out, 4, 1, len(fonts), len(strings),
                     len(labels), ofs_fonts, ofs_strings, ofs_labels)
    struct.pack_into('<I', out, 28, len(out))
    report['strings'] = len(strings)
    report['labels'] = len(labels)
    report['file_bytes'] = len(out)
    return bytes(out), report
