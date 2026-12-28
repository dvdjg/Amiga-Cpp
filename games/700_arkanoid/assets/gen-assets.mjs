// Generador determinista de los assets cocinados de 700_arkanoid (salida en out/assets/700_arkanoid/).
// Arte procedural propio (paleta OCS de 32 colores, sprites cookie-cut interleaved pair de 5 planos,
// banco/mapa de ladrillos, logo de título, muestras SFX PCM8). Nada de out/ se versiona; este script
// es la fuente reproducible (R1). Uso: node games/700_arkanoid/assets/gen-assets.mjs
//
// Contrato de las hojas de sprite (`pack_interleaved_pair` + `BobMaskPack::InterleavedPair`):
// el JSON declara `width = 2·W` (ventana), `height = H`, `planes = 5`, `frames` y
// `frame_stride = H·planes·(4·(W/16))·2`; cada fila física (fila, plano) es
// [imagen k][guarda k][máscara k][guarda k] con k = W/16 palabras big-endian.

import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '../../..');
const OUT = path.join(ROOT, 'out/assets/700_arkanoid');
fs.mkdirSync(OUT, { recursive: true });

const PLANES = 5;
const COLS = 18;
const ROWS = 10;

function writeBe16(name, words) {
  const buf = Buffer.alloc(words.length * 2);
  for (let i = 0; i < words.length; i++) buf.writeUInt16BE(words[i] & 0xffff, i * 2);
  fs.writeFileSync(path.join(OUT, name), buf);
}

// --- Paleta de 32 colores OCS (0x0RGB) ------------------------------------------------------
// 0-7 fondos/estrellas, 8-10 marco, 11-22 ladrillos (rojo/naranja/verde/cian), 23-28 violeta/oro,
// 29-31 acentos (cápsula, magenta, blanco azulado de texto/bola).
const palette = [
  0x012, 0x013, 0x024, 0x035, 0x126, 0x327, 0x567, 0xacf,
  0x421, 0x953, 0xfb6, 0xb21, 0xf64, 0x710, 0xd82, 0xfc5,
  0x940, 0x2a2, 0x6e4, 0x161, 0x068, 0x4cf, 0x034, 0x60d,
  0xb4f, 0x406, 0xa84, 0xfda, 0x730, 0xdc3, 0xf4b, 0xdef,
];
writeBe16('arkanoid.pal', palette);

