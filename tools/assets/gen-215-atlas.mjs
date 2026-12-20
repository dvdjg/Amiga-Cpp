#!/usr/bin/env node
// Genera el tilemap propio de la demo 215 en demos/techniques/amiga/playfield/215_asset_tilemap_scroll/assets/.
// Los blobs son propios de la demo (no se copian de otro juego); comparten el terreno coherente de 216.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { buildDemoTerrain } from './demo-terrain.mjs';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const out = path.join(root, 'demos/techniques/amiga/playfield/215_asset_tilemap_scroll/assets');
fs.mkdirSync(out, { recursive: true });
const terrain = buildDemoTerrain();
fs.writeFileSync(path.join(out, 'atlas_bank.dat'), terrain.bank);
fs.writeFileSync(path.join(out, 'atlas_tiles.dat'), terrain.map);
fs.writeFileSync(path.join(out, 'atlas_palette.dat'), terrain.palette);
console.log('[215-atlas] generado');
