#!/usr/bin/env node
// F3-tools · Slicer EHB-first: convierte el ORIGINAL a la paleta EHB, extrae los
// tiles únicos (dedupe exacto + fusión por similitud opcional), reconstruye y
// compara la versión cuantizada del ORIGINAL con la reconstruida (debe dar 100%
// sin fusión). Emite PNG indexados (encoder propio PLTE+IDAT) y el .h para Amiga.
//
// Uso: node tools/ehb/slice-tiles.mjs <png> --palette out/assets/ehb/palette.json
//      [--ehb-merge 0.0..1.0] [--sheet-scale 1|2] [--classify] [--out dir] [--dither none|checker]
import fs from 'node:fs';
import path from 'node:path';
import { spawn } from 'node:child_process';
import { deflateSync } from 'node:zlib';
import { PNG } from 'pngjs';
import { buildExport } from './ehb-export-map.mjs';

const argV = (n, d) => { const i = process.argv.indexOf(n); return i >= 0 ? process.argv[i + 1] : d; };
const img = process.argv[2];
if (!img) { console.error('Uso: slice-tiles.mjs <png> --palette palette.json [--ehb-merge F]'); process.exit(2); }
const tile = parseInt(argV('--tile', '16'), 10);
const outDir = argV('--out', 'out/assets/ehb');
const ehbMerge = parseFloat(argV('--ehb-merge', '1'));
const sheetScale = parseInt(argV('--sheet-scale', '1'), 10);
const classify = process.argv.includes('--classify');
const dither = argV('--dither', 'none');
if (dither !== 'none' && dither !== 'checker') { console.error('[slice] --dither solo acepta none|checker'); process.exit(2); }

const png = PNG.sync.read(fs.readFileSync(img));
const cols = png.width / tile, rows = png.height / tile;
if (png.width % tile || png.height % tile) { console.error('[slice] dimensiones no múltiplo de tile'); process.exit(1); }
fs.mkdirSync(outDir, { recursive: true });
console.log(`[slice] ${png.width}x${png.height} -> ${cols}x${rows} tiles de ${tile}`);

// --- 1) PALETA: bases (y half si EHB) DESDE quantize-ehb ---------------------
// Solo se reserva el índice 0 para transparente si la fuente tiene píxeles
// transparentes. Si es opaca (p. ej. un tileset de suelo): 16 colores = 4 bits/
// píxel sin desperdiciar slots.
let bases = [], planes = 6, reserved = [];
try { const j = JSON.parse(fs.readFileSync(argV('--palette', ''), 'utf8')); bases = Array.isArray(j.bases) ? j.bases : []; if (typeof j.planes === 'number') planes = j.planes; reserved = Array.isArray(j.reserved) ? j.reserved : []; } catch { }
const reservedSet = new Set(reserved);
if (!bases.length) { console.error('[slice] requiere --palette palette.json (corre quantize-ehb primero)'); process.exit(1); }
const wantAlpha = !process.argv.includes('--no-alpha');
const alphaN = (() => { let n = 0; for (let i = 0; i < png.width * png.height; i++) if (png.data[i * 4 + 3] < 128) n++; return n; })();
// Solo reservar índice 0 para transparente si es significativo y deseado; si el
// atlas tiene huecos pero los TILES del mapa son opacos, con --no-alpha se usan
// 16 colores reales y 4 bits/px (los px transparentes van al base más cercano).
const hasAlphaSrc = wantAlpha && (alphaN * 100) / (png.width * png.height) >= 0.5;
const paletteI = [];
if (hasAlphaSrc) paletteI.push([0, 0, 0]); // índice 0 = transparente (si hace falta)
// CONVENCIÓN de índices del banco: INTERCALADA [base0, half0, base1, half1, ...].
// Un píxel "base k" se guarda como índice 2k y un "half k" como 2k+1 (solo con
// planes>=6 / EHB). Es la forma natural de emparejar cada base con su half al
// cuantizar PERO NO es la que consume el chipset EHB (BASES-PRIMERO: 0..31 base,
// 32..63 half). Por eso, aquí dentro, al EXPORTAR (.h/.bin/tiles.json/PNG) se
// reindexa a bases-primero con el mapa `expIndex` del paso 6, de modo que el Amiga
// NUNCA transforma píxeles en CPU. Ver la regla 7 de
// docs/guides/roadmap/REGLAS_PIPELINE_TILES.md y el uso en demos/techniques/amiga/playfield/201_ehb_map/src/main.cpp.
for (const b of bases) { paletteI.push([b[0] & 255, b[1] & 255, b[2] & 255]); if (planes >= 6) paletteI.push([b[0] >> 1, b[1] >> 1, b[2] >> 1]); }
const palSize = paletteI.length;
console.log(`[slice] paleta ${palSize} colores (${palSize <= 16 ? '4 bits/px' : palSize <= 32 ? '5 bits/px' : 'EHB 64'}${hasAlphaSrc ? ', índice 0 transparente' : ' sin transparencia'})`);
const nearest = (r, g, bl) => { let bi = 0, dmin = Infinity; for (let q = 0; q < palSize; q++) { if (reservedSet.has(q)) continue; const p = paletteI[q]; const dr = r - p[0], dg = g - p[1], db = bl - p[2]; const d = dr * dr + dg * dg + db * db; if (d < dmin) { dmin = d; bi = q; } } return bi; };

