import { SAMPLE } from './synth.mjs';
import {
  evenRange, quarterRange, applySwing, uniqueRows, chordTones,
} from './theory.mjs';
import { STYLES, STYLE_ALIASES, RHYTHMS, METERS, BARS_PER_PATTERN } from './profiles.mjs';

export { SAMPLE, STYLES, STYLE_ALIASES, RHYTHMS, METERS, BARS_PER_PATTERN };

function pick(arr, rng) {
  return arr[Math.min(arr.length - 1, Math.floor(rng() * arr.length))];
}

function leadRows(cfg, complexity, rpb, rhythm, rng) {
  const quarters = quarterRange(rpb);
  const doubles = evenRange(rpb);
  let rows;
  if (cfg.leadKind === 'skank') {
    rows = (rhythm === 'straight' || rhythm === 'march') ? quarters : doubles.filter((r) => r % 4 === 2);
  } else if (cfg.leadKind === 'arpeggio') {
    rows = [...doubles];
    if (complexity > 0.68) {
      for (const q of quarters) if (rng() < 0.45) rows.push(q + 1);
    }
  } else if (cfg.leadKind === 'lyrical') {
    if (complexity < 0.4) rows = [0, rpb / 2].filter((r) => r < rpb);
    else if (complexity < 0.72) rows = quarters;
    else rows = doubles;
  } else if (cfg.leadKind === 'riff') {
    rows = complexity < 0.35 ? [0, 4, 6, 8, 12, 14] : [...doubles];
    if (complexity > 0.75) for (const q of quarters) if (rng() < 0.35) rows.push(q + 3);
  } else {
    rows = complexity < 0.3 ? quarters : [...doubles];
    if (complexity > 0.72) for (const q of quarters) if (rng() < 0.45) rows.push(q + 3);
  }
  if (cfg.leadKind !== 'skank') {
    if (rhythm === 'syncopated') rows = rows.map((r) => (r % 4 === 0 && r > 0 ? r - 1 : r));
    else if (rhythm === 'offbeat') rows = rows.map((r) => (r % 4 === 0 ? r + 2 : r));
    else if (rhythm === 'march') rows = rows.filter((r) => r % 4 === 0);
  }
  return uniqueRows(applySwing(rows, rhythm), rpb);
}

// Cuatro compases de motivo (A A B A por posición de compás). Los offsets son grados de escala
// relativos a la fundamental del acorde: 0,2,4 son tríada y los demás, notas de paso.
export function makeMotifs(cfg, complexity, rpb, rhythm, rng, intervals) {
  const motifs = [];
  const ct = chordTones(intervals);
  const third = ct[1];
  const fifth = ct[2];
  const octave = intervals.length;
  for (let m = 0; m < 4; m++) {
    const rows = leadRows(cfg, complexity, rpb, rhythm, rng);
    const offsets = [];
    let prev = 0;
    let lastLeap = 0;
    for (let i = 0; i < rows.length; i++) {
      const row = rows[i];
      const strong = row % 4 === 0;
      let off;
      if (cfg.leadKind === 'skank') {
        const sk = [0, third, fifth, third, fifth, third, 0, third];
        off = sk[i % sk.length];
      } else if (cfg.leadKind === 'arpeggio') {
        const arps = [
          [0, third, fifth, third, fifth, octave, fifth, third],
          [0, fifth, third, fifth, 0, third, fifth, octave],
          [octave, fifth, third, fifth, 0, third, fifth, third],
          [0, third, fifth, octave, fifth, third, 0, third],
        ];
        off = arps[m % 4][i % 8];
        if (complexity > 0.7 && i % 5 === 4) off = i % 2 ? third : fifth;
      } else if (cfg.leadKind === 'riff') {
        const riffs = [
          [0, 2, 4, 5, 4, 2, 0, 2], [0, 2, 4, 7, 4, 2, 4, 0],
          [4, 2, 4, 5, 4, 2, 0, 2], [0, 4, 2, 4, 5, 4, 2, 0],
        ];
        off = riffs[m % 4][i % 8];
      } else {
        // Tiempos fuertes en notas de acorde; débiles con grados de paso/bordadura.
        const strongPool = complexity > 0.65
          ? [0, third, fifth, octave, octave + third]
          : [0, third, fifth, octave];
        const weakPool = complexity > 0.65
          ? [-3, -2, -1, 1, 2, 3, 4, 5, 6]
          : [-2, -1, 1, 2, 3, 4, 5];
        const pool = strong ? strongPool : weakPool;
        const maxLeap = complexity > 0.6 ? 5 : 3;
        let cands = pool.filter((x) => Math.abs(x - prev) <= maxLeap);
        // Compensación de salto: tras un salto grande, preferir paso en sentido contrario.
        if (Math.abs(lastLeap) >= 4) {
          const compensated = cands.filter((x) => x !== prev && Math.sign(x - prev) === -Math.sign(lastLeap));
          if (compensated.length) cands = compensated;
        }
        off = pick(cands.length ? cands : pool, rng);
      }
      if (i === rows.length - 1 && strong && cfg.leadKind !== 'riff') off = 0;
      offsets.push(off);
      lastLeap = off - prev;
      prev = off;
    }
    motifs.push({ rows, offsets });
  }
  return motifs;
}