// --- Utilidades de pixel art -----------------------------------------------------------------
function newArt(w, h) {
  return new Uint8Array(w * h);
}
function put(c, w, h, x, y, col) {
  if (x >= 0 && y >= 0 && x < w && y < h) c[y * w + x] = col;
}
function fillRect(c, w, h, x0, y0, x1, y1, col) {
  for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) put(c, w, h, x, y, col);
}
function drawLine(c, w, h, x0, y0, x1, y1, col) {
  let dx = Math.abs(x1 - x0), dy = -Math.abs(y1 - y0);
  const sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  let err = dx + dy;
  for (;;) {
    put(c, w, h, x0, y0, col);
    if (x0 === x1 && y0 === y1) break;
    const e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

// --- Ladrillos 16x16 (frames 0..15; 0 = vacío, 1..10 = tipos del mapa) -------------------------
const BRICK_SCHEMES = {
  1: [11, 12, 13], // rojo
  2: [14, 15, 16], // naranja
  3: [17, 18, 19], // verde
  4: [20, 21, 22], // cian
  5: [23, 24, 25], // power-up (violeta + estrella)
  6: [23, 24, 25], // fuerte intacto (2 golpes)
  7: [23, 24, 25], // fuerte agrietado
  8: [26, 27, 28], // oro intacto (3 golpes)
  9: [26, 27, 28], // oro agrietado 1
  10: [26, 27, 28], // oro agrietado 2
};

function makeBrick(type) {
  const W = 16, H = 16, c = newArt(W, H);
  const [base, light, dark] = BRICK_SCHEMES[type] || BRICK_SCHEMES[1];
  // Cuerpo 15x14 con 1 px de separación (columna 15 y fila 15 transparentes).
  for (let y = 0; y < 14; y++) {
    for (let x = 0; x < 15; x++) {
      let col = base;
      if (y === 0 || x === 0) col = light;
      else if (y === 13 || x === 14) col = dark;
      else if (y === 12) col = dark;
      else if (x === 13) col = dark;
      c[y * W + x] = col;
    }
  }
  // Brillo superior izquierdo (gloss) en ladrillos normales.
  if (type >= 1 && type <= 4) {
    put(c, W, H, 2, 2, light);
    put(c, W, H, 3, 2, light);
    put(c, W, H, 4, 2, light);
    put(c, W, H, 2, 3, light);
    put(c, W, H, 3, 3, light);
    put(c, W, H, 2, 4, light);
  }
  if (type === 5) {
    // Estrella de power-up en el centro (oro/ámbar sobre violeta).
    const star = [
      [7, 3], [7, 4], [7, 5], [7, 6], [7, 7], [7, 8], [7, 9], [7, 10],
      [5, 5], [6, 5], [8, 5], [9, 5], [4, 6], [5, 6], [6, 6], [7, 6], [8, 6], [9, 6], [10, 6],
      [5, 7], [6, 7], [8, 7], [9, 7], [6, 8], [8, 8],
    ];
    for (const [x, y] of star) put(c, W, H, x, y, 27);
    put(c, W, H, 7, 5, 31);
    put(c, W, H, 7, 6, 15);
    put(c, W, H, 7, 7, 15);
    put(c, W, H, 7, 8, 15);
  }
  if (type === 6 || type === 7) {
    // Remaches en las cuatro esquinas interiores.
    for (const [x, y] of [[2, 2], [12, 2], [2, 11], [12, 11]]) put(c, W, H, x, y, light);
    put(c, W, H, 7, 2, dark);
    put(c, W, H, 8, 2, dark);
  }
  if (type === 8 || type === 9 || type === 10) {
    // Brillo dorado central.
    if (type === 8) {
      fillRect(c, W, H, 6, 4, 9, 6, light);
      put(c, W, H, 7, 5, 31);
      put(c, W, H, 8, 5, 31);
      put(c, W, H, 6, 9, light);
      put(c, W, H, 9, 9, light);
    }
  }
  // Grietas (estados dañados): líneas oscuras sobre el ladrillo.
  const crack = 8;
  if (type === 7) {
    drawLine(c, W, H, 7, 1, 9, 5, crack);
    drawLine(c, W, H, 9, 5, 6, 9, crack);
    drawLine(c, W, H, 6, 9, 9, 13, crack);
    put(c, W, H, 5, 8, dark);
  }
  if (type === 9) {
    drawLine(c, W, H, 6, 1, 8, 4, crack);
    drawLine(c, W, H, 8, 4, 7, 7, crack);
    drawLine(c, W, H, 7, 7, 10, 10, crack);
  }
  if (type === 10) {
    drawLine(c, W, H, 4, 1, 7, 4, crack);
    drawLine(c, W, H, 7, 4, 5, 8, crack);
    drawLine(c, W, H, 5, 8, 8, 12, crack);
    drawLine(c, W, H, 11, 2, 9, 6, crack);
    drawLine(c, W, H, 9, 6, 11, 10, crack);
  }
  return c;
}

const brickFrames = [];
for (let t = 0; t < 16; t++) brickFrames.push(makeBrick(t));

// --- Hojas de sprite interleaved pair (ver contrato en la cabecera) ----------------------------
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

// Ladrillos: hoja de 16 frames (el frame se indexa directo con el id de tile del mapa).
const bricksSprite = writeSprite('bricks.bob', 16, 16, brickFrames);

// Paddle: 32x8 (normal) y 48x8 (ancho).
function makePaddle(W) {
  const H = 8, c = newArt(W, H);
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      const edge = Math.min(x, W - 1 - x);
      if ((y === 0 || y === H - 1) && edge === 0) continue; // esquinas redondeadas
      let col = 26;
      if (y === 0) col = 31;
      else if (y === 1) col = 25;
      else if (y === H - 1) col = 27;
      else if (y === H - 2) col = 8;
      if (y === 3 && edge >= 2) col = 30; // franja magenta central
      if (y === 4 && edge >= 2) col = 23; // sombra de la franja
      if (edge === 0) col = 8;
      if (edge === 1 && y >= 2 && y <= 5) col = 21; // tapas cian
      c[y * W + x] = col;
    }
  }
  return c;
}
const paddleSprite = writeSprite('paddle.bob', 32, 8, [makePaddle(32)]);
const paddleWideSprite = writeSprite('paddle_wide.bob', 48, 8, [makePaddle(48)]);

