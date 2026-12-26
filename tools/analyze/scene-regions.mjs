#!/usr/bin/env node
// Gate determinista de invariantes visuales por regiones sobre una secuencia de frames.
// Complementa (no sustituye) a la vision Ollama: el VLM puede pasar por alto huecos de
// 16 px o estelas; estas reglas comprueban pixeles exactos en coordenadas del juego.
//
// Uso:
//   node tools/analyze/scene-regions.mjs <dir_seq> --spec <reglas.json> [--json]
//
// El JSON declara `content` (origen y escala del framebuffer Amiga dentro del PNG) y
// `rules`:
//   - allowed_colors: todos los pixeles del rect deben estar en `colors` (p. ej. muros
//     que nunca deben borrarse).
//   - sparse: sobre `background`, como mucho `max_pixels` pixeles no-fondo, como mucho
//     `max_components` componentes conexos, cada uno con bbox <= `max_bbox` y area <=
//     `max_area` (detecta estelas/fantasmas de sprites restaurados mal).
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';

const require = createRequire(import.meta.url);
const { PNG } = require('pngjs');

const argv = process.argv.slice(2);
const positional = [];
const opt = new Map();
for (let i = 0; i < argv.length; ++i) {
	const a = argv[i];
	if (a === '--json') opt.set('json', '1');
	else if (a.startsWith('--')) opt.set(a.slice(2), argv[++i]);
	else positional.push(a);
}
const dir = positional[0];
const specPath = opt.get('spec');
if (!dir || !specPath) {
	console.error('uso: scene-regions.mjs <dir_seq> --spec <reglas.json> [--json]');
	process.exit(2);
}

