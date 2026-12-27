import {
  CLOCK_PAL, parseKey, scaleIntervals, degToMidi, fitMidi, midiName,
  encodeMidi, noteFreq, cell, clamp, mulberry32,
} from './theory.mjs';
import { makeSamples, SAMPLE, CYCLE_BYTES } from './synth.mjs';
import {
  STYLES, STYLE_ALIASES, RHYTHMS, METERS, BARS_PER_PATTERN,
  makeMotifs, bassEvents, drumEvents, harmonyEvents,
} from './arranger.mjs';
import { buildMod } from './writer.mjs';

export { STYLES, RHYTHMS, METERS };

export function normalizeStyle(name) {
  const key = String(name || '').trim().toLowerCase();
  const style = STYLE_ALIASES[key] || (key in STYLES ? key : null);
  if (!style) throw new Error(`estilo desconocido: ${name} (usa --list-styles)`);
  return style;
}

export function normalizeRhythm(name) {
  const r = String(name || 'auto').trim().toLowerCase();
  if (!RHYTHMS.includes(r)) throw new Error(`ritmo desconocido: ${name} (${RHYTHMS.join(', ')})`);
  return r;
}

function withDurations(events, totalRows) {
  const sorted = [...events].sort((a, b) => a.row - b.row);
  const rows = [...new Set(sorted.map((e) => e.row))].sort((a, b) => a - b);
  return sorted.map((e) => {
    const idx = rows.indexOf(e.row);
    const next = idx + 1 < rows.length ? rows[idx + 1] : rows[0] + totalRows;
    return { ...e, durationRows: Math.max(1, next - e.row) };
  });
}

