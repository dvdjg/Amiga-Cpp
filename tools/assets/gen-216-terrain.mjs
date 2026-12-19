#!/usr/bin/env node
// Genera el tilemap propio de la demo 216: terreno top-down de 3 planos y 8 colores,
// banco planar de 32 tiles (stride 48 palabras), ids 256x32 y paleta de referencia.

import fs from 'node:fs';
import path from 'node:path';

const root = path.resolve(path.dirname(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, '$1')), '../..');
const out = path.join(root, 'out/assets/playfield-216');
fs.mkdirSync(out, { recursive: true });

const kTiles = 32;
const kCols = 256;
const kRows = 32;
const kPeriodCols = 40;
const kPeriodRows = 13;
const kStride = 48;
const kPalette = [
  0x012, 0x352, 0x584, 0x7b5, 0x531, 0x963, 0x36b, 0xfe9,
  0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
  0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
  0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
];

const tiles = Array.from({ length: kTiles }, () => new Uint8Array(16 * 16));

function hash(x, y, seed) {
  let n = Math.imul(x + 0x9e37, 0x85ebca6b) ^ Math.imul(y + 0x7f4a, 0xc2b2ae35) ^ Math.imul(seed + 0x165667b1, 0x27d4eb2f);
  n = Math.imul(n ^ (n >>> 15), 0x2c1b3c6d);
  n = Math.imul(n ^ (n >>> 12), 0x297a2d39);
  return (n ^ (n >>> 15)) >>> 0;
}
function rnd(x, y, seed, n) { return hash(x, y, seed) % n; }
function put(t, x, y, c) {
  if (x >= 0 && x < 16 && y >= 0 && y < 16) tiles[t][y * 16 + x] = c;
}
function base(t, fn) {
  for (let y = 0; y < 16; ++y) for (let x = 0; x < 16; ++x) put(t, x, y, fn(x, y));
}
function grass(t, seed) {
  base(t, (x, y) => {
    const r = rnd(x, y, seed, 100);
    return r < 18 ? 1 : r < 82 ? 2 : 3;
  });
  for (let i = 0; i < 6; ++i) {
    const x = rnd(i, 1, seed + 5, 15), y = rnd(i, 2, seed + 9, 14);
    put(t, x, y, 1);
    put(t, x, y + 1, 3);
  }
}
function pathTile(t, seed, topEdge, bottomEdge) {
  base(t, (x, y) => {
    if (topEdge && y < 2 + rnd(x, 0, seed, 2)) return rnd(x, y, seed + 1, 2) ? 2 : 1;
    if (bottomEdge && y > 13 - rnd(x, 0, seed + 3, 2)) return rnd(x, y, seed + 2, 2) ? 2 : 1;
    const r = rnd(x, y, seed, 100);
    return r < 16 ? 4 : r > 93 ? 7 : 5;
  });
  for (let i = 0; i < 4; ++i) {
    const x = rnd(i, 4, seed + 11, 14) + 1, y = rnd(i, 6, seed + 17, 10) + 3;
    put(t, x, y, 7);
    put(t, x + 1, y, 4);
  }
}
function water(t, seed) {
  base(t, (x, y) => {
    const wy = y + rnd(x >> 2, y, seed, 3);
    if ((wy % 5) === 0 && ((x + seed) % 9) < 5) return 7;
    if ((wy % 5) === 3 && ((x + seed) % 11) < 3) return 0;
    return 6;
  });
}
function sand(t, seed) {
  base(t, (x, y) => {
    const r = rnd(x, y, seed, 100);
    return r < 12 ? 5 : r > 94 ? 3 : 7;
  });
}
function tree(t, seed) {
  grass(t, seed);
  for (let y = 9; y < 16; ++y) { put(t, 7, y, 4); put(t, 8, y, 5); }
  put(t, 6, 14, 4); put(t, 9, 14, 4); put(t, 6, 15, 4); put(t, 9, 15, 4);
  const cx = 8, cy = 6, rx = 6, ry = 5;
  for (let y = 0; y < 16; ++y) for (let x = 0; x < 16; ++x) {
    const dx = (x - cx) / rx, dy = (y - cy) / ry;
    const d = dx * dx + dy * dy;
    if (d > 1) continue;
    if (d > 0.76) put(t, x, y, 1);
    else if ((x - 6) * (x - 6) + (y - 5) * (y - 5) < 9) put(t, x, y, 3);
    else put(t, x, y, 2);
  }
  for (let i = 0; i < 3; ++i) put(t, 5 + rnd(i, 1, seed + 31, 7), 4 + rnd(i, 2, seed + 37, 6), 3);
  if ((seed & 1) === 0) { put(t, 10, 8, 7); put(t, 11, 9, 7); }
}
function bush(t, seed) {
  grass(t, seed);
  for (let y = 6; y < 14; ++y) for (let x = 2; x < 14; ++x) {
    const dx = (x - 8) / 5, dy = (y - 10) / 3.5;
    const d = dx * dx + dy * dy;
    if (d <= 1) put(t, x, y, d > 0.7 ? 1 : (x + y < 18 ? 3 : 2));
  }
  for (let i = 0; i < 3; ++i) put(t, 4 + rnd(i, 3, seed + 41, 8), 8 + rnd(i, 4, seed + 43, 5), 7);
}
function flowers(t, seed, petal) {
  grass(t, seed);
  for (let i = 0; i < 6; ++i) {
    const x = 2 + rnd(i, 5, seed + 51, 11), y = 2 + rnd(i, 6, seed + 53, 11);
    put(t, x, y, petal); put(t, x + 1, y, 5); put(t, x, y + 1, petal); put(t, x - 1, y, petal); put(t, x, y - 1, petal);
  }
}
function tallGrass(t, seed) {
  grass(t, seed);
  for (let i = 0; i < 9; ++i) {
    const x = 1 + rnd(i, 7, seed + 61, 13), y = 6 + rnd(i, 8, seed + 63, 8);
    put(t, x, y, 1); put(t, x, y - 1, 3); put(t, x, y - 2, 3);
  }
  for (let i = 0; i < 2; ++i) {
    const x = 3 + i * 7, y = 10 + i;
    put(t, x, y, 0); put(t, x, y - 1, 7); put(t, x - 1, y - 1, 7); put(t, x + 1, y - 1, 7);
  }
}
function wallBase(t) {
  for (let y = 0; y < 16; ++y) for (let x = 0; x < 16; ++x) {
    const mortar = (y % 5) === 0 || ((x + ((y / 5) | 0) * 4) % 8) === 0;
    put(t, x, y, mortar ? 4 : (y < 2 || x === 1 ? 7 : 5));
  }
}
function wall(t, mode) {
  wallBase(t);
  if (mode === 1) {
    for (let y = 3; y < 12; ++y) for (let x = 3; x < 13; ++x) {
      const frame = x === 3 || x === 12 || y === 3 || y === 11 || x === 7 || y === 7;
      put(t, x, y, frame ? 0 : (y < 7 && (x < 7 || x > 8)) ? 7 : 6);
    }
  } else if (mode === 2) {
    for (let y = 2; y < 16; ++y) for (let x = 4; x < 12; ++x) {
      const frame = x === 4 || x === 11 || y === 2;
      put(t, x, y, frame ? 0 : ((x + y) & 1) ? 4 : 5);
    }
    put(t, 10, 9, 7); put(t, 10, 10, 7);
  }
}
function roof(t, mode) {
  for (let y = 0; y < 16; ++y) for (let x = 0; x < 16; ++x) {
    const shingle = (y % 4) === 0 || ((x + ((y / 4) | 0) * 3) % 6) === 0;
    const edge = mode === 0 ? x < 2 : mode === 2 ? x > 13 : false;
    put(t, x, y, edge ? 0 : (y === 1 || y === 2) ? 7 : shingle ? 4 : 5);
  }
  for (let y = 14; y < 16; ++y) for (let x = 0; x < 16; ++x) put(t, x, y, 0);
}
function label(t, mode) {
  const rows = mode === 0 ? ['111111', '100001', '101101', '100001', '110011', '111111'] : [];
  for (let y = 0; y < rows.length; ++y) for (let x = 0; x < rows[y].length; ++x) put(t, 5 + x, 5 + y, rows[y][x] === '1' ? 7 : 0);
}

