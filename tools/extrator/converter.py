#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
converter.py - MKDS-PS2: NSBMD/NSBTX -> MK2M + KCL/NKM -> MK2R (todas as pistas/karts)

Le a ROM .nds (ou .zip contendo o .nds) do proprio usuario, abre os .carc
(LZ77 tipo 0x10 sobre NARC), parseia NSBMD (MDL0/SBC/display lists GX) e
NSBTX (TEX0), decodifica as texturas DS (formatos 1,2,3,4,5 texcomp,A5I3,
direct), converte para PSMT8/PSMT4/CT32 do GS (CT32 sem perda quando >256 cores) e gera:
  - track.mk2m / kart.mk2m / race.mk2r / audio.mk2a / manifest.txt (legado,
    Figure-8 + Mario) + tracks/tNN|bNN|xNN|mNN|cNN.mk2m/.mk2r (32 corrida +
    6 batalha + extras/mission/cerimonia), karts/kNN.mk2m (13 personagens,
    variantes a/b/c presentes) e audio/aNNN.mk2a (musica por SEQ, deduplicada)
  - relatorio.json / relatorio.md  medicoes reais + estimativas RAM/VRAM
  - preview_track.png / preview_kart.png  render no PC a partir do binario relido

Nenhum asset Nintendo e redistribuido: tudo e gerado localmente da ROM do
usuario, na pasta --saida (padrao assets/). Requer numpy e Pillow. Conhecimento de formato reaproveitado (sem copiar
codigo) de:
  - MKDSrust-main/build_tool/src/dsfiles.rs (GPL-3.0): .carc = LZ77 0x10 + NARC,
    cabecalho KCL.
  - mkds-main/libs/NitroSystem/g3d/include/model_material_set.h e
    texture_resource_type.h (MIT): structs NNSG3dResMdl/ResMatData/ResShpData/
    ResTex/ResDict; src/model_texture_bind.c (bind material<->textura/paleta),
    src/ITCM/model_draw_and_irq_handler.c (interpretador SBC),
    src/ITCM/texture_matrix_calc.c + kart_ground_contact.c (matriz de textura
    Maya), libs/NitroSystem/gfd/src/vram_alloc_joint_srt.c (ordem SRT do joint).
  - DS-Kart-Recompiled / MKDSrust sao recompilacoes: quem parseia NSBMD/NKM/KCL
    neles e o codigo original do jogo, nao ha parser reaproveitavel; por isso o
    parser aqui e proprio, validado contra os contadores do header NSBMD e
    contra os bounds (mBox) de cada modelo.

FORMATO MK2M v1 (little-endian, secoes alinhadas a 16 bytes)
  Header 64B:
    0  char[4] magic "MK2M"
    4  u16 version=1          6  u16 header_size=64
    8  u32 flags (bit0: tem skybox)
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
    28 u32 flags (bit0 skybox, bit1 tem material translucido,
                  bit2 MapObj em espaco local - nao desenhar sem instancia OBJI)
    32 f32 origin[3]          44 f32 pos_scale      (world = origin + q*pos_scale)
    48 f32 bounds_min[3]      60 f32 bounds_max[3]
    72 u32 first_batch        76 u32 batch_count
  Material 40B:
    0  char[16] name
    16 s16 tex_index (-1 = sem textura)
    18 u8  alpha_ps2 (0..128; 128=opaco)
    19 u8  cull (0=ambos,1=so frente/cull back,2=so tras,3=nenhum)
    20 u8  poly_mode (0=modulate,1=decal,2=toon,3=shadow)
    21 u8  wrap (bit0 repeat_s, bit1 repeat_t, bit2 flip_s, bit3 flip_t)
    22 u8  lights (bitmask DS) 23 u8 fog (0/1)
    24 u32 diffuse_rgba8888   28 u32 ambient_rgba8888
    32 u32 poly_attr_ds (cru, p/ referencia)  36 u32 reserved
  Batch 16B: u16 model_idx, u16 mat_idx, u32 first_vertex, u32 vertex_count,
             u32 flags (bit0 translucido)
             Vertices do batch sao soup de triangulos (3 por triangulo),
             agrupados por material dentro do modelo (opacos antes dos
             translucidos). Loader: p/ cada batch, seta textura/CLUT do
             material e desenha vertex_count/3 triangulos.
  Texture 48B:
    0  char[16] name
    16 u16 width   18 u16 height
    20 u8  gs_format (0=PSMT8, 1=PSMT4, 2=CT32 sem CLUT, alpha 0..128)
    21 u8  ds_format (formato original 1..7)
    22 u16 clut_entries
    24 u32 data_offset (do inicio do arquivo)  28 u32 data_size
    32 u32 clut_offset                          36 u32 clut_size
    40 u32 vram_bytes (data+clut)               44 u32 reserved
    Dados: indices lineares row-major (PSMT8: 1B/texel; PSMT4: 2 texels/B,
    nibble baixo = texel da esquerda). Upload via gsKit (que faz o swizzle
    do GS) ou DMA manual com swizzle.
    CLUT: entradas RGBA8888 com alpha na escala do GS (0..128, 128=opaco).
    CT32: dados RGBA8888 lineares, clut_offset=clut_size=0.
    PSMT8: CLUT ja na ordem CSM1 do GS (blocos de 32: 0-7,16-23,8-15,24-31),
    pronta p/ upload como CT32 16x16. PSMT4: ordem linear, 16 entradas.
  Vertex 24B:
    0  u16 qpos[3]   (quantizado por modelo: world = origin + q*pos_scale)
    6  s16 uv[2]     (fixo 4.12: uv = valor/4096, ja com matriz de textura
                      aplicada e normalizado pela textura; repeat via wrap)
    10 s8  normal[3] (normalizado *127; (0,0,0) = sem normal)
    13 u8  pad
    14 u16 mat_idx   16 s16 tex_idx (redundante c/ batch, p/ VU1)
    18 u8  color[4]  (RGBA8888, cor do vertice DS; alpha=255)
    22 u16 pad
  Texdata: blobs de indices e CLUTs, cada um alinhado a 16B.

Unidades: posicoes em "unidades de modelo" = vertice cru/4096 * posScale do
NSBMD, com transformacoes de no (SBC) aplicadas. A escala p/ unidades de
mundo do jogo (KCL/NKM) e aplicada pelo runtime (ver relatorio: ~16x).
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
    if b[0] != 0x10: raise ValueError('nao e LZ77 tipo 0x10')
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
DS_FMT_NAMES = {0:'none',1:'A3I5',2:'4 cores (2bpp)',3:'16 cores (4bpp)',
                4:'256 cores (8bpp)',5:'texcomp 4x4',6:'A5I3',7:'direct RGB555'}