function withSwingRow(row, rhythm, rpb) {
  let r = row;
  if (rhythm === 'swing' || rhythm === 'shuffle') {
    if (r % 4 === 2) r += 1;
  }
  return r >= 0 && r < rpb ? r : null;
}

// Línea de bajo: devuelve offsets de grado relativos a la fundamental del acorde.
export function bassEvents(cfg, complexity, rpb, rhythm, intervals) {
  const beats = rpb / 4;
  const out = [];
  const ct = chordTones(intervals);
  const third = ct[1];
  const fifth = ct[2];
  const octave = intervals.length;
  const addPos = (posBeats, offset) => {
    const row = withSwingRow(Math.round(posBeats * 4), rhythm, rpb);
    if (row !== null) out.push({ row, offset });
  };
  const style = cfg.bassStyle || cfg.name;
  if (style === 'reggae' || style === 'andalusian') {
    const pat = style === 'andalusian'
      ? [[0, 0], [1, 0], [1.5, fifth], [2, 0], [3, third], [3.5, fifth]]
      : [[0, 0], [1.5, 0], [2, fifth], [3, third]];
    for (const [pos, off] of pat) if (pos < beats) addPos(pos, off);
    if (complexity > 0.65 && beats > 2) addPos(1.75, third);
  } else if (style === 'rock50') {
    const offs = [0, 2, 4, 5, 0, 2, 4, 5];
    for (let e = 0; e < 2 * beats; e++) addPos(e * 0.5, offs[e % 8]);
  } else if (style === 'baroque') {
    if (complexity > 0.65) {
      const offs = [0, fifth, third, fifth, 0, fifth, octave, fifth];
      for (let e = 0; e < 2 * beats; e++) addPos(e * 0.5, offs[e % 8]);
    } else {
      const offs = [0, fifth, 0, third];
      for (let b = 0; b < beats; b++) addPos(b, offs[b % 4]);
    }
  } else if (style === 'waltz') {
    const offs = [0, fifth, third];
    for (let b = 0; b < beats; b++) addPos(b, offs[b % 3]);
  } else if (style === 'boomchuck') {
    const offs = [0, fifth, 0, fifth];
    for (let b = 0; b < beats; b++) addPos(b, offs[b % 4]);
  } else if (style === 'classical') {
    const offs = [0, fifth, third, fifth];
    for (let e = 0; e < 2 * beats; e++) addPos(e * 0.5, offs[e % 4]);
  } else { // nintendo (y estilos con bajo bouncy)
    if (complexity < 0.45) {
      const offs = [0, 0, fifth, 0];
      for (let b = 0; b < beats; b++) addPos(b, offs[b % 4]);
    } else {
      const offs = [0, 0, fifth, 0, 0, octave, fifth, 0];
      for (let e = 0; e < 2 * beats; e++) addPos(e * 0.5, offs[e % 8]);
    }
  }
  const seen = new Set();
  return out.filter((e) => (seen.has(e.row) ? false : (seen.add(e.row), true)))
    .sort((a, b) => a.row - b.row);
}

