#!/usr/bin/env python3
"""Pruebas automáticas del compositor procedural (`tools/audio/compose-mod.mjs`).

Para cada caso: genera .mod + .score.json, decodifica el .mod con un parser independiente,
comprueba que patrones/celdas coinciden con la partitura, renderiza el módulo a WAV con un
renderizador de referencia (sin emulador), pasa el WAV por `analyze-waveform.py --score` y
valida métricas musicales (escala, acordes, saltos, cobertura de compases).

Uso: python tools/audio/test-compose.py [--quick] [--keep]
"""
import argparse
import json
import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'audio', 'compose'))
import mod_io  # noqa: E402
import musical  # noqa: E402

WORK = os.path.join(ROOT, 'out', 'tmp', 'compose-test')
NODE = 'node'
COMPOSE = os.path.join(ROOT, 'tools', 'audio', 'compose-mod.mjs')


def generate(name, args):
    out_mod = os.path.join(WORK, f'{name}.mod')
    cmd = [NODE, COMPOSE, *args, '--out', out_mod]
    subprocess.run(cmd, check=True, cwd=ROOT, stdout=subprocess.DEVNULL)
    with open(out_mod.replace('.mod', '.score.json'), 'r', encoding='utf-8') as f:
        score = json.load(f)
    return out_mod, out_mod.replace('.mod', '.score.json'), score


def analyze_audio(wav, score_path):
    rep = wav.replace('.wav', '.report.json')
    r = subprocess.run(
        [sys.executable, os.path.join(ROOT, 'tools', 'audio', 'analyze-waveform.py'),
         wav, '--score', score_path, '--json', rep, '--quiet'],
        cwd=ROOT, capture_output=True, text=True,
    )
    with open(rep, 'r', encoding='utf-8') as f:
        return r.returncode, json.load(f)


