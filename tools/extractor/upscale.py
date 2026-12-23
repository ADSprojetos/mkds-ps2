#!/usr/bin/env python3
"""Workstream 28 - selective upscaling that preserves edges (no blur).

Transforms existing .mk2m files (no ROM needed):
 1. Smallest REAL VRAM footprint format (gsKit_texture_size, GS blocks
    of 256 B - not raw bytes): exact PSMT4/PSMT8, CT16 (gs_format=3,
    RGB555+1-bit alpha) when alpha is binary (0/opaque) and the
    footprint is smaller, exact CT32 otherwise.
    Reason: a 32x32 PSMT8 texture costs 8192 (data) + 8192 (16x16 CT32
    CLUT) = 16384 B of VRAM for 1024 texels; in CT16 it costs 2048 B.
    DS color is RGB555 (palette) or texcomp interpolation between 555
    colors: quantizing to 555 errs MAE < 1/255 (measured).
    Intermediate alpha (A3I5/A5I3: water/washes) NEVER goes to CT16.
 2. Selective clean 2x upscale (karts, drivers, items, countdown,
    bosses/trophies <=64x64, track detail <=2048 texels): neighbor
    color copy only, zero new colors, diagonals become a middle-texel
    step, NEAREST sampling = clean/vectorized, without bilinear blur
    (workstream 10) or invented colors.
    Large track textures (ground/wall/sky) are not upscaled: already
    128-256 px, clean 2x would only spend VRAM and smooth texcomp
    noise. MK2M UVs are normalized: the new dimension is transparent
    to geometry and SRT animation (scene.c scales by the record tex_w).

Usage: upscale.py <assets_in> <assets_out> [--report report.json]
Copies only the transformed .mk2m files, preserving relative paths.
The rest of the file (models/materials/vertices/anim) is byte-for-byte
identical; only texture records, blobs and offsets change.
"""
import argparse, json, math, struct, sys
from pathlib import Path

import numpy as np

GSF_T8, GSF_T4, GSF_CT32, GSF_CT16 = 0, 1, 2, 3
PSM = {GSF_T8: 0x13, GSF_T4: 0x14, GSF_CT32: 0x00, GSF_CT16: 0x02}


