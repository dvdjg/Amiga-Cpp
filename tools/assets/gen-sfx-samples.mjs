#!/usr/bin/env node
// Genera las muestras SFX PCM8 de 500 Caverna (deterministas, sin dependencias).
//
// Contrato del mixer (`docs/engine/architecture/AUDIO_MIXER.md`):
//   - PCM 8 bits con signo (rango -128..127), mono;
//   - longitud múltiplo de 4 bytes;
//   - pico <= floor(127 / voices) para que `voices` instancias simultáneas no saturen.
//
// Uso: node tools/assets/gen-sfx-samples.mjs [dir_salida]
//   Por defecto: games/500_caverna/assets
//
// Las muestras se versionan como assets fuente del juego; este script es la fuente
// determinista que las reproduce (mismo contenido byte a byte).

import * as fs from 'fs';
import * as path from 'path';
import { fileURLToPath } from 'url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '../..');
const OUT_DIR = path.resolve(process.cwd(), process.argv[2] || path.join(ROOT, 'games/500_caverna/assets'));

/** Sintetiza una muestra: `fn(i, n)` devuelve un valor en [-1, 1]; se escala a `peak`. */
function synth(len, peak, fn) {
  if (len <= 0 || len % 4 !== 0) throw new Error(`longitud inválida: ${len} (múltiplo de 4)`);
  const out = new Uint8Array(len);
  for (let i = 0; i < len; i++) {
    let v = Math.max(-1, Math.min(1, fn(i, len)));
    let s = Math.round(v * peak);
    if (s > peak) s = peak;
    if (s < -peak) s = -peak;
    out[i] = s & 0xff;
  }
  return out;
}

// Salto: barrido ascendente 220 -> 660 Hz, onda triangular suave con caída.
function jumpSample(len = 1200, peak = 28) {
  const f0 = 220, f1 = 660;
  return synth(len, peak, (i, n) => {
    const t = i / n;
    const f = f0 + (f1 - f0) * t;
    const phase = (2 * f * i) / 8000; // ~8 kHz de referencia del generador
    const tri = 2 * Math.abs(2 * (phase - Math.floor(phase + 0.5))) - 1;
    return tri * (1 - t) * (t < 0.04 ? t / 0.04 : 1);
  });
}

// Disparo: zap descendente 900 -> 240 Hz con ruido de ataque muy corto.
function shotSample(len = 800, peak = 26) {
  const f0 = 900, f1 = 240;
  let seed = 0x1234;
  return synth(len, peak, (i, n) => {
    const t = i / n;
    const f = f0 + (f1 - f0) * t;
    const phase = (2 * f * i) / 8000;
    const sq = Math.sin(phase * Math.PI * 2) >= 0 ? 1 : -1;
    seed = (seed * 1103515245 + 12345) & 0x7fffffff;
    const noise = ((seed >> 16) & 0xff) / 128 - 1;
    const env = Math.pow(1 - t, 1.6);
    return (sq * 0.8 + noise * (t < 0.08 ? 0.5 : 0.05)) * env;
  });
}

// Impacto: ráfaga de ruido con caída rápida (golpe).
function hitSample(len = 1000, peak = 30) {
  let seed = 0x5eed;
  return synth(len, peak, (i, n) => {
    const t = i / n;
    seed = (seed * 1103515245 + 12345) & 0x7fffffff;
    const noise = ((seed >> 16) & 0xff) / 128 - 1;
    const thump = Math.sin((2 * 110 * i) / 8000 * Math.PI * 2) * 0.5;
    return (noise * 0.75 + thump) * Math.pow(1 - t, 2.2);
  });
}

fs.mkdirSync(OUT_DIR, { recursive: true });
const files = {
  'jump.raw': jumpSample(),
  'shot.raw': shotSample(),
  'hit.raw': hitSample(),
};
for (const [name, data] of Object.entries(files)) {
  const p = path.join(OUT_DIR, name);
  fs.writeFileSync(p, Buffer.from(data));
  const peak = data.reduce((m, b) => Math.max(m, Math.abs(b > 127 ? b - 256 : b)), 0);
  console.log(`[gen-sfx-samples] ${path.relative(ROOT, p)}: ${data.length} B, pico ${peak}`);
}
