#!/usr/bin/env python3
# audio_sdat.py - MKDS-PS2 phase 3: sound_data.sdat (your ROM) ->
# audio.mk2a with Sony SPU ADPCM samples ready for audsrv/SPU2.
#
# What it does, with no Nintendo assets in the package (all generated from your ROM):
#  - parses the SDAT (INFO/FAT/FILE): SSEQ, SSAR, SBNK, SWAR/SWAV
#  - decodes SWAV IMA-ADPCM (type 2, the only kind present in MKDS)
#  - offline SSEQ/SSAR sequencer in Python (notes, program, volume,
#    pan, pitch bend, simple portamento, tempo, jump/loop, SBNK ADSR)
#  - renders the track music (Figure-8/cross = SEQ 74, confirmed in
#    mkds-main src/Main/Sound/sound_row.c: COURSE_ID_CROSS -> line 7 ->
#    seq 0x4a) in stereo, with intro + loop, plus the essential SSAR0 SFX
#    (countdown 0x27, GO 0x28, hop/drift 0xcf, item ready 0xd1,
#    boost/mini-turbo 0x9f, collision 0x80, engine 0xb2)
#  - encodes Sony SPU ADPCM (16 B blocks / 28 samples, loop
#    start/end flags) with the 16 B APCM header audsrv expects
#    (byte5=channels, byte6=loop, u32@8=SPU2 pitch 0x1000=48000 Hz).
#
# SPU2 budget: samples are uploaded from 0x5010 (audsrv), ceiling
# 2,097,152 B. Stereo music at 18 kHz (intro+loop ~72.5 s) ~= 1.49 MB;
# Mono SFX add up to tens of KB. The report prints the real numbers.
import math
import struct

import numpy as np

# ---------------------------------------------------------------- SDAT
def _u16(b, o): return struct.unpack_from('<H', b, o)[0]
def _u32(b, o): return struct.unpack_from('<I', b, o)[0]

class Sdat:
    def __init__(self, data):
        assert data[:4] == b'SDAT', 'not an SDAT'
        self.data = data
        # blocks: header 64 B, after (offset,size) by block
        # blocks (offset,size) from 16: SYMB, INFO, FAT, FILE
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
        # loop in words of 32 bits of data ADPCM (4 B = 8 samples IMA)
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
            elif t == 16:  # drum: range of notes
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

# ---------------------------------------------------------- sequencer
# SSEQ: 48 ticks by semibreve (beat). Opcodes of controle used in the MKDS.
def _varlen(b, p):
    v = 0
    while True:
        c = b[p]; p += 1
        v = (v << 7) | (c & 0x7f)
        if not c & 0x80:
            return v, p

