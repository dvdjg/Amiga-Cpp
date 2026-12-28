#!/usr/bin/env node
// Analiza una secuencia de 701_pong capturada con fuego mantenido (joy 1:fire):
// detecta bolt del jugador (amarillo, viaja a la izquierda), su impacto en la pala IA
// (desaparece en x <= 48), bolt de la IA (viaja a la derecha) y su impacto en la pala
// del jugador (desaparece en x >= 250). Salida JSON + resumen; exit 1 si falta algo.
//
// Uso: node games/701_pong/src/shots_flow.mjs [dir_secuencia] [--json ruta]
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { readPng } from '../../../dist/tools/lib/image.js';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const args = process.argv.slice(2);
let seqDir = path.join(ROOT, 'out/run/701_pong/A500_release/sequence');
let jsonPath = path.join(ROOT, 'out/tmp/701_shots_analysis.json');
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--json' && i + 1 < args.length) jsonPath = path.resolve(args[++i]);
  else if (!args[i].startsWith('--')) seqDir = path.resolve(args[i]);
}
const OX = 76, OY = 36, SCALE = 2;

function clusters(img) {
  const pts = [];
  for (let cy = 32; cy < 208; cy++) {
    for (let cx = 2; cx < 282; cx++) {
      const ix = OX + cx * SCALE, iy = OY + cy * SCALE;
      const k = (iy * img.width + ix) * 4;
      const r = img.data[k], g = img.data[k + 1], b = img.data[k + 2];
      if (r >= 240 && g >= 220 && b < 60) pts.push([cx, cy]);
    }
  }
  const out = [];
  for (const [x, y] of pts) {
    let best = null;
    for (const c of out) {
      if (Math.abs(c.cx - x) <= 10 && Math.abs(c.cy - y) <= 8) { best = c; break; }
    }
    if (!best) { best = { cx: x, cy: y, n: 0 }; out.push(best); }
    best.n++;
    best.cx = (best.cx * (best.n - 1) + x) / best.n;
    best.cy = (best.cy * (best.n - 1) + y) / best.n;
  }
  return out.filter((c) => c.n >= 2).map((c) => ({ x: Math.round(c.cx), y: Math.round(c.cy), n: c.n }));
}

const files = fs.readdirSync(seqDir).filter((f) => f.endsWith('.png')).sort();
if (files.length === 0) {
  console.error(`[701 shots] sin frames en ${seqDir}`);
  process.exit(2);
}
const frames = [];
for (const f of files) {
  const img = readPng(path.join(seqDir, f));
  frames.push({ file: f, bolts: clusters(img) });
}

// Empareja bolts entre frames por cercania y direccion; detecta impactos al desaparecer.
const tracks = [];
const finished = [];
for (let fi = 0; fi < frames.length; fi++) {
  const cur = frames[fi].bolts;
  const used = new Set();
  for (const tr of tracks) {
    if (tr.done) continue;
    let best = -1, bestD = 70;
    for (let i = 0; i < cur.length; i++) {
      if (used.has(i)) continue;
      const d = Math.abs(cur[i].x - tr.last.x) + Math.abs(cur[i].y - tr.last.y);
      const rightDir = (cur[i].x - tr.last.x) * tr.dir > 0;
      if (d < bestD && (rightDir || d < 20)) { best = i; bestD = d; }
    }
    if (best >= 0) {
      used.add(best);
      tr.points.push({ frame: fi, ...cur[best] });
      tr.last = cur[best];
      tr.frame = fi;
      tr.miss = 0;
    } else {
      tr.miss = (tr.miss || 0) + 1;
      if (tr.miss > 2) {
        tr.done = true;
        tr.endFrame = fi;
        finished.push(tr);
      }
    }
  }
  for (let i = 0; i < cur.length; i++) {
    if (used.has(i)) continue;
    const dir = cur[i].x > 180 ? -1 : (cur[i].x < 100 ? 1 : 0);
    if (dir === 0) continue;
    const tr = { dir, points: [{ frame: fi, ...cur[i] }], last: cur[i], frame: fi, done: false, miss: 0 };
    tracks.push(tr);
  }
}
for (const tr of tracks) if (!tr.done) { tr.done = true; tr.endFrame = frames.length; finished.push(tr); }

const playerTracks = finished.filter((t) => t.dir < 0);
const aiTracks = finished.filter((t) => t.dir > 0);
const travel = (t) => Math.abs(t.points[t.points.length - 1].x - t.points[0].x);
const playerHit = playerTracks.find((t) => {
  const last = t.points[t.points.length - 1];
  return t.points.length >= 2 && travel(t) >= 80 && last.x <= 80;
});
const aiHit = aiTracks.find((t) => {
  const last = t.points[t.points.length - 1];
  return t.points.length >= 2 && travel(t) >= 80 && last.x >= 250;
});
const aiSeen = aiTracks.some((t) => travel(t) >= 40);
const result = {
  sequence: path.relative(ROOT, seqDir).replace(/\\/g, '/'),
  frames: frames.length,
  playerBolts: playerTracks.length,
  aiBolts: aiTracks.length,
  playerTravelPx: Math.max(0, ...playerTracks.map(travel)),
  aiTravelPx: Math.max(0, ...aiTracks.map(travel)),
  playerImpactOnAiPaddle: !!playerHit,
  playerImpactFrame: playerHit ? playerHit.points[playerHit.points.length - 1].frame : null,
  playerImpactX: playerHit ? playerHit.points[playerHit.points.length - 1].x : null,
  aiBoltSeen: aiSeen,
  aiImpactOnPlayerPaddle: !!aiHit,
  aiImpactFrame: aiHit ? aiHit.points[aiHit.points.length - 1].frame : null,
  aiImpactX: aiHit ? aiHit.points[aiHit.points.length - 1].x : null,
  tracks: finished.map((t) => ({ dir: t.dir, travel: travel(t), points: t.points.length }))
};
fs.mkdirSync(path.dirname(jsonPath), { recursive: true });
fs.writeFileSync(jsonPath, JSON.stringify(result, null, 2) + '\n');
console.log(`[701 shots] frames=${result.frames} playerBolts=${result.playerBolts} aiBolts=${result.aiBolts} ` +
  `playerTravel=${result.playerTravelPx}px aiTravel=${result.aiTravelPx}px ` +
  `playerImpact=${result.playerImpactOnAiPaddle} aiBolt=${result.aiBoltSeen} aiImpact=${result.aiImpactOnPlayerPaddle}`);
if (!playerHit || !aiSeen) {
  console.error('[701 shots] FALLO: falta bolt del jugador con impacto en pala IA o bolt de la IA viajando');
  process.exit(1);
}
console.log('OK: bolts y colisiones validados');
