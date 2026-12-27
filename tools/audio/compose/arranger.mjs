import { SAMPLE } from './synth.mjs';
import { evenRange, quarterRange, applySwing, uniqueRows } from './theory.mjs';

export { SAMPLE };

// Estilos: progresión por grados de escala, tempo/compás/ritmo y reparto de canales.
// `rhythm` por defecto es el groove del estilo; el usuario puede sobreescribirlo.
export const STYLES = {
  nintendo: {
    label: 'Nintendo 80s / chiptune', bpm: 132, meter: '4/4', rhythm: 'syncopated', complexity: 0.65,
    leadSample: SAMPLE.LEAD, leadKind: 'melody', third: 'drums', drumStyle: 'nintendo', pulseDuty: 0.25,
    progression: (minor) => (minor ? [0, 5, 2, 6, 0, 5, 3, 4] : [0, 4, 5, 3, 0, 3, 4, 0]),
  },
  reggae: {
    label: 'Reggae / ska', bpm: 96, meter: '4/4', rhythm: 'offbeat', complexity: 0.55,
    leadSample: SAMPLE.PLUCK, leadKind: 'skank', third: 'drums', drumStyle: 'reggae', pulseDuty: 0.5,
    progression: () => [0, 3, 0, 4, 0, 5, 3, 4],
  },
  rock50: {
    label: 'Rock de los 50 / boogie', bpm: 150, meter: '4/4', rhythm: 'shuffle', complexity: 0.6,
    leadSample: SAMPLE.PLUCK, leadKind: 'riff', third: 'drums', drumStyle: 'rock50', pulseDuty: 0.5,
    progression: () => [0, 0, 0, 0, 3, 3, 0, 0, 4, 3, 0, 4],
  },
  baroque: {
    label: 'Barroco / contrapunto', bpm: 104, meter: '4/4', rhythm: 'straight', complexity: 0.7,
    leadSample: SAMPLE.PLUCK, leadKind: 'arpeggio', third: 'harmony', harmony: 'arpeggio', pulseDuty: 0.5,
    progression: () => [0, 5, 3, 4, 0, 3, 4, 0],
  },
  classical: {
    label: 'Clásica / vals', bpm: 108, meter: '3/4', rhythm: 'straight', complexity: 0.5,
    leadSample: SAMPLE.SOFT, leadKind: 'lyrical', third: 'harmony', harmony: 'chords', pulseDuty: 0.5,
    progression: () => [0, 3, 4, 0, 0, 5, 3, 4],
  },
};

