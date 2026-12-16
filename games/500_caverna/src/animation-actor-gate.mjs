// Gate del actor animado aislado: la variante de Caverna congela escena y
// actores; cualquier cambio entre frames solo puede venir del enemigo 0, que usa
// `graphics::Animation`. Se exige al menos un par con cambio real y ningún frame
// vacío. Uso: node animation-actor-gate.mjs <directorio_sequence>
import fs from 'node:fs';
import path from 'node:path';
import { PNG } from 'pngjs';

const dir = process.argv[2];
if (!dir) {
  console.error('uso: animation-actor-gate.mjs <directorio_sequence>');
  process.exit(2);
}
const files = fs.readdirSync(dir).filter((f) => /^frame_\d+\.png$/.test(f)).sort();
if (files.length < 2) {
  console.error(`[animation-actor-gate] frames insuficientes en ${dir}`);
  process.exit(1);
}
let previous = null;
let changedPairs = 0;
let failed = 0;
for (const file of files) {
  const img = PNG.sync.read(fs.readFileSync(path.join(dir, file)));
  const pixels = img.width * img.height;
  let nonBlack = 0;
  for (let i = 0; i < img.data.length; i += 4) {
    if (img.data[i] || img.data[i + 1] || img.data[i + 2]) ++nonBlack;
  }
  if (nonBlack < pixels / 100) {
    console.error(`[animation-actor-gate] ${file}: frame casi vacío (${nonBlack}/${pixels})`);
    ++failed;
  }
  if (previous && previous.width === img.width && previous.height === img.height) {
    let changed = 0;
    for (let i = 0; i < img.data.length; i += 4) {
      if (previous.data[i] !== img.data[i] || previous.data[i + 1] !== img.data[i + 1] ||
          previous.data[i + 2] !== img.data[i + 2]) ++changed;
    }
    if (changed > 0) {
      ++changedPairs;
      console.log(`[animation-actor-gate] ${file}: actor cambió ${changed} px`);
    }
  }
  previous = img;
}
if (changedPairs < 2 || failed !== 0) {
  console.error(`[animation-actor-gate] FAIL (pares con cambio=${changedPairs}, vacíos=${failed})`);
  process.exit(1);
}
console.log(`[animation-actor-gate] OK: ${changedPairs} pares cambian solo por el actor animado.`);