def _align(x, n):
    return ((x + n - 1) // n) * n


def gs_texture_size(w, h, psm):
    """Real gsKit_texture_size (VRAM footprint in 256 B blocks),
    transcribed from the libgskit.a disassembly (gsTexture.c)."""
    if psm == 0x00:    # CT32: block 8x8
        bw, bh, grp = math.ceil(w / 8), math.ceil(h / 8), 'A'
    elif psm == 0x13:  # T8: block 16x16
        bw, bh, grp = math.ceil(w / 16), math.ceil(h / 16), 'A'
    elif psm == 0x02:  # CT16: block 16x8
        bw, bh, grp = math.ceil(w / 16), math.ceil(h / 8), 'B'
    elif psm == 0x14:  # T4: block 32x16
        bw, bh, grp = math.ceil(w / 32), math.ceil(h / 16), 'B'
    else:
        raise ValueError(psm)
    if grp == 'A':
        if bw < 3:
            if bh < 2:
                return bw * bh * 256
            if bh >= 3:
                return _align(bw, 2) * _align(bh, 2) * 256
        elif bw < 5:
            if bh >= 3:
                return _align(bw, 2) * _align(bh, 2) * 256
        elif bw >= 9:
            return _align(bw, 8) * _align(bh, 4) * 256
        if bh < 5:
            return _align(bw, 8) * _align(bh, 4) * 256
        return _align(bw, 4) * _align(bh, 4) * 256
    if bw < 2:
        if bh < 3:
            return bw * bh * 256
    elif bw == 2:
        if bh < 5:
            return _align(bw, 2) * _align(bh, 2) * 256
    elif bw >= 5:
        return _align(bw, 4) * _align(bh, 8) * 256
    if bh >= 9:
        return _align(bw, 4) * _align(bh, 8) * 256
    return _align(bw, 4) * _align(bh, 4) * 256


def footprint(w, h, gsf):
    t = gs_texture_size(w, h, PSM[gsf])
    if gsf == GSF_T8:
        t += gs_texture_size(16, 16, 0x00)   # CLUT 256 (8192!)
    elif gsf == GSF_T4:
        t += gs_texture_size(8, 2, 0x00)     # CLUT 16 (256)
    return t


def decode_rgba(data, tex):
    """Texture MK2M -> (h,w,4) uint8, alpha in the scale GS 0..128."""
    w, h, gsf = tex['w'], tex['h'], tex['gsf']
    doff, dsz, coff, csz = tex['doff'], tex['dsz'], tex['coff'], tex['csz']
    if gsf == GSF_CT32:
        return np.frombuffer(data[doff:doff + dsz], np.uint8).reshape(h, w, 4).copy()
    if gsf == GSF_CT16:
        v = np.frombuffer(data[doff:doff + dsz], '<u2').reshape(h, w).astype(np.uint16)
        img = np.empty((h, w, 4), np.uint8)
        for ch, shift in ((0, 0), (1, 5), (2, 10)):
            c = ((v >> shift) & 31).astype(np.uint8)
            img[..., ch] = (c << 3) | (c >> 2)
        img[..., 3] = np.where(v & 0x8000, 128, 0).astype(np.uint8)
        return img
    # paletizada: CLUT T8 comes swizzlada CSM1 (involution), T4 linear
    raw_clut = np.frombuffer(data[coff:coff + csz], np.uint8).reshape(-1, 4)
    if gsf == GSF_T8:
        clut = np.zeros((256, 4), np.uint8)
        for j, e in enumerate(raw_clut):
            clut[(j & 0xE7) | ((j & 0x08) << 1) | ((j & 0x10) >> 1)] = e
    else:
        clut = np.zeros((16, 4), np.uint8)
        clut[:len(raw_clut)] = raw_clut
    raw = np.frombuffer(data[doff:doff + dsz], np.uint8)
    if gsf == GSF_T4:
        idx = np.empty(len(raw) * 2, np.uint8)
        idx[0::2] = raw & 15
        idx[1::2] = raw >> 4
        idx = idx[:w * h].reshape(h, w)
    else:
        idx = raw[:w * h].reshape(h, w)
    return clut[idx].copy()


def upscale2x_limpo(img, wrap_s, wrap_t):
    """Upscale 2x clean/vectorized: bilinear 2x + snap for color more
    next of the palette ORIGINAL. Zero colors new, area flat
    continues flat, diagonal becomes step of middle texel with color
    full (without gradient blurred of the bilinear pure and without the
    speckle of the upscale clean in texture texcomp, measured in the sheet
    of evidence). Sampling NEAREST after = edge defined."""
    h, w = img.shape[:2]
    # pad 1 texel: wrap repeats, clamp extends a edge
    if wrap_t:
        p = np.concatenate([img[-1:], img, img[:1]], axis=0)
    else:
        p = np.concatenate([img[:1], img, img[-1:]], axis=0)
    if wrap_s:
        p = np.concatenate([p[:, -1:], p, p[:, :1]], axis=1)
    else:
        p = np.concatenate([p[:, :1], p, p[:, -1:]], axis=1)
    f = p.astype(float)
    # output (2h,2w): position in the pad = (i+0.5)/2 - 0.5 + 1
    ys = (np.arange(h * 2) + 0.5) / 2 + 0.5
    xs = (np.arange(w * 2) + 0.5) / 2 + 0.5
    y0 = np.floor(ys).astype(int); x0 = np.floor(xs).astype(int)
    fy = (ys - y0)[:, None, None]; fx = (xs - x0)[None, :, None]
    up = (f[y0][:, x0] * (1 - fy) * (1 - fx) + f[y0][:, x0 + 1] * (1 - fy) * fx +
          f[y0 + 1][:, x0] * fy * (1 - fx) + f[y0 + 1][:, x0 + 1] * fy * fx)
    pal = np.unique(img.reshape(-1, 4), axis=0).astype(float)
    flat = up.reshape(-1, 4)
    out = np.empty_like(flat)
    amax = max(float(img[..., 3].max()), 1.0)
    for i in range(0, len(flat), 4096):
        chunk = flat[i:i + 4096]
        d = ((chunk[:, None, :3] - pal[None, :, :3]) ** 2).sum(2) + \
            ((chunk[:, None, 3] - pal[None, :, 3]) * 255.0 / amax) ** 2 * 4
        out[i:i + 4096] = pal[d.argmin(1)]
    return out.reshape(h * 2, w * 2, 4).astype(np.uint8)

def scale2x(img, wrap_s, wrap_t):
    """EPX/upscale2x-clean: each texel becomes 2x2 copying neighbor when a
    diagonal confirma. Zero colors new (palette preserved)."""
    def shift(a, dy, dx, wrap):
        if wrap:
            return np.roll(a, (dy, dx), axis=(0, 1))
        p = np.pad(a, ((1, 1), (1, 1), (0, 0)), mode='edge')
        return p[1 + dy:1 + dy + a.shape[0], 1 + dx:1 + dx + a.shape[1]]
    # neighbor outside of the axis with wrap own: applies axis a axis
    up = shift(img, -1, 0, wrap_t); down = shift(img, 1, 0, wrap_t)
    left = shift(img, 0, -1, wrap_s); right = shift(img, 0, 1, wrap_s)
    eq = lambda a, b: (a == b).all(axis=2)
    h, w = img.shape[:2]
    out = np.empty((h * 2, w * 2, 4), np.uint8)
    m = eq(left, up) & ~eq(left, down) & ~eq(up, right)
    out[0::2, 0::2] = np.where(m[..., None], left, img)
    m = eq(up, right) & ~eq(up, left) & ~eq(right, down)
    out[0::2, 1::2] = np.where(m[..., None], right, img)
    m = eq(down, left) & ~eq(down, right) & ~eq(left, up)
    out[1::2, 0::2] = np.where(m[..., None], left, img)
    m = eq(right, down) & ~eq(right, up) & ~eq(down, left)
    out[1::2, 1::2] = np.where(m[..., None], right, img)
    return out


def encode(img, gsf):
    """(h,w,4) alpha GS -> (data, clut, palette_entries, mae_rgb)."""
    h, w = img.shape[:2]
    if gsf == GSF_CT32:
        return img.astype(np.uint8).tobytes(), b'', 0, 0.0
    if gsf == GSF_CT16:
        q = np.round(img[..., :3].astype(float) * 31 / 255).astype(np.uint16)
        rec = ((q << 3) | (q >> 2)).astype(int)
        mae = float(np.abs(rec - img[..., :3].astype(int)).mean())
        v = q[..., 0] | (q[..., 1] << 5) | (q[..., 2] << 10) | \
            np.where(img[..., 3] >= 64, 0x8000, 0).astype(np.uint16)
        return v.astype('<u2').tobytes(), b'', 0, mae
    colors, inverse = np.unique(img.reshape(-1, 4), axis=0, return_inverse=True)
    idx = inverse.reshape(h, w).astype(np.uint8)
    palette = [tuple(int(x) for x in c) for c in colors]
    if gsf == GSF_T8:
        entries = palette + [(0, 0, 0, 0)] * (256 - len(palette))
        out = [None] * 256
        for i, e in enumerate(entries):
            out[(i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)] = e
        clut = b''.join(struct.pack('<BBBB', *e) for e in out)
        return idx.tobytes(), clut, len(palette), 0.0
    entries = palette + [(0, 0, 0, 0)] * (16 - len(palette))
    clut = b''.join(struct.pack('<BBBB', *e) for e in entries)
    flat = idx.reshape(-1)
    if len(flat) % 2:
        flat = np.append(flat, 0)
    return (flat[0::2] | (flat[1::2] << 4)).astype(np.uint8).tobytes(), \
        clut, len(palette), 0.0


def best_format(img):
    """Smaller footprint; empate prefers exact (T4/T8/CT32) a CT16."""
    h, w = img.shape[:2]
    uniq = len(np.unique(img.reshape(-1, 4), axis=0))
    alpha_bin = bool(((img[..., 3] == 0) | (img[..., 3] == 128)).all())
    cands = []
    if uniq <= 16:
        cands.append((footprint(w, h, GSF_T4), 0, GSF_T4))
    if uniq <= 256:
        cands.append((footprint(w, h, GSF_T8), 0, GSF_T8))
    if alpha_bin:
        cands.append((footprint(w, h, GSF_CT16), 1, GSF_CT16))
    cands.append((footprint(w, h, GSF_CT32), 0, GSF_CT32))
    cands.sort()
    return cands[0][2], uniq, alpha_bin


def want_upscale(rel, tex):
    parts = rel.split('/')
    cat = parts[0] if len(parts) > 1 else Path(rel).stem
    w, h = tex['w'], tex['h']
    if cat in ('karts', 'drivers', 'kart'):
        return w <= 128 and h <= 64
    if rel in ('items.mk2m', 'countdown.mk2m'):
        return w <= 128 and h <= 64
    if cat in ('missions', 'award'):
        # front 31: 64x128 (bomb_king) also goes up, equal to the
        # other bosses; was a single texture of boss in 1x.
        return w <= 64 and h <= 128
    if cat == 'tracks' or rel in ('track.mk2m', 'cross_course.mk2m'):
        return w * h <= 2048
    return False  # lakitu (animation of face) and rest: only format


def transform(data, rel):
    if data[:4] != b'MK2M':
        return None, None
    ver, hsize = struct.unpack_from('<HH', data, 4)
    n_mat, n_tex = struct.unpack_from('<I', data, 16)[0], \
        struct.unpack_from('<I', data, 24)[0]
    ofs_mat, ofs_tex = struct.unpack_from('<I', data, 40)[0], \
        struct.unpack_from('<I', data, 48)[0]
    ofs_texdata, total = struct.unpack_from('<I', data, 56)[0], \
        struct.unpack_from('<I', data, 60)[0]
    wraps = {}
    for i in range(n_mat):
        o = ofs_mat + i * 40
        ti, = struct.unpack_from('<h', data, o + 16)
        if ti >= 0:
            wraps.setdefault(ti, []).append(data[o + 21])
    texs, rows = [], []
    vram_before = footprint(8, 8, GSF_CT32)  # white 8x8 of the scene
    vram_after = vram_before
    for i in range(n_tex):
        o = ofs_tex + i * 48
        name = data[o:o + 16].split(b'\0')[0].decode('latin1')
        w, h, gsf, dsf, pal = struct.unpack_from('<HHBBH', data, o + 16)
        doff, dsz, coff, csz = struct.unpack_from('<IIII', data, o + 24)
        tex = dict(name=name, w=w, h=h, gsf=gsf, dsf=dsf,
                   doff=doff, dsz=dsz, coff=coff, csz=csz)
        img = decode_rgba(data, tex)
        up = want_upscale(rel, tex)
        if up:
            ws = any(x & 1 for x in wraps.get(i, [0]))
            wt = any(x & 2 for x in wraps.get(i, [0]))
            img = upscale2x_limpo(img, ws, wt)
        ngsf, uniq, alpha_bin = best_format(img)
        blob, clut, entries, mae = encode(img, ngsf)
        nh, nw = img.shape[:2]
        before, after = footprint(w, h, gsf), footprint(nw, nh, ngsf)
        vram_before += before
        vram_after += after
        texs.append(dict(name=name, w=nw, h=nh, gsf=ngsf, dsf=dsf,
                         entries=entries, data=blob, clut=clut))
        rows.append(dict(name=name, antes=[w, h, gsf], depois=[nw, nh, ngsf],
                         upscale=bool(up), cores=uniq, alpha_bin=alpha_bin,
                         mae_rgb555=round(mae, 3),
                         vram_antes=before, vram_depois=after))
    # reconstrói: prefixo equal, texdata new, anim relocado
    align = lambda x: (x + 15) // 16 * 16
    out = bytearray(data[:ofs_texdata])
    cursor = ofs_texdata
    for t in texs:
        cursor = align(cursor)
        out += b'\0' * (cursor - len(out))
        t['doff'] = cursor
        out += t['data']
        cursor += len(t['data'])
        if t['clut']:
            cursor = align(cursor)
            out += b'\0' * (cursor - len(out))
            t['coff'] = cursor
            out += t['clut']
            cursor += len(t['clut'])
        else:
            t['coff'] = 0
    if ver >= 2 and hsize >= 96:
        ofs_anim, n_na, n_ma = struct.unpack_from('<III', data, 64)
        if ofs_anim and ofs_anim < len(data):
            new_anim = align(cursor)
            out += b'\0' * (new_anim - len(out))
            blob = bytearray(data[ofs_anim:])
            delta = new_anim - ofs_anim
            for i in range(n_na + n_ma):
                # node: ofs_dados in +24; mat: ofs_dados in +28
                field = 32 * i + (24 if i < n_na else 28)
                old, = struct.unpack_from('<I', blob, field)
                struct.pack_into('<I', blob, field, old + delta)
            out += blob
            struct.pack_into('<I', out, 64, new_anim)
    struct.pack_into('<I', out, 60, len(out))
    for i, t in enumerate(texs):
        o = ofs_tex + i * 48
        struct.pack_into('<HHBBH', out, o + 16, t['w'], t['h'],
                         t['gsf'], t['dsf'], t['entries'])
        struct.pack_into('<IIIII', out, o + 24, t['doff'], len(t['data']),
                         t['coff'], len(t['clut']),
                         footprint(t['w'], t['h'], t['gsf']))
    info = dict(file=rel, size_before=len(data), size_after=len(out),
                vram_before=vram_before, vram_after=vram_after,
                textures=rows)
    return bytes(out), info


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('input')
    ap.add_argument('output')
    ap.add_argument('--report', '--relatorio', dest='report',
                    help='write a JSON report to this path')
    args = ap.parse_args()
    src, dst = Path(args.input), Path(args.output)
    infos = []
    for p in sorted(src.rglob('*.mk2m')):
        rel = str(p.relative_to(src))
        out, info = transform(p.read_bytes(), rel)
        if out is None:
            continue
        q = dst / rel
        q.parent.mkdir(parents=True, exist_ok=True)
        q.write_bytes(out)
        infos.append(info)
        print(f"{rel}: VRAM {info['vram_before']} -> {info['vram_after']} "
              f"file {info['size_before']} -> {info['size_after']}")
    if args.report:
        Path(args.report).write_text(json.dumps(infos, indent=1))
    print(f"{len(infos)} files transformed")


if __name__ == '__main__':
    main()