export function composeTrack(input = {}) {
  const styleName = normalizeStyle(input.style || 'nintendo');
  const cfg = { ...STYLES[styleName], name: styleName };
  const key = parseKey(input.key || 'C');
  const meter = input.meter || cfg.meter;
  if (!(meter in METERS)) throw new Error(`compás no soportado: ${meter} (4/4, 3/4)`);
  const rpb = METERS[meter];
  const bpm = clamp(Math.round(input.bpm ?? cfg.bpm), 32, 255);
  const complexity = clamp(Number(input.complexity ?? cfg.complexity), 0, 1);
  const rhythmArg = normalizeRhythm(input.rhythm ?? 'auto');
  const rhythm = rhythmArg === 'auto' ? cfg.rhythm : rhythmArg;
  const seed = Math.max(1, Math.floor(Number(input.seed ?? 1)));
  const rng = mulberry32(seed);
  const intervals = scaleIntervals(styleName, key.mode);
  const progression = cfg.progression(key.mode === 'minor');
  const totalBars = progression.length;
  const patternCount = Math.ceil(totalBars / BARS_PER_PATTERN);
  const patterns = Array.from({ length: patternCount }, () => new Uint8Array(1024));

  const writeCell = (pat, patRow, ch, bytes) => {
    if (pat < 0 || pat >= patternCount || patRow < 0 || patRow >= 64) return false;
    const o = (patRow * 4 + ch) * 4;
    const data = patterns[pat];
    if (data[o] || data[o + 1] || data[o + 2] || data[o + 3]) return false;
    for (let i = 0; i < 4; i++) data[o + i] = bytes[i];
    return true;
  };
  const put = (bar, row, ch, bytes) => {
    const pat = Math.floor(bar / BARS_PER_PATTERN);
    const patRow = (bar % BARS_PER_PATTERN) * rpb + row;
    return writeCell(pat, patRow, ch, bytes);
  };

  // Tempo (Fxx) en la fila 0 del patrón 0; en 3/4 cada patrón rompe en su última fila
  // activa (D00): si se pusiera en la 48, esa fila vacía sumaría un tiempo extra y
  // desalinearía los 4 compases de 12 filas (score) respecto al reproductor.
  writeCell(0, 0, 0, cell(0, 0, 0x0f, bpm));
  const patRows = rpb * BARS_PER_PATTERN;
  if (patRows < 64) {
    for (let p = 0; p < patternCount; p++) writeCell(p, patRows - 1, 0, cell(0, 0, 0x0d, 0));
  }

  const samples = makeSamples(cfg);
  const tracks = { bass: [], lead: [], drums: [] };
  const addPitch = (bar, row, ch, sample, midi, kind) => {
    const cycle = CYCLE_BYTES[sample];
    const period = encodeMidi(midi, cycle);
    if (!period) return false;
    if (!put(bar, row, ch, cell(sample, period))) return false;
    const target = kind === 'bass' ? tracks.bass : tracks.lead;
    target.push({
      row: bar * rpb + row, channel: ch, sample, kind, note: midiName(midi), midi,
      freqHz: Number(noteFreq(period, cycle).toFixed(2)), period,
    });
    return true;
  };

  const motifs = makeMotifs(cfg, complexity, rpb, rhythm, rng);
  const leadTonic = 60 + key.pc;
  const leadRange = cfg.leadSample === SAMPLE.PLUCK ? [48, 71] : [48, 83];
  const bassTonic = 36 + key.pc;
  const harmonyTonic = 48 + key.pc;
  const leadKind = cfg.leadSample === SAMPLE.PLUCK ? 'pluck' : 'lead';

  for (let bar = 0; bar < totalBars; bar++) {
    const chordDeg = progression[bar];
    for (const ev of bassEvents(cfg, complexity, rpb, rhythm)) {
      const midi = fitMidi(degToMidi(bassTonic, intervals, chordDeg + ev.offset), 36, 59);
      if (midi !== null) addPitch(bar, ev.row, 1, SAMPLE.BASS, midi, 'bass');
    }
    const motif = motifs[bar % 4];
    for (let i = 0; i < motif.rows.length; i++) {
      let off = motif.offsets[i];
      if (complexity > 0.6 && bar >= 4 && i === motif.offsets.length - 1 && bar % 4 === 3) off = 0;
      const midi = fitMidi(degToMidi(leadTonic, intervals, chordDeg + off), leadRange[0], leadRange[1]);
      if (midi !== null) addPitch(bar, motif.rows[i], 2, cfg.leadSample, midi, leadKind);
    }
    if (cfg.third === 'drums') {
      for (const ev of drumEvents(cfg, complexity, rpb, rhythm, bar, totalBars)) {
        if (put(bar, ev.row, 3, cell(ev.sample, 428))) {
          tracks.drums.push({ row: bar * rpb + ev.row, channel: 3, sample: ev.sample });
        }
      }
    } else {
      for (const ev of harmonyEvents(cfg, complexity, rpb, rhythm)) {
        const midi = fitMidi(degToMidi(harmonyTonic, intervals, chordDeg + ev.offset), 48, 71);
        if (midi !== null) addPitch(bar, ev.row, 3, SAMPLE.PLUCK, midi, 'pluck');
      }
    }
  }

  const totalRows = totalBars * rpb;
  const rowMs = 15000 / bpm; // speed 6 a `bpm` (tempo Fxx)
  const orders = Array.from({ length: patternCount }, (_, i) => i);
  const title = input.title || `Composed ${styleName} ${key.label}`;
  const score = {
    module: `${styleName}_${key.label}.mod`,
    style: styleName,
    styleLabel: cfg.label,
    key: key.label,
    mode: key.mode,
    bpm,
    speed: 6,
    rowMs: Number(rowMs.toFixed(3)),
    meter,
    rowsPerPattern: 64,
    rowsPerBar: rpb,
    patternActiveRows: patRows,
    barsPerPattern: BARS_PER_PATTERN,
    bars: totalBars,
    patterns: patternCount,
    progression,
    tonicPc: key.pc,
    scaleSemitones: intervals,
    bassChannel: 1,
    leadChannel: 2,
    thirdChannel: 3,
    complexity: Number(complexity.toFixed(2)),
    rhythm,
    seed,
    clockHz: CLOCK_PAL,
    totalRows,
    loopDurationMs: Number((totalRows * rowMs).toFixed(1)),
    tracks: {
      bass: withDurations(tracks.bass, totalRows),
      lead: withDurations(tracks.lead, totalRows),
      drums: tracks.drums.sort((a, b) => a.row - b.row),
    },
  };
  const mod = buildMod({ samples, patterns, orders, title });
  return {
    mod, score,
    meta: {
      style: styleName, label: cfg.label, key: key.label, mode: key.mode, meter, bpm,
      rhythm, complexity, seed, bars: totalBars, patterns: patternCount,
      notes: tracks.bass.length + tracks.lead.length, drums: tracks.drums.length,
      bytes: mod.length,
    },
  };
}
