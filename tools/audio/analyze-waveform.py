#!/usr/bin/env python3
"""Analiza una onda grabada de WinUAE: nivel, silencios, tonalidad, tempo y contraste con una partitura.

Uso:
  python tools/audio/analyze-waveform.py out/tmp/captura.wav
  python tools/audio/analyze-waveform.py out/tmp/captura.wav --score out/assets/700_arkanoid/theme.score.json
  python tools/audio/analyze-waveform.py out/tmp/captura.wav --score ... --json out/tmp/informe.json

La comprobación con partitura alinea el inicio del audio con la fila 0 del módulo, mide la
presencia de cada nota esperada (bajo/lead/pluck) por FFT en su ventana y mide los golpes de
percusión esperados sobre la rejilla de filas. Sirve para detectar notas recortadas/desafinadas
o un tempo falseado sin depender de escucharlo a oído.
"""
import argparse
import json
import math
import sys
import wave

import numpy as np

NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
KRUMHANSL_MAJOR = np.array([6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88])
KRUMHANSL_MINOR = np.array([6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17])


def load_wav(path):
    with wave.open(path, 'rb') as w:
        rate = w.getframerate()
        ch = w.getnchannels()
        width = w.getsampwidth()
        n = w.getnframes()
        raw = w.readframes(n)
    if width != 2:
        raise SystemExit(f'solo WAV PCM 16 bits (recibido {width * 8} bits)')
    data = np.frombuffer(raw, dtype='<i2').astype(np.float64) / 32768.0
    if ch > 1:
        data = data.reshape(-1, ch).mean(axis=1)
    return data, rate


def rms(x):
    return float(np.sqrt(np.mean(np.square(x)))) if x.size else 0.0


def hz_to_midi(f):
    return 69.0 + 12.0 * math.log2(f / 440.0)


def basic_metrics(mono, rate):
    peak = float(np.abs(mono).max()) if mono.size else 0.0
    r = rms(mono)
    clipped = int(np.sum(np.abs(mono) >= 0.999))
    win = max(1, int(rate * 0.01))
    nwin = len(mono) // win
    frames = mono[:nwin * win].reshape(nwin, win)
    frms = np.sqrt(np.mean(frames * frames, axis=1))
    threshold = max(0.002, peak * 0.02)
    active = frms > threshold
    idx = np.flatnonzero(active)
    if idx.size:
        first_active = float(idx[0] * win / rate)
        last_active = float((idx[-1] + 1) * win / rate)
        interior = frms[idx[0]:idx[-1] + 1]
        drop = int(np.sum(interior < 0.002))
        dropouts = float(drop * win / rate)
    else:
        first_active = None
        last_active = None
        dropouts = 0.0
    return {
        'durationS': round(len(mono) / rate, 3),
        'peak': round(peak, 4),
        'rms': round(r, 4),
        'clippedSamples': clipped,
        'firstActiveS': round(first_active, 3) if first_active is not None else None,
        'lastActiveS': round(last_active, 3) if last_active is not None else None,
        'silenceFraction': round(1.0 - float(active.mean()), 4) if active.size else 1.0,
        'interiorDropoutsS': round(dropouts, 3),
    }


def spectral_peaks(seg, rate, fmin=55.0, fmax=2000.0):
    n = len(seg)
    win = np.hanning(n)
    spec = np.abs(np.fft.rfft(seg * win))
    freqs = np.fft.rfftfreq(n, 1.0 / rate)
    m = (freqs >= fmin) & (freqs <= fmax)
    sp = spec * m
    if not np.any(sp > 0):
        return []
    peaks = []
    top = float(sp.max())
    for i in range(2, len(sp) - 2):
        if sp[i] > sp[i - 1] and sp[i] >= sp[i + 1] and sp[i] >= top * 0.04:
            a, b, c = math.log(sp[i - 1] + 1e-12), math.log(sp[i] + 1e-12), math.log(sp[i + 1] + 1e-12)
            den = a - 2 * b + c
            d = 0.5 * (a - c) / den if abs(den) > 1e-12 else 0.0
            f = (i + d) * rate / n
            if fmin <= f <= fmax:
                peaks.append((f, float(sp[i])))
    peaks.sort(key=lambda p: -p[1])
    return peaks


