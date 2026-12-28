// Generador determinista de assets de 701_pong (salida en out/assets/701_pong/).
// Arte procedural propio (paleta de 16 colores RGB444, 4 planos): dos bitmaps de fondo
// con parallax (640x160 y 640x64, interleaved), sprites cookie-cut 4 planos (bola 4 frames,
// palas cian/naranja 2 frames, bolt 2 frames). Nada de out/ se versiona.
// Uso: node games/701_pong/assets/gen-assets.mjs

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '../../..');
const OUT = path.join(ROOT, 'out/assets/701_pong');
fs.mkdirSync(OUT, { recursive: true });

const PLANES = 4;

function writeBe16(name, words) {
  const buf = Buffer.alloc(words.length * 2);
  for (let i = 0; i < words.length; i++) buf.writeUInt16BE(words[i] & 0xffff, i * 2);
  fs.writeFileSync(path.join(OUT, name), buf);
}

function newArt(w, h) {
  return new Uint8Array(w * h);
}
function put(c, w, h, x, y, col) {
  if (x >= 0 && y >= 0 && x < w && y < h) c[y * w + x] = col;
}

// --- Fondo lejano (estrellas, patron 320 px repetido 2 veces en 640) -------------------------
function makeBackdropPattern(w, h, fn) {
  const c = newArt(w, h);
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      c[y * w + x] = fn(x, y) & 0x0f;
    }
  }
  return c;
}
function makeFarPattern() {
  const W = 320, H = 160;
  const c = newArt(W, H);
  let seed = 0x7015eed;
  const rnd = () => { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed; };
  // Nebulosas suaves por dithering (colores oscuros de la paleta).
  const clouds = [[64, 62, 58, 28, 7], [210, 96, 72, 34, 7], [128, 132, 48, 22, 11], [282, 44, 40, 20, 8]];
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      for (const [cx, cy, rx, ry, col] of clouds) {
        const dx = (x - cx) / rx, dy = (y - cy) / ry;
        const d = dx * dx + dy * dy;
        if (d < 1.0) {
          const threshold = 0.62 + 0.38 * d;
          const h = ((x * 73 + y * 151 + ((x ^ y) * 17)) & 255) / 255;
          if (h > threshold) { c[y * W + x] = col; break; }
        }
      }
    }
  }
  // Planeta rayado al fondo a la derecha.
  const pcx = 252, pcy = 92, pr = 24;
  for (let y = pcy - pr; y <= pcy + pr; y++) {
    for (let x = pcx - pr; x <= pcx + pr; x++) {
      const dx = x - pcx, dy = y - pcy;
      const d2 = dx * dx + dy * dy;
      if (d2 > pr * pr) continue;
      let col = 7;
      if (dy < -4) col = 8;
      if (dy > 8) col = 11;
      if (((dy + 40) % 9) < 2) col = 8;
      if (dx < -12 && dx > -20) col = 11;
      if (d2 > (pr - 2) * (pr - 2) && dx + dy < -8) col = 9;
      if (d2 > (pr - 1) * (pr - 1) && dx + dy > 10) col = 11;
      put(c, W, H, x, y, col);
    }
  }
  // Campo de estrellas denso con variedad de brillo y algunos cruces.
  const starCols = [8, 8, 9, 9, 10, 10, 11, 12];
  for (let i = 0; i < 210; i++) {
    const x = rnd() % W;
    const y = rnd() % H;
    const col = starCols[rnd() % starCols.length];
    if (c[y * W + x] !== 0) continue;
    put(c, W, H, x, y, col);
    if (rnd() % 6 === 0) {
      put(c, W, H, (x + 1) % W, y, col === 9 ? 12 : 9);
      put(c, W, H, x, (y + 1) % H, 8);
    }
    if (rnd() % 21 === 0) {
      put(c, W, H, (x + W - 1) % W, y, 8);
      put(c, W, H, (x + 2) % W, y, 8);
      put(c, W, H, x, (y + H - 1) % H, 8);
      put(c, W, H, x, (y + 2) % H, 8);
    }
  }
  return c;
}
// --- Fondo cercano (horizonte/parrilla neon, 320x64 repetido 2 veces en 640) ----------------
function makeNearPattern() {
  const W = 320, H = 64;
  const c = newArt(W, H);
  // Franja de horizonte: gradiente oscuro y parrilla neon en perspectiva.
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      const d = y;
      let col = 7;
      if (d < 6) col = (d < 2) ? 8 : 7;
      if (d >= 6) {
        const period = Math.max(6, 42 - d);
        if (((x + (d >> 1)) % period) === 0) col = (d > 22) ? 8 : 12;
        if ((d % 12) === 0) col = 12;
        if ((d % 12) === 6) col = 8;
      }
      c[y * W + x] = col;
    }
  }
  for (let x = 0; x < W; x++) {
    if ((x & 3) === 0) put(c, W, H, x, H - 1, 8);
    if ((x & 7) === 0) put(c, W, H, x, H - 2, 7);
  }
  for (let x = 0; x < W; x++) {
    if ((x * 7 + 3) % 23 === 0) put(c, W, H, x, 2, 9);
  }
  return c;
}