// Percusión en un solo canal (se alternan bombo/caja/hats; nunca se solapan).
export function drumEvents(cfg, complexity, rpb, rhythm, bar, totalBars) {
  const beats = rpb / 4;
  const map = new Map();
  const put = (posBeats, sample) => {
    const row = withSwingRow(Math.round(posBeats * 4), rhythm, rpb);
    if (row !== null && !map.has(row)) map.set(row, sample);
  };
  const offbeatHats = () => {
    for (let b = 0; b < beats; b++) put(b + 0.5, SAMPLE.HAT);
  };
  if (cfg.drumStyle === 'reggae') {
    put(0, SAMPLE.KICK);
    if (beats > 2) put(2, SAMPLE.SNARE);
    offbeatHats();
    if (complexity > 0.75 && bar % 4 === 3 && beats > 2) put(1.5, SAMPLE.KICK);
  } else if (cfg.drumStyle === 'rock50') {
    put(0, SAMPLE.KICK);
    if (beats > 2) put(2, SAMPLE.KICK);
    if (complexity > 0.5 && beats > 2) put(2.5, SAMPLE.KICK);
    if (beats > 1) put(1, SAMPLE.SNARE);
    if (beats > 3) put(3, SAMPLE.SNARE);
    offbeatHats();
    if (complexity > 0.65 && bar === totalBars - 1 && beats > 3) {
      put(3.5, SAMPLE.SNARE);
      put(3.75, SAMPLE.SNARE);
    }
  } else {
    put(0, SAMPLE.KICK);
    if (beats > 2) put(2, SAMPLE.KICK);
    if (beats > 1) put(1, SAMPLE.SNARE);
    if (beats > 3) put(3, SAMPLE.SNARE);
    offbeatHats();
    if (complexity > 0.72 && bar === totalBars - 1 && beats > 3) put(3.25, SAMPLE.KICK);
  }
  return [...map.entries()].map(([row, sample]) => ({ row, sample })).sort((a, b) => a.row - b.row);
}

// Canal 3 armónico para estilos sin percusión (barroco: arpegio; clásica: acordes por tiempo).
export function harmonyEvents(cfg, complexity, rpb, rhythm, intervals) {
  const out = [];
  const ct = chordTones(intervals);
  const third = ct[1];
  const fifth = ct[2];
  const octave = intervals.length;
  if (cfg.harmony === 'arpeggio') {
    const rows = evenRange(rpb);
    const offs = [0, third, fifth, third, fifth, octave, fifth, third];
    rows.forEach((row, i) => out.push({ row, offset: offs[i % offs.length] }));
  } else if (cfg.harmony === 'waltz') {
    // Vals: acordes/arpegio suave en los tiempos 2 y 3 (el 1 es el bajo).
    const beats = rpb / 4;
    for (let b = 1; b < beats; b++) {
      out.push({ row: b * 4, offset: b % 2 === 1 ? third : fifth });
      if (complexity > 0.6) out.push({ row: b * 4 + 2, offset: fifth });
    }
  } else {
    const beats = rpb / 4;
    const offs = [0, third, fifth, third];
    for (let b = 0; b < beats; b++) {
      out.push({ row: b * 4, offset: offs[b % 4] });
      if (complexity > 0.65 && b % 2 === 1) out.push({ row: b * 4 + 2, offset: third });
    }
  }
  const map = new Map();
  for (const ev of out) {
    const row = withSwingRow(ev.row, rhythm, rpb);
    if (row !== null && !map.has(row)) map.set(row, ev.offset);
  }
  return [...map.entries()].map(([row, offset]) => ({ row, offset })).sort((a, b) => a.row - b.row);
}
