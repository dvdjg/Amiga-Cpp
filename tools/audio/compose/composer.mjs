import {
  CLOCK_PAL, parseKey, scaleIntervals, degToMidi, fitMidi, midiName,
  encodeMidi, noteFreq, cell, clamp, mulberry32, chordTones, mod,
} from './theory.mjs';
import { makeSamples, SAMPLE, CYCLE_BYTES } from './synth.mjs';
import {
  STYLES, MOODS, RHYTHMS, METERS, BARS_PER_PATTERN,
  normalizeStyle, normalizeRhythm, normalizeMood,
} from './profiles.mjs';
import { makeMotifs, bassEvents, drumEvents, harmonyEvents } from './arranger.mjs';
import { buildMod } from './writer.mjs';

export { STYLES, MOODS, RHYTHMS, METERS };
export { normalizeStyle, normalizeRhythm, normalizeMood };

function withDurations(events, totalRows) {
  const sorted = [...events].sort((a, b) => a.row - b.row);
  const rows = [...new Set(sorted.map((e) => e.row))].sort((a, b) => a - b);
  return sorted.map((e) => {
    const idx = rows.indexOf(e.row);
    const next = idx + 1 < rows.length ? rows[idx + 1] : rows[0] + totalRows;
    return { ...e, durationRows: Math.max(1, next - e.row) };
  });
}

const isPerfect = (a, b) => {
  const d = mod(a - b, 12);
  return d === 0 || d === 7;
};

function parallelPerfect(lastB, lastM, curB, curM) {
  if (lastB === null || lastM === null || curB === null || curM === null) return false;
  if (!isPerfect(lastB, lastM) || !isPerfect(curB, curM)) return false;
  const bm = curB - lastB;
  const mm = curM - lastM;
  return bm !== 0 && mm !== 0 && Math.sign(bm) === Math.sign(mm);
}