class TexSet:
    """Bloco TEX0 (de um NSBTX ou embutido num NSBMD)."""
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
        # segmentos de paleta (p/ relatorio): ordena offsets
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
        """Retorna np.array (h,w,4) uint8 RGBA."""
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
                    mode, base = pv >> 14, (pv & 0x3fff) * 2  # base em cores (stride 4B)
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
            raise ValueError(f'formato DS {fmt}')
        return img


    def _pal_array(self, plbase, n):
        # segmento de paleta pode ser menor que 2^bpp (indices ausentes
        # nunca sao acessados); completa com preto sem ler fora do arquivo
        avail = max(0, (len(self.b) - (self.pltt_blob + plbase)) // 2)
        pal = np.zeros((n, 4), dtype=np.uint8)
        pal[:, 3] = 255
        for i in range(min(n, avail)):
            pal[i] = self._pal(plbase, i)
        return pal

    def _decode_indexed(self, t, plbase):
        """Formatos indexados/direct vetorizados (mesmo resultado do loop)."""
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
    """Retorna (primitivas, contadores). Vertice: (pos_raw, tex_raw, cor555,
    normal10, slot) -- slot = matriz corrente da DL (MTX_RESTORE 0x14; -1 =
    matriz do draw SBC). Fase 6: sem o slot, o piloto P_* (skinning rigido
    por no via MTX_RESTORE) saia achatado na pose de repouso.
    pos_raw em unidades cruas fx12 (antes do posScale). VTX_DIFF soma o valor
    cru de 10 bits (validado: bounds batem exatos com o mBox dos modelos)."""
    prims, cmds = [], Counter()
    pos, tex, col, nrm = [0, 0, 0], (0, 0), 0x7fff, (0, 0, 0)
    slot = -1
    # fase 7: ordem COLOR x NORMAL por vertice (GX): bit0 COLOR
    # depois do NORMAL, bit1 nenhum COLOR (seed diffuse)
    seen_color = seen_normal = color_after_normal = False
    cur, p, end = None, off, off + size
    nverts = 0
    while p < end:
        word = u32(b, p); p += 4
        for ci in range(4):
            cmd = (word >> (8 * ci)) & 0xff
            if cmd not in GX_PARAMS:
                raise ValueError(f'comando GX desconhecido {cmd:#x} em {p:#x}')
            cmds[cmd] += 1
            params = [u32(b, p + 4*i) for i in range(GX_PARAMS[cmd])]
            p += 4 * GX_PARAMS[cmd]
            if cmd == 0x40:
                cur = (params[0] & 3, [])
            elif cmd == 0x41:
                if cur is not None: prims.append(cur); cur = None
            elif cmd == 0x14:  # MTX_RESTORE: slot da pilha de matrizes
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
    """Primitivas GX -> lista de triangulos (tuplas de 3 vertices)."""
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
        else:  # quad strip: pares (v0,v1),(v2,v3)...
            for i in range(0, len(vs) - 3, 2):
                a, bb, c, d = vs[i], vs[i+1], vs[i+2], vs[i+3]
                tris.append((a, bb, d)); tris.append((a, d, c))
    return tris

# ---------------------------------------------------------------- matrizes
def mat_identity(): return np.eye(4)
def mat_translate(t):
    m = np.eye(4); m[:3, 3] = t; return m
def mat_scale(s):
    m = np.eye(4); m[0,0], m[1,1], m[2,2] = s; return m

# gRotPivotIndices do NitroSystem (decompilacao mkds-main,
# libs/NitroSystem/g3d/src/animation_object_calc.c getMdlRot_): para cada
# pivot (elemento fixo da rotacao 3x3, indice 0..8), onde vao first/second
# e suas negacoes. Fase 6: a tabela anterior era reconstruida e estava
# ERRADA -- a rotacao dos nos do piloto P_* saia nao-ortonormal (linhas
# com dois +-1) e o personagem ficava deitado/achatado. Pistas/karts tem
# 1 no identidade, por isso o erro nao aparecia neles.
PIVOT_IDX = [
    (4, 5, 7, 8), (3, 5, 6, 8), (3, 4, 6, 7),
    (1, 2, 7, 8), (0, 2, 6, 8), (0, 1, 6, 7),
    (1, 2, 4, 5), (0, 2, 3, 5), (0, 1, 3, 4),
]

def node_srt(b, node_off):
    """Decodifica NNSG3dResNodeData -> (trans, rot3x3, scale) em float."""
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
    # Fase 6: matrizes NNS sao row-vector (linhas = eixos; translacao na
    # linha 3 do MtxFx43). Como matriz coluna-vetor, a rotacao do arquivo
    # entra TRANSPOSTA. Sem isso o piloto P_* ficava de cabeca p/ baixo
    # (head em y=-0,28) e os bounds nao batiam com o mBox; modelos de
    # 1 no identidade (pista/kart) nao eram afetados.
    return trans, rot.T.copy(), scale, flag

def tex_matrix(mat):
    """Matriz de textura Maya (float) -> (a,b,c,d,tx,ty) tal que, com s,t em
    1/16 de texel: s' = a*s + b*t + tx ; t' = c*s + d*t + ty.
    Segue texmtxCalc_* do mkds-main (translacao sai em 1/16 texel)."""
    if not mat['flag'] & 1:
        return (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    W, H = mat['orig_w'], mat['orig_h']
    scale_s, scale_t = mat.get('scale_st', (1.0, 1.0))
    sin_r, cos_r = mat.get('sincos', (0.0, 1.0))
    trans_s, trans_t = mat.get('trans_st', (0.0, 0.0))
    unit_scale = bool(mat['flag'] & 2); no_rot = bool(mat['flag'] & 4); no_trans = bool(mat['flag'] & 8)
    # elementos fx12 da matriz DS (rows[0].x, rows[1].x, rows[0].y, rows[1].y, rows[3].x, rows[3].y)
    if unit_scale: scale_s = scale_t = 1.0
    if no_rot: sin_r, cos_r = 0.0, 1.0
    if no_trans: trans_s = trans_t = 0.0
    idx = (1 if unit_scale else 0) | (2 if no_rot else 0) | (4 if no_trans else 0)
    ss, st = scale_s, scale_t
    if idx == 7:
        m00, m10, m01, m11, tx, ty = 1, 0, 0, 1, 0, 0
    elif idx == 6:  # so scale
        m00, m11, m10, m01 = ss, st, 0, 0
        tx, ty = 0.0, H * (-2*st + 2) * 16
    elif idx == 3:  # so trans
        m00, m11, m10, m01 = 1, 1, 0, 0
        tx, ty = -trans_s * W * 16, trans_t * H * 16
    elif idx == 2:  # scale+trans
        m00, m11, m10, m01 = ss, st, 0, 0
        tx = -W * ss * trans_s * 16
        ty = H * st * trans_t * 16 + H * (-2*st + 2) * 16
    elif idx == 5:  # so rot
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
    else:  # idx 0: tudo
        m00 = ss * cos_r; m11 = st * cos_r
        m01 = -st * sin_r * H / W; m10 = ss * sin_r * W / H
        tx = W * (ss - (ss*sin_r + ss*cos_r)) * 16 - W * ss * trans_s * 16
        ty = H * (st*sin_r - st*cos_r - st + 2) * 16 + H * st * trans_t * 16
    # magW/magH (orig vs tamanho real da textura)
    mag_w, mag_h = mat['mag_w'], mat['mag_h']
    return (m00 * mag_w, m10 * mag_w, m01 * mag_h, m11 * mag_h, tx * mag_w, ty * mag_h)

# ---------------------------------------------------------------- NSBMD
class Model:
    pass

def parse_nsbmd(b, source):
    """Retorna (modelos, TexSet embutido ou None). Cada modelo: materiais,
    shapes (DL parseada), draws do SBC [(mat, shp, matriz4x4, visivel)]."""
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
        # nos
        nd = parse_dict(b, mo + 0x40)
        m.nodes = []
        for nname, neo in nd['entries']:
            node_off = (mo + 0x40) + u32(b, neo)
            trans, rot, scale, flag = node_srt(b, node_off)
            m.nodes.append(dict(name=nname, trans=trans, rot=rot, scale=scale, flag=flag))
        # materiais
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
        # binding textura/paleta -> materiais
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
        # contagens parseadas (todas as shapes, 1x cada)
        m.parsed_verts = sum(s['stats']['verts'] for s in m.shapes)
        m.parsed_tri = sum(s['stats']['tri'] for s in m.shapes)
        m.parsed_quad = sum(s['stats']['quad'] for s in m.shapes)
        models.append(m)
    return models, embedded_tex

def run_sbc(m, b, sbc_off):
    """Interpreta o SBC: draws [(mat_idx, shp_idx, matriz, visivel,
    pos_scaled, slot_map, cur_node)] e contador de comandos. Matriz =
    transformacao do no corrente (sem posScale; o posScale e aplicado na
    geometria crua). Fase 6: slot_map = {slot: (matriz, node_id)} da pilha
    no momento do draw -- a DL troca de matriz por vertice (MTX_RESTORE) e
    e assim que o piloto P_* faz skinning rigido por no. Tambem preenche
    m.parents (node_id -> parent_id do NODEDESC) p/ compor a animacao
    NSBCA e m.node_world (matriz de repouso de cada no)."""
    draws, cmds = [], Counter()
    stack = {}          # slot -> (matriz, node_id)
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
        elif cmd == 11:  # POSSCALE (option 0=sobe, 0x20=desce)
            pos_scaled = (option == 0); p += 1
        elif cmd in (7, 8):  # BB / BBY: nodeId [,mtxId conforme option]
            length = 2
            if option & 0x20: length += 1
            if option & 0x40: length += 1
            draws.append(('BB', b[p + 1], cur.copy(), visible, pos_scaled,
                          dict(stack), b[p + 1]))
            p += length
        elif cmd == 9:   # NODEMIX: mtxId, num, (nodeId, weight)...
            # Nao ocorre em nenhum NSBMD da ROM europeia (conferido fase 6:
            # 0 ocorrencias); mistura ponderada das matrizes da pilha como
            # aproximacao documentada, node=-1 (sem dono p/ animacao).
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
            raise ValueError(f'SBC comando {cmd} desconhecido em {p:#x}')
    return draws, cmds

def model_triangles(m):
    """Triangulos em espaco de modelo: [(mat_idx, [(pos,uv_raw,cor,nrm,node)
    x3])]. pos ja com posScale e matriz do no (por vertice, via slot da
    DL -- fase 6); uv_raw em 1/16 texel (antes da matriz de textura do
    material); node = no dono do vertice (-1 = sem no/identidade)."""
    out = []
    for mat_idx, shp_idx, matrix, visible, pos_scaled, slot_map, cur_node in m.draws:
        if mat_idx == 'BB' or not visible:
            continue
        shp = m.shapes[shp_idx]
        scale = m.pos_scale if pos_scaled else 1.0
        # nota: modelos sem POSSCALE no SBC mas posScale!=1 (MapObj) - o
        # runtime aplica posScale via Draw1Mat1Shp; tratamos posScale sempre
        # como escala da geometria crua quando o SBC nao alterna:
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
                n = np.array([nrm[0] / 512, nrm[1] / 512, nrm[2] / 512])
                if np.linalg.norm(n) > 0:
                    n = vmat[:3, :3] @ n
                    ln = np.linalg.norm(n)
                    if ln > 0: n = n / ln
                verts.append((tuple(w[:3]), tex_raw, col, tuple(n), node_id, vflags))
            out.append((mat_idx, verts))
    return out

def bounds_of(tris):
    pts = np.array([v[0] for _, tri in tris for v in tri])
    return pts.min(axis=0), pts.max(axis=0)

# ---------------------------------------------------------------- animacoes
# Fase 6 (etapa A): NSBCA (juntas), NSBTP (padrao de textura), NSBMA (cor/
# alpha de material) e NSBTA (SRT de textura), amostrados em frames inteiros
# no conversor e assados no MK2M v2. Semantica conferida na decompilacao
# mkds-main: libs/NitroSystem/g3d/src/animation_object_calc.c (getJntSRTAnm
# Result_, getTransData_, getRotData_/getRotDataByIdx_, GetTexSRTAnm*Val_,
# NNSi_G3dAnmCalcNsBtp/MatCol) e src/ITCM/kart_ground_contact.c
# (SendJointSRTMaya/GetJointScaleMaya). Matrizes NNS sao row-vector; aqui
# tudo vira coluna-vetor (rotacao transposta, como em node_srt).

def nitro_blocks(b):
    """Blocos de um arquivo Nitro (NSBMD/NSBCA/...): [(magic, offset, size)]."""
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
    """Dict de animacao no bloco bo: [(nome, offset_abs_da_struct)]."""
    d = parse_dict(b, bo + 8)
    return [(name, bo + u32(b, eo)) for name, eo in d['entries']]

def _sample_desc(b, base, info, off, frame, is_s16):
    """getTransData_/getScaleData_ (frame inteiro): desc = (info, offset).
    info: bits 31-30 = passo (0=1, 2=2, 3=4 frames/amostra com interpolacao
    linear entre amostras vizinhas), bit 29 = valores s16 (senao s32),
    bits 28-16 = ultimo frame valido (lastStep)."""
    def val(i):
        return s16(b, base + off + 2 * i) if is_s16 else s32(b, base + off + 4 * i)
    step_bits = (info >> 30) & 3
    if not step_bits:
        return val(frame)
    last = (info >> 16) & 0x1fff
    if step_bits == 1:      # 0x40000000 = amostras a cada 2 frames
        if frame & 1:
            if frame > last:
                return val((last >> 1) + 1)
            i = frame >> 1
            return (val(i) + val(i + 1)) >> 1
        return val(frame >> 1)
    # amostras a cada 4 frames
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
    """getRotDataByIdx_: indice -> rotacao 3x3 coluna-vetor (float)."""
    if info & 0x8000:       # rot3: pivot + 2 valores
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
    # rot5: elementos 0..4 empacotados (>>3) + elemento 5 nos bits baixos;
    # linha 2 = cross(linha0, linha1) (convencao row-vector do arquivo)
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
    """getRotData_ (frame inteiro) com interpolacao entre amostras."""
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
    """Interpolacao do getRotData_: soma ponderada + normaliza linhas
    (aqui colunas, pois ja transposto) + terceira via cross."""
    m = a * (1 - t) + b * t
    for c in range(2):
        n = np.linalg.norm(m[:, c])
        if n > 0:
            m[:, c] /= n
    m[:, 2] = np.cross(m[:, 0], m[:, 1])
    return m

def parse_nsbca(b):
    """NSBCA -> {nome: dict(frames, nodes, flag, base, tag_offs, rot3, rot5)}."""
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
    """SRT local de um no num frame inteiro -> (trans, rot3x3, scale, inv_scale)
    ou None se NO_SRT. Flags da tag (getJntSRTAnmResult_): bit0 NO_SRT;
    trans bits1-2 (2=sem move, 4=do modelo), const por eixo bits3-5;
    rot bits6-7 (0x40 sem rot, 0x80 do modelo), const bit8;
    scale bits9-10 (0x200 sem scale, 0x400 do modelo), const bits11-13."""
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
    # translacao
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
    # rotacao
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
    # escala (+ inversa p/ compensacao Maya do filho)
    if not flags & 0x600:
        scale, inv = [], []
        for axis in range(3):
            o = cur + 8 * axis
            if flags & (0x800 << axis):
                scale.append(s32(b, o) / 4096); inv.append(s32(b, o + 4) / 4096)
            else:
                info, off = u32(b, o), u32(b, o + 4)
                # desc de escala: par (scale, inv) por amostra; o offset
                # aponta p/ a serie de scales e inv vem logo apos cada um?
                # Na pratica getScaleData_ le 2 valores por amostra de um
                # array de pares; modelado aqui como series entrelacadas.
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
    """getScaleData_: amostras sao pares (scale, invScale) s32 (ou s16 se
    bit29); interpola cada componente como _sample_desc."""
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
    """Matrizes mundo 4x4 por no num frame, compondo a hierarquia do SBC
    (model.parents) e a regra de escala do modelo: Maya (1) compensa a
    escala do pai com a inversa (SendJointSRTMaya: T * invScalePai * R * S);
    Basic (0): T * R * S. NO_SRT = identidade local."""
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
    """NSBTP -> {nome: dict(frames, tex_names, pltt_names, mats)} onde
    mats[material] = [(frame, id_tex, id_pltt), ...] (FV ordenados)."""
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
    """(nome_tex, nome_pltt|None) do material no frame (ultimo FV <= frame)."""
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
    """NSBMA -> {nome: dict(frames, flag, mats)}; mats[material] =
    dict(diffuse=(info,off), ambient=..., specular=..., emission=...,
    alpha=(info,off), base) p/ amostrar com nsbma_at."""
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
                # constante embutidos no info, ver GetMatColAnmValue_)
                infos = [u32(b, eo + 4 * i) for i in range(5)]
                mats[mat_name] = dict(base=o, raw=b, diffuse=infos[0],
                                      ambient=infos[1], specular=infos[2],
                                      emission=infos[3], alpha=infos[4])
            out[name] = dict(frames=frames, flag=flag, mats=mats)
    return out

def _matcol_desc(raw, base, info, frame, alpha=False):
    """GetMatColAnmValue_/GetMatColAnmuAlphaValue_: bit29 = constante
    (valor = info & 0xffff); senao offset = info & 0xffff, lastStep =
    bits 28-16, passo bits31-30 (0x40000000=2, senao 4). Cor interpola
    por canal (mascaras 0x7c1f/0x03e0); alpha e serie u8."""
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
    """(diffuse, ambient, specular, emission, alpha) crus no frame."""
    m = mat_anim['mats'].get(mat_name)
    if m is None:
        return None
    frame = max(0, min(frame, mat_anim['frames'] - 1))
    vals = [_matcol_desc(m['raw'], m['base'], m[k], frame)
            for k in ('diffuse', 'ambient', 'specular', 'emission')]
    vals.append(_matcol_desc(m['raw'], m['base'], m['alpha'], frame, alpha=True))
    return tuple(vals)

def parse_nsbta(b):
    """NSBTA -> {nome: dict(frames, flag, mode, mats)}; mats[material] =
    lista de 5 pares (info, data): scaleS, scaleT, rot(sin,cos), transS,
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
    """GetTexSRTAnmVectorVal_/SinCosVal_ (frame inteiro). info: bit29 =
    constante (valor em data), bit28 = s16 (senao s32), bits31-30 passo
    (2=2, 3=4), bits15-0 lastStep. SinCos: pares s16 (sin, cos)."""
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
    """(scale_s, scale_t, sin, cos, trans_s, trans_t) float no frame."""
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


# ---------------------------------------------------------------- quantizacao
def quantize_rgba(img, max_colors=256):
    """img (h,w,4) uint8 -> (indices (h,w) uint8, paleta list RGBA, stats).
    Exato se cores unicas <= max_colors; senao median-cut ponderado.
    Transparente (alpha<128) vira entrada 0 com RGB=0 se existir."""
    h, w = img.shape[:2]
    flat = img.reshape(-1, 4).copy()
    transparent = flat[:, 3] < 128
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
        # transparente primeiro
        if has_transp:
            ti = palette.index((0, 0, 0, 0))
            palette[0], palette[ti] = palette[ti], palette[0]
            remap = np.arange(len(palette)); remap[0], remap[ti] = ti, 0
            inverse = remap[inverse]
        stats.update(exact=True, palette_colors=len(palette), mae=0.0, max_err=0)
        return inverse.reshape(h, w).astype(np.uint8), palette, stats
    # median cut sobre cores unicas ponderadas
    boxes = [np.arange(len(colors))]
    while len(boxes) < limit:
        # caixa com maior (populacao * amplitude)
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
        # forca entrada 0 transparente: acha caixa que contem a cor transparente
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
    """Paleta RGBA8888 -> bytes CLUT GS (alpha 0..128). PSMT8: ordem CSM1."""
    entries = []
    for r, g, b, a in palette:
        entries.append((r, g, b, round(a * 128 / 255)))
    if gs_format == 0:  # PSMT8, 256 entradas, swizzle CSM1
        entries += [(0, 0, 0, 0)] * (256 - len(entries))
        out = [None] * 256
        for i, e in enumerate(entries):
            j = (i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)
            out[j] = e
        entries = out
    else:  # PSMT4, 16 entradas lineares
        entries += [(0, 0, 0, 0)] * (16 - len(entries))
    return b''.join(struct.pack('<BBBB', *e) for e in entries)

def pack_indices(indices, gs_format):
    if gs_format == 0:
        return indices.astype(np.uint8).tobytes()
    flat = indices.reshape(-1)
    if len(flat) % 2: flat = np.append(flat, 0)
    return (flat[0::2] | (flat[1::2] << 4)).astype(np.uint8).tobytes()

# ---------------------------------------------------------------- bundle -> MK2M
def build_bundle(bundle_name, model_specs, texsets, force_psmt8=False,
                 anim=None, extra_tex=(), vertex_nodes=False):
    """model_specs: [(Model, flags)] ; texsets: lista de TexSet p/ resolver
    texturas pelo nome (primeiro que tiver). Retorna (bytes, info dict).
    Fase 6: anim = dict(node_anims=[...], mat_anims=[...]) assado no MK2M
    v2 (header 96B, secao de animacao apos os blobs de textura); extra_tex
    = [(nome, paleta)] texturas so usadas por animacao de padrao (NSBTP);
    vertex_nodes = grava o no dono de cada vertice no byte livre do
    registro de vertice (no+1; 0 = sem no). True = todos os modelos;
    conjunto de id(Model) = so esses (fase 16: MapObj com NSBCA na
    pista, sem marcar course_model/skybox -- o runtime so expande a
    bbox de culling de modelo com vert_nodes). Piloto P_*: geometria em pose
    de repouso e delta por frame/no = AnimWorld * inv(BindWorld); o
    skinning do DS e rigido POR VERTICE (43/162 tris do P_MR cruzam
    juntas), por isso nao e um modelo por no.
    node_anims: [{name, frames, deltas: [frame][modelo] 4x4}]
    mat_anims: [{name, frames, kind: 0=padrao 1=SRT 2=cor, entries:
      [(modelo_ds, material, fn)]}] com fn(frame, tex_index, mat_ds) ->
      kind0: indice de textura; kind1: (ss,st,sin,cos,ts,tt);
      kind2: (diffuse555, ambient555, specular555, emission555, alpha31)."""
    # resolve texturas usadas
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
    # decodifica texturas; >256 cores unicas vai CT32 (sem perda de paleta)
    # se o total de VRAM do bundle ficar < 900 KiB, senao quantiza PSMT8
    decoded = []
    for name, pltt_name in used_tex_names:
        ts, t = tex_by_name[name]
        img = ts.decode(t, pltt_name)
        t = dict(t)
        if pltt_name in ts.palettes:
            t['pltt_off'] = ts.palettes[pltt_name][0] * 8
            t['pltt_name'] = pltt_name
        uniq = len(np.unique(img.reshape(-1, 4), axis=0))
        decoded.append((name, ts, t, img, uniq))
    def vram_of(entry, use_ct32):
        name, ts, t, img, uniq = entry
        if uniq > 256 and use_ct32:
            return t['w'] * t['h'] * 4
        if uniq <= 16:
            return t['w'] * t['h'] // 2 + 64
        return t['w'] * t['h'] + 1024
    vram_ct32 = sum(vram_of(e, True) for e in decoded)
    use_ct32 = vram_ct32 < 900 * 1024 and not force_psmt8
    textures = []
    for name, ts, t, img, uniq in decoded:
        if uniq > 256 and use_ct32:
            rgba = img.copy()
            rgba[..., 3] = np.round(rgba[..., 3].astype(float) * 128 / 255).astype(np.uint8)
            textures.append(dict(name=name, w=t['w'], h=t['h'], ds_format=t['fmt'],
                                 gs_format=2, palette=[], indices=None, rgba=img,
                                 data=rgba.tobytes(), clut=b'',
                                 qstats=dict(unique_colors=int(uniq), exact=True,
                                             palette_colors=int(uniq), mae=0.0, max_err=0,
                                             has_transparent=bool((img[...,3] < 128).any()),
                                             transparent_px=int((img[...,3] < 128).sum())),
                                 ds=t, source=ts.source))
            continue
        indices, palette, qstats = quantize_rgba(img, 256)
        gs_format = 1 if len(palette) <= 16 else 0
        if gs_format == 1 and not qstats['exact']:
            indices, palette, qstats = quantize_rgba(img, 16)
        data = pack_indices(indices, gs_format)
        clut = clut_ps2(palette, gs_format)
        textures.append(dict(name=name, w=t['w'], h=t['h'], ds_format=t['fmt'],
                             gs_format=gs_format, palette=palette, indices=indices,
                             data=data, clut=clut, qstats=qstats, ds=t, source=ts.source))
    tex_index = {(t['name'], t['ds'].get('pltt_name')): i for i, t in enumerate(textures)}
    # materiais globais + geometria
    materials, models_out, batches, verts = [], [], [], []
    uv_range = [1e9, -1e9, 1e9, -1e9]
    for m, mflags in model_specs:
        tris_all = model_triangles(m)
        if not tris_all:
            continue  # modelo sem geometria visivel (ex.: so billboard)
        mat_base = len(materials)
        for mat in m.materials:
            alpha_ds = (mat['poly_attr'] >> 16) & 31
            cull_bits = (mat['poly_attr'] >> 6) & 3
            cull = {0: 3, 1: 2, 2: 1, 3: 0}[cull_bits]  # bit6=tras, bit7=frente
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
         # agrupa triangulos por material: opacos primeiro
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
             # subdivide triangulos com span de UV grande (ex.: plano de agua
             # com repeat 56x num triangulo so) p/ caber no s16 4.12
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
                             uvs.append((s16_ / 16 / tex['w'], t16_ / 16 / tex['h']))
                         span = max(max(u for u, v in uvs) - min(u for u, v in uvs),
                                    max(v for u, v in uvs) - min(v for u, v in uvs))
                     else:
                         span = 0
                     if span > 12:
                         # corta pela aresta mais longa em UV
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
                 # UVs do triangulo primeiro: se repeat, desloca por periodos
                 # inteiros (2 se flip) p/ caber no s16 4.12 (+-8) sem quebrar
                 # a interpolacao
                 tri_uv = []
                 for pos, tex_raw, col, nrm, node_id, vflags in tri:
                     if tex is not None:
                         s16_ = a * tex_raw[0] + bb * tex_raw[1] + tx
                         t16_ = c * tex_raw[0] + d * tex_raw[1] + ty
                         tri_uv.append([s16_ / 16 / tex['w'], t16_ / 16 / tex['h']])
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
    # blobs de textura
    blobs, cursor = [], ofs_texdata
    for t in textures:
        cursor = align(cursor); t['data_offset'] = cursor; cursor += len(t['data'])
        if t['clut']:
            cursor = align(cursor); t['clut_offset'] = cursor; cursor += len(t['clut'])
        else:
            t['clut_offset'] = 0
        t['vram_bytes'] = len(t['data']) + len(t['clut'])
    # ---- secao de animacao (MK2M v2, fase 6): registros de 32B + dados.
    # node anim: name16, frames, nodes(=modelos), ofs_dados, pad; dados =
    # frames*nodes matrizes 3x4 float (linhas da delta coluna-vetor).
    # mat anim: name16, frames, kind, n_entries, ofs_dados; dados por entry:
    # mat_idx u16 + pad u16 + frames*(s16 | 6 float | 16B cor).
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
            # fase 11: quantize=True grava formato s16 (registro f4=1,
            # layout em include/scene.h): [f32 escala_rot][f32
            # escala_trans][s16 frames*nodes*12], valor=q*escala.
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
    # resto do header (ofs_vertices, ofs_texdata, total) - ver nota no docstring
    struct.pack_into('<III', out, 52, ofs_vertices, ofs_texdata, total)
    if anim:
        # header v2: ofs_anim, n_node_anims, n_mat_anims em +64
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
        # +36: specular 555 | shininess<<15 | emission 555<<16 (fase 6;
        # era reservado zero, runtime antigo ignora)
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
                # inversa da permutacao CSM1 (ela e involucao)
                i2 = (j & 0xE7) | ((j & 0x08) << 1) | ((j & 0x10) >> 1)
                clut[i2] = e
        else:
            clut = raw_clut
        indices = np.frombuffer(data[doff:doff+dsize], dtype=np.uint8)
        rgba = None
        if gsf == 2:
            rgba = indices.reshape(h, w, 4).copy()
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
                if f4 == 1:  # fase 11: s16 quantizado (scene.h)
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
    """Relê o binario e confere contagens/bounds/UV contra o que foi gerado."""
    r = read_mk2m(data)
    checks = []
    def chk(label, cond, detail=''):
        checks.append(dict(check=label, ok=bool(cond), detail=str(detail)))
    chk('tamanho total', r['total_size'] == len(data) == info['file_size'],
        f"{r['total_size']} vs {len(data)}")
    chk('num modelos', len(r['models']) == len(info['models']))
    chk('num materiais', len(r['materials']) == len(info['materials']))
    chk('num batches', len(r['batches']) == len(info['batches']))
    chk('num texturas', len(r['textures']) == len(info['textures']))
    chk('num vertices', len(r['verts']) == info['num_vertices'])
    chk('num triangulos', r['num_triangles'] == info['num_triangles'])
    chk('vertices % 3 == 0', len(r['verts']) % 3 == 0)
    if info.get('anim'):
        chk('anim node_anims', len(r['anim']['node_anims']) ==
            len(info['anim']['node_anims']))
        chk('anim mat_anims', len(r['anim']['mat_anims']) ==
            len(info['anim']['mat_anims']))
        for na, rna in zip(info['anim']['node_anims'], r['anim']['node_anims']):
            chk(f"anim {na['name']} frames/nos",
                rna['frames'] == na['frames'] and rna['nodes'] == na['nodes'])
    chk('soma vertex_count modelos', sum(m['vertex_count'] for m in r['models']) == len(r['verts']))
    chk('soma vertex_count batches', sum(b['vertex_count'] for b in r['batches']) == len(r['verts']))
    max_pos_err = 0.0
    for mo, rm in zip(info['models'], r['models']):
        chk(f"modelo {mo['name']} tri_count", rm['tri_count'] == mo['tri_count'])
        # bounds desquantizados
        pts = []
        for q, uv, nrm, mat_idx, tex_idx, col, _vn in r['verts'][rm['first_vertex']:rm['first_vertex']+rm['vertex_count']]:
            pts.append([rm['origin'][i] + q[i] * rm['pos_scale'] for i in range(3)])
        pts = np.array(pts)
        err = max(np.abs(pts.min(axis=0) - mo['bounds_min']).max(),
                  np.abs(pts.max(axis=0) - mo['bounds_max']).max())
        max_pos_err = max(max_pos_err, float(err))
        chk(f"modelo {mo['name']} bounds (erro <= passo quantizacao)",
            err <= mo['pos_scale_q'] * 1.01, f'erro={err:.6f} passo={mo["pos_scale_q"]:.6f}')
    # texturas: indices dentro da paleta, CLUT confere com a paleta gerada
    for t, rt in zip(info['textures'], r['textures']):
        if t['gs_format'] == 2:
            expected = t['rgba'].copy()
            expected[..., 3] = np.round(expected[..., 3].astype(float) * 128 / 255).astype(np.uint8)
            chk(f"textura {t['name']} CT32 confere (alpha 0..128)",
                bool((rt['rgba'] == expected).all()) and rt['clut_size'] == 0)
            continue
        chk(f"textura {t['name']} indices < paleta",
            int(rt['indices'].max(initial=0)) < max(len(t['palette']), 1),
            f"max={int(rt['indices'].max(initial=0))} paleta={len(t['palette'])}")
        pal_ok = True
        for i, (rr, gg, bb, aa) in enumerate(t['palette']):
            if rt['clut'][i] != (rr, gg, bb, round(aa * 128 / 255)):
                pal_ok = False; break
        chk(f"textura {t['name']} CLUT (des-swizzle) confere", pal_ok)
        chk(f"textura {t['name']} indices conferem",
            bool((rt['indices'] == t['indices']).all()))
    return r, checks

# ---------------------------------------------------------------- preview PNG
def render_preview(bundle, eye, target, up=(0, 1, 0), fov_deg=55, size=(960, 672),
                   skip_models=(), only_models=None):
    """Rasterizador software a partir do MK2M relido: z-buffer, amostragem
    nearest c/ repeat/flip/clamp do material, cor do vertice x textura,
    alpha-test nos opacos e blending simples nos translucidos.
    Skybox (flag bit0) desenhado primeiro, sem escrever z."""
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
    # monta triangulos em espaco de mundo
    tris = []
    for bt in bundle['batches']:
        model = bundle['models'][bt['model_idx']]
        if model['name'] in skip_models or model['flags'] & 4: continue  # MapObj local: runtime nao desenha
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
            # interpolacao perspectiva-correta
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
                            odd = (np.floor(c * 2) % 2) == 1  # aprox: flip por periodo
                            # flip DS: espelha dentro do periodo
                            frac = c
                            c = np.where(np.floor((c) * 1) % 2 == 0, frac, 1 - frac)
                        return c
                    return np.clip(c, 0, 0.9999)
                uu = wrap_coord(u, mat['wrap'] & 1, mat['wrap'] & 4)
                vv = wrap_coord(v, mat['wrap'] & 2, mat['wrap'] & 8)
                tx = np.clip((uu * tex['w']).astype(int), 0, tex['w'] - 1)
                ty = np.clip((vv * tex['h']).astype(int), 0, tex['h'] - 1)
                if tex['gs_format'] == 2:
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
    # translucidos de tras p/ frente (profundidade media)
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

# ------------------------------------------------- fase 2/3: race.mk2r
# MK2R v2 (little-endian): colisao KCL reconstruida + pontos NKM + fisica
# original (kartphysicalparam/charphysicalparam da ROM) + caixas IPOI.
# v1 tinha header 72B; v2 header 96B (campos v1 nos mesmos offsets).
# KCL tri pad byte = grupo de superficie 0..11 (kind->grupo da tabela
# gKartSurfaceFunctions da decompilacao mkds-main).
# KartParam 152B: 12 s32 fx32 (radius, base_speed, accel, end_accel,
#   end_ratio, drift_accel, drift_end_accel, drift_end_ratio, coast,
#   turn_rate_rad, drift_turn_rate_rad, turn_step_rad), s16 weight,
#   s16 mini_turbo_frames, s32 pad, s32 ease[12], s32 surf_factor[12].
#   Velocidades/aceleracoes convertidas mundo->modelo (fx32 >> 4);
#   fatores adimensionais (0x1000=1.0) intactos; angulos u16/volta ->
#   rad fx32. Fonte: KartPhysicalParam em kart_drift.h (mkds-main).
# CharParam 8B: s32 surface_factor, s32 weight_add (charphysicalparam).
# IPOI 16B: s32 pos[3] fx32 modelo, s32 pad.
# MK2R v1 (little-endian): colisao KCL reconstruida + pontos NKM, tudo em
# unidades de MODELO (mundo do jogo/16, mesma escala do track.mk2m) em
# fx32 (valor*4096), p/ a fisica nativa em C/fx32 do PS2.
# Header 72B: magic MK2R, u16 ver=1, u16 hdr=72, u32 n_kcl, n_epoi,
#   n_cpoi, n_obji, n_ktpj, ofs_kcl, ofs_epoi, ofs_cpoi, ofs_obji,
#   ofs_ktpj, s32 spawn[3] fx32, s32 spawn_yaw_deg fx32, u32 total
# KCL tri 48B: s32 v[9] fx32, s16 normal[3] (dir do prisma, fx12),
#   u16 attr cru, u8 surface (0=pista 1=offroad 2=parede), u8 pad
# EPOI 16B: s32 pos[3], s32 raio.  CPOI 16B: s32 x1,z1,x2,z2.
# OBJI 24B: s32 pos[3], s32 escala, u16 id, u16 pad, s32 yaw_deg fx32.
# KTPJ 16B: s32 pos[3], s32 yaw_deg fx32 (respawn; [0] = largada KTPS).
# Trailer GHO1 (fase 10 frente D, apos o FOG1; runtime antigo ignora
# os bytes extras e o loader novo cai p/ o comportamento antigo sem
# ele): dados que o MK2R truncava/omitía e bloqueiam o staff ghost
# bit-exato. Header 64B: magic, u16 ver=1, u16 hdr=64, 7 secoes
# (u32 count, u32 ofs relativo ao inicio do trailer):
#   KPX 44B/linha kartphysicalparam: 11 s32 CRUS (fx12 mundo /
#     unidades de angulo): radius, pointAlongUpExtra, behindDistance,
#     baseSpeed, accel, endAccel, driftAccel, driftEndAccel,
#     turnRate, driftTurnRate, turnAngleStep. Sem o >>4 (accel perdia
#     ate 7,1%, endAccel ate 28,9%).
#   CPOIX 20B: s16 number, u8 respawnSlot, u8 flags, s16 fwdLink,
#     s16 backLink, s32 directionX, s32 directionZ, s32 sumValue
#     (CourseMapCheckpoint 0x20..0x23 + direcao/soma).
#   KTPJX 16B: s32 rotX_deg fx32, s32 rotZ_deg fx32, u16 pointIndex,
#     u16 itemPointIndex (0xffff = sem), s16 slot (-1 = registro
#     curto de 28B sem slot), u16 pad (CourseMapRespawn).
#   KTPC 28B: s32 pos[3] modelo fx32, s32 rot_deg[3] fx32,
#     s16 pointIndex, u16 key (CourseMapPlacement do canhao).
#   OBJIX 40B: s32 rotX_deg, rotZ_deg, scaleY, scaleZ (fx32),
#     s16 groupIndex, s16 settings[8], u16 timeAttackFlags, u16 pad,
#     u16 pad2 (CourseMapRow completo).
#   PATH 4B cru (CourseMapEntryGroup), POIT 20B: s32 pos[3] modelo
#     fx32, u8 entryIndex, u8 flagBitOn, s16 value, s16 extraValue,
#     s16 cullDotLimit (CourseMapGroupEntry).
# Trailer FX14 (fase 14 frente A, apos o GHO1; runtime antigo ignora
# os bytes extras e o loader novo cai p/ o comportamento antigo sem
# ele): dados CRUS fx12 mundo que o MK2R quantizava (vertices KCL e
# spawn gravados em modelo = mundo/16, reconstrucao <<4 perdia os
# 4 bits baixos) p/ religar a base DS13_* bit-exata. Header 56B:
# magic, u16 ver=1, u16 hdr=56, 6 secoes (u32 count, u32 ofs
# relativo ao inicio do trailer; cada secao comeca alinhada a 4B,
# padding zero entre secoes):
#   KCLPOS 12B: s32 pos[3] fx12 mundo, copia byte a byte da secao
#     de posicoes do KCL (vertices dos prismas).
#   KCLNRM 6B: s16 normal[3] fx12, copia byte a byte da secao de
#     normais do KCL (dir do prisma + normais de borda a/b/c).
#     Fase 16 frente G: a secao de normais NAO termina em tri_o --
#     as 3 ultimas normais moram dentro do registro 0 (dummy) da
#     secao de prismas, que o octree nunca referencia (indices
#     comecam em 1; CollideSphereWithCourse da decompilacao le
#     mNormals[indice] por aritmetica de ponteiro, sem limite de
#     secao). Count = (tri_o+16-nrm_o)//6; na ROM europeia os 52
#     cursos tem max indice referenciado == count-1. Cortar em
#     tri_o descartava 129 prismas reais (1-12/pista), incl. os
#     2 tris kind0 do deck da ponte da t20 (Donut Plains 1,
#     registros 1385/1386, x[-17,19,20,31] z[-89,06,-78,12]
#     y=6,25 modelo) -- so restava a agua kind11 e todos caiam.
#   KCLPRI 16B: registro de prisma original do KCL, byte a byte e
#     na ordem original: u32 length (fx12 mundo), u16 pos_idx,
#     u16 dir_idx, u16 edge_a, u16 edge_b, u16 edge_c, u16 attr.
#     Com as normais completas acima, count == n_kcl exceto 4
#     prismas degenerados de verdade (ln~0, t09 rec535/536 e
#     t24 rec784/927) que a reconstrucao descarta; quem consome
#     segue validando os indices por seguranca.
#   KTPSX 24B: s32 pos[3] fx12 mundo + s32 rot[3] crus do KTPS
#     (rot em graus fx12: rotX, rotY=yaw, rotZ). Todos os registros
#     (corrida=1, arena de batalha=8; palco MR sem KTPS usa o
#     mrNN_tool.nkm, igual ao spawn do header).
#   KTPJR 24B: idem p/ KTPJ (respawn), paralelo a ktpj[].
#   CPOIR 16B: s32 x1,z1,x2,z2 fx12 mundo crus do CPOI, paralelo
#     a cpoi[].
# Trailer EPA1 (fase 16 frente E, apos o FX14; runtime antigo ignora
# os bytes extras e o loader novo cai p/ a heuristica de rota da
# frente C sem ele): grupos EPAT do NKM crus, byte a byte, na ordem
# original. Header 16B: magic, u16 ver=1, u16 hdr=16, u32 count,
# u32 ofs (=16, relativo ao inicio do trailer); depois count
# registros de 12B (CourseMapRoute da decompilacao mkds-main):
# u16 mFirstEntry, u16 mEntryCount, u8 mNextRoutes[3] (255=nenhuma;
# a ultima rota da volta nomeia a rota 0), u8 mPreviousRoutes[3],
# u8 mLapProgressBase, u8 unk. Sem EPAT (arena/missao) count=0 e o
# trailer e' so o header. Validado na ROM europeia (52 cursos):
# soma de mEntryCount == n_epoi, mFirstEntry sequencial cobrindo
# cada EPOI exatamente 1x, links < count; mLapProgressBase/unk = 0
# em todos (o campo so tem uso no CPAT).
# Trailer GRP1 (fase 17 frente MapObj, apos o EPA1; runtime antigo
# ignora os bytes extras e o loader novo cai p/ extents conhecidos
# dos KindData sem ele): MapObj/grpconf.tbl do MainRace.carc cru,
# byte a byte (133 linhas de 16B na ROM europeia: u16 kind,
# viewTestKind, viewRadius, drawDistance, shapeKind, extentX,
# extentY, extentZ; extents em unidades mundo DS). E' a tabela que
# define shape/extents de colisao dos MapObj (shapeKind != 0
# sobrescreve o KindData do kind). Header 16B: magic, u16 ver=1,
# u16 hdr=16, u32 count (linhas), u32 ofs (=16). Sem grpconf
# legivel count=0 e o trailer e' so o header. O dado vem da ROM do
# usuario pelo conversor, nunca embutido no codigo do runtime.
def _fx(v): return int(round(v * 4096))

def _prog(pct, label):
    # Progresso p/ quem gera os assets (pedido do Rhuan): % por
    # etapa, pesos aproximados pelo tempo de cada bloco.
    print(f'[{max(0, min(100, int(pct))):3d}%] {label}', flush=True)
KIND_TO_GROUP = [0,5,2,3,0,4,6,8,0,0,0,0,8,0,0,9,0,10,8,11,0,0]
def build_race(kcl, nkm, kartparam=b'', charparam=b'', fase6=None,
               spawn_nkm=None, grpconf=b''):
    import math as _math
    pos_o, nrm_o, tri_o, oct_o = struct.unpack_from('<IIII', kcl, 0)
    P = [[s32(kcl, pos_o + i*12 + j) / 4096.0 for j in (0, 4, 8)]
         for i in range((nrm_o - pos_o) // 12)]
    # Fase 16 frente G: normais ate tri_o+16 (as 3 ultimas vivem
    # no registro dummy 0 dos prismas; ver comentario do FX14).
    # Sem isso os prismas finais de toda pista eram descartados
    # como "indice invalido" -- na t20 eram o deck da ponte.
    N = [[s16(kcl, nrm_o + i*6 + j) / 4096.0 for j in (0, 2, 4)]
         for i in range((tri_o + 16 - nrm_o) // 6)]
    tris, skipped = [], 0
    for i in range((oct_o - (tri_o + 16)) // 16):
        ln, pi, di, a, b, c, attr = struct.unpack_from(
            '<IHHHHHH', kcl, tri_o + 16 + i*16)
        if max(di, a, b, c) >= len(N) or pi >= len(P):
            skipped += 1; continue  # nao ocorre nos 52 cursos da ROM EU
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
    # fase 6: values[4] do EPOI (drift da IA: 1..4 inicia, 5 libera)
    epoi_values = [[s16(b, 16 + 2 * j) for j in range(4)]
                   for b in recs('EPOI')]
    cpoi = [[s32(b, j)/4096.0/16 for j in (0, 4, 8, 12)] for b in recs('CPOI')]
    obji = []
    for b in recs('OBJI'):
        obji.append((xyz(b), s32(b, 24)/4096.0, u16(b, 36),
                     s32(b, 16)/4096.0))
    ktpj = [(xyz(b), s32(b, 16)/4096.0) for b in recs('KTPJ')]
    ipoi = [xyz(b) for b in recs('IPOI')]
    # fase 10 frente D: extras do trailer GHO1 (ver cabecalho acima).
    # Guardas de tamanho: registro curto vira campo neutro, nao erro.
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
        # Fase 10: palco MR_stage1-3 sem KTPS no course_map;
        # spawn vem do mrNN_tool.nkm do carc (1a missao do
        # palco). O spawn exato por missao vai no MK2O v3 e o
        # main sobrepoe; aqui e' o fallback do mk2r (antes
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
    # secao F6 (v3): u32 n_epoi_values, s16 values[n*4],
    # ai_params 12x(3 s32), rank_time 3 s32, course_id s32
    f6_size = 4 + len(epoi_values)*8 + 12*12 + 12 + 4
    # trailer FOG1 (fase 6 etapa A): fog do STAG do NKM. Layout 40B:
    # magic, u8 enabled/mode/slope/start_flipped, s32 offset_raw,
    # u32 color_alpha (cor 555 bits0-14, alpha bits15-19), u16 colors[4],
    # s32 mapobj_draw_dist, s32 camera_far, pad. Offsets do STAG
    # conferidos na decompilacao (InitRaceFog/LoadCourseMap).
    stag_o = info['sections']['STAG']['offset'] if info['sections']['STAG']['present'] else None
    if stag_o is not None:
        fog = (nkm[stag_o + 9], nkm[stag_o + 10], nkm[stag_o + 11],
               nkm[stag_o + 8], s32(nkm, stag_o + 20), u32(nkm, stag_o + 24),
               [u16(nkm, stag_o + 28 + 2 * i) for i in range(4)],
               s32(nkm, stag_o + 36), s32(nkm, stag_o + 40))
    else:
        fog = (0, 0, 0, 0, 0, 0, [0, 0, 0, 0], 0, 0)
    # trailer GHO1 (fase 10 frente D): ver layout no cabecalho.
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
    # trailer FX14 (fase 14 frente A): ver layout no cabecalho.
    # KCL: fatias byte a byte das secoes originais (posicoes,
    # normais e TODOS os registros de prisma, inclusive os que a
    # reconstrucao de tris[] descarta). NKM: primeiros bytes crus
    # de cada registro (registro curto completa com zero).
    n_kclpos = max(0, (nrm_o - pos_o) // 12)
    # +16: as 3 ultimas normais ficam no registro dummy 0 dos
    # prismas (frente G); a fatia abaixo as inclui byte a byte.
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
        _ofs += (-_ofs) % 4  # proxima secao alinhada a 4B
    for _cnt, blob in fx14_secs:
        fx14 += blob
        fx14 += b'\0' * ((-len(fx14)) % 4)
    # trailer EPA1 (fase 16 frente E): EPAT cru (ver cabecalho).
    # Registro curto completa com zero, longo trunca p/ 12B.
    epat_recs = recs('EPAT')
    epa1 = bytearray(16)
    epa1[0:4] = b'EPA1'
    struct.pack_into('<HHII', epa1, 4, 1, 16, len(epat_recs), 16)
    for b in epat_recs:
        epa1 += _raw(b, 12)
    epat_soma = sum(u16(b, 2) if len(b) >= 4 else 0
                    for b in epat_recs)
    # trailer GRP1 (fase 17 frente MapObj): grpconf.tbl cru.
    # So linhas completas de 16B; resto truncado e' descartado.
    grp_rows = len(grpconf) // 16 if grpconf else 0
    grp1 = bytearray(16)
    grp1[0:4] = b'GRP1'
    struct.pack_into('<HHII', grp1, 4, 1, 16, grp_rows, 16)
    grp1 += bytes(grpconf[:grp_rows * 16])
    total = (ofs_f6 + f6_size + 40 + len(gho) + len(fx14) +
             len(epa1) + len(grp1))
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
    for i, p in enumerate(ipoi):
        struct.pack_into('<4i', out, ofs_ipoi+i*16, *[_fx(v) for v in p], 0)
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
    # validacao: chao sob o spawn tem que bater com o Y do KTPS (vetorizado)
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
                grp1=dict(bytes=len(grp1), grpconf_rows=grp_rows))
    return bytes(out), meta


# ---------------------------------------------------------------- inventario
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

# ---------------------------------------------------------------- relatorio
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
                               gs_format={0:'PSMT8',1:'PSMT4',2:'CT32'}[t['gs_format']],
                               palette_colors=t['qstats']['palette_colors'] if t['gs_format'] == 2 else len(t['palette']),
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

# ------------------------------------------------- todas as pistas/karts
# Nomes de saida (relativos a assets/, sempre com '/'):
#   tracks/t00..t31.mk2m/.mk2r  32 pistas de corrida (8 copas x 4, ordem GP)
#   tracks/b00..b05.*           6 arenas de batalha
#   tracks/x00..x06.*           extras (Sky Garden, mini_block e 5 nao usadas)
#   tracks/m00..m03.*           palcos de chefe do Mission Run (MR_stage*)
#   tracks/c00..c02.*           Award / StaffRoll / StaffRollTrue
#   karts/k00..k26.mk2m         personagem+kart (E_* + kart_*; Mario a/b/c,
#                               demais b/c; ordem de personagem do jogo)
#   audio/aNNN.mk2a             musica por SEQ do SDAT (deduplicada; varias
#                               pistas compartilham a mesma SEQ), formato
#                               MK2A v1 igual ao audio.mk2a, SFX inclusos;
#                               carregar UM por vez na SPU2.
# Compatibilidade: track.mk2m/kart.mk2m/race.mk2r/audio.mk2a na raiz de
# assets/ continuam Figure-8 + Mario kart_MR_a/E_MR (ou --pista escolhida).
# Copas/ordem: ordem classica do GP do MKDS. SEQ por pista: tabela
# gSoundRowTable + GetCourseSoundRowIndex da decompilacao mkds-main
# (src/Main/Sound/sound_row.c), a mesma fonte ja usada p/ SEQ74 da Figure-8.
VRAM_TEXTURE_LIMIT = 1300 * 1024  # ~1,3 MB livres apos FB/Z (ver relatorio)
SOUND_ROW_SEQ = [None, 9, 8, 10, 8, 13, 14, 74, 33, 33, 15, 16, 34, 30, 31,
                 17, 18, 19, 35, 20, 21, 22, 23, 24, 25, 26, 26, 36, 29, 32,
                 37, 38, 19, 39, 74, 41, 27, 40, 28, 43, 45, 63, 66, 69, 70,
                 3, 2, 6, 4, 75, 1, None, 74]
# Fase 16 frente A (prova: gSoundRowTable/GetSceneSoundRowIndex da
# decompilacao, sound_row.c; indice da tabela -> mSeqId):
# - flyover/intro: RACE_KIND_START_GP usa linhas 1..4/6 conforme a
#   pista (padrao linha1=SEQ9; cross/mario/old_luigi_gc linha2=SEQ8;
#   stadium linha3=SEQ10; pinball linha4=SEQ8; coluna de chefe de
#   missao linha6=SEQ14) e RACE_KIND_START_BATTLE linha5=SEQ13.
#   Na ROM europeia sao SEQ sem loop: 8/9/10 ~=10,6 s, 13/14 ~=4,2 s.
# - opcoes/emblema: SCENE_OPTION/SCENE_EMBLEM linha 0x30=48 -> SEQ4
#   (30,72 s, loop). Recordes: SCENE_RECORD linha 0x2f=47 -> SEQ6
#   (15,61 s, loop). Titulo SEQ0 e menus SEQ1 ja iam desde a 15E.
# - volta final: SEQ62 (0x3e) e' jingle de 3,21 s, nao arquivo
#   a062: vai embutido como sfx_final_lap em cada MK2A de pista
#   (audio_sdat.FINAL_LAP_SEQ, igual a estrela SEQ73).
MENU_AUDIO_SEQS = {0, 1, 4, 6}
FLYOVER_AUDIO_SEQS = {8, 9, 10, 13, 14}
# (interno, nome de exibicao, copa, tipo, linha de som ou None)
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
    # Leaf/Lightning na ordem exata de gCupCourseIdTable
    # (race_setup_input.c): Leaf {15,36,37,38}, Lightning
    # {39,23,40,1}. Fase 6 corrigiu: antes old_mario_gc estava
    # na Leaf e old_sky_agb fora das copas (divergencia fase 5).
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
    # old_mario_gc nao esta no switch de som da decompilacao (cai no padrao);
    # usa a SEQ do Mario Circuit (74) como fallback documentado.
    ('old_mario_gc', 'GCN Mario Circuit (nao usada)', 'Extra', 'extra', None),
    ('mini_block_course', 'Block Course (nao usada)', 'Extra', 'extra', 39),
    ('dokan_course', 'Dokan Course (nao usada)', 'Extra', 'extra', None),
    ('donkey_course', 'Donkey Course (nao usada)', 'Extra', 'extra', None),
    ('luigi_course', 'Luigi Course (nao usada)', 'Extra', 'extra', None),
    ('nokonoko_course', 'Nokonoko Course (nao usada)', 'Extra', 'extra', None),
    ('wario_course', 'Wario Course (nao usada)', 'Extra', 'extra', None),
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
# Ordem de personagem do jogo (enum CHARACTER_* da decompilacao).
# (pasta, codigo, nome, desbloqueavel, variantes de kart presentes na ROM)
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
    """internal -> id curto (t00.., b00.., x00.., m00.., c00..)."""
    counters, out = Counter(), {}
    for internal, _name, _cup, kind, _row in COURSES:
        p = KIND_PREFIX[kind]
        out[internal] = f'{p}{counters[p]:02d}'
        counters[p] += 1
    return out

# COURSE_ID original (race_setup_block.h) por arquivo interno.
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
    """Fase 6: linhas kartAIparam (12) + rank times (3) da pista,
    da ROM do usuario. kartAIparam.bin em KartModelMain.carc
    (480 linhas x 12B); mGapTableScale efetivo = valor/0x3000
    (divisao do carregamento original), gravado ja dividido.
    ranktimeGP.rtt em MainRace.carc: 32 entradas course/cc."""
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
            # RankTimeGp: pesos u16 em 0xa..0x1a, entradas 8B em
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
    """MK2O: objetos OBJI do mrNN_tool.nkm (moedas/portoes/
    chefes/placas/caixas de missao) em unidades de modelo.
    Header 32B: magic MK2O, ver, n, n_grupos, n_pontos.
    Registro 48B: pos[3] fx32, escala fx12, yaw_deg fx32,
    u16 kind, s16 group, s16 settings[8], pad. v2 anexa
    grupos PATH + pontos POIT; v3 (fase 10) anexa o spawn
    KTPS do mrNN_tool (pos fx32 modelo + yaw_deg fx32) --
    nos palcos MR_stage o course_map nao tem KTPS e o spawn
    e' por missao (mr09/mr10 no mesmo MR_stage1 diferem)."""
    info = parse_nkm(nkm)
    sec = info['sections']['OBJI']
    recs = []
    if sec['present'] and sec['count']:
        o, r = sec['offset'], sec['record_size']
        recs = [nkm[o+8+i*r:o+8+(i+1)*r] for i in range(sec['count'])]
    # Fase 9: PATH/POIT (group entries dos chefes) no MK2O v2.
    # POIT 20B: pos fx12 mundo, u8 idx, u8 flag, s16 value,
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
    # Fase 10: KTPS (spawn) do mrNN_tool.nkm, 1 registro 28B:
    # pos fx12 mundo + yaw_deg fx12 em +16 (mesmo layout do
    # KTPS do course_map, ver build_race_bin).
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
        pos = [s32(b, j) / 16 for j in (0, 4, 8)]  # mundo fx12 -> modelo fx32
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
    """MK2C: cadeia de cameras CAME+PATH+POIT do Award (fase 8).
    Header 32B: magic MK2C, ver, n_entries, n_points, n_groups.
    Entry 76B = registro CAME com pos/look convertidos mundo
    fx12 -> modelo fx32 (>>4); resto cru. Grupo 8B start/count
    (PATH: u16 start, u16 count no NKM). Ponto 12B pos modelo.
    Fonte: course_map.nkm do Award.carc; struct CourseMapCamera
    da decompilacao (kind 0/1/3/5 + par kind 4 tela de baixo)."""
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


# ------------------------------------------------- fase 6 etapa A: piloto,
# contagem e animacoes de material da pista
def _driver_files(fs, folder, code):
    """Arquivos P_* do personagem: KartModelSub (12) ou Main/MainB (Shy Guy)."""
    want = [f'character/{folder}/P_{code}{suf}' for suf in
            ('.nsbmd', '.nsbtx', '_drive.nsbca', '_spin.nsbca',
             '_win.nsbca', '_lose.nsbca')]
    for carc in ('KartModelSub', 'KartModelMain', 'KartModelMainB'):
        files, _ = open_carc(fs[f'data/{carc}.carc'])
        if all(w in files for w in want):
            return carc, files
    raise ValueError(f'P_{code} nao encontrado completo')

def convert_driver(fs, folder, code):
    """Bundle do piloto animado P_* (drivers/dNN.mk2m): geometria em pose
    de repouso com no por vertice + deltas NSBCA drive/spin/win/lose +
    padrao de face NSBTP (P_faceanim, 2 frames). So o jogador usa (como no
    original; bots usam E_* estatico dentro do bundle do kart)."""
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
    # face NSBTP (character/common/P_faceanim.nsbtp em KartModelMain)
    mat_anims, extra_tex = [], []
    main_files, _ = open_carc(fs['data/KartModelMain.carc'])
    if 'character/common/P_faceanim.nsbtp' in main_files:
        pat = list(parse_nsbtp(
            main_files['character/common/P_faceanim.nsbtp']).values())[0]
        for mat_name in pat['mats']:
            for tex_name, pltt_name in (nsbtp_at(pat, mat_name, fr)
                                        for fr in range(pat['frames'])):
                if tex_name:
                    extra_tex.append((tex_name, pltt_name))
            def face_fn(fr, tex_idx_of, mat_ds, pat=pat, mat_name=mat_name):
                tex_name, pltt_name = nsbtp_at(pat, mat_name, fr)
                return tex_idx_of(tex_name, pltt_name)
            mat_anims.append(dict(name='face', frames=pat['frames'], kind=0,
                                  entries=[(m.name, mat_name, face_fn)]))
    bundle, info = build_bundle(f'driver_{code}', [(m, 0)], texsets,
                                vertex_nodes=True, extra_tex=extra_tex,
                                anim=dict(node_anims=node_anims,
                                          mat_anims=mat_anims))
    _read, checks = validate_mk2m(bundle, info)
    return dict(bundle=bundle, info=info, checks=checks,
                valid=all(c['ok'] for c in checks), source=carc,
                nodes=[n['name'] for n in m.nodes])

def convert_countdown(fs):
    """Bundle da contagem original (countdown.mk2m): count.nsbmd +
    start.nsbmd (Race_us, texto em ingles como a UI da fase 5) com
    NSBCA+NSBMA dos dois e NSBTP do count (3-2-1). Modelos: [0]=count,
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
    bundle, info = build_bundle('countdown', specs, texsets,
                                vertex_nodes=True, extra_tex=extra_tex,
                                anim=dict(node_anims=node_anims,
                                          mat_anims=mat_anims))
    _read, checks = validate_mk2m(bundle, info)
    return dict(bundle=bundle, info=info, checks=checks,
                valid=all(c['ok'] for c in checks))

def course_mat_anims(files, models):
    """Animacoes de material da pista (course_model[_V].nsbta/.nsbtp) ->
    (anim_dict, extra_tex). So materiais que existem nos modelos; frames
    longos demais (>1200) sao amostrados com passo p/ caber (sky de
    4800f vira passo 4 = 1200f, mesmo periodo total)."""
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


# Fase 16 frente B: NSBTP cujo frame NAO e relogio -- e escolha fixa por
# instancia/kart (decompilacao): cow settings[0] (cow.c DrawCow),
# TownMonte aleatorio por monte (town_monte.c InitTownMonteObjects),
# car_a/truck_a cor do veiculo, balloon cor do kart (balloon_draw.c).
# Assar como mat_anim faria o main ciclar frame = race.frame % frames
# (todas as instancias piscando juntas): ficam de fora, modelo desenha
# com a textura do frame 0, como na fase 15.
MAPOBJ_PAT_STATIC_CHOICE = {'cow', 'TownMonte', 'car_a', 'truck_a',
                            'balloon'}


def mapobj_anims(files, specs, warnings):
    """Animacoes dos MapObj da pista (MapObj/*.nsbca/.nsbtp/.nsbta/
    .nsbma do .carc) -> (node_anims, mat_anims, extra_tex,
    vertex_node_ids). Fase 16 frente B: antes so course_model[_V]
    tinha animacao assada; chandelier/picture/move_tree/sun/bridge/
    PakkunMouth/kanoke_64/water_efct (NSBCA), bound/flipper/kuribo/
    crab/choropu/teresa/ob_pakkun_sf/basabasa/kamome/poo/FireBall/
    shine16 (NSBTP), flipper/RainStar/mkd_ef_burner/mkd_ef_bubble
    (NSBTA) e water_efct (NSBMA) desenhavam estaticos ou nem isso.
    Convencao de nome (runtime, scene.c): node_anim = nome do modelo
    NSBMD (<=15 chars no registro); mat_anim = '<stem>_pat|_srt|_col'.
    NSBCA quantizada s16 (fase 11) + vert_nodes so nos modelos com
    NSBCA. Arquivo sem modelo correspondente (bk_wave.nsbca/.nsbma do
    Banshee: nenhum Draw carrega na decompilacao) vira warning.
    Formato MK2M inalterado (v2 da fase 6): asset antigo sem essas
    animacoes continua valido, runtime desenha estatico (fallback)."""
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
            warnings.append(f'{fname}: sem modelo MapObj correspondente, '
                            'animacao ignorada')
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
    """MapObj/grpconf.tbl do MainRace.carc (fase 17: shape/extents
    de colisao dos MapObj). Cache por id(fs) p/ nao reabrir o carc
    em cada pista; falha vira b'' (trailer GRP1 vazio, runtime cai
    p/ extents dos KindData) em vez de derrubar a conversao."""
    key = id(fs)
    if key not in _grpconf_cache:
        try:
            files, _ = open_carc(fs['data/MainRace.carc'])
            _grpconf_cache[key] = files.get('MapObj/grpconf.tbl', b'')
        except Exception:
            _grpconf_cache[key] = b''
    return _grpconf_cache[key]

def convert_course(fs, internal, kartparam, charparam):
    """Uma pista completa: bundle MK2M + race MK2R validados.
    MapObj que falhar vira warning (nao derruba a pista); modelo principal
    ou KCL/NKM falhando levanta excecao p/ o chamador registrar a falha."""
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
        raise ValueError('nenhum modelo convertivel')
    anim, extra_tex = course_mat_anims(files, models)
    # Fase 16 frente B: animacoes dos MapObj no mesmo MK2M v2.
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
                                vertex_nodes=mo_vnodes or False)
    vram = sum(t['vram_bytes'] for t in info['textures'])
    reduced = False
    if vram > VRAM_TEXTURE_LIMIT and any(t['gs_format'] == 2 for t in info['textures']):
        # CT32 estouraria a VRAM: requantiza tudo p/ PSMT8/PSMT4.
        bundle, info = build_bundle(internal, specs, texsets, force_psmt8=True,
                                    anim=anim, extra_tex=extra_tex,
                                    vertex_nodes=mo_vnodes or False)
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

def convert_kart(carcs, folder, code, variant):
    """Personagem (E_*) + kart (kart_*_<variante>) num bundle MK2M.
    Mario/a sai do KartModelMain p/ kart.mk2m ficar identico ao de antes;
    o resto prefere MainA/MainB (conjuntos completos) e cai p/ Main."""
    if folder == 'mario' and variant == 'a':
        order = ['KartModelMain', 'KartModelMainA', 'KartModelMainB']
    else:
        order = ['KartModelMainA', 'KartModelMainB', 'KartModelMain']
    wanted = [(f'kart/{folder}/kart_{code}_{variant}.nsbmd', 'model'),
              (f'character/{folder}/E_{code}.nsbmd', 'model'),
              (f'kart/{folder}/kart_{code}_{variant}.nsbtx', 'tex'),
              (f'character/{folder}/E_{code}.nsbtx', 'tex')]
    specs, texsets, models, sources = [], [], [], []
    for fname, kind in wanted:
        carc, data = _find_in_carcs(carcs, fname, order)
        sources.append(f'{carc}.carc/{fname}')
        if kind == 'model':
            ms, emb = parse_nsbmd(data, f'{carc}.carc/' + fname)
            if emb:
                texsets.append(emb)
            for m in ms:
                models.append(m); specs.append((m, 0))
        else:
            texsets.append(TexSet(data, u32(data, 16), f'{carc}.carc/' + fname))
    bundle, info = build_bundle(f'kart_{code}_{variant}', specs, texsets)
    vram = sum(t['vram_bytes'] for t in info['textures'])
    if vram > VRAM_TEXTURE_LIMIT and any(t['gs_format'] == 2 for t in info['textures']):
        bundle, info = build_bundle(f'kart_{code}_{variant}', specs, texsets,
                                    force_psmt8=True)
        vram = sum(t['vram_bytes'] for t in info['textures'])
    read, checks = validate_mk2m(bundle, info)
    return dict(bundle=bundle, info=info, read=read, checks=checks,
                models=models, sources=sources, vram=vram,
                valid=all(c['ok'] for c in checks))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('rom', help='.nds ou .zip com o .nds')
    ap.add_argument('--saida', default='assets', help='pasta de saida (padrao assets/)')
    ap.add_argument('--pista', default='cross_course',
                    help='pista legada p/ track.mk2m/race.mk2r (padrao cross_course = Figure-8)')
    ap.add_argument('--sem-audio-pistas', action='store_true',
                    help='nao gera audio/aNNN.mk2a por SEQ (so audio.mk2a da Figure-8)')
    ap.add_argument('--so-essencial', action='store_true',
                    help='so 32 pistas + 6 batalhas + karts (sem extras/mission/cerimonia)')
    args = ap.parse_args()
    out_dir = Path(args.saida); out_dir.mkdir(parents=True, exist_ok=True)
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
                          format='LZ77 tipo 0x10 (header 0x10 + tamanho u24 LE) sobre NARC '
                                 '(BTAF/BTNF/GMIF)')
    report['courses'] = inventory_courses(fs)
    maina_files, _ = open_carc(fs['data/KartModelMainA.carc'])
    kartparam = maina_files.get('kartphysicalparam.bin', b'')
    charparam = maina_files.get('charphysicalparam.bin', b'')
    carcs = {}
    for carc in ('KartModelMain', 'KartModelMainA', 'KartModelMainB'):
        carcs[carc], _ = open_carc(fs[f'data/{carc}.carc'])
    failures = []
    # ---- pista legada (padrao cross_course / Figure-8), com cache p/ reusar
    course_cache = {}
    def get_course(internal):
        if internal not in course_cache:
            course_cache[internal] = convert_course(fs, internal, kartparam, charparam)
        return course_cache[internal]
    pista = args.pista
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
    # ---- kart legado: Mario kart_MR_a + E_MR (= karts/k00.mk2m)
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
    # ---- estimativas PS2 (pista legada)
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
        # Estereo 18k->11k; depois mono 16k->10k (SEQ longa).
        # Fase 16: degrau 11k estereo antes do mono -- com o jingle
        # da volta final embutido (+20.256 B), SEQ18/33 (76 s, 12k
        # estereo, folga de 12-13 KB na fase 15) estouravam por
        # ~8 KB e cairiam p/ mono 16k; 11k estereo cabe e mantem
        # o estereo. Flyover (include_extras=False, sem loop, sem
        # reserva de vozes: vozes so sobem depois, com a pista)
        # cabe a 18k estereo com folga (~239 KB de SPU2 no pior).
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
            print(f'audio SEQ{seq}: {rate}Hz mono={mono} nao cabe '
                  f"({meta['spu2']['total']}), tentando menor",
                  flush=True)
        return blob, meta
    _prog(5, 'vozes e musica inicial...')
    # ---- audio legado (Figure-8, SEQ74) - nao pode quebrar
    audio_meta = None
    audio_error = None
    audio_bin = None
    voice_rows = []
    voice_reserve = 0
    try:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import audio_sdat
        # vozes primeiro (fase 6B): 13 sets, so os 8 dos corredores
        # sobem p/ a SPU2; reserva = soma dos 8 sets mais pesados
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
        print(f'vozes: reserva SPU2 (8 sets) {voice_reserve} B', flush=True)
        audio_bin, audio_meta = build_audio_budget(74)
        (out_dir / 'audio.mk2a').write_bytes(audio_bin)
        print(f"audio.mk2a {len(audio_bin)} B, SPU2 "
              f"{audio_meta['spu2']['total']}/{audio_meta['spu2']['limit']} B, "
              f"musica SEQ{audio_meta['music']['seq']} "
              f"{audio_meta['music']['total_sec']}s", flush=True)
    except Exception as e:
        audio_error = e
        try:
            (out_dir / 'audio.mk2a').unlink()
        except FileNotFoundError:
            pass
        print(f'ERRO: audio NAO gerado ({type(e).__name__}: {e})')
        print('ERRO: o jogo vai rodar SEM SOM. Tire uma foto desta janela.')
    report['audio'] = audio_meta
    report['voices'] = voice_rows
    report['voice_reserve_spu2'] = voice_reserve
    # ---- previews da pista legada (a partir do binario relido)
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
    _prog(15, 'pistas...')
    # ---- TODAS as pistas
    ids = course_ids()
    track_rows = []
    wanted = [c for c in COURSES
              if not args.so_essencial or c[3] in ('race', 'battle')]
    for _pi, (internal, display, cup, kind, sound_row) in enumerate(wanted):
        tid = ids[internal]
        _prog(15 + 30 * _pi / max(1, len(wanted)), f'pista {tid} {display}')
        seq = SOUND_ROW_SEQ[sound_row] if sound_row is not None else None
        try:
            r = get_course(internal)
        except Exception as e:
            failures.append(dict(kind='track', id=tid, internal=internal,
                                 name=display, essential=kind in ('race', 'battle'),
                                 error=f'{type(e).__name__}: {e}'))
            print(f'FALHA pista {tid} {internal}: {type(e).__name__}: {e}', flush=True)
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
        print(f"{tid} {internal} ({display}): modelo {row['model_bytes']} B, "
              f"{row['triangles']} tri, VRAM tex {row['vram_textures']} B"
              f"{' ESTOURA' if not row['vram_ok'] else ''}, "
              f"race {row['race_bytes']} B, valido={row['valid']}", flush=True)
    _prog(45, 'karts...')
    # ---- TODOS os personagens/karts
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
                print(f'FALHA kart {kid} {folder}/{variant}: '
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
                  f"VRAM tex {row['vram_textures']} B, valido={row['valid']}",
                  flush=True)
    _prog(55, 'pilotos animados...')
    # ---- pilotos animados P_* + contagem original (fase 6 etapa A)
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
            print(f"d{ci:02d} {display} piloto P_{code}: {row['model_bytes']} B, "
                  f"valido={row['valid']}", flush=True)
        except Exception as e:
            failures.append(dict(kind='driver', id=f'd{ci:02d}', internal=folder,
                                 name=f'{display} piloto', essential=ci < 12,
                                 error=f'{type(e).__name__}: {e}'))
            print(f'FALHA piloto d{ci:02d} {display}: {type(e).__name__}: {e}',
                  flush=True)
    countdown_row = None
    try:
        r = convert_countdown(fs)
        (out_dir / 'countdown.mk2m').write_bytes(r['bundle'])
        countdown_row = dict(model='countdown.mk2m',
                             model_bytes=len(r['bundle']),
                             anim=r['info']['anim'], valid=bool(r['valid']))
        print(f"countdown.mk2m {countdown_row['model_bytes']} B, "
              f"valido={countdown_row['valid']}", flush=True)
    except Exception as e:
        failures.append(dict(kind='countdown', id='countdown', internal='Race',
                             name='contagem 3-2-1/GO', essential=False,
                             error=f'{type(e).__name__}: {e}'))
        print(f'FALHA countdown: {type(e).__name__}: {e}', flush=True)
    # ---- audio por SEQ (deduplicado), um arquivo por musica
    # Fase 15E: SEQ0 titulo + SEQ1 menus. Fase 16 frente A:
    # + SEQ4 opcoes/emblema, SEQ6 recordes (MK2A completo, igual
    # a000/a001: SFX de menu residentes) e flyover SEQ8/9/10/13/14
    # (so music_l/r, sem loop e sem SFX/vozes: a intro nao toca
    # SFX, o upload e' curto e a pista+vozes sobem na largada).
    # Volta final SEQ62 nao vira a062: jingle embutido
    # sfx_final_lap nos MK2A completos (ver audio_sdat.py).
    audio_rows = []
    audio_by_seq = {}
    if audio_meta is not None:
        seqs = sorted({r['audio_seq'] for r in track_rows}
                      | MENU_AUDIO_SEQS | FLYOVER_AUDIO_SEQS)
        if args.sem_audio_pistas:
            seqs = [74] if 74 in seqs else []
        for _ai, seq in enumerate(seqs):
            fname = f'audio/a{seq:03d}.mk2a'
            _prog(60 + 25 * _ai / max(1, len(seqs)), f'musica SEQ{seq}')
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
                      f"cabe={row['spu2_fits']}", flush=True)
            except Exception as e:
                failures.append(dict(kind='audio', id=f'a{seq:03d}',
                                     internal=f'SEQ{seq}', name=f'musica SEQ{seq}',
                                     essential=False,
                                     error=f'{type(e).__name__}: {e}'))
                print(f'FALHA audio SEQ{seq}: {type(e).__name__}: {e}', flush=True)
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
                         naming='tracks/t00-t31 (corrida), b00-b05 (batalha), '
                                'x00-x06 (extras), m00-m03 (mission), c00-c02 '
                                '(cerimonia); karts/k00-k26; audio/aNNN.mk2a '
                                'por SEQ; raiz: track/kart/race/audio legados')
    _prog(85, 'menus/HUD originais (UI)...')
    # ---- UI original de menu/HUD (fase 5, frente A): assets/ui/*.mk2u
    # Falha aqui nao derruba pistas/karts/audio: o runtime tem fallback
    # limpo sem UI (primitivas), mas o erro fica no relatorio/manifest.
    ui_rows = []
    try:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import ui_assets
        ui_rows = ui_assets.generate_ui(fs, out_dir)
    except Exception as e:
        print(f'ERRO: UI nao gerada ({type(e).__name__}: {e})')
        failures.append(dict(kind='ui', id='ui', internal='ui_assets',
                             name='UI menu/HUD', essential=False,
                             error=f'{type(e).__name__}: {e}'))
    _prog(88, 'fonte e textos originais...')
    # ---- fonte/rotulos/textos originais (fase 6B): font.mk2f
    font_meta = None
    try:
        import font_assets
        font_blob, font_meta = font_assets.build_font(fs, open_carc)
        (out_dir / 'font.mk2f').write_bytes(font_blob)
        print(f"font.mk2f {len(font_blob)} B, {font_meta['strings']} "
              f"textos BMG, {font_meta['labels']} rotulos BNLL", flush=True)
    except Exception as e:
        print(f'ERRO: fonte nao gerada ({type(e).__name__}: {e})')
        failures.append(dict(kind='font', id='font', internal='font_assets',
                             name='fonte NFTR/BMG/BNLL', essential=False,
                             error=f'{type(e).__name__}: {e}'))
    report['font'] = font_meta
    report['ui'] = [dict(bundle=r['bundle'], file=r['file'],
                         images=r['images'], layouts=r['layouts'],
                         bytes=r['bytes'], vram_unique=r['vram_unique'],
                         warnings=r['warnings']) for r in ui_rows]

    # ---- fase 6 etapa C: objetos de missao, staff ghosts,
    # creditos e trofeus da cerimonia (assets externos da ROM
    # do usuario; nada disso vai no pacote do jogo)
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
        # creditos: strings UTF-16 do staffRoll.bmg (ingles; a ROM
        # europeia traz outras linguas em StaffRoll_*.carc)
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
        # trofeus 3D da cerimonia (Result.carc T_*_a/b/c)
        files, _ = open_carc(fs['data/Scene/Result.carc'])
        (out_dir / 'award').mkdir(exist_ok=True)
        for fname in sorted(files):
            if fname.startswith('T_') and fname.endswith('.nsbmd'):
                try:
                    ms, emb = parse_nsbmd(files[fname],
                                          'Result.carc/' + fname)
                    texsets = [emb] if emb else []
                    bundle, _info = build_bundle(
                        fname[:-6], [(m, 0) for m in ms], texsets)
                    (out_dir / 'award' /
                     (fname[:-6] + '.mk2m')).write_bytes(bundle)
                    fase6_rows['trophies'] += 1
                except Exception as e:
                    failures.append(dict(
                        kind='trophy', id=fname, internal='Result',
                        name=fname, essential=False,
                        error=f'{type(e).__name__}: {e}'))
        # fase 7: modelos 3D dos objetos/chefes de missao
        # (data/MissionRun/*.nsbmd + NSBCA quando existe). Kinds
        # conferidos na decompilacao: 104 moeda, 110 portao,
        # 345 placa, 501 boss_donketu, 502 king_ice_donketu,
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
                    # fase 11: TODAS as NSBCA do arquivo, nome
                    # original, quantizadas s16 (runtime escolhe por
                    # estado: scene_find_boss_anim). Antes so a 1a,
                    # nome 'anim', float -- 1 animacao por chefe.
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
                    anim=anim, vertex_nodes=anim is not None)
                (out_dir / 'missions' /
                 f'model_{base}.mk2m').write_bytes(bundle)
                fase6_rows['mission_models'] += 1
            except Exception as e:
                failures.append(dict(
                    kind='mission_model', id=base,
                    internal='MissionRun', name=base,
                    essential=False,
                    error=f'{type(e).__name__}: {e}'))
        # fase 8: camera original da cerimonia (CAME do Award),
        # caixa de missao (box+question do MainRace.carc; o OBJI
        # 11 dos mrNN_tool e a caixa destrutivel/coletavel) e
        # .prm dos chefes (parametros crus, como os ghosts).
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
            bundle, _info = build_bundle('itembox', specs, texsets)
            (out_dir / 'missions' /
             'model_itembox.mk2m').write_bytes(bundle)
            fase6_rows['mission_box'] = 1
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
        print(f"fase6: {fase6_rows['missions']} missoes mk2o, "
              f"{fase6_rows['ghosts']} staff ghosts, "
              f"{fase6_rows['credits_lines']} linhas de creditos, "
              f"{fase6_rows['trophies']} trofeus, "
              f"{fase6_rows.get('mission_models', 0)} modelos de missao",
              flush=True)
    except Exception as e:
        print(f'ERRO: assets fase 6 nao gerados ({type(e).__name__}: {e})')
        failures.append(dict(kind='fase6', id='fase6', internal='fase6',
                             name='missoes/ghosts/creditos/trofeus',
                             essential=False,
                             error=f'{type(e).__name__}: {e}'))
    report['fase6'] = fase6_rows
    # ---- manifest.txt: chaves legadas primeiro (runtime atual), depois tudo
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
        '# MKDS-PS2 assets - gerado por converter.py da ROM do usuario',
        '# Caminhos relativos a assets/ (runtime prefixa host:assets/ ou mass:/MKDSPS2/assets/)',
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
        '# --- todas as pistas/karts/audio (runtime novo le daqui) ---',
        'naming=tracks/t00-t31 corrida (8 copas x4), tracks/b00-b05 batalha, '
        'tracks/x00-x06 extras, tracks/m00-m03 mission, tracks/c00-c02 cerimonia, '
        'karts/k00-k26, audio/aNNN.mk2a por SEQ do SDAT (um por vez na SPU2)',
        f'vram_texture_limit={VRAM_TEXTURE_LIMIT}',
        f'tracks_count={len(track_rows)}',
        f'karts_count={len(kart_rows)}',
        f'drivers_count={len(driver_rows)}',
        f"countdown={'countdown.mk2m' if countdown_row else 'AUSENTE'}",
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
        'final_lap_seq=62 (jingle sfx_final_lap embutido nos '
        'MK2A de pista/menu, sem a062)',
        f'failures_count={len(failures)}',
        f"fase6_missions={fase6_rows['missions']}",
        f"fase6_ghosts={fase6_rows['ghosts']}",
        f"fase6_credits_lines={fase6_rows['credits_lines']}",
        f"fase6_trophies={fase6_rows['trophies']}",
        'formato_race=MK2R v3 (secao F6 + trailers FOG1/GHO1/FX14/EPA1/GRP1: params crus, respawn slot, KTPC, settings OBJI, PATH/POIT, KCL/KTPS/KTPJ/CPOI crus fx12 mundo, EPAT, grpconf)',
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
    print(f"validacao pista: {all(c['ok'] for c in town_checks)} "
          f"({sum(c['ok'] for c in town_checks)}/{len(town_checks)}), "
          f"kart: {all(c['ok'] for c in kart_checks)} "
          f"({sum(c['ok'] for c in kart_checks)}/{len(kart_checks)})")
    _prog(100, 'pronto')
    print(f"TOTAL: {totals['race_tracks']} pistas de corrida, "
          f"{totals['battle_tracks']} batalhas, {totals['tracks']} pistas no total, "
          f"{totals['karts']} karts ({totals['characters']} personagens), "
          f"{totals['audio_files']} audios; {totals['all_bytes']} B somados; "
          f"falhas={totals['failures']}, vram_estoura={totals['vram_over']}, "
          f"invalidos={totals['invalid']}")
    print(f'relatorios e previews em {out_dir}/')
    if audio_error is not None:
        print('ERRO: assets gerados SEM audio.mk2a (track/kart/race OK).')
        sys.exit(2)
    if not (out_dir / 'audio.mk2a').is_file() or \
            (out_dir / 'audio.mk2a').stat().st_size == 0:
        print('ERRO: audio.mk2a ausente ou vazio apos a conversao.')
        sys.exit(2)
    essential_fail = [f for f in failures if f.get('essential')]
    if essential_fail:
        print(f"ERRO: {len(essential_fail)} falha(s) essencial(is): "
              + ', '.join(f"{f['id']} {f['internal']}" for f in essential_fail))
        sys.exit(3)


def render_md(r):
    L = []
    a = L.append
    a(f"# Fase 1 MKDS-PS2 — extrator/conversor: medições reais ({r['pista_name']} + kart Mario)\n")
    a(f"ROM: {fmt(r['rom']['size'])} B, código {r['rom']['game_code']}, "
      f"SHA-1 `{r['rom']['sha1']}`, {r['rom']['nitrofs_files']} arquivos no NitroFS.\n")
    a('## 1. Formato .carc e inventário de pistas\n')
    a(f"`.carc` = **{r['carc']['format']}**. Decodificados com sucesso: "
      f"**{r['carc']['decoded_ok']}/{r['carc']['total']}** arquivos .carc da ROM "
      f"(tamanho do NARC confere com o header em todos).\n")
    courses = [c for c in r['courses'] if 'error' not in c]
    a(f"Pistas/arenas em `data/Course/` (sem os `*Tex.carc`): **{len(courses)}**. "
      f"Cada uma tem `course_model.nsbmd` (+ `_V` skybox na maioria), "
      f"`course_collision.kcl`, `course_map.nkm` e modelos `MapObj/*.nsbmd` "
      f"(com TEX0 embutido); as texturas da pista ficam no `*Tex.carc` irmão "
      f"(`course_model.nsbtx` + `_V.nsbtx` + minimapa 2D NCGR/NCLR/NSCR).\n")
    a('| pista | .carc | NARC | Tex.carc | course_model | _V | KCL | NKM | MapObj |')
    a('|---|---:|---:|---:|---:|---:|---:|---:|---:|')
    for c in sorted(courses, key=lambda x: x['carc']):
        a(f"| {c['course']} | {fmt(c['carc'])} | {fmt(c['narc'])} | "
          f"{fmt(c['tex_carc']) if c['tex_carc'] else '—'} | {fmt(c['course_model'])} | "
          f"{fmt(c['course_model_V'])} | {fmt(c['kcl'])} | {fmt(c['nkm'])} | {c['mapobj_models']} |")
    t = r['town']
    a(f"\n## 2. Pista escolhida: {r['pista_name']}\n")
    a(f"`{r['pista_name']}.carc` {fmt(t['carc'])} B → NARC {fmt(t['narc'])} B; "
      f"`{r['pista_name']}Tex.carc` {fmt(t['tex_carc'])} B → NARC {fmt(t['tex_narc'])} B.\n")
    a('Arquivos dentro dos dois .carc:\n')
    for n, s in t['files'].items(): a(f'- `{n}` — {fmt(s)} B')
    for n, s in t['tex_files'].items(): a(f'- (Tex) `{n}` — {fmt(s)} B')
    k = t['kcl']
    a(f"\nKCL: {fmt(k['size'])} B, {fmt(k['num_positions'])} posições, "
      f"{fmt(k['num_triangles'])} triângulos de colisão (prismas de 16 B), "
      f"octree {fmt(k['octree_bytes'])} B; bounds X[{k['bounds_min'][0]:.0f}..{k['bounds_max'][0]:.0f}] "
      f"Y[{k['bounds_min'][1]:.0f}..{k['bounds_max'][1]:.0f}] Z[{k['bounds_min'][2]:.0f}..{k['bounds_max'][2]:.0f}] "
      f"(unidades de mundo do jogo).")
    nkm = t['nkm']
    a(f"\nNKM: {fmt(nkm['size'])} B, versão {hex(nkm['version'])}, header {nkm['header_size']} B, "
      f"offsets de seção relativos ao fim do header. Seções:")
    for name, s in nkm['sections'].items():
        if s['present']:
            a(f"- {name}: @{s['offset']} tamanho {fmt(s['size'])} B"
              + (f", {s['count']} registros de {s['record_size']} B" if s['count'] else ''))
        else:
            a(f"- {name}: ausente/vazia ({s['size']} B)")
    if nkm.get('ktps'):
        a(f"\nKTPS (posicao de largada do jogador): pos {nkm['ktps'][0]['pos']} "
          f"(unidades de mundo), registro cru `{nkm['ktps'][0]['raw']}`; "
          f"KTP2: {nkm['ktp2'][0]['pos'] if nkm.get('ktp2') else '—'}; "
          f"KTPJ: {nkm.get('ktpj_count')} pontos de respawn.")
    for title, models in (('Modelos da pista', t['models']),
                          ('Kart + personagem', r['kart']['models'])):
        a(f'\n## {title}\n')
        a('| modelo | NSBMD | nós | mats | shapes | posScale | vértices hdr/parse | tri+quad hdr/parse | triângulos saída | bounds (unid. modelo) |')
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
        a(f"Modelos {bundle['num_models']}, materiais {bundle['num_materials']}, "
          f"batches {bundle['num_batches']}, texturas {bundle['num_textures']}, "
          f"vértices (soup) {fmt(bundle['num_vertices'])}, triângulos {fmt(bundle['num_triangles'])}. "
          f"Seções: " + ', '.join(f"{k} {fmt(v)} B" for k, v in bundle['section_sizes'].items()) + '.')
        a(f"UV final: U[{bundle['uv_range'][0]:.3f}..{bundle['uv_range'][1]:.3f}] "
          f"V[{bundle['uv_range'][2]:.3f}..{bundle['uv_range'][3]:.3f}] "
          f"(após deslocar por períodos inteiros por triângulo; cabe no s16 4.12 ±8).")
        if bundle['missing_textures']:
            a(f"Texturas não encontradas: {bundle['missing_textures']}")
        a('\n| textura | dim | DS | GS | cores únicas→paleta | exata | MAE | dados | CLUT | VRAM |')
        a('|---|---|---|---|---|---|---:|---:|---:|---:|')
        for x in bundle['textures']:
            a(f"| {x['name']} | {x['w']}x{x['h']} | {x['ds_format_name']} | {x['gs_format']} | "
              f"{x['unique_colors']}→{x['palette_colors']} | {'sim' if x['exact'] else 'não'} | "
              f"{x['mae']:.2f} | {fmt(x['data_bytes'])} | {fmt(x['clut_bytes'])} | {fmt(x['vram_bytes'])} |")
        a(f"\nVRAM de texturas: **{fmt(bundle['vram_textures_raw'])} B** ({kib(bundle['vram_textures_raw'])}); "
          f"se cada textura+CLUT fosse alocada em páginas de 8 KiB: {fmt(bundle['vram_textures_page8k'])} B.")
        fails = [c for c in bundle['validation'] if not c['ok']]
        a(f"Validação relendo o binário: **{len(bundle['validation']) - len(fails)}/"
          f"{len(bundle['validation'])} checks OK**" +
          ('' if not fails else f"; FALHAS: {fails}"))
    p = r['ps2']
    a('\n## Estimativas PS2 (640x448i)\n')
    a(f"- VRAM total {fmt(p['vram_total'])} B; framebuffers CT32x2 {fmt(p['framebuffers'])} B; "
      f"Z16 {fmt(p['zbuffer'])} B; sobra **{fmt(p['vram_free_after_fb'])} B** "
      f"({kib(p['vram_free_after_fb'])}) antes de fontes/reserva.")
    a(f"- Texturas da pista {fmt(p['town_textures_vram'])} B + 8 karts/personagens "
      f"(limite superior 8x o bundle do Mario: {fmt(p['kart8_textures_vram_upper'])} B) = "
      f"**{fmt(p['town_plus_8kart_vram'])} B** — cabe folgado na sobra, mesmo com "
      f"páginas de 8 KiB por textura da pista ({fmt(p['town_textures_vram_page8k'])} B).")
    a(f"- RAM: bundle da pista {fmt(p['ram_town_bundle'])} B + KCL cru {fmt(p['ram_kcl'])} B + "
      f"NKM cru {fmt(p['ram_nkm'])} B; kart+personagem {fmt(p['ram_kart_bundle'])} B "
      f"(x8 = {fmt(p['ram_kart8_upper'])} B). Tudo muito abaixo dos orçamentos "
      f"(pista ~6 MB, karts ~4 MB do doc de arquitetura).")
    a(f"- Triângulos/frame (estimativa): pista+skybox+MapObj (1 instância de cada) "
      f"{fmt(p['tri_town_total'])} + 8x(kart+personagem) {fmt(8 * p['tri_kart_driver'])} = "
      f"**{fmt(p['tri_scene_estimate'])}** — trivial p/ VU1/GS a 60 fps; "
      f"**não precisa LOD, corte nem streaming** p/ geometria/textura nesta pista. "
      f"O gargalo do port é lógica/física/áudio, não renderização.")
    a('\n## Limitações / não parseado\n')
    a('- Animações NSBCA/NSBTA/NSBTP/NSBMA convertidas desde a fase 6 (pilotos, pistas, chefes); '
      'texturas animadas (água, céu, TownMonte ob_Tmonte.2/.3 via NSBTP) ficam '
      'estáticas no frame 0 do material.')
    a('- Personagem do jogador P_MR: parseado (7 nós, contagens conferem), mas '
      'não convertido — usa skinning por envelope (comandos de matriz dentro da '
      'display list + seção evpMtx), que o conversor ainda não aplica. O E_MR '
      '(personagem dos oponentes, 1 nó) foi convertido.')
    a('- MapObj convertidos em espaço local com flag bit2 (runtime não desenha); '
      'posicionamento/instâncias vêm do OBJI do NKM e são lógica do jogo (fase 2).')
    a('- Iluminação DS (luzes direcionais/toon) não assada: normal, cor do '
      'vértice, diffuse/ambient e bitmask de luzes vão no binário p/ o loader '
      'fazer luz simples; preview usa só textura x cor do vértice.')
    a('- Escala modelo→mundo: posições saem em unidades de modelo '
      '(cru/4096*posScale). Comparando bounds do modelo com o KCL, o runtime '
      'parece aplicar ~16x (Luigi Circuit bate exato nos 3 eixos; na town o '
      'KCL se estende além do modelo visual). Confirmar no código do jogo '
      'antes de fixar a constante.')
    a('- Minimapa 2D (NCGR/NCLR/NSCR), HUD, itens e áudio SDAT fora do escopo '
      'desta fase.')
    if 'all' in r:
        al = r['all']; tot = al['totals']
        a(f"\n## Todas as pistas/karts/audio\n")
        a(f"{tot['race_tracks']} pistas de corrida + {tot['battle_tracks']} batalhas "
          f"({tot['tracks']} no total), {tot['karts']} karts de "
          f"{tot['characters']} personagens, {tot['audio_files']} arquivos de audio "
          f"por SEQ; soma {fmt(tot['all_bytes'])} B. Limite de VRAM de texturas "
          f"por pista: {fmt(al['vram_texture_limit'])} B; estouram: "
          f"{tot['vram_over'] or 'nenhuma'}; invalidos: {tot['invalid'] or 'nenhum'}; "
          f"falhas: {tot['failures']}.\n")
        a('| id | pista | copa | modelo | tri | VRAM tex | race | audio SEQ | valido |')
        a('|---|---|---|---:|---:|---:|---:|---:|---|')
        for t in al['tracks']:
            a(f"| {t['id']} | {t['name']} ({t['internal']}) | {t['cup']} | "
              f"{fmt(t['model_bytes'])} | {fmt(t['triangles'])} | "
              f"{fmt(t['vram_textures'])}{' ESTOURA' if not t['vram_ok'] else ''} | "
              f"{fmt(t['race_bytes'])} | {t['audio_seq']} | {t['valid']} |")
        a('\n| id | personagem | kart | bytes | tri | VRAM tex | valido |')
        a('|---|---|---|---:|---:|---:|---|')
        for k in al['karts']:
            a(f"| {k['id']} | {k['character']} | kart_{k['code']}_{k['variant']} | "
              f"{fmt(k['model_bytes'])} | {fmt(k['triangles'])} | "
              f"{fmt(k['vram_textures'])} | {k['valid']} |")
        a('\n| audio | SEQ | bytes | SPU2 | cabe | seg | Hz |')
        a('|---|---:|---:|---:|---|---:|---:|')
        for x in al['audio']:
            a(f"| {x['file']} | {x['seq']} | {fmt(x['bytes'])} | "
              f"{fmt(x['spu2_total'] or 0)}/{fmt(x['spu2_limit'] or 0)} | "
              f"{x['spu2_fits']} | {x['music_sec']} | {x['rate']} |")
        for f in al['failures']:
            a(f"- FALHA {f['kind']} {f['id']} {f['internal']} ({f['name']}): {f['error']}")
    return '\n'.join(L) + '\n'

if __name__ == '__main__':
    main()