// Bola 16x16 con el arte en el núcleo 8x8 (x,y 4..11): la restauración del juego limpia
// exactamente esa caja de 8x8, así que no quedan píxeles de estela fuera de ella.
function makeBall(variant) {
  const S = 16, c = newArt(S, S);
  for (let y = 4; y <= 11; y++) {
    for (let x = 4; x <= 11; x++) {
      const dx = x * 2 - 15, dy = y * 2 - 15; // centro en (7.5, 7.5), unidades de medio px
      const d2 = dx * dx + dy * dy;
      if (d2 > 64) continue; // radio 4 px
      let col;
      if (variant === 0) {
        col = d2 <= 16 ? 31 : (dx + dy <= 0 ? 27 : 15);
      } else {
        col = d2 <= 16 ? 27 : (dx + dy <= 0 ? 26 : 14);
      }
      c[y * S + x] = col;
    }
  }
  return c;
}
// Fragmento 2x2 en nucleo (7..8): comparte hoja con la bola (frame 2) para no pedir otro bloque
// de manifiesto; el juego lo dibuja con un BOB cookie-cut de un job y borra 2x2 con clear_box.
function makeFragment() {
  const S = 16, c = newArt(S, S);
  c[7 * S + 7] = 31;
  c[7 * S + 8] = 27;
  c[8 * S + 7] = 27;
  c[8 * S + 8] = 15;
  return c;
}
const ballSprite = writeSprite('ball.bob', 16, 16, [makeBall(0), makeBall(1), makeFragment()]);

// Power-up: cápsula 12x8 con rombo magenta, 2 frames (brillo).
function makePowerup(variant) {
  const S = 16, c = newArt(S, S);
  for (let y = 4; y <= 11; y++) {
    for (let x = 2; x <= 13; x++) {
      if ((x === 2 || x === 13) && (y === 4 || y === 11)) continue;
      let col = 29;
      if (y === 4 || x === 2) col = variant === 0 ? 27 : 31;
      else if (y === 11 || x === 13) col = 28;
      c[y * S + x] = col;
    }
  }
  const core = [[7, 6], [8, 6], [6, 7], [9, 7], [6, 8], [9, 8], [7, 9], [8, 9]];
  for (const [x, y] of core) put(c, S, S, x, y, 30);
  for (const [x, y] of [[7, 7], [8, 7], [7, 8], [8, 8]]) put(c, S, S, x, y, 31);
  if (variant === 1) {
    put(c, S, S, 4, 6, 31);
    put(c, S, S, 11, 9, 31);
  }
  return c;
}
const powerupSprite = writeSprite('powerup.bob', 16, 16, [makePowerup(0), makePowerup(1)]);