// "Optimal checker" (estilo core-design): busca el par de colores consecutivos
// por luminancia que enmarca el tono del pixel y lo dibuja como tablero 2x2 con
// densidad = proyeccion sobre el segmento. Crea transiciones sin ruido multicolor
// y usa toda la paleta; si el par es cromaticamente lejano o el pixel cae casi
// sobre un color, usa el mas cercano. Portado de tools/amiga-tiles/amiga-tiles.mjs.
const checkerEntries = [];
for (let q = 0; q < palSize; q++) {
  if ((hasAlphaSrc && q === 0) || reservedSet.has(q)) continue;
  const p = paletteI[q];
  checkerEntries.push({ index: q, rgb: p, lum: 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2] });
}
checkerEntries.sort((a, b) => a.lum - b.lum);
const checkerPick = (r, g, bl) => {
  if (checkerEntries.length === 0) return 0;
  let ni = 0, nd = Infinity;
  for (let k = 0; k < checkerEntries.length; k++) {
    const p = checkerEntries[k].rgb; const dr = r - p[0], dg = g - p[1], db = bl - p[2]; const d = dr * dr + dg * dg + db * db;
    if (d < nd) { nd = d; ni = k; }
  }
  if (nd < 8) return checkerEntries[ni].index;
  let best = -1, be = Infinity, bt = 0;
  for (let k = 0; k + 1 < checkerEntries.length; k++) {
    const a = checkerEntries[k].rgb, b = checkerEntries[k + 1].rgb;
    const dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
    const l2 = dx * dx + dy * dy + dz * dz;
    if (l2 === 0) continue;
    let t = ((r - a[0]) * dx + (g - a[1]) * dy + (bl - a[2]) * dz) / l2;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const e = Math.abs(r - (a[0] + dx * t)) + Math.abs(g - (a[1] + dy * t)) + Math.abs(bl - (a[2] + dz * t));
    if (e < be) { be = e; best = k; bt = t; }
  }
  if (best < 0 || be > 70) return checkerEntries[ni].index;
  const a = checkerEntries[best].rgb, b = checkerEntries[best + 1].rgb;
  if (Math.abs(a[0] - b[0]) + Math.abs(a[1] - b[1]) + Math.abs(a[2] - b[2]) > 110) return checkerEntries[ni].index;
  const ca0 = a[0] - a[1], ca1 = a[1] - a[2], cb0 = b[0] - b[1], cb1 = b[1] - b[2];
  if (Math.abs(ca0 - cb0) + Math.abs(ca1 - cb1) > 60) return checkerEntries[ni].index;
  return { base: checkerEntries[best].index, over: checkerEntries[best + 1].index, frac: bt };
};
const CHECKER2 = [0, 2, 3, 1];
const pick = (r, g, bl, x, y) => {
  if (dither !== 'checker') return nearest(r, g, bl);
  const c = checkerPick(r, g, bl);
  if (typeof c === 'number') return c;
  return c.frac * 4 > CHECKER2[(y & 1) * 2 + (x & 1)] ? c.over : c.base;
};

// --- 2) CUANTIZAR EL ORIGINAL A LA PALETA PRIMERO (origEhb) -------------------
const rW = png.width, rH = png.height;
const origEhb = new Uint8Array(rW * rH);
for (let y = 0; y < rH; y++) for (let x = 0; x < rW; x++) {
  const o = (y * rW + x) * 4;
  const a = png.data[o + 3];
  // Transparencia→slot 0 solo si reservamos slot; con --no-alpha los px del
  // atlas (huecos) van también al base más próximo (16 colores / 4 bits/px).
  origEhb[y * rW + x] = (hasAlphaSrc && a < 128) ? 0 : pick(png.data[o], png.data[o + 1], png.data[o + 2], x, y);
}
console.log(`[slice] original cuantizado a ${palSize} colores (dither=${dither}) listo`);

