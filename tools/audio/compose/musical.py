"""Comprobaciones musicales sobre la partitura y los eventos decodificados del .mod."""
from collections import Counter


def _chord_degrees(intervals):
    return [0, 2, 3] if len(intervals) == 5 else [0, 2, 4]


def _pc(tonic, intervals, degree):
    n = len(intervals)
    return (tonic + intervals[degree % n]) % 12


def chord_pcs(score, chord_deg):
    iv = score['scaleSemitones']
    return {_pc(score['tonicPc'], iv, chord_deg + k) for k in _chord_degrees(iv)}


def scale_pcs(score):
    iv = score['scaleSemitones']
    return {_pc(score['tonicPc'], iv, d) for d in range(len(iv))}


def compare_with_mod(score, decoded):
    errs = []
    if decoded['bpm'] != score['bpm']:
        errs.append(f"tempo en MOD {decoded['bpm']} != partitura {score['bpm']}")
    if sum(decoded['activeRows']) * len(decoded['activeRows']) and score.get('patternActiveRows'):
        # cada patrón debe durar lo que declara la partitura (48 en 3/4, 64 en 4/4)
        if any(a != score['patternActiveRows'] for a in decoded['activeRows']):
            errs.append(f"filas activas {decoded['activeRows']} != {score['patternActiveRows']}")
    if decoded['totalRows'] != score['totalRows']:
        errs.append(f"filas totales MOD {decoded['totalRows']} != partitura {score['totalRows']}")
    expected_pitched = Counter()
    for tr in ('bass', 'lead'):
        for ev in score['tracks'].get(tr, []):
            expected_pitched[(ev['row'], ev.get('channel'), ev['sample'], ev['period'])] += 1
    got_pitched = Counter()
    got_drums = Counter()
    for ev in decoded['events']:
        key = (ev['row'], ev['channel'], ev['sample'], ev['period'])
        if ev['sample'] <= 4:
            got_pitched[key] += 1
        else:
            got_drums[(ev['row'], ev['channel'], ev['sample'])] += 1
    if got_pitched != expected_pitched:
        missing = list((expected_pitched - got_pitched).items())[:4]
        extra = list((got_pitched - expected_pitched).items())[:4]
        errs.append(f"notas MOD != partitura (faltan {missing}, sobran {extra})")
    expected_drums = Counter((d['row'], d.get('channel', 3), d['sample']) for d in score['tracks'].get('drums', []))
    if got_drums != expected_drums:
        errs.append(f"percusión MOD != partitura ({got_drums} vs {expected_drums})")
    return errs