// Logo de título 192x48: "ARKANOID" en fuente 5x7 escalada x4, con degradado oro/naranja,
// contorno violeta, sombra y destellos.
const GLYPHS = {
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  K: ['#...#', '#..#.', '#.#..', '##...', '#.#..', '#..#.', '#...#'],
  N: ['#...#', '##..#', '#.#.#', '#.#.#', '#..##', '#...#', '#...#'],
  O: ['.###.', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  I: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '#####'],
  D: ['####.', '#...#', '#...#', '#...#', '#...#', '#...#', '####.'],
};
function makeLogo() {
  const W = 192, H = 48, c = newArt(W, H);
  const text = 'ARKANOID';
  const scale = 4, adv = 24, startX = 1, startY = 10;
  const grad = [27, 27, 15, 15, 26, 16, 16];
  const main = new Uint8Array(W * H);
  const rows = [];
  for (let gi = 0; gi < text.length; gi++) {
    const g = GLYPHS[text[gi]];
    const gx = startX + gi * adv;
    for (let gy = 0; gy < 7; gy++) {
      for (let gcol = 0; gcol < 5; gcol++) {
        if (g[gy][gcol] !== '#') continue;
        for (let sy = 0; sy < scale; sy++) {
          for (let sx = 0; sx < scale; sx++) {
            const x = gx + gcol * scale + sx;
            const y = startY + gy * scale + sy;
            if (x >= 0 && x < W && y >= 0 && y < H) {
              main[y * W + x] = grad[gy];
            }
          }
        }
      }
    }
  }
  // Sombra desplazada (color 8).
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      if (main[y * W + x] !== 0) {
        put(c, W, H, x + 2, y + 2, 8);
      }
    }
  }
  // Contorno (vecinos de 8 del arte principal) en violeta oscuro 25.
  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      if (main[y * W + x] !== 0) continue;
      let near = false;
      for (let dy = -1; dy <= 1 && !near; dy++) {
        for (let dx = -1; dx <= 1; dx++) {
          const nx = x + dx, ny = y + dy;
          if (nx >= 0 && ny >= 0 && nx < W && ny < H && main[ny * W + nx] !== 0) { near = true; break; }
        }
      }
      if (near && c[y * W + x] === 0) put(c, W, H, x, y, 25);
    }
  }
  // Arte principal.
  for (let i = 0; i < main.length; i++) {
    if (main[i] !== 0) c[i] = main[i];
  }
  // Destellos (estrellas de 4 puntas).
  const star = (sx, sy, col) => {
    put(c, W, H, sx, sy, col);
    put(c, W, H, sx - 1, sy, col);
    put(c, W, H, sx + 1, sy, col);
    put(c, W, H, sx, sy - 1, col);
    put(c, W, H, sx, sy + 1, col);
  };
  star(10, 5, 31);
  star(182, 8, 27);
  star(178, 42, 7);
  star(6, 40, 31);
  return c;
}
const logoSprite = writeSprite('logo.bob', 192, 48, [makeLogo()]);

