#!/usr/bin/env node
// ---------------------------------------------------------------------------
// Auditoría DINÁMICA de una secuencia de frames (cuantitativa + Ollama local).
//
// Capas:
//   1. Cuantitativa (siempre): diff por pares dentro de `content` (duplicados,
//      cambio mínimo, salto de contenido) y seguimiento de entidades por color
//      conectado (`tracks`): visibilidad, recorrido, saltos, atasco y rebotes.
//   2. Semántica local (`--ollama`): una hoja de contacto etiquetada en orden
//      temporal -> UNA llamada al VLM local pidiendo JSON corto. Cero tokens de
//      nube; el informe crudo queda en `motion-vlm.md`. Con `--require-vlm` un
//      veredicto incoherente/atascado/inválido hace fallar la auditoría.
//
// Uso:
//   node tools/analyze/motion-audit.mjs <dir_seq> [--spec vision-dynamics.json]
//        [--out-dir dir] [--json] [--ollama] [--require-vlm] [--model m]
//        [--vlm-frames N]
//
// El spec `vision-dynamics.json` vive en la carpeta de la demo/juego. Si no se
// pasa `--spec`, solo se aplican las comprobaciones globales por defecto.
// Esquema (todas las claves opcionales salvo las que se indiquen):
//   content: { x, y, scale, width, height }       (encuadre del framebuffer en el PNG)
//   diff_threshold: N                              (umbral por canal, def. 24)
//   min_frames, require_motion, min_changed_pairs, max_duplicate_pairs,
//   min_changed_ratio, min_max_changed_ratio       (comprobaciones globales)
//   scroll: { axis: "x"|"y", roi: [x,y,w,h], max_shift_px, min_shift_px,
//             min_moving_pairs, direction: "left"|"right"|"any" }  (movimiento global)
//   tracks: [{
//     name, colors: ["#RRGGBB", ...] | color | background: "#RRGGBB",
//     background_bands: [...], band_height, tolerance,
//     roi: [x, y, w, h], min_pixels, max_pixels, max_bbox,
//     min_width, max_width, min_height, max_height, pick, max_jump_px,
//     expect: { min_visible_frames, min_total_travel_px, max_step_px,
//               stuck_px, max_stuck_frames, min_width_px, max_width_px,
//               edge: { left, right, max_consecutive },
//               bounces: [{ axis, side, left, right, min_reversal_px, min_count }] }
//   }]
//   allow_no_tracks: true                         (movimiento global + VLM sin track)
//   ollama: { expect, expect_bounce: bool }        (pista corta para el VLM local)
// ---------------------------------------------------------------------------
import fs from 'node:fs';
import path from 'node:path';
import { spawn } from 'node:child_process';
import { readPng, createImage, savePng, pixel, setPixel, drawText } from '../../dist/tools/lib/image.js';

const argv = process.argv.slice(2);
const positional = [];
let specPath = '';
let outDirArg = '';
let asJson = false;
let useOllama = false;
let requireVlm = false;
let model = 'qwen3-vl:8b-instruct-q8_0';
let vlmFrames = 6;
for (let i = 0; i < argv.length; ++i) {
	const a = argv[i];
	if (a === '--spec') specPath = argv[++i];
	else if (a === '--out-dir') outDirArg = argv[++i];
	else if (a === '--json') asJson = true;
	else if (a === '--ollama') useOllama = true;
	else if (a === '--require-vlm') { useOllama = true; requireVlm = true; }
	else if (a === '--model') model = argv[++i];
	else if (a === '--vlm-frames') vlmFrames = Math.max(2, parseInt(argv[++i], 10));
	else if (a === '-h' || a === '--help') {
		console.log('uso: node tools/analyze/motion-audit.mjs <dir_seq> [--spec vision-dynamics.json] [--out-dir dir] [--json] [--ollama] [--require-vlm] [--model m] [--vlm-frames N]');
		process.exit(0);
	} else positional.push(a);
}
const seqDir = positional[0];
if (!seqDir || !fs.existsSync(seqDir)) {
	console.error('motion-audit: falta <dir_seq> existente');
	process.exit(2);
}
let spec = {};
if (specPath) {
	if (!fs.existsSync(specPath)) {
		console.error(`motion-audit: no existe el spec ${specPath}`);
		process.exit(2);
	}
	spec = JSON.parse(fs.readFileSync(specPath, 'utf8'));
}