def score_metrics(score):
    rpb = score['rowsPerBar']
    bars = score['bars']
    key_pcs = scale_pcs(score)
    bass = score['tracks'].get('bass', [])
    lead_all = score['tracks'].get('lead', [])
    lead_ch = score.get('leadChannel', 2)
    melody = sorted([e for e in lead_all if e.get('channel') == lead_ch], key=lambda e: e['row'])
    harmony = [e for e in lead_all if e.get('channel') != lead_ch]

    pitched = bass + lead_all
    out_of_key = [e for e in pitched if (e['midi'] % 12) not in key_pcs]
    bass_chord_hits = bass_total = 0
    mel_strong_hits = mel_strong_total = 0
    mel_all_hits = mel_all_total = 0
    harm_hits = 0
    for b in range(bars):
        cp = chord_pcs(score, score['progression'][b])
        for e in bass:
            if e['row'] // rpb == b:
                bass_total += 1
                if (e['midi'] % 12) in cp:
                    bass_chord_hits += 1
        for e in melody:
            if e['row'] // rpb == b:
                mel_all_total += 1
                if (e['midi'] % 12) in cp:
                    mel_all_hits += 1
                if e['row'] % 4 == 0:
                    mel_strong_total += 1
                    if (e['midi'] % 12) in cp:
                        mel_strong_hits += 1
        for e in harmony:
            if e['row'] // rpb == b and (e['midi'] % 12) in cp:
                harm_hits += 1

    leaps = [abs(melody[i + 1]['midi'] - melody[i]['midi']) for i in range(len(melody) - 1)]
    small = sum(1 for x in leaps if x <= 5)
    bass_leaps = [abs(bass[i + 1]['midi'] - bass[i]['midi']) for i in range(len(bass) - 1)]

    bars_with_bass = len({e['row'] // rpb for e in bass})
    bars_with_mel = len({e['row'] // rpb for e in melody})

    # Quintas/octavas paralelas entre voces exteriores (bajo y primera nota fuerte
    # de la melodía en cada compás).
    outer = []
    for b in range(bars):
        be = [e for e in bass if e['row'] // rpb == b]
        me = [e for e in melody if e['row'] // rpb == b and e['row'] % 4 == 0]
        if be and me:
            outer.append((be[0]['midi'], me[0]['midi']))
    parallels = 0
    for i in range(1, len(outer)):
        b0, m0 = outer[i - 1]
        b1, m1 = outer[i]
        db, dm = b1 - b0, m1 - m0
        if db != 0 and dm != 0 and (db > 0) == (dm > 0):
            if ((b0 - m0) % 12 in (0, 7)) and ((b1 - m1) % 12 in (0, 7)):
                parallels += 1
    last_bar_deg = score['progression'][-1]
    last_mel = [e for e in melody if e['row'] // rpb == bars - 1]
    cadence_ok = bool(last_mel) and last_bar_deg == 0 and (last_mel[-1]['midi'] % 12) in chord_pcs(score, last_bar_deg)
    return {
        'notesBass': len(bass), 'notesMelody': len(melody), 'notesHarmony': len(harmony),
        'drums': len(score['tracks'].get('drums', [])),
        'outOfKey': len(out_of_key),
        'bassChordRatio': round(bass_chord_hits / bass_total, 3) if bass_total else 0.0,
        'melodyStrongChordRatio': round(mel_strong_hits / mel_strong_total, 3) if mel_strong_total else 0.0,
        'melodyAllChordRatio': round(mel_all_hits / mel_all_total, 3) if mel_all_total else 0.0,
        'melodyStrongCount': mel_strong_total,
        'harmonyChordRatio': round(harm_hits / len(harmony), 3) if harmony else 1.0,
        'melodyAvgLeap': round(sum(leaps) / len(leaps), 2) if leaps else 0.0,
        'melodySmallLeapPct': round(small / len(leaps), 3) if leaps else 1.0,
        'melodyMaxLeap': max(leaps) if leaps else 0,
        'melodyRange': (max(e['midi'] for e in melody) - min(e['midi'] for e in melody)) if melody else 0,
        'melodyDistinct': len({e['midi'] for e in melody}),
        'bassAvgLeap': round(sum(bass_leaps) / len(bass_leaps), 2) if bass_leaps else 0.0,
        'barsWithBass': bars_with_bass, 'barsWithMelody': bars_with_mel,
        'parallelPerfects': parallels, 'cadenceOk': cadence_ok,
    }


def check_score(score, decoded, m):
    """Devuelve (errores, avisos) con umbrales musicales razonables para los estilos incluidos."""
    errs = compare_with_mod(score, decoded)
    warns = []
    if m['outOfKey'] != 0:
        errs.append(f"{m['outOfKey']} notas fuera de la escala de la tonalidad")
    if m['barsWithBass'] < score['bars']:
        errs.append('hay compases sin bajo')
    if m['barsWithMelody'] < score['bars']:
        errs.append('hay compases sin melodía principal')
    if m['melodyDistinct'] < 4 and m['notesMelody'] >= 8:
        errs.append(f'melodía demasiado monótona ({m["melodyDistinct"]} alturas)')
    # El bajo boogie de rock50 usa la 6ª como nota de paso (0.75 de notas de acorde).
    if m['bassChordRatio'] < 0.70:
        errs.append(f"bajo con poco encaje de acorde ({m['bassChordRatio']})")
    if m['melodyStrongCount'] > 0:
        if m['melodyStrongChordRatio'] < 0.6:
            errs.append(f"melodía con poco encaje en tiempos fuertes ({m['melodyStrongChordRatio']})")
    elif m['melodyAllChordRatio'] < 0.85:
        errs.append(f"melodía skank fuera de acorde ({m['melodyAllChordRatio']})")
    if m['harmonyChordRatio'] < 0.85:
        errs.append(f"armonía fuera de acorde ({m['harmonyChordRatio']})")
    if m['melodyMaxLeap'] > 14:
        errs.append(f"salto melódico excesivo ({m['melodyMaxLeap']} semitonos)")
    if score['style'] != 'reggae' and m['melodyAvgLeap'] > 5.0:
        warns.append(f"salto medio melódico alto ({m['melodyAvgLeap']})")
    if score['style'] != 'reggae' and m['melodySmallLeapPct'] < 0.55:
        warns.append(f"pocos saltos pequeños en melodía ({m['melodySmallLeapPct']})")
    if m['melodyRange'] < 4 and m['notesMelody'] >= 8:
        warns.append(f"ámbito melódico estrecho ({m['melodyRange']} semitonos)")
    if abs(m['bassAvgLeap']) > 12:
        warns.append(f"saltos grandes en bajo ({m['bassAvgLeap']})")
    if m['parallelPerfects'] > 0:
        warns.append(f"quintas/octavas paralelas entre exterior y bajo: {m['parallelPerfects']}")
    if not m['cadenceOk']:
        errs.append('la cadencia final no resuelve en la tónica del compás')
    drums_style = score.get('third', 'drums' if score['style'] in ('nintendo', 'reggae', 'rock50') else 'harmony') == 'drums'
    if drums_style and m['drums'] == 0:
        errs.append('estilo rítmico sin percusión')
    if not drums_style and m['drums'] != 0:
        errs.append('estilo sin batería con eventos de percusión')
    if not drums_style and m['notesHarmony'] == 0:
        errs.append('estilo armónico sin tercera voz')
    return errs, warns