def parse_sequence(data, start=0, variant_b=False):
    """Returns (events, loop_tick, total_ticks).
    events: list of dicts sorted by tick (note/time) with state of the
    track (program, volume, pan, pitch bend) already applied in the note.
    variant_b (phase 7): the sorteios of the original become a variant B
    determinista -- b6 var0=1 (a2 runs the jump) and a0 with program
    (0x81) uses the ceiling of the range; without variant_b, b6 var0=0 and a0 uses the
    floor (variant A). O wait random (a0 0x80) stays in the average in the
    two: and' jitter of time, not variant of voice."""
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
        # offsets of track are relative to the start of the area of data
        base = start
        while 0 <= p < len(data) and guard < 400000:
            guard += 1
            pos_tick.setdefault(p, tick)
            op = data[p]; p += 1
            if op < 0x80:  # note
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
            elif op == 0x94:  # jump: for back = loop; for front follows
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
                # random: <cmd> <min s16> <max s16>. Wait (0x80): average
                # in the two variants. Program (0x81, voices SSAR2:
                # draw of the instrument) and commands of 1 byte
                # (0xc0..0xdf: pan/vol/transpose/bend): floor in the
                # variant A, ceiling in the B (phase 7; before the program
                # sorteado was ignored and stayed the previous).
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
                # variable: <cmd> <var>; applies vol/transpose known
                cmd, var = data[p], data[p + 1]; p += 2
                v = vars_.get(var, 0)
                if cmd == 0xc1: vol = max(0, min(127, v))
                elif cmd == 0xc3: transpose = v
                elif cmd == 0xc0: pan = max(0, min(127, v))
            elif op == 0xa2:
                # if: the next command only runs if var0 != 0. In the
                # voices (SSAR2) and' the draw between 2 variants
                # (b6 var0=random 0..1; a2 94 -> variant B). Phase 7:
                # semantics of truth -- var0!=0 runs the command
                # following (not consumes nothing here); var0==0 jumps it
                # (variant A, fallthrough).
                if vars_.get(0, 0) != 0:
                    continue
                cmd = data[p]; p += 1
                if cmd == 0x94:
                    p += 3          # not jumps: variant A
                elif cmd == 0x95:
                    p += 3
                elif cmd == 0x80 or cmd == 0x81:
                    _v, p = _varlen(data, p)
                elif 0xc0 <= cmd <= 0xdf:
                    p += 1
                elif cmd < 0x80:
                    p += 1; _v, p = _varlen(data, p)
            elif 0xb0 <= op <= 0xbf:
                # arithmetic of variable: <var u8> <value s16>
                var = data[p]
                val = struct.unpack_from('<h', data, p + 1)[0]; p += 3
                cur = vars_.get(var, 0)
                if op == 0xb0: vars_[var] = val
                elif op == 0xb1: vars_[var] = cur + val
                elif op == 0xb2: vars_[var] = cur - val
                elif op == 0xb3: vars_[var] = cur * val
                elif op == 0xb6:
                    # random 0..val (in the voices val=1): A=0, B=1
                    vars_[var] = 1 if (variant_b and val >= 1) else 0
                elif op == 0xb8: vars_[var] = cur | val
                elif op == 0xb9: vars_[var] = cur ^ val
                # other (div/shift/and/mod): without use nodes ids used
            elif 0xc0 <= op <= 0xdf:
                v = data[p]; p += 1
                if op == 0xc0: pan = v
                elif op == 0xc1: vol = v
                elif op == 0xc3: transpose = v - 128 if v >= 128 else v
                elif op == 0xc4: bend = v - 128 if v >= 128 else v
                elif op == 0xc5: bend_range = v
                elif op == 0xca: porta_time = v
                elif op == 0xcf: cf_tick = tick   # loop start
                # c2 master vol, c6 priority, c7 mono, c8 tie, c9 door
                # key, cb..ce ADSR override, d0 vol2, d1..d7:
                # ignored in this rendering (documented)
            elif op in (0xe0, 0xe1, 0xe2, 0xe3):
                v = _u16(data, p); p += 2
                if op == 0xe1:
                    events.append(dict(kind='time', tick=tick, bpm=v))
            elif op in (0xe4, 0xe5):   # mod type/range: u8
                p += 1
            elif op == 0xfc:
                # loop end: lap for the 0xcf (or start). Renders 1
                # passagem and marks loop for a sample SPU2 repeat.
                if loop_tick is None:
                    loop_tick = cf_tick if cf_tick is not None else 0
                break
            else:
                break
        total = max(total, tick)
    events.sort(key=lambda e: e['tick'])
    return events, loop_tick, total

