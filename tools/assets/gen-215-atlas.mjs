#!/usr/bin/env node
// Genera el tilemap propio de la demo 215 (sin copiar blobs de otro juego).
// Salida big-endian: banco planar [tile][row][plane], ids 256x32 y paleta 32.

import fs from 'node:fs';
import path from 'node:path';

const root = path.resolve(path.dirname(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, '$1')), '../..');
const out = path.join(root, 'demos/techniques/amiga/playfield/215_asset_tilemap_scroll/assets');
fs.mkdirSync(out, { recursive: true });

const tiles = 32;
const cols = 256;
const rows = 32;
const stride = 48;
const bank = Buffer.alloc(tiles * stride * 2);
for (let t = 0; t < tiles; ++t) {
  for (let y = 0; y < 16; ++y) {
    for (let p = 0; p < 3; ++p) {
      let word = 0;
      for (let x = 0; x < 16; ++x) {
        const on = ((x + y + t * 3 + p) & 3) === 0;
        if (on) word |= 0x8000 >> x;
      }
      const base = t * stride + y * 3 + p;
      bank.writeUInt16BE(word, base * 2);
    }
  }
}
const map = Buffer.alloc(cols * rows * 2);
for (let y = 0; y < rows; ++y) {
  for (let x = 0; x < cols; ++x) {
    map.writeUInt16BE((x + y * 7) % tiles, (y * cols + x) * 2);
  }
}
const palette = Buffer.alloc(32 * 2);
for (let i = 0; i < 32; ++i) {
  const v = ((i & 7) << 8) | (((i >> 3) & 7) << 4) | ((i * 5) & 15);
  palette.writeUInt16BE(v, i * 2);
}
fs.writeFileSync(path.join(out, 'atlas_bank.dat'), bank);
fs.writeFileSync(path.join(out, 'atlas_tiles.dat'), map);
fs.writeFileSync(path.join(out, 'atlas_palette.dat'), palette);
console.log('[215-atlas] generado');
