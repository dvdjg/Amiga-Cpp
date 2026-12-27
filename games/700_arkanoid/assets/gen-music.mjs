#!/usr/bin/env node
// Genera la música propia de 700_arkanoid: out/assets/700_arkanoid/theme.mod
// ProTracker M.K. de 2 patrones (Am-F-C-G x2), 4 canales: ch1 bajo (AUD1),
// ch2 melodía (AUD2), ch3 percusión (AUD3); ch0 vacío (el mixer de SFX usa AUD0
// en AudioMode::Game con máscara 0x0E).
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const OUT = path.join(ROOT, 'out/assets/700_arkanoid/theme.mod');
const OUT_SCORE = path.join(ROOT, 'out/assets/700_arkanoid/theme.score.json');
const SAMPLES = 31;
const ROWS = 64;
const CHANNELS = 4;
const PATTERNS = 2;

function i8(v) {
  const x = Math.max(-127, Math.min(127, Math.round(v)));
  return x < 0 ? x + 256 : x;
}

function triangleWave(len, amp) {
  const out = [];
  for (let i = 0; i < len; i++) {
    const t = i / len;
    const v = t < 0.5 ? 4 * t - 1 : 3 - 4 * t;
    out.push(i8(v * amp));
  }
  return out;
}

function pulseWave(len, duty, amp) {
  const out = [];
  for (let i = 0; i < len; i++) {
    out.push(i8((i < Math.floor(len * duty) ? 1 : -1) * amp));
  }
  return out;
}

// La rutina Protracker de PtPlayer solo tiene la tabla de 36 notas C-1..B-3
// (periodos 856..113): los valores menores se recortan a B-3. La melodía y el
// pluck usan ciclos de 32 bytes (un cuarto de los 128 del bajo), de modo que
// se codifican dos octavas por debajo y suenan a la altura original.
const LEAD_SEMITONE_SHIFT = -24;

function pluck(length, duty, amp) {
  const out = [];
  const cycleLen = 32;
  for (let i = 0; i < length; i++) {
    const phase = (i % cycleLen) / cycleLen;
    const raw = (phase < duty ? 1 : -1) * amp;
    // Caída exponencial en índices de muestra: a la frecuencia de reproducción real
    // (~10-21 kHz para las notas de la melodía) queda como un punteado corto de ~100-150 ms.
    const decay = Math.exp(-i / 1300);
    out.push(i8(raw * decay));
  }
  return out;
}

function kick(n) {
  const out = [];
  let phase = 0;
  for (let i = 0; i < n; i++) {
    const t = i / 8000;
    const f = 45 + 110 * Math.exp(-t * 22);
    phase += f / 8000;
    const env = Math.exp(-t * 16);
    out.push(i8(Math.sin(2 * Math.PI * phase) * env * 100));
  }
  return out;
}

function noiseBurst(n, rate, amp, toneHz = 0) {
  const out = [];
  let seed = 0x1234567;
  for (let i = 0; i < n; i++) {
    seed = (seed * 1103515245 + 12345) & 0x7fffffff;
    const noise = ((seed >> 8) & 0xff) / 128 - 1;
    const t = i / 8000;
    const env = Math.exp(-t * rate);
    const tone = toneHz ? Math.sin(2 * Math.PI * toneHz * t) * 0.35 : 0;
    out.push(i8((noise + tone) * env * amp));
  }
  return out;
}

// Números de instrumento 1..6 (los samples 7..31 van vacíos).
const samples = [
  { name: 'bass', data: triangleWave(128, 78), vol: 44, loop: 128 }, // #1
  { name: 'lead', data: pulseWave(32, 0.5, 46), vol: 40, loop: 32 }, // #2: ciclo de 32 B
  { name: 'pluck', data: pluck(4096, 0.5, 56), vol: 55, loop: 0 }, // #3
  { name: 'kick', data: kick(1600), vol: 48, loop: 0 }, // #4
  { name: 'snare', data: noiseBurst(1000, 28, 68, 190), vol: 36, loop: 0 }, // #5
  { name: 'hat', data: noiseBurst(300, 85, 40), vol: 18, loop: 0 }, // #6
];
while (samples.length < SAMPLES) samples.push({ name: '', data: [], vol: 0, loop: 0 });

