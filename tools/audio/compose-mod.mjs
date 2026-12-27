#!/usr/bin/env node
// Compositor procedural de módulos ProTracker (.mod) para el engine, con partitura esperada
// (.score.json) compatible con `tools/audio/analyze-waveform.py --score`.
//
// Uso:
//   node tools/audio/compose-mod.mjs --style nintendo --key Am --bpm 132 --meter 4/4 \
//     --complexity 0.65 --rhythm auto --seed 1 --out out/assets/compose/tema.mod
//   node tools/audio/compose-mod.mjs --list-styles
//   node tools/audio/compose-mod.mjs --selftest
//
// El módulo sale con 3 canales musicales (el 0 queda libre para el mixer de SFX del modo
// `AudioMode::Game`) y cumple la tabla de periodos de PtPlayer (C-1..B-3): cada instrumento
// elige el tamaño de ciclo (128/64/32 B) para que las notas reales entren en ese rango.
// La generación es determinista para (style, key, bpm, meter, complexity, rhythm, seed).
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { PERIOD_TABLE } from './compose/theory.mjs';
import { STYLES, RHYTHMS, MOODS, normalizeStyle, normalizeRhythm, normalizeMood, composeTrack } from './compose/composer.mjs';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const ARGV = process.argv.slice(2);
const has = (name) => ARGV.includes(name);
const arg = (name, fallback = '') => {
  const i = ARGV.indexOf(name);
  return i >= 0 && ARGV[i + 1] !== undefined ? ARGV[i + 1] : fallback;
};

const USAGE = `Uso: node tools/audio/compose-mod.mjs [opciones]
  --style <nintendo|reggae|rock50|baroque|classical>  estilo (alias: nes, barroco, vals...)
  --key <C|Am|F#m|Bb...>        tonalidad (sin sufijo = mayor, m/min = menor)
  --bpm <32..255>               tempo (defecto del estilo)
  --meter <4/4|3/4>             compás (defecto del estilo)
  --complexity <0..1>           densidad/ornamentos/amplitud melódica (def. estilo+mood)
  --mood <neutral|happy|lively|calm|sad|epic>  ánimo (tempo relativo, registro y densidad)
  --rhythm <${RHYTHMS.join('|')}>  groove (auto = defecto del estilo)
  --seed <n>                    semilla determinista (def. 1)
  --title <texto>               título de 20 caracteres del .mod
  --out <fichero.mod>           salida (def. out/assets/compose/<style>-<key>-<meter>-<bpm>-s<seed>.mod)
  --no-score                    no escribir el .score.json junto al .mod
  --ir <fichero.json>           escribe la representación intermedia (secciones/compases/eventos)
  --no-ir                       no escribir el .ir.json (por defecto va junto al .mod)
  --list-styles                 muestra estilos, BPM/compás/ritmo y progresión por defecto
  --selftest                    genera y valida todos los estilos/tonalidades/compases`;

function validateTrack(result) {
  const { mod, score, meta } = result;
  const problems = [];
  if (mod.length < 1084 || mod.subarray(1080, 1084).toString('ascii') !== 'M.K.') problems.push('cabecera M.K. inválida');
  if (mod.readUInt8(950) !== score.patterns) problems.push('song length != patrones');
  let sampleBytes = 0;
  for (let i = 0; i < 31; i++) sampleBytes += mod.readUInt16BE(20 + i * 30 + 22) * 2;
  const expectedLen = 1084 + score.patterns * 1024 + sampleBytes;
  if (mod.length !== expectedLen) problems.push(`tamaño ${mod.length} != esperado ${expectedLen}`);
  const notes = [];
  for (let p = 0; p < score.patterns; p++) {
    for (let r = 0; r < 64; r++) {
      for (let c = 0; c < 4; c++) {
        const o = 1084 + p * 1024 + (r * 4 + c) * 4;
        const b0 = mod[o], b1 = mod[o + 1], b2 = mod[o + 2], b3 = mod[o + 3];
        const period = ((b0 & 0x0f) << 8) | b1;
        const sample = (b0 & 0xf0) | (b2 >> 4);
        const effect = b2 & 0x0f;
        if (effect !== 0 && effect !== 0x0f && effect !== 0x0d) problems.push(`efecto no soportado ${effect} en p${p} r${r} c${c}`);
        if (period > 0) {
          if (!PERIOD_TABLE.includes(period)) problems.push(`periodo fuera de tabla ${period}`);
          if (sample < 1 || sample > 7) problems.push(`sample inválido ${sample}`);
          if (c === 0) problems.push(`nota en canal 0 (reservado a efectos/mixer)`);
          notes.push({ p, r, c, sample, period });
        }
      }
    }
  }
  if (notes.length === 0) problems.push('sin notas');
  if (!score.tracks.bass.length) problems.push('sin bajo');
  if (!score.tracks.lead.length) problems.push('sin melodía/armonía');
  for (const ev of [...score.tracks.bass, ...score.tracks.lead]) {
    if (!(ev.freqHz > 20 && ev.freqHz < 5000)) problems.push(`frecuencia inválida ${ev.freqHz}`);
    if (!(ev.row >= 0 && ev.row < score.totalRows)) problems.push(`fila fuera de rango ${ev.row}`);
  }
  if (Math.abs(score.rowMs - 15000 / score.bpm) > 0.01) problems.push('rowMs incoherente con bpm');
  if (meta.bytes !== mod.length) problems.push('meta.bytes incoherente');
  return problems;
}