export function composeTrack(input = {}) {
  const styleName = normalizeStyle(input.style || 'nintendo');
  const cfg = { ...STYLES[styleName], name: styleName };
  const moodName = normalizeMood(input.mood || 'neutral');
  const mood = MOODS[moodName];
  const key = parseKey(input.key || 'C');
  const meter = input.meter || cfg.meter;
  if (!(meter in METERS)) throw new Error(`compás no soportado: ${meter} (4/4, 3/4)`);
  const rpb = METERS[meter];
  const bpm = clamp(Math.round(input.bpm ?? cfg.bpm * (mood.tempoMult ?? 1)), 32, 255);
  const complexity = clamp(Number(input.complexity ?? clamp(cfg.complexity * 0.4 + (mood.density ?? 0.6) * 0.6, 0, 1)), 0, 1);
  const rhythmArg = normalizeRhythm(input.rhythm ?? 'auto');
  const rhythm = rhythmArg === 'auto' ? cfg.rhythm : rhythmArg;
  const seed = Math.max(1, Math.floor(Number(input.seed ?? 1)));
  const rng = mulberry32(seed);
  const scale = cfg.scale ?? scaleIntervals(styleName, key.mode);
  const ct = chordTones(scale);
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
  // activa (D00) para no sumar una fila vacía que desalinee los compases.
  writeCell(0, 0, 0, cell(0, 0, 0x0f, bpm));
  const patRows = rpb * BARS_PER_PATTERN;
  if (patRows < 64) {
    for (let p = 0; p < patternCount; p++) writeCell(p, patRows - 1, 0, cell(0, 0, 0x0d, 0));
  }

  const samples = makeSamples(cfg);
  const tracks = { bass: [], lead: [], drums: [] };
  const addPitch = (bar, row, ch, sample, midi, kind, articulation = 'normal') => {
    const cycle = CYCLE_BYTES[sample];
    const period = encodeMidi(midi, cycle);
    if (!period) return false;
    if (!put(bar, row, ch, cell(sample, period))) return false;
    const target = kind === 'bass' ? tracks.bass : tracks.lead;
    target.push({
      row: bar * rpb + row, channel: ch, sample, kind, articulation, note: midiName(midi), midi,
      freqHz: Number(noteFreq(period, cycle).toFixed(2)), period,
    });
    return true;
  };

  const shift = mood.registerShift ?? 0;
  const motifs = makeMotifs(cfg, complexity, rpb, rhythm, rng, scale);
  const leadTonic = 60 + key.pc + shift;
  const leadRange = cfg.leadSample === SAMPLE.PLUCK ? [48, 71] : [48, 83];
  const bassTonic = 36 + key.pc;
  const harmonyTonic = 48 + key.pc + shift;
  const leadKind = cfg.leadSample === SAMPLE.PLUCK ? 'pluck' : 'lead';
  let prevBassRoot = null;
  let prevFirstMel = null;

  for (let bar = 0; bar < totalBars; bar++) {
    const chordDeg = progression[bar];
    const bassPlanned = [];
    for (const ev of bassEvents(cfg, complexity, rpb, rhythm, scale)) {
      const midi = fitMidi(degToMidi(bassTonic, scale, chordDeg + ev.offset), 36, 59);
      if (midi !== null) bassPlanned.push({ row: ev.row, midi, offset: ev.offset });
    }
    for (const ev of bassPlanned) addPitch(bar, ev.row, 1, SAMPLE.BASS, ev.midi, 'bass');
    const bassRoot = bassPlanned.length ? bassPlanned[0].midi : null;

    const motif = motifs[bar % 4];
    let rows = motif.rows;
    let offsets = [...motif.offsets];
    if (cfg.variation === 'retrograde' && complexity > 0.55 && bar >= totalBars / 2 && bar % 4 === 3) {
      offsets = offsets.reverse();
    }
    const planned = [];
    for (let i = 0; i < rows.length; i++) {
      let off = offsets[i];
      if (bar === totalBars - 1 && i === offsets.length - 1) off = 0; // cadencia final en tónica
      let midi = fitMidi(degToMidi(leadTonic, scale, chordDeg + off), leadRange[0], leadRange[1]);
      if (midi === null) continue;
      if (i === 0) {
        // Reparación de quintas/octavas paralelas entre bajo y voz exterior (por compás).
        if (parallelPerfect(prevBassRoot, prevFirstMel, bassRoot, midi)) {
          const cands = [ct[1], ct[2], 0, scale.length, off + 2, off - 2];
          for (const alt of cands) {
            const m2 = fitMidi(degToMidi(leadTonic, scale, chordDeg + alt), leadRange[0], leadRange[1]);
            if (m2 !== null && !parallelPerfect(prevBassRoot, prevFirstMel, bassRoot, m2)) {
              off = alt;
              midi = m2;
              break;
            }
          }
        }
        prevBassRoot = bassRoot;
        prevFirstMel = midi;
      }
      planned.push({ row: rows[i], midi, off, articulation: i === 0 ? 'strong' : (rows[i] % 4 === 0 ? 'strong' : 'passing') });
    }
    for (const ev of planned) addPitch(bar, ev.row, 2, cfg.leadSample, ev.midi, leadKind, ev.articulation);

    if (cfg.third === 'drums') {
      for (const ev of drumEvents(cfg, complexity, rpb, rhythm, bar, totalBars)) {
        if (put(bar, ev.row, 3, cell(ev.sample, 428))) {
          tracks.drums.push({ row: bar * rpb + ev.row, channel: 3, sample: ev.sample });
        }
      }
    } else {
      for (const ev of harmonyEvents(cfg, complexity, rpb, rhythm, scale)) {
        const midi = fitMidi(degToMidi(harmonyTonic, scale, chordDeg + ev.offset), 48, 71);
        if (midi !== null) addPitch(bar, ev.row, 3, SAMPLE.PLUCK, midi, 'pluck', 'harmony');
      }
    }
  }

  const totalRows = totalBars * rpb;
  const rowMs = 15000 / bpm;
  const orders = Array.from({ length: patternCount }, (_, i) => i);
  const title = input.title || `Composed ${styleName} ${key.label}`;
  const score = {
    module: `${styleName}_${key.label}.mod`, style: styleName, styleLabel: cfg.label,
    key: key.label, mode: key.mode, mood: moodName, moodLabel: mood.label ?? moodName,
    third: cfg.third, harmony: cfg.harmony ?? null, cadence: cfg.cadence ?? 'authentic',
    variation: cfg.variation ?? 'none',
    bpm, speed: 6, rowMs: Number(rowMs.toFixed(3)), meter, rowsPerPattern: 64, rowsPerBar: rpb,
    patternActiveRows: patRows, barsPerPattern: BARS_PER_PATTERN, bars: totalBars,
    patterns: patternCount, progression, tonicPc: key.pc, scaleSemitones: scale,
    bassChannel: 1, leadChannel: 2, thirdChannel: 3, complexity: Number(complexity.toFixed(2)),
    rhythm, seed, clockHz: CLOCK_PAL, totalRows, loopDurationMs: Number((totalRows * rowMs).toFixed(1)),
    tracks: {
      bass: withDurations(tracks.bass, totalRows),
      lead: withDurations(tracks.lead, totalRows),
      drums: tracks.drums.sort((a, b) => a.row - b.row),
    },
  };
  const mod = buildMod({ samples, patterns, orders, title });

  // Representación intermedia (IR): secciones, compases, acordes y eventos por voz.
  const sections = [];
  for (let s = 0; s < totalBars; s += BARS_PER_PATTERN) {
    const end = Math.min(totalBars, s + BARS_PER_PATTERN);
    sections.push({
      name: String.fromCharCode(65 + Math.floor(s / BARS_PER_PATTERN)),
      startBar: s, barCount: end - s, progression: progression.slice(s, end),
      cadence: end === totalBars ? cfg.cadence : (progression[end - 1] === 0 ? 'tonic' : 'half'),
    });
  }
  const barsIr = [];
  for (let b = 0; b < totalBars; b++) {
    const chordDeg = progression[b];
    const inBar = (e) => e.row >= b * rpb && e.row < (b + 1) * rpb;
    const mapEv = (e, voice) => ({
      voice, rowInBar: e.row - b * rpb, midi: e.midi, note: e.note,
      sample: e.sample, kind: e.kind, articulation: e.articulation ?? 'normal',
    });
    barsIr.push({
      index: b, chordDegree: chordDeg,
      chordMidi: ct.map((o) => degToMidi(60 + key.pc, scale, chordDeg + o)),
      bass: tracks.bass.filter(inBar).map((e) => mapEv(e, 'bass')),
      melody: tracks.lead.filter((e) => e.channel === 2 && inBar(e)).map((e) => mapEv(e, 'melody')),
      harmony: tracks.lead.filter((e) => e.channel === 3 && inBar(e)).map((e) => mapEv(e, 'harmony')),
      drums: tracks.drums.filter(inBar).map((e) => ({ rowInBar: e.row - b * rpb, sample: e.sample })),
    });
  }
  const ir = {
    version: 1,
    meta: {
      style: styleName, label: cfg.label, key: key.label, mode: key.mode, mood: moodName,
      scaleSemitones: scale, bpm, meter, rhythm, complexity: Number(complexity.toFixed(2)), seed,
    },
    sections, bars: barsIr,
  };
  return {
    mod, score, ir,
    meta: {
      style: styleName, label: cfg.label, key: key.label, mode: key.mode, mood: moodName,
      meter, bpm, rhythm, complexity, seed, bars: totalBars, patterns: patternCount,
      notes: tracks.bass.length + tracks.lead.length, drums: tracks.drums.length, bytes: mod.length,
    },
  };
}
