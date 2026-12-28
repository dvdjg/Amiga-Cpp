// Generador determinista del fondo de 702_scroll_stage: bitmap 640x256x3 interleaved.
// Paleta de 8 colores (0..7) en el juego; aqui solo indices. Uso: node games/702_scroll_stage/assets/gen-assets.mjs

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '../../..');
const OUT = path.join(ROOT, 'out/assets/702_scroll_stage');
fs.mkdirSync(OUT, { recursive: true });

const W = 640, H = 256, PLANES = 3;
const px = new Uint8Array(W * H);
const put = (x, y, c) => { if (x >= 0 && y >= 0 && x < W && y < H) px[y * W + x] = c & 7; };

let seed = 0x7025c0e;
const rnd = () => { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed; };

// Cielo con bandas dithering (0/2/4) y estrellas.
for (let y = 0; y < 160; y++) {
  for (let x = 0; x < W; x++) {
    let c = 0;
    const d = ((x * 37 + y * 91) ^ (x * 13 + y * 7)) & 15;
    if (y < 40) c = (d < 2) ? 2 : 0;
    else if (y < 90) c = (d < 4) ? 2 : 0;
    else if (y < 130) c = (d < 5) ? 4 : ((d < 9) ? 2 : 0);
    else c = (d < 8) ? 4 : 2;
    px[y * W + x] = c;
  }
}
for (let i = 0; i < 260; i++) {
  const x = rnd() % W, y = rnd() % 150;
  const c = [1, 1, 5, 6, 4][rnd() % 5];
  put(x, y, c);
  if (rnd() % 9 === 0) { put(x + 1, y, 1); put(x, y + 1, 5); }
}
// Planeta con anillo a la izquierda.
for (let y = -34; y <= 34; y++) {
  for (let x = -34; x <= 34; x++) {
    const dx = x, dy = y;
    const d2 = dx * dx + dy * dy;
    if (d2 <= 30 * 30) {
      let c = 1;
      if (dx + dy > 12) c = 2;
      if ((dy + 40) % 10 < 2) c = 5;
      if (dx < -16) c = 4;
      put(110 + x, 78 + y, c);
    }
  }
}
for (let a = 0; a < 360; a += 2) {
  const r = a * Math.PI / 180;
  for (let k = -10; k <= 10; k += 2) {
    const x = Math.round(110 + Math.cos(r) * (40 + k));
    const y = Math.round(78 + Math.sin(r) * (10 + (k >> 2)));
    put(x, y, k < 0 ? 4 : 6);
  }
}
// Sol neon con bandas en el horizonte.
for (let y = -30; y <= 30; y++) {
  for (let x = -30; x <= 30; x++) {
    const d2 = x * x + y * y;
    if (d2 > 900) continue;
    if (y > 4 && ((y + 30) % 7) < 2) continue;
    let c = 3;
    if (y < -12) c = 6;
    else if (y > 12) c = 4;
    put(470 + x, 150 + y, c);
  }
}
// Cordillera lejana y cercana.
function ridge(baseY, amp, step, col0, col1) {
  for (let x = 0; x < W; x++) {
    const h = Math.round(baseY - amp * (Math.sin(x * 0.021) * 0.6 + Math.sin(x * 0.047 + 1.3) * 0.4));
    for (let y = h; y < 214; y++) put(x, y, (x + y) & 3 ? col0 : col1);
  }
}
ridge(158, 26, 0, 2, 7);
ridge(182, 20, 0, 4, 2);
// Suelo/parrilla neon en perspectiva.
for (let y = 214; y < H; y++) {
  for (let x = 0; x < W; x++) {
    let c = 0;
    const d = y - 214;
    if (((x + d * 2) % (14 + (d >> 2))) === 0) c = 5;
    if (((y - 214) % 8) === 0 && (((x >> 3) + y) & 1) === 0) c = 2;
    if (y === 214) c = 5;
    if (y === 215) c = 1;
    if (c !== 0 || ((x + y) & 7) === 0) px[y * W + x] = c === 0 ? 2 : c;
  }
}
for (let x = 0; x < W; x += 32) {
  for (let y = 214; y < H; y++) {
    if (((x + (y - 214) * 3) % 64) === 0) put(x, y, 5);
  }
}

const rowBytes = W / 8;
const buf = Buffer.alloc(rowBytes * PLANES * H);
for (let y = 0; y < H; y++) {
  for (let p = 0; p < PLANES; p++) {
    const base = (y * PLANES + p) * rowBytes;
    for (let x = 0; x < W; x++) {
      if (((px[y * W + x] >> p) & 1) !== 0) buf[base + (x >> 3)] |= 0x80 >> (x & 7);
    }
  }
}
fs.writeFileSync(path.join(OUT, 'bg.bpl'), buf);
const manifest = {
  namespace: 'scroll_stage_assets',
  assets: [{
    name: 'bg',
    kind: 'bitmap',
    path: 'out/assets/702_scroll_stage/bg.bpl',
    width: W,
    height: H,
    planes: PLANES,
    layout: 'interleaved'
  }]
};
fs.writeFileSync(path.join(OUT, 'assets.manifest.json'), JSON.stringify(manifest, null, 2) + '\n');
console.log('[702_scroll_stage] bg.bpl generado');
