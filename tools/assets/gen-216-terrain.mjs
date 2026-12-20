#!/usr/bin/env node
// Genera el tilemap propio de la demo 216 en out/assets/playfield-216/.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { buildDemoTerrain } from './demo-terrain.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const out = path.join(root, 'out/assets/playfield-216');
fs.mkdirSync(out, { recursive: true });
const terrain = buildDemoTerrain();
fs.writeFileSync(path.join(out, 'terrain.bank'), terrain.bank);
fs.writeFileSync(path.join(out, 'terrain.ids'), terrain.map);
fs.writeFileSync(path.join(out, 'terrain.palette'), terrain.palette);
console.log('[216-terrain] generado en ' + out);