// --- 3) EXTRAER tiles únicos EXACTOS desde origEhb ----------------------------
const bank = [];          // {x,y,pix:Uint8Array(256)}
const map = new Array(cols * rows);
const seen = new Map();
for (let ty = 0; ty < rows; ty++) for (let tx = 0; tx < cols; tx++) {
  const pix = new Uint8Array(tile * tile);
  for (let yy = 0; yy < tile; yy++) for (let xx = 0; xx < tile; xx++) pix[yy * tile + xx] = origEhb[(ty * tile + yy) * rW + (tx * tile + xx)];
  const key = Buffer.from(pix).toString('base64');
  if (seen.has(key)) { map[ty * cols + tx] = seen.get(key); }
  else { seen.set(key, bank.length); map[ty * cols + tx] = bank.length; bank.push({ x: tx, y: ty, pix }); }
}
console.log(`[slice] tiles únicos (índices): ${bank.length} de ${cols * rows}`);

// --- 4) FUSIÓN por similitud en índices EHB (--ehb-merge) ----------------------
if (ehbMerge < 1) {
  const repsA = []; const rem = new Map(); let absorbed = 0;
  const eqFrac = (a, b) => { let eq = 0; for (let i = 0; i < a.pix.length; i++) if (a.pix[i] === b.pix[i]) eq++; return eq / a.pix.length; };
  for (let i = 0; i < bank.length; i++) {
    let take = -1, best = 0;
    for (let r = 0; r < repsA.length; r++) { const f = eqFrac(bank[i], repsA[r]); if (f >= ehbMerge && f > best) { best = f; take = r; } }
    if (take >= 0) { rem.set(i, take); absorbed++; } else { rem.set(i, repsA.length); repsA.push(bank[i]); }
  }
  bank.length = 0; bank.push(...repsA);
  for (let t = 0; t < map.length; t++) map[t] = rem.get(map[t]);
  console.log(`[slice] fusión EHB (>=${ehbMerge} índices iguales): ${bank.length} únicos (${absorbed} absorbidos)`);
}

// --- 5) RECONSTRUIR y COMPARAR con el original cuantizado (origEhb) ------------
const reconIdx = new Uint8Array(rW * rH);
for (let ty = 0; ty < rows; ty++) for (let tx = 0; tx < cols; tx++) {
  const b = bank[map[ty * cols + tx]];
  for (let yy = 0; yy < tile; yy++) for (let xx = 0; xx < tile; xx++) reconIdx[(ty * tile + yy) * rW + (tx * tile + xx)] = b.pix[yy * tile + xx];
}
let eq = 0;
for (let i = 0; i < reconIdx.length; i++) if (origEhb[i] === reconIdx[i]) eq++;
const pct = (eq / reconIdx.length) * 100;
console.log(`[slice] COMPARAR: original(cuantizado EHB) vs reconstruido = ${pct.toFixed(2)}% índices iguales (${reconIdx.length})`);
if (ehbMerge === 1 && pct < 100) { console.error('[slice] FALLO: sin fusión la reconstrucción debe cuadrar 100%'); process.exit(1); }

