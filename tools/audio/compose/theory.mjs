export const CLOCK_PAL = 3546895;
export const PERIOD_TABLE = [
  856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
  428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
  214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113,
];
export const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const NOTE_PC = {
  C: 0, 'C#': 1, Db: 1, D: 2, 'D#': 3, Eb: 3, E: 4, F: 5,
  'F#': 6, Gb: 6, G: 7, 'G#': 8, Ab: 8, A: 9, 'A#': 10, Bb: 10, B: 11,
};
export const MAJOR = [0, 2, 4, 5, 7, 9, 11];
export const NATURAL_MINOR = [0, 2, 3, 5, 7, 8, 10];
export const HARMONIC_MINOR = [0, 2, 3, 5, 7, 8, 11];

export const mod = (v, n) => ((v % n) + n) % n;
export const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));

export function mulberry32(seed) {
  let a = seed | 0;
  return () => {
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

export function parseKey(text) {
  const m = /^([A-Ga-g])([#b]?)(.*)$/.exec(String(text).trim());
  if (!m) throw new Error(`tonalidad inválida: ${text}`);
  const name = m[1].toUpperCase() + m[2];
  if (!(name in NOTE_PC)) throw new Error(`nota inválida: ${text}`);
  const tail = m[3].toLowerCase();
  let mode = 'major';
  if (tail === 'm' || tail === 'min' || tail === 'minor' || tail === 'menor') mode = 'minor';
  else if (!['', 'maj', 'major', 'mayor'].includes(tail)) throw new Error(`modo inválido en ${text}`);
  return { pc: NOTE_PC[name], mode, label: `${name}${mode === 'minor' ? 'm' : ''}` };
}

export function scaleIntervals(styleName, mode) {
  if (mode === 'major') return MAJOR;
  if (styleName === 'baroque' || styleName === 'classical') return HARMONIC_MINOR;
  return NATURAL_MINOR;
}

export function chordTones(intervals) {
  // Tríada diatónica en grados de la escala: 0,2,4 en escalas de 7 notas;
  // en pentatónica (5 notas) el quinto grado es el índice 3.
  return intervals.length === 5 ? [0, 2, 3] : [0, 2, 4];
}

export function degToMidi(tonicMidi, intervals, degree) {
  const n = intervals.length;
  return tonicMidi + intervals[mod(degree, n)] + 12 * Math.floor(degree / n);
}

export function fitMidi(midi, lo, hi) {
  while (midi < lo) midi += 12;
  while (midi > hi) midi -= 12;
  return midi < lo || midi > hi ? null : midi;
}

export function midiName(midi) {
  return `${NOTE_NAMES[mod(midi, 12)]}${Math.floor(midi / 12) - 1}`;
}

export function encodeMidi(midi, loopBytes) {
  const k = Math.round(Math.log2(128 / loopBytes));
  const idx = midi - 24 - 12 * k;
  if (idx < 0 || idx > 35) return null;
  return PERIOD_TABLE[idx];
}

export function noteFreq(period, loopBytes) {
  return CLOCK_PAL / (period * loopBytes);
}

export function cell(sample, period, effect = 0, arg = 0) {
  return [
    ((sample & 0xf0) | ((period >> 8) & 0x0f)) & 0xff,
    period & 0xff,
    (((sample & 0x0f) << 4) | (effect & 0x0f)) & 0xff,
    arg & 0xff,
  ];
}

export function evenRange(rpb) {
  const out = [];
  for (let x = 0; x < rpb; x += 2) out.push(x);
  return out;
}

export function quarterRange(rpb) {
  const out = [];
  for (let x = 0; x < rpb; x += 4) out.push(x);
  return out;
}

export function applySwing(rows, rhythm) {
  if (rhythm !== 'swing' && rhythm !== 'shuffle') return rows;
  return rows.map((r) => (r % 4 === 2 ? r + 1 : r));
}

export function uniqueRows(rows, rpb) {
  return [...new Set(rows.filter((r) => Number.isFinite(r) && r >= 0 && r < rpb))].sort((a, b) => a - b);
}