def _adsr_env(n, atk, dec, sus, rel, gate_n, rate):
    """Envelope aproximado of the DS (values 0..127 of the SBNK).
    Attack exponencial fast, decay up to sustain, release after gate."""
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
    """Renders events SSEQ/SSAR in stereo float32 (n,2) a `rate` Hz.
    Time: mapa tick->second a leave of the events of time (48 ticks/beat)."""
    tempos = [(0, 120)] + [(e['tick'], e['bpm']) for e in events
                            if e['kind'] == 'time']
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
        # duration: gate + release, limitada by the end of the buffer.
        # dur=0 and' note tie (c8): touches a sample whole (voices SSAR2
        # are 1 note tie of dur 0; without this a voice exit changes).
        rel_sec = 0.01 + (127 - rel) / 127.0 * 0.6
        if e['dur'] == 0:
            gate_n = int(len(sw['pcm']) / max(ratio, 1e-6)) + 1
        want = min(n - start, gate_n + int(rel_sec * rate))
        if want <= 0:
            continue
        # reading with loop of the SWAV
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
    # normalizes for -1 dBFS if overflow
    peak = float(np.max(np.abs(mix))) if n else 0.0
    if peak > 0.89:
        mix *= 0.89 / peak
    return mix, tick_to_sec

# ------------------------------------------------------- Sony SPU ADPCM
_SPU_COEF = [(0, 0), (60, 0), (115, -52), (98, -55), (122, -60)]