// --- 6) Exports: .h + tiles.json + PNG indexados ------------------------------
// REGLA 7 (docs/guides/roadmap/REGLAS_PIPELINE_TILES.md): el chipset EHB consume colores
// BASES-PRIMERO (COLOR00..31 = bases, 32..63 = half), y el Amiga NO debe
// transformar índices en CPU. Internamente slice trabaja con `paletteI`
// INTERCALADA (pares base/half), que es su forma natural de emparejar al
// cuantizar; PERO todo lo que se exporta (.h, tilebank.raw.bin, tiles.json, PNG)
// se reindexa aquí mismo a bases-primero, listo para incbin/Blitter sin
// transformación posterior. `expIndex` es la permutación biyectiva 0..63:
//   base k (intercalado 2k)  -> pos k            (T+k si hay slot transparente)
//   half k (intercalado 2k+1)-> pos nB+k         (T+nB+k con transparente)
// (equivale a e=(u>>1)|((u&1)<<5) tras restar el slot transparente).
// La construcción vive en tools/ehb/ehb-export-map.mjs (compartida con el test).
const { expPalette, expIndex } = buildExport(paletteI, hasAlphaSrc, planes >= 6);
const bits = palSize <= 16 ? 4 : palSize <= 32 ? 5 : 6;
const perByte = bits === 6 ? 1 : 8 / bits; // 16col->2 px/byte, 32col->1 px/byte (5b) ó 6b->1
const bankBytes = Math.ceil((bank.length * tile * tile) / perByte);
const bankPacked = new Uint8Array(bankBytes);
for (let i = 0; i < bank.length; i++) {
  for (let p = 0; p < tile * tile; p++) {
    const v = expIndex(bank[i].pix[p]);
    const idx = i * tile * tile + p;
    if (perByte === 2) { const b = idx >> 1; bankPacked[b] = (idx & 1) ? ((bankPacked[b] & 0xf0) | (v & 0x0f)) : ((bankPacked[b] & 0x0f) | (((v & 0x0f) << 4))); }
    else bankPacked[idx] = v;
  }
}
const bankInd = bank.map((b) => ({ x: b.x, y: b.y }));
const encode = argV('--encode', 'raw'); // raw | rle (raw: incbin, zero CPU)
const hLines = [];
hLines.push('// Tiles EHB slice, para carga en el Amiga. CONVENCION BASES-PRIMERO');
hLines.push(`// (${bits} bits/píxel, ${palSize} colores${hasAlphaSrc ? ', índice0 transparente' : ''}); ${bank.length} tiles de ${tile}x${tile}; mapa ${cols}x${rows}.`);
hLines.push(`// Modo '${encode}'. Los índices 0..31 = base, 32..63 = half (bit5=plano6).`);
hLines.push('// Listo para el chipset EHB sin transformación de CPU (regla 7).');
hLines.push(`static const unsigned char kTileIndexedPalette[${palSize * 3}] = {`);
for (let r = 0; r < palSize; r += 12) hLines.push('  ' + expPalette.slice(r, r + 12).map((c) => `${c[0]},${c[1]},${c[2]}`).join(',') + ',');
hLines.push('};');
if (encode === 'raw') {
  // BINARIO RAW: cada tile = `tile*tile` bytes de índices (stride fijo). El Amiga
  // NO expande nada (incbin a Chip RAM si se quiere); cero CPU en la vía de tiles.
  const bin = Buffer.alloc(bank.length * tile * tile);
  for (let i = 0; i < bank.length; i++) for (let q = 0; q < tile * tile; q++) bin[i * tile * tile + q] = expIndex(bank[i].pix[q]);
  const binPath = path.join(outDir, 'tilebank.raw.bin');
  fs.writeFileSync(binPath, bin);
  hLines.push('// Datos en "tilebank.raw.bin" (incbin). El stride de cada tile es constante.');
  hLines.push(`static const unsigned short kTileBankStride = ${tile * tile};`);
  hLines.push(`static const unsigned int kTileBankBytes = ${bin.length};`);
} else {
  // RLE (opt-in para bancos grandes): pares (len,índice) + offsets; scratch 256B.
  const rleOff = new Uint16Array(bank.length);
  const rleData = [];
  for (let i = 0; i < bank.length; i++) {
    rleOff[i] = rleData.length;
    const p = bank[i].pix;
    let cur = expIndex(p[0]), cnt = 0;
    for (let q = 0; q < p.length; q++) { if (expIndex(p[q]) === cur) cnt++; else { rleData.push(cnt, cur); cur = expIndex(p[q]); cnt = 1; } }
    rleData.push(cnt, cur);
  }
  hLines.push(`static const unsigned short kTileBankRleOffset[${bank.length}] = {`);
  for (let r = 0; r < bank.length; r += 20) hLines.push('  ' + [...rleOff.slice(r, r + 20)].join(',') + ',');
  hLines.push('};');
  hLines.push(`static const unsigned char kTileBankRle[${rleData.length}] = {`);
  for (let r = 0; r < rleData.length; r += 32) hLines.push('  ' + rleData.slice(r, r + 32).join(',') + ',');
  hLines.push('};');
}
hLines.push(`static const unsigned short kTileIndexedMap[${rows}][${cols}] = {`);
for (let y = 0; y < rows; y++) hLines.push('  { ' + map.slice(y * cols, (y + 1) * cols).join(',') + ' },');
hLines.push('};');
const hPath = path.join(outDir, 'tilebank_indexed.h');
fs.writeFileSync(hPath, hLines.join('\n') + '\n', 'utf8');
fs.writeFileSync(path.join(outDir, 'tiles.json'), JSON.stringify({ tile, cols, rows, palette: expPalette, bank: bankInd.map((b, i) => ({ x: b.x, y: b.y, pix: [...bank[i].pix].map(expIndex) })), map, stats: { unique: bank.length, cells: cols * rows } }, null, 2), 'utf8');
console.log(`[slice] export indexado -> ${hPath} (${palSize} colores, ${bank.length} tiles, BASES-PRIMERO)`);