const parseColor = (s) => {
	const m = String(s).trim().match(/^#?([0-9a-fA-F]{6})$/);
	if (!m) {
		console.error(`motion-audit: color inválido '${s}' (usa #RRGGBB)`);
		process.exit(2);
	}
	const v = parseInt(m[1], 16);
	return [(v >> 16) & 255, (v >> 8) & 255, v & 255];
};
const files = fs.readdirSync(seqDir).filter((f) => /^frame_\d+(?:_f\d+)?\.png$/.test(f)).sort();
const frames = files.map((f) => ({ name: f, img: readPng(path.join(seqDir, f)) }));
const outDir = path.resolve(outDirArg || seqDir);
fs.mkdirSync(outDir, { recursive: true });
const failures = [];
const fail = (msg) => { failures.push(msg); };

const first = frames[0]?.img;
const content = Object.assign(
	{ x: 0, y: 0, scale: 1, width: first?.width ?? 0, height: first?.height ?? 0 },
	spec.content || {},
);
const toImageRect = ([rx, ry, rw, rh]) => ({
	x0: Math.max(0, Math.round(content.x + rx * content.scale)),
	y0: Math.max(0, Math.round(content.y + ry * content.scale)),
	x1: Math.min(first?.width ?? 0, Math.round(content.x + (rx + rw) * content.scale)),
	y1: Math.min(first?.height ?? 0, Math.round(content.y + (ry + rh) * content.scale)),
});

// ---- 1. Métricas globales de cambio entre pares --------------------------------
const diffThreshold = spec.diff_threshold ?? 24;
const roi = toImageRect([0, 0, content.width, content.height]);
const minFrames = spec.min_frames ?? 2;
if (frames.length < minFrames) fail(`secuencia con ${frames.length} frames; mínimo ${minFrames}`);
const pairs = [];
for (let i = 1; i < frames.length; ++i) {
	const a = frames[i - 1].img;
	const b = frames[i].img;
	if (a.width !== b.width || a.height !== b.height) {
		pairs.push({ from: frames[i - 1].name, to: frames[i].name, changedPixels: -1, changedRatio: 0, meanDiff: 999, bbox: null });
		continue;
	}
	let changed = 0, sum = 0, total = 0;
	let bx0 = 1e9, by0 = 1e9, bx1 = -1, by1 = -1;
	for (let y = roi.y0; y < roi.y1; ++y) {
		for (let x = roi.x0; x < roi.x1; ++x) {
			const i4 = (y * a.width + x) * 4;
			const d = Math.max(
				Math.abs(a.data[i4] - b.data[i4]),
				Math.abs(a.data[i4 + 1] - b.data[i4 + 1]),
				Math.abs(a.data[i4 + 2] - b.data[i4 + 2]),
			);
			sum += d;
			++total;
			if (d > diffThreshold) {
				++changed;
				if (x < bx0) bx0 = x;
				if (y < by0) by0 = y;
				if (x > bx1) bx1 = x;
				if (y > by1) by1 = y;
			}
		}
	}
	pairs.push({
		from: frames[i - 1].name,
		to: frames[i].name,
		changedPixels: changed,
		changedRatio: total ? changed / total : 0,
		meanDiff: total ? sum / total : 0,
		bbox: changed ? [bx0, by0, bx1 - bx0 + 1, by1 - by0 + 1] : null,
	});
}
const duplicatePairs = pairs.filter((p) => p.changedPixels === 0).length;
const changedPairs = pairs.filter((p) => p.changedPixels > 0).length;
const maxChangedRatio = pairs.reduce((m, p) => Math.max(m, p.changedRatio), 0);
const maxDuplicatePairs = spec.max_duplicate_pairs ?? (spec.require_motion === false ? pairs.length : 0);
const requireMotion = spec.require_motion !== false;
const minChangedPairs = spec.min_changed_pairs ?? (requireMotion ? 1 : 0);
if (duplicatePairs > maxDuplicatePairs) fail(`pares duplicados ${duplicatePairs} > ${maxDuplicatePairs} (escena/captura estática)`);
if (changedPairs < minChangedPairs) fail(`pares con cambio ${changedPairs} < ${minChangedPairs}`);
const minChangedRatio = spec.min_changed_ratio ?? (requireMotion ? 0.00005 : 0);
if (changedPairs > 0 && maxChangedRatio < minChangedRatio) {
	fail(`cambio máximo por par ${(maxChangedRatio * 100).toFixed(3)}% < ${(minChangedRatio * 100).toFixed(3)}%`);
}
if (spec.min_max_changed_ratio !== undefined && maxChangedRatio < spec.min_max_changed_ratio) {
	fail(`cambio máximo por par ${(maxChangedRatio * 100).toFixed(3)}% < ${(spec.min_max_changed_ratio * 100).toFixed(3)}% (sin transición de contenido)`);
}

// ---- 1b. Movimiento global de scroll (correlación de bloques en ROI) -----------
let scrollResult = null;
if (spec.scroll) {
	const sc = spec.scroll;
	const axis = sc.axis || 'x';
	const sRoi = sc.roi ? toImageRect(sc.roi) : roi;
	const maxShift = sc.max_shift_px ?? 24;
	const minShift = sc.min_shift_px ?? 1;
	const minMoving = sc.min_moving_pairs ?? 1;
	const direction = sc.direction || 'any';
	const step = Math.max(1, Math.round(sc.sample_step_px ?? 2));
	const sampleGrid = (img) => {
		const cells = [];
		for (let gy = 0; gy < content.height; gy += step) {
			for (let gx = 0; gx < content.width; gx += step) {
				const px = Math.round(content.x + (gx + 0.5) * content.scale);
				const py = Math.round(content.y + (gy + 0.5) * content.scale);
				if (px < sRoi.x0 || px >= sRoi.x1 || py < sRoi.y0 || py >= sRoi.y1) continue;
				const i4 = (py * img.width + px) * 4;
				cells.push({ gx, gy, l: 0.299 * img.data[i4] + 0.587 * img.data[i4 + 1] + 0.114 * img.data[i4 + 2] });
			}
		}
		return cells;
	};
	const grids = frames.map((fr) => sampleGrid(fr.img));
	const shifts = [];
	for (let i = 1; i < frames.length; ++i) {
		const b = grids[i];
		const gridIndex = new Map(b.map((c) => [`${c.gx},${c.gy}`, c.l]));
		let bestD = 0, bestErr = Infinity;
		for (let d = -maxShift; d <= maxShift; ++d) {
			let err = 0, n = 0;
			for (const c of grids[i - 1]) {
				const nx = axis === 'x' ? c.gx + d : c.gx;
				const ny = axis === 'y' ? c.gy + d : c.gy;
				const val = gridIndex.get(`${nx},${ny}`);
				if (val === undefined) continue;
				err += Math.abs(c.l - val);
				++n;
			}
			if (n < 8) continue;
			const mean = err / n;
			if (mean < bestErr) { bestErr = mean; bestD = d; }
		}
		shifts.push(bestD);
	}
	const moving = shifts.filter((s) => Math.abs(s) >= minShift);
	if (moving.length < minMoving) fail(`scroll ${axis}: pares con desplazamiento >=${minShift}px ${moving.length} < ${minMoving} (shifts ${shifts.join(',')})`);
	if (direction !== 'any') {
		const wantSign = (direction === 'right' || direction === 'down') ? 1 : -1;
		if (!moving.every((s) => Math.sign(s) === wantSign)) {
			fail(`scroll ${axis}: dirección esperada ${direction}, shifts ${shifts.join(',')}`);
		}
	}
	scrollResult = { axis, shifts, moving_pairs: moving.length };
}

// ---- 2. Seguimiento de entidades por color -------------------------------------
const trackResults = [];
for (const track of spec.tracks || []) {
	const name = track.name || 'track';
	const cols = (track.colors || (track.color ? [track.color] : [])).map(parseColor);
	const bgColor = track.background ? parseColor(track.background) : null;
	const bgBands = Array.isArray(track.background_bands) ? track.background_bands.map(parseColor) : null;
	if (cols.length === 0 && !bgColor && !bgBands) { fail(`${name}: sin colors/color/background en el spec`); continue; }
	const tol = track.tolerance ?? 8;
	const bgBandH = track.band_height ?? 8;
	const tRoi = track.roi ? toImageRect(track.roi) : roi;
	const minPixels = track.min_pixels ?? 1;
	const maxPixels = track.max_pixels ?? 1e9;
	const maxBBox = track.max_bbox ?? 1e9;
	const minW = track.min_width ?? 0;
	const maxW = track.max_width ?? 1e9;
	const minH = track.min_height ?? 0;
	const maxH = track.max_height ?? 1e9;
	const maxJumpPick = track.max_jump_px ?? track.expect?.max_step_px ?? Infinity;
	const scale = content.scale || 1;
	const observations = [];
	let prev = null;
	for (const fr of frames) {
		const img = fr.img;
		const mask = new Uint8Array(img.width * img.height);
		const bgForRow = new Map();
		const bgAtImageY = (y) => {
			if (bgForRow.has(y)) return bgForRow.get(y);
			let c = bgColor;
			if (bgBands) {
				const gy = (y + 0.5 - content.y) / scale;
				const bi = Math.max(0, Math.min(bgBands.length - 1, Math.floor(gy / bgBandH)));
				c = bgBands[bi];
			}
			bgForRow.set(y, c);
			return c;
		};
		for (let y = tRoi.y0; y < tRoi.y1; ++y) {
			const bg = (bgColor || bgBands) ? bgAtImageY(y) : null;
			for (let x = tRoi.x0; x < tRoi.x1; ++x) {
				const i4 = (y * img.width + x) * 4;
				let hit = false;
				if (bg) {
					hit = Math.abs(img.data[i4] - bg[0]) > tol ||
					      Math.abs(img.data[i4 + 1] - bg[1]) > tol ||
					      Math.abs(img.data[i4 + 2] - bg[2]) > tol;
				} else {
					for (const c of cols) {
						if (Math.abs(img.data[i4] - c[0]) <= tol &&
						    Math.abs(img.data[i4 + 1] - c[1]) <= tol &&
						    Math.abs(img.data[i4 + 2] - c[2]) <= tol) { hit = true; break; }
					}
				}
				if (hit) mask[y * img.width + x] = 1;
			}
		}
		const visited = new Uint8Array(img.width * img.height);
		const comps = [];
		const stack = [];
		for (let y = tRoi.y0; y < tRoi.y1; ++y) {
			for (let x = tRoi.x0; x < tRoi.x1; ++x) {
				const idx = y * img.width + x;
				if (!mask[idx] || visited[idx]) continue;
				visited[idx] = 1;
				stack.length = 0;
				stack.push(idx);
				let mp = 0, sx = 0, sy = 0;
				let x0 = x, x1 = x, y0 = y, y1 = y;
				while (stack.length) {
					const q = stack.pop();
					const qy = Math.floor(q / img.width);
					const qx = q - qy * img.width;
					++mp; sx += qx; sy += qy;
					if (qx < x0) x0 = qx;
					if (qx > x1) x1 = qx;
					if (qy < y0) y0 = qy;
					if (qy > y1) y1 = qy;
					if (qx > 0) { const k = q - 1; if (mask[k] && !visited[k]) { visited[k] = 1; stack.push(k); } }
					if (qx + 1 < img.width) { const k = q + 1; if (mask[k] && !visited[k]) { visited[k] = 1; stack.push(k); } }
					if (qy > 0) { const k = q - img.width; if (mask[k] && !visited[k]) { visited[k] = 1; stack.push(k); } }
					if (qy + 1 < img.height) { const k = q + img.width; if (mask[k] && !visited[k]) { visited[k] = 1; stack.push(k); } }
				}
				const bw = (x1 - x0 + 1) / scale;
				const bh = (y1 - y0 + 1) / scale;
				if (mp >= minPixels && mp <= maxPixels && bw <= maxBBox && bh <= maxBBox &&
				    bw >= minW && bw <= maxW && bh >= minH && bh <= maxH) {
					comps.push({
						x: (sx / mp + 0.5 - content.x) / scale,
						y: (sy / mp + 0.5 - content.y) / scale,
						w: bw, h: bh, pixels: mp,
					});
				}
			}
		}
		let chosen = null;
		if (comps.length) {
			if (track.pick === 'largest' || !prev) {
				chosen = comps.reduce((a, b) => (b.pixels > a.pixels ? b : a));
			} else {
				const near = comps.filter((c) => Math.hypot(c.x - prev.x, c.y - prev.y) <= maxJumpPick);
				if (near.length) {
					chosen = near.reduce((a, b) => {
						const da = Math.hypot(a.x - prev.x, a.y - prev.y);
						const db = Math.hypot(b.x - prev.x, b.y - prev.y);
						return db < da ? b : a;
					});
				}
			}
		}
		observations.push(chosen ? { ...chosen, frame: fr.name } : { frame: fr.name, missing: true });
		if (chosen) prev = chosen;
	}
	const visible = observations.filter((o) => !o.missing);
	const ex = track.expect || {};
	const minVisible = ex.min_visible_frames ?? 1;
	if (visible.length < minVisible) fail(`${name}: visible en ${visible.length} frames < ${minVisible}`);
	let travel = 0, maxStep = 0, net = 0;
	for (let i = 1; i < visible.length; ++i) {
		const d = Math.hypot(visible[i].x - visible[i - 1].x, visible[i].y - visible[i - 1].y);
		travel += d;
		if (d > maxStep) maxStep = d;
	}
	if (visible.length >= 2) net = Math.hypot(visible.at(-1).x - visible[0].x, visible.at(-1).y - visible[0].y);
	if (ex.min_total_travel_px !== undefined && travel < ex.min_total_travel_px) {
		fail(`${name}: recorrido ${travel.toFixed(1)} px < ${ex.min_total_travel_px} px`);
	}
	if (ex.min_net_displacement_px !== undefined && net < ex.min_net_displacement_px) {
		fail(`${name}: desplazamiento neto ${net.toFixed(1)} px < ${ex.min_net_displacement_px} px`);
	}
	if (ex.max_step_px !== undefined && maxStep > ex.max_step_px) {
		fail(`${name}: salto entre muestras ${maxStep.toFixed(1)} px > ${ex.max_step_px} px (teletransporte/captura)`);
	}
	if (ex.min_width_px !== undefined || ex.max_width_px !== undefined) {
		for (const o of visible) {
			if (ex.min_width_px !== undefined && o.w < ex.min_width_px) {
				fail(`${name}: ancho ${o.w} px < ${ex.min_width_px} px en ${o.frame}`);
				break;
			}
			if (ex.max_width_px !== undefined && o.w > ex.max_width_px) {
				fail(`${name}: ancho ${o.w} px > ${ex.max_width_px} px en ${o.frame}`);
				break;
			}
		}
	}
	const stuckPx = ex.stuck_px ?? 0.5;
	const maxStuck = ex.max_stuck_frames ?? 1;
	let stuckRun = 1, maxStuckRun = visible.length ? 1 : 0;
	for (let i = 1; i < visible.length; ++i) {
		const d = Math.hypot(visible[i].x - visible[i - 1].x, visible[i].y - visible[i - 1].y);
		if (d <= stuckPx) { stuckRun++; if (stuckRun > maxStuckRun) maxStuckRun = stuckRun; }
		else stuckRun = 1;
	}
	if (maxStuckRun > maxStuck) {
		fail(`${name}: ${maxStuckRun} muestras consecutivas casi quieta (> ${maxStuck}, umbral ${stuckPx} px)`);
	}
	let edgeMax = 0;
	if (ex.edge) {
		const left = ex.edge.left ?? -1e9;
		const right = ex.edge.right ?? 1e9;
		const maxConsecutive = ex.edge.max_consecutive ?? 2;
		let run = 0;
		for (const o of visible) {
			if (o.x <= left || o.x >= right) { run++; if (run > edgeMax) edgeMax = run; }
			else run = 0;
		}
		if (edgeMax > maxConsecutive) {
			fail(`${name}: ${edgeMax} muestras consecutivas pegada al borde (> ${maxConsecutive})`);
		}
	}
	const bounceResults = [];
	for (const b of ex.bounces || []) {
		const axis = b.axis || 'x';
		const side = b.side || 'any';
		const left = b.left ?? -1e9;
		const right = b.right ?? 1e9;
		const minRev = b.min_reversal_px ?? 2;
		const checkSide = (want) => {
			let count = 0;
			let i = 0;
			while (i < visible.length) {
				const atEdge = want === 'left'
					? visible[i][axis] <= left
					: visible[i][axis] >= right;
				if (!atEdge) { ++i; continue; }
				const start = i;
				let extreme = visible[i][axis];
				while (i + 1 < visible.length) {
					const next = visible[i + 1][axis];
					const nextAt = want === 'left' ? next <= left : next >= right;
					if (!nextAt) break;
					++i;
					extreme = want === 'left' ? Math.min(extreme, next) : Math.max(extreme, next);
				}
				const end = i;
				if (start > 0 && end + 1 < visible.length) {
					const before = visible[start - 1][axis];
					const after = visible[end + 1][axis];
					const okEdge = want === 'left'
						? before >= extreme + minRev && after >= extreme + minRev
						: before <= extreme - minRev && after <= extreme - minRev;
					if (okEdge) ++count;
				}
				++i;
			}
			return count;
		};
		const count = side === 'left' ? checkSide('left') : side === 'right' ? checkSide('right')
			: checkSide('left') + checkSide('right');
		const minCount = b.min_count ?? 1;
		if (count < minCount) fail(`${name}: rebotes ${axis}/${side} detectados ${count} < ${minCount}`);
		bounceResults.push({ axis, side, count, min_count: minCount });
	}
	trackResults.push({
		name, visible_frames: visible.length, total_frames: frames.length,
		travel_px: Math.round(travel * 10) / 10, net_px: Math.round(net * 10) / 10,
		max_step_px: Math.round(maxStep * 10) / 10, max_stuck_run: maxStuckRun,
		max_edge_run: edgeMax, bounces: bounceResults,
		positions: observations.map((o) => (o.missing ? null : { frame: o.frame, x: +o.x.toFixed(1), y: +o.y.toFixed(1), pixels: o.pixels })),
	});
}

// ---- 3. Semántica local con Ollama (una hoja de contacto + JSON corto) --------
let vlmResult = null;
if (useOllama) {
	const pickCount = Math.min(frames.length, vlmFrames);
	const pickIdx = [];
	for (let i = 0; i < pickCount; ++i) {
		pickIdx.push(pickCount === 1 ? 0 : Math.round((i * (frames.length - 1)) / (pickCount - 1)));
	}
	const thumbs = [...new Set(pickIdx)];
	const tw = 320, th = 256, labelH = 14;
	const cols = thumbs.length <= 2 ? thumbs.length : thumbs.length <= 4 ? 2 : 3;
	const rows = Math.ceil(thumbs.length / cols);
	const sheet = createImage(tw * cols, (th + labelH) * rows, [16, 16, 16]);
	const cw = Math.round(content.width * content.scale);
	const ch = Math.round(content.height * content.scale);
	thumbs.forEach((fi, k) => {
		const img = frames[fi].img;
		const cx = (k % cols) * tw, cy = Math.floor(k / cols) * (th + labelH);
		for (let y = 0; y < th; ++y) {
			for (let x = 0; x < tw; ++x) {
				const sx = Math.min(img.width - 1, content.x + Math.floor((x * cw) / tw));
				const sy = Math.min(img.height - 1, content.y + Math.floor((y * ch) / th));
				const rgb = pixel(img, sx, sy);
				setPixel(sheet, cx + x, cy + labelH + y, rgb[0], rgb[1], rgb[2]);
			}
		}
		drawText(sheet, cx + 4, cy + 2, frames[fi].name.replace('.png', ''), [255, 255, 255]);
	});
	const sheetPath = path.join(outDir, 'motion-sheet.png');
	savePng(sheet, sheetPath);
	const expectHint = spec.ollama?.expect || 'elementos gráficos animados con movimiento coherente';
	const bounceHint = spec.ollama?.expect_bounce ? 'Debe apreciarse al menos un rebote o cambio de dirección junto a un borde.' : '';
	const prompt = [
		`Analiza esta hoja de contacto temporal (${thumbs.length} paneles en orden temporal, etiquetados con su frame).`,
		`Intención de la escena: ${expectHint}. ${bounceHint}`,
		'Responde SOLO con JSON válido en una línea, sin markdown:',
		'{"escena_animada": true|false, "movimiento_coherente": true|false, "objetos_atascados": true|false, "saltos_o_parpadeos": true|false, "rebote_o_cambio_direccion": true|false, "entidades": ["..."], "motivo": "<=20 palabras"}',
	].join(' ');
	const BASE = 'http://127.0.0.1:11434';
	async function health() {
		try { const r = await fetch(`${BASE}/api/version`, { signal: AbortSignal.timeout(2000) }); return r.ok ? await r.json() : null; }
		catch { return null; }
	}
	let ver = await health();
	if (!ver) {
		const exe = [process.env.USERPROFILE + '\\AppData\\Local\\Programs\\Ollama\\ollama.exe',
			'C:\\Program Files\\Ollama\\ollama.exe'].find((c) => fs.existsSync(c));
		if (exe) {
			spawn(exe, ['serve'], { stdio: 'ignore', detached: true }).unref();
			for (let i = 0; i < 24 && !ver; ++i) { await new Promise((r) => setTimeout(r, 500)); ver = await health(); }
		}
	}
	let raw = '';
	let parsed = null;
	if (!ver) {
		raw = 'Ollama no disponible';
	} else {
		try {
			const res = await fetch(`${BASE}/api/chat`, {
				method: 'POST',
				headers: { 'content-type': 'application/json' },
				body: JSON.stringify({
					model, stream: false, options: { temperature: 0 },
					messages: [{ role: 'user', content: prompt, images: [fs.readFileSync(sheetPath).toString('base64')] }],
				}),
				signal: AbortSignal.timeout(300000),
			});
			if (!res.ok) raw = `HTTP ${res.status}`;
			else raw = ((await res.json())?.message?.content || '').trim();
		} catch (e) { raw = String(e?.message || e); }
	}
	const jsonMatch = raw.match(/\{[\s\S]*\}/);
	if (jsonMatch) { try { parsed = JSON.parse(jsonMatch[0]); } catch { parsed = null; } }
	const report = [
		`# Auditoría dinámica Ollama — ${path.basename(path.resolve(seqDir))}`,
		'', `- Modelo: \`${model}\``, `- Hoja de contacto: \`motion-sheet.png\` (${thumbs.length} paneles)`,
		'', '## Pregunta', '```text', prompt, '```', '', '## Respuesta cruda', '```text', raw || '(vacío)', '```', '',
	].join('\n');
	fs.writeFileSync(path.join(outDir, 'motion-vlm.md'), report, 'utf8');
	if (parsed) {
		const expectAnim = spec.require_motion !== false;
		const checks = [];
		if (parsed.escena_animada !== expectAnim) checks.push(`escena_animada=${parsed.escena_animada} (esperado ${expectAnim})`);
		if (parsed.movimiento_coherente !== true) checks.push('movimiento_coherente no es true');
		if (parsed.objetos_atascados !== false) checks.push('objetos_atascados no es false');
		if (parsed.saltos_o_parpadeos !== false) checks.push('saltos_o_parpadeos no es false');
		if (spec.ollama?.expect_bounce && parsed.rebote_o_cambio_direccion !== true) checks.push('rebote_o_cambio_direccion no es true');
		vlmResult = { parsed, checks, ok: checks.length === 0 };
	} else {
		vlmResult = { parsed: null, checks: [ver ? 'respuesta VLM no es JSON válido' : 'Ollama no disponible'], ok: false };
	}
	if (requireVlm && !vlmResult.ok) fail(`VLM: ${vlmResult.checks.join('; ')}`);
}

// ---- 4. Salida ----------------------------------------------------------------
const ok = failures.length === 0;
const result = {
	ok, spec: specPath || null, frames: frames.length,
	global: { pairs, duplicate_pairs: duplicatePairs, changed_pairs: changedPairs, max_changed_ratio: +maxChangedRatio.toFixed(6) },
	scroll: scrollResult,
	tracks: trackResults,
	vlm: vlmResult,
	failures,
};
fs.writeFileSync(path.join(outDir, 'motion-audit.json'), JSON.stringify(result, null, 2), 'utf8');
if (asJson) {
	console.log(JSON.stringify(result, null, 2));
} else {
	const trackSummary = trackResults.map((t) => `${t.name}:vis=${t.visible_frames}/${t.total_frames},travel=${t.travel_px}px,stuck=${t.max_stuck_run}${t.bounces.length ? ',' + t.bounces.map((b) => `bounce${b.axis}/${b.side}=${b.count}`).join(',') : ''}`).join(' ');
	const scrollSummary = scrollResult ? `scroll${scrollResult.axis}=[${scrollResult.shifts.join(',')}] ` : '';
	console.log(`[motion-audit] ${ok ? 'PASS' : 'FAIL'} frames=${frames.length} changedPairs=${changedPairs}/${pairs.length} maxChange=${(maxChangedRatio * 100).toFixed(2)}%${scrollSummary ? ' | ' + scrollSummary.trim() : ''}${trackSummary ? ' | ' + trackSummary : ''}${vlmResult ? ` | vlm=${vlmResult.ok ? 'OK' : 'SOSPECHA'}` : ''}`);
	if (vlmResult && !vlmResult.ok) console.log(`[motion-audit] VLM: ${vlmResult.checks.join('; ')}`);
	for (const f of failures) console.log(`[motion-audit] FALLO: ${f}`);
}
process.exit(ok ? 0 : 1);
