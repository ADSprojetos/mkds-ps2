#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
converter.py - MKDS-PS2: NSBMD/NSBTX -> MK2M + KCL/NKM -> MK2R (all tracks/karts)

Reads your own .nds ROM (or a .zip containing the .nds), opens the .carc
files (LZ77 type 0x10 over NARC), parses NSBMD (MDL0/SBC/GX display lists)
and NSBTX (TEX0), decodes the DS textures (formats 1,2,3,4,5 texcomp,
A5I3, direct), converts them to GS PSMT8/PSMT4/CT32 (lossless CT32 when
>256 colors) and generates:
  - track.mk2m / kart.mk2m / race.mk2r / audio.mk2a / manifest.txt (legacy,
    Figure-8 + Mario) + tracks/tNN|bNN|xNN|mNN|cNN.mk2m/.mk2r (32 race +
    6 battle + extras/mission/ceremony), karts/kNN.mk2m (13 characters,
    variants a/b/c present) and audio/aNNN.mk2a (music by SEQ, deduplicated)
  - relatorio.json / relatorio.md  real measurements + RAM/VRAM estimates
  - preview_track.png / preview_kart.png  PC render from the re-read binary

No Nintendo assets are redistributed: everything is generated locally
from your ROM, into the --output folder (default assets/). Requires
numpy and Pillow. Format knowledge reused (without copying code) from:
  - MKDSrust-main/build_tool/src/dsfiles.rs (GPL-3.0): .carc = LZ77 0x10 + NARC,
    header KCL.
  - mkds-main/libs/NitroSystem/g3d/include/model_material_set.h and
    texture_resource_type.h (MIT): structs NNSG3dResMdl/ResMatData/ResShpData/
    ResTex/ResDict; src/model_texture_bind.c (bind material<->texture/palette),
    src/ITCM/model_draw_and_irq_handler.c (interpreter SBC),
    src/ITCM/texture_matrix_calc.c + kart_ground_contact.c (matrix of texture
    Maya), libs/NitroSystem/gfd/src/vram_alloc_joint_srt.c (order SRT of the joint).
  - DS-Kart-Recompiled / MKDSrust are recompilations: what parses
    NSBMD/NKM/KCL in them is the game's original code, so there is no
    reusable parser; the parser here is therefore our own, validated
    against the NSBMD header counters and each model's bounds (mBox).

MK2M FORMAT v1 (little-endian, sections aligned to 16 bytes)
  Header 64B:
    0  char[4] magic "MK2M"
    4  u16 version=1          6  u16 header_size=64
    8  u32 flags (bit0: has skybox)
    12 u32 num_models         16 u32 num_materials
    20 u32 num_batches        24 u32 num_textures
    28 u32 num_vertices       32 u32 num_triangles
    36 u32 ofs_models         40 u32 ofs_materials
    44 u32 ofs_batches        48 u32 ofs_textures
    52 u32 ofs_vertices       56 u32 ofs_texdata
    60 u32 total_size
  Model 80B:
    0  char[16] name (NUL-padded)
    16 u32 first_vertex       20 u32 vertex_count   24 u32 tri_count
    28 u32 flags (bit0 skybox, bit1 has material translucent,
                  bit2 MapObj in space local - not draw without instance OBJI)
    32 f32 origin[3]          44 f32 pos_scale      (world = origin + q*pos_scale)
    48 f32 bounds_min[3]      60 f32 bounds_max[3]
    72 u32 first_batch        76 u32 batch_count
  Material 40B:
    0  char[16] name
    16 s16 tex_index (-1 = without texture)
    18 u8  alpha_ps2 (0..128; 128=opaque)
    19 u8  cull (0=ambos,1=so front/cull back,2=so back,3=nenhum)
    20 u8  poly_mode (0=modulate,1=decal,2=toon,3=shadow)
    21 u8  wrap (bit0 repeat_s, bit1 repeat_t, bit2 flip_s, bit3 flip_t)
    22 u8  lights (bitmask DS) 23 u8 fog (0/1)
    24 u32 diffuse_rgba8888   28 u32 ambient_rgba8888
    32 u32 poly_attr_ds (raw, for reference)  36 u32 reserved
  Batch 16B: u16 model_idx, u16 mat_idx, u32 first_vertex, u32 vertex_count,
             u32 flags (bit0 translucent)
             Vertices of the batch are soup of triangles (3 by triangle),
             agrupados by material inside of the model (opaque before of the
             translucent). Loader: for each batch, sets texture/CLUT of the
             material and draws vertex_count/3 triangles.
  Texture 48B:
    0  char[16] name
    16 u16 width   18 u16 height
    20 u8  gs_format (0=PSMT8, 1=PSMT4, 2=CT32, 3=CT16 RGB555+alpha1bit)
    21 u8  ds_format (format original 1..7)
    22 u16 clut_entries
    24 u32 data_offset (of the start of the file)  28 u32 data_size
    32 u32 clut_offset                          36 u32 clut_size
    40 u32 vram_bytes (footprint VRAM real)    44 u32 reserved
    Data: indices linear row-major (PSMT8: 1B/texel; PSMT4: 2 texels/B,
    nibble low = texel of the left). Upload via gsKit (that does the swizzle
    of the GS) or DMA manual with swizzle.
    CLUT: entries RGBA8888 with alpha in the scale of the GS (0..128, 128=opaque).
    CT32: data RGBA8888 linear, clut_offset=clut_size=0.
    PSMT8: CLUT already in the order CSM1 of the GS (blocks of 32: 0-7,16-23,8-15,24-31),
    ready for upload as CT32 16x16. PSMT4: order linear, 16 entries.
  Vertex 24B:
    0  u16 qpos[3]   (quantized by model: world = origin + q*pos_scale)
    6  s16 uv[2]     (fixed 4.12: uv = value/4096, already with matrix of texture
                      applied and normalized by the texture; repeat via wrap)
    10 s8  normal[3] (normalized *127; (0,0,0) = without normal)
    13 u8  pad
    14 u16 mat_idx   16 s16 tex_idx (redundant with the batch, for VU1)
    18 u8  color[4]  (RGBA8888, color of the vertex DS; alpha=255)
    22 u16 pad
  Texdata: index and CLUT blobs, each aligned to 16B.