def encode_spu_adpcm(pcm, loop_start_sample=None):
    """PCM float mono [-1,1] -> blocks Sony ADPCM 16 B/28 samples.
    loop_start_sample: marks flag of loop-start in that block and loop-end
    (with repeat) in the last block. Without loop: last block = end."""
    pcm = np.clip(pcm, -1.0, 1.0)
    nblocks = max(1, (len(pcm) + 27) // 28)
    padded = np.zeros(nblocks * 28, dtype=np.float64)
    padded[:len(pcm)] = pcm * 32767.0
    out = bytearray()
    hist1 = hist2 = 0.0
    loop_block = (loop_start_sample // 28) if loop_start_sample else None
    # Choice coef/shift vetorizada by block (residuo with history
    # original); quantization sequential with feedback of the decodificador.
    blocks = padded.reshape(nblocks, 28)
    prev1 = np.empty_like(blocks); prev1[:, 0] = 0; prev1[:, 1:] = blocks[:, :-1]
    prev2 = np.empty_like(blocks); prev2[:, :2] = 0; prev2[:, 2:] = blocks[:, :-2]
    # history between blocks enters only in the 1o/2o sample: approximation ok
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
    """16 B audsrv APCM header: byte5=channels, byte6=loop, u32@8=pitch."""
    # SPU2: pitch 0x1000 = 48000 Hz (not 44100, that was the SPU1/PS1;
    # with 44100 a music tocava ~9% fast/aguda). Assets old
    # continue touching, only a little fast: generate again and'
    # optional, not mandatory for a phase 3.2.
    pitch = int(round(rate * 4096 / 48000.0))
    hdr = bytearray(16)
    hdr[0:4] = b'APCM'
    hdr[5] = channels
    hdr[6] = 1 if loop else 0
    struct.pack_into('<I', hdr, 8, pitch)
    return bytes(hdr)

# ------------------------------------------------------------- MK2A
# audio.mk2a: header 32 B + table of samples + data APCM.
#   0 magic MK2A, u16 ver=1, u16 n_samples, u32 ofs_table, u32 total
#   table: by sample 32 B: char name[16], u32 offset, u32 size
#           (with header APCM), u32 rate, u8 channels, u8 loop, u16 pad
# Samples: music_l/music_r (stereo, loop), sfx_* (mono).
# audio/voices.mk2a: same format, 182 voices vSS_OO (SSAR2).
# SFX SSAR0 confirmed in the decompilation (mkds-main, files citados).
# (MK2A name, SSAR0 id, loop: None=follow the sequence, True/False force,
#  ceiling in seconds of the sample renderizada)
SFX_IDS = [
    ('sfx_count', 0x27, False, 1.0),    # count 3-2-1
    ('sfx_go', 0x28, False, 1.0),       # GO
    ('sfx_item_roulette', 0x3e, False, 1.0),  # roulette rotating
    ('sfx_item_get', 0x3f, False, 1.0),       # grabbed the item
    ('sfx_item_get_triple', 0x40, False, 1.0),# triple/special
    ('sfx_collision', 0x80, False, 1.0),      # kart_drift.c beat
    ('sfx_boost', 0x9f, False, 1.0),    # StartKartBoost (other karts)
    ('sfx_boost_respawn', 0xa2, False, 1.0),  # boost of respawn (player)
    ('sfx_engine', 0xb2, True, 2.0),    # engine (loop from 0,5 s)
    ('sfx_hop', 0xcf, False, 1.0),      # pulinho of the drift
    ('sfx_drift_ready', 0xd1, True, 1.0),  # load mini-turbo (while-req)
    ('sfx_drift_charge', 0xd2, False, 1.0),  # SetKartDriftCharge
    ('sfx_removal', 0xd3, False, 1.5),  # StartKartRemoval (fall/respawn)
    ('sfx_deflect', 0xd5, False, 1.0),  # item ricocheteia in the wall
    ('sfx_shell_green', 0xd7, True, 1.5),   # item_koura_g (while-req)
    ('sfx_shell_red', 0xd8, True, 1.5),     # item_koura_r (while-req)
    ('sfx_item_drop', 0xda, False, 1.5),  # banana/fake/bob-omb/box releases
    ('sfx_spiny', 0xdc, True, 2.0),     # ITEM_KOURA_W_SOUND_ID_DEFAULT
    ('sfx_spiny_steer', 0xdd, True, 2.0),  # ..._ENTRY_STEERING
    ('sfx_thunder', 0xde, False, 2.5),  # item_thunder.c
    ('sfx_explosion', 0xe0, False, 2.5),  # item_bomb/item_koura_w explosao
    ('sfx_orbit1', 0xe1, True, 1.0),    # item_pool: objectCount+0xe0
    ('sfx_orbit2', 0xe2, True, 1.0),
    ('sfx_orbit3', 0xe3, True, 1.0),
    ('sfx_item_grow', 0xe7, False, 1.0),  # item in use growing atras
    ('sfx_hit', 0xe8, False, 1.5),      # kart atingido by item
    ('sfx_shield', 0xe9, False, 1.0),   # star/boo anula the hit
    ('sfx_shrink', 0xed, False, 1.0),   # shrinking (lightning)
    ('sfx_blooper_hit', 0xf0, False, 1.0),  # ink acertou (entry)
    ('sfx_blooper_use', 0xf1, False, 1.0),  # released the blooper (entry)
    ('sfx_blooper_ink', 0xf2, False, 1.0),  # item_gesso entry
    ('sfx_blooper_loop', 0xf3, True, 2.0),  # ink on screen (loop fc)
    ('sfx_boo_fade', 0xf4, False, 1.0),   # item_teresa entry
    ('sfx_boo', 0xf5, False, 1.0),        # item_teresa entry
    ('sfx_boo_use', 0xf6, False, 1.0),    # InitItemTeresa
    ('sfx_boo_end', 0xf7, False, 1.0),    # item_teresa entry
    ('sfx_boo_got', 0xf8, False, 1.0),    # roubou item (entry)
    ('sfx_effect_end', 0xf9, False, 1.0),  # end star/boo/bullet-cancel
    ('sfx_bullet_end', 0xfd, False, 1.0),  # end of the Bullet Bill
    ('sfx_balloon_up', 0x150, False, 1.0),  # StartBalloonScaleSound
    ('sfx_balloon_down', 0x151, False, 1.0),
    ('sfx_shine', 0x130, False, 1.0),   # SHINE16_SOUND_BASE
    # -- bosses of mission (phase 10): ids checked nodes
    # bomb_king/iwante/kuriking/hanachan/donketu/king_teresa.c
    # of the decompilation (StartMapObjectSound/WhileRequested,
    # SoundStartParams of end and mSoundId of the kind). Name
    # sfx_boss_<id hex> (<=15 chars: table MK2A has 16).
    # Loop=True only nodes while-requested of the original.
    # -- donketu (501)
    ('sfx_boss_20f', 0x20f, False, 1.0),  # step (step effect, also king ice)
    ('sfx_boss_211', 0x211, False, 1.5),  # hit with boost
    ('sfx_boss_212', 0x212, False, 2.5),  # end (kart not eliminado)
    ('sfx_boss_213', 0x213, False, 1.5),  # hit in the chase without boost
    ('sfx_boss_214', 0x214, False, 1.5),  # start of the chase
    # -- king ice donketu (502)
    ('sfx_boss_23f', 0x23f, False, 1.5),  # hit with boost
    ('sfx_boss_240', 0x240, False, 2.0),  # startup/effect king ice
    ('sfx_boss_241', 0x241, False, 1.5),  # splash jumping of the water
    ('sfx_boss_242', 0x242, False, 1.5),  # pouso in the water
    ('sfx_boss_243', 0x243, True, 1.5),  # jump (while-requested)
    ('sfx_boss_244', 0x244, False, 2.0),  # afundando (water sink)
    ('sfx_boss_245', 0x245, False, 1.5),  # start of the chase
    # -- iwante (507)
    ('sfx_boss_215', 0x215, False, 1.5),  # hand changes for walk B
    ('sfx_boss_216', 0x216, False, 1.5),  # reaction a hit
    ('sfx_boss_217', 0x217, False, 2.5),  # end
    ('sfx_boss_218', 0x218, False, 1.5),  # hand pousa (slam)
    ('sfx_boss_219', 0x219, True, 1.5),  # hand of side (while-requested)
    ('sfx_boss_21a', 0x21a, False, 1.5),  # sound of the kind (mSoundId)
    ('sfx_boss_21b', 0x21b, False, 2.0),  # camera without current
    ('sfx_boss_21c', 0x21c, True, 1.5),  # hand going to the kart (while-requested)
    ('sfx_boss_21d', 0x21d, True, 1.5),  # hand vertical (while-requested)
    # -- kuriking (503)
    ('sfx_boss_21e', 0x21e, False, 2.0),  # startup 1
    ('sfx_boss_21f', 0x21f, False, 2.0),  # startup 2
    ('sfx_boss_220', 0x220, True, 1.5),  # growing for 2x (while-requested)
    ('sfx_boss_221', 0x221, True, 1.5),  # growing for 3x (while-requested)
    ('sfx_boss_222', 0x222, False, 1.5),  # arremesso in leque
    ('sfx_boss_223', 0x223, False, 1.0),  # step (callback of frame)
    ('sfx_boss_224', 0x224, False, 1.5),  # kart correct
    ('sfx_boss_225', 0x225, False, 2.5),  # end
    ('sfx_boss_226', 0x226, False, 1.5),  # jump
    # -- king teresa (509)
    ('sfx_boss_229', 0x229, False, 1.5),  # becomes for the kart
    ('sfx_boss_22a', 0x22a, True, 1.5),  # hidden/aproximando (while-requested)
    ('sfx_boss_22b', 0x22b, True, 1.5),  # showing coins (while-requested)
    ('sfx_boss_22c', 0x22c, False, 1.5),  # estaciona coins of the boss
    ('sfx_boss_22d', 0x22d, False, 1.5),  # disappears (hide)
    ('sfx_boss_22e', 0x22e, False, 1.5),  # appears (show)
    ('sfx_boss_22f', 0x22f, False, 2.5),  # end
    ('sfx_boss_230', 0x230, False, 1.5),  # for for coins
    ('sfx_boss_234', 0x234, False, 1.5),  # reaction a hit
    # -- bomb king (504)
    ('sfx_boss_235', 0x235, False, 2.0),  # startup
    ('sfx_boss_236', 0x236, False, 1.5),  # ring of bombs
    ('sfx_boss_237', 0x237, False, 1.0),  # step (callback of frame)
    ('sfx_boss_238', 0x238, False, 1.5),  # wait of the jump
    ('sfx_boss_239', 0x239, False, 1.5),  # jump
    ('sfx_boss_23a', 0x23a, False, 1.5),  # fall of the jump
    ('sfx_boss_23b', 0x23b, False, 1.5),  # quica (bounce)
    ('sfx_boss_23c', 0x23c, False, 1.5),  # arremessa bomb guardada
    ('sfx_boss_23d', 0x23d, False, 2.5),  # end
    ('sfx_boss_23e', 0x23e, False, 1.5),  # sound of the kind (mSoundId, also donketu)
    # -- hanachan (508)
    ('sfx_boss_248', 0x248, False, 1.0),  # step counter 0 (callback)
    ('sfx_boss_249', 0x249, False, 1.0),  # step counter 1 (callback)
    ('sfx_boss_24a', 0x24a, False, 1.0),  # step counter 2 (callback)
    ('sfx_boss_24b', 0x24b, False, 1.5),  # kart in the lightning
    ('sfx_boss_24c', 0x24c, False, 1.5),  # counter arrived a 2
    ('sfx_boss_24d', 0x24d, False, 1.5),  # counter advances
    ('sfx_boss_24e', 0x24e, False, 1.0),  # periodic counter 1 (18f)
    ('sfx_boss_24f', 0x24f, False, 1.0),  # periodic counter 2 (18f)
    ('sfx_boss_250', 0x250, False, 2.5),  # end
    ('sfx_boss_251', 0x251, False, 1.5),  # kart correct
    ('sfx_boss_252', 0x252, False, 1.5),  # kart correct (variant)
    ('sfx_boss_253', 0x253, False, 1.5),  # update/seguidor
]
# Music of the star: SEQ 0x49 (StartKartStarSeq), loop short. Is not'
# SSAR: renders as sample in loop sfx_star_music.
STAR_SEQ = 0x49
# Phase 16 front A: lap final Is not' a music in loop own.
# Decompilation (sound_init_scene_sounds_and_screen_seqs.c,
# AdvanceSceneSoundLap): to the completar lapCount-1 laps the original
# for a SEQ of the track, touches a SEQ 0x3e (62, jingle of ~3,21 s in the
# ROM European, without loop) and, when it ends (UpdateRaceSounds),
# reinicia a SEQ of the track with time 0x12c/0x100. Swap the MK2A
# whole in the middle of the race would kill SFX/voices/engine and would require
# two uploads of ~1,5 MB; therefore the jingle enters embedded in
# each MK2A of track/menu as sfx_final_lap (mono, without loop),
# equal a star SEQ73 above. Assets old without a sample:
# runtime keeps a music touching (behavior phase 15).
FINAL_LAP_SEQ = 0x3e
# Front 22: SFX of menu (SSAR0) and jingle of opening (SEQ75).
# Ids checked in the decompilation: 0 = cursor (StartCursorMoveSound,
# seq_queue_...c:166), 1 = adjust value left/right
# (option_select_menu.c:339,359), 5 = confirm/OK
# (option_select_menu.c:331), 8/9 = select in the title
# options/records x entries main (title_slide_in.c:42-53),
# 10 = adjust a option of sound (option_select_menu.c:335,357).
# There is in the id own of "return" exposto in the decompilation (only
# 0/1/5/8/9/10 appear nodes menus): return reuses the 1
# (sfx_menu_back, same familia of the cursor), documented.
# Estes SFX enter SO nodes MK2A of menu/results/ceremony
# (build_audio menu_sfx=True): a worse track has only ~12 KB of
# slack in the SPU2 with as voices, then by in all the MK2A
# forcaria download a rate of the music of the tracks tight.
# Nodes files of menu there is in the voices resident: slack of
# centenas of KB and the 7 sounds add up ~4 KB.
MENU_SFX_IDS = [
    ('sfx_menu_cursor', 0, False, 1.0),
    ('sfx_menu_adjust', 1, False, 1.0),
    ('sfx_menu_back', 1, False, 1.0),   # without id own: reuses 1
    ('sfx_menu_confirm', 5, False, 1.0),
    ('sfx_menu_title', 9, False, 1.0),  # title -> input main
    ('sfx_menu_title2', 8, False, 1.0), # title -> options/records
    ('sfx_menu_sound', 10, False, 1.0), # adjust option of sound
]
# SEQ75 (0x4b) = sound of the soon/opening (line 0x31 of the
# gSoundRowTable, SCENE_LOGO). E' a voice short on sample
# long with reverb (bank 98, SWAV 22050 Hz): a SEQ has only
# ~15 ticks of wait and a note starts in the end, then the render
# common (_render_seq_mono, cuts in the total of ticks) exit MUDO.
# _render_boot_jingle renders with tail and cuts in 2,2 s.
# A SEQ and' multitrack with selection by variable (provavel
# language/mode of sound: programs 0..3 = 4 SWAV); the parser current
# reads a track 0 (program 0, ramo default). If the sound exit swapped
# in the hardware, and' here that if swap the program -- without touch in the
# runtime. Enters only in the a000 (title), as sfx_boot.
BOOT_SEQ = 75
BOOT_JINGLE_SEC = 2.2
# Voices: SSAR2, id = set*14 + offset (StartKartSeqArcSound). Sets in the
# order KART_SOUND_SET_* of the decompilation; offsets checked nodes
# callers (see docs/ENGENHARIA-REVERSA.md, section phase 6 step B).
VOICE_SETS = ['donkey', 'kinopio', 'koopa', 'luigi', 'mario', 'peach',
              'wario', 'yoshi', 'daisy', 'waluigi', 'karon', 'robo',
              'heyho']
VOICE_OFFSETS = ['hit_fall', 'spin', 'tumble', 'start_fail', 'start_fail2',
                 'start_boost', 'start_boost2', 'item_use', 'hit_rival',
                 'result_best', 'result_won', 'result_lost',
                 'battle_win', 'battle_lose']
# character of the menu (menu.c, 12) -> set of voice; Shy Guy (heyho) not
# is in the menu of 12, but a voice of it and' generated equal (bots/mission).
MENU_CHAR_VOICE_SET = [4, 3, 5, 7, 1, 0, 6, 2, 8, 10, 9, 11]


def render_ssar(sdat, arc, sid, rate, max_sec=2.5, force_loop=None,
                variant_b=False):
    """Renders 1 sound SSAR (arc=0 SFX, arc=2 voices) for mono float.
    Returns dict(mono, loop, loop_start_sample, bank, vol, peak) or
    None if the id not exists. Sequence in loop (jump for back/fc)
    becomes sample in loop cut in max_sec. variant_b: see
    parse_sequence (draw forcado for a variant B)."""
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
    # duration: waits + notes; note tie (dur 0) pede up to 2 s of buffer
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
    """audio/voiceNN.mk2a: as 14 voices of 1 character (SSAR2).
    Name vSS_OO (set/offset, variant A) and wSS_OO (variant B,
    phase 7: draw b6/a2 + program a0 forcados for the other side).
    A B only enters when difere of the A (dedupe: without draw in the
    sequence, B==A and the runtime falls for a vSS_OO) -- and' that that
    does a variant B fit in the SPU2 without download a music.
    8000 Hz and' a rate of the majority of the SWAV of voice in the ROM. Only the
    sets of the 8 racers go up for a SPU2 (audio_load_extra_async):
    the 13 sets of the not fit together of the music; a reserve and' a sum of the
    8 largest (converter.py, reserve_bytes)."""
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
            # variant B (dedupe: only writes if the PCM diferir of the A)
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
    report['count'] = 14          # voices (A); B and' extra dedupado
    report['samples'] = len(samples)
    return blob, report


def _render_seq_mono(sdat, seq_no, rate):
    """SEQ whole in mono: (mono float, loop_tick, total_sec).
    Used for star (loop) and jingle of the lap final (without loop)."""
    seq = sdat.seq[seq_no]
    events, loop_tick, total_ticks = parse_sequence(
        sdat.sub(seq['fid'])[0x1c:])
    mix, tick_to_sec = render_events(sdat, seq['bank'], events,
                                     total_ticks, rate,
                                     seq_vol=seq['vol'], tail_sec=0.0)
    mono = mix.mean(axis=1)[:int(tick_to_sec(total_ticks) * rate)]
    loop_sample = int(tick_to_sec(loop_tick or 0) * rate)
    return mono, loop_sample, tick_to_sec(total_ticks)


def _render_boot_jingle(sdat, rate):
    """SEQ75 in mono with tail (see BOOT_SEQ): (mono, sec).
    Without tail a note (tick 15, dur 30 + tie) stays outside of the cut
    and a sample exits changes -- checked in the ROM European."""
    seq = sdat.seq[BOOT_SEQ]
    events, _loop_tick, total_ticks = parse_sequence(
        sdat.sub(seq['fid'])[0x1c:])
    mix, _t2s = render_events(sdat, seq['bank'], events,
                              total_ticks + 48, rate,
                              seq_vol=seq['vol'],
                              tail_sec=BOOT_JINGLE_SEC)
    mono = mix.mean(axis=1)[:int(BOOT_JINGLE_SEC * rate)]
    return mono, len(mono) / rate


def build_audio(sdat_bytes, music_seq=74, music_rate=18000,
                sfx_rate=11025, reserve_bytes=0, music_mono=False,
                include_extras=True, music_loop=True,
                menu_sfx=False, boot_jingle=False):
    """MK2A of the track: music + SFX item/core + star + lap
    final. reserve_bytes: SPU2 already comprometida (voices) for the fits
    be honesto with the two files resident to the same time.
    Phase 16: include_extras=False generates only music_l/music_r (flyover
    a008/a009/a010/a013/a014: none SFX touches in the intro and the upload
    for a SPU2 stays short); music_loop=False for SEQ without loop in the
    original (flyover 8/9/10/13/14 does not have jump of loop in the ROM),
    otherwise a sample repetia of the start if a intro alongasse.
    Front 22: menu_sfx=True adds MENU_SFX_IDS (only
    menu/results/ceremony, never track: slack SPU2);
    boot_jingle=True adds sfx_boot (SEQ75, only a000)."""
    sdat = Sdat(sdat_bytes)
    samples = []   # (name, apcm_bytes, rate, channels, loop)
    report = {}
    # --- music of the track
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
        # SEQ long: mono a rate larger fits better that stereo a
        # rate downloads; runtime touches music_l nodes two channels.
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
        # --- music of the star (SEQ 0x49, mono in loop)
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
        # --- jingle of the lap final (SEQ 0x3e, mono without loop;
        # ~3,21 s a 11025 Hz ~= 20 KB of SPU2, see FINAL_LAP_SEQ)
        fmono, _floop, _fsec = _render_seq_mono(
            sdat, FINAL_LAP_SEQ, sfx_rate)
        adpcm = encode_spu_adpcm(fmono)
        samples.append(('sfx_final_lap',
                        apcm_header(1, False, sfx_rate) + adpcm,
                        sfx_rate, 1, False))
        report['final_lap'] = dict(
            seq=FINAL_LAP_SEQ, sec=round(len(fmono) / sfx_rate, 3),
            bytes=len(adpcm) + 16)
        if boot_jingle:
            bmono, bsec = _render_boot_jingle(sdat, sfx_rate)
            adpcm = encode_spu_adpcm(bmono)
            samples.append(('sfx_boot',
                            apcm_header(1, False, sfx_rate) + adpcm,
                            sfx_rate, 1, False))
            report['boot'] = dict(seq=BOOT_SEQ,
                                  sec=round(bsec, 3),
                                  bytes=len(adpcm) + 16)
    # --- SFX of the SSAR0 (items complete + core)
    sfx_list = (SFX_IDS + (MENU_SFX_IDS if menu_sfx else [])
                if include_extras else [])
    for name, sid, force_loop, max_sec in sfx_list:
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