function selftest() {
  const cases = [];
  for (const style of Object.keys(STYLES)) {
    for (const key of ['C', 'Am', 'F#m']) {
      const def = STYLES[style];
      for (const meter of [...new Set([def.meter, def.meter === '4/4' ? '3/4' : '4/4'])]) {
        for (const complexity of [0.2, 0.9]) {
          const rhythm = def.rhythm;
          cases.push({ style, key, meter, complexity, rhythm, seed: 1 });
        }
      }
    }
  }
  cases.push({ style: 'reggae', key: 'D', rhythm: 'straight', complexity: 0.5, seed: 2 });
  cases.push({ style: 'rock50', key: 'E', rhythm: 'swing', complexity: 0.7, seed: 3 });
  cases.push({ style: 'baroque', key: 'Dm', meter: '4/4', rhythm: 'syncopated', complexity: 0.8, seed: 4 });
  cases.push({ style: 'classical', key: 'Bb', meter: '4/4', rhythm: 'march', complexity: 0.3, seed: 5 });
  let failed = 0;
  for (const input of cases) {
    let result;
    try {
      result = composeTrack(input);
    } catch (err) {
      console.error('[compose] excepción', JSON.stringify(input), err.message);
      failed++;
      continue;
    }
    const problems = validateTrack(result);
    if (problems.length) {
      console.error('[compose] FAIL', JSON.stringify(input), problems.slice(0, 4).join('; '));
      failed++;
    }
  }
  if (failed) throw new Error(`selftest: ${failed}/${cases.length} casos fallan`);
  console.log(`[compose] selftest OK (${cases.length} casos, ${Object.keys(STYLES).length} estilos)`);
}

function listStyles() {
  for (const [name, cfg] of Object.entries(STYLES)) {
    const prog = cfg.progression(false).join(',');
    console.log(`${name.padEnd(12)} ${cfg.label.padEnd(30)} bpm=${cfg.bpm} compás=${cfg.meter} ritmo=${cfg.rhythm} complejidad=${cfg.complexity} progresión=[${prog}]`);
  }
  console.log('Moods: ' + Object.entries(MOODS).map(([k, v]) => `${k}(x${v.tempoMult},reg${v.registerShift},dens${v.density})`).join(', '));
  console.log('Alias: nes/8bit/chiptune, barroco, clasica/vals, rock/rockandroll, reggae/ska, andaluz/flamenco, china, aleman, americano/folk.');
  console.log(`Ritmos válidos: ${RHYTHMS.join(', ')}.`);
}

function main() {
  if (has('--help') || has('-h')) {
    console.log(USAGE);
    return 0;
  }
  if (has('--list-styles')) {
    listStyles();
    return 0;
  }
  if (has('--selftest')) {
    selftest();
    return 0;
  }
  const styleName = normalizeStyle(arg('--style', 'nintendo'));
  const keyText = arg('--key', 'C');
  const rhythm = normalizeRhythm(arg('--rhythm', 'auto'));
  const mood = normalizeMood(arg('--mood', 'neutral'));
  const input = {
    style: styleName,
    key: keyText,
    rhythm,
    mood,
    seed: Number(arg('--seed', '1')),
    title: arg('--title', ''),
  };
  const bpmText = arg('--bpm', '');
  if (bpmText !== '') input.bpm = Number(bpmText);
  const meterText = arg('--meter', '');
  if (meterText !== '') input.meter = meterText;
  const complexityText = arg('--complexity', '');
  if (complexityText !== '') input.complexity = Number(complexityText);
  if (!Number.isFinite(input.seed)) throw new Error('--seed debe ser entero');
  if (complexityText !== '' && !Number.isFinite(input.complexity)) throw new Error('--complexity debe ser número 0..1');
  if (bpmText !== '' && !Number.isFinite(input.bpm)) throw new Error('--bpm debe ser número 32..255');
  const result = composeTrack(input);
  const { meta } = result;
  const meterTag = meta.meter.replace('/', '');
  const defaultOut = path.join(ROOT, 'out/assets/compose', `${meta.style}-${meta.key}-${meterTag}-${meta.bpm}-${meta.mood}-s${meta.seed}.mod`);
  const outPath = path.resolve(arg('--out', defaultOut));
  fs.mkdirSync(path.dirname(outPath), { recursive: true });
  fs.writeFileSync(outPath, result.mod);
  const scorePath = outPath.replace(/\.mod$/i, '.score.json');
  if (!has('--no-score')) {
    result.score.module = path.basename(outPath);
    fs.writeFileSync(scorePath, JSON.stringify(result.score, null, 2) + '\n', 'utf8');
  }
  const irPath = arg('--ir', '') !== '' ? path.resolve(arg('--ir', '')) : outPath.replace(/\.mod$/i, '.ir.json');
  if (!has('--no-ir')) {
    fs.mkdirSync(path.dirname(irPath), { recursive: true });
    fs.writeFileSync(irPath, JSON.stringify(result.ir, null, 2) + '\n', 'utf8');
  }
  console.log(`[compose] ${meta.style} (${meta.label}) · ${meta.key} ${meta.mode} · ${meta.bpm} BPM · ${meta.meter} · ritmo=${meta.rhythm} · complejidad=${meta.complexity} · mood=${meta.mood} · semilla=${meta.seed}`);
  console.log(`[compose] ${meta.bars} compases, ${meta.patterns} patrones, ${meta.notes} notas, ${meta.drums} golpes de percusión, ${meta.bytes} B`);
  console.log(`[compose] MOD: ${outPath}`);
  if (!has('--no-score')) console.log(`[compose] partitura: ${scorePath}`);
  if (!has('--no-ir')) console.log(`[compose] IR: ${irPath}`);
  return 0;
}

try {
  process.exitCode = main();
} catch (err) {
  console.error(`[compose] ERROR: ${err.message}`);
  process.exitCode = 1;
}