// --- Fuente 5x7 y sprites de texto (el juego pinta texto con blits 1-job, no con raster CPU) ---
const FONT = {
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  B: ['####.', '#...#', '#...#', '####.', '#...#', '#...#', '####.'],
  C: ['.####', '#....', '#....', '#....', '#....', '#....', '.####'],
  D: ['####.', '#...#', '#...#', '#...#', '#...#', '#...#', '####.'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  F: ['#####', '#....', '#....', '####.', '#....', '#....', '#....'],
  G: ['.####', '#....', '#....', '#.###', '#...#', '#...#', '.####'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  I: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '#####'],
  J: ['..###', '...#.', '...#.', '...#.', '...#.', '#..#.', '.##..'],
  K: ['#...#', '#..#.', '#.#..', '##...', '#.#..', '#..#.', '#...#'],
  L: ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
  M: ['#...#', '##.##', '#.#.#', '#.#.#', '#...#', '#...#', '#...#'],
  N: ['#...#', '##..#', '#.#.#', '#.#.#', '#..##', '#...#', '#...#'],
  O: ['.###.', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  P: ['####.', '#...#', '#...#', '####.', '#....', '#....', '#....'],
  Q: ['.###.', '#...#', '#...#', '#...#', '#.#.#', '#..#.', '.##.#'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  S: ['.####', '#....', '#....', '.###.', '....#', '....#', '####.'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  U: ['#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  V: ['#...#', '#...#', '#...#', '#...#', '#...#', '.#.#.', '..#..'],
  W: ['#...#', '#...#', '#...#', '#.#.#', '#.#.#', '##.##', '#...#'],
  X: ['#...#', '#...#', '.#.#.', '..#..', '.#.#.', '#...#', '#...#'],
  Y: ['#...#', '#...#', '.#.#.', '..#..', '..#..', '..#..', '..#..'],
  Z: ['#####', '....#', '...#.', '..#..', '.#...', '#....', '#####'],
  0: ['.###.', '#...#', '#..##', '#.#.#', '##..#', '#...#', '.###.'],
  1: ['..#..', '.##..', '..#..', '..#..', '..#..', '..#..', '###..'],
  2: ['.###.', '#...#', '....#', '...#.', '..#..', '.#...', '#####'],
  3: ['####.', '....#', '....#', '.###.', '....#', '....#', '####.'],
  4: ['...#.', '..##.', '.#.#.', '#..#.', '#####', '...#.', '...#.'],
  5: ['#####', '#....', '####.', '....#', '....#', '#...#', '.###.'],
  6: ['..##.', '.#...', '#....', '####.', '#...#', '#...#', '.###.'],
  7: ['#####', '....#', '...#.', '..#..', '.#...', '.#...', '.#...'],
  8: ['.###.', '#...#', '#...#', '.###.', '#...#', '#...#', '.###.'],
  9: ['.###.', '#...#', '#...#', '.####', '....#', '...#.', '.##..'],
  '!': ['..#..', '..#..', '..#..', '..#..', '..#..', '.....', '..#..'],
  '-': ['.....', '.....', '.....', '#####', '.....', '.....', '.....'],
  ' ': ['.....', '.....', '.....', '.....', '.....', '.....', '.....'],
};
function drawGlyph(px, msk, W, H, ch, x, y, color, shadow, hide) {
  const g = FONT[ch] || FONT[' '];
  if (shadow !== 0) {
    for (let gy = 0; gy < 7; gy++) {
      for (let gx = 0; gx < 5; gx++) {
        if (g[gy][gx] !== '#') continue;
        const sx = x + gx + 2, sy = y + gy + 1;
        if (sx >= 0 && sx < W && sy >= 0 && sy < H) {
          px[sy * W + sx] = hide ? 0 : shadow;
          msk[sy * W + sx] = 1;
        }
      }
    }
  }
  for (let gy = 0; gy < 7; gy++) {
    for (let gx = 0; gx < 5; gx++) {
      if (g[gy][gx] !== '#') continue;
      const sx = x + gx + 1, sy = y + gy;
      if (sx >= 0 && sx < W && sy >= 0 && sy < H) {
        px[sy * W + sx] = hide ? 0 : color;
        msk[sy * W + sx] = 1;
      }
    }
  }
}
function textFrame(W, H, text, x, y, color, opts = {}) {
  const p = newArt(W, H), m = newArt(W, H);
  const shadow = opts.shadow ?? 0;
  const hide = opts.hide === true;
  for (let i = 0; i < text.length; i++) {
    drawGlyph(p, m, W, H, text[i], x + i * 8, y, color, shadow, hide);
  }
  return { p, m };
}

// Dígitos 0..9 (art 16x8, glifo 8x8 a la izquierda; el juego avanza 8 px por dígito).
const digitFrames = [];
for (let d = 0; d < 10; d++) {
  const p = newArt(16, 8), m = newArt(16, 8);
  // Celda 8x8 opaca en color 0: redibujar un dígito borra el glifo anterior (sin estelas).
  for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) m[y * 16 + x] = 1;
  drawGlyph(p, m, 16, 8, String(d), 0, 0, 31, 0, false);
  digitFrames.push({ p, m });
}
const digitsSprite = writeSprite('digits.bob', 16, 8, digitFrames);

// Etiquetas fijas del HUD (fila 320x8): SCORE en x=16, LV en 160, LIVES en 240.
let hudLabelsSprite;
{
  const p = newArt(320, 8), m = newArt(320, 8);
  const put = (s, x) => {
    for (let i = 0; i < s.length; i++) drawGlyph(p, m, 320, 8, s[i], x + i * 8, 0, 27, 0, false);
  };
  put('SCORE', 16);
  put('LV', 160);
  put('LIVES', 240);
  hudLabelsSprite = writeSprite('hud_labels.bob', 320, 8, [{ p, m }]);
}

// Textos de título/fin (frame común 192x8; contenido alineado a la izquierda dentro del frame).
const TEXT_FRAMES = [
  ['THE AMIGA BRICK BREAKER!', 27, 8, false], // 0 título línea 1
  ['MOUSE OR JOYSTICK!!!', 7, 8, false],      // 1 título línea 2
  ['PRESS FIRE TO START!', 31, 8, false],     // 2 on
  ['PRESS FIRE TO START!', 31, 8, true],      // 3 off (misma máscara, color 0)
  ['GAME OVER!', 30, 8, false],               // 4
  ['BALL LOST - TRY AGAIN!!', 31, 8, false],  // 5
  ['PRESS FIRE TO RETURN', 27, 8, false],     // 6 on
  ['PRESS FIRE TO RETURN', 27, 8, true],      // 7 off
  ['YOU WIN!', 27, 8, false],                 // 8
  ['ALL LEVELS CLEAR', 31, 8, false],         // 9
  ['SCORE', 27, 8, false],                    // 10 rótulo marcador en game over
  ['HI', 27, 8, false],                       // 11 etiqueta de récord en título
];
const textsSprite = writeSprite(
  'texts.bob',
  192,
  8,
  TEXT_FRAMES.map(([t, c, sh, hide]) => textFrame(192, 8, t, 0, 0, c, { shadow: sh, hide })),
);

// --- Banco de tiles 16x16 x 5 planos (11 tiles: 0 vacío, 1..10 = frames de ladrillo) ----------
const TILE_STRIDE_WORDS = 80; // 16 filas x 5 planos x 1 palabra/fila
const bank = new Uint16Array(11 * TILE_STRIDE_WORDS);
for (let t = 0; t < 11; t++) {
  const frame = brickFrames[t];
  for (let r = 0; r < 16; r++) {
    for (let p = 0; p < PLANES; p++) {
      let word = 0;
      for (let b = 0; b < 16; b++) {
        const v = frame[r * 16 + b];
        if ((v >> p) & 1) word |= 0x8000 >> b;
      }
      bank[t * TILE_STRIDE_WORDS + r * PLANES + p] = word;
    }
  }
}
writeBe16('bricks.bank.dat', bank);

// --- Mapas de los 3 niveles apilados (18x30 celdas: filas 0..9 nivel 1, 10..19 nivel 2, 20..29 nivel 3) ---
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
    m[4][c] = (c >= 4 && c <= 13) ? 1 : 0;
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
const levels = [...level1(), ...level2(), ...level3()];
const cells = [];
for (let r = 0; r < 30; r++) {
  for (let c = 0; c < COLS; c++) cells.push(levels[r][c]);
}
writeBe16('levels.map.dat', cells);

// --- SFX PCM8 con signo (múltiplo de 4 B; pico <= floor(127/2) = 63 para voices=2) -------------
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

console.log(`[700_arkanoid] assets generados en ${path.relative(ROOT, OUT)}`);
console.log(JSON.stringify({
  bricks: bricksSprite,
  paddle: paddleSprite,
  paddle_wide: paddleWideSprite,
  ball: ballSprite,
  powerup: powerupSprite,
  logo: logoSprite,
  digits: digitsSprite,
  hud_labels: hudLabelsSprite,
  texts: textsSprite,
}, null, 2));
