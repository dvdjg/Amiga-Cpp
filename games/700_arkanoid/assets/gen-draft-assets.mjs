// Genera los blobs cocinados BORRADOR de 700_arkanoid en out/assets/700_arkanoid/.
// R0: solo valida formato/geometría del manifiesto (asset-manifests.mjs) y deja los ficheros
// listos para `gen-manifest.mjs`. El arte definitivo (fuente con licencia en assets/) y los
// mapas de los tres niveles se sustituyen en R1/R2; nada de out/ se versiona.
//
// Uso: node games/700_arkanoid/assets/gen-draft-assets.mjs

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '../../..');
const OUT = path.join(ROOT, 'out/assets/700_arkanoid');
fs.mkdirSync(OUT, { recursive: true });

const COLS = 18;
const ROWS = 10;
const TILE_STRIDE_WORDS = 80; // 16x16 px x 5 planos = 160 B por tile
const TILE_COUNT = 11; // 0 vacío, 1..4 colores, 5 power-up, 6/7 fuerte, 8/9/10 oro

function writeBe16(name, words) {
  const buf = Buffer.alloc(words.length * 2);
  for (let i = 0; i < words.length; i++) buf.writeUInt16BE(words[i] & 0xffff, i * 2);
  fs.writeFileSync(path.join(OUT, name), buf);
}

// --- Paleta: 32 colores OCS (12 bits, 0x0RGB), sin negro plano como fondo ---
const palette = [
  0x012, 0x124, 0x236, 0x348, 0x46a, 0x58c, 0x8ae, 0xacf,
  0x224, 0x46e, 0x6af, 0x9cf, 0x40a, 0x60c, 0x90f, 0xc4f,
  0x620, 0x840, 0xb60, 0xfa0, 0xfc4, 0xffa, 0xaaa, 0xfff,
  0x332, 0x544, 0x865, 0xba7, 0x08e, 0x0cf, 0x0ff, 0x4ff,
];
writeBe16('arkanoid.pal', palette);

// --- Banco de tiles 16x16 x 5 planos: 11 tiles con patrón determinista ---
const bank = new Uint16Array(TILE_COUNT * TILE_STRIDE_WORDS);
for (let t = 0; t < TILE_COUNT; t++) {
  for (let line = 0; line < 16; line++) {
    for (let p = 0; p < 5; p++) {
      const word = (t * 0x1111 + line * 0x0101 + p * 0x0033) & 0xffff;
      bank[t * TILE_STRIDE_WORDS + line * 5 + p] = t === 0 ? 0 : word;
    }
  }
}
writeBe16('bricks.bank.dat', bank);

// --- Mapas de los tres niveles (18x10 celdas, ids big-endian) ---
function emptyMap() {
  return Array.from({ length: ROWS }, () => Array(COLS).fill(0));
}
function level1() {
  const m = emptyMap();
  for (let c = 0; c < COLS; c++) {
    m[0][c] = 1;
    m[1][c] = 2;
    m[2][c] = c === 8 ? 5 : 3;
    m[3][c] = 4;
    m[4][c] = 1;
  }
  return m;
}
function level2() {
  const m = emptyMap();
  for (let r = 0; r <= 6; r++) {
    for (let c = 0; c < COLS; c++) {
      if (c === 1 || c === 16) {
        if (r <= 5) m[r][c] = 6;
      } else if (r <= 4 && c >= 3 && c <= 14) {
        if (r >= 2 && r <= 3 && c >= 6 && c <= 11) m[r][c] = 0;
        else m[r][c] = (r + c) % 2 === 0 ? 2 : 3;
      }
      if (r === 0 && (c === 2 || c === 15)) m[r][c] = 6;
      if (r === 3 && c === 8) m[r][c] = 5;
    }
  }
  return m;
}
function level3() {
  const m = emptyMap();
  const half = [1, 3, 5, 7, 8, 7, 5, 3, 1];
  for (let r = 0; r < 9; r++) {
    for (let c = 0; c < COLS; c++) {
      if (Math.abs(c - 8.5) > half[r]) continue;
      let tile;
      if (r < 2) tile = 1;
      else if (r < 4) tile = 2;
      else if (r === 4) tile = c >= 6 && c <= 11 ? 8 : 3;
      else if (r < 7) tile = 4;
      else tile = 6;
      if (r === 2 && c === 8) tile = 5;
      m[r][c] = tile;
    }
  }
  return m;
}
function writeMap(name, map) {
  const words = [];
  for (let r = 0; r < ROWS; r++) {
    if (map[r].length !== COLS) throw new Error(`${name}: fila ${r} con ${map[r].length} columnas`);
    for (let c = 0; c < COLS; c++) words.push(map[r][c]);
  }
  writeBe16(name, words);
}
writeMap('bricks_l1.map.dat', level1());
writeMap('bricks_l2.map.dat', level2());
writeMap('bricks_l3.map.dat', level3());

