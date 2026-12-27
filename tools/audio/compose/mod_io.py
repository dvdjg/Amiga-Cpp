"""Parser independiente de .mod M.K. y renderizador de referencia (sin emulador).

Decodifica cabecera, patrones y celdas; reproduce las notas y la percusión como lo haría
Paula/Protracker (periodo -> velocidad de lectura, lazo o one-shot, volumen de muestra)
para obtener un WAV que se puede pasar por `tools/audio/analyze-waveform.py --score`.
Sirve para verificar que el .mod real contiene lo que dice la partitura del compositor.
"""
import wave
import numpy as np

CLOCK_PAL = 3546895


def parse_mod(path):
    raw = open(path, 'rb').read()
    if len(raw) < 1084 or raw[1080:1084] != b'M.K.':
        raise ValueError('no es un .mod M.K. válido')
    song_len = raw[950]
    orders = list(raw[952:952 + 128])[:song_len]
    if not orders:
        raise ValueError('lista de órdenes vacía')
    npat = max(orders) + 1
    samples = []
    s_off = 1084 + npat * 1024
    for i in range(31):
        h = 20 + i * 30
        name = raw[h:h + 22].split(b'\0')[0].decode('latin1', 'replace')
        len_words = int.from_bytes(raw[h + 22:h + 24], 'big')
        vol = raw[h + 25]
        loop_start_words = int.from_bytes(raw[h + 26:h + 28], 'big')
        loop_len_words = int.from_bytes(raw[h + 28:h + 30], 'big')
        byte_len = len_words * 2
        data = np.frombuffer(raw, dtype=np.int8, count=byte_len, offset=s_off).astype(np.float64) / 128.0
        s_off += byte_len
        loop_bytes = loop_len_words * 2 if loop_len_words > 1 else 0
        samples.append({
            'name': name, 'lenBytes': byte_len, 'vol': vol,
            'loopStartBytes': loop_start_words * 2, 'loopBytes': loop_bytes, 'data': data,
        })
    if s_off != len(raw):
        raise ValueError(f'tamaño de datos de muestra {s_off} != fichero {len(raw)}')
    patterns = []
    for p in range(npat):
        base = 1084 + p * 1024
        patterns.append(raw[base:base + 1024])
    return {'raw': raw, 'orders': orders, 'npat': npat, 'samples': samples, 'patterns': patterns}


def decode_mod(mod):
    active_rows = [64] * mod['npat']
    tempo = 125
    for p, pat in enumerate(mod['patterns']):
        for r in range(64):
            for c in range(4):
                o = (r * 4 + c) * 4
                b0, b1, b2, b3 = pat[o:o + 4]
                eff = b2 & 0x0f
                if eff == 0x0d and r + 1 < active_rows[p]:
                    active_rows[p] = r + 1
                if eff == 0x0f and b3 >= 0x20:
                    tempo = b3
    events = []
    row_cursor = 0
    for order_idx, pat_idx in enumerate(mod['orders']):
        pat = mod['patterns'][pat_idx]
        for r in range(active_rows[pat_idx]):
            for c in range(4):
                o = (r * 4 + c) * 4
                b0, b1, b2, b3 = pat[o:o + 4]
                period = ((b0 & 0x0f) << 8) | b1
                sample = (b0 & 0xf0) | (b2 >> 4)
                if period > 0:
                    events.append({
                        'row': row_cursor + r, 'pattern': pat_idx, 'patRow': r,
                        'channel': c, 'sample': sample, 'period': period,
                    })
        row_cursor += active_rows[pat_idx]
    return {'events': events, 'bpm': tempo, 'activeRows': active_rows, 'totalRows': row_cursor}


def render_mod(mod, decoded, row_ms, rate=24000, gain=0.35):
    total_frames = int(round(decoded['totalRows'] * row_ms / 1000.0 * rate))
    out = np.zeros(total_frames, dtype=np.float64)
    for ch in range(4):
        evs = [e for e in decoded['events'] if e['channel'] == ch]
        evs.sort(key=lambda e: e['row'])
        for i, ev in enumerate(evs):
            start = int(round(ev['row'] * row_ms / 1000.0 * rate))
            end = int(round(evs[i + 1]['row'] * row_ms / 1000.0 * rate)) if i + 1 < len(evs) else total_frames
            end = min(end, total_frames)
            n = end - start
            if n <= 0:
                continue
            s = mod['samples'][ev['sample'] - 1]
            if s['lenBytes'] == 0:
                continue
            inc = (CLOCK_PAL / ev['period']) / rate
            pos = np.arange(n, dtype=np.float64) * inc
            if s['loopBytes'] > 1:
                idx = (pos % s['loopBytes']).astype(np.int64)
                out[start:end] += s['data'][idx] * (s['vol'] / 64.0) * gain
            else:
                m = pos < s['lenBytes']
                k = int(m.sum())
                if k:
                    idx = pos[:k].astype(np.int64)
                    out[start:start + k] += s['data'][idx] * (s['vol'] / 64.0) * gain
    peak = float(np.abs(out).max()) if out.size else 0.0
    if peak > 0.98:
        out *= 0.98 / peak
    return out


def write_wav(path, mono, rate=24000):
    pcm = np.clip(mono * 32767.0, -32768, 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm.tobytes())