for (let i = 0; i < 4; ++i) grass(i, 10 + i);
pathTile(4, 20, false, false);
pathTile(5, 24, false, false);
pathTile(6, 28, true, false);
pathTile(7, 32, false, true);
for (let i = 0; i < 4; ++i) water(8 + i, 40 + i * 7);
for (let i = 0; i < 4; ++i) sand(12 + i, 60 + i * 5);
for (let i = 0; i < 4; ++i) tree(16 + i, 70 + i * 3);
wall(20, 0); wall(21, 1); wall(22, 0); wall(23, 2);
flowers(24, 90, 7); flowers(25, 94, 6); bush(26, 98); tallGrass(27, 102);
roof(28, 0); roof(29, 1); roof(30, 2); roof(31, 1);

const bank = Buffer.alloc(kTiles * kStride * 2);
for (let t = 0; t < kTiles; ++t) {
  for (let y = 0; y < 16; ++y) {
    for (let p = 0; p < 3; ++p) {
      let word = 0;
      for (let x = 0; x < 16; ++x) if ((tiles[t][y * 16 + x] >> p) & 1) word |= 0x8000 >> x;
      bank.writeUInt16BE(word, (t * kStride + y * 3 + p) * 2);
    }
  }
}

const world = new Array(kPeriodCols * kPeriodRows).fill(0);
function cell(x, y) { return (x >= 0 && x < kPeriodCols && y >= 0 && y < kPeriodRows) ? world[y * kPeriodCols + x] : -1; }
function setCell(x, y, t) { if (x >= 0 && x < kPeriodCols && y >= 0 && y < kPeriodRows) world[y * kPeriodCols + x] = t; }
for (let y = 0; y < kPeriodRows; ++y) for (let x = 0; x < kPeriodCols; ++x) setCell(x, y, rnd(x, y, 200, 4));

