#!/usr/bin/env node
// Genera el arte propio de la demo 228_parallax_stage (pipeline de assets en prebuild):
//   out/assets/228_parallax_stage/art.h
// Dos capas DPF 3+3 (64 tiles de 16x16 por capa: 16 glifos x 4 variantes), dos mapas de
// 64x16 celdas y la paleta de 16 colores DPF + 16 de sprites. Todo es determinista.
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../../../../..');
const OUT = path.join(ROOT, 'out/assets/228_parallax_stage/art.h');
const MAP_W = 64;
const MAP_H = 16;

// Paleta: 0..7 FG/PF1 (0 = transparente), 8..15 BG/PF2, 16..31 sprites (sin uso aqui).
const palette = [
  0x000, 0xfff, 0xfda, 0xf96, 0x4cf, 0x7ef, 0xd6f, 0x421,
  0x000, 0x012, 0x024, 0x268, 0x547, 0x264, 0xc96, 0x9ce,
  0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
  0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000,
];

const mod = (a, n) => ((a % n) + n) % n;

function bgPixel(glyph, variant, x, y) {
  const v = variant & 3;
  switch (glyph & 15) {
    case 0: return 1 + (v % 3); // cielo por bandas (1 navy, 2 azul, 3 horizonte)
    case 1: { // estrellas
      if ((x * 13 + y * 7 + v * 5) % 37 === 0 || (x * 5 + y * 11 + v * 3) % 29 === 0) return 7;
      return 2;
    }
    case 2: { // nubes
      const cx = 8 + ((v & 1) * 2 - 1);
      if (((x - cx) * (x - cx)) / 30 + ((y - 8) * (y - 8)) / 8 <= 1) return 3;
      return 2;
    }
    case 3: { // pico de montana lejana
      const cx = 7 + (v & 1);
      const half = y >= 4 ? (y - 3) * 0.8 : -1;
      if (y >= 4 && Math.abs(x - cx) <= half) return 4;
      return 3;
    }
    case 4: { // ladera de montana
      if (y >= 4) {
        const edge = 15 - Math.floor((y - 4) * 1.1) + (v & 1);
        if (x <= edge) return 4;
      }
      return 3;
    }
    case 5: { // colinas
      const top = 8 - Math.round(2.4 * Math.sin(((x + v * 4) * Math.PI) / 8));
      if (y >= top) return (x + y + v) % 7 === 0 ? 4 : 5;
      return 3;
    }
    case 6: { // bosque
      if (y >= 7) {
        if ((x + v * 3) % 4 <= 1) return (y + x + v) % 5 === 0 ? 4 : 5;
        if (y >= 11) return 5;
      }
      return 3;
    }
    case 7: { // agua
      if ((y + v * 2 + (x >> 2)) % 4 === 0) return 4;
      if ((x + y * 2 + v) % 11 === 0) return 2;
      return 3;
    }
    case 8: { // arena / tierra
      if (y < 3) return 5;
      if ((x * 7 + y * 13 + v) % 23 === 0) return 4;
      return 6;
    }
    case 9: { // sol
      const dx = x - 8, dy = y - 8;
      if (dx * dx + dy * dy <= 10 + v * 3) return 7;
      if (dx * dx + dy * dy <= 26 + v * 4 && (x + y + v) % 2 === 0) return 4;
      return 3;
    }
    case 10: // aves lejanas
      if (y === 6 && (x === 4 || x === 12)) return 1;
      if (y === 7 && (x === 5 || x === 11)) return 1;
      return 3;
    default: return 3;
  }
}

function fgPixel(glyph, variant, x, y) {
  const v = variant & 3;
  switch (glyph & 15) {
    case 0: return 0; // transparente
    case 1: { // isla flotante
      const dx = x - 8, dy = y - 10;
      if (dx * dx / 34 + dy * dy / 7 <= 1) return y <= 9 ? 4 : 7;
      if (y === 9 && (x === 5 || x === 11)) return 2;
      return 0;
    }
    case 2: { // cristal
      const cx = 8 + ((v & 1) ? 1 : -1);
      const half = 5 - Math.floor(Math.abs(y - 9) / 2);
      if (y >= 3 && half >= 0 && Math.abs(x - cx) <= half) {
        if (x === cx) return 1;
        if (x < cx) return 5;
        return 4;
      }
      return 0;
    }
    case 3: { // ave
      const o = v & 1;
      if (y === 5 && (x === 5 + o || x === 11 + o)) return 1;
      if (y === 6 && (x === 4 + o || x === 6 + o || x === 10 + o || x === 12 + o)) return 1;
      return 0;
    }
    case 4: { // nube/rocalla en primer plano
      const dx = x - 8, dy = y - 7;
      if (dx * dx / 36 + dy * dy / 8 <= 1) return y <= 6 ? 5 : 6;
      return 0;
    }
    case 5: { // fuste de columna
      const x0 = 4 + (v & 1), x1 = 11 + (v & 1);
      if (x >= x0 && x <= x1 && y >= (v & 2 ? 0 : 0)) return (x % 4 === 0) ? 3 : 7;
      return 0;
    }
    case 6: { // capitel/base ancho
      if (y < 4) return (x >= 2 && x <= 13) ? (y < 2 ? 2 : 3) : 0;
      return (x >= 4 && x <= 11) ? 7 : 0;
    }
    case 7: { // planta / silueta
      const half = 1 + Math.floor((y - 8) / 2);
      if (y >= 8 && Math.abs(x - 8) <= half) return (x + y + v) % 3 === 0 ? 5 : 4;
      return 0;
    }
    case 8: { // antorcha
      if (x >= 7 && x <= 8 && y >= 6) return 7;
      if (y >= 1 && y <= 6 && Math.abs(x - 7.5) <= (y <= 3 ? 2 : 1)) return y <= 3 ? 2 : 3;
      return 0;
    }
    default: return 0;
  }
}