function writeBitmap(name, pattern, patW, patH, repeats) {
  const W = patW * repeats;
  const H = patH;
  const pixels = new Uint8Array(W * H);
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) pixels[y * W + x] = pattern[y * patW + (x % patW)] & 0x0f;
  }
  const rowBytes = W / 8;
  const buf = Buffer.alloc(rowBytes * PLANES * H);
  for (let y = 0; y < H; y++) {
    for (let p = 0; p < PLANES; p++) {
      const base = (y * PLANES + p) * rowBytes;
      for (let x = 0; x < W; x++) {
        if (((pixels[y * W + x] >> p) & 1) !== 0) buf[base + (x >> 3)] |= 0x80 >> (x & 7);
      }
    }
  }
  fs.writeFileSync(path.join(OUT, name), buf);
}


// --- Fondo estatico completo 320x256 (estrellas + horizonte neon) ---------------------------
const BG_W = 320, BG_H = 256;
const bgPixels = new Uint8Array(BG_W * BG_H);
const farPat = makeFarPattern();
const nearPat = makeNearPattern();
for (let y = 32; y < 192; y++) {
  for (let x = 0; x < BG_W; x++) bgPixels[y * BG_W + x] = farPat[(y - 32) * 320 + x];
}
for (let y = 192; y < 256; y++) {
  for (let x = 0; x < BG_W; x++) bgPixels[y * BG_W + x] = nearPat[(y - 192) * 320 + x];
}
{
  let seed = 0x701b0b;
  const rnd = () => { seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0; return seed; };
  const cols = [8, 9, 10, 11, 12];
  for (let i = 0; i < 16; i++) {
    const x = rnd() % BG_W, y = 4 + (rnd() % 24);
    bgPixels[y * BG_W + x] = cols[rnd() % cols.length];
  }
}
writeBitmap('bg.bpl', bgPixels, BG_W, BG_H, 1);

// --- Sprites interleaved pair (4 planos) -----------------------------------------------------
function packFrame(frame, W, H) {
  const k = W / 16;
  const px = frame.p || frame;
  const mk = frame.m || null;
  const words = [];
  for (let r = 0; r < H; r++) {
    for (let p = 0; p < PLANES; p++) {
      const img = [];
      const msk = [];
      for (let wi = 0; wi < k; wi++) {
        let a = 0, b = 0;
        for (let bit = 0; bit < 16; bit++) {
          const idx = r * W + wi * 16 + bit;
          const v = px[idx];
          if ((v >> p) & 1) a |= 0x8000 >> bit;
          const opaque = mk ? mk[idx] !== 0 : v !== 0;
          if (opaque) b |= 0x8000 >> bit;
        }
        img.push(a);
        msk.push(b);
      }
      for (const x of img) words.push(x);
      for (let i = 0; i < k; i++) words.push(0);
      for (const x of msk) words.push(x);
      for (let i = 0; i < k; i++) words.push(0);
    }
  }
  return words;
}

function writeSprite(name, W, H, frames) {
  const k = W / 16;
  const frameWords = H * PLANES * 4 * k;
  const all = [];
  for (const f of frames) {
    const px = f.p || f;
    if (px.length !== W * H) throw new Error(`${name}: frame de ${px.length} px, esperado ${W * H}`);
    const words = packFrame(f, W, H);
    if (words.length !== frameWords) throw new Error(`${name}: frame de ${words.length} palabras, esperado ${frameWords}`);
    all.push(...words);
  }
  writeBe16(name, all);
  return { bytes: all.length * 2, frame_stride: frameWords * 2 };
}

// Bola 8x8 en nucleo (4..11): remache/brillo giratorio en 4 frames.
function makeBall(frame) {
  const W = 16, H = 8, c = newArt(W, H);
  const cx = 7.5, cy = 3.5;
  for (let y = 0; y < H; y++) {
    for (let x = 4; x <= 11; x++) {
      const dx = x - cx, dy = y - cy;
      const d2 = dx * dx + dy * dy;
      if (d2 > 20) continue;
      let col = d2 <= 12 ? 1 : 9;
      const ang = Math.atan2(dy, dx) + frame * (Math.PI / 2);
      const rim = Math.sqrt(dx * dx + dy * dy);
      if (rim >= 3.0 && rim <= 4.5) {
        if (Math.cos(ang) > 0.62) col = 12;
        else if (Math.cos(ang) < -0.62) col = 9;
      }
      c[y * W + x] = col;
    }
  }
  return c;
}
const ballSprite = writeSprite('ball.bob', 16, 8, [0, 1, 2, 3].map(makeBall));