const parseColor = (s) => {
	const m = String(s).trim().match(/^#?([0-9a-fA-F]{6})$/);
	if (!m) {
		console.error(`color inválido: ${s} (usa #RRGGBB)`);
		process.exit(2);
	}
	const v = parseInt(m[1], 16);
	return { r: (v >> 16) & 0xff, g: (v >> 8) & 0xff, b: v & 0xff, hex: '#' + m[1].toLowerCase() };
};
const spec = JSON.parse(fs.readFileSync(specPath, 'utf8'));
const content = spec.content || { x: 0, y: 0, scale: 1, width: 320, height: 256 };
if (!(content.scale > 0)) {
	console.error('[scene-regions] content.scale debe ser > 0');
	process.exit(2);
}
const rules = (spec.rules || []).map((r) => {
	const out = { ...r, colors: r.colors ? r.colors.map(parseColor) : undefined };
	if (r.background) out.bg = parseColor(r.background);
	if (Array.isArray(r.background_bands)) {
		out.bgBands = r.background_bands.map(parseColor);
		out.bgBandHeight = r.band_height ?? 8;
	}
	return out;
});

const files = fs
	.readdirSync(dir)
	.filter((f) => /^frame_\d{3}(_f\d+)?\.png$/.test(f))
	.sort();
if (files.length === 0) {
	console.error(`[scene-regions] sin frames en ${dir}`);
	process.exit(1);
}

const toImageRect = (rect, png) => {
	const [rx, ry, rw, rh] = rect;
	const x0 = Math.round(content.x + rx * content.scale);
	const y0 = Math.round(content.y + ry * content.scale);
	const x1 = Math.round(content.x + (rx + rw) * content.scale);
	const y1 = Math.round(content.y + (ry + rh) * content.scale);
	if (x0 < 0 || y0 < 0 || x1 > png.width || y1 > png.height) {
		throw new Error(`rect [${rect}] fuera del PNG (${png.width}x${png.height}) con content=${JSON.stringify(content)}`);
	}
	return { x0, y0, x1, y1 };
};

const failures = [];
const report = [];
for (const f of files) {
	const png = PNG.sync.read(fs.readFileSync(path.join(dir, f)));
	for (const rule of rules) {
		const { x0, y0, x1, y1 } = toImageRect(rule.rect, png);
		if (rule.type === 'allowed_colors') {
			const allowed = new Set(rule.colors.map((c) => `${c.r},${c.g},${c.b}`));
			let bad = 0;
			const samples = [];
			for (let y = y0; y < y1; ++y) {
				for (let x = x0; x < x1; ++x) {
					const i = (y * png.width + x) * 4;
					const key = `${png.data[i]},${png.data[i + 1]},${png.data[i + 2]}`;
					if (allowed.has(key)) continue;
					++bad;
					if (samples.length < 5) {
						const cx = (x - content.x) / content.scale;
						const cy = (y - content.y) / content.scale;
						samples.push(`(${cx.toFixed(1)},${cy.toFixed(1)})=rgb(${key})`);
					}
				}
			}
			const maxBad = rule.max_bad ?? 0;
			if (bad > maxBad) {
				failures.push(`${f} ${rule.name}: ${bad} píxel(es) fuera de colores permitidos; muestra ${samples.join(' ')}`);
			}
			report.push({ frame: f, rule: rule.name, type: rule.type, bad });
			continue;
		}
		if (rule.type === 'sparse') {
			const { x0: rx0, y0: ry0, x1: rx1, y1: ry1 } = { x0, y0, x1, y1 };
			const w = rx1 - rx0;
			const h = ry1 - ry0;
			const bgAt = (y) => {
				if (!rule.bgBands || rule.bgBands.length === 0) return rule.bg;
				const fy = Math.floor((y - content.y) / content.scale);
				const idx = Math.min(rule.bgBands.length - 1,
					Math.max(0, Math.floor(fy / rule.bgBandHeight)));
				return rule.bgBands[idx];
			};
			const isFg = (x, y) => {
				const i = (y * png.width + x) * 4;
				const bg = bgAt(y);
				return png.data[i] !== bg.r || png.data[i + 1] !== bg.g || png.data[i + 2] !== bg.b;
			};
			let pixels = 0;
			for (let y = ry0; y < ry1; ++y) for (let x = rx0; x < rx1; ++x) if (isFg(x, y)) ++pixels;
			const seen = new Uint8Array(w * h);
			let components = 0;
			let worstBox = 0;
			let worstArea = 0;
			for (let y = ry0; y < ry1; ++y) {
				for (let x = rx0; x < rx1; ++x) {
					const idx = (y - ry0) * w + (x - rx0);
					if (seen[idx] || !isFg(x, y)) continue;
					++components;
					const stack = [[x, y]];
					seen[idx] = 1;
					let area = 0;
					let minx = x, maxx = x, miny = y, maxy = y;
					while (stack.length) {
						const [cx, cy] = stack.pop();
						++area;
						if (cx < minx) minx = cx;
						if (cx > maxx) maxx = cx;
						if (cy < miny) miny = cy;
						if (cy > maxy) maxy = cy;
						for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
							const nx = cx + dx;
							const ny = cy + dy;
							if (nx < rx0 || nx >= rx1 || ny < ry0 || ny >= ry1) continue;
							const ni = (ny - ry0) * w + (nx - rx0);
							if (!seen[ni] && isFg(nx, ny)) {
								seen[ni] = 1;
								stack.push([nx, ny]);
							}
						}
					}
					worstArea = Math.max(worstArea, area);
					worstBox = Math.max(worstBox, (maxx - minx + 1) / content.scale, (maxy - miny + 1) / content.scale);
				}
			}
			const maxPixels = rule.max_pixels ?? 200;
			const minPixels = rule.min_pixels ?? 0;
			const maxComponents = rule.max_components ?? 2;
			const maxBbox = rule.max_bbox ?? 16;
			const maxArea = rule.max_area ?? 160;
			const fieldPixels = pixels / (content.scale * content.scale);
			const fieldArea = worstArea / (content.scale * content.scale);
			const bad = fieldPixels > maxPixels || fieldPixels < minPixels || components > maxComponents ||
				worstBox > maxBbox || fieldArea > maxArea;
			if (bad) {
				failures.push(`${f} ${rule.name}: no-fondo=${fieldPixels.toFixed(1)}px² (rango ${minPixels}..${maxPixels}), componentes=${components} (máx ${maxComponents}), bbox=${worstBox.toFixed(1)}px (máx ${maxBbox}), área=${fieldArea.toFixed(1)}px² (máx ${maxArea})`);
			}
			report.push({ frame: f, rule: rule.name, type: rule.type, pixels: fieldPixels, components, worstBox, worstArea: fieldArea });
			continue;
		}
		failures.push(`regla desconocida: ${rule.type}`);
	}
}

if (opt.get('json') === '1') {
	console.log(JSON.stringify({ dir, spec: specPath, frames: files.length, failures, report }, null, 2));
} else {
	for (const r of report) {
		const detail = r.type === 'allowed_colors'
			? `bad=${r.bad}`
			: `no-fondo=${r.pixels} comp=${r.components} bbox=${r.worstBox.toFixed(1)}px area=${r.worstArea.toFixed(1)}px²`;
		console.log(`[scene-regions] ${r.frame} ${r.rule}: ${detail}`);
	}
}
if (failures.length > 0) {
	for (const f of failures) console.error(`[scene-regions] FALLO: ${f}`);
	console.error(`[scene-regions] ${failures.length} fallo(s) en ${files.length} frame(s)`);
	process.exit(1);
}
console.log(`[scene-regions] PASS: ${rules.length} regla(s) en ${files.length} frame(s)`);