// --- 7) PNG indexados (encoder propio) + verify round-trip ---------------------
function crc32(buf) { let c, t = crc32.table || (crc32.table = new Int32Array(256).map((_, n) => { c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c; })); let crc = -1; for (let i = 0; i < buf.length; i++) crc = (crc >>> 8) ^ t[(crc ^ buf[i]) & 0xff]; return (crc ^ -1) >>> 0; }
function pngChunk(type, data) { const t = Buffer.from(type, 'ascii'), len = Buffer.alloc(4); len.writeUInt32BE(data.length, 0); const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(Buffer.concat([t, data])), 0); return Buffer.concat([len, t, data, crc]); }
function writeIndexedPng(filePath, palette, indices, w, h) {
  const sig = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]);
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 3;
  const plte = Buffer.alloc(palette.length * 3);
  palette.forEach((c, i) => { plte[i * 3] = c[0]; plte[i * 3 + 1] = c[1]; plte[i * 3 + 2] = c[2]; });
  const rows = [];
  for (let y = 0; y < h; y++) { const r = Buffer.alloc(w + 1); r[0] = 0; for (let x = 0; x < w; x++) r[x + 1] = indices[y * w + x]; rows.push(r); }
  const idat = deflateSync(Buffer.concat(rows));
  fs.writeFileSync(filePath, Buffer.concat([sig, pngChunk('IHDR', ihdr), pngChunk('PLTE', plte), pngChunk('IDAT', idat), pngChunk('IEND', Buffer.alloc(0))]));
}
function verifyPng(filePath, palette, indices, w, h) {
  const d = PNG.sync.read(fs.readFileSync(filePath));
  let dif = 0;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const o = (y * w + x) * 4, p = palette[indices[y * w + x]] || palette[0] || [0, 0, 0];
    if (d.data[o] !== p[0] || d.data[o + 1] !== p[1] || d.data[o + 2] !== p[2]) dif++;
  }
  const bytes = fs.statSync(filePath).size, raw = w * h;
  const ok = d.colorType === 3 && dif === 0;
  console.log(`[verify] ${path.basename(filePath)}: colorType=${d.colorType} ${w}x${h} raw=${raw} png=${bytes} (${((bytes / raw) * 100).toFixed(1)}%) roundtrip=${dif} -> ${ok ? 'OK' : 'FALLO'}`);
  if (!ok) process.exit(1);
}
const reconPng = path.join(outDir, 'reconstruct.png');
const expArr = (arr) => { const o = new Uint8Array(arr.length); for (let i = 0; i < arr.length; i++) o[i] = expIndex(arr[i]); return o; };
writeIndexedPng(reconPng, expPalette, expArr(reconIdx), rW, rH);
verifyPng(reconPng, expPalette, expArr(reconIdx), rW, rH);
console.log(`[slice] reconstruct (del banco) -> ${reconPng} (${palSize} colores)`);

{
  const perRow = Math.max(1, Math.floor((png.width / tile) / sheetScale));
  const sw = tile * sheetScale;
  const cW = perRow * sw, cH = sw * Math.ceil(bank.length / perRow);
  const inds = new Uint8Array(cW * cH);
  for (let i = 0; i < bank.length; i++) {
    const b = bank[i];
    const ox = (i % perRow) * sw, oy = Math.floor(i / perRow) * sw;
    for (let yy = 0; yy < tile; yy++) for (let xx = 0; xx < tile; xx++) {
      const v = expIndex(b.pix[yy * tile + xx]);
      for (let dy = 0; dy < sheetScale; dy++) for (let dx = 0; dx < sheetScale; dx++) inds[(oy + yy * sheetScale + dy) * cW + (ox + xx * sheetScale + dx)] = v;
    }
  }
  const sheetPath = path.join(outDir, 'tilebank.png');
  writeIndexedPng(sheetPath, expPalette, inds, cW, cH);
  verifyPng(sheetPath, expPalette, inds, cW, cH);
  console.log(`[slice] tilebank (${sheetScale}x) -> ${sheetPath} (${bank.length} tiles, ${cW}x${cH})`);
}

if (classify) {
  const d = path.join(outDir, '_vk'); fs.mkdirSync(d, { recursive: true });
  fs.copyFileSync(path.join(outDir, 'tilebank.png'), path.join(d, 'frame_000.png'));
  const r = spawn('node', [path.join(process.cwd(), 'tools', 'analyze', 'ollama-desc.mjs'), d, '0', 'Banco de tiles de un juego: describe QUÉ materiales se ven (hierba, tierra, agua, muro, camino, roca, decoración). Máx 50 palabras.']);
  r.stdout.pipe(process.stdout); r.stderr.pipe(process.stderr);
}