Units: positions in "model units" = raw vertex/4096 * NSBMD posScale, with
node (SBC) transforms applied. Scaling to game world units (KCL/NKM) is
applied by the runtime (see the report: ~16x).
"""
import argparse, hashlib, io, json, math, struct, sys, zipfile, zlib
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np

# ---------------------------------------------------------------- utilidades
def u16(b, o): return struct.unpack_from('<H', b, o)[0]
def s16(b, o): return struct.unpack_from('<h', b, o)[0]
def u32(b, o): return struct.unpack_from('<I', b, o)[0]
def s32(b, o): return struct.unpack_from('<i', b, o)[0]
def sign10(v): return v - 1024 if v & 512 else v
def s16v(v): return v - 65536 if v & 0x8000 else v
def rgb555(v):
    r, g, bl = v & 31, (v >> 5) & 31, (v >> 10) & 31
    return ((r << 3) | (r >> 2), (g << 3) | (g >> 2), (bl << 3) | (bl >> 2), 255)

# ---------------------------------------------------------------- NitroFS
def read_rom(path):
    data = Path(path).read_bytes()
    if data[:2] == b'PK':
        zf = zipfile.ZipFile(io.BytesIO(data))
        name = [n for n in zf.namelist() if n.lower().endswith('.nds')][0]
        data = zf.read(name)
    assert data[12:16] in (b'AMCP', b'AMCE'), f'game code {data[12:16]!r}'
    return data

def nitrofs(data):
    fnt_off, fnt_size, fat_off, fat_size = struct.unpack_from('<IIII', data, 0x40)
    dirs = {}
    count = u16(data, fnt_off + 6)
    for i in range(count):
        off, first_id, _ = struct.unpack_from('<IHH', data, fnt_off + i * 8)
        dirs[0xF000 + i] = (fnt_off + off, first_id)
    names = {}
    def walk(dir_id, prefix):
        pos, fid = dirs[dir_id]
        while True:
            ln = data[pos]; pos += 1
            if ln == 0: return
            is_dir = ln & 0x80; ln &= 0x7F
            name = data[pos:pos+ln].decode('ascii', 'replace'); pos += ln
            if is_dir:
                sub = u16(data, pos); pos += 2
                walk(sub, prefix + name + '/')
            else:
                names[fid] = prefix + name; fid += 1
    walk(0xF000, '')
    files = {}
    for fid, path in names.items():
        start, end = struct.unpack_from('<II', data, fat_off + fid * 8)
        files[path] = data[start:end]
    return files

# ---------------------------------------------------------------- LZ10/NARC
def lz10(b):
    if b[0] != 0x10: raise ValueError('is not LZ77 type 0x10')
    size = b[1] | b[2] << 8 | b[3] << 16; p = 4
    if size == 0:
        size = u32(b, 4); p = 8
    out = bytearray()
    while len(out) < size:
        flags = b[p]; p += 1
        for bit in range(7, -1, -1):
            if len(out) >= size: break
            if flags >> bit & 1:
                x, y = b[p], b[p+1]; p += 2
                ln = (x >> 4) + 3; disp = (((x & 15) << 8) | y) + 1
                for _ in range(ln):
                    if len(out) >= size: break
                    out.append(out[-disp])
            else:
                out.append(b[p]); p += 1
    return bytes(out)

def narc(b):
    assert b[:4] == b'NARC', b[:4]
    total, hdr, nsec = u32(b, 8), u16(b, 12), u16(b, 14)
    off, secs = hdr, {}
    for _ in range(nsec):
        secs[b[off:off+4].decode('latin1')] = (off, u32(b, off + 4))
        off += u32(b, off + 4)
    bo, _ = secs['BTAF']
    count = u16(b, bo + 8)
    entries = [struct.unpack_from('<II', b, bo + 12 + i * 8) for i in range(count)]
    names = {}
    to, _ = secs['BTNF']; base = to + 8
    ndir = u16(b, base + 6)
    dirs = {}
    for i in range(ndir):
        so, fid, _ = struct.unpack_from('<IHH', b, base + i * 8)
        dirs[0xF000 + i] = (base + so, fid)
    def walk(dir_id, prefix):
        pos, fid = dirs[dir_id]
        while True:
            ln = b[pos]; pos += 1
            if ln == 0: return
            is_dir = ln & 0x80; ln &= 0x7F
            name = b[pos:pos+ln].decode('ascii', 'replace'); pos += ln
            if is_dir:
                sub = u16(b, pos); pos += 2
                walk(sub, prefix + name + '/')
            else:
                names[fid] = prefix + name; fid += 1
    if ndir: walk(0xF000, '')
    go, _ = secs['GMIF']; data_off = go + 8
    files = {names.get(i, f'#{i}'): b[data_off+s:data_off+e]
             for i, (s, e) in enumerate(entries)}
    return files, total

def open_carc(raw):
    dec = lz10(raw)
    files, total = narc(dec)
    assert total == len(dec)
    return files, len(dec)

# ---------------------------------------------------------------- dicionarios NNS
def parse_dict(b, off):
    rev, n = b[off], b[off+1]
    size, ofs_entry = u16(b, off + 2), u16(b, off + 6)
    ent = off + ofs_entry
    size_unit, ofs_name = u16(b, ent), u16(b, ent + 2)
    entries = []
    for i in range(n):
        name = b[ent+ofs_name+i*16: ent+ofs_name+i*16+16].split(b'\0')[0].decode('ascii', 'replace')
        entries.append((name, ent + 4 + size_unit * i))
    return dict(rev=rev, n=n, size=size, size_unit=size_unit, entries=entries)

# ---------------------------------------------------------------- NSBTX
DS_FMT_NAMES = {0:'none',1:'A3I5',2:'4 colors (2bpp)',3:'16 colors (4bpp)',
                4:'256 colors (8bpp)',5:'texcomp 4x4',6:'A5I3',7:'direct RGB555'}
class TexSet:
    """Block TEX0 (of a NSBTX or embedded in a NSBMD)."""
    def __init__(self, b, bo, source):
        self.source = source
        assert b[bo:bo+4] == b'TEX0'
        self.tex_size = u16(b, bo + 12) << 3
        self.tex4x4_size = u16(b, bo + 0x1c) << 3
        self.pltt_size = u16(b, bo + 0x30) << 3
        self.tex_blob = bo + u32(b, bo + 20)
        self.t4_blob = bo + u32(b, bo + 0x24)
        self.idx_blob = bo + u32(b, bo + 0x28)
        self.pltt_blob = bo + u32(b, bo + 0x38)
        self.b = b
        td = parse_dict(b, bo + 0x3c)
        pd = parse_dict(b, bo + u16(b, bo + 0x34))
        self.textures = {}
        pltt_by_name = {name: (u16(b, po), u16(b, po + 2)) for name, po in pd['entries']}
        # segmentos of palette (for report): sorts offsets
        pl_offsets = sorted(v[0] * 8 for v in pltt_by_name.values())
        for name, to in td['entries']:
            param, extra = struct.unpack_from('<II', b, to)
            w = 8 << ((param >> 20) & 7); h = 8 << ((param >> 23) & 7)
            fmt = (param >> 26) & 7
            pl_name = name + '_pl'
            pl_off, pl_flag = pltt_by_name.get(pl_name, (0, 0))
            seg_end = min([o for o in pl_offsets if o > pl_off * 8] + [self.pltt_size])
            self.textures[name] = dict(
                name=name, w=w, h=h, fmt=fmt, param=param, extra=extra,
                orig_w=extra & 0x7ff, orig_h=(extra >> 11) & 0x7ff,
                addr=(param & 0xffff) * 8, alpha0=(param >> 29) & 1,
                pltt_name=pl_name if pl_name in pltt_by_name else None,
                pltt_off=pl_off * 8, pltt_flag=pl_flag,
                pltt_segment=seg_end - pl_off * 8, source=source)
        self.palettes = pltt_by_name

    def _pal(self, base_bytes, idx):
        return rgb555(u16(self.b, self.pltt_blob + base_bytes + idx * 2))

    def decode(self, t, pltt_name=None):
        """Returns np.array (h,w,4) uint8 RGBA."""
        b, w, h, fmt = self.b, t['w'], t['h'], t['fmt']
        img = np.zeros((h, w, 4), dtype=np.uint8)
        if pltt_name is not None and pltt_name in self.palettes:
            plbase = self.palettes[pltt_name][0] * 8
        else:
            plbase = t['pltt_off']
        if fmt == 5:  # texcomp 4x4
            for by in range(h // 4):
                for bx in range(w // 4):
                    bi = by * (w // 4) + bx
                    bits = u32(b, self.t4_blob + t['addr'] + bi * 4)
                    pv = u16(b, self.idx_blob + t['addr'] // 2 + bi * 2)
                    mode, base = pv >> 14, (pv & 0x3fff) * 2  # base in colors (stride 4B)
                    need = 4 if mode in (0, 2) else 2
                    c = [self._pal(plbase, base + i) for i in range(need)] + [(0,0,0,255)] * (4 - need)
                    if mode == 0:
                        cols = [c[0], c[1], c[2], (0, 0, 0, 0)]
                    elif mode == 1:
                        cols = [c[0], c[1],
                                tuple((c[0][i] + c[1][i]) // 2 for i in range(3)) + (255,),
                                (0, 0, 0, 0)]
                    elif mode == 2:
                        cols = c
                    else:
                        cols = [c[0], c[1],
                                tuple((5*c[0][i] + 3*c[1][i]) // 8 for i in range(3)) + (255,),
                                tuple((3*c[0][i] + 5*c[1][i]) // 8 for i in range(3)) + (255,)]
                    for i in range(16):
                        img[by*4 + i//4, bx*4 + i % 4] = cols[(bits >> (2*i)) & 3]
        elif fmt in (2, 3, 4, 1, 6, 7):
            img = self._decode_indexed(t, plbase)
        elif fmt == 0:
            img[:] = (255, 255, 255, 255)
        else:
            raise ValueError(f'format DS {fmt}')
        return img


    def _pal_array(self, plbase, n):
        # segmento of palette may be smaller that 2^bpp (indices absent
        # never are acessados); complete with preto without read outside of the file
        avail = max(0, (len(self.b) - (self.pltt_blob + plbase)) // 2)
        pal = np.zeros((n, 4), dtype=np.uint8)
        pal[:, 3] = 255
        for i in range(min(n, avail)):
            pal[i] = self._pal(plbase, i)
        return pal

    def _decode_indexed(self, t, plbase):
        """Formats indexados/direct vetorizados (same result of the loop)."""
        b, w, h, fmt = self.b, t['w'], t['h'], t['fmt']
        n = w * h
        if fmt == 7:  # direct RGB555
            v = np.frombuffer(b, dtype='<u2', count=n,
                              offset=self.tex_blob + t['addr']).astype(np.uint16)
            img = np.empty((n, 4), dtype=np.uint8)
            for ch, shift in ((0, 0), (1, 5), (2, 10)):
                c = ((v >> shift) & 31).astype(np.uint8)
                img[:, ch] = (c << 3) | (c >> 2)
            img[:, 3] = np.where(v & 0x8000, 255, 0).astype(np.uint8)
            return img.reshape(h, w, 4)
        raw = np.frombuffer(b, dtype=np.uint8, count=n if fmt in (1, 6) else
                            n * {2: 2, 3: 4, 4: 8}[fmt] // 8,
                            offset=self.tex_blob + t['addr'])
        if fmt in (1, 6):  # A3I5 / A5I3
            if fmt == 1:
                idx, alpha = raw & 31, (raw >> 5).astype(np.uint16) * 255 // 7
                pal = self._pal_array(plbase, 32)
            else:
                idx, alpha = raw & 7, (raw >> 3).astype(np.uint16) * 255 // 31
                pal = self._pal_array(plbase, 8)
            img = pal[idx].copy()
            img[:, 3] = alpha.astype(np.uint8)
            return img.reshape(h, w, 4)
        bpp = {2: 2, 3: 4, 4: 8}[fmt]
        if bpp == 8:
            idx = raw
        elif bpp == 4:
            idx = np.empty(n, dtype=np.uint8)
            idx[0::2] = raw & 15; idx[1::2] = raw >> 4
        else:
            idx = np.empty(n, dtype=np.uint8)
            for k in range(4):
                idx[k::4] = (raw >> (2 * k)) & 3
        img = self._pal_array(plbase, 1 << bpp)[idx].copy()
        if t['alpha0']:
            img[idx == 0] = (0, 0, 0, 0)
        return img.reshape(h, w, 4)

# ---------------------------------------------------------------- display list GX
GX_PARAMS = {0x00:0,0x10:1,0x11:0,0x12:1,0x13:1,0x14:1,0x15:0,0x16:16,0x17:12,
             0x18:16,0x19:12,0x1a:9,0x1b:3,0x1c:3,0x20:1,0x21:1,0x22:1,0x23:2,
             0x24:1,0x25:1,0x26:1,0x27:1,0x28:1,0x29:1,0x2a:1,0x2b:1,0x30:1,
             0x31:1,0x32:1,0x33:1,0x34:32,0x40:1,0x41:0,0x50:1,0x60:1,0x70:3,
             0x71:2,0x72:1}
def parse_dl(b, off, size):
    """Returns (primitives, counters). Vertex: (pos_raw, tex_raw, cor555,
    normal10, slot) -- slot = matrix current of the DL (MTX_RESTORE 0x14; -1 =
    matrix of the draw SBC). Phase 6: without the slot, the driver P_* (skinning rigid
    by in the via MTX_RESTORE) exit flat in the pose of rest.
    pos_raw in units raw fx12 (before of the posScale). VTX_DIFF sum the value
    raw of 10 bits (validated: bounds batem exact with the mBox of the models)."""
    prims, cmds = [], Counter()
    pos, tex, col, nrm = [0, 0, 0], (0, 0), 0x7fff, (0, 0, 0)
    slot = -1
    # phase 7: order COLOR x NORMAL by vertex (GX): bit0 COLOR
    # after of the NORMAL, bit1 none COLOR (seed diffuse)
    seen_color = seen_normal = color_after_normal = False
    cur, p, end = None, off, off + size
    nverts = 0
    while p < end:
        word = u32(b, p); p += 4
        for ci in range(4):
            cmd = (word >> (8 * ci)) & 0xff
            if cmd not in GX_PARAMS:
                raise ValueError(f'command GX unknown {cmd:#x} in {p:#x}')
            cmds[cmd] += 1
            params = [u32(b, p + 4*i) for i in range(GX_PARAMS[cmd])]
            p += 4 * GX_PARAMS[cmd]
            if cmd == 0x40:
                cur = (params[0] & 3, [])
            elif cmd == 0x41:
                if cur is not None: prims.append(cur); cur = None
            elif cmd == 0x14:  # MTX_RESTORE: slot of the stack of matrices
                slot = params[0] & 31
            elif cmd == 0x15:  # MTX_IDENTITY
                slot = -2
            elif cmd == 0x22:
                tex = (s16v(params[0] & 0xffff), s16v(params[0] >> 16))
            elif cmd == 0x20:
                col = params[0] & 0x7fff
                seen_color = True
                if seen_normal: color_after_normal = True
            elif cmd == 0x21:
                seen_normal = True
                color_after_normal = False
                v = params[0]
                nrm = (sign10(v & 0x3ff), sign10((v >> 10) & 0x3ff), sign10((v >> 20) & 0x3ff))
            elif cmd in (0x23, 0x24, 0x25, 0x26, 0x27, 0x28):
                if cmd == 0x23:
                    pos = [s16v(params[0] & 0xffff), s16v(params[0] >> 16), s16v(params[1] & 0xffff)]
                elif cmd == 0x24:
                    v = params[0]
                    pos = [sign10(v & 0x3ff) << 6, sign10((v >> 10) & 0x3ff) << 6,
                           sign10((v >> 20) & 0x3ff) << 6]
                elif cmd == 0x25:
                    pos[0], pos[1] = s16v(params[0] & 0xffff), s16v(params[0] >> 16)
                elif cmd == 0x26:
                    pos[0], pos[2] = s16v(params[0] & 0xffff), s16v(params[0] >> 16)
                elif cmd == 0x27:
                    pos[1], pos[2] = s16v(params[0] & 0xffff), s16v(params[0] >> 16)
                else:  # VTX_DIFF
                    v = params[0]
                    pos = [pos[0] + sign10(v & 0x3ff), pos[1] + sign10((v >> 10) & 0x3ff),
                           pos[2] + sign10((v >> 20) & 0x3ff)]
                nverts += 1
                if cur is not None:
                    vflags = (1 if color_after_normal else 0) | \
                        (0 if seen_color else 2)
                    cur[1].append((tuple(pos), tex, col, nrm, slot, vflags))
    if cur is not None: prims.append(cur)
    tri = quad = 0
    for typ, vs in prims:
        n = len(vs)
        if typ == 0: tri += n // 3
        elif typ == 1: quad += n // 4
        elif typ == 2: tri += max(0, n - 2)
        else: quad += max(0, (n - 2) // 2)
    return prims, dict(cmds=cmds, verts=nverts, tri=tri, quad=quad, consumed=p - off)

def triangulate(prims):
    """Primitives GX -> list of triangles (tuplas of 3 vertices)."""
    tris = []
    for typ, vs in prims:
        if typ == 0:
            for i in range(0, len(vs) - 2, 3): tris.append((vs[i], vs[i+1], vs[i+2]))
        elif typ == 1:
            for i in range(0, len(vs) - 3, 4):
                tris.append((vs[i], vs[i+1], vs[i+2])); tris.append((vs[i], vs[i+2], vs[i+3]))
        elif typ == 2:
            for i in range(len(vs) - 2):
                t = (vs[i], vs[i+1], vs[i+2]) if i % 2 == 0 else (vs[i+1], vs[i], vs[i+2])
                tris.append(t)
        else:  # quad strip: pairs (v0,v1),(v2,v3)...
            for i in range(0, len(vs) - 3, 2):
                a, bb, c, d = vs[i], vs[i+1], vs[i+2], vs[i+3]
                tris.append((a, bb, d)); tris.append((a, d, c))
    return tris

# ---------------------------------------------------------------- matrices
def mat_identity(): return np.eye(4)
def mat_translate(t):
    m = np.eye(4); m[:3, 3] = t; return m
def mat_scale(s):
    m = np.eye(4); m[0,0], m[1,1], m[2,2] = s; return m

# gRotPivotIndices of the NitroSystem (decompilation mkds-main,
# libs/NitroSystem/g3d/src/animation_object_calc.c getMdlRot_): for each
# pivot (element fixed of the rotation 3x3, index 0..8), where go first/second
# and your negacoes. Phase 6: a table previous was rebuilt and was
# ERRADA -- a rotation of the nodes of the driver P_* come out non-orthonormal (lines
# with two +-1) and the character stayed lying flat/flat. Tracks/karts has
# 1 in the identity, therefore the error not appeared in them.
PIVOT_IDX = [
    (4, 5, 7, 8), (3, 5, 6, 8), (3, 4, 6, 7),
    (1, 2, 7, 8), (0, 2, 6, 8), (0, 1, 6, 7),
    (1, 2, 4, 5), (0, 2, 3, 5), (0, 1, 3, 4),
]

def node_srt(b, node_off):
    """Decodes NNSG3dResNodeData -> (trans, rot3x3, scale) in float."""
    flag = u16(b, node_off)
    p = node_off + 4
    trans = (0.0, 0.0, 0.0); rot = np.eye(3); scale = (1.0, 1.0, 1.0)
    if not flag & 1:
        trans = tuple(s32(b, p + 4*i) / 4096 for i in range(3)); p += 12
    if not flag & 2:
        if flag & 8:
            pivot = (flag >> 4) & 0xf
            first, second = s16(b, p) / 4096, s16(b, p + 2) / 4096; p += 4
            rot = np.zeros((3, 3))
            flat = rot.reshape(-1)
            flat[pivot] = -1.0 if flag & 0x100 else 1.0
            i0, i1, i2, i3 = PIVOT_IDX[pivot]
            flat[i0] = first; flat[i1] = second
            flat[i2] = -second if flag & 0x200 else second
            flat[i3] = -first if flag & 0x400 else first
        else:
            vals = [s16(b, node_off + 2) / 4096] + [s16(b, p + 2*i) / 4096 for i in range(8)]
            rot = np.array(vals).reshape(3, 3); p += 16
    if not flag & 4:
        scale = tuple(s32(b, p + 4*i) / 4096 for i in range(3)); p += 12
    # Phase 6: matrices NNS are row-vector (lines = axes; translation in the
    # line 3 of the MtxFx43). As matrix column-vector, a rotation of the file
    # enters TRANSPOSTA. Without that the driver P_* stayed upside down for low
    # (head in y=-0,28) and the bounds not batiam with the mBox; models of
    # 1 in the identity (track/kart) not were afetados.
    return trans, rot.T.copy(), scale, flag

def tex_matrix(mat):
    """Matrix of texture Maya (float) -> (a,b,c,d,tx,ty) tal that, with s,t in
    1/16 of texel: s' = a*s + b*t + tx ; t' = c*s + d*t + ty.
    Follows texmtxCalc_* of the mkds-main (translation exits in 1/16 texel)."""
    if not mat['flag'] & 1:
        return (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    W, H = mat['orig_w'], mat['orig_h']
    scale_s, scale_t = mat.get('scale_st', (1.0, 1.0))
    sin_r, cos_r = mat.get('sincos', (0.0, 1.0))
    trans_s, trans_t = mat.get('trans_st', (0.0, 0.0))
    unit_scale = bool(mat['flag'] & 2); no_rot = bool(mat['flag'] & 4); no_trans = bool(mat['flag'] & 8)
    # elements fx12 of the matrix DS (rows[0].x, rows[1].x, rows[0].y, rows[1].y, rows[3].x, rows[3].y)
    if unit_scale: scale_s = scale_t = 1.0
    if no_rot: sin_r, cos_r = 0.0, 1.0
    if no_trans: trans_s = trans_t = 0.0
    idx = (1 if unit_scale else 0) | (2 if no_rot else 0) | (4 if no_trans else 0)
    ss, st = scale_s, scale_t
    if idx == 7:
        m00, m10, m01, m11, tx, ty = 1, 0, 0, 1, 0, 0
    elif idx == 6:  # only scale
        m00, m11, m10, m01 = ss, st, 0, 0
        tx, ty = 0.0, H * (-2*st + 2) * 16
    elif idx == 3:  # only trans
        m00, m11, m10, m01 = 1, 1, 0, 0
        tx, ty = -trans_s * W * 16, trans_t * H * 16
    elif idx == 2:  # scale+trans
        m00, m11, m10, m01 = ss, st, 0, 0
        tx = -W * ss * trans_s * 16
        ty = H * st * trans_t * 16 + H * (-2*st + 2) * 16
    elif idx == 5:  # only rot
        m00 = cos_r; m11 = cos_r
        m01 = -sin_r * H / W; m10 = sin_r * W / H
        tx = W * (-(sin_r + cos_r) + 1) * 16
        ty = H * (sin_r - cos_r + 1) * 16
    elif idx == 1:  # rot+trans
        m00 = cos_r; m11 = cos_r
        m01 = -sin_r * H / W; m10 = sin_r * W / H
        tx = W * (-(sin_r + cos_r) + 1) * 16 - trans_s * W * 16
        ty = H * (sin_r - cos_r + 1) * 16 + trans_t * H * 16
    elif idx == 4:  # scale+rot
        m00 = ss * cos_r; m11 = st * cos_r
        m01 = -st * sin_r * H / W; m10 = ss * sin_r * W / H
        tx = W * (ss - (ss*sin_r + ss*cos_r)) * 16
        ty = H * (st*sin_r - st*cos_r - st + 2) * 16
    else:  # idx 0: everything
        m00 = ss * cos_r; m11 = st * cos_r
        m01 = -st * sin_r * H / W; m10 = ss * sin_r * W / H
        tx = W * (ss - (ss*sin_r + ss*cos_r)) * 16 - W * ss * trans_s * 16
        ty = H * (st*sin_r - st*cos_r - st + 2) * 16 + H * st * trans_t * 16
    # magW/magH (orig vs size real of the texture)
    mag_w, mag_h = mat['mag_w'], mat['mag_h']
    return (m00 * mag_w, m10 * mag_w, m01 * mag_h, m11 * mag_h, tx * mag_w, ty * mag_h)

# ---------------------------------------------------------------- NSBMD
class Model:
    pass

def parse_nsbmd(b, source):
    """Returns (models, TexSet embedded or None). Each model: materials,
    shapes (DL parsed), draws of the SBC [(mat, shp, matriz4x4, visible)]."""
    assert b[:4] == b'BMD0', b[:4]
    blocks = {}
    for i in range(u16(b, 14)):
        bo = u32(b, 16 + 4*i)
        blocks[b[bo:bo+4].decode('latin1')] = bo
    embedded_tex = TexSet(b, blocks['TEX0'], source + ':TEX0') if 'TEX0' in blocks else None
    bo = blocks['MDL0']
    d = parse_dict(b, bo + 8)
    models = []
    for name, eo in d['entries']:
        mo = bo + u32(b, eo)
        m = Model(); m.name = name; m.source = source; m.file_size = len(b)
        m.size, ofs_sbc, ofs_mat, ofs_shp, ofs_evp = struct.unpack_from('<IIIII', b, mo)
        info = mo + 0x14
        m.sbc_type, m.scaling_rule, m.tex_mtx_mode = b[info], b[info+1], b[info+2]
        m.num_node, m.num_mat, m.num_shp = b[info+3], b[info+4], b[info+5]
        m.pos_scale = s32(b, info + 8) / 4096
        m.inv_pos_scale = s32(b, info + 12) / 4096
        m.hdr_verts, m.hdr_polys, m.hdr_tri, m.hdr_quad = struct.unpack_from('<HHHH', b, info + 16)
        m.box = struct.unpack_from('<hhhhhh', b, info + 24)
        m.box_pos_scale = s32(b, info + 36) / 4096
        # nodes
        nd = parse_dict(b, mo + 0x40)
        m.nodes = []
        for nname, neo in nd['entries']:
            node_off = (mo + 0x40) + u32(b, neo)
            trans, rot, scale, flag = node_srt(b, node_off)
            m.nodes.append(dict(name=nname, trans=trans, rot=rot, scale=scale, flag=flag))
        # materials
        matbase = mo + ofs_mat
        ofs_tex2mat, ofs_pltt2mat = u16(b, matbase), u16(b, matbase + 2)
        md = parse_dict(b, matbase + 4)
        m.materials = []
        for mname, meo in md['entries']:
            mato = matbase + u32(b, meo)
            diffamb, specemi, poly, polymask, texparam, texmask = struct.unpack_from('<IIIIII', b, mato + 4)
            mat = dict(name=mname, size=u16(b, mato + 2), diff_amb=diffamb, spec_emi=specemi,
                       poly_attr=poly, tex_param=texparam,
                       pltt_base=u16(b, mato + 0x1c), flag=u16(b, mato + 0x1e),
                       orig_w=u16(b, mato + 0x20), orig_h=u16(b, mato + 0x22),
                       mag_w=s32(b, mato + 0x24) / 4096, mag_h=s32(b, mato + 0x28) / 4096,
                       tex_name=None, pltt_name=None)
            p = mato + 0x2c
            if mat['flag'] & 1:
                if not mat['flag'] & 2:
                    mat['scale_st'] = (s32(b, p) / 4096, s32(b, p + 4) / 4096); p += 8
                if not mat['flag'] & 4:
                    mat['sincos'] = (s16(b, p) / 4096, s16(b, p + 2) / 4096); p += 4
                if not mat['flag'] & 8:
                    mat['trans_st'] = (s32(b, p) / 4096, s32(b, p + 4) / 4096); p += 8
            m.materials.append(mat)
        # binding texture/palette -> materials
        for dict_off, key in ((ofs_tex2mat, 'tex_name'), (ofs_pltt2mat, 'pltt_name')):
            bd = parse_dict(b, matbase + dict_off)
            for tname, teo in bd['entries']:
                off, num_idx = u16(b, teo), b[teo + 2]
                for i in range(num_idx):
                    mat_idx = b[matbase + off + i]
                    m.materials[mat_idx][key] = tname
        # shapes
        shpbase = mo + ofs_shp
        sd = parse_dict(b, shpbase)
        m.shapes = []
        for sname, seo in sd['entries']:
            so = shpbase + u32(b, seo)
            flag, ofs_dl, size_dl = struct.unpack_from('<III', b, so + 4)
            prims, stats = parse_dl(b, so + ofs_dl, size_dl)
            m.shapes.append(dict(name=sname, flag=flag, size_dl=size_dl,
                                 prims=prims, stats=stats, tris=triangulate(prims)))
        m.sbc_raw = b[mo + ofs_sbc: mo + ofs_mat] if ofs_mat > ofs_sbc else b''
        m.draws, m.sbc_cmds = run_sbc(m, b, mo + ofs_sbc)
        # counts parsed (all as shapes, 1x each)
        m.parsed_verts = sum(s['stats']['verts'] for s in m.shapes)
        m.parsed_tri = sum(s['stats']['tri'] for s in m.shapes)
        m.parsed_quad = sum(s['stats']['quad'] for s in m.shapes)
        models.append(m)
    return models, embedded_tex

def run_sbc(m, b, sbc_off):
    """Interprets the SBC: draws [(mat_idx, shp_idx, matrix, visible,
    pos_scaled, slot_map, cur_node)] and counter of commands. Matrix =
    transformacao of the in the current (without posScale; the posScale and applied in the
    geometry raw). Phase 6: slot_map = {slot: (matrix, node_id)} of the stack
    in the moment of the draw -- a DL swap of matrix by vertex (MTX_RESTORE) and
    and thus that the driver P_* does skinning rigid by in the. Also preenche
    m.parents (node_id -> parent_id of the NODEDESC) for compor a animation
    NSBCA and m.node_world (matrix of rest of each in the)."""
    draws, cmds = [], Counter()
    stack = {}          # slot -> (matrix, node_id)
    cur = mat_identity()
    cur_node = -1
    cur_mat, visible, pos_scaled = None, True, False
    m.parents = {}
    m.node_world = {}
    p = sbc_off
    for _ in range(100000):
        byte = b[p]; cmd, option = byte & 0x1f, byte & 0xe0
        cmds[cmd] += 1
        if cmd == 0:    # NOP
            p += 1
        elif cmd == 1:  # RET
            p += 1; break
        elif cmd == 2:  # NODE nodeId, visible
            visible = bool(b[p + 2] & 1); p += 3
        elif cmd == 3:  # MTX stackId
            cur, cur_node = stack.get(b[p + 1], (mat_identity(), -1))
            cur = cur.copy(); p += 2
        elif cmd == 4:  # MAT matId
            cur_mat = b[p + 1]; p += 2
        elif cmd == 5:  # SHP shpId
            draws.append((cur_mat, b[p + 1], cur.copy(), visible,
                          pos_scaled, dict(stack), cur_node)); p += 2
        elif cmd == 6:  # NODEDESC nodeId, parentId, flags [,store][,restore]
            node_id = b[p + 1]
            length = 4
            store = restore = None
            if option & 0x20: store = b[p + 4]; length += 1
            if option & 0x40:
                restore = b[p + 4 + (1 if option & 0x20 else 0)]; length += 1
            if restore is not None:
                cur = stack.get(restore, (mat_identity(), -1))[0].copy()
            m.parents[node_id] = b[p + 2]
            node = m.nodes[node_id]
            joint = mat_translate(node['trans'])
            r = np.eye(4); r[:3, :3] = node['rot']
            joint = joint @ r @ mat_scale(node['scale'])
            cur = cur @ joint
            cur_node = node_id
            m.node_world[node_id] = cur.copy()
            if store is not None:
                stack[store] = (cur.copy(), node_id)
            p += length
        elif cmd == 11:  # POSSCALE (option 0=up, 0x20=down)
            pos_scaled = (option == 0); p += 1
        elif cmd in (7, 8):  # BB / BBY: nodeId [,mtxId according to option]
            length = 2
            if option & 0x20: length += 1
            if option & 0x40: length += 1
            draws.append(('BB', b[p + 1], cur.copy(), visible, pos_scaled,
                          dict(stack), b[p + 1]))
            p += length
        elif cmd == 9:   # NODEMIX: mtxId, in a, (nodeId, weight)...
            # Not occurs in none NSBMD of the ROM European (checked phase 6:
            # 0 ocorrencias); blend weighted of the matrices of the stack as
            # approximation documented, node=-1 (without owner for animation).
            dest, num = b[p + 1], b[p + 2]
            acc = np.zeros((4, 4)); wsum = 0
            for i in range(num):
                src, w = b[p + 3 + 2 * i], b[p + 4 + 2 * i]
                if src in stack:
                    acc += stack[src][0] * w; wsum += w
            if wsum:
                stack[dest] = (acc / wsum, -1)
            p += 3 + num * 2
        elif cmd == 10:  # CALLDL: addr u32 + size u32
            p += 9
        elif cmd in (12, 13):  # ENVMAP / PRJMAP: matId, shpId
            draws.append((b[p + 1], b[p + 2], cur.copy(), visible,
                          pos_scaled, dict(stack), cur_node)); p += 3
        else:
            raise ValueError(f'SBC command {cmd} unknown in {p:#x}')
    return draws, cmds

def model_triangles(m):
    """Triangles in space of model: [(mat_idx, [(pos,uv_raw,color,nrm,node)
    x3])]. pos already with posScale and matrix of the in the (by vertex, via slot of the
    DL -- phase 6); uv_raw in 1/16 texel (before of the matrix of texture of the
    material); node = in the owner of the vertex (-1 = without in the/identity)."""
    out = []
    drop = getattr(m, 'drop_materials', None) or ()
    for mat_idx, shp_idx, matrix, visible, pos_scaled, slot_map, cur_node in m.draws:
        if mat_idx == 'BB' or not visible:
            continue
        if m.materials[mat_idx]['name'] in drop:
            continue
        shp = m.shapes[shp_idx]
        scale = m.pos_scale if pos_scaled else 1.0
        # note: models without POSSCALE in the SBC but posScale!=1 (MapObj) - the
        # runtime applies posScale via Draw1Mat1Shp; tratamos posScale always
        # as scale of the geometry raw when the SBC not alterna:
        if not any(d[4] for d in m.draws):
            scale = m.pos_scale
        for tri in shp['tris']:
            verts = []
            for pos_raw, tex_raw, col, nrm, slot, vflags in tri:
                if slot >= 0 and slot in slot_map:
                    vmat, node_id = slot_map[slot]
                elif slot == -2:
                    vmat, node_id = mat_identity(), -1
                else:
                    vmat, node_id = matrix, cur_node
                v = np.array([pos_raw[0] / 4096 * scale, pos_raw[1] / 4096 * scale,
                              pos_raw[2] / 4096 * scale, 1.0])
                w = vmat @ v
                vo = getattr(m, 'vertex_offset', None)
                if vo is not None:
                    w = w + np.array([vo[0], vo[1], vo[2], 0.0])
                n = np.array([nrm[0] / 512, nrm[1] / 512, nrm[2] / 512])
                if np.linalg.norm(n) > 0:
                    n = vmat[:3, :3] @ n
                    ln = np.linalg.norm(n)
                    if ln > 0: n = n / ln
                verts.append((tuple(w[:3]), tex_raw, col, tuple(n), node_id, vflags))
            out.append((mat_idx, verts))
    # Front 10: instances assadas of the same model (tire round x4):
    # [(matriz4x4, node_id)] -- duplica the triangles transformed and
    # marks the in the by vertex (rotation/steering in runtime via node_mats).
    bake = getattr(m, 'bake_transforms', None)
    if bake:
        inst = []
        for bmat, bnode in bake:
            for mat_idx, verts in out:
                nv = []
                for pos, tex_raw, col, nrm, _node, vflags in verts:
                    w = bmat @ np.array([pos[0], pos[1], pos[2], 1.0])
                    n = bmat[:3, :3] @ np.array(nrm)
                    ln = np.linalg.norm(n)
                    if ln > 0: n = n / ln
                    nv.append((tuple(w[:3]), tex_raw, col, tuple(n),
                               bnode, vflags))
                inst.append((mat_idx, nv))
        out = inst
    return out

def bounds_of(tris):
    pts = np.array([v[0] for _, tri in tris for v in tri])
    return pts.min(axis=0), pts.max(axis=0)

# ---------------------------------------------------------------- animations
# Phase 6 (step A): NSBCA (together), NSBTP (default of texture), NSBMA (color/
# alpha of material) and NSBTA (SRT of texture), sampled in frames whole
# in the converter and baked in the MK2M v2. Semantics checked against the decompilation
# mkds-main: libs/NitroSystem/g3d/src/animation_object_calc.c (getJntSRTAnm
# Result_, getTransData_, getRotData_/getRotDataByIdx_, GetTexSRTAnm*Val_,
# NNSi_G3dAnmCalcNsBtp/MatCol) and src/ITCM/kart_ground_contact.c
# (SendJointSRTMaya/GetJointScaleMaya). Matrices NNS are row-vector; here
# everything becomes column-vector (rotation transposed, as in node_srt).

def nitro_blocks(b):
    """Blocks of a file Nitro (NSBMD/NSBCA/...): [(magic, offset, size)]."""
    if len(b) < 16:
        return []
    n = u16(b, 14)
    out = []
    for i in range(n):
        bo = u32(b, 16 + 4 * i)
        if bo + 8 <= len(b):
            out.append((b[bo:bo + 4].decode('latin1'), bo, u32(b, bo + 4)))
    return out

def _anim_dict(b, bo):
    """Dict of animation in the block bo: [(name, offset_abs_da_struct)]."""
    d = parse_dict(b, bo + 8)
    return [(name, bo + u32(b, eo)) for name, eo in d['entries']]

def _sample_desc(b, base, info, off, frame, is_s16):
    """getTransData_/getScaleData_ (frame whole): desc = (info, offset).
    info: bits 31-30 = step (0=1, 2=2, 3=4 frames/sample with interpolation
    linear between samples vizinhas), bit 29 = values s16 (otherwise s32),
    bits 28-16 = last frame valid (lastStep)."""
    def val(i):
        return s16(b, base + off + 2 * i) if is_s16 else s32(b, base + off + 4 * i)
    step_bits = (info >> 30) & 3
    if not step_bits:
        return val(frame)
    last = (info >> 16) & 0x1fff
    if step_bits == 1:      # 0x40000000 = samples a each 2 frames
        if frame & 1:
            if frame > last:
                return val((last >> 1) + 1)
            i = frame >> 1
            return (val(i) + val(i + 1)) >> 1
        return val(frame >> 1)
    # samples a each 4 frames
    if frame & 3:
        if frame > last:
            return val((frame & 3) + (last >> 2))
        if frame & 1:
            if frame & 2:
                a, bb = (frame >> 2) + 1, frame >> 2
            else:
                a, bb = frame >> 2, (frame >> 2) + 1
            return (val(a) * 3 + val(bb)) >> 2
        i = frame >> 2
        return (val(i) + val(i + 1)) >> 1
    return val(frame >> 2)

def _rot_by_idx(b, rot3_off, rot5_off, info):
    """getRotDataByIdx_: index -> rotation 3x3 column-vector (float)."""
    if info & 0x8000:       # rot3: pivot + 2 values
        o = rot3_off + (info & 0x7fff) * 6
        header, vx, vy = s16(b, o), s16(b, o + 2), s16(b, o + 4)
        axis = header & 0xf
        flat = [0.0] * 9
        flat[axis] = -4096 if header & 0x10 else 4096
        i0, i1, i2, i3 = PIVOT_IDX[axis]
        flat[i0] = vx; flat[i1] = vy
        flat[i2] = -vy if header & 0x20 else vy
        flat[i3] = -vx if header & 0x40 else vx
        return np.array(flat, dtype=float).reshape(3, 3).T / 4096
    # rot5: elements 0..4 packaged (>>3) + element 5 nodes bits low;
    # line 2 = cross(linha0, linha1) (convention row-vector of the file)
    o = rot5_off + (info & 0x7fff) * 10
    packed = [s16(b, o + 2 * i) for i in range(5)]
    elem = [0] * 6
    elem[4] = packed[4] >> 3
    extra = packed[4] & 7
    for i in range(4):
        elem[i] = packed[i] >> 3
        extra = (extra << 3) | (packed[i] & 7)
    elem[5] = (extra << 19) >> 19 if extra < 4096 else extra - 8192
    rows = np.array([elem[0:3], elem[3:6]], dtype=float) / 4096
    row2 = np.cross(rows[0], rows[1])
    return np.vstack([rows, row2]).T

def _rot_desc(b, base, rot3_off, rot5_off, info, off, frame):
    """getRotData_ (frame whole) with interpolation between samples."""
    def val(i):
        return _rot_by_idx(b, rot3_off, rot5_off, u16(b, base + off + 2 * i))
    step_bits = (info >> 30) & 3
    if not step_bits:
        return val(frame)
    last = (info >> 16) & 0x1fff
    if step_bits == 1:
        if frame & 1:
            if frame > last:
                return val((last >> 1) + 1)
            i = frame >> 1
            return _rot_blend(val(i), val(i + 1), 0.5)
        return val(frame >> 1)
    if frame & 3:
        if frame > last:
            return val((frame & 3) + (last >> 2))
        if frame & 1:
            if frame & 2:
                return _rot_blend(val((frame >> 2) + 1), val(frame >> 2), 0.25)
            return _rot_blend(val(frame >> 2), val((frame >> 2) + 1), 0.25)
        i = frame >> 2
        return _rot_blend(val(i), val(i + 1), 0.5)
    return val(frame >> 2)

def _rot_blend(a, b, t):
    """Interpolation of the getRotData_: sum weighted + normalizes lines
    (here columns, since already transposed) + terceira via cross."""
    m = a * (1 - t) + b * t
    for c in range(2):
        n = np.linalg.norm(m[:, c])
        if n > 0:
            m[:, c] /= n
    m[:, 2] = np.cross(m[:, 0], m[:, 1])
    return m

def parse_nsbca(b):
    """NSBCA -> {name: dict(frames, nodes, flag, base, tag_offs, rot3, rot5)}."""
    out = {}
    for magic, bo, _sz in nitro_blocks(b):
        if magic != 'JNT0':
            continue
        for name, o in _anim_dict(b, bo):
            frames, nodes = u16(b, o + 4), u16(b, o + 6)
            out[name] = dict(frames=frames, nodes=nodes, flag=u32(b, o + 8),
                             base=o, rot3=o + u32(b, o + 12),
                             rot5=o + u32(b, o + 16),
                             tag_offs=[u16(b, o + 20 + 2 * i)
                                       for i in range(nodes)], raw=b)
    return out

def nsbca_node_srt(anim, model, node_id, frame):
    """SRT local of a in the in a frame whole -> (trans, rot3x3, scale, inv_scale)
    or None if NO_SRT. Flags of the tag (getJntSRTAnmResult_): bit0 NO_SRT;
    trans bits1-2 (2=no move, 4=model's), const by axis bits3-5;
    rot bits6-7 (0x40 without rot, 0x80 of the model), const bit8;
    scale bits9-10 (0x200 without scale, 0x400 of the model), const bits11-13."""
    b, base = anim['raw'], anim['base']
    if node_id >= anim['nodes']:
        return None
    frame = max(0, min(frame, anim['frames'] - 1))
    tag = base + anim['tag_offs'][node_id]
    flags = u32(b, tag)
    node = model.nodes[node_id]
    if flags & 1:
        return None
    cur = tag + 4
    # translation
    if not flags & 6:
        trans = []
        for axis in range(3):
            if flags & (8 << axis):
                trans.append(s32(b, cur) / 4096); cur += 4
            else:
                info, off = u32(b, cur), u32(b, cur + 4); cur += 8
                trans.append(_sample_desc(b, base, info, off, frame,
                                          bool(info & 0x20000000)) / 4096)
        trans = tuple(trans)
    elif flags & 2:
        trans = None
    else:
        trans = node['trans']
    # rotation
    if not flags & 0xc0:
        if flags & 0x100:
            rot = _rot_by_idx(b, anim['rot3'], anim['rot5'], u32(b, cur) & 0xffff)
            cur += 4
        else:
            info, off = u32(b, cur), u32(b, cur + 4); cur += 8
            rot = _rot_desc(b, base, anim['rot3'], anim['rot5'], info, off, frame)
    elif flags & 0x40:
        rot = None
    else:
        rot = node['rot']
    # scale (+ inverse for compensacao Maya of the child)
    if not flags & 0x600:
        scale, inv = [], []
        for axis in range(3):
            o = cur + 8 * axis
            if flags & (0x800 << axis):
                scale.append(s32(b, o) / 4096); inv.append(s32(b, o + 4) / 4096)
            else:
                info, off = u32(b, o), u32(b, o + 4)
                # desc of scale: pair (scale, inv) by sample; the offset
                # aponta for a series of scales and inv comes soon after each a?
                # In practice getScaleData_ reads 2 values by sample of a
                # array of pairs; modelado here as series entrelacadas.
                scale.append(_scale_desc(b, base, info, off, frame, 0) / 4096)
                inv.append(_scale_desc(b, base, info, off, frame, 1) / 4096)
        scale, inv = tuple(scale), tuple(inv)
    elif flags & 0x200:
        scale = inv = None
    else:
        scale = node['scale']
        inv = tuple(1.0 / s if s else 1.0 for s in scale)
    return trans, rot, scale, inv

def _scale_desc(b, base, info, off, frame, which):
    """getScaleData_: samples are pairs (scale, invScale) s32 (or s16 if
    bit29); interpolates each componente as _sample_desc."""
    is_s16 = bool(info & 0x20000000)
    stride = 4 if is_s16 else 8
    def val(i):
        o = base + off + i * stride + which * (2 if is_s16 else 4)
        return s16(b, o) if is_s16 else s32(b, o)
    step_bits = (info >> 30) & 3
    if not step_bits:
        return val(frame)
    last = (info >> 16) & 0x1fff
    if step_bits == 1:
        if frame & 1:
            if frame > last:
                return val((last >> 1) + 1)
            i = frame >> 1
            return (val(i) + val(i + 1)) >> 1
        return val(frame >> 1)
    if frame & 3:
        if frame > last:
            return val((frame & 3) + (last >> 2))
        if frame & 1:
            if frame & 2:
                a, bb = (frame >> 2) + 1, frame >> 2
            else:
                a, bb = frame >> 2, (frame >> 2) + 1
            return (val(a) * 3 + val(bb)) >> 2
        i = frame >> 2
        return (val(i) + val(i + 1)) >> 1
    return val(frame >> 2)

def nsbca_world(anim, model, frame):
    """Matrices world 4x4 by in the in a frame, compondo a hierarquia of the SBC
    (model.parents) and a rule of scale of the model: Maya (1) compensa a
    scale of the parent with a inverse (SendJointSRTMaya: T * invScalePai * R * S);
    Basic (0): T * R * S. NO_SRT = identity local."""
    n = len(model.nodes)
    srts = [nsbca_node_srt(anim, model, i, frame) for i in range(n)]
    world = [None] * n
    def compose(i, seen):
        if world[i] is not None:
            return world[i]
        if i in seen:      # ciclo defensivo
            return mat_identity()
        seen.add(i)
        parent = model.parents.get(i, i)
        pw = compose(parent, seen) if parent != i else mat_identity()
        srt = srts[i]
        if srt is None:
            local = mat_identity()
        else:
            trans, rot, scale, _inv = srt
            local = mat_translate(trans) if trans is not None else mat_identity()
            if model.scaling_rule == 1 and parent != i and srts[parent] is not None:
                pinv = srts[parent][3]
                if pinv is not None:
                    local = local @ mat_scale(pinv)
            if rot is not None:
                r = np.eye(4); r[:3, :3] = rot
                local = local @ r
            if scale is not None:
                local = local @ mat_scale(scale)
        world[i] = pw @ local
        return world[i]
    return [compose(i, set()) for i in range(n)]

def parse_nsbtp(b):
    """NSBTP -> {name: dict(frames, tex_names, pltt_names, mats)} where
    mats[material] = [(frame, id_tex, id_pltt), ...] (FV sorted)."""
    out = {}
    for magic, bo, _sz in nitro_blocks(b):
        if magic != 'PAT0':
            continue
        for name, o in _anim_dict(b, bo):
            frames, ntex, npltt = u16(b, o + 4), b[o + 6], b[o + 7]
            ofs_tex, ofs_pltt = u16(b, o + 8), u16(b, o + 10)
            tex = [b[o + ofs_tex + 16 * i:o + ofs_tex + 16 * i + 16]
                   .split(b'\0')[0].decode('latin1') for i in range(ntex)]
            pltt = [b[o + ofs_pltt + 16 * i:o + ofs_pltt + 16 * i + 16]
                    .split(b'\0')[0].decode('latin1') for i in range(npltt)]
            d = parse_dict(b, o + 12)
            mats = {}
            for mat_name, eo in d['entries']:
                num_fv = u16(b, eo)
                fv_off = o + u16(b, eo + 6)
                mats[mat_name] = [(u16(b, fv_off + 4 * i), b[fv_off + 4 * i + 2],
                                   b[fv_off + 4 * i + 3]) for i in range(num_fv)]
            out[name] = dict(frames=frames, tex_names=tex, pltt_names=pltt,
                             mats=mats)
    return out

def nsbtp_at(pat, mat_name, frame):
    """(nome_tex, nome_pltt|None) of the material in the frame (last FV <= frame)."""
    fvs = pat['mats'].get(mat_name)
    if not fvs:
        return None
    cur = fvs[0]
    for fv in fvs:
        if fv[0] <= frame:
            cur = fv
        else:
            break
    tex = pat['tex_names'][cur[1]] if cur[1] < len(pat['tex_names']) else None
    pltt = None
    if cur[2] != 0xff and cur[2] < len(pat['pltt_names']):
        pltt = pat['pltt_names'][cur[2]]
    return tex, pltt

def parse_nsbma(b):
    """NSBMA -> {name: dict(frames, flag, mats)}; mats[material] =
    dict(diffuse=(info,off), ambient=..., specular=..., emission=...,
    alpha=(info,off), base) for amostrar with nsbma_at."""
    out = {}
    for magic, bo, _sz in nitro_blocks(b):
        if magic != 'MAT0':
            continue
        for name, o in _anim_dict(b, bo):
            frames, flag = u16(b, o + 4), u16(b, o + 6)
            d = parse_dict(b, o + 8)
            mats = {}
            for mat_name, eo in d['entries']:
                # 5 x info u32: diffuse, ambient, specular, emission,
                # polygon alpha (ResDictMatCAnmData; offset/lastStep/
                # constant embedded in the info, see GetMatColAnmValue_)
                infos = [u32(b, eo + 4 * i) for i in range(5)]
                mats[mat_name] = dict(base=o, raw=b, diffuse=infos[0],
                                      ambient=infos[1], specular=infos[2],
                                      emission=infos[3], alpha=infos[4])
            out[name] = dict(frames=frames, flag=flag, mats=mats)
    return out

def _matcol_desc(raw, base, info, frame, alpha=False):
    """GetMatColAnmValue_/GetMatColAnmuAlphaValue_: bit29 = constant
    (value = info & 0xffff); otherwise offset = info & 0xffff, lastStep =
    bits 28-16, step bits31-30 (0x40000000=2, otherwise 4). Color interpolates
    by channel (mascaras 0x7c1f/0x03e0); alpha and series u8."""
    if info & 0x20000000:
        return info & 0xffff
    off = info & 0xffff
    def val(i):
        return raw[base + off + i] if alpha else u16(raw, base + off + 2 * i)
    def blend(a, bb, wa):
        if alpha:
            return (a * wa + bb * (4 - wa)) >> 2
        return (((a & 0x7c1f) * wa + (bb & 0x7c1f) * (4 - wa)) >> 2 & 0x7c1f |
                ((a & 0x03e0) * wa + (bb & 0x03e0) * (4 - wa)) >> 2 & 0x03e0)
    step = (info >> 30) & 3
    if not step:
        return val(frame)
    last = (info >> 16) & 0x1fff
    if step == 1:
        if frame & 1:
            if frame > last:
                return val((last >> 1) + 1)
            i = frame >> 1
            return blend(val(i), val(i + 1), 2)
        return val(frame >> 1)
    if frame & 3:
        if frame > last:
            return val((frame & 3) + (last >> 2))
        if frame & 1:
            if frame & 2:
                a, bb = (frame >> 2) + 1, frame >> 2
            else:
                a, bb = frame >> 2, (frame >> 2) + 1
            return blend(val(a), val(bb), 3)
        i = frame >> 2
        return blend(val(i), val(i + 1), 2)
    return val(frame >> 2)

def nsbma_at(mat_anim, mat_name, frame):
    """(diffuse, ambient, specular, emission, alpha) raw in the frame."""
    m = mat_anim['mats'].get(mat_name)
    if m is None:
        return None
    frame = max(0, min(frame, mat_anim['frames'] - 1))
    vals = [_matcol_desc(m['raw'], m['base'], m[k], frame)
            for k in ('diffuse', 'ambient', 'specular', 'emission')]
    vals.append(_matcol_desc(m['raw'], m['base'], m['alpha'], frame, alpha=True))
    return tuple(vals)

def parse_nsbta(b):
    """NSBTA -> {name: dict(frames, flag, mode, mats)}; mats[material] =
    list of 5 pairs (info, data): scaleS, scaleT, rot(sin,cos), transS,
    transT (ResDictTexSRTAnmData)."""
    out = {}
    for magic, bo, _sz in nitro_blocks(b):
        if magic != 'SRT0':
            continue
        for name, o in _anim_dict(b, bo):
            frames, flag, mode = u16(b, o + 4), b[o + 6], b[o + 7]
            d = parse_dict(b, o + 8)
            mats = {}
            for mat_name, eo in d['entries']:
                mats[mat_name] = dict(base=o, raw=b, pairs=[
                    (u32(b, eo + 8 * i), u32(b, eo + 8 * i + 4))
                    for i in range(5)])
            out[name] = dict(frames=frames, flag=flag, mode=mode, mats=mats)
    return out

def _srt_desc(raw, base, pair, frame, sincos=False):
    """GetTexSRTAnmVectorVal_/SinCosVal_ (frame whole). info: bit29 =
    constant (value in data), bit28 = s16 (otherwise s32), bits31-30 step
    (2=2, 3=4), bits15-0 lastStep. SinCos: pairs s16 (sin, cos)."""
    info, data = pair
    if info & 0x20000000:
        return data if not sincos else (s16v(data & 0xffff),
                                        s16v((data >> 16) & 0xffff))
    is_s16 = bool(info & 0x10000000)
    def val(i):
        if sincos:
            o = base + data + 4 * i
            return (s16(raw, o), s16(raw, o + 2))
        if is_s16:
            return s16(raw, base + data + 2 * i)
        return s32(raw, base + data + 4 * i)
    step = (info >> 30) & 3
    if not step:
        return val(frame)
    last = info & 0xffff
    def blend(a, bb, wa):
        if sincos:
            return tuple((a[i] * wa + bb[i] * (4 - wa)) >> 2 for i in range(2))
        return (a * wa + bb * (4 - wa)) >> 2
    if step == 1:
        if frame & 1:
            if frame > last:
                return val((last >> 1) + 1)
            i = frame >> 1
            return blend(val(i), val(i + 1), 2)
        return val(frame >> 1)
    if frame & 3:
        if frame > last:
            return val((frame & 3) + (last >> 2))
        if frame & 1:
            if frame & 2:
                return blend(val((frame >> 2) + 1), val(frame >> 2), 3)
            return blend(val(frame >> 2), val((frame >> 2) + 1), 3)
        i = frame >> 2
        return blend(val(i), val(i + 1), 2)
    return val(frame >> 2)

def nsbta_at(srt_anim, mat_name, frame):
    """(scale_s, scale_t, sin, cos, trans_s, trans_t) float in the frame."""
    m = srt_anim['mats'].get(mat_name)
    if m is None:
        return None
    frame = max(0, min(frame, srt_anim['frames'] - 1))
    raw, base, pairs = m['raw'], m['base'], m['pairs']
    ss = _srt_desc(raw, base, pairs[0], frame) / 4096
    st = _srt_desc(raw, base, pairs[1], frame) / 4096
    sin_r, cos_r = _srt_desc(raw, base, pairs[2], frame, sincos=True)
    ts = _srt_desc(raw, base, pairs[3], frame) / 4096
    tt = _srt_desc(raw, base, pairs[4], frame) / 4096
    return ss, st, sin_r / 4096, cos_r / 4096, ts, tt


# ---------------------------------------------------------------- quantization
def quantize_rgba(img, max_colors=256):
    """img (h,w,4) uint8 -> (indices (h,w) uint8, palette list RGBA, stats).
    Exact if colors unique <= max_colors; otherwise median-cut weighted.
    Only alpha==0 becomes input 0 with RGB=0 if existir (front 20:
    alpha semi of A3I5/A5I3 -- water/washes/sets -- was cut in
    <128 and a texture sumia; the alpha semi goes in the CLUT and the runtime
    classifies a texture as blend, see scene.c)."""
    h, w = img.shape[:2]
    flat = img.reshape(-1, 4).copy()
    transparent = flat[:, 3] == 0
    has_transp = bool(transparent.any())
    if has_transp:
        flat[transparent] = (0, 0, 0, 0)
    colors, inverse, counts = np.unique(flat, axis=0, return_inverse=True, return_counts=True)
    inverse = inverse.reshape(-1)
    stats = dict(unique_colors=int(len(colors)), has_transparent=has_transp,
                 transparent_px=int(transparent.sum()))
    limit = max_colors
    if len(colors) <= limit:
        palette = [tuple(int(x) for x in c) for c in colors]
        # transparent first
        if has_transp:
            ti = palette.index((0, 0, 0, 0))
            palette[0], palette[ti] = palette[ti], palette[0]
            remap = np.arange(len(palette)); remap[0], remap[ti] = ti, 0
            inverse = remap[inverse]
        stats.update(exact=True, palette_colors=len(palette), mae=0.0, max_err=0)
        return inverse.reshape(h, w).astype(np.uint8), palette, stats
    # median cut on colors unique weighted
    boxes = [np.arange(len(colors))]
    while len(boxes) < limit:
        # box with larger (populacao * amplitude)
        best, best_score = None, -1
        for bi, idxs in enumerate(boxes):
            if len(idxs) < 2: continue
            sub = colors[idxs].astype(int)
            amp = (sub.max(axis=0) - sub.min(axis=0))
            score = counts[idxs].sum() * amp.max()
            if score > best_score: best, best_score = bi, score
        if best is None: break
        idxs = boxes.pop(best)
        sub = colors[idxs].astype(int)
        ch = int(np.argmax(sub.max(axis=0) - sub.min(axis=0)))
        order = idxs[np.argsort(colors[idxs, ch])]
        cum = np.cumsum(counts[order]); half = cum[-1] / 2
        cut = int(np.searchsorted(cum, half)) + 1
        cut = min(max(cut, 1), len(order) - 1)
        boxes.append(order[:cut]); boxes.append(order[cut:])
    palette, color_to_pal = [], np.zeros(len(colors), dtype=int)
    for pi, idxs in enumerate(boxes):
        wts = counts[idxs].astype(float)
        avg = (colors[idxs].astype(float) * wts[:, None]).sum(axis=0) / wts.sum()
        palette.append(tuple(int(round(x)) for x in avg))
        color_to_pal[idxs] = pi
    if has_transp:
        # force input 0 transparent: acha box that contains a color transparent
        ti = int(np.where((colors == (0, 0, 0, 0)).all(axis=1))[0][0])
        pi = int(color_to_pal[ti])
        palette[pi] = (0, 0, 0, 0)
        if pi != 0:
            palette[0], palette[pi] = palette[pi], palette[0]
            color_to_pal = np.where(color_to_pal == 0, pi,
                                    np.where(color_to_pal == pi, 0, color_to_pal))
    indices = color_to_pal[inverse].reshape(h, w).astype(np.uint8)
    recon = np.array(palette, dtype=np.uint8)[indices]
    err = np.abs(recon.astype(int) - img.astype(int))
    stats.update(exact=False, palette_colors=len(palette),
                 mae=float(err.mean()), max_err=int(err.max()))
    return indices, palette, stats

def clut_ps2(palette, gs_format):
    """Palette RGBA8888 -> bytes CLUT GS (alpha 0..128). PSMT8: order CSM1."""
    entries = []
    for r, g, b, a in palette:
        entries.append((r, g, b, round(a * 128 / 255)))
    if gs_format == 0:  # PSMT8, 256 entries, swizzle CSM1
        entries += [(0, 0, 0, 0)] * (256 - len(entries))
        out = [None] * 256
        for i, e in enumerate(entries):
            j = (i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)
            out[j] = e
        entries = out
    else:  # PSMT4, 16 entries linear
        entries += [(0, 0, 0, 0)] * (16 - len(entries))
    return b''.join(struct.pack('<BBBB', *e) for e in entries)

def pack_indices(indices, gs_format):
    if gs_format == 0:
        return indices.astype(np.uint8).tobytes()
    flat = indices.reshape(-1)
    if len(flat) % 2: flat = np.append(flat, 0)
    return (flat[0::2] | (flat[1::2] << 4)).astype(np.uint8).tobytes()


# ------------------------------------------------- front 28: VRAM real
def _align28(x, n):
    return ((x + n - 1) // n) * n

def gs_texture_size(w, h, psm):
    """Footprint VRAM real of the gsKit (blocks GS of 256 B, minimum of
    page) - transcribed of the disassembly of libgskit.a. Is not bytes
    raw: PSMT8 32x32 = 8192 and a CLUT 16x16 CT32 = 8192."""
    import math as _m
    if psm == 0x00:
        bw, bh, grp = _m.ceil(w / 8), _m.ceil(h / 8), 'A'
    elif psm == 0x13:
        bw, bh, grp = _m.ceil(w / 16), _m.ceil(h / 16), 'A'
    elif psm == 0x02:
        bw, bh, grp = _m.ceil(w / 16), _m.ceil(h / 8), 'B'
    elif psm == 0x14:
        bw, bh, grp = _m.ceil(w / 32), _m.ceil(h / 16), 'B'
    else:
        raise ValueError(psm)
    if grp == 'A':
        if bw < 3:
            if bh < 2:
                return bw * bh * 256
            if bh >= 3:
                return _align28(bw, 2) * _align28(bh, 2) * 256
        elif bw < 5:
            if bh >= 3:
                return _align28(bw, 2) * _align28(bh, 2) * 256
        elif bw >= 9:
            return _align28(bw, 8) * _align28(bh, 4) * 256
        if bh < 5:
            return _align28(bw, 8) * _align28(bh, 4) * 256
        return _align28(bw, 4) * _align28(bh, 4) * 256
    if bw < 2:
        if bh < 3:
            return bw * bh * 256
    elif bw == 2:
        if bh < 5:
            return _align28(bw, 2) * _align28(bh, 2) * 256
    elif bw >= 5:
        return _align28(bw, 4) * _align28(bh, 8) * 256
    if bh >= 9:
        return _align28(bw, 4) * _align28(bh, 8) * 256
    return _align28(bw, 4) * _align28(bh, 4) * 256

def tex_footprint(w, h, gs_format):
    psm = {0: 0x13, 1: 0x14, 2: 0x00, 3: 0x02}[gs_format]
    t = gs_texture_size(w, h, psm)
    if gs_format == 0:
        t += gs_texture_size(16, 16, 0x00)
    elif gs_format == 1:
        t += gs_texture_size(8, 2, 0x00)
    return t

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
    """EPX/upscale2x-clean: 2x copying neighbor, zero colors new, edge
    defined (without blur bilinear). See upscale.py."""
    def shift(a, dy, dx, wrap):
        if wrap:
            return np.roll(a, (dy, dx), axis=(0, 1))
        pp = np.pad(a, ((1, 1), (1, 1), (0, 0)), mode='edge')
        return pp[1 + dy:1 + dy + a.shape[0], 1 + dx:1 + dx + a.shape[1]]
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

def pack_ct16(img):
    """RGBA (alpha 0/255) -> CT16 RGB555+alpha1bit + MAE RGB."""
    q = np.round(img[..., :3].astype(float) * 31 / 255).astype(np.uint16)
    rec = ((q << 3) | (q >> 2)).astype(int)
    mae = float(np.abs(rec - img[..., :3].astype(int)).mean())
    v = q[..., 0] | (q[..., 1] << 5) | (q[..., 2] << 10) | \
        np.where(img[..., 3] >= 128, 0x8000, 0).astype(np.uint16)
    return v.astype('<u2').tobytes(), mae

# ---------------------------------------------------------------- bundle -> MK2M
def build_bundle(bundle_name, model_specs, texsets, force_psmt8=False,
                 anim=None, extra_tex=(), vertex_nodes=False,
                 upscale_mode=None):
    """model_specs: [(Model, flags)] ; texsets: list of TexSet for resolver
    textures by the name (first that tiver). Returns (bytes, info dict).
    Phase 6: anim = dict(node_anims=[...], mat_anims=[...]) baked in the MK2M
    v2 (header 96B, section of animation after the blobs of texture); extra_tex
    = [(name, palette)] textures only used by animation of default (NSBTP);
    vertex_nodes = writes the in the owner of each vertex in the byte free of the
    record of vertex (in the+1; 0 = without in the). True = all the models;
    conjunto of id(Model) = only these (phase 16: MapObj with NSBCA in the
    track, without marcar course_model/skybox -- the runtime only expands a
    bbox of culling of model with vert_nodes). Driver P_*: geometry in pose
    of rest and delta by frame/in the = AnimWorld * inv(BindWorld); the
    skinning of the DS and rigid POR VERTICE (43/162 tris of the P_MR cruzam
    together), therefore is not a model by in the.
    node_anims: [{name, frames, deltas: [frame][model] 4x4}]
    mat_anims: [{name, frames, kind: 0=pattern 1=SRT 2=color, entries:
      [(modelo_ds, material, fn)]}] with fn(frame, tex_index, mat_ds) ->
      kind0: index of texture; kind1: (ss,st,sin,cos,ts,tt);
      kind2: (diffuse555, ambient555, specular555, emission555, alpha31)."""
    # resolve textures used
    tex_by_name = {}
    for ts in texsets:
        for name, t in ts.textures.items():
            tex_by_name.setdefault(name, (ts, t))
    used_tex_names, missing = [], []
    for m, _ in model_specs:
        for mat in m.materials:
            if mat['tex_name']:
                if mat['tex_name'] in tex_by_name:
                    key = (mat['tex_name'], mat['pltt_name'])
                    if key not in used_tex_names:
                        used_tex_names.append(key)
                else:
                    missing.append((m.name, mat['name'], mat['tex_name']))
    for name, pltt_name in extra_tex:
        if name in tex_by_name:
            key = (name, pltt_name)
            if key not in used_tex_names:
                used_tex_names.append(key)
        else:
            missing.append(('<anim>', name, name))
    # Front 28: format of smaller footprint VRAM real + upscale2x-clean
    # selective. CT16 (gs_format=3) when alpha binary (0/255) and
    # footprint smaller: color DS and 555 or interpolation texcomp between
    # 555, MAE measured <1/255. Alpha intermediate (A3I5/A5I3)
    # never goes for CT16. force_psmt8 = without CT32 (quantizes if
    # precise), CT16 continues permitido.
    # upscale_mode: 'small' kart/driver/item/countdown (<=128x64),
    # 'model64' boss/trophy (<=64x128; front 31: bomb_king
    # 64x128 was the single boss without upscale 2x), 'detail' track (<=2048
    # texels), None without upscale (lakitu).
    tex_wrap = {}
    for m, _f in model_specs:
        for mat in m.materials:
            if mat['tex_name']:
                wbits = ((mat['tex_param'] >> 16) & 1) | \
                    (((mat['tex_param'] >> 17) & 1) << 1)
                tex_wrap[mat['tex_name']] = \
                    tex_wrap.get(mat['tex_name'], 0) | wbits
    decoded = []
    for name, pltt_name in used_tex_names:
        ts, t = tex_by_name[name]
        img = ts.decode(t, pltt_name)
        t = dict(t)
        if pltt_name in ts.palettes:
            t['pltt_off'] = ts.palettes[pltt_name][0] * 8
            t['pltt_name'] = pltt_name
        up = ((upscale_mode == 'small' and t['w'] <= 128 and t['h'] <= 64) or
              (upscale_mode == 'model64' and t['w'] <= 64 and t['h'] <= 128) or
              (upscale_mode == 'detail' and t['w'] * t['h'] <= 2048))
        if up:
            wb = tex_wrap.get(name, 0)
            img = upscale2x_limpo(img, bool(wb & 1), bool(wb & 2))
        uniq = len(np.unique(img.reshape(-1, 4), axis=0))
        decoded.append((name, ts, t, img, uniq))
    textures = []
    for name, ts, t, img, uniq in decoded:
        hh, ww = img.shape[:2]
        alpha_bin = bool(((img[..., 3] == 0) | (img[..., 3] == 255)).all())
        cands = []
        if uniq <= 16:
            cands.append((tex_footprint(ww, hh, 1), 0, 1))
        if uniq <= 256:
            cands.append((tex_footprint(ww, hh, 0), 0, 0))
        if alpha_bin:
            cands.append((tex_footprint(ww, hh, 3), 1, 3))
        if not force_psmt8:
            cands.append((tex_footprint(ww, hh, 2), 0, 2))
        if not cands:  # alpha intermediate + >256 + force: quantizes
            cands.append((tex_footprint(ww, hh, 0), 0, 0))
        gs_format = sorted(cands)[0][2]
        if gs_format == 2:
            rgba = img.copy()
            rgba[..., 3] = np.round(rgba[..., 3].astype(float) * 128 / 255).astype(np.uint8)
            textures.append(dict(name=name, w=ww, h=hh, ds_w=t['w'],
                             ds_h=t['h'], ds_format=t['fmt'],
                                 gs_format=2, palette=[], indices=None, rgba=img,
                                 data=rgba.tobytes(), clut=b'',
                                 qstats=dict(unique_colors=int(uniq), exact=True,
                                             palette_colors=int(uniq), mae=0.0, max_err=0,
                                             has_transparent=bool((img[...,3] == 0).any()),
                                             transparent_px=int((img[...,3] == 0).sum())),
                                 ds=t, source=ts.source))
            continue
        if gs_format == 3:
            data, mae = pack_ct16(img)
            textures.append(dict(name=name, w=ww, h=hh, ds_w=t['w'],
                             ds_h=t['h'], ds_format=t['fmt'],
                                 gs_format=3, palette=[], indices=None, rgba=img,
                                 data=data, clut=b'',
                                 qstats=dict(unique_colors=int(uniq), exact=(mae == 0.0),
                                             palette_colors=int(uniq), mae=mae, max_err=4,
                                             has_transparent=bool((img[...,3] == 0).any()),
                                             transparent_px=int((img[...,3] == 0).sum())),
                                 ds=t, source=ts.source))
            continue
        indices, palette, qstats = quantize_rgba(img, 256)
        gs_format = 1 if len(palette) <= 16 else 0
        if gs_format == 1 and not qstats['exact']:
            indices, palette, qstats = quantize_rgba(img, 16)
        data = pack_indices(indices, gs_format)
        clut = clut_ps2(palette, gs_format)
        textures.append(dict(name=name, w=ww, h=hh, ds_w=t['w'],
                         ds_h=t['h'], ds_format=t['fmt'],
                             gs_format=gs_format, palette=palette, indices=indices,
                             data=data, clut=clut, qstats=qstats, ds=t, source=ts.source))
    tex_index = {(t['name'], t['ds'].get('pltt_name')): i for i, t in enumerate(textures)}
    # materials globais + geometry
    materials, models_out, batches, verts = [], [], [], []
    uv_range = [1e9, -1e9, 1e9, -1e9]
    for m, mflags in model_specs:
        tris_all = model_triangles(m)
        if not tris_all:
            continue  # model without geometry visible (ex.: only billboard)
        mat_base = len(materials)
        for mat in m.materials:
            alpha_ds = (mat['poly_attr'] >> 16) & 31
            cull_bits = (mat['poly_attr'] >> 6) & 3
            cull = {0: 3, 1: 2, 2: 1, 3: 0}[cull_bits]  # bit6=back, bit7=front
            materials.append(dict(
                name=mat['name'], model=m.name,
                tex_index=tex_index.get((mat['tex_name'], mat['pltt_name']), -1),
                tex_name=mat['tex_name'],
                alpha_ds=alpha_ds, alpha_ps2=round(alpha_ds * 128 / 31),
                cull=cull, poly_mode=(mat['poly_attr'] >> 4) & 3,
                wrap=((mat['tex_param'] >> 16) & 1) | (((mat['tex_param'] >> 17) & 1) << 1) |
                     (((mat['tex_param'] >> 18) & 1) << 2) | (((mat['tex_param'] >> 19) & 1) << 3),
                lights=mat['poly_attr'] & 15, fog=(mat['poly_attr'] >> 15) & 1,
                diffuse=rgb555(mat['diff_amb'] & 0x7fff)[:3] +
                        (255 if mat['diff_amb'] & 0x8000 else 0,),
                ambient=rgb555((mat['diff_amb'] >> 16) & 0x7fff),
                specular=mat['spec_emi'] & 0x7fff,
                emission=(mat['spec_emi'] >> 16) & 0x7fff,
                shininess=(mat['spec_emi'] >> 15) & 1,
                poly_attr=mat['poly_attr'], orig_w=mat['orig_w'], orig_h=mat['orig_h']))
        group_list = [(None, tris_all)]
        for _grp, tris in group_list:
         mn, mx = bounds_of(tris)
         extent = float((mx - mn).max()) or 1.0
         pos_scale_q = extent / 65535.0
         # agrupa triangles by material: opaque first
         by_mat = defaultdict(list)
         for mat_idx, tri in tris:
            by_mat[mat_idx].append(tri)
         order = sorted(by_mat.keys(),
                        key=lambda i: (materials[mat_base + i]['alpha_ds'] < 31, i))
         first_vertex = len(verts); first_batch = len(batches)
         has_translucent = False
         for mat_idx in order:
             mat = m.materials[mat_idx]
             gmat = materials[mat_base + mat_idx]
             tex = textures[gmat['tex_index']] if gmat['tex_index'] >= 0 else None
             a, bb, c, d, tx, ty = tex_matrix(mat)
             batch_first = len(verts)
             # subdivide triangles with span of UV large (ex.: plane of water
             # with repeat 56x in a triangle only) for fit in the s16 4.12
             expanded = []
             for tri in by_mat[mat_idx]:
                 stack = [(tri, 0)]
                 while stack:
                     tri, depth = stack.pop()
                     if tex is not None and depth < 8:
                         uvs = []
                         for pos, tex_raw, col, nrm, node_id, vflags in tri:
                             s16_ = a * tex_raw[0] + bb * tex_raw[1] + tx
                             t16_ = c * tex_raw[0] + d * tex_raw[1] + ty
                             uvs.append((s16_ / 16 / tex['ds_w'], t16_ / 16 / tex['ds_h']))
                         span = max(max(u for u, v in uvs) - min(u for u, v in uvs),
                                    max(v for u, v in uvs) - min(v for u, v in uvs))
                     else:
                         span = 0
                     if span > 12:
                         # cuts by the edge more long in UV
                         def mid(v1, v2):
                             pos = tuple((v1[0][i] + v2[0][i]) / 2 for i in range(3))
                             tex_raw = tuple((v1[1][i] + v2[1][i]) / 2 for i in range(2))
                             c1, c2 = rgb555(v1[2]), rgb555(v2[2])
                             cm = tuple((c1[i] + c2[i]) // 2 for i in range(3))
                             col = (cm[0] >> 3) | ((cm[1] >> 3) << 5) | ((cm[2] >> 3) << 10)
                             nrm = tuple((v1[3][i] + v2[3][i]) / 2 for i in range(3))
                             return (pos, tex_raw, col, nrm, v1[4], v1[5])
                         edges = [(0, 1), (1, 2), (2, 0)]
                         e = max(edges, key=lambda e: (uvs[e[0]][0]-uvs[e[1]][0])**2 +
                                                      (uvs[e[0]][1]-uvs[e[1]][1])**2)
                         i, j = e; k = 3 - i - j
                         m_ = mid(tri[i], tri[j])
                         stack.append(((tri[i], m_, tri[k]), depth + 1))
                         stack.append(((m_, tri[j], tri[k]), depth + 1))
                     else:
                         expanded.append(tri)
             for tri in expanded:
                 # UVs of the triangle first: if repeat, shifts by periods
                 # whole (2 if flip) for fit in the s16 4.12 (+-8) without break
                 # a interpolation
                 tri_uv = []
                 for pos, tex_raw, col, nrm, node_id, vflags in tri:
                     if tex is not None:
                         s16_ = a * tex_raw[0] + bb * tex_raw[1] + tx
                         t16_ = c * tex_raw[0] + d * tex_raw[1] + ty
                         # frente 42: UV normalizes by the original DS size
                         # (ds_w/ds_h), not by the upscaled size: dividing by
                         # ww/hh 2x shrank the UV to half the texture
                         # (KillerItem 128x64->256x128 came out without an eye).
                         tri_uv.append([s16_ / 16 / tex['ds_w'],
                                        t16_ / 16 / tex['ds_h']])
                     else:
                         tri_uv.append([0.0, 0.0])
                 for axis, repeat_bit, flip_bit in ((0, 1, 4), (1, 2, 8)):
                     if gmat['wrap'] & repeat_bit:
                         period = 2 if gmat['wrap'] & flip_bit else 1
                         vals = [uv[axis] for uv in tri_uv]
                         shift = period * round((min(vals) + max(vals)) / 2 / period)
                         for uv in tri_uv: uv[axis] -= shift
                 for (pos, tex_raw, col, nrm, node_id, vflags), (u, v) in zip(tri, tri_uv):
                     q = [int(round((pos[i] - mn[i]) / pos_scale_q)) for i in range(3)]
                     q = [min(65535, max(0, x)) for x in q]
                     uv_range[0] = min(uv_range[0], u); uv_range[1] = max(uv_range[1], u)
                     uv_range[2] = min(uv_range[2], v); uv_range[3] = max(uv_range[3], v)
                     uv_q = [int(round(u * 4096)), int(round(v * 4096))]
                     uv_q = [min(32767, max(-32768, x)) for x in uv_q]
                     n_q = [int(round(max(-1, min(1, x)) * 127)) for x in nrm]
                     verts.append((q, uv_q, n_q, mat_base + mat_idx,
                                   gmat['tex_index'], rgb555(col),
                                   (node_id + 1) if node_id >= 0 and (
                                       vertex_nodes is True or
                                       (vertex_nodes and id(m) in vertex_nodes)) else 0,
                                   vflags))
             translucent = gmat['alpha_ds'] < 31
             has_translucent = has_translucent or translucent
             batches.append(dict(model_idx=len(models_out), mat_idx=mat_base + mat_idx,
                                 first_vertex=batch_first,
                                 vertex_count=len(verts) - batch_first,
                                 translucent=translucent))
         models_out.append(dict(name=m.name, source=m.source,
                               flags=mflags | (2 if has_translucent else 0),
                                first_vertex=first_vertex, vertex_count=len(verts) - first_vertex,
                                tri_count=(len(verts) - first_vertex) // 3,
                                origin=mn, pos_scale_q=pos_scale_q, bounds_min=mn, bounds_max=mx,
                                first_batch=first_batch, batch_count=len(batches) - first_batch,
                                ds_model=m))
    # ---- serializa
    def align(x, a=16): return (x + a - 1) // a * a
    header_size = 96 if anim else 64
    ofs_models = header_size
    ofs_materials = ofs_models + 80 * len(models_out)
    ofs_batches = ofs_materials + 40 * len(materials)
    ofs_textures = ofs_batches + 16 * len(batches)
    ofs_vertices = ofs_textures + 48 * len(textures)
    ofs_texdata = align(ofs_vertices + 24 * len(verts))
    # blobs of texture
    blobs, cursor = [], ofs_texdata
    for t in textures:
        cursor = align(cursor); t['data_offset'] = cursor; cursor += len(t['data'])
        if t['clut']:
            cursor = align(cursor); t['clut_offset'] = cursor; cursor += len(t['clut'])
        else:
            t['clut_offset'] = 0
        t['vram_bytes'] = tex_footprint(t['w'], t['h'], t['gs_format'])
    # ---- section of animation (MK2M v2, phase 6): records of 32B + data.
    # node anim: name16, frames, nodes(=models), ofs_dados, pad; data =
    # frames*nodes matrices 3x4 float (lines of the delta column-vector).
    # mat anim: name16, frames, kind, n_entries, ofs_dados; data by entry:
    # mat_idx u16 + pad u16 + frames*(s16 | 6 float | 16B color).
    anim_blob = b''
    anim_info = dict(node_anims=[], mat_anims=[])
    if anim:
        mat_global = {}
        base = 0
        for m, _f in model_specs:
            for mi, mat in enumerate(m.materials):
                mat_global[(m.name, mat['name'])] = (base + mi, mat)
            base += len(m.materials)
        def tex_idx_of(name, pltt_name):
            return tex_index.get((name, pltt_name), -1)
        records, datas = [], []
        for na in anim.get('node_anims', []):
            # phase 11: quantize=True writes format s16 (record f4=1,
            # layout in include/scene.h): [f32 escala_rot][f32
            # trans_scale][s16 frames*nodes*12], value=q*scale.
            if na.get('quantize'):
                arr = np.array([[mtx[r][c] for r in range(3)
                                 for c in range(4)]
                                for frame_mats in na['deltas']
                                for mtx in frame_mats], dtype=np.float64)
                rot = np.delete(arr, [3, 7, 11], axis=1)
                tra = arr[:, [3, 7, 11]]
                sr = max(float(np.abs(rot).max(initial=0)) / 32767.0, 1e-9)
                st = max(float(np.abs(tra).max(initial=0)) / 32767.0, 1e-9)
                q = np.empty_like(arr)
                q[:, [0,1,2,4,5,6,8,9,10]] = np.clip(
                    np.round(rot / sr), -32768, 32767)
                q[:, [3, 7, 11]] = np.clip(np.round(tra / st),
                                           -32768, 32767)
                data = struct.pack('<ff', sr, st) + \
                    q.astype('<i2').tobytes()
                fmt = 1
            else:
                data = bytearray()
                for frame_mats in na['deltas']:
                    for mtx in frame_mats:
                        data += struct.pack('<12f', *mtx[0], *mtx[1],
                                            *mtx[2])
                data = bytes(data); fmt = 0
            records.append(('node', na['name'], na['frames'],
                            len(na['deltas'][0]) if na['deltas'] else 0,
                            data, fmt))
            anim_info['node_anims'].append(dict(name=na['name'], frames=na['frames'],
                                                nodes=records[-1][3]))
        for ma in anim.get('mat_anims', []):
            data = bytearray(); used = 0
            for model_name, mat_name, fn in ma['entries']:
                if (model_name, mat_name) not in mat_global:
                    continue
                gidx, mat_ds = mat_global[(model_name, mat_name)]
                used += 1
                data += struct.pack('<HH', gidx, 0)
                for fr in range(ma['frames']):
                    v = fn(fr, tex_idx_of, mat_ds)
                    if ma['kind'] == 0:
                        data += struct.pack('<h', v)
                    elif ma['kind'] == 1:
                        ss, st, sin_r, cos_r, ts, tt = v
                        fake = dict(mat_ds, flag=1, scale_st=(ss, st),
                                    sincos=(sin_r, cos_r), trans_st=(ts, tt))
                        a2, b2, c2, d2, tx2, ty2 = tex_matrix(fake)
                        a1, b1, c1, d1, tx1, ty1 = tex_matrix(mat_ds)
                        W, H = mat_ds['orig_w'] or 1, mat_ds['orig_h'] or 1
                        A = np.array([[a2, b2 * H / W, tx2 / (16 * W)],
                                      [c2 * W / H, d2, ty2 / (16 * H)],
                                      [0, 0, 1.0]])
                        B = np.array([[a1, b1 * H / W, tx1 / (16 * W)],
                                      [c1 * W / H, d1, ty1 / (16 * H)],
                                      [0, 0, 1.0]])
                        try:
                            D = A @ np.linalg.inv(B)
                        except np.linalg.LinAlgError:
                            D = np.eye(3)
                        data += struct.pack('<6f', D[0, 0], D[0, 1], D[1, 0],
                                            D[1, 1], D[0, 2], D[1, 2])
                    else:
                        dif, amb, spec, emi, alpha = v
                        for col in (dif, amb, spec, emi):
                            r, g, bb, _a = rgb555(col & 0x7fff)
                            data += struct.pack('<BBBB', r, g, bb,
                                                round(alpha * 128 / 31)
                                                if col is dif else 128)
            if used:
                records.append(('mat', ma['name'], ma['frames'], ma['kind'],
                                used, bytes(data)))
                anim_info['mat_anims'].append(dict(name=ma['name'],
                                                   frames=ma['frames'],
                                                   kind=ma['kind'], entries=used))
        ofs_anim = align(cursor)
        blob = bytearray()
        data_cursor = ofs_anim + 32 * len(records)
        for rec in records:
            data_cursor = align(data_cursor)
            if rec[0] == 'node':
                _k, nm, frames, nodes, data, fmt = rec
                blob += nm.encode('ascii', 'replace')[:15].ljust(16, b'\0')
                blob += struct.pack('<IIII', frames, nodes, data_cursor, fmt)
            else:
                _k, nm, frames, kind, used, data = rec
                blob += nm.encode('ascii', 'replace')[:15].ljust(16, b'\0')
                blob += struct.pack('<IIII', frames, kind, used, data_cursor)
            data_cursor += len(data)
        for rec in records:
            data = rec[4] if rec[0] == 'node' else rec[5]
            blob += b'\0' * (align(ofs_anim + len(blob)) - (ofs_anim + len(blob)))
            blob += data
        anim_blob = bytes(blob)
        cursor = ofs_anim + len(anim_blob)
    else:
        ofs_anim = 0
    total = cursor
    out = bytearray(total)
    def name16(s): return s.encode('ascii', 'replace')[:15].ljust(16, b'\0')
    struct.pack_into('<4sHH' + 'I'*11, out, 0, b'MK2M', 2 if anim else 1, header_size,
                     1 if any(mo['flags'] & 1 for mo in models_out) else 0,
                     len(models_out), len(materials), len(batches), len(textures),
                     len(verts), len(verts) // 3, ofs_models, ofs_materials,
                     ofs_batches, ofs_textures)
    # rest of the header (ofs_vertices, ofs_texdata, total) - see note in the docstring
    struct.pack_into('<III', out, 52, ofs_vertices, ofs_texdata, total)
    if anim:
        # header v2: ofs_anim, n_node_anims, n_mat_anims in +64
        struct.pack_into('<III', out, 64, ofs_anim,
                         len(anim_info['node_anims']),
                         len(anim_info['mat_anims']))
        out[ofs_anim:ofs_anim + len(anim_blob)] = anim_blob
    for i, mo in enumerate(models_out):
        o = ofs_models + 80 * i
        out[o:o+16] = name16(mo['name'])
        struct.pack_into('<IIII', out, o + 16, mo['first_vertex'], mo['vertex_count'],
                         mo['tri_count'], mo['flags'])
        struct.pack_into('<fff', out, o + 32, *mo['origin'])
        struct.pack_into('<f', out, o + 44, mo['pos_scale_q'])
        struct.pack_into('<fff', out, o + 48, *mo['bounds_min'])
        struct.pack_into('<fff', out, o + 60, *mo['bounds_max'])
        struct.pack_into('<II', out, o + 72, mo['first_batch'], mo['batch_count'])
    for i, g in enumerate(materials):
        o = ofs_materials + 40 * i
        out[o:o+16] = name16(g['name'])
        struct.pack_into('<hBBBBBB', out, o + 16, g['tex_index'], g['alpha_ps2'],
                         g['cull'], g['poly_mode'], g['wrap'], g['lights'], g['fog'])
        struct.pack_into('<BBBB', out, o + 24, *g['diffuse'])
        struct.pack_into('<BBBB', out, o + 28, *g['ambient'])
        # +36: specular 555 | shininess<<15 | emission 555<<16 (phase 6;
        # was reservado zero, runtime old ignores)
        struct.pack_into('<II', out, o + 32, g['poly_attr'],
                         g.get('specular', 0) | (g.get('shininess', 0) << 15) |
                         (g.get('emission', 0) << 16))
    for i, bt in enumerate(batches):
        struct.pack_into('<HHIII', out, ofs_batches + 16 * i, bt['model_idx'],
                         bt['mat_idx'], bt['first_vertex'], bt['vertex_count'],
                         1 if bt['translucent'] else 0)
    for i, t in enumerate(textures):
        o = ofs_textures + 48 * i
        out[o:o+16] = name16(t['name'])
        struct.pack_into('<HHBBH', out, o + 16, t['w'], t['h'], t['gs_format'],
                         t['ds_format'], len(t['palette']))
        struct.pack_into('<IIIII', out, o + 24, t['data_offset'], len(t['data']),
                         t['clut_offset'], len(t['clut']), t['vram_bytes'])
        struct.pack_into('<I', out, o + 44, 0)
        out[t['data_offset']:t['data_offset'] + len(t['data'])] = t['data']
        if t['clut']:
            out[t['clut_offset']:t['clut_offset'] + len(t['clut'])] = t['clut']
    for i, (q, uv_q, n_q, mat_idx, tex_idx, col, vnode, vflags) in enumerate(verts):
        o = ofs_vertices + 24 * i
        struct.pack_into('<HHHhhbbbB Hh BBBB H', out, o, q[0], q[1], q[2],
                         uv_q[0], uv_q[1], n_q[0], n_q[1], n_q[2], vnode,
                         mat_idx, tex_idx, col[0], col[1], col[2], col[3], vflags)
    info = dict(name=bundle_name, models=models_out, materials=materials,
                batches=batches, textures=textures, num_vertices=len(verts),
                num_triangles=len(verts) // 3, missing_textures=missing,
                uv_range=uv_range, file_size=total, anim=anim_info,
                section_sizes=dict(header=header_size,
                                   models=80 * len(models_out),
                                   materials=40 * len(materials),
                                   batches=16 * len(batches),
                                   textures=48 * len(textures),
                                   vertices=24 * len(verts),
                                   texdata=total - ofs_texdata))
    return bytes(out), info

# ---------------------------------------------------------------- reler MK2M
def read_mk2m(data):
    assert data[:4] == b'MK2M'
    (ver, hsize, flags, n_models, n_mats, n_batches, n_tex, n_verts, n_tris,
     ofs_models, ofs_mats, ofs_batches, ofs_tex) = struct.unpack_from('<HH' + 'I'*11, data, 4)
    ofs_verts, ofs_texdata, total = struct.unpack_from('<III', data, 52)
    def name(o): return data[o:o+16].split(b'\0')[0].decode()
    models = []
    for i in range(n_models):
        o = ofs_models + 80 * i
        fv, vc, tc, fl = struct.unpack_from('<IIII', data, o + 16)
        origin = struct.unpack_from('<fff', data, o + 32)
        scale, = struct.unpack_from('<f', data, o + 44)
        bmin = struct.unpack_from('<fff', data, o + 48)
        bmax = struct.unpack_from('<fff', data, o + 60)
        fb, bc = struct.unpack_from('<II', data, o + 72)
        models.append(dict(name=name(o), first_vertex=fv, vertex_count=vc, tri_count=tc,
                           flags=fl, origin=origin, pos_scale=scale, bounds_min=bmin,
                           bounds_max=bmax, first_batch=fb, batch_count=bc))
    materials = []
    for i in range(n_mats):
        o = ofs_mats + 40 * i
        tex_idx, alpha, cull, pm, wrap, lights, fog = struct.unpack_from('<hBBBBBB', data, o + 16)
        spec_emi = u32(data, o + 36)
        materials.append(dict(name=name(o), tex_index=tex_idx, alpha=alpha, cull=cull,
                              poly_mode=pm, wrap=wrap, lights=lights, fog=fog,
                              diffuse=tuple(data[o+24:o+28]),
                              ambient=tuple(data[o+28:o+32]),
                              specular=spec_emi & 0x7fff,
                              emission=(spec_emi >> 16) & 0x7fff))
    batches = []
    for i in range(n_batches):
        mi, ma, fv, vc, fl = struct.unpack_from('<HHIII', data, ofs_batches + 16 * i)
        batches.append(dict(model_idx=mi, mat_idx=ma, first_vertex=fv,
                            vertex_count=vc, flags=fl))
    textures = []
    for i in range(n_tex):
        o = ofs_tex + 48 * i
        w, h, gsf, dsf, nclut = struct.unpack_from('<HHBBH', data, o + 16)
        doff, dsize, coff, csize, vram = struct.unpack_from('<IIIII', data, o + 24)
        # des-swizzle CLUT PSMT8
        raw_clut = [tuple(data[coff + 4*j: coff + 4*j + 4]) for j in range(csize // 4)]
        if gsf == 0:
            clut = [None] * 256
            for j, e in enumerate(raw_clut):
                # inverse of the permutacao CSM1 (it and involution)
                i2 = (j & 0xE7) | ((j & 0x08) << 1) | ((j & 0x10) >> 1)
                clut[i2] = e
        else:
            clut = raw_clut
        indices = np.frombuffer(data[doff:doff+dsize], dtype=np.uint8)
        rgba = None
        if gsf == 2:
            rgba = indices.reshape(h, w, 4).copy()
            indices = np.zeros((h, w), dtype=np.uint8)
        if gsf == 3:
            v = np.frombuffer(data[doff:doff+dsize], '<u2').reshape(h, w)
            rgba = np.empty((h, w, 4), np.uint8)
            for ch, shift in ((0, 0), (1, 5), (2, 10)):
                c = ((v >> shift) & 31).astype(np.uint8)
                rgba[..., ch] = (c << 3) | (c >> 2)
            rgba[..., 3] = np.where(v & 0x8000, 128, 0).astype(np.uint8)
            indices = np.zeros((h, w), dtype=np.uint8)
        if gsf == 1:
            idx = np.empty(len(indices) * 2, dtype=np.uint8)
            idx[0::2] = indices & 15; idx[1::2] = indices >> 4
            indices = idx[:w*h]
        textures.append(dict(name=name(o), w=w, h=h, gs_format=gsf, ds_format=dsf,
                             clut_entries=nclut, indices=indices.reshape(h, w),
                             clut=clut, rgba=rgba, vram_bytes=vram, data_size=dsize, clut_size=csize))
    verts = []
    for i in range(n_verts):
        o = ofs_verts + 24 * i
        q = struct.unpack_from('<HHH', data, o)
        uv = struct.unpack_from('<hh', data, o + 6)
        nrm = struct.unpack_from('<bbb', data, o + 10)
        mat_idx, tex_idx = struct.unpack_from('<Hh', data, o + 14)
        col = tuple(data[o+18:o+22])
        verts.append((q, uv, nrm, mat_idx, tex_idx, col, data[o + 13]))
    anim = dict(node_anims=[], mat_anims=[])
    if ver >= 2 and hsize >= 96:
        ofs_anim, n_na, n_ma = struct.unpack_from('<III', data, 64)
        for i in range(n_na + n_ma):
            o = ofs_anim + 32 * i
            f1, f2, f3, f4 = struct.unpack_from('<IIII', data, o + 16)
            if i < n_na:
                mats = []
                if f4 == 1:  # phase 11: s16 quantized (scene.h)
                    sr, st = struct.unpack_from('<ff', data, f3)
                    q = struct.unpack_from(f'<{f1 * f2 * 12}h', data,
                                           f3 + 8)
                    for fr in range(f1):
                        row = []
                        for nd in range(f2):
                            v = q[(fr * f2 + nd) * 12:
                                  (fr * f2 + nd) * 12 + 12]
                            vals = [v[j] * (st if j in (3, 7, 11)
                                            else sr) for j in range(12)]
                            row.append([vals[0:4], vals[4:8],
                                        vals[8:12]])
                        mats.append(row)
                else:
                    for fr in range(f1):
                        row = []
                        for nd in range(f2):
                            vals = struct.unpack_from(
                                '<12f', data, f3 + (fr * f2 + nd) * 48)
                            row.append([vals[0:4], vals[4:8],
                                        vals[8:12]])
                        mats.append(row)
                anim['node_anims'].append(dict(name=name(o), frames=f1,
                                               nodes=f2, deltas=mats))
            else:
                entries = []
                cur = f4
                for _e in range(f3):
                    mat_idx, _pad = struct.unpack_from('<HH', data, cur)
                    cur += 4
                    if f2 == 0:
                        vals = list(struct.unpack_from(f'<{f1}h', data, cur))
                        cur += 2 * f1
                    elif f2 == 1:
                        vals = [struct.unpack_from('<6f', data, cur + 24 * fr)
                                for fr in range(f1)]
                        cur += 24 * f1
                    else:
                        vals = [tuple(data[cur + 16 * fr:cur + 16 * fr + 16])
                                for fr in range(f1)]
                        cur += 16 * f1
                    entries.append((mat_idx, vals))
                anim['mat_anims'].append(dict(name=name(o), frames=f1,
                                              kind=f2, entries=entries))
    return dict(version=ver, flags=flags, models=models, materials=materials,
                batches=batches, textures=textures, verts=verts, anim=anim,
                num_triangles=n_tris, total_size=total)

def validate_mk2m(data, info):
    """Relê the binary and matches counts/bounds/UV against the that was generated."""
    r = read_mk2m(data)
    checks = []
    def chk(label, cond, detail=''):
        checks.append(dict(check=label, ok=bool(cond), detail=str(detail)))
    chk('size total', r['total_size'] == len(data) == info['file_size'],
        f"{r['total_size']} vs {len(data)}")
    chk('in a models', len(r['models']) == len(info['models']))
    chk('in a materials', len(r['materials']) == len(info['materials']))
    chk('in a batches', len(r['batches']) == len(info['batches']))
    chk('in a textures', len(r['textures']) == len(info['textures']))
    chk('in a vertices', len(r['verts']) == info['num_vertices'])
    chk('in a triangles', r['num_triangles'] == info['num_triangles'])
    chk('vertices % 3 == 0', len(r['verts']) % 3 == 0)
    if info.get('anim'):
        chk('anim node_anims', len(r['anim']['node_anims']) ==
            len(info['anim']['node_anims']))
        chk('anim mat_anims', len(r['anim']['mat_anims']) ==
            len(info['anim']['mat_anims']))
        for na, rna in zip(info['anim']['node_anims'], r['anim']['node_anims']):
            chk(f"anim {na['name']} frames/nodes",
                rna['frames'] == na['frames'] and rna['nodes'] == na['nodes'])
    chk('sum vertex_count models', sum(m['vertex_count'] for m in r['models']) == len(r['verts']))
    chk('sum vertex_count batches', sum(b['vertex_count'] for b in r['batches']) == len(r['verts']))
    max_pos_err = 0.0
    for mo, rm in zip(info['models'], r['models']):
        chk(f"model {mo['name']} tri_count", rm['tri_count'] == mo['tri_count'])
        # bounds desquantizados
        pts = []
        for q, uv, nrm, mat_idx, tex_idx, col, _vn in r['verts'][rm['first_vertex']:rm['first_vertex']+rm['vertex_count']]:
            pts.append([rm['origin'][i] + q[i] * rm['pos_scale'] for i in range(3)])
        pts = np.array(pts)
        err = max(np.abs(pts.min(axis=0) - mo['bounds_min']).max(),
                  np.abs(pts.max(axis=0) - mo['bounds_max']).max())
        max_pos_err = max(max_pos_err, float(err))
        chk(f"model {mo['name']} bounds (error <= step quantization)",
            err <= mo['pos_scale_q'] * 1.01, f'error={err:.6f} step={mo["pos_scale_q"]:.6f}')
    # textures: indices inside of the palette, CLUT matches with a palette generated
    for t, rt in zip(info['textures'], r['textures']):
        if t['gs_format'] in (2, 3):
            expected = t['rgba'].copy()
            if t['gs_format'] == 3:
                q = np.round(expected[..., :3].astype(float) * 31 / 255).astype(np.uint8)
                expected[..., :3] = (q << 3) | (q >> 2)
                expected[..., 3] = np.where(expected[..., 3] >= 128, 128, 0)
            else:
                expected[..., 3] = np.round(expected[..., 3].astype(float) * 128 / 255).astype(np.uint8)
            chk(f"texture {t['name']} CT{32 if t['gs_format']==2 else 16} matches",
                bool((rt['rgba'] == expected).all()) and rt['clut_size'] == 0)
            continue
        chk(f"texture {t['name']} indices < palette",
            int(rt['indices'].max(initial=0)) < max(len(t['palette']), 1),
            f"max={int(rt['indices'].max(initial=0))} palette={len(t['palette'])}")
        pal_ok = True
        for i, (rr, gg, bb, aa) in enumerate(t['palette']):
            if rt['clut'][i] != (rr, gg, bb, round(aa * 128 / 255)):
                pal_ok = False; break
        chk(f"texture {t['name']} CLUT (des-swizzle) matches", pal_ok)
        chk(f"texture {t['name']} indices match",
            bool((rt['indices'] == t['indices']).all()))
    return r, checks

# ---------------------------------------------------------------- preview PNG
def render_preview(bundle, eye, target, up=(0, 1, 0), fov_deg=55, size=(960, 672),
                   skip_models=(), only_models=None):
    """Rasterizador software from the MK2M re-read: z-buffer, sampling
    nearest with repeat/flip/clamp of the material, color of the vertex x texture,
    alpha-test nodes opaque and blending simple nodes translucent.
    Skybox (flag bit0) drawn first, without write z."""
    from PIL import Image
    W, H = size
    eye, target, up = np.array(eye, float), np.array(target, float), np.array(up, float)
    fwd = target - eye; fwd /= np.linalg.norm(fwd)
    right = np.cross(fwd, up); right /= np.linalg.norm(right)
    upv = np.cross(right, fwd)
    focal = (H / 2) / math.tan(math.radians(fov_deg) / 2)
    img = np.zeros((H, W, 3), dtype=float)
    img[:] = (0.45, 0.65, 0.9)
    zbuf = np.full((H, W), 1e18)
    # builds triangles in space of world
    tris = []
    for bt in bundle['batches']:
        model = bundle['models'][bt['model_idx']]
        if model['name'] in skip_models or model['flags'] & 4: continue  # MapObj local: runtime not draws
        if only_models and model['name'] not in only_models: continue
        mat = bundle['materials'][bt['mat_idx']]
        for i in range(bt['first_vertex'], bt['first_vertex'] + bt['vertex_count'], 3):
            vs = []
            for q, uv, nrm, mat_idx, tex_idx, col, _vn in bundle['verts'][i:i+3]:
                pos = np.array([model['origin'][j] + q[j] * model['pos_scale'] for j in range(3)])
                vs.append((pos, uv[0] / 4096, uv[1] / 4096, col))
            tris.append((bool(model['flags'] & 1), bool(bt['flags'] & 1), mat, vs))
    def project(pos):
        d = pos - eye
        z = float(d @ fwd)
        if z < 0.05: return None
        x = W / 2 + focal * float(d @ right) / z
        y = H / 2 - focal * float(d @ upv) / z
        return x, y, z
    def draw(tri_list, write_z, blend):
        for _, _, mat, vs in tri_list:
            pts = [project(v[0]) for v in vs]
            if any(p is None for p in pts): continue
            (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = pts
            minx, maxx = int(max(0, math.floor(min(x0, x1, x2)))), int(min(W - 1, math.ceil(max(x0, x1, x2))))
            miny, maxy = int(max(0, math.floor(min(y0, y1, y2)))), int(min(H - 1, math.ceil(max(y0, y1, y2))))
            if minx > maxx or miny > maxy: continue
            den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
            if abs(den) < 1e-9: continue
            tex = bundle['textures'][mat['tex_index']] if mat['tex_index'] >= 0 else None
            ys, xs = np.mgrid[miny:maxy+1, minx:maxx+1]
            w0 = ((y1 - y2) * (xs - x2) + (x2 - x1) * (ys - y2)) / den
            w1 = ((y2 - y0) * (xs - x2) + (x0 - x2) * (ys - y2)) / den
            w2 = 1 - w0 - w1
            inside = (w0 >= -0.001) & (w1 >= -0.001) & (w2 >= -0.001)
            if not inside.any(): continue
            # interpolation perspectiva-correta
            iw = w0 / z0 + w1 / z1 + w2 / z2
            z = 1.0 / np.maximum(iw, 1e-12)
            u = (w0 * vs[0][1] / z0 + w1 * vs[1][1] / z1 + w2 * vs[2][1] / z2) / np.maximum(iw, 1e-12)
            v = (w0 * vs[0][2] / z0 + w1 * vs[1][2] / z1 + w2 * vs[2][2] / z2) / np.maximum(iw, 1e-12)
            col = np.zeros(ys.shape + (4,))
            for k in range(4):
                col[..., k] = (w0 * vs[0][3][k] / z0 + w1 * vs[1][3][k] / z1 +
                               w2 * vs[2][3][k] / z2) / np.maximum(iw, 1e-12)
            if tex is not None:
                def wrap_coord(c, repeat, flip):
                    if repeat:
                        c = c - np.floor(c)
                        if flip:
                            odd = (np.floor(c * 2) % 2) == 1  # aprox: flip by period
                            # flip DS: espelha inside of the period
                            frac = c
                            c = np.where(np.floor((c) * 1) % 2 == 0, frac, 1 - frac)
                        return c
                    return np.clip(c, 0, 0.9999)
                uu = wrap_coord(u, mat['wrap'] & 1, mat['wrap'] & 4)
                vv = wrap_coord(v, mat['wrap'] & 2, mat['wrap'] & 8)
                tx = np.clip((uu * tex['w']).astype(int), 0, tex['w'] - 1)
                ty = np.clip((vv * tex['h']).astype(int), 0, tex['h'] - 1)
                if tex['gs_format'] in (2, 3):
                    tcol = tex['rgba'][ty, tx].astype(float)
                else:
                    idx = tex['indices'][ty, tx]
                    clut = np.array([e if e is not None else (0, 0, 0, 0) for e in tex['clut']], dtype=float)
                    tcol = clut[idx]
                tcol[..., 3] = tcol[..., 3] * 255 / 128
                col = col * tcol / 255.0
            alpha = col[..., 3] / 255.0 * (mat['alpha'] / 128.0)
            sub_z = zbuf[miny:maxy+1, minx:maxx+1]
            if blend:
                mask = inside & (z < sub_z) & (alpha > 0.02)
            else:
                mask = inside & (z < sub_z) & (alpha > 0.5)
            if not mask.any(): continue
            sub_img = img[miny:maxy+1, minx:maxx+1]
            if blend:
                a = alpha[..., None]
                sub_img[mask] = col[..., :3][mask] * a[mask] + sub_img[mask] * (1 - a[mask])
            else:
                sub_img[mask] = col[..., :3][mask]
            if write_z:
                sub_z[mask] = z[mask]
    sky = [t for t in tris if t[0]]
    opaque = [t for t in tris if not t[0] and not t[1]]
    transl = [t for t in tris if not t[0] and t[1]]
    draw(sky, write_z=False, blend=False)
    draw(opaque, write_z=True, blend=False)
    # translucent rear for front (depth average)
    transl.sort(key=lambda t: -np.mean([np.linalg.norm(v[0] - eye) for v in t[3]]))
    draw(transl, write_z=False, blend=True)
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))

# ---------------------------------------------------------------- KCL / NKM
def parse_kcl(b):
    pos, nrm, tri, octree = struct.unpack_from('<IIII', b, 0)
    n_pos = (nrm - pos) // 12
    n_tri = (octree - (tri + 0x10)) // 16
    P = np.frombuffer(b[pos:nrm], dtype='<i4').reshape(-1, 3) / 4096
    return dict(size=len(b), ofs_pos=pos, ofs_nrm=nrm, ofs_tri=tri, ofs_octree=octree,
                num_positions=int(n_pos), num_triangles=int(n_tri),
                octree_bytes=len(b) - octree,
                bounds_min=P.min(axis=0).tolist(), bounds_max=P.max(axis=0).tolist(),
                header_words=[s32(b, i) for i in range(0x10, 0x3c, 4)])

NKM_SECTIONS = ['OBJI','PATH','POIT','STAG','KTPS','KTPJ','KTP2','KTPC','KTPM',
                'CPOI','CPAT','IPOI','IPAT','EPOI','EPAT','AREA','CAME']
def parse_nkm(b):
    assert b[:4] == b'NKMD'
    version, hdr = u16(b, 4), u16(b, 6)
    offsets = [u32(b, 8 + 4*i) for i in range(len(NKM_SECTIONS))]
    sections = {}
    for i, name in enumerate(NKM_SECTIONS):
        start = hdr + offsets[i]
        end = hdr + offsets[i+1] if i + 1 < len(offsets) else len(b)
        if start >= len(b) or b[start:start+4].decode('latin1') != name:
            sections[name] = dict(present=False, size=max(0, end - start))
            continue
        count = u32(b, start + 4) if name != 'STAG' else None
        rec = (end - start - 8) // count if count else None
        sections[name] = dict(present=True, offset=start, size=end - start,
                              count=count, record_size=rec)
    def ktp_positions(sec):
        if not sections[sec]['present'] or not sections[sec]['count']:
            return []
        o, rec = sections[sec]['offset'], sections[sec]['record_size']
        return [dict(pos=[s32(b, o + 8 + i*rec + 4*j) / 4096 for j in range(3)],
                     raw=b[o + 8 + i*rec:o + 8 + (i+1)*rec].hex())
                for i in range(sections[sec]['count'])]
    stag = {}
    if sections['STAG']['present']:
        o = sections['STAG']['offset']
        stag = dict(raw_u16=[u16(b, o + i) for i in range(4, 44, 2)])
    return dict(size=len(b), version=version, header_size=hdr,
                sections=sections, stag=stag, ktps=ktp_positions('KTPS'),
                ktp2=ktp_positions('KTP2'), ktpj_count=sections['KTPJ']['count'])

# ------------------------------------------------- phase 2/3: race.mk2r
# MK2R v2 (little-endian): collision KCL rebuilt + points NKM + physics
# original (kartphysicalparam/charphysicalparam of the ROM) + boxes IPOI.
# v1 had header 72B; v2 header 96B (fields v1 nodes same offsets).
# KCL tri pad byte = group of surface 0..11 (kind->group of the table
# gKartSurfaceFunctions of the decompilation mkds-main).
# KartParam 152B: 12 s32 fx32 (radius, base_speed, accel, end_accel,
#   end_ratio, drift_accel, drift_end_accel, drift_end_ratio, coast,
#   turn_rate_rad, drift_turn_rate_rad, turn_step_rad), s16 weight,
#   s16 mini_turbo_frames, s32 pad, s32 ease[12], s32 surf_factor[12].
#   Speeds/accelerations converted world->model (fx32 >> 4);
#   factors adimensionais (0x1000=1.0) intactos; angles u16/lap ->
#   rad fx32. Font: KartPhysicalParam in kart_drift.h (mkds-main).
# CharParam 8B: s32 surface_factor, s32 weight_add (charphysicalparam).
# IPOI 16B: s32 pos[3] fx32 model, s32 pad.
# MK2R v1 (little-endian): collision KCL rebuilt + points NKM, everything in
# units of MODELO (world of the game/16, same scale of the track.mk2m) in
# fx32 (value*4096), for a physics native in C/fx32 of the PS2.
# Header 72B: magic MK2R, u16 ver=1, u16 hdr=72, u32 n_kcl, n_epoi,
#   n_cpoi, n_obji, n_ktpj, ofs_kcl, ofs_epoi, ofs_cpoi, ofs_obji,
#   ofs_ktpj, s32 spawn[3] fx32, s32 spawn_yaw_deg fx32, u32 total
# KCL tri 48B: s32 v[9] fx32, s16 normal[3] (dir of the prism, fx12),
#   u16 attr raw, u8 surface (0=pista 1=offroad 2=parede), u8 pad
# EPOI 16B: s32 pos[3], s32 lightning.  CPOI 16B: s32 x1,z1,x2,z2.
# OBJI 24B: s32 pos[3], s32 scale, u16 id, u16 pad, s32 yaw_deg fx32.
# KTPJ 16B: s32 pos[3], s32 yaw_deg fx32 (respawn; [0] = start KTPS).
# Trailer GHO1 (phase 10 front D, after the FOG1; runtime old ignores
# the bytes extras and the loader new falls for the behavior old without
# it): data that the MK2R truncava/omitía and bloqueiam the staff ghost
# bit-exato. Header 64B: magic, u16 ver=1, u16 hdr=64, 7 sections
# (u32 count, u32 ofs relative to the start of the trailer):
#   KPX 44B/line kartphysicalparam: 11 s32 CRUS (fx12 world /
#     units of angle): radius, pointAlongUpExtra, behindDistance,
#     baseSpeed, accel, endAccel, driftAccel, driftEndAccel,
#     turnRate, driftTurnRate, turnAngleStep. Without the >>4 (accel lost
#     up to 7,1%, endAccel up to 28,9%).
#   CPOIX 20B: s16 number, u8 respawnSlot, u8 flags, s16 fwdLink,
#     s16 backLink, s32 directionX, s32 directionZ, s32 sumValue
#     (CourseMapCheckpoint 0x20..0x23 + direction/sum).
#   KTPJX 16B: s32 rotX_deg fx32, s32 rotZ_deg fx32, u16 pointIndex,
#     u16 itemPointIndex (0xffff = without), s16 slot (-1 = record
#     short of 28B without slot), u16 pad (CourseMapRespawn).
#   KTPC 28B: s32 pos[3] model fx32, s32 rot_deg[3] fx32,
#     s16 pointIndex, u16 key (CourseMapPlacement of the canhao).
#   OBJIX 40B: s32 rotX_deg, rotZ_deg, scaleY, scaleZ (fx32),
#     s16 groupIndex, s16 settings[8], u16 timeAttackFlags, u16 pad,
#     u16 pad2 (CourseMapRow complete).
#   PATH 4B raw (CourseMapEntryGroup), POIT 20B: s32 pos[3] model
#     fx32, u8 entryIndex, u8 flagBitOn, s16 value, s16 extraValue,
#     s16 cullDotLimit (CourseMapGroupEntry).
# Trailer FX14 (phase 14 front A, after the GHO1; runtime old ignores
# the bytes extras and the loader new falls for the behavior old without
# it): data CRUS fx12 world that the MK2R quantizava (vertices KCL and
# spawn written in model = world/16, reconstruction <<4 lost the
# 4 bits low) for religar a base DS13_* bit-exata. Header 56B:
# magic, u16 ver=1, u16 hdr=56, 6 sections (u32 count, u32 ofs
# relative to the start of the trailer; each section starts aligned a 4B,
# padding zero between sections):
#   KCLPOS 12B: s32 pos[3] fx12 world, copy byte a byte of the section
#     of positions of the KCL (vertices of the prisms).
#   KCLNRM 6B: s16 normal[3] fx12, copy byte a byte of the section of
#     normal of the KCL (dir of the prism + normal of edge a/b/c).
#     Phase 16 front G: a section of normal NOT ends in tri_o --
#     as 3 last normal moram inside of the record 0 (dummy) of the
#     section of prisms, that the octree never reference (indices
#     start in 1; CollideSphereWithCourse of the decompilation reads
#     mNormals[index] by arithmetic of ponteiro, without limit of
#     section). Count = (tri_o+16-nrm_o)//6; in the ROM European the 52
#     courses has max index referenced == count-1. Cut in
#     tri_o descartava 129 prisms real (1-12/track), incl. the
#     2 tris kind0 of the deck of the bridge of the t20 (Donut Plains 1,
#     records 1385/1386, x[-17,19,20,31] z[-89,06,-78,12]
#     y=6,25 model) -- only restava a water kind11 and all fell.
#   KCLPRI 16B: record of prism original of the KCL, byte a byte and
#     in the order original: u32 length (fx12 world), u16 pos_idx,
#     u16 dir_idx, u16 edge_a, u16 edge_b, u16 edge_c, u16 attr.
#     With as normal complete above, count == n_kcl exceto 4
#     prisms degenerados of truth (ln~0, t09 rec535/536 and
#     t24 rec784/927) that a reconstruction discards; who consumes
#     follows validando the indices by safety.
#   KTPSX 24B: s32 pos[3] fx12 world + s32 rot[3] raw of the KTPS
#     (rot in graus fx12: rotX, rotY=yaw, rotZ). All the records
#     (race=1, battle arena=8; stage MR without KTPS uses the
#     mrNN_tool.nkm, equal to the spawn of the header).
#   KTPJR 24B: idem for KTPJ (respawn), parallel a ktpj[].
#   CPOIR 16B: s32 x1,z1,x2,z2 fx12 world raw of the CPOI, parallel
#     a cpoi[].
# Trailer EPA1 (phase 16 front E, after the FX14; runtime old ignores
# the bytes extras and the loader new falls for a heuristica of route of the
# front C without it): groups EPAT of the NKM raw, byte a byte, in the order
# original. Header 16B: magic, u16 ver=1, u16 hdr=16, u32 count,
# u32 ofs (=16, relative to the start of the trailer); after count
# records of 12B (CourseMapRoute of the decompilation mkds-main):
# u16 mFirstEntry, u16 mEntryCount, u8 mNextRoutes[3] (255=nenhuma;
# a last route of the lap nomeia a route 0), u8 mPreviousRoutes[3],
# u8 mLapProgressBase, u8 unk. Without EPAT (arena/mission) count=0 and the
# trailer and' only the header. Validated in the ROM European (52 courses):
# sum of mEntryCount == n_epoi, mFirstEntry sequential cobrindo
# each EPOI exactly 1x, links < count; mLapProgressBase/unk = 0
# in all (the field only has use in the CPAT).
# Trailer GRP1 (phase 17 front MapObj, after the EPA1; runtime old
# ignores the bytes extras and the loader new falls for extents known
# of the KindData without it): MapObj/grpconf.tbl of the MainRace.carc raw,
# byte a byte (133 lines of 16B in the ROM European: u16 kind,
# viewTestKind, viewRadius, drawDistance, shapeKind, extentX,
# extentY, extentZ; extents in units world DS). E' a table that
# define shape/extents of collision of the MapObj (shapeKind != 0
# overwrites the KindData of the kind). Header 16B: magic, u16 ver=1,
# u16 hdr=16, u32 count (lines), u32 ofs (=16). Without grpconf
# legivel count=0 and the trailer and' only the header. O given comes of the ROM of the
# user by the converter, never embedded in the code of the runtime.
def _fx(v): return int(round(v * 4096))

def _prog(pct, label):
    # Progresso for who generates the assets (pedido of the Rhuan): % by
    # step, weights aproximados by the time of each block.
    print(f'[{max(0, min(100, int(pct))):3d}%] {label}', flush=True)
KIND_TO_GROUP = [0,5,2,3,0,4,6,8,0,0,0,0,8,0,0,9,0,10,8,11,0,0]
def build_race(kcl, nkm, kartparam=b'', charparam=b'', fase6=None,
               spawn_nkm=None, grpconf=b''):
    import math as _math
    pos_o, nrm_o, tri_o, oct_o = struct.unpack_from('<IIII', kcl, 0)
    P = [[s32(kcl, pos_o + i*12 + j) / 4096.0 for j in (0, 4, 8)]
         for i in range((nrm_o - pos_o) // 12)]
    # Phase 16 front G: normal up to tri_o+16 (as 3 last vivem
    # in the record dummy 0 of the prisms; see comentario of the FX14).
    # Without that the prisms final of all track were discarded
    # as "index invalid" -- in the t20 were the deck of the bridge.
    N = [[s16(kcl, nrm_o + i*6 + j) / 4096.0 for j in (0, 2, 4)]
         for i in range((tri_o + 16 - nrm_o) // 6)]
    tris, skipped = [], 0
    for i in range((oct_o - (tri_o + 16)) // 16):
        ln, pi, di, a, b, c, attr = struct.unpack_from(
            '<IHHHHHH', kcl, tri_o + 16 + i*16)
        if max(di, a, b, c) >= len(N) or pi >= len(P):
            skipped += 1; continue  # not occurs nodes 52 courses of the ROM EU
        L = ln / 4096.0; v0 = np.array(P[pi]); d = np.array(N[di])
        e1 = np.cross(d, N[a]); e2 = np.cross(d, N[b])
        d1 = float(np.dot(e1, N[c])); d2 = float(np.dot(e2, N[c]))
        if abs(d1) < 1e-6 or abs(d2) < 1e-6:
            skipped += 1; continue
        v1 = v0 + e1 * (L / d1); v2 = v0 + e2 * (L / d2)
        kind = (attr >> 8) & 0x1f
        group = KIND_TO_GROUP[kind] if kind < len(KIND_TO_GROUP) else 0
        if d[1] <= 0.7 and kind not in (0,):
            surf = 2
        elif group in (2, 3, 4, 5, 6, 7):
            surf = 1
        else:
            surf = 0
        tris.append((v0/16, v1/16, v2/16, d, attr, surf, group))
    info = parse_nkm(nkm)
    def recs(name):
        sec = info['sections'][name]
        if not sec['present'] or not sec['count']: return []
        o, r = sec['offset'], sec['record_size']
        return [nkm[o+8+i*r:o+8+(i+1)*r] for i in range(sec['count'])]
    def xyz(b): return [s32(b, j)/4096.0/16 for j in (0, 4, 8)]
    epoi = [(xyz(b), s32(b, 12)/4096.0/16) for b in recs('EPOI')]
    # phase 6: values[4] of the EPOI (drift of the IA: 1..4 starts, 5 libera)
    epoi_values = [[s16(b, 16 + 2 * j) for j in range(4)]
                   for b in recs('EPOI')]
    cpoi = [[s32(b, j)/4096.0/16 for j in (0, 4, 8, 12)] for b in recs('CPOI')]
    obji = []
    for b in recs('OBJI'):
        obji.append((xyz(b), s32(b, 24)/4096.0, u16(b, 36),
                     s32(b, 16)/4096.0))
    ktpj = [(xyz(b), s32(b, 16)/4096.0) for b in recs('KTPJ')]
    # phase 19 front E: IPOI with lightning (CourseMapItemPoint.mRadius,
    # offset 12) -- before only a position ia for the MK2R and the loader
    # inventava lightning 1,2. O lightning goes in the field pad of the section base.
    ipoi = [(xyz(b), s32(b, 12)/4096.0/16 if len(b) >= 16 else 0.0)
            for b in recs('IPOI')]
    # phase 10 front D: extras of the trailer GHO1 (see header above).
    # Guardas of size: record short becomes field neutro, not error.
    def _s16(b, o): return s16(b, o) if o + 2 <= len(b) else 0
    def _u16(b, o): return u16(b, o) if o + 2 <= len(b) else 0
    def _s32(b, o): return s32(b, o) if o + 4 <= len(b) else 0
    cpoi_x = [(_s16(b, 0x20), b[0x22] if len(b) > 0x22 else 0,
               b[0x23] if len(b) > 0x23 else 0,
               _s16(b, 0x1c), _s16(b, 0x1e),
               _s32(b, 0x10), _s32(b, 0x14), _s32(b, 0x18))
              for b in recs('CPOI')]
    ktpj_x = [(_s32(b, 12)/4096.0, _s32(b, 20)/4096.0,
               _u16(b, 0x18),
               _u16(b, 0x1a) if len(b) >= 32 else 0xffff,
               _s16(b, 0x1c) if len(b) >= 32 else -1)
              for b in recs('KTPJ')]
    ktpc = [(xyz(b), [_s32(b, 12 + 4*j)/4096.0 for j in range(3)],
             _s16(b, 0x18), _u16(b, 0x1a)) for b in recs('KTPC')]
    obji_x = [(_s32(b, 12)/4096.0, _s32(b, 20)/4096.0,
               _s32(b, 28)/4096.0, _s32(b, 32)/4096.0,
               _s16(b, 0x26),
               [_s16(b, 0x28 + 2*j) for j in range(8)],
               _u16(b, 0x38)) for b in recs('OBJI')]
    path_x = [bytes(b[:4]).ljust(4, b'\0') for b in recs('PATH')]
    poit_x = [(xyz(b), b[12] if len(b) > 12 else 0,
               b[13] if len(b) > 13 else 0,
               _s16(b, 0x0e), _s16(b, 0x10), _s16(b, 0x12))
              for b in recs('POIT')]
    ktps = recs('KTPS')
    if not ktps and spawn_nkm:
        # Phase 10: stage MR_stage1-3 without KTPS in the course_map;
        # spawn comes of the mrNN_tool.nkm of the carc (1a mission of the
        # stage). O spawn exact by mission goes in the MK2O v3 and the
        # main sobrepoe; here and' the fallback of the mk2r (before
        # m00-m02 gravavam spawn 0,0,0).
        sinfo = parse_nkm(spawn_nkm)
        ssec = sinfo['sections']['KTPS']
        if ssec['present'] and ssec['count']:
            o, r = ssec['offset'], ssec['record_size']
            ktps = [spawn_nkm[o+8:o+8+r]]
    spawn = xyz(ktps[0]) if ktps else [0, 0, 0]
    spawn_yaw = s32(ktps[0], 16)/4096.0 if ktps else 0.0
    n_kp = len(kartparam) // 152
    n_char = len(charparam) // 8
    hdr = 96
    ofs_kcl = hdr; ofs_epoi = ofs_kcl + len(tris)*48
    ofs_cpoi = ofs_epoi + len(epoi)*16; ofs_obji = ofs_cpoi + len(cpoi)*16
    ofs_ktpj = ofs_obji + len(obji)*24
    ofs_kp = ofs_ktpj + len(ktpj)*16
    ofs_ipoi = ofs_kp + n_kp*152
    ofs_char = ofs_ipoi + len(ipoi)*16
    ofs_f6 = ofs_char + n_char*8
    # section F6 (v3): u32 n_epoi_values, s16 values[n*4],
    # ai_params 12x(3 s32), rank_time 3 s32, course_id s32
    f6_size = 4 + len(epoi_values)*8 + 12*12 + 12 + 4
    # trailer FOG1 (phase 6 step A): fog of the STAG of the NKM. Layout 40B:
    # magic, u8 enabled/mode/slope/start_flipped, s32 offset_raw,
    # u32 color_alpha (color 555 bits0-14, alpha bits15-19), u16 colors[4],
    # s32 mapobj_draw_dist, s32 camera_far, pad. Offsets of the STAG
    # checked in the decompilation (InitRaceFog/LoadCourseMap).
    stag_o = info['sections']['STAG']['offset'] if info['sections']['STAG']['present'] else None
    if stag_o is not None:
        fog = (nkm[stag_o + 9], nkm[stag_o + 10], nkm[stag_o + 11],
               nkm[stag_o + 8], s32(nkm, stag_o + 20), u32(nkm, stag_o + 24),
               [u16(nkm, stag_o + 28 + 2 * i) for i in range(4)],
               s32(nkm, stag_o + 36), s32(nkm, stag_o + 40))
    else:
        fog = (0, 0, 0, 0, 0, 0, [0, 0, 0, 0], 0, 0)
    # trailer GHO1 (phase 10 front D): see layout in the header.
    gho_secs = []
    kpx = bytearray()
    for i in range(n_kp):
        b = kartparam[i*152:(i+1)*152]
        def _g32(o): return struct.unpack_from('<i', b, o)[0]
        def _g16(o): return struct.unpack_from('<h', b, o)[0]
        kpx += struct.pack('<11i', _g32(0x00), _g32(0x04), _g32(0x08),
                           _g32(0x10), _g32(0x14), _g32(0x18),
                           _g32(0x20), _g32(0x24), _g16(0x30),
                           _g16(0x32), _g32(0x34))
    gho_secs.append((n_kp, bytes(kpx)))
    gho_secs.append((len(cpoi_x), b''.join(
        struct.pack('<hBBhhiii', *c) for c in cpoi_x)))
    gho_secs.append((len(ktpj_x), b''.join(
        struct.pack('<iiHHhH', _fx(rx), _fx(rz), pi, ii, slot, 0)
        for rx, rz, pi, ii, slot in ktpj_x)))
    gho_secs.append((len(ktpc), b''.join(
        struct.pack('<6ihH', *[_fx(v) for v in p],
                    *[_fx(v) for v in rot], pi, key)
        for p, rot, pi, key in ktpc)))
    gho_secs.append((len(obji_x), b''.join(
        struct.pack('<4ih8hHHH', _fx(rx), _fx(rz), _fx(sy), _fx(sz),
                    grp, *settings, ta, 0, 0)
        for rx, rz, sy, sz, grp, settings, ta in obji_x)))
    gho_secs.append((len(path_x), b''.join(path_x)))
    gho_secs.append((len(poit_x), b''.join(
        struct.pack('<3iBBhhh', *[_fx(v) for v in p], ei, fl,
                    val, extra, cull)
        for p, ei, fl, val, extra, cull in poit_x)))
    gho = bytearray(64)
    gho[0:4] = b'GHO1'
    struct.pack_into('<HH', gho, 4, 1, 64)
    _ofs = 64
    for si, (cnt, blob) in enumerate(gho_secs):
        struct.pack_into('<II', gho, 8 + si*8, cnt, _ofs)
        _ofs += len(blob)
    for _cnt, blob in gho_secs:
        gho += blob
    # trailer FX14 (phase 14 front A): see layout in the header.
    # KCL: slices byte a byte of the sections original (positions,
    # normal and ALL the records of prism, including the that a
    # reconstruction of tris[] discards). NKM: first bytes raw
    # of each record (record short complete with zero).
    n_kclpos = max(0, (nrm_o - pos_o) // 12)
    # +16: as 3 last normal stay in the record dummy 0 of the
    # prisms (front G); a slice below as includes byte a byte.
    n_kclnrm = max(0, (tri_o + 16 - nrm_o) // 6)
    n_kclpri = max(0, (oct_o - (tri_o + 16)) // 16)
    def _raw(b, n): return bytes(b[:n]).ljust(n, b'\0')
    fx14_secs = [
        (n_kclpos, bytes(kcl[pos_o:pos_o + n_kclpos*12])),
        (n_kclnrm, bytes(kcl[nrm_o:nrm_o + n_kclnrm*6])),
        (n_kclpri, bytes(kcl[tri_o + 16:tri_o + 16 + n_kclpri*16])),
        (len(ktps), b''.join(_raw(b, 24) for b in ktps)),
        (len(ktpj), b''.join(_raw(b, 24) for b in recs('KTPJ'))),
        (len(cpoi), b''.join(_raw(b, 16) for b in recs('CPOI'))),
    ]
    fx14 = bytearray(56)
    fx14[0:4] = b'FX14'
    struct.pack_into('<HH', fx14, 4, 1, 56)
    _ofs = 56
    for si, (cnt, blob) in enumerate(fx14_secs):
        struct.pack_into('<II', fx14, 8 + si*8, cnt, _ofs)
        _ofs += len(blob)
        _ofs += (-_ofs) % 4  # next section aligned a 4B
    for _cnt, blob in fx14_secs:
        fx14 += blob
        fx14 += b'\0' * ((-len(fx14)) % 4)
    # trailer EPA1 (phase 16 front E): EPAT raw (see header).
    # Record short complete with zero, long trunca for 12B.
    epat_recs = recs('EPAT')
    epa1 = bytearray(16)
    epa1[0:4] = b'EPA1'
    struct.pack_into('<HHII', epa1, 4, 1, 16, len(epat_recs), 16)
    for b in epat_recs:
        epa1 += _raw(b, 12)
    epat_soma = sum(u16(b, 2) if len(b) >= 4 else 0
                    for b in epat_recs)
    # trailer GRP1 (phase 17 front MapObj): grpconf.tbl raw.
    # Only lines complete of 16B; rest truncado and' discarded.
    grp_rows = len(grpconf) // 16 if grpconf else 0
    grp1 = bytearray(16)
    grp1[0:4] = b'GRP1'
    struct.pack_into('<HHII', grp1, 4, 1, 16, grp_rows, 16)
    grp1 += bytes(grpconf[:grp_rows * 16])
    # trailer NKM1 (phase 19 front E, after the GRP1; runtime old
    # ignores the bytes extras): sections of the NKM that were missing --
    # CPAT/IPAT (routes, 12B raw as the EPAT), AREA (shapes
    # CourseMapShape, 72B raw) and IPOI_X (8B: lightning fx12 world +
    # linkIndex/pad raw of the record IPOI). Header 40B: magic,
    # u16 ver=1, u16 hdr=40, 4 sections (u32 count, u32 ofs
    # relative to the trailer; sections aligned a 4B).
    nkm1_secs = [
        (len(recs('CPAT')), b''.join(_raw(b, 12)
                                     for b in recs('CPAT'))),
        (len(recs('IPAT')), b''.join(_raw(b, 12)
                                     for b in recs('IPAT'))),
        (len(recs('AREA')), b''.join(_raw(b, 72)
                                     for b in recs('AREA'))),
        (len(recs('IPOI')),
         b''.join(_raw(b[12:20], 8) if len(b) > 12 else b'\0' * 8
                  for b in recs('IPOI'))),
    ]
    nkm1 = bytearray(40)
    nkm1[0:4] = b'NKM1'
    struct.pack_into('<HH', nkm1, 4, 1, 40)
    _ofs = 40
    for si, (cnt, blob) in enumerate(nkm1_secs):
        struct.pack_into('<II', nkm1, 8 + si * 8, cnt, _ofs)
        _ofs += len(blob)
        _ofs += (-_ofs) % 4
    for _cnt, blob in nkm1_secs:
        nkm1 += blob
        nkm1 += b'\0' * ((-len(nkm1)) % 4)
    total = (ofs_f6 + f6_size + 40 + len(gho) + len(fx14) +
             len(epa1) + len(grp1) + len(nkm1))
    out = bytearray(total)
    out[0:4] = b'MK2R'
    struct.pack_into('<HH', out, 4, 3, hdr)
    struct.pack_into('<IIIII', out, 8, len(tris), len(epoi), len(cpoi),
                     len(obji), len(ktpj))
    struct.pack_into('<IIIII', out, 28, ofs_kcl, ofs_epoi, ofs_cpoi,
                     ofs_obji, ofs_ktpj)
    struct.pack_into('<iii', out, 48, *[_fx(v) for v in spawn])
    struct.pack_into('<iI', out, 60, _fx(spawn_yaw), total)
    struct.pack_into('<IIIIII', out, 64, n_kp, ofs_kp, len(ipoi),
                     ofs_ipoi, n_char, ofs_char)
    cid, ai_rows, rank_times = fase6 if fase6 else (0, [(0, 0x1000, 0)]*12,
                                                   [0, 0, 0])
    struct.pack_into('<Ii', out, 88, ofs_f6, cid)
    for i, (v0, v1, v2, d, attr, surf, group) in enumerate(tris):
        o = ofs_kcl + i*48
        struct.pack_into('<9i', out, o, *[_fx(v) for v in (*v0, *v1, *v2)])
        struct.pack_into('<3hHBB', out, o+36,
                         *[max(-4096, min(4096, _fx(v))) for v in d],
                         attr, surf, group)
    for i, (p, r) in enumerate(epoi):
        struct.pack_into('<4i', out, ofs_epoi+i*16, *[_fx(v) for v in p], _fx(r))
    for i, c in enumerate(cpoi):
        struct.pack_into('<4i', out, ofs_cpoi+i*16, *[_fx(v) for v in c])
    for i, (p, sc, oid, yaw) in enumerate(obji):
        struct.pack_into('<4iHH i'.replace(' ', ''), out, ofs_obji+i*24,
                         *[_fx(v) for v in p], _fx(sc), oid, 0, _fx(yaw))
    for i, (p, yaw) in enumerate(ktpj):
        struct.pack_into('<4i', out, ofs_ktpj+i*16, *[_fx(v) for v in p], _fx(yaw))
    for i in range(n_kp):
        b = kartparam[i*152:(i+1)*152]
        def g32(o): return struct.unpack_from('<i', b, o)[0]
        def g16(o): return struct.unpack_from('<h', b, o)[0]
        def rad(v): return int(round(v * 2 * _math.pi / 65536 * 4096))
        o = ofs_kp + i*152
        struct.pack_into('<12i', out, o,
                         g32(0x00) >> 4, g32(0x10) >> 4, g32(0x14) >> 4,
                         g32(0x18) >> 4, g32(0x1c), g32(0x20) >> 4,
                         g32(0x24) >> 4, g32(0x28), g32(0x2c),
                         rad(g16(0x30)), rad(g16(0x32)), rad(g32(0x34)))
        struct.pack_into('<hhi', out, o+48, g16(0x0c), g16(0x0e), 0)
        for k in range(12):
            struct.pack_into('<i', out, o+56+k*4, g32(0x38+k*4))
            struct.pack_into('<i', out, o+104+k*4, g32(0x68+k*4))
    for i, (p, r) in enumerate(ipoi):
        struct.pack_into('<4i', out, ofs_ipoi+i*16,
                         *[_fx(v) for v in p], _fx(r))
    for i in range(n_char):
        struct.pack_into('<2i', out, ofs_char+i*8,
                         struct.unpack_from('<i', charparam, i*8)[0],
                         struct.unpack_from('<i', charparam, i*8+4)[0])
    struct.pack_into('<I', out, ofs_f6, len(epoi_values))
    for i, vals in enumerate(epoi_values):
        struct.pack_into('<4h', out, ofs_f6 + 4 + i*8, *vals)
    p = ofs_f6 + 4 + len(epoi_values)*8
    for i in range(12):
        struct.pack_into('<3i', out, p + i*12, *ai_rows[i])
    struct.pack_into('<3ii', out, p + 12*12, *rank_times, cid)
    fo = ofs_f6 + f6_size
    out[fo:fo + 4] = b'FOG1'
    struct.pack_into('<BBBBiI4Hii', out, fo + 4, fog[0], fog[1], fog[2],
                     fog[3], fog[4], fog[5], *fog[6], fog[7], fog[8])
    out[fo + 40:fo + 40 + len(gho)] = gho
    out[fo + 40 + len(gho):fo + 40 + len(gho) + len(fx14)] = fx14
    _eo = fo + 40 + len(gho) + len(fx14)
    out[_eo:_eo + len(epa1)] = epa1
    out[_eo + len(epa1):_eo + len(epa1) + len(grp1)] = grp1
    out[_eo + len(epa1) + len(grp1):
        _eo + len(epa1) + len(grp1) + len(nkm1)] = nkm1
    # validation: ground sob the spawn has to bater with the Y of the KTPS (vectorized)
    ground = None
    solid = [t for t in tris if t[5] != 2]
    if solid:
        V0 = np.array([t[0] for t in solid], dtype=float)
        V1 = np.array([t[1] for t in solid], dtype=float)
        V2 = np.array([t[2] for t in solid], dtype=float)
        e1, e2 = V1 - V0, V2 - V0
        det = e1[:, 0] * e2[:, 2] - e2[:, 0] * e1[:, 2]
        ok = np.abs(det) >= 1e-9
        if ok.any():
            dx, dz = spawn[0] - V0[:, 0], spawn[2] - V0[:, 2]
            with np.errstate(divide='ignore', invalid='ignore'):
                u = (dx * e2[:, 2] - e2[:, 0] * dz) / det
                v = (e1[:, 0] * dz - dx * e1[:, 2]) / det
            inside = ok & (u >= -0.01) & (v >= -0.01) & (u + v <= 1.01)
            if inside.any():
                y = V0[:, 1] + u * e1[:, 1] + v * e2[:, 1]
                ground = float(y[inside].max())
    meta = dict(bytes=total, kcl_tris=len(tris), kcl_skipped=skipped,
                epoi=len(epoi), cpoi=len(cpoi), obji=len(obji),
                ktpj=len(ktpj), spawn=spawn, spawn_yaw_deg=spawn_yaw,
                ground_y_at_spawn=ground,
                surfaces={str(k): sum(1 for t in tris if t[5] == k)
                          for k in (0, 1, 2)},
                surface_groups={str(k): sum(1 for t in tris if t[6] == k)
                                for k in range(12)},
                kart_params=n_kp, char_params=n_char, ipoi=len(ipoi),
                course_id=cid, rank_time=rank_times,
                fog=dict(enabled=fog[0], mode=fog[1], slope=fog[2],
                         offset_raw=fog[4], color_alpha=fog[5]),
                epoi_drift_values=sum(1 for v in epoi_values if v[0]),
                gho1=dict(bytes=len(gho), kpx=n_kp,
                          cpoi_x=len(cpoi_x), ktpj_x=len(ktpj_x),
                          ktpc=len(ktpc), obji_x=len(obji_x),
                          path=len(path_x), poit=len(poit_x)),
                fx14=dict(bytes=len(fx14), kcl_pos=n_kclpos,
                          kcl_nrm=n_kclnrm, kcl_prism=n_kclpri,
                          ktps_x=len(ktps), ktpj_r=len(ktpj),
                          cpoi_r=len(cpoi)),
                epa1=dict(bytes=len(epa1), epat=len(epat_recs),
                          epat_entry_sum=epat_soma,
                          epat_ok=epat_soma == len(epoi)),
                grp1=dict(bytes=len(grp1), grpconf_rows=grp_rows),
                nkm1=dict(bytes=len(nkm1),
                          cpat=nkm1_secs[0][0], ipat=nkm1_secs[1][0],
                          area=nkm1_secs[2][0],
                          ipoi_x=nkm1_secs[3][0]))
    return bytes(out), meta


# ---------------------------------------------------------------- inventory
def inventory_courses(fs):
    rows = []
    for path in sorted(fs):
        if not (path.startswith('data/Course/') and path.endswith('.carc')): continue
        name = path.split('/')[-1][:-5]
        if name.endswith('Tex'): continue
        try:
            files, narc_size = open_carc(fs[path])
        except Exception as e:
            rows.append(dict(course=name, error=str(e))); continue
        tex_path = path[:-5] + 'Tex.carc'
        rows.append(dict(
            course=name, carc=len(fs[path]), narc=narc_size,
            tex_carc=len(fs[tex_path]) if tex_path in fs else None,
            course_model= len(files.get('course_model.nsbmd', b'')),
            course_model_V=len(files.get('course_model_V.nsbmd', b'')),
            kcl=len(files.get('course_collision.kcl', b'')),
            nkm=len(files.get('course_map.nkm', b'')),
            num_files=len(files),
            mapobj_models=sum(1 for n in files if n.startswith('MapObj/') and n.endswith('.nsbmd'))))
    return rows

# ---------------------------------------------------------------- report
def fmt(n): return f'{n:,}'.replace(',', '.')
def kib(n): return f'{n/1024:.1f} KiB'

def model_report(m):
    tris = model_triangles(m)
    mn, mx = bounds_of(tris)
    return dict(name=m.name, source=m.source, nsbmd_size=m.file_size, model_record_size=m.size,
                nodes=m.num_node, node_names=[n['name'] for n in m.nodes],
                materials=m.num_mat, shapes=m.num_shp, pos_scale=m.pos_scale,
                hdr=dict(verts=m.hdr_verts, polys=m.hdr_polys, tri=m.hdr_tri, quad=m.hdr_quad),
                parsed=dict(verts=m.parsed_verts, tri=m.parsed_tri, quad=m.parsed_quad),
                draws=len(m.draws), triangles_out=len(tris),
                bounds_min=[float(x) for x in mn], bounds_max=[float(x) for x in mx],
                box=list(m.box), box_pos_scale=m.box_pos_scale,
                sbc_cmds={str(k): v for k, v in sorted(m.sbc_cmds.items())},
                materials_detail=[dict(name=x['name'], tex=x['tex_name'], pltt=x['pltt_name'],
                                       orig=[x['orig_w'], x['orig_h']],
                                       alpha_ds=(x['poly_attr'] >> 16) & 31,
                                       poly_attr=hex(x['poly_attr']),
                                       tex_param=hex(x['tex_param']),
                                       flag=hex(x['flag']),
                                       scale_st=x.get('scale_st')) for x in m.materials])

def bundle_report(info, checks):
    tex = info['textures']
    return dict(file_size=info['file_size'], section_sizes=info['section_sizes'],
                num_models=len(info['models']), num_materials=len(info['materials']),
                num_batches=len(info['batches']), num_textures=len(tex),
                num_vertices=info['num_vertices'], num_triangles=info['num_triangles'],
                uv_range=info['uv_range'], missing_textures=info['missing_textures'],
                vram_textures_raw=sum(t['vram_bytes'] for t in tex),
                vram_textures_page8k=sum(((t['vram_bytes'] + 8191) // 8192) * 8192 for t in tex),
                textures=[dict(name=t['name'], w=t['w'], h=t['h'], ds_format=t['ds_format'],
                               ds_format_name=DS_FMT_NAMES[t['ds_format']],
                               gs_format={0:'PSMT8',1:'PSMT4',2:'CT32',3:'CT16'}[t['gs_format']],
                               palette_colors=t['qstats']['palette_colors'] if t['gs_format'] in (2,3) else len(t['palette']),
                               unique_colors=t['qstats']['unique_colors'],
                               exact=t['qstats']['exact'], mae=t['qstats']['mae'],
                               max_err=t['qstats']['max_err'],
                               transparent_px=t['qstats']['transparent_px'],
                               data_bytes=len(t['data']), clut_bytes=len(t['clut']),
                               vram_bytes=t['vram_bytes'], source=t['source'],
                               ds_addr=t['ds']['addr'], ds_pltt_off=t['ds']['pltt_off'],
                               ds_pltt_segment=t['ds']['pltt_segment']) for t in tex],
                models=[dict(name=mo['name'], tri_count=mo['tri_count'],
                             vertex_count=mo['vertex_count'], flags=mo['flags'],
                             bounds_min=[float(x) for x in mo['bounds_min']],
                             bounds_max=[float(x) for x in mo['bounds_max']],
                             quant_step=mo['pos_scale_q']) for mo in info['models']],
                validation=checks,
                validation_ok=all(c['ok'] for c in checks))

# ------------------------------------------------- all as tracks/karts
# Names of output (relative a assets/, always with '/'):
#   tracks/t00..t31.mk2m/.mk2r  32 tracks of race (8 cups x 4, order GP)
#   tracks/b00..b05.*           6 arenas of battle
#   tracks/x00..x06.*           extras (Sky Garden, mini_block and 5 not used)
#   tracks/m00..m03.*           stages of boss of the Mission Run (MR_stage*)
#   tracks/c00..c02.*           Award / StaffRoll / StaffRollTrue
#   karts/k00..k26.mk2m         character+kart (E_* + kart_*; Mario a/b/c,
#                               other b/c; order of character of the game)
#   audio/aNNN.mk2a             music by SEQ of the SDAT (deduplicated; varias
#                               tracks compartilham a same SEQ), format
#                               MK2A v1 equal to the audio.mk2a, SFX included;
#                               load UM by time in the SPU2.
# Compatibility: track.mk2m/kart.mk2m/race.mk2r/audio.mk2a in the root of
# assets/ continue Figure-8 + Mario kart_MR_a/E_MR (or the chosen --track).
# Cups/order: order classica of the GP of the MKDS. SEQ by track: table
# gSoundRowTable + GetCourseSoundRowIndex of the decompilation mkds-main
# (src/Main/Sound/sound_row.c), a same font already used for SEQ74 of the Figure-8.
VRAM_TEXTURE_LIMIT = 1300 * 1024  # ~1,3 MB free after FB/Z (see report)
SOUND_ROW_SEQ = [None, 9, 8, 10, 8, 13, 14, 74, 33, 33, 15, 16, 34, 30, 31,
                 17, 18, 19, 35, 20, 21, 22, 23, 24, 25, 26, 26, 36, 29, 32,
                 37, 38, 19, 39, 74, 41, 27, 40, 28, 43, 45, 63, 66, 69, 70,
                 3, 2, 6, 4, 75, 1, None, 74]
# Phase 16 front A (tastes: gSoundRowTable/GetSceneSoundRowIndex of the
# decompilation, sound_row.c; index of the table -> mSeqId):
# - flyover/intro: RACE_KIND_START_GP uses lines 1..4/6 according to a
#   track (default linha1=SEQ9; cross/mario/old_luigi_gc linha2=SEQ8;
#   stadium linha3=SEQ10; pinball linha4=SEQ8; column of boss of
#   mission linha6=SEQ14) and RACE_KIND_START_BATTLE linha5=SEQ13.
#   In the ROM European are SEQ without loop: 8/9/10 ~=10,6 s, 13/14 ~=4,2 s.
# - options/emblem: SCENE_OPTION/SCENE_EMBLEM line 0x30=48 -> SEQ4
#   (30,72 s, loop). Records: SCENE_RECORD line 0x2f=47 -> SEQ6
#   (15,61 s, loop). Title SEQ0 and menus SEQ1 already iam since a 15E.
# - lap final: SEQ62 (0x3e) and' jingle of 3,21 s, not file
#   a062: goes embedded as sfx_final_lap in each MK2A of track
#   (audio_sdat.FINAL_LAP_SEQ, equal a star SEQ73).
MENU_AUDIO_SEQS = {0, 1, 4, 6}
FLYOVER_AUDIO_SEQS = {8, 9, 10, 13, 14}
# (internal, name of exibicao, cup, type, line of sound or None)
COURSES = [
    ('cross_course', 'Figure-8 Circuit', 'Mushroom', 'race', 7),
    ('bank_course', 'Yoshi Falls', 'Mushroom', 'race', 11),
    ('beach_course', 'Cheep Cheep Beach', 'Mushroom', 'race', 10),
    ('mansion_course', "Luigi's Mansion", 'Mushroom', 'race', 20),
    ('desert_course', 'Desert Hills', 'Flower', 'race', 31),
    ('town_course', 'Delfino Square', 'Flower', 'race', 15),
    ('pinball_course', 'Waluigi Pinball', 'Flower', 'race', 32),
    ('ridge_course', 'Shroom Ridge', 'Flower', 'race', 27),
    ('snow_course', 'DK Pass', 'Star', 'race', 30),
    ('clock_course', 'Tick-Tock Clock', 'Star', 'race', 33),
    ('mario_course', 'Mario Circuit', 'Star', 'race', 34),
    ('airship_course', 'Airship Fortress', 'Star', 'race', 16),
    ('stadium_course', 'Wario Stadium', 'Special', 'race', 17),
    ('garden_course', 'Peach Gardens', 'Special', 'race', 19),
    ('koopa_course', 'Bowser Castle', 'Special', 'race', 37),
    ('rainbow_course', 'Rainbow Road', 'Special', 'race', 35),
    ('old_mario_sfc', 'SNES Mario Circuit 1', 'Shell', 'race', 21),
    ('old_momo_64', 'N64 Moo Moo Farm', 'Shell', 'race', 13),
    ('old_peach_agb', 'GBA Peach Circuit', 'Shell', 'race', 25),
    ('old_luigi_gc', 'GCN Luigi Circuit', 'Shell', 'race', 8),
    ('old_donut_sfc', 'SNES Donut Plains 1', 'Banana', 'race', 23),
    ('old_frappe_64', 'N64 Frappe Snowland', 'Banana', 'race', 14),
    ('old_koopa_agb', 'GBA Bowser Castle 2', 'Banana', 'race', 36),
    ('old_baby_gc', 'GCN Baby Park', 'Banana', 'race', 12),
    # Leaf/Lightning in the order exact of gCupCourseIdTable
    # (race_setup_input.c): Leaf {15,36,37,38}, Lightning
    # {39,23,40,1}. Phase 6 corrigiu: before old_mario_gc was
    # in the Leaf and old_sky_agb outside of the cups (divergencia phase 5).
    ('old_noko_sfc', 'SNES Koopa Beach 2', 'Leaf', 'race', 22),
    ('old_choco_64', 'N64 Choco Mountain', 'Leaf', 'race', 28),
    ('old_luigi_agb', 'GBA Luigi Circuit', 'Leaf', 'race', 26),
    ('old_kinoko_gc', 'GCN Mushroom Bridge', 'Leaf', 'race', 18),
    ('old_choco_sfc', 'SNES Choco Island 2', 'Lightning', 'race', 24),
    ('old_hyudoro_64', 'N64 Banshee Boardwalk', 'Lightning', 'race', 29),
    ('old_sky_agb', 'GBA Sky Garden', 'Lightning', 'race', 38),
    ('old_yoshi_gc', 'GCN Yoshi Circuit', 'Lightning', 'race', 9),
    ('mini_stage1', 'Nintendo DS', 'Battle', 'battle', 39),
    ('mini_stage2', 'Twilight House', 'Battle', 'battle', 39),
    ('mini_stage3', 'Palm Shore', 'Battle', 'battle', 39),
    ('mini_stage4', 'Tart Top', 'Battle', 'battle', 39),
    ('mini_block_64', 'N64 Block Fort', 'Battle', 'battle', 39),
    ('mini_dokan_gc', 'GCN Pipe Plaza', 'Battle', 'battle', 39),
    # old_mario_gc not is in the switch of sound of the decompilation (falls in the default);
    # uses a SEQ of the Mario Circuit (74) as fallback documented.
    ('old_mario_gc', 'GCN Mario Circuit (not used)', 'Extra', 'extra', None),
    ('mini_block_course', 'Block Course (not used)', 'Extra', 'extra', 39),
    ('dokan_course', 'Dokan Course (not used)', 'Extra', 'extra', None),
    ('donkey_course', 'Donkey Course (not used)', 'Extra', 'extra', None),
    ('luigi_course', 'Luigi Course (not used)', 'Extra', 'extra', None),
    ('nokonoko_course', 'Nokonoko Course (not used)', 'Extra', 'extra', None),
    ('wario_course', 'Wario Course (not used)', 'Extra', 'extra', None),
    ('MR_stage1', 'Mission Boss Stage 1', 'Mission', 'mission', 40),
    ('MR_stage2', 'Mission Boss Stage 2', 'Mission', 'mission', 40),
    ('MR_stage3', 'Mission Boss Stage 3', 'Mission', 'mission', 40),
    ('MR_stage4', 'Mission Boss Stage 4', 'Mission', 'mission', 40),
    ('Award', 'Award Ceremony', 'Ceremony', 'ceremony', 42),
    ('StaffRoll', 'Staff Roll', 'Ceremony', 'ceremony', 51),
    ('StaffRollTrue', 'Staff Roll True', 'Ceremony', 'ceremony', 51),
]
CUP_INDEX = {'Mushroom': 0, 'Flower': 1, 'Star': 2, 'Special': 3, 'Shell': 4,
             'Banana': 5, 'Leaf': 6, 'Lightning': 7, 'Battle': 8, 'Extra': 9,
             'Mission': 10, 'Ceremony': 11}
KIND_PREFIX = {'race': 't', 'battle': 'b', 'extra': 'x', 'mission': 'm',
               'ceremony': 'c'}
# Order of character of the game (enum CHARACTER_* of the decompilation).
# (folder, code, name, desbloqueavel, variants of kart present in the ROM)
CHARACTERS = [
    ('mario', 'MR', 'Mario', 0, 'abc'),
    ('donkey', 'DK', 'Donkey Kong', 0, 'bc'),
    ('kinopio', 'KO', 'Toad', 0, 'bc'),
    ('koopa', 'KP', 'Bowser', 0, 'bc'),
    ('peach', 'PC', 'Peach', 0, 'bc'),
    ('wario', 'WR', 'Wario', 0, 'bc'),
    ('yoshi', 'YS', 'Yoshi', 0, 'bc'),
    ('luigi', 'LG', 'Luigi', 0, 'bc'),
    ('karon', 'KA', 'Dry Bones', 1, 'bc'),
    ('daisy', 'DS', 'Daisy', 1, 'bc'),
    ('waluigi', 'WL', 'Waluigi', 1, 'bc'),
    ('robo', 'RB', 'R.O.B.', 1, 'bc'),
    ('heyho', 'HH', 'Shy Guy', 1, 'bc'),
]

def course_ids():
    """internal -> id short (t00.., b00.., x00.., m00.., c00..)."""
    counters, out = Counter(), {}
    for internal, _name, _cup, kind, _row in COURSES:
        p = KIND_PREFIX[kind]
        out[internal] = f'{p}{counters[p]:02d}'
        counters[p] += 1
    return out

# COURSE_ID original (race_setup_block.h) by file internal.
COURSE_ID = {
    'cross_course': 20, 'bank_course': 22, 'beach_course': 31,
    'mansion_course': 18, 'desert_course': 27, 'town_course': 28,
    'pinball_course': 33, 'ridge_course': 24, 'snow_course': 30,
    'clock_course': 17, 'mario_course': 25, 'airship_course': 19,
    'stadium_course': 34, 'garden_course': 26, 'koopa_course': 32,
    'rainbow_course': 29, 'old_mario_sfc': 10, 'old_momo_64': 11,
    'old_peach_agb': 13, 'old_luigi_gc': 14, 'old_donut_sfc': 35,
    'old_frappe_64': 16, 'old_koopa_agb': 12, 'old_baby_gc': 9,
    'old_noko_sfc': 15, 'old_choco_64': 36, 'old_luigi_agb': 37,
    'old_kinoko_gc': 38, 'old_choco_sfc': 39, 'old_hyudoro_64': 23,
    'old_sky_agb': 40, 'old_yoshi_gc': 1,
    'mini_stage1': 44, 'mini_stage2': 45, 'mini_stage3': 46,
    'mini_stage4': 47, 'mini_block_64': 42, 'mini_dokan_gc': 43,
    'MR_stage1': 48, 'MR_stage2': 49, 'MR_stage3': 50, 'MR_stage4': 51,
    'Award': 52, 'StaffRoll': 53, 'StaffRollTrue': 54,
}

def fase6_course_data(fs, internal):
    """Phase 6: lines kartAIparam (12) + rank times (3) of the track,
    of the ROM of the user. kartAIparam.bin in KartModelMain.carc
    (480 lines x 12B); mGapTableScale efetivo = value/0x3000
    (divisao of the loading original), written already dividido.
    ranktimeGP.rtt in MainRace.carc: 32 entries course/cc."""
    cid = COURSE_ID.get(internal, 0)
    ai = [(0, 0x1000, 0)] * 12
    rank = [0, 0, 0]
    if 1 <= cid <= 40:
        try:
            files, _ = open_carc(fs['data/KartModelMain.carc'])
            b = files['kartAIparam.bin']
            for i in range(12):
                o = ((cid - 1) * 12 + i) * 12
                add, gap, floor = struct.unpack_from('<iii', b, o)
                ai[i] = (add, int(round(gap * 4096 / 0x3000)), floor)
        except Exception:
            pass
        try:
            files, _ = open_carc(fs['data/MainRace.carc'])
            b = files['ranktimeGP.rtt']
            # RankTimeGp: weights u16 in 0xa..0x1a, entries 8B in
            # 0x1c: u8 course_id, u8, u16 slow/medium/fast.
            n = u16(b, 8)
            for i in range(n):
                o = 0x1c + i * 8
                if b[o] == cid:
                    rank = [u16(b, o + 2), u16(b, o + 4), u16(b, o + 6)]
                    break
        except Exception:
            pass
    return cid, ai, rank

def build_mission_objects(nkm):
    """MK2O: objects OBJI of the mrNN_tool.nkm (coins/portoes/
    bosses/signs/boxes of mission) in units of model.
    Header 32B: magic MK2O, see, n, n_grupos, n_pontos.
    Record 48B: pos[3] fx32, scale fx12, yaw_deg fx32,
    u16 kind, s16 group, s16 settings[8], pad. v2 attaches
    groups PATH + points POIT; v3 (phase 10) attaches the spawn
    KTPS of the mrNN_tool (pos fx32 model + yaw_deg fx32) --
    nodes stages MR_stage the course_map does not have KTPS and the spawn
    and' by mission (mr09/mr10 in the same MR_stage1 diferem)."""
    info = parse_nkm(nkm)
    sec = info['sections']['OBJI']
    recs = []
    if sec['present'] and sec['count']:
        o, r = sec['offset'], sec['record_size']
        recs = [nkm[o+8+i*r:o+8+(i+1)*r] for i in range(sec['count'])]
    # Phase 9: PATH/POIT (group entries of the bosses) in the MK2O v2.
    # POIT 20B: pos fx12 world, u8 idx, u8 flag, s16 value,
    # s16 extraValue, s16 cull (course_map_group_entry.h).
    path_sec, poit_sec = info['sections']['PATH'], info['sections']['POIT']
    groups, points = [], []
    if path_sec['present'] and path_sec['count']:
        o, r = path_sec['offset'], path_sec['record_size']
        for i in range(path_sec['count']):
            b = nkm[o+8+i*r:o+8+(i+1)*r]
            groups.append((u16(b, 0), u16(b, 2)))
    if poit_sec['present'] and poit_sec['count']:
        o, r = poit_sec['offset'], poit_sec['record_size']
        for i in range(poit_sec['count']):
            b = nkm[o+8+i*r:o+8+(i+1)*r]
            points.append(([s32(b, j) >> 4 for j in (0, 4, 8)],
                           s16(b, 14), s16(b, 16)))
    # Phase 10: KTPS (spawn) of the mrNN_tool.nkm, 1 record 28B:
    # pos fx12 world + yaw_deg fx12 in +16 (same layout of the
    # KTPS of the course_map, see build_race_bin).
    ktps_sec = info['sections']['KTPS']
    spawn = None
    if ktps_sec['present'] and ktps_sec['count']:
        b = nkm[ktps_sec['offset'] + 8:
                ktps_sec['offset'] + 8 + ktps_sec['record_size']]
        spawn = ([s32(b, j) >> 4 for j in (0, 4, 8)], s32(b, 16))
    out = bytearray(32 + len(recs) * 48)
    out[0:4] = b'MK2O'
    struct.pack_into('<IIII', out, 4, 3 if spawn else 2, len(recs),
                     len(groups), len(points))
    for i, b in enumerate(recs):
        o = 32 + i * 48
        pos = [s32(b, j) / 16 for j in (0, 4, 8)]  # world fx12 -> model fx32
        struct.pack_into('<3i', out, o, *[int(round(v)) for v in pos])
        struct.pack_into('<ii', out, o + 12, s32(b, 24), s32(b, 16))
        struct.pack_into('<Hh', out, o + 20, u16(b, 36), s16(b, 38))
        for j in range(8):
            struct.pack_into('<h', out, o + 24 + 2 * j, s16(b, 40 + 2 * j))
    for start, count in groups:
        out += struct.pack('<II', start, count)
    for pos, value, extra in points:
        out += struct.pack('<3iii', *pos, value, extra)
    if spawn:
        out += struct.pack('<3ii', *spawn[0], spawn[1])
    return bytes(out)


def build_award_cam(nkm):
    """MK2C: chain of cameras CAME+PATH+POIT of the Award (phase 8).
    Header 32B: magic MK2C, see, n_entries, n_points, n_groups.
    Entry 76B = record CAME with pos/look converted world
    fx12 -> model fx32 (>>4); rest raw. Group 8B start/count
    (PATH: u16 start, u16 count in the NKM). Point 12B pos model.
    Font: course_map.nkm of the Award.carc; struct CourseMapCamera
    of the decompilation (kind 0/1/3/5 + pair kind 4 screen bottom)."""
    info = parse_nkm(nkm)
    came = info['sections']['CAME']
    path = info['sections']['PATH']
    poit = info['sections']['POIT']
    entries = []
    if came['present']:
        o, r = came['offset'], came['record_size']
        for i in range(came['count']):
            b = bytearray(nkm[o+8+i*r:o+8+(i+1)*r])
            b = b[:76].ljust(76, b'\0')
            for off in (0, 4, 8, 24, 28, 32, 36, 40, 44):
                struct.pack_into('<i', b, off, s32(b, off) >> 4)
            entries.append(bytes(b))
    groups = []
    if path['present']:
        o, r = path['offset'], path['record_size']
        for i in range(path['count']):
            b = nkm[o+8+i*r:o+8+(i+1)*r]
            groups.append((u16(b, 0), u16(b, 2)))
    points = []
    if poit['present']:
        o, r = poit['offset'], poit['record_size']
        for i in range(poit['count']):
            b = nkm[o+8+i*r:o+8+(i+1)*r]
            points.append([s32(b, j) >> 4 for j in (0, 4, 8)])
    out = bytearray(32)
    out[0:4] = b'MK2C'
    struct.pack_into('<IIII', out, 4, 1, len(entries),
                     len(points), len(groups))
    for e in entries:
        out += e
    for start, count in groups:
        out += struct.pack('<II', start, count)
    for p in points:
        out += struct.pack('<3i', *p)
    return bytes(out)


# ------------------------------------------------- phase 6 step A: driver,
# count and animations of material of the track
def _driver_files(fs, folder, code):
    """Files P_* of the character: KartModelSub (12) or MainB (Shy Guy).
    Front 20: MainB ANTES of the Main -- the P_HH of the KartModelMain and' a
    clone of the Yoshi (P_HH.nsbtx byte a byte equal to the P_YS.nsbtx, model
    of 7 nodes with P_face); the Shy Guy of truth (mask+clothes in a
    texture P_HH_main, 5 nodes) is in the KartModelMainB, the same carc
    of the E_HH used nodes karts. Only the HH changes: the other 12 comes of the Sub."""
    want = [f'character/{folder}/P_{code}{suf}' for suf in
            ('.nsbmd', '.nsbtx', '_drive.nsbca', '_spin.nsbca',
             '_win.nsbca', '_lose.nsbca')]
    for carc in ('KartModelSub', 'KartModelMainB', 'KartModelMain'):
        files, _ = open_carc(fs[f'data/{carc}.carc'])
        if all(w in files for w in want):
            return carc, files
    raise ValueError(f'P_{code} not found complete')

def convert_driver(fs, folder, code):
    """Bundle of the driver animated P_* (drivers/dNN.mk2m): geometry in pose
    of rest with in the by vertex + deltas NSBCA drive/spin/win/lose +
    default of face NSBTP (P_faceanim, 2 frames). Only the player uses (as in the
    original; bots usam E_* static inside of the bundle of the kart)."""
    carc, files = _driver_files(fs, folder, code)
    base = f'character/{folder}/P_{code}'
    models, _emb = parse_nsbmd(files[base + '.nsbmd'], f'{carc}.carc/' + base)
    m = models[0]
    b = files[base + '.nsbtx']
    texsets = [TexSet(b, u32(b, 16), f'{carc}.carc/' + base + '.nsbtx')]
    node_anims = []
    for kind in ('drive', 'spin', 'win', 'lose'):
        anim = list(parse_nsbca(files[f'{base}_{kind}.nsbca']).values())[0]
        deltas = []
        for fr in range(anim['frames']):
            world = nsbca_world(anim, m, fr)
            deltas.append([world[n] @ np.linalg.inv(m.node_world[n])
                           if n in m.node_world else np.eye(4)
                           for n in range(len(m.nodes))])
        node_anims.append(dict(name=kind, frames=anim['frames'], deltas=deltas))
    # face NSBTP (character/common/P_faceanim.nsbtp in KartModelMain)
    mat_anims, extra_tex = [], []
    main_files, _ = open_carc(fs['data/KartModelMain.carc'])
    if 'character/common/P_faceanim.nsbtp' in main_files:
        pat = list(parse_nsbtp(
            main_files['character/common/P_faceanim.nsbtp']).values())[0]
        # Front 20: Dry Bones/Shy Guy does not have material P_face in the
        # original (face in the texture main) -- without the material, a
        # animation of face not enters and missing_textures stays 0 (before
        # contava P_face.1/.2 as missing, false alarme).
        mat_names = {mat['name'] for mat in m.materials}
        for mat_name in pat['mats']:
            if mat_name not in mat_names:
                continue
            for tex_name, pltt_name in (nsbtp_at(pat, mat_name, fr)
                                        for fr in range(pat['frames'])):
                if tex_name:
                    extra_tex.append((tex_name, pltt_name))
            def face_fn(fr, tex_idx_of, mat_ds, pat=pat, mat_name=mat_name):
                tex_name, pltt_name = nsbtp_at(pat, mat_name, fr)
                return tex_idx_of(tex_name, pltt_name)
            mat_anims.append(dict(name='face', frames=pat['frames'], kind=0,
                                  entries=[(m.name, mat_name, face_fn)]))
    bundle, info = build_bundle(f'driver_{code}', [(m, 0)], texsets, upscale_mode='small',
                                vertex_nodes=True, extra_tex=extra_tex,
                                anim=dict(node_anims=node_anims,
                                          mat_anims=mat_anims))
    _read, checks = validate_mk2m(bundle, info)
    return dict(bundle=bundle, info=info, checks=checks,
                valid=all(c['ok'] for c in checks), source=carc,
                nodes=[n['name'] for n in m.nodes])

def convert_countdown(fs):
    """Bundle of the count original (countdown.mk2m): count.nsbmd +
    start.nsbmd (Race_us, text in English as a UI of the phase 5) with
    NSBCA+NSBMA of the two and NSBTP of the count (3-2-1). Models: [0]=count,
    [1]=start. Node anims: count(60f)/start(30f); mat anims: count_pat
    (180f), count_col(60f), start_col(30f)."""
    race_files, _ = open_carc(fs['data/Scene/Race.carc'])
    us_files, _ = open_carc(fs['data/Scene/Race_us.carc'])
    specs, texsets = [], []
    models = {}
    for key, files, fname in (('count', race_files, 'count.nsbmd'),
                              ('start', us_files, 'start.nsbmd')):
        ms, emb = parse_nsbmd(files[fname], fname)
        if emb:
            texsets.append(emb)
        models[key] = ms[0]
        specs.append((ms[0], 0))
    node_anims, mat_anims, extra_tex = [], [], []
    for key in ('count', 'start'):
        m = models[key]
        anim = list(parse_nsbca(race_files[key + '.nsbca']).values())[0]
        deltas = []
        for fr in range(anim['frames']):
            world = nsbca_world(anim, m, fr)
            deltas.append([world[n] @ np.linalg.inv(m.node_world[n])
                           if n in m.node_world else np.eye(4)
                           for n in range(len(m.nodes))])
        node_anims.append(dict(name=key, frames=anim['frames'], deltas=deltas))
        col = list(parse_nsbma(race_files[key + '.nsbma']).values())[0]
        for mat_name in col['mats']:
            def col_fn(fr, tex_idx_of, mat_ds, col=col, mat_name=mat_name):
                return nsbma_at(col, mat_name, fr)
            mat_anims.append(dict(name=key + '_col', frames=col['frames'],
                                  kind=2, entries=[(m.name, mat_name, col_fn)]))
    pat = list(parse_nsbtp(race_files['count.nsbtp']).values())[0]
    for mat_name in pat['mats']:
        for fr in range(pat['frames']):
            tex_name, pltt_name = nsbtp_at(pat, mat_name, fr)
            if tex_name:
                extra_tex.append((tex_name, pltt_name))
        def pat_fn(fr, tex_idx_of, mat_ds, pat=pat, mat_name=mat_name):
            tex_name, pltt_name = nsbtp_at(pat, mat_name, fr)
            return tex_idx_of(tex_name, pltt_name)
        mat_anims.append(dict(name='count_pat', frames=pat['frames'], kind=0,
                              entries=[(models['count'].name, mat_name, pat_fn)]))
    bundle, info = build_bundle('countdown', specs, texsets, upscale_mode='small',
                                vertex_nodes=True, extra_tex=extra_tex,
                                anim=dict(node_anims=node_anims,
                                          mat_anims=mat_anims))
    _read, checks = validate_mk2m(bundle, info)
    return dict(bundle=bundle, info=info, checks=checks,
                valid=all(c['ok'] for c in checks))

def convert_lakitu(fs):
    """Bundle of the Lakitu/Jugem (lakitu.mk2m, front 18): jg_main +
    jg_cloud (Race.carc) + lap_final + lap_count (Race_us.carc),
    the same files that CreateJg of the decompilation loads.
    Models: [0]=jg_main [1]=jg_cloud [2]=lap_final [3]=lap_count.
    Mat anims NSBTP: jg_main_pat (3 faces: 0 normal, 1 pescando/
    resgate, 2 flag) and lap_count_pat (lap 2/3/4). Are quads
    billboard texturizados (jg_main 1 tri, cloud/plaquinhas 1-2
    quads): ~27,6 KB of file and ~25,3 KiB of VRAM with
    force_psmt8 (a cloud CT32 custaria +12 KiB of VRAM; quantized
    for 256 colors stays indistinguivel in the size drawn)."""
    race_files, _ = open_carc(fs['data/Scene/Race.carc'])
    us_files, _ = open_carc(fs['data/Scene/Race_us.carc'])
    specs, texsets, models = [], [], {}
    for key, files, fname in (('jg_main', race_files, 'jg_main.nsbmd'),
                              ('jg_cloud', race_files, 'jg_cloud.nsbmd'),
                              ('lap_final', us_files, 'lap_final.nsbmd'),
                              ('lap_count', us_files, 'lap_count.nsbmd')):
        ms, emb = parse_nsbmd(files[fname], fname)
        if emb:
            texsets.append(emb)
        models[key] = ms[0]
        specs.append((ms[0], 0))
    mat_anims, extra_tex = [], []
    for key, files in (('jg_main', race_files), ('lap_count', us_files)):
        pat = list(parse_nsbtp(files[key + '.nsbtp']).values())[0]
        for mat_name in pat['mats']:
            for fr in range(pat['frames']):
                tex_name, pltt_name = nsbtp_at(pat, mat_name, fr)
                if tex_name:
                    extra_tex.append((tex_name, pltt_name))
            def pat_fn(fr, tex_idx_of, mat_ds, pat=pat,
                       mat_name=mat_name):
                tex_name, pltt_name = nsbtp_at(pat, mat_name, fr)
                return tex_idx_of(tex_name, pltt_name)
            mat_anims.append(dict(name=key + '_pat',
                                  frames=pat['frames'], kind=0,
                                  entries=[(models[key].name,
                                            mat_name, pat_fn)]))
    bundle, info = build_bundle('lakitu', specs, texsets,
                                force_psmt8=True, vertex_nodes=True,
                                extra_tex=extra_tex,
                                anim=dict(node_anims=[],
                                          mat_anims=mat_anims))
    _read, checks = validate_mk2m(bundle, info)
    return dict(bundle=bundle, info=info, checks=checks,
                valid=all(c['ok'] for c in checks))

def convert_bullet(fs):
    """Bullet Bill bundle (bullet.mk2m, frente 42): KillerItem
    (KartModelMainA.carc/character/common/) -- the real 3D mesh of
    the transformation (94 tris, 1 node, texcomp texture 128x64 with
    mirror-repeat, 200-frame NSBCA sway animation), the same one the
    user-supplied model (KillerItem.obj) reproduces vertex for
    vertex. It is not the it_killer from MainRace.carc (the 32x32
    billboard quad of the icon). Clean 2x upscale 'small' (same
    pattern as kart/driver/item): 256x128 PSMT8, VRAM footprint
    40,960 B. Origin at the body center (y -0.447..0.483), nose +Z
    like the kart; the runtime lifts the model so its base sits on
    the kart plane."""
    files, _ = open_carc(fs['data/KartModelMainA.carc'])
    base = 'character/common/KillerItem'
    models, _emb = parse_nsbmd(files[base + '.nsbmd'],
                               'KartModelMainA.carc/' + base)
    m = models[0]
    b = files[base + '.nsbtx']
    texsets = [TexSet(b, u32(b, 16),
                      'KartModelMainA.carc/' + base + '.nsbtx')]
    anim = list(parse_nsbca(files[base + '.nsbca']).values())[0]
    deltas = []
    for fr in range(anim['frames']):
        world = nsbca_world(anim, m, fr)
        deltas.append([world[n] @ np.linalg.inv(m.node_world[n])
                       if n in m.node_world else np.eye(4)
                       for n in range(len(m.nodes))])
    bundle, info = build_bundle(
        'bullet', [(m, 0)], texsets, upscale_mode='small',
        vertex_nodes=True,
        anim=dict(node_anims=[dict(name='killer',
                                   frames=anim['frames'],
                                   deltas=deltas)],
                  mat_anims=[]))
    _read, checks = validate_mk2m(bundle, info)
    return dict(bundle=bundle, info=info, checks=checks,
                valid=all(c['ok'] for c in checks))

def course_mat_anims(files, models):
    """Animations of material of the track (course_model[_V].nsbta/.nsbtp) ->
    (anim_dict, extra_tex). Only materials that exist nodes models; frames
    long other (>1200) are sampled with step for fit (sky of
    4800f becomes step 4 = 1200f, same period total)."""
    mat_anims, extra_tex = [], []
    by_name = {m.name: m for m in models}
    for stem in ('course_model', 'course_model_V'):
        model_name = None
        for m in models:
            if m.source.endswith(stem + '.nsbmd'):
                model_name = m.name
        if model_name is None:
            continue
        mat_names = {mat['name'] for mat in by_name[model_name].materials}
        if stem + '.nsbta' in files:
            for anim in parse_nsbta(files[stem + '.nsbta']).values():
                step = 1
                while anim['frames'] // step > 1200:
                    step *= 2
                entries = []
                for mat_name in anim['mats']:
                    if mat_name not in mat_names:
                        continue
                    def srt_fn(fr, tex_idx_of, mat_ds, anim=anim,
                               mat_name=mat_name, step=step):
                        return nsbta_at(anim, mat_name, fr * step)
                    entries.append((model_name, mat_name, srt_fn))
                if entries:
                    mat_anims.append(dict(
                        name=('course_srt' if stem == 'course_model' else 'courseV_srt'), frames=anim['frames'] // step,
                        kind=1, entries=entries))
        if stem + '.nsbtp' in files:
            for pat in parse_nsbtp(files[stem + '.nsbtp']).values():
                entries = []
                for mat_name in pat['mats']:
                    if mat_name not in mat_names:
                        continue
                    for fr in range(pat['frames']):
                        tex_name, pltt_name = nsbtp_at(pat, mat_name, fr)
                        if tex_name:
                            extra_tex.append((tex_name, pltt_name))
                    def pat_fn(fr, tex_idx_of, mat_ds, pat=pat,
                               mat_name=mat_name):
                        tex_name, pltt_name = nsbtp_at(pat, mat_name, fr)
                        return tex_idx_of(tex_name, pltt_name)
                    entries.append((model_name, mat_name, pat_fn))
                if entries:
                    mat_anims.append(dict(name=('course_pat' if stem == 'course_model' else 'courseV_pat'),
                                          frames=pat['frames'], kind=0,
                                          entries=entries))
    if not mat_anims:
        return None, []
    return dict(node_anims=[], mat_anims=mat_anims), extra_tex


# Phase 16 front B: NSBTP cujo frame Is not clock -- and choice fixed by
# instance/kart (decompilation): cow settings[0] (cow.c DrawCow),
# TownMonte random by monte (town_monte.c InitTownMonteObjects),
# car_a/truck_a color of the veiculo, balloon color of the kart (balloon_draw.c).
# Assar as mat_anim faria the main ciclar frame = race.frame % frames
# (all as instances blinking together): stay outer, model draws
# with a texture of the frame 0, as in the phase 15.
MAPOBJ_PAT_STATIC_CHOICE = {'cow', 'TownMonte', 'car_a', 'truck_a',
                            'balloon'}


def mapobj_anims(files, specs, warnings):
    """Animations of the MapObj of the track (MapObj/*.nsbca/.nsbtp/.nsbta/
    .nsbma of the .carc) -> (node_anims, mat_anims, extra_tex,
    vertex_node_ids). Phase 16 front B: before only course_model[_V]
    had animation baked; chandelier/picture/move_tree/sun/bridge/
    PakkunMouth/kanoke_64/water_efct (NSBCA), bound/flipper/kuribo/
    crab/choropu/teresa/ob_pakkun_sf/basabasa/kamome/poo/FireBall/
    shine16 (NSBTP), flipper/RainStar/mkd_ef_burner/mkd_ef_bubble
    (NSBTA) and water_efct (NSBMA) drew static or nor that.
    Convention of name (runtime, scene.c): node_anim = name of the model
    NSBMD (<=15 chars in the record); mat_anim = '<stem>_pat|_srt|_col'.
    NSBCA quantized s16 (phase 11) + vert_nodes only nodes models with
    NSBCA. File without model corresponding (bk_wave.nsbca/.nsbma of the
    Banshee: none Draw loads in the decompilation) becomes warning.
    Format MK2M inalterado (v2 of the phase 6): asset old without these
    animations continues valid, runtime draws static (fallback)."""
    by_stem = {}
    for m, flags in specs:
        if flags & 4 and '/MapObj/' in m.source and \
                m.source.endswith('.nsbmd'):
            by_stem.setdefault(m.source.rsplit('/', 1)[-1][:-6], m)
    node_anims, mat_anims, extra_tex = [], [], []
    vertex_node_ids = set()
    for fname in sorted(files):
        if not fname.startswith('MapObj/'):
            continue
        stem, dot, ext = fname[7:].rpartition('.')
        if ext not in ('nsbca', 'nsbtp', 'nsbta', 'nsbma'):
            continue
        m = by_stem.get(stem)
        if m is None:
            warnings.append(f'{fname}: without model MapObj corresponding, '
                            'animation ignorada')
            continue
        mat_names = {mat['name'] for mat in m.materials}
        try:
            if ext == 'nsbca':
                for aname, a in parse_nsbca(files[fname]).items():
                    deltas = []
                    for fr in range(a['frames']):
                        world = nsbca_world(a, m, fr)
                        deltas.append(
                            [world[n] @ np.linalg.inv(m.node_world[n])
                             if n in m.node_world else np.eye(4)
                             for n in range(len(m.nodes))])
                    node_anims.append(dict(name=m.name,
                                           frames=a['frames'],
                                           deltas=deltas, quantize=True))
                    vertex_node_ids.add(id(m))
            elif ext == 'nsbtp':
                if stem in MAPOBJ_PAT_STATIC_CHOICE:
                    continue
                for pat in parse_nsbtp(files[fname]).values():
                    entries = []
                    for mat_name in pat['mats']:
                        if mat_name not in mat_names:
                            continue
                        for fr in range(pat['frames']):
                            tex_name, pltt_name = nsbtp_at(
                                pat, mat_name, fr)
                            if tex_name:
                                extra_tex.append((tex_name, pltt_name))
                        def pat_fn(fr, tex_idx_of, mat_ds, pat=pat,
                                   mat_name=mat_name):
                            tex_name, pltt_name = nsbtp_at(
                                pat, mat_name, fr)
                            return tex_idx_of(tex_name, pltt_name)
                        entries.append((m.name, mat_name, pat_fn))
                    if entries:
                        mat_anims.append(dict(
                            name=stem[:11] + '_pat', frames=pat['frames'],
                            kind=0, entries=entries))
            elif ext == 'nsbta':
                for a in parse_nsbta(files[fname]).values():
                    entries = []
                    for mat_name in a['mats']:
                        if mat_name not in mat_names:
                            continue
                        def srt_fn(fr, tex_idx_of, mat_ds, a=a,
                                   mat_name=mat_name):
                            return nsbta_at(a, mat_name, fr)
                        entries.append((m.name, mat_name, srt_fn))
                    if entries:
                        mat_anims.append(dict(
                            name=stem[:11] + '_srt', frames=a['frames'],
                            kind=1, entries=entries))
            else:  # nsbma
                for a in parse_nsbma(files[fname]).values():
                    entries = []
                    for mat_name in a['mats']:
                        if mat_name not in mat_names:
                            continue
                        def col_fn(fr, tex_idx_of, mat_ds, a=a,
                                   mat_name=mat_name):
                            return nsbma_at(a, mat_name, fr)
                        entries.append((m.name, mat_name, col_fn))
                    if entries:
                        mat_anims.append(dict(
                            name=stem[:11] + '_col', frames=a['frames'],
                            kind=2, entries=entries))
        except Exception as e:
            warnings.append(f'{fname}: {type(e).__name__}: {e}')
    return node_anims, mat_anims, extra_tex, vertex_node_ids


_grpconf_cache = {}
def _grpconf_tbl(fs):
    """MapObj/grpconf.tbl of the MainRace.carc (phase 17: shape/extents
    of collision of the MapObj). Cache by id(fs) for not reabrir the carc
    in each track; failure becomes b'' (trailer GRP1 empty, runtime falls
    for extents of the KindData) instead of crash a conversion."""
    key = id(fs)
    if key not in _grpconf_cache:
        try:
            files, _ = open_carc(fs['data/MainRace.carc'])
            _grpconf_cache[key] = files.get('MapObj/grpconf.tbl', b'')
        except Exception:
            _grpconf_cache[key] = b''
    return _grpconf_cache[key]

def convert_course(fs, internal, kartparam, charparam):
    """A track complete: bundle MK2M + race MK2R validated.
    MapObj that fail becomes warning (not crashes a track); model main
    or KCL/NKM falhando lifts excecao for the caller registrar a failure."""
    files, narc_size = open_carc(fs[f'data/Course/{internal}.carc'])
    tex_path = f'data/Course/{internal}Tex.carc'
    tex_files, tex_narc = open_carc(fs[tex_path]) if tex_path in fs else ({}, 0)
    specs, texsets, models, warnings = [], [], [], []
    for fname, flags in [('course_model.nsbmd', 0), ('course_model_V.nsbmd', 1)]:
        if fname not in files:
            continue
        try:
            ms, emb = parse_nsbmd(files[fname], f'{internal}.carc/' + fname)
        except Exception as e:
            if fname == 'course_model.nsbmd':
                raise
            warnings.append(f'{fname}: {type(e).__name__}: {e}')
            continue
        if emb:
            texsets.append(emb)
        for m in ms:
            models.append(m); specs.append((m, flags))
    for fname in sorted(files):
        if fname.startswith('MapObj/') and fname.endswith('.nsbmd'):
            try:
                ms, emb = parse_nsbmd(files[fname], f'{internal}.carc/' + fname)
            except Exception as e:
                warnings.append(f'{fname}: {type(e).__name__}: {e}')
                continue
            if emb:
                texsets.append(emb)
            for m in ms:
                models.append(m); specs.append((m, 4))  # bit2 MapObj local
    for fname in sorted(tex_files):
        if fname.endswith('.nsbtx'):
            b = tex_files[fname]
            texsets.append(TexSet(b, u32(b, 16), f'{internal}Tex.carc/' + fname))
    if not specs:
        raise ValueError('none model convertivel')
    anim, extra_tex = course_mat_anims(files, models)
    # Phase 16 front B: animations of the MapObj in the same MK2M v2.
    mo_node, mo_mat, mo_extra, mo_vnodes = mapobj_anims(
        files, specs, warnings)
    if mo_node or mo_mat:
        if anim is None:
            anim = dict(node_anims=[], mat_anims=[])
        anim = dict(node_anims=anim['node_anims'] + mo_node,
                    mat_anims=anim['mat_anims'] + mo_mat)
        extra_tex = list(extra_tex) + mo_extra
    bundle, info = build_bundle(internal, specs, texsets, anim=anim,
                                extra_tex=extra_tex,
                                vertex_nodes=mo_vnodes or False,
                                upscale_mode='detail')
    vram = sum(t['vram_bytes'] for t in info['textures'])
    reduced = False
    if vram > VRAM_TEXTURE_LIMIT and any(t['gs_format'] == 2 for t in info['textures']):
        # CT32 would overflow a VRAM: requantiza everything for PSMT8/PSMT4.
        bundle, info = build_bundle(internal, specs, texsets, force_psmt8=True,
                                    anim=anim, extra_tex=extra_tex,
                                    vertex_nodes=mo_vnodes or False,
                                    upscale_mode='detail')
        vram = sum(t['vram_bytes'] for t in info['textures'])
        reduced = True
    read, checks = validate_mk2m(bundle, info)
    tool_nkms = sorted(f for f in files
                       if f.startswith('MissionRun/mr') and
                       f.endswith('_tool.nkm'))
    race_bin, race_meta = build_race(
        files['course_collision.kcl'], files['course_map.nkm'],
        kartparam, charparam, fase6_course_data(fs, internal),
        spawn_nkm=files[tool_nkms[0]] if tool_nkms else None,
        grpconf=_grpconf_tbl(fs))
    return dict(internal=internal, files=files, tex_files=tex_files,
                narc=narc_size, tex_narc=tex_narc, models=models, specs=specs,
                bundle=bundle, info=info, read=read, checks=checks,
                race_bin=race_bin, race_meta=race_meta, warnings=warnings,
                vram=vram, reduced_psmt8=reduced,
                valid=all(c['ok'] for c in checks))

def _find_in_carcs(carcs, fname, order):
    for carc in order:
        if fname in carcs.get(carc, {}):
            return carc, carcs[carc][fname]
    raise FileNotFoundError(fname)

def _kart_record(carcs, kart_index, order):
    """Record kart_index (224 B) of the kartoffsetdata.bin of the same carc
    of the model of the kart (MainB does not have the file: falls for MainA, that and'
    the record real of the race; the of the KartModelMain and' generico for the
    karts b/c and only' valley for HH_b/c, that only' exist there)."""
    for carc in order:
        if 'kartoffsetdata.bin' in carcs.get(carc, {}):
            data = carcs[carc]['kartoffsetdata.bin']
            return carc, data[kart_index * 224:(kart_index + 1) * 224]
    raise FileNotFoundError('kartoffsetdata.bin')

def _kart_offset(carcs, kart_index, char_index, order=None):
    """mCharacterOffsets[char_index] of the record kart_index of
    kartoffsetdata.bin (224 B/record, fx12), in unit of model.
    Decompilation: KartOffsetData (item_in_use.h), DrawKart
    (kart_draw.c) translada the character by this vector."""
    if order is None:
        order = ['KartModelMainA', 'KartModelMain', 'KartModelMainB']
    _carc, rec = _kart_record(carcs, kart_index, order)
    base = 0x44 + char_index * 12
    return tuple(s32(rec, base + 4 * i) / 4096 for i in range(3))

def _standard_kart_texset(carcs, char_index):
    """TexSet of the kart_MR_a with a palette of the character applied:
    UploadKartAPaletteSlice (karts.c) loads 0x10 B of the slice
    char_index*0x20 of kart/palette/kart_a.NCLR (data after the
    header NCLR/TTLP of 40 B) on as 8 first colors of the
    palette kart_MR_a_pl (material kart_body)."""
    carc, tx = _find_in_carcs(carcs, 'kart/mario/kart_MR_a.nsbtx',
                              ['KartModelMainA', 'KartModelMainB',
                               'KartModelMain'])
    _pc, nclr = _find_in_carcs(carcs, 'kart/palette/kart_a.NCLR',
                               ['KartModelMainA', 'KartModelMainB',
                                'KartModelMain'])
    assert nclr[:4] == b'RLCN' and nclr[16:20] == b'TTLP', nclr[:20]
    ts = TexSet(tx, u32(tx, 16), f'{carc}.carc/kart/mario/kart_MR_a.nsbtx')
    pl_off = ts.palettes['kart_MR_a_pl'][0] * 8
    patched = bytearray(tx)
    patched[ts.pltt_blob + pl_off:ts.pltt_blob + pl_off + 0x10] = \
        nclr[40 + char_index * 0x20:40 + char_index * 0x20 + 0x10]
    return TexSet(bytes(patched), u32(tx, 16),
                  f'{carc}.carc/kart/mario/kart_MR_a.nsbtx'
                  f'+kart_a.NCLR[{char_index}]')

def convert_kart(carcs, folder, code, variant):
    """Character (E_*) + kart + tires round in a bundle MK2M, with
    the offset of the driver (kartoffsetdata.bin) baked in the geometry of the
    E_*.

    Variant a and' always the kart_MR_a (gKartNames of the decompilation):
    for non-Mario the bundle joins kart_MR_a + E_<CODE> with a palette
    kart_a.NCLR and the emblem of the character. Font MainA/MainB (the
    conjuntos of the race) and only' after Main: the Mario/a vinha of the
    Main, cuja geometry and' shifted 0,0625 in z of the record of
    offsets of the race (front 10). HH_b/c not exist in the original
    (Shy Guy = only' Standard, kartIndex 36): generated as before,
    with the offset of the Standard SG for the driver not afundar.

    Tires (front 10): the material kart_tire of the model of the kart are
    CAIXAS with texture of tire -- the LOD of the bots in the DS. O player
    in the original hides a box (SetKartModelTireAlpha alpha 0,
    DrawKarts force mFarFromCamera) and draws the model round
    kart/tire/<mTireName>.nsbmd 4x (front with scale
    mFirstTiresScale, rotation mTireSpinAngle, steering
    mTireTurnAngle in the of the front; DrawKart kart_draw.c). Here a
    box exits of the bundle and the tire round enters baked in the 4
    positions mTireOffsets (>>4), as model own
    kart_tire_<S|M|L> with in the by wheel for the runtime rotate/estercar
    (scene_draw_kart_ex2). Kart of 3 wheels (Zipper front x=0,
    ROB-LGS back x=0): a 2a of the double not enters, equal to the
    original (only' draws if mFirst/mThirdTireX != 0)."""
    char_index = next(i for i, ch in enumerate(CHARACTERS)
                      if ch[0] == folder)
    if folder == 'heyho' and variant in 'bc':
        kart_index = 36
    else:
        kart_index = char_index * 3 + 'abc'.index(variant)
    order = ['KartModelMainA', 'KartModelMainB', 'KartModelMain']
    if variant == 'a' and folder != 'mario':
        wanted = [('kart/mario/kart_MR_a.nsbmd', 'model'),
                  (f'character/{folder}/E_{code}.nsbmd', 'model'),
                  (f'emblem/{code}_emblem.nsbtx', 'tex'),
                  (f'character/{folder}/E_{code}.nsbtx', 'tex')]
    else:
        wanted = [(f'kart/{folder}/kart_{code}_{variant}.nsbmd', 'model'),
                  (f'character/{folder}/E_{code}.nsbmd', 'model'),
                  (f'kart/{folder}/kart_{code}_{variant}.nsbtx', 'tex'),
                  (f'character/{folder}/E_{code}.nsbtx', 'tex')]
    specs, texsets, models, sources = [], [], [], []
    kart_carc = None
    for fname, kind in wanted:
        carc, data = _find_in_carcs(carcs, fname, order)
        sources.append(f'{carc}.carc/{fname}')
        if kind == 'model':
            if kart_carc is None:
                kart_carc = carc
            ms, emb = parse_nsbmd(data, f'{carc}.carc/' + fname)
            if emb:
                texsets.append(emb)
            for m in ms:
                models.append(m); specs.append((m, 0))
        else:
            texsets.append(TexSet(data, u32(data, 16), f'{carc}.carc/' + fname))
    if variant == 'a' and folder != 'mario':
        # emblem of the character first (tex_by_name: 1o wins);
        # after the kart_MR_a with a palette of the character
        std_ts = _standard_kart_texset(carcs, char_index)
        texsets.insert(1, std_ts)
        sources.append(std_ts.source)
    # record of offsets of the same font of the model (MainB -> MainA)
    rec_order = [kart_carc] + [c for c in order if c != kart_carc]
    rec_carc, rec = _kart_record(carcs, kart_index, rec_order)
    offset = tuple(s32(rec, 0x44 + char_index * 12 + 4 * i) / 4096
                   for i in range(3))
    for m in models:
        if m.name.startswith('E_'):
            m.vertex_offset = offset
    # box kart_tire outside (material + texture E_tire_* disappear together)
    kart_model = models[0]
    drop = [i for i, mat in enumerate(kart_model.materials)
            if mat['name'] == 'kart_tire']
    box_tris = 0
    if drop:
        tris_all = model_triangles(kart_model)
        box_tris = sum(1 for mi, _t in tris_all if mi in drop)
        remap = {}
        mats = []
        for i, mat in enumerate(kart_model.materials):
            if i not in drop:
                remap[i] = len(mats); mats.append(mat)
        kart_model.materials = mats
        kart_model.draws = [(remap[mi], shp, mtx, vis, ps, sm, cn)
                            for mi, shp, mtx, vis, ps, sm, cn
                            in kart_model.draws if mi in remap]
    # tire round baked in the positions of the record
    tire_name = rec[:16].split(b'\0')[0].decode()
    front_scale = s32(rec, 16) / 4096
    tire_offs = [tuple(s32(rec, 20 + t * 12 + 4 * j) / 4096 / 16
                       for j in range(3)) for t in range(4)]
    tire_models = []
    for fname, kind in [(f'kart/tire/{tire_name}.nsbmd', 'model'),
                        (f'kart/tire/{tire_name}.nsbtx', 'tex')]:
        carc, data = _find_in_carcs(carcs, fname, rec_order)
        sources.append(f'{carc}.carc/{fname}')
        if kind == 'model':
            ms, emb = parse_nsbmd(data, f'{carc}.carc/' + fname)
            if emb:
                texsets.append(emb)
            tire_models = ms
        else:
            texsets.append(TexSet(data, u32(data, 16),
                                  f'{carc}.carc/' + fname))
    bake = []
    for t, off in enumerate(tire_offs):
        if t in (1, 3) and tire_offs[t - 1][0] == 0:
            continue  # 3 wheels: without a 2a of the double (DrawKart)
        sc = front_scale if t < 2 else 1.0
        bake.append((mat_translate(off) @ mat_scale((sc, sc, sc)), t))
    for m in tire_models:
        m.bake_transforms = bake
        models.append(m); specs.append((m, 0))
    vertex_nodes = {id(m) for m in tire_models}
    bundle, info = build_bundle(f'kart_{code}_{variant}', specs, texsets,
                                vertex_nodes=vertex_nodes,
                                upscale_mode='small')
    vram = sum(t['vram_bytes'] for t in info['textures'])
    if vram > VRAM_TEXTURE_LIMIT and any(t['gs_format'] == 2 for t in info['textures']):
        bundle, info = build_bundle(f'kart_{code}_{variant}', specs, texsets,
                                    force_psmt8=True,
                                    vertex_nodes=vertex_nodes,
                                    upscale_mode='small')
        vram = sum(t['vram_bytes'] for t in info['textures'])
    read, checks = validate_mk2m(bundle, info)
    return dict(bundle=bundle, info=info, read=read, checks=checks,
                models=models, sources=sources, vram=vram,
                driver_offset=offset, kart_index=kart_index,
                tire=dict(name=tire_name, front_scale=front_scale,
                          offsets=tire_offs, wheels=len(bake),
                          box_tris=box_tris, record_carc=rec_carc),
                valid=all(c['ok'] for c in checks))

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('rom', help='.nds file, or .zip containing the .nds')
    ap.add_argument('--output', '--saida', dest='output', default='assets',
                    help='output folder (default assets/)')
    ap.add_argument('--track', '--pista', dest='track', default='cross_course',
                    help='legacy track for track.mk2m/race.mk2r (default cross_course = Figure-8)')
    ap.add_argument('--no-track-audio', '--sem-audio-pistas',
                    dest='no_track_audio', action='store_true',
                    help='do not generate per-SEQ audio/aNNN.mk2a (only the Figure-8 audio.mk2a)')
    ap.add_argument('--essential-only', '--so-essencial',
                    dest='essential_only', action='store_true',
                    help='only 32 tracks + 6 battle arenas + karts (no extras/mission/ceremony)')
    args = ap.parse_args()
    out_dir = Path(args.output); out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / 'tracks').mkdir(exist_ok=True)
    (out_dir / 'karts').mkdir(exist_ok=True)
    (out_dir / 'audio').mkdir(exist_ok=True)
    rom = read_rom(args.rom)
    fs = nitrofs(rom)
    report = dict(rom=dict(size=len(rom), game_code=rom[12:16].decode(),
                           sha1=hashlib.sha1(rom).hexdigest(),
                           nitrofs_files=len(fs)))
    carc_paths = [p for p in fs if p.endswith('.carc')]
    ok = 0
    for p in carc_paths:
        try:
            open_carc(fs[p]); ok += 1
        except Exception:
            pass
    report['carc'] = dict(total=len(carc_paths), decoded_ok=ok,
                          format='LZ77 type 0x10 (header 0x10 + size u24 LE) on NARC '
                                 '(BTAF/BTNF/GMIF)')
    report['courses'] = inventory_courses(fs)
    maina_files, _ = open_carc(fs['data/KartModelMainA.carc'])
    kartparam = maina_files.get('kartphysicalparam.bin', b'')
    charparam = maina_files.get('charphysicalparam.bin', b'')
    carcs = {}
    for carc in ('KartModelMain', 'KartModelMainA', 'KartModelMainB'):
        carcs[carc], _ = open_carc(fs[f'data/{carc}.carc'])
    failures = []
    # ---- track legacy (default cross_course / Figure-8), with cache for reuse
    course_cache = {}
    def get_course(internal):
        if internal not in course_cache:
            course_cache[internal] = convert_course(fs, internal, kartparam, charparam)
        return course_cache[internal]
    pista = args.track
    report['pista_name'] = pista
    town = get_course(pista)
    town_files, town_tex_files = town['files'], town['tex_files']
    report['town'] = dict(
        carc=len(fs[f'data/Course/{pista}.carc']), narc=town['narc'],
        tex_carc=len(fs[f'data/Course/{pista}Tex.carc'])
        if f'data/Course/{pista}Tex.carc' in fs else 0, tex_narc=town['tex_narc'],
        files={n: len(d) for n, d in sorted(town_files.items())},
        tex_files={n: len(d) for n, d in sorted(town_tex_files.items())},
        kcl=parse_kcl(town_files['course_collision.kcl']),
        nkm=parse_nkm(town_files['course_map.nkm']))
    town_bin, town_info, town_read, town_checks = (town['bundle'], town['info'],
                                                   town['read'], town['checks'])
    (out_dir / 'track.mk2m').write_bytes(town_bin)
    (out_dir / f'{pista}.mk2m').write_bytes(town_bin)
    report['town']['models'] = [model_report(m) for m in town['models']]
    report['town']['bundle'] = bundle_report(town_info, town_checks)
    # ---- kart legacy: Mario kart_MR_a + E_MR (= karts/k00.mk2m)
    kart_cache = {}
    def get_kart(folder, code, variant):
        key = (folder, variant)
        if key not in kart_cache:
            kart_cache[key] = convert_kart(carcs, folder, code, variant)
        return kart_cache[key]
    kart = get_kart('mario', 'MR', 'a')
    kart_bin, kart_info, kart_read, kart_checks = (kart['bundle'], kart['info'],
                                                   kart['read'], kart['checks'])
    report['kart'] = dict(carc=len(fs['data/KartModelMain.carc']),
                          num_files=len(carcs['KartModelMain']))
    report['kart']['models'] = [model_report(m) for m in kart['models']]
    (out_dir / 'kart.mk2m').write_bytes(kart_bin)
    report['kart']['bundle'] = bundle_report(kart_info, kart_checks)
    sub_files, _ = open_carc(fs['data/KartModelSub.carc'])
    p_models, _ = parse_nsbmd(sub_files['character/mario/P_MR.nsbmd'],
                              'KartModelSub.carc/character/mario/P_MR.nsbmd')
    report['p_mr_parse_only'] = [model_report(m) for m in p_models]
    # ---- estimates PS2 (track legacy)
    fb = 640 * 448 * 4 * 2; zb = 640 * 448 * 2
    vram_total = 4 * 1024 * 1024
    town_vram = report['town']['bundle']['vram_textures_raw']
    town_vram_page = report['town']['bundle']['vram_textures_page8k']
    kart_vram = report['kart']['bundle']['vram_textures_raw']
    report['ps2'] = dict(
        vram_total=vram_total, framebuffers=fb, zbuffer=zb,
        vram_free_after_fb=vram_total - fb - zb,
        town_textures_vram=town_vram, town_textures_vram_page8k=town_vram_page,
        kart_textures_vram=kart_vram, kart8_textures_vram_upper=kart_vram * 8,
        town_plus_8kart_vram=town_vram + kart_vram * 8,
        ram_town_bundle=len(town_bin), ram_kcl=report['town']['kcl']['size'],
        ram_nkm=report['town']['nkm']['size'], ram_kart_bundle=len(kart_bin),
        ram_kart8_upper=len(kart_bin) * 8,
        tri_town_total=town_info['num_triangles'],
        tri_kart_driver=kart_info['num_triangles'],
        tri_scene_estimate=town_info['num_triangles'] + 8 * kart_info['num_triangles'])
    race_bin, race_meta = town['race_bin'], town['race_meta']
    (out_dir / 'race.mk2r').write_bytes(race_bin)
    report['race'] = race_meta
    def build_audio_budget(seq, include_extras=True, music_loop=True,
                           reserve=None):
        # Stereo 18k->11k; after mono 16k->10k (SEQ long).
        # Phase 16: step 11k stereo before of the mono -- with the jingle
        # of the lap final embedded (+20.256 B), SEQ18/33 (76 s, 12k
        # stereo, slack of 12-13 KB in the phase 15) overflowed by
        # ~8 KB and cairiam for mono 16k; 11k stereo fits and keeps
        # the stereo. Flyover (include_extras=False, without loop, without
        # reserve of voices: voices only go up after, with a track)
        # fits a 18k stereo with slack (~239 KB of SPU2 in the worse).
        for rate, mono in [(18000, 0), (16000, 0), (14000, 0),
                           (12000, 0), (11000, 0), (16000, 1),
                           (14000, 1), (12000, 1), (10000, 1)]:
            blob, meta = audio_sdat.build_audio(
                fs['data/Sound/sound_data.sdat'], music_seq=seq,
                music_rate=rate,
                reserve_bytes=(voice_reserve if reserve is None
                               else reserve),
                music_mono=bool(mono),
                include_extras=include_extras,
                music_loop=music_loop)
            if meta['spu2']['fits']:
                return blob, meta
            print(f'audio SEQ{seq}: {rate}Hz mono={mono} does not fit '
                  f"({meta['spu2']['total']}), trying smaller",
                  flush=True)
        return blob, meta
    _prog(5, 'initial voices and music...')
    # ---- legacy audio (Figure-8, SEQ74) - must not break
    audio_meta = None
    audio_error = None
    audio_bin = None
    voice_rows = []
    voice_reserve = 0
    try:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import audio_sdat
        # voices first (phase 6B): 13 sets, only the 8 of the racers
        # go up for a SPU2; reserve = sum of the 8 sets more heavy
        (out_dir / 'audio').mkdir(exist_ok=True)
        for vs in range(len(audio_sdat.VOICE_SETS)):
            vblob, vmeta = audio_sdat.build_voice_set(
                fs['data/Sound/sound_data.sdat'], vs)
            vname = f'audio/voice{vs:02d}.mk2a'
            (out_dir / vname).write_bytes(vblob)
            voice_rows.append(dict(set=vs, name=audio_sdat.VOICE_SETS[vs],
                                   file=vname, bytes=len(vblob),
                                   spu2_bytes=vmeta['spu2_bytes'],
                                   silent=vmeta['silent']))
            print(f"{vname} {audio_sdat.VOICE_SETS[vs]}: {len(vblob)} B, "
                  f"SPU2 {vmeta['spu2_bytes']} B", flush=True)
        voice_reserve = sum(sorted((r['spu2_bytes'] for r in voice_rows),
                                   reverse=True)[:8])
        print(f'voices: SPU2 reserve (8 sets) {voice_reserve} B', flush=True)
        audio_bin, audio_meta = build_audio_budget(74)
        (out_dir / 'audio.mk2a').write_bytes(audio_bin)
        print(f"audio.mk2a {len(audio_bin)} B, SPU2 "
              f"{audio_meta['spu2']['total']}/{audio_meta['spu2']['limit']} B, "
              f"music SEQ{audio_meta['music']['seq']} "
              f"{audio_meta['music']['total_sec']}s", flush=True)
    except Exception as e:
        audio_error = e
        try:
            (out_dir / 'audio.mk2a').unlink()
        except FileNotFoundError:
            pass
        print(f'ERROR: audio NOT generated ({type(e).__name__}: {e})')
        print('ERROR: the game will run WITHOUT SOUND. Take a photo of this window.')
    report['audio'] = audio_meta
    report['voices'] = voice_rows
    report['voice_reserve_spu2'] = voice_reserve
    # ---- previews of the track legacy (from the binary re-read)
    course_model = town_read['models'][0]
    mn = np.array(course_model['bounds_min']); mx = np.array(course_model['bounds_max'])
    center = (mn + mx) / 2; extent = float((mx - mn).max())
    img = render_preview(town_read, eye=center + np.array([0, extent*0.55, extent*0.95]),
                         target=center, fov_deg=58, size=(960, 672))
    img.save(out_dir / 'preview_track.png')
    img2 = render_preview(town_read, eye=center + np.array([0, extent*1.25, extent*0.18]),
                          target=center, fov_deg=58, size=(960, 672),
                          skip_models=(town_read['models'][1]['name'],) if len(town_read['models']) > 1 else ())
    img2.save(out_dir / 'preview_track_top.png')
    img3 = render_preview(kart_read, eye=(1.35, 0.95, 1.9), target=(0, 0.28, 0.05),
                          fov_deg=45, size=(720, 540))
    img3.save(out_dir / 'preview_kart.png')
    _prog(15, 'tracks...')
    # ---- ALL as tracks
    ids = course_ids()
    track_rows = []
    wanted = [c for c in COURSES
              if not args.essential_only or c[3] in ('race', 'battle')]
    for _pi, (internal, display, cup, kind, sound_row) in enumerate(wanted):
        tid = ids[internal]
        _prog(15 + 30 * _pi / max(1, len(wanted)), f'track {tid} {display}')
        seq = SOUND_ROW_SEQ[sound_row] if sound_row is not None else None
        try:
            r = get_course(internal)
        except Exception as e:
            failures.append(dict(kind='track', id=tid, internal=internal,
                                 name=display, essential=kind in ('race', 'battle'),
                                 error=f'{type(e).__name__}: {e}'))
            print(f'FAILURE track {tid} {internal}: {type(e).__name__}: {e}', flush=True)
            continue
        (out_dir / 'tracks' / f'{tid}.mk2m').write_bytes(r['bundle'])
        (out_dir / 'tracks' / f'{tid}.mk2r').write_bytes(r['race_bin'])
        info, meta = r['info'], r['race_meta']
        row = dict(id=tid, internal=internal, name=display, cup=cup,
                   cup_index=CUP_INDEX[cup], kind=kind,
                   model=f'tracks/{tid}.mk2m', race=f'tracks/{tid}.mk2r',
                   model_bytes=len(r['bundle']), race_bytes=len(r['race_bin']),
                   triangles=info['num_triangles'],
                   textures=len(info['textures']),
                   vram_textures=r['vram'],
                   vram_page8k=sum(((t['vram_bytes'] + 8191) // 8192) * 8192
                                   for t in info['textures']),
                   vram_limit=VRAM_TEXTURE_LIMIT,
                   vram_ok=bool(r['vram'] <= VRAM_TEXTURE_LIMIT),
                   reduced_psmt8=bool(r['reduced_psmt8']),
                   ct32_textures=sum(1 for t in info['textures']
                                     if t['gs_format'] == 2),
                   missing_textures=len(info['missing_textures']),
                   kcl_tris=meta['kcl_tris'], epoi=meta['epoi'],
                   cpoi=meta['cpoi'], obji=meta['obji'], ipoi=meta['ipoi'],
                   spawn=[float(x) for x in meta['spawn']],
                   spawn_yaw_deg=float(meta['spawn_yaw_deg']),
                   audio_seq=seq if seq is not None else 74,
                   audio_seq_fallback=bool(seq is None),
                   valid=bool(r['valid']),
                   checks_ok=sum(c['ok'] for c in r['checks']),
                   checks_total=len(r['checks']),
                   warnings=r['warnings'])
        track_rows.append(row)
        print(f"{tid} {internal} ({display}): model {row['model_bytes']} B, "
              f"{row['triangles']} tri, VRAM tex {row['vram_textures']} B"
              f"{' OVERFLOWS' if not row['vram_ok'] else ''}, "
              f"race {row['race_bytes']} B, valid={row['valid']}", flush=True)
    _prog(45, 'karts...')
    # ---- ALL the characters/karts
    kart_rows = []
    kidx = 0
    _kart_total = sum(len(ch[4]) for ch in CHARACTERS)
    for ci, (folder, code, display, unlockable, variants) in enumerate(CHARACTERS):
        for variant in variants:
            kid = f'k{kidx:02d}'
            _prog(45 + 10 * kidx / max(1, _kart_total), f'kart {kid} {display}')
            kidx += 1
            try:
                r = get_kart(folder, code, variant)
            except Exception as e:
                failures.append(dict(kind='kart', id=kid, internal=folder,
                                     name=f'{display} kart {variant}',
                                     essential=ci < 12,
                                     error=f'{type(e).__name__}: {e}'))
                print(f'FAILURE kart {kid} {folder}/{variant}: '
                      f'{type(e).__name__}: {e}', flush=True)
                continue
            (out_dir / 'karts' / f'{kid}.mk2m').write_bytes(r['bundle'])
            row = dict(id=kid, character_index=ci, character=display,
                       folder=folder, code=code, variant=variant,
                       unlockable=bool(unlockable),
                       model=f'karts/{kid}.mk2m',
                       model_bytes=len(r['bundle']),
                       triangles=r['info']['num_triangles'],
                       textures=len(r['info']['textures']),
                       vram_textures=r['vram'],
                       missing_textures=len(r['info']['missing_textures']),
                       sources=r['sources'], valid=bool(r['valid']),
                       checks_ok=sum(c['ok'] for c in r['checks']),
                       checks_total=len(r['checks']))
            kart_rows.append(row)
            print(f"{kid} {display} kart_{code}_{variant}: "
                  f"{row['model_bytes']} B, {row['triangles']} tri, "
                  f"VRAM tex {row['vram_textures']} B, valid={row['valid']}",
                  flush=True)
    # ---- Standard of the non-Mario (k27-k37, order of the menu) + Shy
    # Guy (k38): kart_MR_a + E_<CODE> + palette/emblem (front 5).
    # Numeracao old k00-k26 preserved; see include/kart_map.h.
    _menu_order = [7, 4, 6, 2, 1, 5, 3, 9, 8, 10, 11, 12]
    for ci in _menu_order:
        folder, code, display, unlockable, _variants = CHARACTERS[ci]
        kid = f'k{kidx:02d}'
        kidx += 1
        try:
            r = get_kart(folder, code, 'a')
        except Exception as e:
            failures.append(dict(kind='kart', id=kid, internal=folder,
                                 name=f'{display} kart a (Standard)',
                                 essential=ci < 12,
                                 error=f'{type(e).__name__}: {e}'))
            print(f'FAILURE kart {kid} {folder}/a: '
                  f'{type(e).__name__}: {e}', flush=True)
            continue
        (out_dir / 'karts' / f'{kid}.mk2m').write_bytes(r['bundle'])
        row = dict(id=kid, character_index=ci, character=display,
                   folder=folder, code=code, variant='a',
                   unlockable=bool(unlockable),
                   model=f'karts/{kid}.mk2m',
                   model_bytes=len(r['bundle']),
                   triangles=r['info']['num_triangles'],
                   textures=len(r['info']['textures']),
                   vram_textures=r['vram'],
                   missing_textures=len(r['info']['missing_textures']),
                   sources=r['sources'], valid=bool(r['valid']),
                   checks_ok=sum(c['ok'] for c in r['checks']),
                   checks_total=len(r['checks']))
        kart_rows.append(row)
        print(f"{kid} {display} Standard (kart_MR_a+{code}): "
              f"{row['model_bytes']} B, {row['triangles']} tri, "
              f"VRAM tex {row['vram_textures']} B, valid={row['valid']}",
              flush=True)
    _prog(55, 'animated drivers...')
    # ---- drivers animated P_* + count original (phase 6 step A)
    (out_dir / 'drivers').mkdir(exist_ok=True)
    driver_rows = []
    for ci, (folder, code, display, unlockable, variants) in enumerate(CHARACTERS):
        try:
            r = convert_driver(fs, folder, code)
            (out_dir / 'drivers' / f'd{ci:02d}.mk2m').write_bytes(r['bundle'])
            row = dict(id=f'd{ci:02d}', character_index=ci, character=display,
                       model=f'drivers/d{ci:02d}.mk2m',
                       model_bytes=len(r['bundle']),
                       triangles=r['info']['num_triangles'],
                       vram_textures=sum(t['vram_bytes']
                                         for t in r['info']['textures']),
                       anim=r['info']['anim'], valid=bool(r['valid']))
            driver_rows.append(row)
            print(f"d{ci:02d} {display} driver P_{code}: {row['model_bytes']} B, "
                  f"valid={row['valid']}", flush=True)
        except Exception as e:
            failures.append(dict(kind='driver', id=f'd{ci:02d}', internal=folder,
                                 name=f'{display} driver', essential=ci < 12,
                                 error=f'{type(e).__name__}: {e}'))
            print(f'FAILURE driver d{ci:02d} {display}: {type(e).__name__}: {e}',
                  flush=True)
    countdown_row = None
    try:
        r = convert_countdown(fs)
        (out_dir / 'countdown.mk2m').write_bytes(r['bundle'])
        countdown_row = dict(model='countdown.mk2m',
                             model_bytes=len(r['bundle']),
                             anim=r['info']['anim'], valid=bool(r['valid']))
        print(f"countdown.mk2m {countdown_row['model_bytes']} B, "
              f"valid={countdown_row['valid']}", flush=True)
    except Exception as e:
        failures.append(dict(kind='countdown', id='countdown', internal='Race',
                             name='count 3-2-1/GO', essential=False,
                             error=f'{type(e).__name__}: {e}'))
        print(f'FAILURE countdown: {type(e).__name__}: {e}', flush=True)
    lakitu_row = None
    try:
        r = convert_lakitu(fs)
        (out_dir / 'lakitu.mk2m').write_bytes(r['bundle'])
        lakitu_row = dict(model='lakitu.mk2m',
                          model_bytes=len(r['bundle']),
                          anim=r['info']['anim'], valid=bool(r['valid']))
        print(f"lakitu.mk2m {lakitu_row['model_bytes']} B, "
              f"valid={lakitu_row['valid']}", flush=True)
    except Exception as e:
        failures.append(dict(kind='lakitu', id='lakitu', internal='Race',
                             name='Lakitu/Jugem', essential=False,
                             error=f'{type(e).__name__}: {e}'))
        print(f'FAILURE lakitu: {type(e).__name__}: {e}', flush=True)
    bullet_row = None
    try:
        r = convert_bullet(fs)
        (out_dir / 'bullet.mk2m').write_bytes(r['bundle'])
        bullet_row = dict(model='bullet.mk2m',
                          model_bytes=len(r['bundle']),
                          anim=r['info']['anim'], valid=bool(r['valid']))
        print(f"bullet.mk2m {bullet_row['model_bytes']} B, "
              f"valid={bullet_row['valid']}", flush=True)
    except Exception as e:
        failures.append(dict(kind='bullet', id='bullet', internal='Race',
                             name='Bullet Bill (KillerItem)',
                             essential=False,
                             error=f'{type(e).__name__}: {e}'))
        print(f'FAILURE bullet: {type(e).__name__}: {e}', flush=True)
    # ---- audio by SEQ (deduplicated), a file by music
    # Phase 15E: SEQ0 title + SEQ1 menus. Phase 16 front A:
    # + SEQ4 options/emblem, SEQ6 records (MK2A complete, equal
    # a000/a001: SFX of menu resident) and flyover SEQ8/9/10/13/14
    # (only music_l/r, without loop and without SFX/voices: a intro not touches
    # SFX, the upload and' short and a track+voices go up in the start).
    # Lap final SEQ62 not becomes a062: jingle embedded
    # sfx_final_lap nodes MK2A complete (see audio_sdat.py).
    audio_rows = []
    audio_by_seq = {}
    if audio_meta is not None:
        seqs = sorted({r['audio_seq'] for r in track_rows}
                      | MENU_AUDIO_SEQS | FLYOVER_AUDIO_SEQS)
        if args.no_track_audio:
            seqs = [74] if 74 in seqs else []
        for _ai, seq in enumerate(seqs):
            fname = f'audio/a{seq:03d}.mk2a'
            _prog(60 + 25 * _ai / max(1, len(seqs)), f'music SEQ{seq}')
            try:
                if seq == 74 and audio_bin is not None:
                    blob, meta = audio_bin, audio_meta
                elif seq in FLYOVER_AUDIO_SEQS:
                    blob, meta = build_audio_budget(
                        seq, include_extras=False, music_loop=False,
                        reserve=0)
                else:
                    blob, meta = build_audio_budget(seq)
                (out_dir / 'audio' / f'a{seq:03d}.mk2a').write_bytes(blob)
                spu = meta.get('spu2', {})
                music = meta.get('music', {})
                role = ('flyover' if seq in FLYOVER_AUDIO_SEQS
                        else 'menu' if seq in MENU_AUDIO_SEQS
                        else 'track')
                row = dict(seq=seq, file=fname, bytes=len(blob),
                           spu2_total=spu.get('total'), spu2_limit=spu.get('limit'),
                           spu2_fits=bool(spu.get('fits')),
                           music_sec=music.get('total_sec'),
                           rate=music.get('rate'),
                           mono=bool(music.get('mono')),
                           loop=bool(music.get('loop', True)),
                           role=role,
                           final_lap=bool(meta.get('final_lap')))
                audio_rows.append(row); audio_by_seq[seq] = row
                print(f"{fname} SEQ{seq}: {row['bytes']} B, SPU2 "
                      f"{row['spu2_total']}/{row['spu2_limit']} "
                      f"fits={row['spu2_fits']}", flush=True)
            except Exception as e:
                failures.append(dict(kind='audio', id=f'a{seq:03d}',
                                     internal=f'SEQ{seq}', name=f'music SEQ{seq}',
                                     essential=False,
                                     error=f'{type(e).__name__}: {e}'))
                print(f'FAILURE audio SEQ{seq}: {type(e).__name__}: {e}', flush=True)
    for r in track_rows:
        a = audio_by_seq.get(r['audio_seq'])
        r['audio'] = a['file'] if a else 'audio.mk2a'
        r['audio_bytes'] = a['bytes'] if a else (len(audio_bin) if audio_bin else 0)
        r['audio_spu2_total'] = a['spu2_total'] if a else None
        r['audio_spu2_fits'] = a['spu2_fits'] if a else None
    totals = dict(
        tracks=len(track_rows), race_tracks=sum(r['kind'] == 'race' for r in track_rows),
        battle_tracks=sum(r['kind'] == 'battle' for r in track_rows),
        karts=len(kart_rows), characters=len({r['character_index'] for r in kart_rows}),
        audio_files=len(audio_rows),
        track_model_bytes=sum(r['model_bytes'] for r in track_rows),
        track_race_bytes=sum(r['race_bytes'] for r in track_rows),
        kart_bytes=sum(r['model_bytes'] for r in kart_rows),
        audio_bytes=sum(r['bytes'] for r in audio_rows),
        vram_over=[r['id'] for r in track_rows if not r['vram_ok']],
        invalid=[r['id'] for r in track_rows + kart_rows if not r['valid']],
        failures=len(failures))
    totals['all_bytes'] = (totals['track_model_bytes'] + totals['track_race_bytes']
                           + totals['kart_bytes'] + totals['audio_bytes'])
    report['all'] = dict(tracks=track_rows, karts=kart_rows, audio=audio_rows,
                         drivers=driver_rows, countdown=countdown_row,
                         failures=failures, totals=totals,
                         vram_texture_limit=VRAM_TEXTURE_LIMIT,
                         naming='tracks/t00-t31 (race), b00-b05 (battle), '
                                'x00-x06 (extras), m00-m03 (mission), c00-c02 '
                                '(ceremony); karts/k00-k38; audio/aNNN.mk2a '
                                'by SEQ; root: track/kart/race/audio legacy')
    _prog(85, 'original menus/HUD (UI)...')
    # ---- UI original of menu/HUD (phase 5, front A): assets/ui/*.mk2u
    # Failure here not crashes tracks/karts/audio: the runtime has fallback
    # clean without UI (primitives), but the error stays in the report/manifest.
    ui_rows = []
    try:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import ui_assets
        ui_rows = ui_assets.generate_ui(fs, out_dir)
    except Exception as e:
        print(f'ERROR: UI not generated ({type(e).__name__}: {e})')
        failures.append(dict(kind='ui', id='ui', internal='ui_assets',
                             name='UI menu/HUD', essential=False,
                             error=f'{type(e).__name__}: {e}'))
    _prog(88, 'original font and text...')
    # ---- font/labels/texts original (phase 6B): font.mk2f
    font_meta = None
    try:
        import font_assets
        font_blob, font_meta = font_assets.build_font(fs, open_carc)
        (out_dir / 'font.mk2f').write_bytes(font_blob)
        print(f"font.mk2f {len(font_blob)} B, {font_meta['strings']} "
              f"BMG strings, {font_meta['labels']} BNLL labels", flush=True)
    except Exception as e:
        print(f'ERROR: font not generated ({type(e).__name__}: {e})')
        failures.append(dict(kind='font', id='font', internal='font_assets',
                             name='font NFTR/BMG/BNLL', essential=False,
                             error=f'{type(e).__name__}: {e}'))
    report['font'] = font_meta
    report['ui'] = [dict(bundle=r['bundle'], file=r['file'],
                         images=r['images'], layouts=r['layouts'],
                         bytes=r['bytes'], vram_unique=r['vram_unique'],
                         warnings=r['warnings']) for r in ui_rows]

    # ---- phase 6 step C: objects of mission, staff ghosts,
    # credits and trophies of the ceremony (assets external of the ROM
    # of the user; nothing of that goes in the package of the game)
    fase6_rows = dict(missions=0, ghosts=0, credits_lines=0, trophies=0)
    try:
        (out_dir / 'missions').mkdir(exist_ok=True)
        for internal, _d, _cup, _kind, _row in COURSES:
            try:
                files, _ = open_carc(fs[f'data/Course/{internal}.carc'])
            except Exception:
                continue
            for fname, data in files.items():
                if fname.startswith('MissionRun/mr') and \
                        fname.endswith('_tool.nkm'):
                    mr = fname.split('/')[-1].replace('_tool.nkm', '')
                    (out_dir / 'missions' / f'{mr}.mk2o').write_bytes(
                        build_mission_objects(data))
                    fase6_rows['missions'] += 1
        (out_dir / 'ghosts').mkdir(exist_ok=True)
        for i in range(32):
            p = f'data/Ghost/ghost_{i:03d}.bin'
            if p in fs:
                (out_dir / 'ghosts' / f'ghost_{i:03d}.bin').write_bytes(fs[p])
                fase6_rows['ghosts'] += 1
        if 'data/Ghost/staff_ghost_time.bin' in fs:
            (out_dir / 'ghosts' / 'staff_ghost_time.bin').write_bytes(
                fs['data/Ghost/staff_ghost_time.bin'])
        # credits: strings UTF-16 of the staffRoll.bmg (English; a ROM
        # European traz other linguas in StaffRoll_*.carc)
        for carc in ('data/Scene/StaffRoll_us.carc',
                     'data/Scene/StaffRoll.carc'):
            if carc not in fs:
                continue
            files, _ = open_carc(fs[carc])
            bmg = files.get('staffRoll.bmg')
            if not bmg:
                continue
            try:
                import font_assets
                strings, _esc = font_assets.parse_bmg(bmg)
                lines = []
                for s in strings:
                    for ln in s.replace('\x01', ' ').splitlines():
                        ln = ''.join(ch for ch in ln
                                     if 32 <= ord(ch) < 127).strip()
                        if len(ln) >= 3 and ln.count('?') * 2 < len(ln):
                            lines.append(ln)
            except Exception:
                text = bmg.decode('utf-16-le', 'ignore')
                lines = [ln.strip() for ln in
                         text.replace('\x00', '\n').splitlines()]
                lines = [ln for ln in lines if len(ln) >= 2 and
                         all(32 <= ord(ch) < 127 for ch in ln)]
            (out_dir / 'credits.txt').write_text(
                '\n'.join(lines) + '\n', encoding='utf-8')
            fase6_rows['credits_lines'] = len(lines)
            break
        # trophies 3D of the ceremony (Result.carc T_*_a/b/c)
        files, _ = open_carc(fs['data/Scene/Result.carc'])
        (out_dir / 'award').mkdir(exist_ok=True)
        for fname in sorted(files):
            if fname.startswith('T_') and fname.endswith('.nsbmd'):
                try:
                    ms, emb = parse_nsbmd(files[fname],
                                          'Result.carc/' + fname)
                    texsets = [emb] if emb else []
                    bundle, _info = build_bundle(
                        fname[:-6], [(m, 0) for m in ms], texsets,
                        upscale_mode='model64')
                    (out_dir / 'award' /
                     (fname[:-6] + '.mk2m')).write_bytes(bundle)
                    fase6_rows['trophies'] += 1
                except Exception as e:
                    failures.append(dict(
                        kind='trophy', id=fname, internal='Result',
                        name=fname, essential=False,
                        error=f'{type(e).__name__}: {e}'))
        # phase 7: models 3D of the objects/bosses of mission
        # (data/MissionRun/*.nsbmd + NSBCA when exists). Kinds
        # checked in the decompilation: 104 coin, 110 portao,
        # 345 sign, 501 boss_donketu, 502 king_ice_donketu,
        # 503 kuriking, 504 bomb_king, 507 iwante, 508 hanachan.
        fase6_rows['mission_models'] = 0
        for fname in sorted(fs):
            if not (fname.startswith('data/MissionRun/') and
                    fname.endswith('.nsbmd')):
                continue
            base = fname.split('/')[-1][:-6]
            try:
                ms, emb = parse_nsbmd(fs[fname], fname)
                texsets = [emb] if emb else []
                anim = None
                ca = fname[:-6] + '.nsbca'
                if ca in fs and len(ms) == 1:
                    # phase 11: ALL as NSBCA of the file, name
                    # original, quantized s16 (runtime chooses by
                    # state: scene_find_boss_anim). Before only a 1a,
                    # name 'anim', float -- 1 animation by boss.
                    m = ms[0]
                    node_anims = []
                    for aname, a in parse_nsbca(fs[ca]).items():
                        deltas = []
                        for fr in range(a['frames']):
                            world = nsbca_world(a, m, fr)
                            deltas.append(
                                [world[n] @ np.linalg.inv(m.node_world[n])
                                 if n in m.node_world else np.eye(4)
                                 for n in range(len(m.nodes))])
                        node_anims.append(dict(
                            name=aname, frames=a['frames'],
                            deltas=deltas, quantize=True))
                    anim = dict(node_anims=node_anims, mat_anims=[])
                bundle, _info = build_bundle(
                    base, [(m, 0) for m in ms], texsets,
                    anim=anim, vertex_nodes=anim is not None,
                    upscale_mode='model64')
                (out_dir / 'missions' /
                 f'model_{base}.mk2m').write_bytes(bundle)
                fase6_rows['mission_models'] += 1
            except Exception as e:
                failures.append(dict(
                    kind='mission_model', id=base,
                    internal='MissionRun', name=base,
                    essential=False,
                    error=f'{type(e).__name__}: {e}'))
        # phase 8: camera original of the ceremony (CAME of the Award),
        # box of mission (box+question of the MainRace.carc; the OBJI
        # 11 of the mrNN_tool and a box destrutivel/coletavel) and
        # .prm of the bosses (parametros raw, as the ghosts).
        fase6_rows['award_cam'] = 0
        try:
            afiles, _ = open_carc(fs['data/Course/Award.carc'])
            (out_dir / 'award' / 'award_cam.mk2c').write_bytes(
                build_award_cam(afiles['course_map.nkm']))
            fase6_rows['award_cam'] = 1
        except Exception as e:
            failures.append(dict(
                kind='award_cam', id='award_cam', internal='Award',
                name='award_cam', essential=False,
                error=f'{type(e).__name__}: {e}'))
        fase6_rows['mission_box'] = 0
        try:
            mfiles, _ = open_carc(fs['data/MainRace.carc'])
            specs, texsets = [], []
            for fname in ('MapObj/box.nsbmd',
                          'MapObj/question.nsbmd'):
                ms, emb = parse_nsbmd(mfiles[fname],
                                      'MainRace.carc/' + fname)
                specs += [(m, 0) for m in ms]
                if emb:
                    texsets.append(emb)
            bundle, _info = build_bundle('itembox', specs, texsets, upscale_mode='small')
            (out_dir / 'missions' /
             'model_itembox.mk2m').write_bytes(bundle)
            fase6_rows['mission_box'] = 1
            # front 16: bundle single of the items (items.mk2m) --
            # it_* (quads BB original), koura_w (mesh 3D of the azul),
            # box/question and it_bomb_b (2a texture of the NSBTP, flash
            # of the fuse). Order/names = ITM_* of the main.c. Measured:
            # 17 models, 86 tris, 17 textures PSMT4 exact,
            # ~21 KB of file, ~15,1 KB of VRAM allocated.
            ispecs, itexsets = [], []
            for fname in ('Item/it_koura_g.nsbmd',
                          'Item/it_koura_r.nsbmd',
                          'Item/it_banana.nsbmd',
                          'Item/it_f_box.nsbmd',
                          'Item/it_kinoko.nsbmd',
                          'Item/it_kinoko_p.nsbmd',
                          'Item/it_bomb.nsbmd',
                          'Item/koura_w.nsbmd',
                          'Item/it_koura_w.nsbmd',
                          'Item/it_star.nsbmd',
                          'Item/it_thunder.nsbmd',
                          'Item/it_gesso.nsbmd',
                          'Item/it_teresa.nsbmd',
                          'Item/it_killer.nsbmd',
                          'MapObj/box.nsbmd',
                          'MapObj/question.nsbmd'):
                ms, emb = parse_nsbmd(mfiles[fname],
                                      'MainRace.carc/' + fname)
                if emb:
                    itexsets.append(emb)
                for m in ms:
                    ispecs.append((m, 0))
                if fname == 'Item/it_bomb.nsbmd':
                    ms2, _e2 = parse_nsbmd(mfiles[fname],
                                           'MainRace.carc/' + fname)
                    m2 = ms2[0]
                    m2.name = 'it_bomb_b'
                    for mat in m2.materials:
                        mat['tex_name'] = 'it_bomb.2'
                        mat['pltt_name'] = 'it_bomb.2_pl'
                    ispecs.append((m2, 0))
            ibundle, _iinfo = build_bundle('items', ispecs, itexsets, upscale_mode='small')
            (out_dir / 'items.mk2m').write_bytes(ibundle)
            fase6_rows['items_bundle'] = 1
        except Exception as e:
            failures.append(dict(
                kind='mission_box', id='itembox',
                internal='MainRace', name='itembox',
                essential=False,
                error=f'{type(e).__name__}: {e}'))
        fase6_rows['boss_prm'] = 0
        for fname in sorted(fs):
            if fname.startswith('data/MissionRun/') and \
                    fname.endswith('.prm'):
                (out_dir / 'missions' /
                 ('boss_' + fname.split('/')[-1])).write_bytes(
                     fs[fname])
                fase6_rows['boss_prm'] += 1
        print(f"phase6: {fase6_rows['missions']} mission mk2o, "
              f"{fase6_rows['ghosts']} staff ghosts, "
              f"{fase6_rows['credits_lines']} credit lines, "
              f"{fase6_rows['trophies']} trophies, "
              f"{fase6_rows.get('mission_models', 0)} mission models",
              flush=True)
    except Exception as e:
        print(f'ERROR: assets phase 6 not generated ({type(e).__name__}: {e})')
        failures.append(dict(kind='fase6', id='fase6', internal='fase6',
                             name='missions/ghosts/credits/trophies',
                             essential=False,
                             error=f'{type(e).__name__}: {e}'))
    report['fase6'] = fase6_rows
    # ---- manifest.txt: keys legacy first (runtime current), after everything
    ktps = report['town']['nkm'].get('ktps') or []
    spawn_lines = []
    if ktps:
        pos = ktps[0]['pos']
        raw = bytes.fromhex(ktps[0]['raw'])
        yaw_deg = s32(raw, 16) / 4096.0
        spawn_lines = [
            f'spawn_x={pos[0] / 16.0:.4f}',
            f'spawn_y={pos[1] / 16.0:.4f}',
            f'spawn_z={pos[2] / 16.0:.4f}',
            f'spawn_yaw_deg={yaw_deg:.2f}',
        ]
    manifest = [
        '# MKDS-PS2 assets - generated by converter.py from the user ROM',
        '# Paths relative to assets/ (runtime prefixes host:assets/ or mass:/MKDSPS2/assets/)',
        f'pista={pista}',
        'track=track.mk2m',
        f'track_bytes={len(town_bin)}',
        f'track_triangles={town_info["num_triangles"]}',
        f'track_textures={len(town_info["textures"])}',
        f'track_vram_textures={report["town"]["bundle"]["vram_textures_raw"]}',
        'kart=kart.mk2m',
        f'kart_bytes={len(kart_bin)}',
        f'kart_triangles={kart_info["num_triangles"]}',
        f'kart_textures={len(kart_info["textures"])}',
        f'kart_vram_textures={report["kart"]["bundle"]["vram_textures_raw"]}',
        'formato=MK2M v1 + MK2R v2 + MK2A v1',
        'audio=audio.mk2a' if audio_meta else 'audio=AUSENTE',
        'race=race.mk2r',
        f'race_bytes={len(race_bin)}',
        f"race_kcl_tris={race_meta['kcl_tris']}",
    ] + spawn_lines + [
        '# --- all tracks/karts/audio (new runtime reads from here) ---',
        'naming=tracks/t00-t31 race (8 cups x4), tracks/b00-b05 battle, '
        'tracks/x00-x06 extras, tracks/m00-m03 mission, tracks/c00-c02 ceremony, '
        'karts/k00-k38, audio/aNNN.mk2a by SEQ of the SDAT (a by time in the SPU2)',
        f'vram_texture_limit={VRAM_TEXTURE_LIMIT}',
        f'tracks_count={len(track_rows)}',
        f'karts_count={len(kart_rows)}',
        f'drivers_count={len(driver_rows)}',
        f"countdown={'countdown.mk2m' if countdown_row else 'AUSENTE'}",
        f"lakitu={'lakitu.mk2m' if lakitu_row else 'AUSENTE'}",
        f"bullet={'bullet.mk2m' if bullet_row else 'AUSENTE'}",
        f'audio_count={len(audio_rows)}',
        'menu_audio_title=' + ('audio/a000.mk2a'
                               if 0 in audio_by_seq else 'AUSENTE'),
        'menu_audio_select=' + ('audio/a001.mk2a'
                                if 1 in audio_by_seq else 'AUSENTE'),
        'menu_audio_options=' + ('audio/a004.mk2a'
                                 if 4 in audio_by_seq else 'AUSENTE'),
        'menu_audio_records=' + ('audio/a006.mk2a'
                                 if 6 in audio_by_seq else 'AUSENTE'),
        'flyover_audio=' + (','.join(
            f'a{s:03d}' for s in sorted(FLYOVER_AUDIO_SEQS)
            if s in audio_by_seq) or 'AUSENTE'),
        'final_lap_seq=62 (jingle sfx_final_lap embedded nodes '
        'MK2A of track/menu, without a062)',
        f'failures_count={len(failures)}',
        f"fase6_missions={fase6_rows['missions']}",
        f"fase6_ghosts={fase6_rows['ghosts']}",
        f"fase6_credits_lines={fase6_rows['credits_lines']}",
        f"fase6_trophies={fase6_rows['trophies']}",
        'formato_race=MK2R v3 (section F6 + trailers FOG1/GHO1/FX14/EPA1/GRP1/NKM1: params raw, respawn slot, KTPC, settings OBJI, PATH/POIT, KCL/KTPS/KTPJ/CPOI raw fx12 world, EPAT, grpconf, CPAT/IPAT/AREA/IPOI_X)',
    ]
    for i, r in enumerate(track_rows):
        p = f'track.{i:03d}.'
        manifest += [
            p + f"id={r['id']}", p + f"internal={r['internal']}",
            p + f"name={r['name']}", p + f"cup={r['cup']}",
            p + f"cup_index={r['cup_index']}", p + f"kind={r['kind']}",
            p + f"model={r['model']}", p + f"race={r['race']}",
            p + f"model_bytes={r['model_bytes']}",
            p + f"race_bytes={r['race_bytes']}",
            p + f"triangles={r['triangles']}",
            p + f"textures={r['textures']}",
            p + f"vram_textures={r['vram_textures']}",
            p + f"vram_page8k={r['vram_page8k']}",
            p + f"vram_ok={int(r['vram_ok'])}",
            p + f"reduced_psmt8={int(r['reduced_psmt8'])}",
            p + f"missing_textures={r['missing_textures']}",
            p + f"kcl_tris={r['kcl_tris']}",
            p + f"spawn_x={r['spawn'][0]:.4f}",
            p + f"spawn_y={r['spawn'][1]:.4f}",
            p + f"spawn_z={r['spawn'][2]:.4f}",
            p + f"spawn_yaw_deg={r['spawn_yaw_deg']:.2f}",
            p + f"audio={r['audio']}", p + f"audio_seq={r['audio_seq']}",
            p + f"audio_seq_fallback={int(r['audio_seq_fallback'])}",
            p + f"audio_bytes={r['audio_bytes']}",
            p + f"audio_spu2_total={r['audio_spu2_total']}",
            p + f"valid={int(r['valid'])}",
        ]
    for i, r in enumerate(kart_rows):
        p = f'kart.{i:03d}.'
        manifest += [
            p + f"id={r['id']}",
            p + f"character_index={r['character_index']}",
            p + f"character={r['character']}", p + f"folder={r['folder']}",
            p + f"code={r['code']}", p + f"variant={r['variant']}",
            p + f"unlockable={int(r['unlockable'])}",
            p + f"model={r['model']}", p + f"model_bytes={r['model_bytes']}",
            p + f"triangles={r['triangles']}",
            p + f"textures={r['textures']}",
            p + f"vram_textures={r['vram_textures']}",
            p + f"missing_textures={r['missing_textures']}",
            p + f"valid={int(r['valid'])}",
        ]
    for i, r in enumerate(audio_rows):
        p = f'audio.{i:03d}.'
        manifest += [
            p + f"seq={r['seq']}", p + f"file={r['file']}",
            p + f"bytes={r['bytes']}", p + f"spu2_total={r['spu2_total']}",
            p + f"spu2_limit={r['spu2_limit']}",
            p + f"spu2_fits={int(r['spu2_fits'])}",
            p + f"music_sec={r['music_sec']}", p + f"rate={r['rate']}",
            p + f"mono={int(r.get('mono', False))}",
            p + f"loop={int(r.get('loop', True))}",
            p + f"role={r.get('role', 'track')}",
            p + f"final_lap={int(r.get('final_lap', False))}",
        ]
    for i, f in enumerate(failures):
        p = f'failure.{i:03d}.'
        manifest += [p + f"kind={f['kind']}", p + f"id={f['id']}",
                     p + f"internal={f['internal']}", p + f"name={f['name']}",
                     p + f"error={f['error']}"]
    manifest += [f'ui_count={len(ui_rows)}']
    for i, r in enumerate(ui_rows):
        p = f'ui.{i:03d}.'
        manifest += [p + f"bundle={r['bundle']}", p + f"file={r['file']}",
                     p + f"images={r['images']}",
                     p + f"layouts={r['layouts']}",
                     p + f"bytes={r['bytes']}",
                     p + f"vram_unique={r['vram_unique']}"]
    manifest += [f'voice_count={len(voice_rows)}',
                 f'voice_reserve_spu2={voice_reserve}',
                 'font=font.mk2f' if font_meta else 'font=AUSENTE']
    for r in voice_rows:
        p = f"voice.{r['set']:02d}."
        manifest += [p + f"name={r['name']}", p + f"file={r['file']}",
                     p + f"bytes={r['bytes']}",
                     p + f"spu2_bytes={r['spu2_bytes']}"]
    (out_dir / 'manifest.txt').write_text('\n'.join(manifest) + '\n', encoding='utf-8')
    (out_dir / 'relatorio.json').write_text(json.dumps(report, indent=1, ensure_ascii=False))
    (out_dir / 'relatorio.md').write_text(render_md(report), encoding='utf-8')
    print(f"track.mk2m ({pista}) {len(town_bin)} B, kart.mk2m {len(kart_bin)} B, "
          f"race.mk2r {len(race_bin)} B, manifest.txt")
    print(f"track validation: {all(c['ok'] for c in town_checks)} "
          f"({sum(c['ok'] for c in town_checks)}/{len(town_checks)}), "
          f"kart: {all(c['ok'] for c in kart_checks)} "
          f"({sum(c['ok'] for c in kart_checks)}/{len(kart_checks)})")
    _prog(100, 'ready')
    print(f"TOTAL: {totals['race_tracks']} race tracks, "
          f"{totals['battle_tracks']} battle arenas, {totals['tracks']} tracks in total, "
          f"{totals['karts']} karts ({totals['characters']} characters), "
          f"{totals['audio_files']} audio files; {totals['all_bytes']} B in total; "
          f"failures={totals['failures']}, vram_over={totals['vram_over']}, "
          f"invalid={totals['invalid']}")
    print(f'reports and previews in {out_dir}/')
    if audio_error is not None:
        print('ERROR: assets generated WITHOUT audio.mk2a (track/kart/race OK).')
        sys.exit(2)
    if not (out_dir / 'audio.mk2a').is_file() or \
            (out_dir / 'audio.mk2a').stat().st_size == 0:
        print('ERROR: audio.mk2a absent or empty after the conversion.')
        sys.exit(2)
    essential_fail = [f for f in failures if f.get('essential')]
    if essential_fail:
        print(f"ERROR: {len(essential_fail)} essential failure(s): "
              + ', '.join(f"{f['id']} {f['internal']}" for f in essential_fail))
        sys.exit(3)


def render_md(r):
    L = []
    a = L.append
    a(f"# Phase 1 MKDS-PS2 — extractor/converter: real measurements ({r['pista_name']} + Mario kart)\n")
    a(f"ROM: {fmt(r['rom']['size'])} B, code {r['rom']['game_code']}, "
      f"SHA-1 `{r['rom']['sha1']}`, {r['rom']['nitrofs_files']} files in the NitroFS.\n")
    a('## 1. Format .carc and inventory of tracks\n')
    a(f"`.carc` = **{r['carc']['format']}**. Decoded with success: "
      f"**{r['carc']['decoded_ok']}/{r['carc']['total']}** files .carc of the ROM "
      f"(size of the NARC matches with the header in all).\n")
    courses = [c for c in r['courses'] if 'error' not in c]
    a(f"Tracks/arenas in `data/Course/` (without the `*Tex.carc`): **{len(courses)}**. "
      f"Each a has `course_model.nsbmd` (+ `_V` skybox in the majority), "
      f"`course_collision.kcl`, `course_map.nkm` and models `MapObj/*.nsbmd` "
      f"(with TEX0 embedded); as textures of the track stay in the `*Tex.carc` irmão "
      f"(`course_model.nsbtx` + `_V.nsbtx` + minimap 2D NCGR/NCLR/NSCR).\n")
    a('| track | .carc | NARC | Tex.carc | course_model | _V | KCL | NKM | MapObj |')
    a('|---|---:|---:|---:|---:|---:|---:|---:|---:|')
    for c in sorted(courses, key=lambda x: x['carc']):
        a(f"| {c['course']} | {fmt(c['carc'])} | {fmt(c['narc'])} | "
          f"{fmt(c['tex_carc']) if c['tex_carc'] else '—'} | {fmt(c['course_model'])} | "
          f"{fmt(c['course_model_V'])} | {fmt(c['kcl'])} | {fmt(c['nkm'])} | {c['mapobj_models']} |")
    t = r['town']
    a(f"\n## 2. Track chosen: {r['pista_name']}\n")
    a(f"`{r['pista_name']}.carc` {fmt(t['carc'])} B → NARC {fmt(t['narc'])} B; "
      f"`{r['pista_name']}Tex.carc` {fmt(t['tex_carc'])} B → NARC {fmt(t['tex_narc'])} B.\n")
    a('Files inside of the two .carc:\n')
    for n, s in t['files'].items(): a(f'- `{n}` — {fmt(s)} B')
    for n, s in t['tex_files'].items(): a(f'- (Tex) `{n}` — {fmt(s)} B')
    k = t['kcl']
    a(f"\nKCL: {fmt(k['size'])} B, {fmt(k['num_positions'])} positions, "
      f"{fmt(k['num_triangles'])} triangles of collision (prisms of 16 B), "
      f"octree {fmt(k['octree_bytes'])} B; bounds X[{k['bounds_min'][0]:.0f}..{k['bounds_max'][0]:.0f}] "
      f"Y[{k['bounds_min'][1]:.0f}..{k['bounds_max'][1]:.0f}] Z[{k['bounds_min'][2]:.0f}..{k['bounds_max'][2]:.0f}] "
      f"(units of world of the game).")
    nkm = t['nkm']
    a(f"\nNKM: {fmt(nkm['size'])} B, version {hex(nkm['version'])}, header {nkm['header_size']} B, "
      f"offsets of section relative to the end of the header. Sections:")
    for name, s in nkm['sections'].items():
        if s['present']:
            a(f"- {name}: @{s['offset']} size {fmt(s['size'])} B"
              + (f", {s['count']} records of {s['record_size']} B" if s['count'] else ''))
        else:
            a(f"- {name}: absent/empty ({s['size']} B)")
    if nkm.get('ktps'):
        a(f"\nKTPS (position of start of the player): pos {nkm['ktps'][0]['pos']} "
          f"(units of world), record raw `{nkm['ktps'][0]['raw']}`; "
          f"KTP2: {nkm['ktp2'][0]['pos'] if nkm.get('ktp2') else '—'}; "
          f"KTPJ: {nkm.get('ktpj_count')} points of respawn.")
    for title, models in (('Models of the track', t['models']),
                          ('Kart + character', r['kart']['models'])):
        a(f'\n## {title}\n')
        a('| model | NSBMD | nodes | mats | shapes | posScale | vertices hdr/parse | tri+quad hdr/parse | triangles output | bounds (units. model) |')
        a('|---|---:|---:|---:|---:|---:|---|---|---:|---|')
        for m in models:
            a(f"| {m['name']} | {fmt(m['nsbmd_size'])} | {m['nodes']} | {m['materials']} | "
              f"{m['shapes']} | {m['pos_scale']:g} | {m['hdr']['verts']}/{m['parsed']['verts']} | "
              f"{m['hdr']['tri']}+{m['hdr']['quad']}/{m['parsed']['tri']}+{m['parsed']['quad']} | "
              f"{fmt(m['triangles_out'])} | "
              f"X[{m['bounds_min'][0]:.2f}..{m['bounds_max'][0]:.2f}] "
              f"Y[{m['bounds_min'][1]:.2f}..{m['bounds_max'][1]:.2f}] "
              f"Z[{m['bounds_min'][2]:.2f}..{m['bounds_max'][2]:.2f}] |")
    for bundle_name, bundle in (('track.mk2m', t['bundle']), ('kart.mk2m', r['kart']['bundle'])):
        a(f"\n## Bundle {bundle_name}: {fmt(bundle['file_size'])} B ({kib(bundle['file_size'])})\n")
        a(f"Models {bundle['num_models']}, materials {bundle['num_materials']}, "
          f"batches {bundle['num_batches']}, textures {bundle['num_textures']}, "
          f"vertices (soup) {fmt(bundle['num_vertices'])}, triangles {fmt(bundle['num_triangles'])}. "
          f"Sections: " + ', '.join(f"{k} {fmt(v)} B" for k, v in bundle['section_sizes'].items()) + '.')
        a(f"UV final: U[{bundle['uv_range'][0]:.3f}..{bundle['uv_range'][1]:.3f}] "
          f"V[{bundle['uv_range'][2]:.3f}..{bundle['uv_range'][3]:.3f}] "
          f"(after shift by períodos whole by triangle; fits in the s16 4.12 ±8).")
        if bundle['missing_textures']:
            a(f"Textures no found: {bundle['missing_textures']}")
        a('\n| texture | dim | DS | GS | colors únicas→palette | exact | MAE | data | CLUT | VRAM |')
        a('|---|---|---|---|---|---|---:|---:|---:|---:|')
        for x in bundle['textures']:
            a(f"| {x['name']} | {x['w']}x{x['h']} | {x['ds_format_name']} | {x['gs_format']} | "
              f"{x['unique_colors']}→{x['palette_colors']} | {'yes' if x['exact'] else 'no'} | "
              f"{x['mae']:.2f} | {fmt(x['data_bytes'])} | {fmt(x['clut_bytes'])} | {fmt(x['vram_bytes'])} |")
        a(f"\nVRAM of textures: **{fmt(bundle['vram_textures_raw'])} B** ({kib(bundle['vram_textures_raw'])}); "
          f"if each texture+CLUT fosse allocated in pages of 8 KiB: {fmt(bundle['vram_textures_page8k'])} B.")
        fails = [c for c in bundle['validation'] if not c['ok']]
        a(f"Validation re-reading the binary: **{len(bundle['validation']) - len(fails)}/"
          f"{len(bundle['validation'])} checks OK**" +
          ('' if not fails else f"; FAILURES: {fails}"))
    p = r['ps2']
    a('\n## Estimates PS2 (640x448i)\n')
    a(f"- VRAM total {fmt(p['vram_total'])} B; framebuffers CT32x2 {fmt(p['framebuffers'])} B; "
      f"Z16 {fmt(p['zbuffer'])} B; leftover **{fmt(p['vram_free_after_fb'])} B** "
      f"({kib(p['vram_free_after_fb'])}) before fonts/reserve.")
    a(f"- Textures of the track {fmt(p['town_textures_vram'])} B + 8 karts/characters "
      f"(limit upper 8x the bundle of the Mario: {fmt(p['kart8_textures_vram_upper'])} B) = "
      f"**{fmt(p['town_plus_8kart_vram'])} B** — fits loose in the leftover, same with "
      f"pages of 8 KiB by texture of the track ({fmt(p['town_textures_vram_page8k'])} B).")
    a(f"- RAM: bundle of the track {fmt(p['ram_town_bundle'])} B + KCL raw {fmt(p['ram_kcl'])} B + "
      f"NKM raw {fmt(p['ram_nkm'])} B; kart+character {fmt(p['ram_kart_bundle'])} B "
      f"(x8 = {fmt(p['ram_kart8_upper'])} B). Everything very below of the orçamentos "
      f"(track ~6 MB, karts ~4 MB of the doc of arquitetura).")
    a(f"- Triangles/frame (estimate): track+skybox+MapObj (1 instance of each) "
      f"{fmt(p['tri_town_total'])} + 8x(kart+character) {fmt(8 * p['tri_kart_driver'])} = "
      f"**{fmt(p['tri_scene_estimate'])}** — trivial for VU1/GS a 60 fps; "
      f"**no needs LOD, cut nor streaming** for geometry/texture in this track. "
      f"O gargalo of the port é logic/physics/áudio, no rendering.")
    a('\n## Limitations / no parsed\n')
    a('- Animations NSBCA/NSBTA/NSBTP/NSBMA converted since a phase 6 (drivers, tracks, bosses); '
      'textures animadas (water, sky, TownMonte ob_Tmonte.2/.3 via NSBTP) stay '
      'static in the frame 0 of the material.')
    a('- Character of the player P_MR: parsed (7 nodes, counts match), but '
      'no converted — uses skinning by envelope (commands of matrix inside of the '
      'display list + evpMtx section), which the converter does not apply yet. The E_MR '
      '(character of the opponents, 1 node) was converted.')
    a('- MapObj converted in space local with flag bit2 (runtime no draws); '
      'posicionamento/instâncias vêm of the OBJI of the NKM and are logic of the game (phase 2).')
    a('- Lighting DS (lights direcionais/toon) no baked: normal, color of the '
      'vertex, diffuse/ambient and bitmask of lights go in the binary for the loader '
      'do simple lighting; the preview uses only texture x vertex color.')
    a('- Scale model→world: positions exit in units of model '
      '(raw/4096*posScale). Comparing bounds of the model with the KCL, the runtime '
      'seems apply ~16x (Luigi Circuit bate exact nodes 3 axes; in the town the '
      'KCL if extends beyond of the model visual). Confirm in the code of the game '
      'before fixar a constant.')
    a('- Minimap 2D (NCGR/NCLR/NSCR), HUD, items and áudio SDAT outside of the escopo '
      'of this phase.')
    if 'all' in r:
        al = r['all']; tot = al['totals']
        a(f"\n## All as tracks/karts/audio\n")
        a(f"{tot['race_tracks']} tracks of race + {tot['battle_tracks']} battles "
          f"({tot['tracks']} in the total), {tot['karts']} karts of "
          f"{tot['characters']} characters, {tot['audio_files']} files of audio "
          f"by SEQ; sum {fmt(tot['all_bytes'])} B. Limit of VRAM of textures "
          f"by track: {fmt(al['vram_texture_limit'])} B; overflow: "
          f"{tot['vram_over'] or 'none'}; invalid: {tot['invalid'] or 'none'}; "
          f"failures: {tot['failures']}.\n")
        a('| id | track | cup | model | tri | VRAM tex | race | audio SEQ | valid |')
        a('|---|---|---|---:|---:|---:|---:|---:|---|')
        for t in al['tracks']:
            a(f"| {t['id']} | {t['name']} ({t['internal']}) | {t['cup']} | "
              f"{fmt(t['model_bytes'])} | {fmt(t['triangles'])} | "
              f"{fmt(t['vram_textures'])}{' OVERFLOWS' if not t['vram_ok'] else ''} | "
              f"{fmt(t['race_bytes'])} | {t['audio_seq']} | {t['valid']} |")
        a('\n| id | character | kart | bytes | tri | VRAM tex | valid |')
        a('|---|---|---|---:|---:|---:|---|')
        for k in al['karts']:
            a(f"| {k['id']} | {k['character']} | kart_{k['code']}_{k['variant']} | "
              f"{fmt(k['model_bytes'])} | {fmt(k['triangles'])} | "
              f"{fmt(k['vram_textures'])} | {k['valid']} |")
        a('\n| audio | SEQ | bytes | SPU2 | fits | seg | Hz |')
        a('|---|---:|---:|---:|---|---:|---:|')
        for x in al['audio']:
            a(f"| {x['file']} | {x['seq']} | {fmt(x['bytes'])} | "
              f"{fmt(x['spu2_total'] or 0)}/{fmt(x['spu2_limit'] or 0)} | "
              f"{x['spu2_fits']} | {x['music_sec']} | {x['rate']} |")
        for f in al['failures']:
            a(f"- FAILURE {f['kind']} {f['id']} {f['internal']} ({f['name']}): {f['error']}")
    return '\n'.join(L) + '\n'

if __name__ == '__main__':
    main()
