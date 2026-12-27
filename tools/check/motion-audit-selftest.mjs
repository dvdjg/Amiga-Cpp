// Selftest determinista de tools/analyze/motion-audit.mjs.
// Genera secuencias sintéticas en un directorio temporal (sin tocar el repo):
//   1) bola que rebota en el borde izquierdo -> PASS;
//   2) bola pegada al borde -> FAIL (atasco/borde/rebote);
//   3) escena estática -> FAIL (sin movimiento).
// Uso: node tools/check/motion-audit-selftest.mjs
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { createImage, savePng, setPixel } from '../../dist/tools/lib/image.js';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const TOOL = path.join(ROOT, 'tools/analyze/motion-audit.mjs');
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'motion-selftest-'));
function seq(name, xs) {
	const dir = path.join(tmp, name);
	fs.mkdirSync(dir);
	xs.forEach((x, i) => {
		const img = createImage(320, 256, [10, 10, 30]);
		for (let dy = 0; dy < 8; dy++) for (let dx = 0; dx < 8; dx++) setPixel(img, x + dx, 120 + dy, 255, 0, 0);
		savePng(img, path.join(dir, `frame_${String(i).padStart(3, '0')}.png`));
	});
	return dir;
}
const base = {
	min_frames: 4, require_motion: true, max_duplicate_pairs: 0, min_changed_pairs: 2, min_changed_ratio: 0.0001,
	tracks: [{
		name: 'ball', colors: ['#ff0000'], tolerance: 8, roi: [0, 0, 320, 256],
		min_pixels: 8, max_pixels: 80, max_bbox: 12, pick: 'nearest',
		expect: {
			min_visible_frames: 4, min_total_travel_px: 20, max_step_px: 90,
			stuck_px: 1, max_stuck_frames: 1,
			edge: { left: 30, right: 290, max_consecutive: 1 },
			bounces: [{ axis: 'x', side: 'any', left: 30, right: 290, min_reversal_px: 4, min_count: 1 }],
		},
	}],
};
const spec = path.join(tmp, 'spec.json');
fs.writeFileSync(spec, JSON.stringify(base));
function run(name, xs) {
	const dir = seq(name, xs);
	const r = spawnSync(process.execPath, [TOOL, dir, '--spec', spec], { encoding: 'utf8' });
	return { status: r.status, out: (r.stdout || '').trim().split(/\n/).pop() || '' };
}
const good = run('good', [100, 40, 14, 70, 110]);
const stuck = run('stuck', [14, 14, 14, 14]);
const still = run('still', [150, 150, 150, 150, 150]);
fs.rmSync(tmp, { recursive: true, force: true });
if (good.status !== 0 || stuck.status === 0 || still.status === 0) {
	console.error('[motion-audit-selftest] FALLO', JSON.stringify({ good, stuck, still }));
	process.exit(1);
}
console.log(`[motion-audit-selftest] OK: rebote=PASS, atasco=FAIL, estática=FAIL (${good.out.replace('[motion-audit] ', '')})`);