for (let y = 1; y <= 6; ++y) for (let x = 2; x <= 9; ++x) {
  if (y === 1 || y === 6 || x === 2 || x === 9) setCell(x, y, 12 + rnd(x, y, 210, 4));
}
for (let y = 2; y <= 5; ++y) for (let x = 3; x <= 8; ++x) {
  if ((x === 3 || x === 8) && (y === 2 || y === 5)) continue;
  setCell(x, y, 8 + rnd(x, y, 220, 4));
}
for (let x = 0; x < kPeriodCols; ++x) { setCell(x, 6, 6); setCell(x, 7, 7); }
for (let x = 13; x <= 17; ++x) { setCell(x, 6, 4 + rnd(x, 6, 230, 2)); setCell(x, 7, 4 + rnd(x, 7, 231, 2)); }

const house = [
  [14, 2, 28], [15, 2, 29], [16, 2, 30],
  [14, 3, 28], [15, 3, 29], [16, 3, 30],
  [14, 4, 20], [15, 4, 21], [16, 4, 22],
  [14, 5, 20], [15, 5, 23], [16, 5, 22],
];
for (const [x, y, t] of house) setCell(x, y, t);

const trees = [
  [22, 0], [23, 0], [26, 0], [27, 0], [22, 1], [23, 1], [26, 1], [27, 1],
  [21, 3], [28, 3], [22, 4], [26, 5], [11, 2], [10, 3],
  [21, 9], [22, 9], [24, 9], [25, 9], [27, 9], [28, 9],
  [21, 10], [23, 10], [25, 10], [27, 10], [22, 11], [24, 11], [26, 11], [28, 11],
  [35, 0], [36, 0], [34, 2], [37, 2], [35, 3], [36, 3], [34, 5], [37, 5],
];
for (const [x, y] of trees) setCell(x, y, 16 + rnd(x, y, 240, 4));

for (let y = 0; y < kPeriodRows; ++y) for (let x = 0; x < kPeriodCols; ++x) {
  const t = cell(x, y);
  if (t < 0 || t > 3) continue;
  const r = rnd(x, y, 250, 100);
  if (r < 6) setCell(x, y, 24);
  else if (r < 10) setCell(x, y, 25);
  else if (r < 13) setCell(x, y, 26);
  else if (r < 16) setCell(x, y, 27);
}

const map = Buffer.alloc(kCols * kRows * 2);
for (let y = 0; y < kRows; ++y) for (let x = 0; x < kCols; ++x) {
  const px = x % kPeriodCols, py = y % kPeriodRows;
  map.writeUInt16BE(world[py * kPeriodCols + px], (y * kCols + x) * 2);
}
const palette = Buffer.alloc(32 * 2);
for (let i = 0; i < 32; ++i) palette.writeUInt16BE(kPalette[i], i * 2);
fs.writeFileSync(path.join(out, 'terrain.bank'), bank);
fs.writeFileSync(path.join(out, 'terrain.ids'), map);
fs.writeFileSync(path.join(out, 'terrain.palette'), palette);
console.log('[216-terrain] generado en ' + out);