export const STYLE_ALIASES = {
  nintendo: 'nintendo', nes: 'nintendo', '8bit': 'nintendo', arcade: 'nintendo', chiptune: 'nintendo',
  reggae: 'reggae', reggaeton: 'reggae', ska: 'reggae',
  rock50: 'rock50', rock: 'rock50', rockandroll: 'rock50', rocknroll: 'rock50', 'rock50s': 'rock50',
  baroque: 'baroque', barroco: 'baroque',
  classical: 'classical', clasica: 'classical', classica: 'classical', waltz: 'classical', vals: 'classical',
};
export const RHYTHMS = ['auto', 'straight', 'swing', 'shuffle', 'syncopated', 'offbeat', 'march'];
export const METERS = { '4/4': 16, '3/4': 12 };
const BARS_PER_PATTERN = 4;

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
export function makeMotifs(cfg, complexity, rpb, rhythm, rng) {
  const motifs = [];
  for (let m = 0; m < 4; m++) {
    const rows = leadRows(cfg, complexity, rpb, rhythm, rng);
    const offsets = [];
    let prev = 0;
    for (let i = 0; i < rows.length; i++) {
      const row = rows[i];
      const strong = row % 4 === 0;
      let off;
      if (cfg.leadKind === 'skank') {
        off = [0, 2, 4, 2, 4, 2, 0, 2][i % 8];
      } else if (cfg.leadKind === 'arpeggio') {
        const arps = [
          [0, 2, 4, 2, 4, 7, 4, 2], [0, 4, 2, 4, 0, 2, 4, 7],
          [7, 4, 2, 4, 0, 2, 4, 2], [0, 2, 4, 7, 4, 2, 0, 2],
        ];
        off = arps[m % 4][i % 8];
        if (complexity > 0.7 && i % 5 === 4) off = i % 2 ? 2 : 4;
      } else if (cfg.leadKind === 'riff') {
        const riffs = [
          [0, 2, 4, 5, 4, 2, 0, 2], [0, 2, 4, 7, 4, 2, 4, 0],
          [4, 2, 4, 5, 4, 2, 0, 2], [0, 4, 2, 4, 5, 4, 2, 0],
        ];
        off = riffs[m % 4][i % 8];
      } else {
        const strongPool = complexity > 0.65 ? [0, 2, 4, 7, 9] : [0, 2, 4, 7];
        const weakPool = complexity > 0.65 ? [-3, -2, -1, 1, 2, 3, 4, 5, 6] : [-2, -1, 1, 2, 3, 4, 5];
        const pool = strong ? strongPool : weakPool;
        const maxLeap = complexity > 0.6 ? 5 : 3;
        const cands = pool.filter((x) => Math.abs(x - prev) <= maxLeap);
        off = pick(cands.length ? cands : pool, rng);
      }
      if (i === rows.length - 1 && strong && cfg.leadKind !== 'riff') off = 0;
      offsets.push(off);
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
export function bassEvents(cfg, complexity, rpb, rhythm) {
  const beats = rpb / 4;
  const out = [];
  const addPos = (posBeats, offset) => {
    const row = withSwingRow(Math.round(posBeats * 4), rhythm, rpb);
    if (row !== null) out.push({ row, offset });
  };
  if (cfg.name === 'nintendo') {
    if (complexity < 0.45) {
      const offs = [0, 0, 4, 0];
      for (let b = 0; b < beats; b++) addPos(b, offs[b % 4]);
    } else {
      const offs = [0, 0, 4, 0, 0, 7, 4, 0];
      for (let e = 0; e < 2 * beats; e++) addPos(e * 0.5, offs[e % 8]);
    }
  } else if (cfg.name === 'reggae') {
    const pat = [[0, 0], [1.5, 0], [2, 4], [3, 2]];
    for (const [pos, off] of pat) if (pos < beats) addPos(pos, off);
    if (complexity > 0.65 && beats > 2) addPos(1.75, 2);
  } else if (cfg.name === 'rock50') {
    const offs = [0, 2, 4, 5, 0, 2, 4, 5];
    for (let e = 0; e < 2 * beats; e++) addPos(e * 0.5, offs[e % 8]);
  } else if (cfg.name === 'baroque') {
    if (complexity > 0.65) {
      const offs = [0, 4, 2, 4, 0, 4, 7, 4];
      for (let e = 0; e < 2 * beats; e++) addPos(e * 0.5, offs[e % 8]);
    } else {
      const offs = [0, 4, 0, 2];
      for (let b = 0; b < beats; b++) addPos(b, offs[b % 4]);
    }
  } else {
    const offs = [0, 4, 2, 4];
    for (let e = 0; e < 2 * beats; e++) addPos(e * 0.5, offs[e % 4]);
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
export function harmonyEvents(cfg, complexity, rpb, rhythm) {
  const out = [];
  if (cfg.harmony === 'arpeggio') {
    const rows = evenRange(rpb);
    const offs = [0, 2, 4, 2, 4, 7, 4, 2];
    rows.forEach((row, i) => out.push({ row, offset: offs[i % offs.length] }));
  } else {
    const beats = rpb / 4;
    const offs = [0, 2, 4, 2];
    for (let b = 0; b < beats; b++) {
      out.push({ row: b * 4, offset: offs[b % 4] });
      if (complexity > 0.65 && b % 2 === 1) out.push({ row: b * 4 + 2, offset: 2 });
    }
  }
  const map = new Map();
  for (const ev of out) {
    const row = withSwingRow(ev.row, rhythm, rpb);
    if (row !== null && !map.has(row)) map.set(row, ev.offset);
  }
  return [...map.entries()].map(([row, offset]) => ({ row, offset })).sort((a, b) => a.row - b.row);
}

export { BARS_PER_PATTERN };