// Tabla estándar de periodos ProTracker (C-1..B-5).
const PERIOD_TABLE = [
  856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
  428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
  214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113,
  107, 101, 95, 90, 85, 80, 76, 71, 67, 64, 60, 57,
  53, 50, 48, 45, 42, 40, 38, 36, 34, 32, 30, 28,
];
const SEMITONE = { C: 0, 'C#': 1, D: 2, 'D#': 3, E: 4, F: 5, 'F#': 6, G: 7, 'G#': 8, A: 9, 'A#': 10, B: 11 };
function notePeriod(name, semitoneShift = 0) {
  const m = /^([A-G]#?)(\d)$/.exec(name);
  if (!m) throw new Error(`nota inválida: ${name}`);
  const idx = (Number(m[2]) - 1) * 12 + SEMITONE[m[1]] + semitoneShift;
  if (idx < 0 || idx >= PERIOD_TABLE.length) throw new Error(`nota fuera de rango: ${name}`);
  return PERIOD_TABLE[idx];
}

// Progresión de 8 compases Am-F-C-G | Am-F-C-G. La melodía usa notas de acorde
// en tiempos fuertes y grados de paso de La menor; alterna sample sostenido
// (lead, #2) con notas cortas con decaimiento (pluck, #3).
const SONG = [
  {
    chord: { root: 'A2', fifth: 'E3', third: 'C3' },
    lead: [
      [0, 2, 'E4'], [4, 2, 'A4'], [6, 3, 'C5'], [8, 2, 'G4'],
      [10, 3, 'E4'], [12, 2, 'C4'], [14, 3, 'E4'],
    ],
  },
  {
    chord: { root: 'F2', fifth: 'C3', third: 'A2' },
    lead: [
      [0, 2, 'F4'], [4, 2, 'A4'], [6, 3, 'C5'], [8, 2, 'A4'],
      [10, 3, 'G4'], [12, 2, 'F4'], [14, 3, 'A4'],
    ],
  },
  {
    chord: { root: 'C3', fifth: 'G3', third: 'E3' },
    lead: [
      [0, 2, 'G4'], [4, 2, 'E4'], [6, 3, 'G4'], [8, 2, 'C5'],
      [10, 3, 'A4'], [12, 2, 'G4'], [14, 3, 'E4'],
    ],
  },
  {
    chord: { root: 'G2', fifth: 'D3', third: 'B2' },
    lead: [
      [0, 2, 'D4'], [4, 2, 'G4'], [6, 3, 'B4'], [8, 2, 'A4'],
      [10, 3, 'G4'], [12, 2, 'D4'], [14, 3, 'A3'],
    ],
  },
  {
    chord: { root: 'A2', fifth: 'E3', third: 'C3' },
    lead: [
      [0, 2, 'A4'], [4, 2, 'C5'], [6, 3, 'E5'], [8, 2, 'D5'],
      [10, 3, 'C5'], [12, 2, 'A4'], [14, 3, 'C5'],
    ],
  },
  {
    chord: { root: 'F2', fifth: 'C3', third: 'A2' },
    lead: [
      [0, 2, 'F4'], [4, 2, 'A4'], [6, 3, 'C5'], [8, 2, 'D5'],
      [10, 3, 'C5'], [12, 2, 'A4'], [14, 3, 'G4'],
    ],
  },
  {
    chord: { root: 'C3', fifth: 'G3', third: 'E3' },
    lead: [
      [0, 2, 'G4'], [4, 2, 'E4'], [6, 3, 'C4'], [8, 2, 'E4'],
      [10, 3, 'G4'], [12, 2, 'C5'], [14, 3, 'B4'],
    ],
  },
  {
    chord: { root: 'G2', fifth: 'D3', third: 'B2' },
    lead: [
      [0, 2, 'D4'], [4, 2, 'G4'], [6, 3, 'B4'], [8, 2, 'A4'],
      [10, 3, 'G4'], [12, 2, 'D4'], [14, 3, 'A3'],
    ],
  },
];

function buildPattern(barStart) {
  const data = new Uint8Array(ROWS * CHANNELS * 4);
  const put = (row, ch, bytes) => {
    const o = (row * CHANNELS + ch) * 4;
    for (let i = 0; i < 4; i++) data[o + i] = bytes[i];
  };
  for (let b = 0; b < 4; b++) {
    const bar = SONG[barStart + b];
    const base = b * 16;
    const root = notePeriod(bar.chord.root);
    const fifth = notePeriod(bar.chord.fifth);
    const third = notePeriod(bar.chord.third);
    const bass = [
      [0, root], [4, root], [6, fifth], [8, root],
      [12, root], [14, b === 3 ? third : fifth],
    ];
    for (const [r, per] of bass) put(base + r, 1, cell(1, per));
    for (const [r, smp, name] of bar.lead) {
      put(base + r, 2, cell(smp, notePeriod(name, LEAD_SEMITONE_SHIFT)));
    }
    const drums = [[0, 4], [4, 5], [8, 4], [12, 5]];
    const hats = [[0, 6], [2, 6], [4, 6], [6, 6], [8, 6], [10, 6], [12, 6], [14, 6]];
    for (const [r, smp] of hats) put(base + r, 3, cell(smp, 428));
    for (const [r, smp] of drums) put(base + r, 3, cell(smp, 428));
    if (b === 3) {
      // Fill de fin de patrón: redoble de caja que prepara el siguiente compás.
      put(base + 15, 3, cell(5, 428));
    }
  }
  return data;
}

function cell(sample, period) {
  if (!sample || !period) return [0, 0, 0, 0];
  return [
    ((sample & 0xf0) | ((period >> 8) & 0x0f)) & 0xff,
    period & 0xff,
    ((sample & 0x0f) << 4) & 0xff,
    0,
  ];
}

const patterns = [buildPattern(0), buildPattern(4)];
const orders = [0, 1];

const header = Buffer.alloc(1084, 0);
header.write('Arkanoid 700 - own theme', 0, 20, 'ascii');
let o = 20;
samples.forEach((s, i) => {
  const lenWords = Math.floor(s.data.length / 2);
  header.write(s.name.slice(0, 22), o, 22, 'ascii');
  o += 22;
  header.writeUInt16BE(lenWords, o); o += 2;
  header.writeInt8(0, o); o += 1; // finetune
  header.writeUInt8(s.vol, o); o += 1;
  header.writeUInt16BE(0, o); o += 2; // loop start (words)
  header.writeUInt16BE(s.loop > 0 ? Math.floor(s.loop / 2) : 1, o); o += 2;
});
header.writeUInt8(orders.length, 950);
header.writeUInt8(0, 951); // restart -> loop
for (let i = 0; i < 128; i++) header.writeUInt8(i < orders.length ? orders[i] : 0, 952 + i);
header.write('M.K.', 1080, 4, 'ascii');

const parts = [header];
for (const p of patterns) parts.push(Buffer.from(p));
for (const s of samples) {
  const len = Math.floor(s.data.length / 2) * 2;
  const buf = Buffer.alloc(len, 0);
  for (let i = 0; i < len; i++) buf[i] = s.data[i];
  parts.push(buf);
}
const mod = Buffer.concat(parts);
fs.mkdirSync(path.dirname(OUT), { recursive: true });
fs.writeFileSync(OUT, mod);

// Partitura esperada para `tools/audio/analyze-waveform.py --score`: filas a 120 ms
// (tempo 125, speed 6) y frecuencia real de cada nota según su periodo y su ciclo de muestra.
const CLOCK_PAL = 3546895;
const BASS_LOOP_BYTES = 128;
const LEAD_LOOP_BYTES = 32;
function scoreNote(row, sample, name, period, loopBytes, kind) {
  return {
    row,
    note: name,
    sample,
    kind,
    period,
    freqHz: Number((CLOCK_PAL / period / loopBytes).toFixed(2)),
  };
}
const bassEv = [];
const leadEv = [];
const drumEv = [];
for (let b = 0; b < SONG.length; b++) {
  const bar = SONG[b];
  const base = b * 16;
  const rootName = bar.chord.root;
  const fifthName = bar.chord.fifth;
  const thirdName = bar.chord.third;
  const root = notePeriod(rootName);
  const fifth = notePeriod(fifthName);
  const third = notePeriod(thirdName);
  const bass = [[0, rootName, root], [4, rootName, root], [6, fifthName, fifth], [8, rootName, root],
    [12, rootName, root], [14, b === 3 ? thirdName : fifthName, b === 3 ? third : fifth]];
  for (const [r, name, per] of bass) bassEv.push(scoreNote(base + r, 1, name, per, BASS_LOOP_BYTES, 'bass'));
  for (const [r, smp, name] of bar.lead) {
    const per = notePeriod(name, LEAD_SEMITONE_SHIFT);
    leadEv.push(scoreNote(base + r, smp, name, per, LEAD_LOOP_BYTES, smp === 3 ? 'pluck' : 'lead'));
  }
  for (const [r, smp] of [[0, 4], [4, 5], [8, 4], [12, 5]]) drumEv.push({ row: base + r, sample: smp });
  if (b === 3) drumEv.push({ row: base + 15, sample: 5 });
}
function withDurations(events, totalRows) {
  events.sort((a, c) => a.row - c.row);
  return events.map((e, i) => {
    const next = i + 1 < events.length ? events[i + 1].row : events[0].row + totalRows;
    return { ...e, durationRows: next - e.row };
  });
}
const totalRows = SONG.length * 16;
drumEv.sort((a, c) => a.row - c.row);
const score = {
  module: 'theme.mod',
  clockHz: CLOCK_PAL,
  bpm: 125,
  speed: 6,
  rowMs: 120,
  rowsPerPattern: ROWS,
  patterns: PATTERNS,
  totalRows,
  loopDurationMs: totalRows * 120,
  note: 'Melodía y pluck se codifican 2 octavas por debajo con ciclo de 32 B; la partitura da la frecuencia sonante.',
  tracks: {
    bass: withDurations(bassEv, totalRows),
    lead: withDurations(leadEv, totalRows),
    drums: drumEv,
  },
};
fs.writeFileSync(OUT_SCORE, JSON.stringify(score, null, 2) + '\n');
console.log(`[700_arkanoid] partitura esperada en ${path.relative(ROOT, OUT_SCORE)}`);
console.log(`[700_arkanoid] música propia generada en ${path.relative(ROOT, OUT)} (${mod.length} B, ${orders.length} patrones)`);
