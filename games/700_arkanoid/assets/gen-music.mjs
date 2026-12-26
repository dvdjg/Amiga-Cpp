#!/usr/bin/env node
// Genera la música propia de 700_arkanoid: out/assets/700_arkanoid/theme.mod
// ProTracker M.K. de 2 patrones (Am-F-C-G), 4 canales: ch1 bajo (AUD1), ch2 melodía (AUD2),
// ch3 percusión (AUD3); ch0 vacío (el mixer de SFX usa AUD0 en AudioMode::Game con máscara 0x0E).
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const OUT = path.join(ROOT, 'out/assets/700_arkanoid/theme.mod');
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

function kick(n) {
  const out = [];
  let phase = 0;
  for (let i = 0; i < n; i++) {
    const t = i / 8000;
    const f = 45 + 110 * Math.exp(-t * 22);
    phase += f / 8000;
    const env = Math.exp(-t * 16);
    out.push(i8(Math.sin(2 * Math.PI * phase) * env * 112));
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

const samples = [
  { name: 'bass', data: triangleWave(128, 92), vol: 64, loop: 128 },
  { name: 'lead', data: pulseWave(128, 0.3, 62), vol: 52, loop: 128 },
  { name: 'pad', data: [], vol: 0, loop: 0 },
  { name: 'kick', data: kick(1600), vol: 64, loop: 0 },
  { name: 'snare', data: noiseBurst(1000, 28, 78, 190), vol: 54, loop: 0 },
  { name: 'hat', data: noiseBurst(300, 85, 48), vol: 32, loop: 0 },
];
while (samples.length < SAMPLES) samples.push({ name: '', data: [], vol: 0, loop: 0 });

// Periodos ProTracker (C-1..B-3, 36 notas; índice 0 = C-1).
const PERIODS = [
  856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
  428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
  214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113,
];
const P = {
  A2: PERIODS[21], F2: PERIODS[17], C3: PERIODS[20], G2: PERIODS[19],
  A3: PERIODS[33], B3: PERIODS[35], C4: 107, D4: 95, E4: 85, G4: 71, A4: 64,
  F3: PERIODS[29], G3: PERIODS[31], E3: PERIODS[28], D3: PERIODS[26],
};
const CHORD_ROOT = [P.A2, P.F2, P.C3, P.G2];
const MELODY_A = [
  [P.A3, P.C4, P.E4, P.D4, P.C4, P.A3, P.E4, P.C4], // Am
  [P.F3, P.A3, P.C4, P.D4, P.C4, P.A3, P.F3, P.A3], // F
  [P.G3, P.C4, P.E4, P.G4, P.E4, P.C4, P.D4, P.E4], // C
  [P.D4, P.B3, P.G3, P.D4, P.B3, P.A3, P.G3, P.B3], // G
];
const MELODY_B = [
  [P.E4, P.D4, P.C4, P.A3, P.C4, P.E4, P.A4, P.G4],
  [P.C4, P.A3, P.F3, P.A3, P.C4, P.D4, P.C4, P.A3],
  [P.E4, P.G4, P.E4, P.C4, P.D4, P.E4, P.G4, P.E4],
  [P.B3, P.D4, P.B3, P.G3, P.A3, P.B3, P.D4, P.G3],
];

function cell(sample, period) {
  if (!sample || !period) return [0, 0, 0, 0];
  return [
    ((sample & 0xf0) | ((period >> 8) & 0x0f)) & 0xff,
    period & 0xff,
    ((sample & 0x0f) << 4) & 0xff,
    0,
  ];
}

function buildPattern(rows, melody) {
  const data = new Uint8Array(ROWS * CHANNELS * 4);
  const put = (row, ch, bytes) => {
    const o = (row * CHANNELS + ch) * 4;
    for (let i = 0; i < 4; i++) data[o + i] = bytes[i];
  };
  for (let bar = 0; bar < 4; bar++) {
    const base = bar * 16;
    const root = CHORD_ROOT[bar];
    const fifth = Math.round(root * 2 / 3);
    const octave = root >> 1;
    const bassRows = [[0, root], [2, root], [4, fifth], [6, root], [8, root], [10, octave], [12, fifth], [14, root]];
    for (const [r, per] of bassRows) put(base + r, 1, cell(1, per));
    const notes = melody[bar];
    for (let i = 0; i < 8; i++) {
      put(base + i * 2, 2, cell(2, notes[i]));
    }
    const drums = [[0, 4], [2, 6], [4, 5], [6, 6], [8, 4], [10, 6], [12, 5], [14, 6]];
    for (const [r, smp] of drums) put(base + r, 3, cell(smp, 428));
  }
  return data;
}

const patterns = [buildPattern(ROWS, MELODY_A), buildPattern(ROWS, MELODY_B)];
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
  if (i === 30) { /* última cabecera */ }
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
console.log(`[700_arkanoid] música propia generada en ${path.relative(ROOT, OUT)} (${mod.length} B, ${orders.length} patrones)`);
