#!/usr/bin/env python3
# audio_sdat.py - MKDS-PS2 fase 3: sound_data.sdat (ROM do usuario) ->
# audio.mk2a com amostras Sony SPU ADPCM prontas p/ audsrv/SPU2.
#
# O que faz, sem asset Nintendo no pacote (tudo gerado da ROM dele):
#  - parse do SDAT (INFO/FAT/FILE): SSEQ, SSAR, SBNK, SWAR/SWAV
#  - decodifica SWAV IMA-ADPCM (tipo 2, o unico presente no MKDS)
#  - sequenciador SSEQ/SSAR offline em Python (notas, programa, volume,
#    pan, pitch bend, portamento simples, tempo, jump/loop, ADSR do SBNK)
#  - renderiza a musica da pista (Figure-8/cross = SEQ 74, confirmado em
#    mkds-main src/Main/Sound/sound_row.c: COURSE_ID_CROSS -> linha 7 ->
#    seq 0x4a) em estereo, com intro + loop, e os SFX essenciais do SSAR0
#    (contagem 0x27, GO 0x28, hop/drift 0xcf, carga pronta 0xd1,
#    boost/mini-turbo 0x9f, colisao 0x80, motor 0xb2)
#  - codifica Sony SPU ADPCM (blocos de 16 B / 28 amostras, flags de
#    loop start/end) com header APCM de 16 B que o audsrv espera
#    (byte5=canais, byte6=loop, u32@8=pitch SPU2 0x1000=48000 Hz).
#
# Orcamento SPU2: amostras sobem a partir de 0x5010 (audsrv), teto
# 2.097.152 B. Musica estereo a 18 kHz (intro+loop ~72,5 s) ~= 1,49 MB;
# SFX mono somam dezenas de KB. O relatorio imprime os numeros reais.
import math
import struct

import numpy as np

# ---------------------------------------------------------------- SDAT
def _u16(b, o): return struct.unpack_from('<H', b, o)[0]
def _u32(b, o): return struct.unpack_from('<I', b, o)[0]