def test_case(name, args, require_audio_pass=True):
    errs = []
    warns = []
    mod_path, score_path, score = generate(name, args)
    ir_path = mod_path.replace('.mod', '.ir.json')
    if not os.path.exists(ir_path):
        errs.append('falta el fichero IR (.ir.json)')
        ir = {}
    else:
        with open(ir_path, 'r', encoding='utf-8') as f:
            ir = json.load(f)
        if ir.get('version') != 1 or len(ir.get('bars', [])) != score['bars']:
            errs.append('IR incoherente (versión o número de compases)')
        if sum(len(b.get('melody', [])) for b in ir.get('bars', [])) != len([e for e in score['tracks']['lead'] if e.get('channel') == 2]):
            errs.append('IR: eventos de melodía no coinciden con la partitura')
    mod = mod_io.parse_mod(mod_path)
    decoded = mod_io.decode_mod(mod)
    metrics = musical.score_metrics(score)
    e, w = musical.check_score(score, decoded, metrics)
    errs += e
    warns += w
    # Render de referencia del MOD real -> WAV -> analizador de forma de onda
    wav = os.path.join(WORK, name + '.wav')
    row_ms = 15000.0 / decoded['bpm']
    mono = mod_io.render_mod(mod, decoded, row_ms)
    mod_io.write_wav(wav, mono)
    rc, rep = analyze_audio(wav, score_path)
    a_score = rep.get('score') or {}
    a_basic = rep.get('basic') or {}
    a_tonal = rep.get('tonal') or {}
    if require_audio_pass and (rc != 0 or not a_score.get('ok')):
        errs.append(f"analizador de audio FAIL (rc={rc}, pitchRate={a_score.get('pitchRate')})")
    if a_score.get('pitchRate', 0) < 0.9:
        errs.append(f"pitchRate bajo en WAV renderizado: {a_score.get('pitchRate')}")
    if a_basic.get('clippedSamples', 0) > 0:
        errs.append('WAV renderizado con saturación')
    if a_basic.get('interiorDropoutsS', 1) > 0.05:
        errs.append('WAV renderizado con huecos internos')
    if a_tonal.get('diatonicFit', 0) < 0.80:
        errs.append(f"encaje diatónico del audio bajo ({a_tonal.get('diatonicFit')})")
    if a_tonal.get('keyCorrelation', 0) < 0.5:
        warns.append(f"correlación de tonalidad baja ({a_tonal.get('keyCorrelation')})")
    return {
        'name': name, 'args': args, 'ok': not errs, 'errors': errs, 'warnings': warns,
        'ir': {'sections': len(ir.get('sections', [])), 'bars': len(ir.get('bars', [])),
               'mood': ir.get('meta', {}).get('mood')},
        'metrics': metrics,
        'audio': {
            'pitchRate': a_score.get('pitchRate'), 'drumGridRate': a_score.get('drumGridRate'),
            'key': a_tonal.get('key'), 'keyCorrelation': a_tonal.get('keyCorrelation'),
            'diatonicFit': a_tonal.get('diatonicFit'), 'tuningCents': a_tonal.get('tuningCents'),
            'peak': a_basic.get('peak'), 'rms': a_basic.get('rms'),
        },
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--quick', action='store_true', help='solo 5 casos (uno por estilo)')
    ap.add_argument('--keep', action='store_true', help='conservar out/tmp/compose-test')
    args = ap.parse_args()
    os.makedirs(WORK, exist_ok=True)
    cases = [
        ('nintendo-am', ['--style', 'nintendo', '--key', 'Am', '--seed', '1']),
        ('reggae-c', ['--style', 'reggae', '--key', 'C', '--seed', '1']),
        ('rock50-e', ['--style', 'rock50', '--key', 'E', '--seed', '1']),
        ('baroque-dm', ['--style', 'baroque', '--key', 'Dm', '--seed', '1']),
        ('classical-c', ['--style', 'classical', '--key', 'C', '--seed', '1']),
    ]
    if not args.quick:
        cases += [
            ('nintendo-c-34', ['--style', 'nintendo', '--key', 'C', '--meter', '3/4', '--seed', '2']),
            ('reggae-fsm-straight', ['--style', 'reggae', '--key', 'F#m', '--rhythm', 'straight', '--seed', '3']),
            ('rock50-g-march', ['--style', 'rock50', '--key', 'G', '--rhythm', 'march', '--complexity', '0.8', '--seed', '2']),
            ('baroque-bb-34', ['--style', 'baroque', '--key', 'Bb', '--meter', '3/4', '--seed', '2']),
            ('classical-g-44', ['--style', 'classical', '--key', 'G', '--meter', '4/4', '--seed', '2']),
            ('andalusian-am', ['--style', 'andalusian', '--key', 'Am', '--seed', '1']),
            ('chinese-d', ['--style', 'chinese', '--key', 'D', '--seed', '1']),
            ('german-folk-c', ['--style', 'german_folk', '--key', 'C', '--seed', '1']),
            ('american-folk-g', ['--style', 'american_folk', '--key', 'G', '--seed', '1']),
            ('nintendo-am-sad', ['--style', 'nintendo', '--key', 'Am', '--mood', 'sad', '--seed', '1']),
            ('classical-c-lively', ['--style', 'classical', '--key', 'C', '--mood', 'lively', '--seed', '1']),
        ]
    results = [test_case(n, a) for n, a in cases]

    # Determinismo, variación por semilla, complejidad y efecto del ritmo
    m1, s1, sc1 = generate('det-a', ['--style', 'nintendo', '--key', 'Am', '--seed', '5'])
    m2, s2, _ = generate('det-b', ['--style', 'nintendo', '--key', 'Am', '--seed', '5'])
    m3, _, sc3 = generate('det-c', ['--style', 'nintendo', '--key', 'Am', '--seed', '6'])
    det_ok = open(m1, 'rb').read() == open(m2, 'rb').read()
    seed_diff = open(m1, 'rb').read() != open(m3, 'rb').read()
    _, _, low = generate('cmp-low', ['--style', 'nintendo', '--key', 'C', '--complexity', '0.2', '--seed', '4'])
    _, _, high = generate('cmp-high', ['--style', 'nintendo', '--key', 'C', '--complexity', '0.9', '--seed', '4'])
    _, _, straight = generate('rhy-straight', ['--style', 'nintendo', '--key', 'C', '--rhythm', 'straight', '--seed', '4'])
    _, _, swing = generate('rhy-swing', ['--style', 'nintendo', '--key', 'C', '--rhythm', 'swing', '--seed', '4'])
    swing_odd = sum(1 for e in swing['tracks']['lead'] if e['row'] % 2 == 1)
    straight_odd = sum(1 for e in straight['tracks']['lead'] if e['row'] % 2 == 1)
    _, _, neu = generate('mood-neutral', ['--style', 'nintendo', '--key', 'C', '--seed', '4'])
    _, _, sad = generate('mood-sad', ['--style', 'nintendo', '--key', 'C', '--mood', 'sad', '--seed', '4'])
    _, _, lively = generate('mood-lively', ['--style', 'nintendo', '--key', 'C', '--mood', 'lively', '--seed', '4'])

    def melody_avg_midi(sc):
        evs = [e for e in sc['tracks']['lead'] if e.get('channel') == 2]
        return sum(e['midi'] for e in evs) / max(1, len(evs))

    invariants = [
        ('determinismo', det_ok, 'mismo seed debe dar el mismo .mod byte a byte'),
        ('variacion_por_semilla', seed_diff, 'otro seed debe cambiar la composición'),
        ('complejidad_aumenta_notas', len(high['tracks']['lead']) > len(low['tracks']['lead']),
         f"lead c0.9={len(high['tracks']['lead'])} vs c0.2={len(low['tracks']['lead'])}"),
        ('swing_desplaza_contratiempos', swing_odd > 0 and swing_odd > straight_odd,
         f"filas impares swing={swing_odd} straight={straight_odd}"),
        ('mood_tempo', sad['bpm'] < neu['bpm'] < lively['bpm'],
         f"sad={sad['bpm']} neutral={neu['bpm']} lively={lively['bpm']}"),
        ('mood_densidad', sad['complexity'] < neu['complexity'] < lively['complexity'],
         f"sad={sad['complexity']} neutral={neu['complexity']} lively={lively['complexity']}"),
        ('mood_registro_triste', melody_avg_midi(sad) < melody_avg_midi(neu),
         f"avg sad={melody_avg_midi(sad):.1f} neutral={melody_avg_midi(neu):.1f}"),
    ]
    for name, ok, detail in invariants:
        results.append({'name': name, 'ok': ok, 'errors': [] if ok else [detail], 'warnings': [], 'detail': detail})

    failed = 0
    for r in results:
        if r.get('metrics'):
            m = r['metrics']; a = r['audio']
            print(f"[test-compose] {r['name']:22s} {'PASS' if r['ok'] else 'FAIL'} "
                  f"notes={m['notesBass']}+{m['notesMelody']} drums={m['drums']} "
                  f"chord(bass/mel/arm)={m['bassChordRatio']}/{m['melodyStrongChordRatio']}/{m['harmonyChordRatio']} "
                  f"leap={m['melodyAvgLeap']}/{m['melodyMaxLeap']} audioPitch={a['pitchRate']} "
                  f"key={a['key']}({a['diatonicFit']}) peak={a['peak']}")
        else:
            print(f"[test-compose] {r['name']:22s} {'PASS' if r['ok'] else 'FAIL'} {r.get('detail','')}")
        for e in r.get('errors', []):
            print(f'    ERROR: {e}')
        for w in r.get('warnings', []):
            print(f'    aviso: {w}')
        if not r['ok']:
            failed += 1
    report_path = os.path.join(WORK, 'report.json')
    with open(report_path, 'w', encoding='utf-8') as f:
        json.dump({'cases': results, 'failed': failed}, f, ensure_ascii=False, indent=2)
    print(f'[test-compose] {len(results) - failed}/{len(results)} OK; informe: {report_path}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
