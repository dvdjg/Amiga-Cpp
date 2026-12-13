// Gate de secuencia para 500 Caverna: cada frame debe aportar cambios y no puede
// haber un frame vacío/congelado. Uso: node animation-gate.mjs <directorio_sequence>
import fs from 'node:fs';
import path from 'node:path';
import { PNG } from 'pngjs';

const dir = process.argv[2];
if (!dir) {
  console.error('uso: animation-gate.mjs <directorio_sequence>');
  process.exit(2);
}
const files = fs.readdirSync(dir).filter((f) => /^frame_\d+\.png$/.test(f)).sort();
if (files.length < 2) {
  console.error(`[animation-gate] frames insuficientes en ${dir}`);
  process.exit(1);
}
let failed = 0;
let previous = null;
for (let fi = 0; fi < files.length; ++fi) {
  const img = PNG.sync.read(fs.readFileSync(path.join(dir, files[fi])));
  const pixels = img.width * img.height;
  let nonBlack = 0;
  for (let i = 0; i < img.data.length; i += 4) {
    if (img.data[i] || img.data[i + 1] || img.data[i + 2]) ++nonBlack;
  }
  if (nonBlack < pixels / 100) {
    console.error(`[animation-gate] ${files[fi]}: frame casi vacío (${nonBlack}/${pixels})`);
    ++failed;
  }
  if (previous && previous.width === img.width && previous.height === img.height) {
    let changed = 0;
    for (let i = 0; i < img.data.length; i += 4) {
      if (previous.data[i] !== img.data[i] || previous.data[i + 1] !== img.data[i + 1] ||
          previous.data[i + 2] !== img.data[i + 2]) ++changed;
    }
    if (changed === 0) {
      console.error(`[animation-gate] ${files[fi - 1]} -> ${files[fi]}: frame congelado`);
      ++failed;
    } else {
      console.log(`[animation-gate] ${files[fi - 1]} -> ${files[fi]}: ${changed} px`);
    }
  }
  previous = img;
}
if (failed !== 0) {
  console.error(`[animation-gate] FAIL (${failed})`);
  process.exit(1);
}
console.log(`[animation-gate] OK: ${files.length} frames con cambio entre todos los pares.`);
