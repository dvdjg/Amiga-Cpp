#!/usr/bin/env node
// Clasificación de capas vivas del animador a partir del cook-plan: emite la
// máscara de Occluder y la capa de cobertura para Level::configure_layers_from_animator.
// Uso: node tools/tiled/layer-bindings.mjs --plan <plan.json> --animations <animations.json> --out <dir>

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

function layerMode(plan, name) {
	const modes = plan?.render?.modes ?? {};
	if (modes[name] != null) return String(modes[name]);
	const obj = plan?.objects?.[name];
	if (typeof obj === 'string') return obj;
	if (obj != null && typeof obj === 'object' && obj.default != null) return String(obj.default);
	const layer = plan?.layers?.[name];
	return layer != null ? String(layer) : 'animated';
}

export function buildLayerBindings(plan, layerNames = []) {
	let mask = 0;
	const bindings = layerNames.map((name, index) => {
		const mode = layerMode(plan, name);
		const occluder = /^occluder$/i.test(mode);
		if (occluder && index < 32) mask = (mask | (1 << index)) >>> 0;
		return { index, name, mode, occluder };
	});
	return { occluderMask: mask, coverLayer: 0xff, bindings };
}

export function layerBindingsHeader(bindings) {
	const lines = [
		'// Generado por tools/tiled/layer-bindings.mjs desde cook-plan + animations.json; no editar a mano.',
		'#pragma once',
		'#include <eng/core/types/types.hpp>',
		'',
		`inline constexpr eng::u32 kTiledLayerOccluderMask = 0x${bindings.occluderMask.toString(16)}u;`,
		`inline constexpr eng::u8 kTiledLayerCoverLayer = 0x${bindings.coverLayer.toString(16)}u;`,
		'',
	];
	for (const b of bindings.bindings) {
		lines.push(`// anim layer ${b.index}: ${b.name} -> ${b.mode}${b.occluder ? ' (Occluder)' : ''}`);
	}
	lines.push('');
	return lines.join('\n');
}

export function emitLayerBindings(plan, layerNames, outDir) {
	const bindings = buildLayerBindings(plan, layerNames);
	fs.mkdirSync(outDir, { recursive: true });
	fs.writeFileSync(path.join(outDir, 'layer_bindings.h'), layerBindingsHeader(bindings), 'utf8');
	return bindings;
}

export function emitLayerBindingsFromFiles(planPath, animationsPath, outDir) {
	const plan = JSON.parse(fs.readFileSync(planPath, 'utf8'));
	const anim = JSON.parse(fs.readFileSync(animationsPath, 'utf8'));
	return emitLayerBindings(plan, (anim.layers ?? []).map((l) => l.name), outDir);
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
	const arg = (name, fallback = null) => {
		const i = process.argv.indexOf(name);
		return i >= 0 ? process.argv[i + 1] : fallback;
	};
	const planPath = arg('--plan');
	const animPath = arg('--animations');
	const outDir = arg('--out');
	if (!planPath || !animPath || !outDir) {
		console.error('uso: node tools/tiled/layer-bindings.mjs --plan <plan.json> --animations <animations.json> --out <dir>');
		process.exit(2);
	}
	const bindings = emitLayerBindingsFromFiles(planPath, animPath, outDir);
	console.log(`[layer-bindings] occluderMask=0x${bindings.occluderMask.toString(16)} capas=${bindings.bindings.length} -> ${outDir}`);
}