def tonal_metrics(mono, rate, first_active):
    start = int((first_active or 0.0) * rate)
    nfft = 8192
    hop = 4096
    chroma = np.zeros(12)
    cents_weighted = []
    if len(mono) - start < nfft:
        return {'error': 'audio activo demasiado corto para análisis tonal'}
    for pos in range(start, len(mono) - nfft, hop):
        seg = mono[pos:pos + nfft]
        if rms(seg) < 0.004:
            continue
        peaks = spectral_peaks(seg, rate)
        for f, mag in peaks[:8]:
            midi = hz_to_midi(f)
            k = int(round(midi))
            chroma[k % 12] += mag * mag
            if f >= 70.0 and mag > 0:
                cents_weighted.append(((midi - k) * 100.0, mag * mag))
    total = float(chroma.sum())
    chroma_norm = chroma / total if total > 0 else chroma
    krum = None
    for tonic in range(12):
        for mode, prof in (('mayor', KRUMHANSL_MAJOR), ('menor', KRUMHANSL_MINOR)):
            rotated = np.roll(prof, tonic)
            corr = float(np.corrcoef(chroma, rotated)[0, 1]) if np.std(chroma) > 0 else 0.0
            if krum is None or corr > krum[0]:
                krum = (corr, tonic, mode)
    # Encaje diatónico sobre varias escalas (no solo mayor/menor): frigio dominante,
    # pentatónicas, etc. aparecen en los estilos del compositor.
    scales = [
        ('mayor', [0, 2, 4, 5, 7, 9, 11]), ('menor', [0, 2, 3, 5, 7, 8, 10]),
        ('dórico', [0, 2, 3, 5, 7, 9, 10]), ('frigio', [0, 1, 3, 5, 7, 8, 10]),
        ('frigio dominante', [0, 1, 4, 5, 7, 8, 10]), ('lidio', [0, 2, 4, 6, 7, 9, 11]),
        ('mixolidio', [0, 2, 4, 5, 7, 9, 10]), ('menor armónica', [0, 2, 3, 5, 7, 8, 11]),
        ('pentatónica mayor', [0, 2, 4, 7, 9]), ('pentatónica menor', [0, 3, 5, 7, 10]),
    ]
    fits = []
    for mode, steps in scales:
        for tonic in range(12):
            fit = float(sum(chroma_norm[(tonic + d) % 12] for d in steps))
            fits.append((fit, tonic, mode, steps))
    best_fit = max(f[0] for f in fits)
    near = [f for f in fits if f[0] >= best_fit - 0.012]
    kr_corr, kr_tonic, kr_mode = krum if krum else (0.0, 0, 'mayor')
    chosen = next((f for f in near if f[1] == kr_tonic and f[2] == kr_mode), near[0])
    _, tonic, mode, steps = chosen
    corr = kr_corr
    diatonic = best_fit
    key_name = f'{NOTE_NAMES[tonic]} {mode}'
    tuning_cents = 0.0
    if cents_weighted:
        w = np.array([c[1] for c in cents_weighted])
        v = np.array([c[0] for c in cents_weighted])
        order = np.argsort(v)
        cw = np.cumsum(w[order]) / w.sum()
        tuning_cents = float(v[order][np.searchsorted(cw, 0.5)])
    # Envolvente de ataques y tempo por autocorrelación.
    hop_o = max(1, int(rate * 0.005))
    frame = max(1, int(rate * 0.02))
    nfr = max(0, (len(mono) - frame) // hop_o)
    env = np.zeros(nfr)
    for i in range(nfr):
        seg = mono[i * hop_o:i * hop_o + frame]
        env[i] = rms(seg)
    if nfr > 10:
        oenv = np.maximum(0.0, np.diff(np.log(env + 1e-5)))
        oenv -= oenv.mean()
        lag_min = int(0.25 / 0.005)
        lag_max = int(1.5 / 0.005)
        ac = np.correlate(oenv, oenv, mode='full')[len(oenv) - 1:]
        if lag_max < len(ac):
            segac = ac[lag_min:lag_max + 1]
            if segac.size and segac.max() > 0:
                lag = lag_min + int(np.argmax(segac))
                bpm = 60.0 / (lag * 0.005)
            else:
                bpm = 0.0
        else:
            bpm = 0.0
    else:
        bpm = 0.0
    return {
        'key': key_name,
        'keyCorrelation': round(corr, 3),
        'diatonicFit': round(float(diatonic), 3),
        'chroma': [round(float(x), 3) for x in chroma_norm],
        'tuningCents': round(tuning_cents, 1),
        'tempoBpmEstimate': round(float(bpm), 1),
    }


def peak_prominence(seg, rate, f0, tol=0.03):
    if len(seg) < 64:
        return 0.0, 0.0, 0.0
    win = np.hanning(len(seg))
    spec = np.abs(np.fft.rfft(seg * win))
    freqs = np.fft.rfftfreq(len(seg), 1.0 / rate)
    band = (freqs >= 60.0) & (freqs <= 1600.0)
    overall = float(spec[band].max()) if np.any(band) else 0.0
    m = (freqs >= f0 * (1.0 - tol)) & (freqs <= f0 * (1.0 + tol))
    if not np.any(m):
        return 0.0, 0.0, 0.0
    sub = spec * m
    idx = int(np.argmax(sub))
    mag = float(spec[idx])
    freq = float(freqs[idx])
    ratio = mag / overall if overall > 0 else 0.0
    median = float(np.median(spec[band])) if np.any(band) else 0.0
    return ratio, mag / median if median > 0 else 0.0, freq


def event_hit(mono, rate, t, f0, kind):
    # Ventana corta para lead/pluck (ataque rápido) y larga para el bajo (resolución en graves).
    if kind == 'bass':
        n = 8192
        seg = mono[int((t + 0.02) * rate):int((t + 0.02) * rate) + n]
    else:
        n = 4096
        seg = mono[int((t + 0.01) * rate):int((t + 0.01) * rate) + n]
    if len(seg) < n // 2:
        return None
    if len(seg) < n:
        seg = np.pad(seg, (0, n - len(seg)))
    ratio, prominence, peak = peak_prominence(seg, rate, f0)
    hit = ratio >= (0.10 if kind == 'bass' else 0.07)
    return {
        'hit': bool(hit),
        'ratio': round(ratio, 3),
        'prominence': round(prominence, 1),
        'peakHz': round(peak, 1),
    }


def onset_strength_at(mono, rate, t, span=0.035):
    a = max(0, int((t - span) * rate))
    b = min(len(mono), int((t + span) * rate))
    if b - a < 8:
        return 0.0
    seg = mono[a:b]
    h = max(1, int(rate * 0.005))
    k = len(seg) // h
    if k < 2:
        return 0.0
    e = np.sqrt(np.mean(seg[:k * h].reshape(k, h) ** 2, axis=1))
    return float(np.max(np.maximum(0.0, np.diff(np.log(e + 1e-5)))))


def verify_score(mono, rate, score, first_active, start_override_s=None, offset_step_ms=10):
    row_s = score.get('rowMs', 120.0) / 1000.0
    base_start = start_override_s if start_override_s is not None else (first_active or 0.0)
    events = []
    for kind in ('bass', 'lead'):
        for ev in score['tracks'].get(kind, []):
            events.append({**ev, 'kind': ev.get('kind', kind)})
    # Calibrar con TODAS las notas pitcheadas (bajo, lead, pluck, armonía): si solo se
    # usa un subconjunto, un estilo con melodía de pluck podía alinear por el bajo y
    # descolocar la ventana corta del pluck.
    calibrate_events = events

    def eval_offset(off_s):
        hits = 0
        misses = 0
        for ev in calibrate_events:
            t = base_start + off_s + ev['row'] * row_s
            r = event_hit(mono, rate, t, ev['freqHz'], ev['kind'])
            if r is None:
                continue
            if r['hit']:
                hits += 1
            else:
                misses += 1
        return hits, misses

    search = range(-200, 201, offset_step_ms)
    best = (base_start, -1, 0, 0)
    if start_override_s is None:
        for ms in search:
            off = ms / 1000.0
            h, m = eval_offset(off)
            if h > best[1]:
                best = (base_start + off, h, h, m)
        start_ev = best[0]
        offset_ms = round((start_ev - base_start) * 1000.0, 1)
    else:
        start_ev = base_start
        offset_ms = 0.0
    results = []
    counts = {'bass': [0, 0], 'lead': [0, 0], 'pluck': [0, 0]}
    for ev in events:
        t = start_ev + ev['row'] * row_s
        r = event_hit(mono, rate, t, ev['freqHz'], ev['kind'])
        kind = ev['kind']
        if kind not in counts:
            counts[kind] = [0, 0]
        if r is None:
            continue
        counts[kind][1] += 1
        if r['hit']:
            counts[kind][0] += 1
        results.append({
            'row': ev['row'], 'note': ev['note'], 'kind': kind, 'expectedHz': ev['freqHz'],
            'atS': round(t, 3), **r,
        })
    # Rejilla de percusión: el ataque debe existir cerca de las filas de bombo/caja.
    drum_hits = 0
    drum_total = 0
    drum_strengths = []
    for d in score['tracks'].get('drums', []):
        t = start_ev + d['row'] * row_s
        st = onset_strength_at(mono, rate, t)
        drum_total += 1
        drum_strengths.append(st)
        if st > 0.05:
            drum_hits += 1
    summary = {}
    for k, (h, n) in counts.items():
        if n:
            summary[k] = {'hit': h, 'total': n, 'rate': round(h / n, 3)}
    total_hit = sum(v['hit'] for v in summary.values())
    total_n = sum(v['total'] for v in summary.values())
    pitch_rate = total_hit / total_n if total_n else 0.0
    drum_rate = drum_hits / drum_total if drum_total else 0.0
    # El veredicto lo da el contraste de notas esperadas en su ventana temporal: una melodía
    # recortada/desafinada o un tempo 5x lento caen por debajo del 40 %; el tema correcto ~100 %.
    ok = pitch_rate >= 0.8
    return {
        'alignedStartS': round(float(start_ev), 3),
        'startOffsetMs': offset_ms,
        'scoreRowMs': score.get('rowMs'),
        'pitchRate': round(pitch_rate, 3),
        'drumGridRate': round(drum_rate, 3),
        'ok': bool(ok),
        'tracks': summary,
        'events': results,
    }


def format_report(wav_path, basic, tonal, score_check):
    lines = []
    lines.append(f'# Análisis de onda: {wav_path}')
    lines.append('')
    lines.append('## Nivel y silencios')
    lines.append(f"- Duración: {basic['durationS']} s; pico {basic['peak']}, RMS {basic['rms']}, "
                 f"muestras saturadas {basic['clippedSamples']}")
    lines.append(f"- Audio activo: {basic['firstActiveS']}–{basic['lastActiveS']} s; "
                 f"silencio {basic['silenceFraction'] * 100:.1f} %; huecos internos {basic['interiorDropoutsS']} s")
    if basic['clippedSamples'] > 0 or basic['peak'] > 0.995:
        lines.append('- Aviso: hay saturación o pico al límite digital (revisar volúmenes).')
    if tonal:
        lines.append('')
        lines.append('## Tono y ritmo')
        if 'error' in tonal:
            lines.append(f"- {tonal['error']}")
        else:
            lines.append(f"- Tonalidad estimada: **{tonal['key']}** (correlación {tonal['keyCorrelation']}, "
                         f"encaje diatónico {tonal['diatonicFit'] * 100:.1f} %)")
            lines.append(f"- Desviación de afinación: {tonal['tuningCents']:+.1f} cents; "
                         f"tempo estimado: {tonal['tempoBpmEstimate']} BPM")
    if score_check:
        lines.append('')
        lines.append('## Contraste con la partitura esperada')
        lines.append(f"- Alineado: inicio de audio en {score_check['alignedStartS']} s "
                     f"(ajuste {score_check['startOffsetMs']:+.0f} ms); rejilla de filas {score_check['scoreRowMs']} ms")
        lines.append(f"- Acierto de notas: **{score_check['pitchRate'] * 100:.1f} %**; "
                     f"ataques en rejilla de percusión (informativo): {score_check['drumGridRate'] * 100:.1f} %; "
                     f"veredicto: {'PASS' if score_check['ok'] else 'FAIL'}")
        for k, v in score_check['tracks'].items():
            lines.append(f"  - {k}: {v['hit']}/{v['total']} ({v['rate'] * 100:.1f} %)")
        misses = [e for e in score_check['events'] if not e['hit']]
        if misses:
            shown = ', '.join(f"fila {e['row']} {e['note']}({e['expectedHz']} Hz, ratio {e['ratio']})"
                              for e in misses[:12])
            lines.append(f"- Primeros fallos: {shown}{' ...' if len(misses) > 12 else ''}")
    return '\n'.join(lines) + '\n'


def main():
    ap = argparse.ArgumentParser(description='Analiza un WAV de salida de WinUAE')
    ap.add_argument('wav', help='WAV PCM 16 bits')
    ap.add_argument('--score', help='JSON de partitura esperada (theme.score.json)')
    ap.add_argument('--start', type=float, default=None,
                    help='segundo donde empieza la fila 0 (por defecto se autodetecta y ajusta)')
    ap.add_argument('--json', dest='json_out', help='escribir el informe estructurado en este JSON')
    ap.add_argument('--quiet', action='store_true', help='no imprimir el informe legible')
    args = ap.parse_args()

    mono, rate = load_wav(args.wav)
    basic = basic_metrics(mono, rate)
    tonal = tonal_metrics(mono, rate, basic['firstActiveS'])
    score_check = None
    if args.score:
        with open(args.score, 'r', encoding='utf-8') as f:
            score = json.load(f)
        score_check = verify_score(mono, rate, score, basic['firstActiveS'], args.start)
    report = format_report(args.wav, basic, tonal, score_check)
    if not args.quiet:
        print(report, end='')
    payload = {'wav': args.wav, 'basic': basic, 'tonal': tonal, 'score': score_check}
    if args.json_out:
        with open(args.json_out, 'w', encoding='utf-8') as f:
            json.dump(payload, f, ensure_ascii=False, indent=2)
    if score_check is not None and not score_check['ok']:
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