class Sdat:
    def __init__(self, data):
        assert data[:4] == b'SDAT', 'nao e SDAT'
        self.data = data
        # blocos: header 64 B, depois (offset,size) por bloco
        # blocos (offset,size) a partir de 16: SYMB, INFO, FAT, FILE
        self.info_off = _u32(data, 24)
        self.fat_off = _u32(data, 32)
        nfat = _u32(data, self.fat_off + 8)
        self.fat = [struct.unpack_from('<II', data, self.fat_off + 12 + i * 16)
                    for i in range(nfat)]
        self.seq = self._info(0, seq=True)
        self.ssar = self._info(1)
        self.bank = self._info(2, bank=True)
        self.war = self._info(3)
        self._swav_cache = {}
        self._bank_cache = {}

    def _info(self, rec, seq=False, bank=False):
        base = self.info_off + _u32(self.data, self.info_off + 8 + rec * 4)
        cnt = _u32(self.data, base)
        out = []
        for i in range(cnt):
            p = self.info_off + _u32(self.data, base + 4 + i * 4)
            if seq:
                fid, _unk, bnk = struct.unpack_from('<HHH', self.data, p)
                out.append(dict(idx=i, fid=fid, bank=bnk, vol=self.data[p + 6]))
            elif bank:
                fid = _u16(self.data, p)
                wars = list(struct.unpack_from('<4H', self.data, p + 4))
                out.append(dict(idx=i, fid=fid, wars=wars))
            else:
                out.append(dict(idx=i, fid=_u16(self.data, p)))
        return out

    def sub(self, fid):
        o, sz = self.fat[fid]
        return self.data[o:o + sz]

    # ------------------------------------------------------------ SWAV
    def swav(self, war_idx, swav_idx):
        key = (war_idx, swav_idx)
        if key in self._swav_cache:
            return self._swav_cache[key]
        b = self.sub(self.war[war_idx]['fid'])
        cnt = _u32(b, 0x38)
        offs = [_u32(b, 0x3c + i * 4) for i in range(cnt)]
        o = offs[swav_idx]
        end = offs[swav_idx + 1] if swav_idx + 1 < cnt else len(b)
        wt, loop, rate, _time, loopoff_w, nonloop_w = struct.unpack_from(
            '<BBHHHI', b, o)
        raw = b[o + 12:end]
        if wt == 2:      # IMA-ADPCM: header 4 B (pred s16, idx u8, pad)
            pcm = _decode_ima(raw)
        elif wt == 1:    # PCM16
            pcm = np.frombuffer(raw[:len(raw) // 2 * 2], dtype='<i2').astype(np.float32) / 32768.0
        elif wt == 0:    # PCM8
            pcm = (np.frombuffer(raw, dtype=np.int8).astype(np.float32)) / 128.0
        else:
            pcm = np.zeros(0, dtype=np.float32)
        # loop em palavras de 32 bits de dados ADPCM (4 B = 8 amostras IMA)
        loop_start = loopoff_w * 8 if loop else 0
        info = dict(pcm=pcm, rate=rate, loop=bool(loop),
                    loop_start=min(loop_start, max(0, len(pcm) - 1)))
        self._swav_cache[key] = info
        return info

    # ------------------------------------------------------------ SBNK
    def bank_insts(self, bank_idx):
        if bank_idx in self._bank_cache:
            return self._bank_cache[bank_idx]
        bk = self.bank[bank_idx]
        b = self.sub(bk['fid'])
        cnt = _u32(b, 0x38)
        insts = []
        for i in range(cnt):
            p = 0x3c + i * 4
            t, off = b[p], _u16(b, p + 1)
            defs = []  # (lo,hi,swav,slot,base,atk,dec,sus,rel,pan)
            if t == 0:
                pass
            elif t < 16:
                swav, slot = struct.unpack_from('<HH', b, off)
                note, atk, dec, sus, rel, pan = b[off + 4:off + 10]
                defs.append((0, 127, swav, slot, note, atk, dec, sus, rel, pan))
            elif t == 16:  # drum: faixa de notas
                lo, hi = b[off], b[off + 1]
                for k in range(hi - lo + 1):
                    q = off + 2 + k * 12
                    _unk, swav, slot = struct.unpack_from('<HHH', b, q)
                    note, atk, dec, sus, rel, pan = b[q + 6:q + 12]
                    defs.append((lo + k, lo + k, swav, slot, note,
                                 atk, dec, sus, rel, pan))
            elif t == 17:  # key split: 8 regioes
                regions = list(b[off:off + 8])
                n = regions.index(127) + 1 if 127 in regions else 8
                lo = 0
                for k in range(n):
                    q = off + 8 + k * 12
                    _unk, swav, slot = struct.unpack_from('<HHH', b, q)
                    note, atk, dec, sus, rel, pan = b[q + 6:q + 12]
                    defs.append((lo, regions[k], swav, slot, note,
                                 atk, dec, sus, rel, pan))
                    lo = regions[k] + 1
            insts.append(defs)
        out = (bk['wars'], insts)
        self._bank_cache[bank_idx] = out
        return out

_IMA_STEP = [-1, -1, -1, -1, 2, 4, 6, 8]
_IMA_TABLE = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
              34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
              130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371,
              408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166,
              1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
              3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845,
              8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500,
              20350, 22385, 24623, 27086, 29794, 32767]

def _decode_ima(raw):
    if len(raw) < 4:
        return np.zeros(0, dtype=np.float32)
    pred = struct.unpack_from('<h', raw, 0)[0]
    idx = min(88, raw[2])
    out = np.empty((len(raw) - 4) * 2 + 1, dtype=np.float32)
    out[0] = pred / 32768.0
    n = 1
    for byte in raw[4:]:
        for nib in (byte & 0xF, byte >> 4):
            step = _IMA_TABLE[idx]
            diff = step >> 3
            if nib & 1: diff += step >> 2
            if nib & 2: diff += step >> 1
            if nib & 4: diff += step
            pred = pred - diff if nib & 8 else pred + diff
            pred = max(-32768, min(32767, pred))
            idx = max(0, min(88, idx + _IMA_STEP[nib & 7]))
            out[n] = pred / 32768.0
            n += 1
    return out

# ---------------------------------------------------------- sequenciador
# SSEQ: 48 ticks por semibreve (beat). Opcodes de controle usados no MKDS.
def _varlen(b, p):
    v = 0
    while True:
        c = b[p]; p += 1
        v = (v << 7) | (c & 0x7f)
        if not c & 0x80:
            return v, p

def parse_sequence(data, start=0, variant_b=False):
    """Retorna (eventos, loop_tick, total_ticks).
    eventos: lista de dicts ordenada por tick (nota/tempo) com estado da
    trilha (programa, volume, pan, pitch bend) ja aplicado na nota.
    variant_b (fase 7): os sorteios do original viram a variante B
    determinista -- b6 var0=1 (a2 executa o salto) e a0 com programa
    (0x81) usa o teto da faixa; sem variant_b, b6 var0=0 e a0 usa o
    piso (variante A). O wait aleatorio (a0 0x80) fica na media nas
    duas: e' jitter de tempo, nao variante de voz."""
    tracks = {}
    p = start
    if p < len(data) and data[p] == 0xfe:
        p = start + 3
        while p < len(data) and data[p] == 0x93:
            tracks[data[p + 1]] = data[p + 2] | data[p + 3] << 8 | data[p + 4] << 16
            p += 5
        tracks.setdefault(0, p)
    else:
        tracks = {0: start}
    events = []
    loop_tick = None
    total = 0
    for tr, off in sorted(tracks.items()):
        p = off; tick = 0; prog = 0; vol = 127; pan = 64
        bend = 0; bend_range = 2; transpose = 0; porta_time = 0
        stack = []; pos_tick = {}; guard = 0
        vars_ = {}          # variaveis SSEQ (B0-BF/A1/A2)
        cf_tick = None      # 0xcf loop start
        # offsets de trilha sao relativos ao inicio da area de dados
        base = start
        while 0 <= p < len(data) and guard < 400000:
            guard += 1
            pos_tick.setdefault(p, tick)
            op = data[p]; p += 1
            if op < 0x80:  # nota
                vel = data[p]; p += 1
                dur, p = _varlen(data, p)
                events.append(dict(kind='note', tick=tick, dur=dur, track=tr,
                                   note=op + transpose, vel=vel, prog=prog,
                                   vol=vol, pan=pan, bend=bend,
                                   bend_range=bend_range, porta=porta_time))
            elif op == 0x80:
                d, p = _varlen(data, p); tick += d
            elif op == 0x81:
                prog, p = _varlen(data, p)
            elif op == 0x93:
                p += 4
            elif op == 0x94:  # jump: p/ tras = loop; p/ frente segue
                tgt = data[p] | data[p + 1] << 8 | data[p + 2] << 16; p += 3
                if tgt <= p:
                    if loop_tick is None:
                        loop_tick = pos_tick.get(tgt, 0)
                    break
                p = tgt
            elif op == 0x95:  # call
                tgt = data[p] | data[p + 1] << 8 | data[p + 2] << 16; p += 3
                stack.append(p); p = tgt
            elif op == 0xfd:
                if stack: p = stack.pop()
                else: break
            elif op == 0xff:
                break
            elif op == 0xfe:
                p += 2
            elif op == 0xa0:
                # random: <cmd> <min s16> <max s16>. Wait (0x80): media
                # nas duas variantes. Programa (0x81, vozes SSAR2:
                # sorteio do instrumento) e comandos de 1 byte
                # (0xc0..0xdf: pan/vol/transpose/bend): piso na
                # variante A, teto na B (fase 7; antes o programa
                # sorteado era ignorado e ficava o anterior).
                cmd = data[p]; lo = struct.unpack_from('<h', data, p + 1)[0]
                hi = struct.unpack_from('<h', data, p + 3)[0]; p += 5
                v = hi if variant_b else lo
                if cmd == 0x80:
                    tick += max(0, (lo + hi) // 2)
                elif cmd == 0x81:
                    prog = max(0, v)
                elif cmd == 0xc0: pan = max(0, min(127, v))
                elif cmd == 0xc1: vol = max(0, min(127, v))
                elif cmd == 0xc3: transpose = v
                elif cmd == 0xc4: bend = v
                elif cmd == 0xc5: bend_range = max(0, v)
                elif cmd == 0xca: porta_time = max(0, v)
            elif op == 0xa1:
                # variavel: <cmd> <var>; aplica vol/transpose conhecidos
                cmd, var = data[p], data[p + 1]; p += 2
                v = vars_.get(var, 0)
                if cmd == 0xc1: vol = max(0, min(127, v))
                elif cmd == 0xc3: transpose = v
                elif cmd == 0xc0: pan = max(0, min(127, v))
            elif op == 0xa2:
                # if: o proximo comando so executa se var0 != 0. Nas
                # vozes (SSAR2) e' o sorteio entre 2 variantes
                # (b6 var0=random 0..1; a2 94 -> variante B). Fase 7:
                # semantica de verdade -- var0!=0 executa o comando
                # seguinte (nao consome nada aqui); var0==0 pula ele
                # (variante A, fallthrough).
                if vars_.get(0, 0) != 0:
                    continue
                cmd = data[p]; p += 1
                if cmd == 0x94:
                    p += 3          # nao salta: variante A
                elif cmd == 0x95:
                    p += 3
                elif cmd == 0x80 or cmd == 0x81:
                    _v, p = _varlen(data, p)
                elif 0xc0 <= cmd <= 0xdf:
                    p += 1
                elif cmd < 0x80:
                    p += 1; _v, p = _varlen(data, p)
            elif 0xb0 <= op <= 0xbf:
                # aritmetica de variavel: <var u8> <valor s16>
                var = data[p]
                val = struct.unpack_from('<h', data, p + 1)[0]; p += 3
                cur = vars_.get(var, 0)
                if op == 0xb0: vars_[var] = val
                elif op == 0xb1: vars_[var] = cur + val
                elif op == 0xb2: vars_[var] = cur - val
                elif op == 0xb3: vars_[var] = cur * val
                elif op == 0xb6:
                    # random 0..val (nas vozes val=1): A=0, B=1
                    vars_[var] = 1 if (variant_b and val >= 1) else 0
                elif op == 0xb8: vars_[var] = cur | val
                elif op == 0xb9: vars_[var] = cur ^ val
                # demais (div/shift/and/mod): sem uso nos ids usados
            elif 0xc0 <= op <= 0xdf:
                v = data[p]; p += 1
                if op == 0xc0: pan = v
                elif op == 0xc1: vol = v
                elif op == 0xc3: transpose = v - 128 if v >= 128 else v
                elif op == 0xc4: bend = v - 128 if v >= 128 else v
                elif op == 0xc5: bend_range = v
                elif op == 0xca: porta_time = v
                elif op == 0xcf: cf_tick = tick   # loop start
                # c2 master vol, c6 prioridade, c7 mono, c8 tie, c9 porta
                # key, cb..ce ADSR override, d0 vol2, d1..d7:
                # ignorados nesta renderizacao (documentado)
            elif op in (0xe0, 0xe1, 0xe2, 0xe3):
                v = _u16(data, p); p += 2
                if op == 0xe1:
                    events.append(dict(kind='tempo', tick=tick, bpm=v))
            elif op in (0xe4, 0xe5):   # mod type/range: u8
                p += 1
            elif op == 0xfc:
                # loop end: volta p/ o 0xcf (ou inicio). Renderiza 1
                # passagem e marca loop p/ a amostra SPU2 repetir.
                if loop_tick is None:
                    loop_tick = cf_tick if cf_tick is not None else 0
                break
            else:
                break
        total = max(total, tick)
    events.sort(key=lambda e: e['tick'])
    return events, loop_tick, total

def _adsr_env(n, atk, dec, sus, rel, gate_n, rate):
    """Envelope aproximado do DS (valores 0..127 do SBNK).
    Attack exponencial rapido, decay ate sustain, release apos gate."""
    env = np.ones(n, dtype=np.float32)
    sus_lvl = (sus / 127.0) ** 2
    a_n = int(rate * (0.002 + (127 - atk) / 127.0 * 0.25)) if atk < 127 else 1
    if a_n > 1:
        env[:min(a_n, n)] = np.linspace(0.0, 1.0, min(a_n, n), dtype=np.float32) ** 0.5
    d_n = int(rate * (0.02 + (127 - dec) / 127.0 * 1.2))
    if d_n > 1 and a_n < n:
        seg = min(d_n, n - a_n)
        env[a_n:a_n + seg] = np.linspace(1.0, sus_lvl, seg, dtype=np.float32)
        env[a_n + seg:] = sus_lvl
    # release
    r_n = int(rate * (0.01 + (127 - rel) / 127.0 * 0.6))
    if gate_n < n:
        seg = min(r_n, n - gate_n)
        if seg > 0:
            start_lvl = env[gate_n]
            env[gate_n:gate_n + seg] *= np.linspace(1.0, 0.0, seg, dtype=np.float32)
            env[gate_n + seg:] = 0.0
        else:
            env[gate_n:] = 0.0
    return env

def render_events(sdat, bank_idx, events, total_ticks, rate,
                  seq_vol=127, tail_sec=0.3):
    """Renderiza eventos SSEQ/SSAR em estereo float32 (n,2) a `rate` Hz.
    Tempo: mapa tick->segundo a partir dos eventos de tempo (48 ticks/beat)."""
    tempos = [(0, 120)] + [(e['tick'], e['bpm']) for e in events
                            if e['kind'] == 'tempo']
    tempos.sort()
    def tick_to_sec(tick):
        sec = 0.0; prev_t, prev_bpm = tempos[0]
        for t, bpm in tempos[1:]:
            if tick <= t:
                break
            sec += (t - prev_t) / 48.0 * 60.0 / prev_bpm
            prev_t, prev_bpm = t, bpm
        sec += (tick - prev_t) / 48.0 * 60.0 / prev_bpm
        return sec
    total_sec = tick_to_sec(total_ticks) + tail_sec
    n = int(total_sec * rate) + 1
    mix = np.zeros((n, 2), dtype=np.float32)
    wars, insts = sdat.bank_insts(bank_idx)
    master = (seq_vol / 127.0) * 0.9
    for e in events:
        if e['kind'] != 'note' or e['prog'] >= len(insts):
            continue
        defs = insts[e['prog']]
        d = None
        for cand in defs:
            if cand[0] <= e['note'] <= cand[1]:
                d = cand; break
        if d is None and defs:
            d = defs[0]
        if d is None:
            continue
        _lo, _hi, swav_idx, slot, base_note, atk, dec, sus, rel, dpan = d
        if slot > 3 or wars[slot] == 0xffff:
            continue
        sw = sdat.swav(wars[slot], swav_idx)
        if len(sw['pcm']) == 0:
            continue
        semis = (e['note'] - base_note) + e['bend'] / 128.0 * e['bend_range']
        ratio = sw['rate'] / rate * (2.0 ** (semis / 12.0))
        start = int(tick_to_sec(e['tick']) * rate)
        gate_sec = tick_to_sec(e['tick'] + e['dur']) - tick_to_sec(e['tick'])
        gate_n = max(1, int(gate_sec * rate))
        # duracao: gate + release, limitada pelo fim do buffer.
        # dur=0 e' nota tie (c8): toca a amostra inteira (vozes SSAR2
        # sao 1 nota tie de dur 0; sem isto a voz saia muda).
        rel_sec = 0.01 + (127 - rel) / 127.0 * 0.6
        if e['dur'] == 0:
            gate_n = int(len(sw['pcm']) / max(ratio, 1e-6)) + 1
        want = min(n - start, gate_n + int(rel_sec * rate))
        if want <= 0:
            continue
        # leitura com loop do SWAV
        pos = np.arange(want, dtype=np.float64) * ratio
        src = sw['pcm']
        if sw['loop'] and len(src) > sw['loop_start'] + 8:
            ls = sw['loop_start']; llen = len(src) - ls
            idx = np.where(pos < len(src), pos,
                           ls + np.mod(pos - ls, llen))
        else:
            idx = pos
            valid = idx < len(src) - 1
            if not valid.any():
                continue
            want = int(np.argmax(~valid)) if (~valid).any() else want
            idx = idx[:want]
        i0 = np.floor(idx).astype(np.int64)
        frac = (idx - i0).astype(np.float32)
        i1 = np.minimum(i0 + 1, len(src) - 1)
        sig = src[i0] * (1 - frac) + src[i1] * frac
        env = _adsr_env(want, atk, dec, sus, rel, gate_n, rate)
        gain = master * (e['vel'] / 127.0) ** 1.5 * (e['vol'] / 127.0)
        pan = max(0, min(127, e['pan'] + (dpan - 64))) / 127.0
        gl = gain * math.cos(pan * math.pi / 2)
        gr = gain * math.sin(pan * math.pi / 2)
        mix[start:start + want, 0] += sig * env * gl
        mix[start:start + want, 1] += sig * env * gr
    # normaliza p/ -1 dBFS se estourar
    peak = float(np.max(np.abs(mix))) if n else 0.0
    if peak > 0.89:
        mix *= 0.89 / peak
    return mix, tick_to_sec

# ------------------------------------------------------- Sony SPU ADPCM
_SPU_COEF = [(0, 0), (60, 0), (115, -52), (98, -55), (122, -60)]

def encode_spu_adpcm(pcm, loop_start_sample=None):
    """PCM float mono [-1,1] -> blocos Sony ADPCM 16 B/28 amostras.
    loop_start_sample: marca flag de loop-start nesse bloco e loop-end
    (com repeat) no ultimo bloco. Sem loop: ultimo bloco = end."""
    pcm = np.clip(pcm, -1.0, 1.0)
    nblocks = max(1, (len(pcm) + 27) // 28)
    padded = np.zeros(nblocks * 28, dtype=np.float64)
    padded[:len(pcm)] = pcm * 32767.0
    out = bytearray()
    hist1 = hist2 = 0.0
    loop_block = (loop_start_sample // 28) if loop_start_sample else None
    # Escolha coef/shift vetorizada por bloco (residuo com historico
    # original); quantizacao sequencial com feedback do decodificador.
    blocks = padded.reshape(nblocks, 28)
    prev1 = np.empty_like(blocks); prev1[:, 0] = 0; prev1[:, 1:] = blocks[:, :-1]
    prev2 = np.empty_like(blocks); prev2[:, :2] = 0; prev2[:, 2:] = blocks[:, :-2]
    # historico entre blocos entra so no 1o/2o sample: aproximacao ok
    errs = []
    for c1, c2 in _SPU_COEF:
        resid = blocks - (prev1 * c1 + prev2 * c2) / 64.0
        errs.append(np.sum(resid * resid, axis=1))
    coef_idx = np.argmin(np.stack(errs, axis=1), axis=1)
    maxr = np.max(np.abs(blocks), axis=1)
    shifts = np.clip(12 - np.floor(np.log2(np.maximum(maxr, 1) / 7.0)).astype(int),
                     0, 12)
    for bi in range(nblocks):
        block = padded[bi * 28:(bi + 1) * 28]
        ci = int(coef_idx[bi]); shift = int(shifts[bi])
        c1, c2 = _SPU_COEF[ci]
        step = 1 << (12 - shift)
        nibbles = []
        for s in block:
            pred = (hist1 * c1 + hist2 * c2) / 64.0
            q = int(round((s - pred) / step))
            q = -8 if q < -8 else (7 if q > 7 else q)
            dec = pred + q * step
            dec = -32768.0 if dec < -32768.0 else (32767.0 if dec > 32767.0 else dec)
            nibbles.append(q & 0xF)
            hist2, hist1 = hist1, dec
        flags = 0
        if loop_block is not None:
            if bi == loop_block:
                flags |= 0x04  # loop start
            if bi == nblocks - 1:
                flags |= 0x03  # loop end + repeat
        elif bi == nblocks - 1:
            flags |= 0x01      # end
        out.append((ci << 4) | shift)
        out.append(flags)
        for i in range(0, 28, 2):
            out.append(nibbles[i] | (nibbles[i + 1] << 4))
    return bytes(out)

def apcm_header(channels, loop, rate):
    """Header APCM 16 B do audsrv: byte5=canais, byte6=loop, u32@8=pitch."""
    # SPU2: pitch 0x1000 = 48000 Hz (nao 44100, que era o SPU1/PS1;
    # com 44100 a musica tocava ~9% rapida/aguda). Assets antigos
    # continuam tocando, so um pouco rapidos: gerar de novo e'
    # opcional, nao obrigatorio p/ a fase 3.2.
    pitch = int(round(rate * 4096 / 48000.0))
    hdr = bytearray(16)
    hdr[0:4] = b'APCM'
    hdr[5] = channels
    hdr[6] = 1 if loop else 0
    struct.pack_into('<I', hdr, 8, pitch)
    return bytes(hdr)

# ------------------------------------------------------------- MK2A
# audio.mk2a: header 32 B + tabela de amostras + dados APCM.
#   0 magic MK2A, u16 ver=1, u16 n_samples, u32 ofs_table, u32 total
#   tabela: por amostra 32 B: char name[16], u32 offset, u32 size
#           (com header APCM), u32 rate, u8 channels, u8 loop, u16 pad
# Amostras: music_l/music_r (estereo, loop), sfx_* (mono).
# audio/voices.mk2a: mesmo formato, 182 vozes vSS_OO (SSAR2).
# SFX SSAR0 confirmados na decompilacao (mkds-main, arquivos citados).
# (nome MK2A, id SSAR0, loop: None=segue a sequencia, True/False forca,
#  teto em segundos da amostra renderizada)
SFX_IDS = [
    ('sfx_count', 0x27, False, 1.0),    # contagem 3-2-1
    ('sfx_go', 0x28, False, 1.0),       # GO
    ('sfx_item_roulette', 0x3e, False, 1.0),  # roleta girando
    ('sfx_item_get', 0x3f, False, 1.0),       # pegou o item
    ('sfx_item_get_triple', 0x40, False, 1.0),# triplo/especial
    ('sfx_collision', 0x80, False, 1.0),      # kart_drift.c batida
    ('sfx_boost', 0x9f, False, 1.0),    # StartKartBoost (outros karts)
    ('sfx_boost_respawn', 0xa2, False, 1.0),  # boost de respawn (jogador)
    ('sfx_engine', 0xb2, True, 2.0),    # motor (loop a partir de 0,5 s)
    ('sfx_hop', 0xcf, False, 1.0),      # pulinho do drift
    ('sfx_drift_ready', 0xd1, True, 1.0),  # carga mini-turbo (while-req)
    ('sfx_drift_charge', 0xd2, False, 1.0),  # SetKartDriftCharge
    ('sfx_removal', 0xd3, False, 1.5),  # StartKartRemoval (queda/respawn)
    ('sfx_deflect', 0xd5, False, 1.0),  # item ricocheteia na parede
    ('sfx_shell_green', 0xd7, True, 1.5),   # item_koura_g (while-req)
    ('sfx_shell_red', 0xd8, True, 1.5),     # item_koura_r (while-req)
    ('sfx_item_drop', 0xda, False, 1.5),  # banana/fake/bob-omb/caixa solta
    ('sfx_spiny', 0xdc, True, 2.0),     # ITEM_KOURA_W_SOUND_ID_DEFAULT
    ('sfx_spiny_steer', 0xdd, True, 2.0),  # ..._ENTRY_STEERING
    ('sfx_thunder', 0xde, False, 2.5),  # item_thunder.c
    ('sfx_explosion', 0xe0, False, 2.5),  # item_bomb/item_koura_w explosao
    ('sfx_orbit1', 0xe1, True, 1.0),    # item_pool: objectCount+0xe0
    ('sfx_orbit2', 0xe2, True, 1.0),
    ('sfx_orbit3', 0xe3, True, 1.0),
    ('sfx_item_grow', 0xe7, False, 1.0),  # item em uso crescendo atras
    ('sfx_hit', 0xe8, False, 1.5),      # kart atingido por item
    ('sfx_shield', 0xe9, False, 1.0),   # estrela/boo anula o hit
    ('sfx_shrink', 0xed, False, 1.0),   # encolhendo (raio)
    ('sfx_blooper_hit', 0xf0, False, 1.0),  # tinta acertou (entry)
    ('sfx_blooper_use', 0xf1, False, 1.0),  # soltou o blooper (entry)
    ('sfx_blooper_ink', 0xf2, False, 1.0),  # item_gesso entry
    ('sfx_blooper_loop', 0xf3, True, 2.0),  # tinta na tela (loop fc)
    ('sfx_boo_fade', 0xf4, False, 1.0),   # item_teresa entry
    ('sfx_boo', 0xf5, False, 1.0),        # item_teresa entry
    ('sfx_boo_use', 0xf6, False, 1.0),    # InitItemTeresa
    ('sfx_boo_end', 0xf7, False, 1.0),    # item_teresa entry
    ('sfx_boo_got', 0xf8, False, 1.0),    # roubou item (entry)
    ('sfx_effect_end', 0xf9, False, 1.0),  # fim estrela/boo/bullet-cancel
    ('sfx_bullet_end', 0xfd, False, 1.0),  # fim do Bullet Bill
    ('sfx_balloon_up', 0x150, False, 1.0),  # StartBalloonScaleSound
    ('sfx_balloon_down', 0x151, False, 1.0),
    ('sfx_shine', 0x130, False, 1.0),   # SHINE16_SOUND_BASE
    # -- chefes de missao (fase 10): ids conferidos nos
    # bomb_king/iwante/kuriking/hanachan/donketu/king_teresa.c
    # da decompilacao (StartMapObjectSound/WhileRequested,
    # SoundStartParams de fim e mSoundId do kind). Nome
    # sfx_boss_<id hex> (<=15 chars: tabela MK2A tem 16).
    # Loop=True so nos while-requested do original.
    # -- donketu (501)
    ('sfx_boss_20f', 0x20f, False, 1.0),  # passo (step effect, tambem king ice)
    ('sfx_boss_211', 0x211, False, 1.5),  # hit com boost
    ('sfx_boss_212', 0x212, False, 2.5),  # fim (kart nao eliminado)
    ('sfx_boss_213', 0x213, False, 1.5),  # hit no chase sem boost
    ('sfx_boss_214', 0x214, False, 1.5),  # inicio do chase
    # -- king ice donketu (502)
    ('sfx_boss_23f', 0x23f, False, 1.5),  # hit com boost
    ('sfx_boss_240', 0x240, False, 2.0),  # startup/efeito king ice
    ('sfx_boss_241', 0x241, False, 1.5),  # splash pulando da agua
    ('sfx_boss_242', 0x242, False, 1.5),  # pouso na agua
    ('sfx_boss_243', 0x243, True, 1.5),  # pulo (while-requested)
    ('sfx_boss_244', 0x244, False, 2.0),  # afundando (water sink)
    ('sfx_boss_245', 0x245, False, 1.5),  # inicio do chase
    # -- iwante (507)
    ('sfx_boss_215', 0x215, False, 1.5),  # mao muda p/ walk B
    ('sfx_boss_216', 0x216, False, 1.5),  # reacao a hit
    ('sfx_boss_217', 0x217, False, 2.5),  # fim
    ('sfx_boss_218', 0x218, False, 1.5),  # mao pousa (slam)
    ('sfx_boss_219', 0x219, True, 1.5),  # mao de lado (while-requested)
    ('sfx_boss_21a', 0x21a, False, 1.5),  # som do kind (mSoundId)
    ('sfx_boss_21b', 0x21b, False, 2.0),  # camera sem corrente
    ('sfx_boss_21c', 0x21c, True, 1.5),  # mao indo ao kart (while-requested)
    ('sfx_boss_21d', 0x21d, True, 1.5),  # mao vertical (while-requested)
    # -- kuriking (503)
    ('sfx_boss_21e', 0x21e, False, 2.0),  # startup 1
    ('sfx_boss_21f', 0x21f, False, 2.0),  # startup 2
    ('sfx_boss_220', 0x220, True, 1.5),  # crescendo p/ 2x (while-requested)
    ('sfx_boss_221', 0x221, True, 1.5),  # crescendo p/ 3x (while-requested)
    ('sfx_boss_222', 0x222, False, 1.5),  # arremesso em leque
    ('sfx_boss_223', 0x223, False, 1.0),  # passo (callback de frame)
    ('sfx_boss_224', 0x224, False, 1.5),  # kart acertado
    ('sfx_boss_225', 0x225, False, 2.5),  # fim
    ('sfx_boss_226', 0x226, False, 1.5),  # pulo
    # -- king teresa (509)
    ('sfx_boss_229', 0x229, False, 1.5),  # vira p/ o kart
    ('sfx_boss_22a', 0x22a, True, 1.5),  # escondida/aproximando (while-requested)
    ('sfx_boss_22b', 0x22b, True, 1.5),  # mostrando moedas (while-requested)
    ('sfx_boss_22c', 0x22c, False, 1.5),  # estaciona moedas do chefe
    ('sfx_boss_22d', 0x22d, False, 1.5),  # some (hide)
    ('sfx_boss_22e', 0x22e, False, 1.5),  # aparece (show)
    ('sfx_boss_22f', 0x22f, False, 2.5),  # fim
    ('sfx_boss_230', 0x230, False, 1.5),  # para p/ moedas
    ('sfx_boss_234', 0x234, False, 1.5),  # reacao a hit
    # -- bomb king (504)
    ('sfx_boss_235', 0x235, False, 2.0),  # startup
    ('sfx_boss_236', 0x236, False, 1.5),  # anel de bombas
    ('sfx_boss_237', 0x237, False, 1.0),  # passo (callback de frame)
    ('sfx_boss_238', 0x238, False, 1.5),  # espera do pulo
    ('sfx_boss_239', 0x239, False, 1.5),  # pulo
    ('sfx_boss_23a', 0x23a, False, 1.5),  # queda do pulo
    ('sfx_boss_23b', 0x23b, False, 1.5),  # quica (bounce)
    ('sfx_boss_23c', 0x23c, False, 1.5),  # arremessa bomba guardada
    ('sfx_boss_23d', 0x23d, False, 2.5),  # fim
    ('sfx_boss_23e', 0x23e, False, 1.5),  # som do kind (mSoundId, tambem donketu)
    # -- hanachan (508)
    ('sfx_boss_248', 0x248, False, 1.0),  # passo contador 0 (callback)
    ('sfx_boss_249', 0x249, False, 1.0),  # passo contador 1 (callback)
    ('sfx_boss_24a', 0x24a, False, 1.0),  # passo contador 2 (callback)
    ('sfx_boss_24b', 0x24b, False, 1.5),  # kart no raio
    ('sfx_boss_24c', 0x24c, False, 1.5),  # contador chegou a 2
    ('sfx_boss_24d', 0x24d, False, 1.5),  # contador avanca
    ('sfx_boss_24e', 0x24e, False, 1.0),  # periodico contador 1 (18f)
    ('sfx_boss_24f', 0x24f, False, 1.0),  # periodico contador 2 (18f)
    ('sfx_boss_250', 0x250, False, 2.5),  # fim
    ('sfx_boss_251', 0x251, False, 1.5),  # kart acertado
    ('sfx_boss_252', 0x252, False, 1.5),  # kart acertado (variante)
    ('sfx_boss_253', 0x253, False, 1.5),  # update/seguidor
]
# Musica da estrela: SEQ 0x49 (StartKartStarSeq), loop curto. Nao e'
# SSAR: renderiza como amostra em loop sfx_star_music.
STAR_SEQ = 0x49
# Fase 16 frente A: volta final NAO e' uma musica em loop propria.
# Decompilacao (sound_init_scene_sounds_and_screen_seqs.c,
# AdvanceSceneSoundLap): ao completar lapCount-1 voltas o original
# para a SEQ da pista, toca a SEQ 0x3e (62, jingle de ~3,21 s na
# ROM europeia, sem loop) e, quando ela acaba (UpdateRaceSounds),
# reinicia a SEQ da pista com tempo 0x12c/0x100. Trocar o MK2A
# inteiro no meio da corrida mataria SFX/vozes/motor e exigiria
# dois uploads de ~1,5 MB; por isso o jingle entra embutido em
# cada MK2A de pista/menu como sfx_final_lap (mono, sem loop),
# igual a estrela SEQ73 acima. Assets antigos sem a amostra:
# runtime mantem a musica tocando (comportamento fase 15).
FINAL_LAP_SEQ = 0x3e
# Vozes: SSAR2, id = set*14 + offset (StartKartSeqArcSound). Sets na
# ordem KART_SOUND_SET_* da decompilacao; offsets conferidos nos
# chamadores (ver docs/ENGENHARIA-REVERSA.md, secao fase 6 etapa B).
VOICE_SETS = ['donkey', 'kinopio', 'koopa', 'luigi', 'mario', 'peach',
              'wario', 'yoshi', 'daisy', 'waluigi', 'karon', 'robo',
              'heyho']
VOICE_OFFSETS = ['hit_fall', 'spin', 'tumble', 'start_fail', 'start_fail2',
                 'start_boost', 'start_boost2', 'item_use', 'hit_rival',
                 'result_best', 'result_won', 'result_lost',
                 'battle_win', 'battle_lose']
# personagem do menu (menu.c, 12) -> set de voz; Shy Guy (heyho) nao
# esta no menu de 12, mas a voz dele e' gerada igual (bots/missao).
MENU_CHAR_VOICE_SET = [4, 3, 5, 7, 1, 0, 6, 2, 8, 10, 9, 11]


def render_ssar(sdat, arc, sid, rate, max_sec=2.5, force_loop=None,
                variant_b=False):
    """Renderiza 1 som SSAR (arc=0 SFX, arc=2 vozes) p/ mono float.
    Retorna dict(mono, loop, loop_start_sample, bank, vol, peak) ou
    None se o id nao existe. Sequencia em loop (jump p/ tras/fc)
    vira amostra em loop cortada em max_sec. variant_b: ver
    parse_sequence (sorteio forcado p/ a variante B)."""
    if arc >= len(sdat.ssar):
        return None
    ssar = sdat.sub(sdat.ssar[arc]['fid'])
    data_off = _u32(ssar, 0x18)
    count = _u32(ssar, 0x1c)
    if sid >= count:
        return None
    off, bank = struct.unpack_from('<IH', ssar, 0x20 + sid * 12)
    vol = ssar[0x20 + sid * 12 + 6]
    ev, loop_tick, tot = parse_sequence(ssar[data_off:], start=off,
                                        variant_b=variant_b)
    notes = [e for e in ev if e['kind'] == 'note']
    if not notes:
        return None
    # duracao: waits + notas; nota tie (dur 0) pede ate 2 s de buffer
    tot = max([tot] + [e['tick'] + (e['dur'] if e['dur'] else 192)
                       for e in notes] + [48])
    mix, t2s = render_events(sdat, bank, ev, tot, rate,
                             seq_vol=vol, tail_sec=0.25)
    mono = mix.mean(axis=1)
    loop = (loop_tick is not None) if force_loop is None else force_loop
    loop_start = int(t2s(loop_tick) * rate) if loop_tick else 0
    mono = mono[:int(max_sec * rate)]
    if not loop:
        nz = np.where(np.abs(mono) > 0.001)[0]
        if len(nz):
            mono = mono[:nz[-1] + 1]
    if loop_start >= len(mono):
        loop_start = 0
    return dict(mono=mono, loop=bool(loop), loop_start=loop_start,
                bank=bank, vol=vol,
                peak=float(np.max(np.abs(mono))) if len(mono) else 0.0,
                notes=len(notes))


def _pack_mk2a(samples):
    """samples: [(name, apcm_bytes, rate, channels, loop)] -> MK2A v1."""
    hdr = 32
    ofs = hdr + len(samples) * 32
    out = bytearray(ofs)
    entries = []
    for name, blob, rate, chans, loop in samples:
        entries.append((name, ofs, len(blob), rate, chans, loop))
        out += blob
        ofs += len(blob)
        if ofs % 16:
            pad = 16 - ofs % 16
            out += b'\0' * pad
            ofs += pad
    out[0:4] = b'MK2A'
    struct.pack_into('<HHII', out, 4, 1, len(samples), hdr, len(out))
    for i, (name, off, size, rate, chans, loop) in enumerate(entries):
        o = hdr + i * 32
        out[o:o + 16] = name.encode().ljust(16, b'\0')[:16]
        struct.pack_into('<III BBH', out, o + 16, off, size, rate,
                         chans, 1 if loop else 0, 0)
    spu_used = sum(size - 16 for _n, _o, size, _r, _c, _l in entries)
    return bytes(out), entries, spu_used


def build_voice_set(sdat_bytes, voice_set, rate=8000):
    """audio/voiceNN.mk2a: as 14 vozes de 1 personagem (SSAR2).
    Nome vSS_OO (set/offset, variante A) e wSS_OO (variante B,
    fase 7: sorteio b6/a2 + programa a0 forcados p/ o outro lado).
    A B so entra quando difere da A (dedupe: sem sorteio na
    sequencia, B==A e o runtime cai p/ a vSS_OO) -- e' isso que
    faz a variante B caber na SPU2 sem baixar a musica.
    8000 Hz e' a taxa da maioria dos SWAV de voz na ROM. So os
    sets dos 8 corredores sobem p/ a SPU2 (audio_load_extra_async):
    os 13 sets nao cabem junto da musica; a reserva e' a soma dos
    8 piores (converter.py, reserve_bytes)."""
    sdat = Sdat(sdat_bytes)
    samples = []
    report = {'rate': rate, 'set': voice_set, 'voices': {}, 'silent': [],
              'variant_b': [], 'variant_b_bytes': 0, 'variant_b_same': 0}
    for s in (voice_set,):
        for o in range(14):
            sid = s * 14 + o
            r = render_ssar(sdat, 2, sid, rate, max_sec=2.5,
                            force_loop=False)
            name = f'v{s:02d}_{o:02d}'
            if r is None or r['peak'] < 0.01:
                report['silent'].append(name)
                mono = np.zeros(int(0.05 * rate), dtype=np.float32)
                sec, peak, bank = 0.05, 0.0, -1
            else:
                mono, sec, peak, bank = (r['mono'], len(r['mono']) / rate,
                                         r['peak'], r['bank'])
            adpcm = encode_spu_adpcm(mono)
            samples.append((name, apcm_header(1, False, rate) + adpcm,
                            rate, 1, False))
            report['voices'][name] = dict(
                set=VOICE_SETS[s], offset=VOICE_OFFSETS[o], id=sid,
                bank=bank, sec=round(sec, 3), peak=round(peak, 3),
                bytes=len(adpcm) + 16)
            # variante B (dedupe: so grava se o PCM diferir da A)
            rb = render_ssar(sdat, 2, sid, rate, max_sec=2.5,
                             force_loop=False, variant_b=True)
            if (rb is None or rb['peak'] < 0.01
                    or (len(rb['mono']) == len(mono)
                        and np.array_equal(rb['mono'], mono))):
                report['variant_b_same'] += 1
                continue
            bname = f'w{s:02d}_{o:02d}'
            badpcm = encode_spu_adpcm(rb['mono'])
            samples.append((bname, apcm_header(1, False, rate) + badpcm,
                            rate, 1, False))
            report['variant_b'].append(bname)
            report['variant_b_bytes'] += len(badpcm)
            report['voices'][bname] = dict(
                set=VOICE_SETS[s], offset=VOICE_OFFSETS[o], id=sid,
                bank=rb['bank'], sec=round(len(rb['mono']) / rate, 3),
                peak=round(rb['peak'], 3), bytes=len(badpcm) + 16,
                variant='B')
    blob, _entries, spu_used = _pack_mk2a(samples)
    report['file_bytes'] = len(blob)
    report['spu2_bytes'] = spu_used
    report['count'] = 14          # vozes (A); B e' extra dedupado
    report['samples'] = len(samples)
    return blob, report


def _render_seq_mono(sdat, seq_no, rate):
    """SEQ inteira em mono: (mono float, loop_tick, total_sec).
    Usado p/ estrela (loop) e jingle da volta final (sem loop)."""
    seq = sdat.seq[seq_no]
    events, loop_tick, total_ticks = parse_sequence(
        sdat.sub(seq['fid'])[0x1c:])
    mix, tick_to_sec = render_events(sdat, seq['bank'], events,
                                     total_ticks, rate,
                                     seq_vol=seq['vol'], tail_sec=0.0)
    mono = mix.mean(axis=1)[:int(tick_to_sec(total_ticks) * rate)]
    loop_sample = int(tick_to_sec(loop_tick or 0) * rate)
    return mono, loop_sample, tick_to_sec(total_ticks)


def build_audio(sdat_bytes, music_seq=74, music_rate=18000,
                sfx_rate=11025, reserve_bytes=0, music_mono=False,
                include_extras=True, music_loop=True):
    """MK2A da pista: musica + SFX de itens/core + estrela + volta
    final. reserve_bytes: SPU2 ja comprometida (vozes) p/ o fits
    ser honesto com os dois arquivos residentes ao mesmo tempo.
    Fase 16: include_extras=False gera so music_l/music_r (flyover
    a008/a009/a010/a013/a014: nenhum SFX toca na intro e o upload
    p/ a SPU2 fica curto); music_loop=False p/ SEQ sem loop no
    original (flyover 8/9/10/13/14 nao tem jump de loop na ROM),
    senao a amostra repetia do inicio se a intro alongasse."""
    sdat = Sdat(sdat_bytes)
    samples = []   # (name, apcm_bytes, rate, channels, loop)
    report = {}
    # --- musica da pista
    seq = sdat.seq[music_seq]
    data = sdat.sub(seq['fid'])[0x1c:]
    events, loop_tick, total_ticks = parse_sequence(data)
    mix, tick_to_sec = render_events(sdat, seq['bank'], events,
                                     total_ticks, music_rate,
                                     seq_vol=seq['vol'], tail_sec=0.0)
    loop_sec = tick_to_sec(loop_tick or 0)
    loop_sample = int(loop_sec * music_rate)
    total_n = int(tick_to_sec(total_ticks) * music_rate)
    mix = mix[:total_n]
    loop_arg = loop_sample if music_loop else None
    if music_mono:
        # SEQ longa: mono a taxa maior cabe melhor que estereo a
        # taxa baixa; runtime toca music_l nos dois canais.
        adpcm = encode_spu_adpcm(mix.mean(axis=1),
                                 loop_start_sample=loop_arg)
        samples.append(('music_l',
                        apcm_header(1, music_loop, music_rate) + adpcm,
                        music_rate, 1, music_loop))
    else:
        for ch, name in ((0, 'music_l'), (1, 'music_r')):
            adpcm = encode_spu_adpcm(mix[:, ch],
                                     loop_start_sample=loop_arg)
            samples.append((name,
                            apcm_header(1, music_loop, music_rate) +
                            adpcm, music_rate, 1, music_loop))
    report['music'] = dict(seq=music_seq, bank=seq['bank'],
                           notes=sum(1 for e in events if e['kind'] == 'note'),
                           total_sec=round(tick_to_sec(total_ticks), 2),
                           intro_sec=round(loop_sec, 2),
                           loop_sec=round(tick_to_sec(total_ticks) - loop_sec, 2),
                           rate=music_rate, mono=music_mono,
                           loop=bool(music_loop),
                           seq_loop_tick=loop_tick)
    report['star'] = None
    report['final_lap'] = None
    sfx_report = {}
    if include_extras:
        # --- musica da estrela (SEQ 0x49, mono em loop)
        smono, sloop_sample, _ssec = _render_seq_mono(
            sdat, STAR_SEQ, sfx_rate)
        adpcm = encode_spu_adpcm(smono,
                                 loop_start_sample=sloop_sample)
        samples.append(('sfx_star_music',
                        apcm_header(1, True, sfx_rate) + adpcm,
                        sfx_rate, 1, True))
        report['star'] = dict(
            seq=STAR_SEQ, sec=round(len(smono) / sfx_rate, 3),
            bytes=len(adpcm) + 16)
        # --- jingle da volta final (SEQ 0x3e, mono sem loop;
        # ~3,21 s a 11025 Hz ~= 20 KB de SPU2, ver FINAL_LAP_SEQ)
        fmono, _floop, _fsec = _render_seq_mono(
            sdat, FINAL_LAP_SEQ, sfx_rate)
        adpcm = encode_spu_adpcm(fmono)
        samples.append(('sfx_final_lap',
                        apcm_header(1, False, sfx_rate) + adpcm,
                        sfx_rate, 1, False))
        report['final_lap'] = dict(
            seq=FINAL_LAP_SEQ, sec=round(len(fmono) / sfx_rate, 3),
            bytes=len(adpcm) + 16)
    # --- SFX do SSAR0 (itens completos + core)
    for name, sid, force_loop, max_sec in (SFX_IDS
                                           if include_extras else ()):
        r = render_ssar(sdat, 0, sid, sfx_rate, max_sec=max_sec,
                        force_loop=force_loop)
        if r is None:
            sfx_report[name] = dict(id=sid, missing=True)
            continue
        mono, loop, loop_start = r['mono'], r['loop'], r['loop_start']
        if name == 'sfx_engine':
            loop_start = int(0.5 * sfx_rate)
        adpcm = encode_spu_adpcm(
            mono, loop_start_sample=loop_start if loop else None)
        samples.append((name, apcm_header(1, loop, sfx_rate) + adpcm,
                        sfx_rate, 1, loop))
        sfx_report[name] = dict(id=sid, bank=r['bank'], loop=loop,
                                sec=round(len(mono) / sfx_rate, 3),
                                peak=round(r['peak'], 3),
                                bytes=len(adpcm) + 16)
    report['sfx'] = sfx_report
    blob, entries, spu_used = _pack_mk2a(samples)
    total_spu = 0x5010 + spu_used + reserve_bytes
    report['spu2'] = dict(samples_bytes=spu_used, base=0x5010,
                          reserve_bytes=reserve_bytes, total=total_spu,
                          limit=2097152, fits=bool(total_spu <= 2097152))
    report['file_bytes'] = len(blob)
    report['samples'] = [dict(name=n, bytes=s, rate=r, loop=l)
                         for n, _o, s, r, _c, l in entries]
    return blob, report