// Pala 16x32 (dos frames: normal y golpe/aturdida).
function makePaddle(variant, frame) {
  const W = 16, H = 24, c = newArt(W, H);
  const base = variant === 0 ? 2 : 3;
  const light = variant === 0 ? 9 : 6;
  const dark = variant === 0 ? 12 : 13;
  const flash = frame === 1;
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      if (y === 0 || y === H - 1) continue;
      if ((x === 0 || x === W - 1) && (y === 1 || y === H - 2)) continue;
      let col = base;
      if (x === 1 || x === W - 2) col = light;
      if (x === 0 || x === W - 1) col = dark;
      if (x >= 3 && x <= 12 && (y % 8) === 4) col = light;
      if (x >= 5 && x <= 10 && (y % 8) === 0) col = dark;
      if (flash) col = (x <= 2 || x >= W - 3) ? light : ((y % 4) < 2 ? base : dark);
      if (flash && (x === 1 || x === W - 2)) col = light;
      c[y * W + x] = col;
    }
  }
  return c;
}
const paddleCyan = writeSprite('paddle_cyan.bob', 16, 24, [makePaddle(0, 0), makePaddle(0, 1)]);
const paddleOrange = writeSprite('paddle_orange.bob', 16, 24, [makePaddle(1, 0), makePaddle(1, 1)]);

// Bolt 8x4 en nucleo (4..11, 2..5): dos frames de pulso.
function makeBolt(frame) {
  const W = 16, H = 4, c = newArt(W, H);
  for (let y = 0; y < 4; y++) {
    for (let x = 0; x < 8; x++) {
      let col = 0;
      if (y === 1 || y === 2) {
        col = x >= 1 && x <= 6 ? (x >= 3 && x <= 4 ? 9 : 12) : 0;
      } else if (y === 0 || y === 3) {
        if (x >= 3 && x <= 4) col = 6;
      }
      if (frame === 1) {
        if ((y === 1 || y === 2) && x >= 2 && x <= 5) col = 6;
        if ((y === 1 || y === 2) && (x === 3 || x === 4)) col = 3;
        if (x === 0 || x === 7) col = 0;
      }
      if (col !== 0) put(c, W, H, 4 + x, y, col);
    }
  }
  return c;
}
const boltSprite = writeSprite('bolt.bob', 16, 4, [makeBolt(0), makeBolt(1)]);

// Vidas 48x8: frames 0..3 = 3,2,1,0 pips naranjas.
function makeLives(shown) {
  const W = 48, H = 8, c = newArt(W, H);
  for (let i = 0; i < shown; i++) {
    const x0 = 8 + i * 16;
    for (let y = 1; y <= 7; y++) {
      for (let x = x0; x < x0 + 8; x++) {
        if ((x === x0 || x === x0 + 7) && (y === 1 || y === 7)) continue;
        let col = 3;
        if (y === 1 || x === x0) col = 6;
        if (y === 7 || x === x0 + 7) col = 13;
        put(c, W, H, x, y, col);
      }
    }
  }
  return c;
}
const livesSprite = writeSprite('lives.bob', 48, 8, [makeLives(3), makeLives(2), makeLives(1), makeLives(0)]);

const manifest = {
  namespace: 'pong_assets',
  assets: [
    {
      name: 'bg',
      kind: 'bitmap',
      path: 'out/assets/701_pong/bg.bpl',
      width: BG_W,
      height: BG_H,
      planes: PLANES,
      layout: 'interleaved'
    },
    {
      name: 'ball',
      kind: 'sprite',
      path: 'out/assets/701_pong/ball.bob',
      width: 32,
      height: 8,
      planes: PLANES,
      frames: 4,
      frame_stride: ballSprite.frame_stride,
      layout: 'interleaved',
      draw: 'cookie_cut',
      mask_pack: 'interleaved_pair'
    },
    {
      name: 'paddle_cyan',
      kind: 'sprite',
      path: 'out/assets/701_pong/paddle_cyan.bob',
      width: 32,
      height: 24,
      planes: PLANES,
      frames: 2,
      frame_stride: paddleCyan.frame_stride,
      layout: 'interleaved',
      draw: 'cookie_cut',
      mask_pack: 'interleaved_pair'
    },
    {
      name: 'paddle_orange',
      kind: 'sprite',
      path: 'out/assets/701_pong/paddle_orange.bob',
      width: 32,
      height: 24,
      planes: PLANES,
      frames: 2,
      frame_stride: paddleOrange.frame_stride,
      layout: 'interleaved',
      draw: 'cookie_cut',
      mask_pack: 'interleaved_pair'
    },
    {
      name: 'lives',
      kind: 'sprite',
      path: 'out/assets/701_pong/lives.bob',
      width: 96,
      height: 8,
      planes: PLANES,
      frames: 4,
      frame_stride: livesSprite.frame_stride,
      layout: 'interleaved',
      draw: 'cookie_cut',
      mask_pack: 'interleaved_pair'
    },
    {
      name: 'bolt',
      kind: 'sprite',
      path: 'out/assets/701_pong/bolt.bob',
      width: 32,
      height: 4,
      planes: PLANES,
      frames: 2,
      frame_stride: boltSprite.frame_stride,
      layout: 'interleaved',
      draw: 'cookie_cut',
      mask_pack: 'interleaved_pair'
    }
  ]
};
fs.writeFileSync(path.join(OUT, 'assets.manifest.json'), JSON.stringify(manifest, null, 2) + '\n');
console.log('[701_pong] assets generados en out/assets/701_pong/');
