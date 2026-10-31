#!/usr/bin/env node
// Cocina la máscara 1bpp keep para `shadow_mode: "bitplane"` (sombra negra)
//
// Compone solo las capas cuyo nombre contiene shadow/sombra sobre un fondo
// transparente y convierte el alfa resultante en una máscara **keep**:
//   1 = conservar el fondo, 0 = sombra (los planos se limpian a negro).
//
// Salida: shadow_mask.bin (1 bpp, MSB primero) + shadow_mask.h.
// La máscara conserva el tamaño del mapa cocinado; el presenter la recorta a
// la ventana/ring con `ShadowMaskLayer::paint(..., src_x, src_y)`.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { composeMap } from './compose-map.mjs';

const isShadowLayer = (name) => /shadow|sombra/i.test(name);

function flatten(layers, out = []) {
	for (const layer of layers ?? []) {
		if (layer.visible === false) continue;
		if (layer.kind === 'group') flatten(layer.layers, out);
		else out.push(layer);
	}
	return out;
}

function layerName(layer) {
	return layer.name || `#${layer.id}`;
}

/// \param {object} ir IR de Tiled.
/// \param {object} plan cook-plan.
/// \returns {{width:number,height:number,bytes:Buffer}|null}
export function cookShadowMask(ir, plan = {}) {
	const flat = flatten(ir.layers);
	const shadowNames = new Set(flat.filter((layer) => isShadowLayer(layerName(layer))).map(layerName));
	if (shadowNames.size === 0) return null;

	const shadowIr = { ...ir, map: { ...ir.map, backgroundcolor: '#00000000' } };
	const layers = {};
	const objects = {};
	for (const layer of flat) {
		const name = layerName(layer);
		if (layer.kind === 'object') objects[name] = { default: shadowNames.has(name) ? 'baked' : 'skip' };
		else layers[name] = shadowNames.has(name) ? 'baked' : 'skip';
	}
	const shadowPlan = {
		...plan,
		render: { ...(plan.render ?? {}), shadow_mode: 'baked', modes: {} },
		layers,
		objects,
	};
	const composed = composeMap(shadowIr, shadowPlan);
	if (composed.errors.length !== 0) throw new Error(`sombra: ${composed.errors.join(' | ')}`);
	const png = composed.png;
	const rowBytes = Math.ceil(png.width / 8);
	const bytes = Buffer.alloc(rowBytes * png.height);
	for (let y = 0; y < png.height; ++y) {
		for (let x = 0; x < png.width; ++x) {
			const alpha = png.data[(y * png.width + x) * 4 + 3];
			// keep=1 fuera de sombra; keep=0 donde hay cualquier cobertura.
			if (alpha < 128) bytes[y * rowBytes + (x >> 3)] |= 0x80 >> (x & 7);
		}
	}
	return { width: png.width, height: png.height, rowBytes, bytes };
}

/// \param {string} name nombre del array en la cabecera C.
/// \param {{width:number,height:number,rowBytes:number,bytes:Buffer}} mask
/// \returns {string}
export function shadowHeader(name, mask) {
	const lines = [
		'// Metadatos de la máscara keep 1bpp generada por tools/tiled/cook-shadow.mjs.',
		'#pragma once',
		`#define TILED_SHADOW_W ${mask.width}u`,
		`#define TILED_SHADOW_H ${mask.height}u`,
		`#define TILED_SHADOW_ROW_BYTES ${mask.rowBytes}u`,
		`#define TILED_SHADOW_BYTES (TILED_SHADOW_ROW_BYTES * TILED_SHADOW_H)`,
		`#define ${name} g_shadow_mask`,
		'',
	];
	return lines.join('\n');
}


if (process.argv[1] != null && path.resolve(fileURLToPath(import.meta.url)) === path.resolve(process.argv[1])) {
	const input = process.argv[2];
	if (!input) {
		console.error('Uso: node tools/tiled/cook-shadow.mjs <mapa.tmx> [--plan plan.json] [--out dir]');
		process.exit(2);
	}
	const { parseTmxFile } = await import('./parse-tmx.mjs');
	const plan = process.argv.includes('--plan')
		? JSON.parse(fs.readFileSync(process.argv[process.argv.indexOf('--plan') + 1], 'utf8')) : {};
	const out = process.argv.includes('--out') ? process.argv[process.argv.indexOf('--out') + 1] : 'out/assets/tiled/shadow';
	const mask = cookShadowMask(parseTmxFile(input), plan);
	if (mask == null) {
		console.error('[shadow] no hay capas shadow/sombra');
		process.exit(1);
	}
	fs.mkdirSync(out, { recursive: true });
	fs.writeFileSync(path.join(out, 'shadow_mask.bin'), mask.bytes);
	fs.writeFileSync(path.join(out, 'shadow_mask.h'), shadowHeader('kShadowMask', mask), 'utf8');
	console.log(`[shadow] ${mask.width}x${mask.height} keep=1 -> ${out}`);
}