function tileWords(pixelFn) {
  const tiles = [];
  for (let id = 0; id < 64; id++) {
    const glyph = id & 15;
    const variant = (id >> 4) & 3;
    const rows = [];
    for (let y = 0; y < 16; y++) {
      const planes = [0, 0, 0];
      for (let x = 0; x < 16; x++) {
        const val = pixelFn(glyph, variant, x, y) & 7;
        for (let p = 0; p < 3; p++) {
          if ((val >> p) & 1) planes[p] |= 0x8000 >> x;
        }
      }
      rows.push(planes);
    }
    tiles.push(rows);
  }
  return tiles;
}

const bgTiles = tileWords(bgPixel);
const fgTiles = tileWords(fgPixel);

function buildBgMap() {
  const m = new Array(MAP_W * MAP_H).fill(0);
  const put = (x, y, glyph, variant) => { m[y * MAP_W + x] = (glyph & 15) | ((variant & 3) << 4); };
  for (let x = 0; x < MAP_W; x++) {
    const v = x & 3;
    put(x, 0, (x % 7 === 1) ? 1 : 0, 0);
    put(x, 1, (x % 9 === 4) ? 1 : 0, 1);
    put(x, 2, (x % 8 === 2 || x % 8 === 3) ? 2 : 0, 2);
    put(x, 3, (x % 10 === 6) ? 2 : 0, 2);
    put(x, 4, (x % 8 === 2) ? 3 : 4, v);
    put(x, 5, 4, (v + 1) & 3);
    put(x, 6, 5, v);
    put(x, 7, 6, v);
    put(x, 8, 6, (v + 1) & 3);
    put(x, 9, 7, v);
    put(x, 10, 7, (v + 1) & 3);
    put(x, 11, 7, (v + 2) & 3);
    put(x, 12, 8, v);
    for (let y = 13; y < MAP_H; y++) put(x, y, 8, (v + y) & 3);
  }
  return m;
}

function buildFgMap() {
  const m = new Array(MAP_W * MAP_H).fill(0);
  const put = (x, y, glyph, variant) => { m[y * MAP_W + x] = (glyph & 15) | ((variant & 3) << 4); };
  for (let x = 0; x < MAP_W; x++) {
    const v = x & 3;
    if (x % 11 === 3) put(x, 1, 3, v);
    if (x % 13 === 5) put(x, 2, 3, v);
    if (x % 16 === 6) put(x, 3, 1, v);
    if (x % 19 === 11) put(x, 4, 1, v);
    if (x % 17 === 2) put(x, 6, 4, v);
    if (x % 13 === 4) put(x, 8, 2, v);
    if (x % 16 === 4) { put(x, 9, 5, v); put(x, 10, 5, (v + 1) & 3); put(x, 11, 5, v); put(x, 12, 6, v); }
    if (x % 9 === 7) put(x, 9, 2, (v + 1) & 3);
    if (x % 5 === 1) put(x, 12, 7, v);
    if (x % 16 === 11) put(x, 11, 8, v);
  }
  return m;
}

const bgMap = buildBgMap();
const fgMap = buildFgMap();

function hex4(v) { return `0x${v.toString(16).padStart(4, '0')}u`; }
function rowsLiteral(tiles) {
  const lines = [];
  for (let id = 0; id < 64; id++) {
    const rows = tiles[id].map((p) => `{${p.map(hex4).join(',')}}`).join(',');
    lines.push(`\t{${rows}},`);
  }
  return lines.join('\n');
}
function mapLiteral(m) {
  const lines = [];
  for (let y = 0; y < MAP_H; y++) {
    const row = m.slice(y * MAP_W, (y + 1) * MAP_W).map(hex4).join(',');
    lines.push(`\t${row},`);
  }
  return lines.join('\n');
}

const out = `#pragma once
// Generado por assets/gen-art.mjs (pipeline de 228_parallax_stage); no editar a mano.
namespace art228 {
inline constexpr int kMapW = ${MAP_W};
inline constexpr int kMapH = ${MAP_H};
inline constexpr unsigned short kPalette[32] = {${palette.map(hex4).join(', ')}};
inline constexpr unsigned short kBgMap[kMapW * kMapH] = {
${mapLiteral(bgMap)}
};
inline constexpr unsigned short kFgMap[kMapW * kMapH] = {
${mapLiteral(fgMap)}
};
inline constexpr unsigned short kBgTiles[64][16][3] = {
${rowsLiteral(bgTiles)}
};
inline constexpr unsigned short kFgTiles[64][16][3] = {
${rowsLiteral(fgTiles)}
};
} // namespace art228
`;

fs.mkdirSync(path.dirname(OUT), { recursive: true });
fs.writeFileSync(OUT, out, 'utf8');
console.log(`[228_parallax_stage] arte generado en ${path.relative(ROOT, OUT)} (${out.length} B)`);