// --- Logo de título: bitmap 320x64 x 5 planos interleaved (borrador) ---
const logo = Buffer.alloc((320 / 8) * 64 * 5);
for (let i = 0; i < logo.length; i++) logo[i] = (i * 37 + (i >> 5) * 11) & 0xff;
fs.writeFileSync(path.join(OUT, 'title_logo.bpl'), logo);

// --- Hojas de sprites: 5 planos interleaved_pair (imagen+guarda+máscara+guarda) ---
function writeBob(name, width, height, frames, drawPair = true) {
  const baseWords = Math.ceil(width / 16);
  const rowBytes = drawPair ? baseWords * 4 : (baseWords + 1) * 2;
  const stride = rowBytes * height * 5;
  const buf = Buffer.alloc(stride * frames);
  for (let i = 0; i < buf.length; i++) buf[i] = (i * 29 + 7) & 0xff;
  fs.writeFileSync(path.join(OUT, name), buf);
  return stride;
}
writeBob('paddle.bob', 32, 8, 1);
writeBob('paddle_wide.bob', 48, 8, 1);
writeBob('ball.bob', 32, 16, 2);
writeBob('powerup.bob', 32, 16, 2);

// --- SFX PCM8 con signo, múltiplo de 4 B, pico <= 63 (voices=2) ---
function synth(len, peak, fn) {
  if (len <= 0 || len % 4 !== 0) throw new Error(`longitud inválida ${len}`);
  const out = new Uint8Array(len);
  for (let i = 0; i < len; i++) {
    const v = Math.max(-1, Math.min(1, fn(i, len)));
    let s = Math.round(v * peak);
    if (s > peak) s = peak;
    if (s < -peak) s = -peak;
    out[i] = s & 0xff;
  }
  return out;
}
function writeRaw(name, data) {
  fs.writeFileSync(path.join(OUT, name), Buffer.from(data));
}
writeRaw('bounce.raw', synth(800, 40, (i, n) => {
  const t = i / n;
  return Math.sin((2 * Math.PI * 420 * i) / 8000) * Math.pow(1 - t, 2.0);
}));
writeRaw('brick.raw', synth(1000, 56, (i, n) => {
  const t = i / n;
  let seed = (i * 1103515245 + 12345) & 0x7fffffff;
  const noise = ((seed >> 16) & 0xff) / 128 - 1;
  const tone = Math.sin((2 * Math.PI * (240 - 120 * t) * i) / 8000);
  return (noise * 0.55 + tone * 0.45) * Math.pow(1 - t, 2.3);
}));
writeRaw('powerup.raw', synth(1200, 48, (i, n) => {
  const t = i / n;
  const f = 330 + 330 * Math.floor(t * 4) / 4;
  return Math.sin((2 * Math.PI * f * i) / 8000) * Math.sin(Math.PI * t) * 0.9;
}));
writeRaw('gameover.raw', synth(1600, 60, (i, n) => {
  const t = i / n;
  const f = 330 - 220 * t;
  const sq = Math.sin((2 * Math.PI * f * i) / 8000) >= 0 ? 1 : -1;
  return sq * Math.pow(1 - t, 1.2) * 0.85;
}));

console.log(`[700_arkanoid] blobs borrador generados en ${path.relative(ROOT, OUT)}`);
