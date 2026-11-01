#!/usr/bin/env node
// Cocina una mascara de solidez por celda desde Tiled.
//
// La mascara es independiente del render: una celda es solida si el tile
// referenciado declara `objectgroup` de colision o la propiedad booleana
// `solid`. Es la primera salida de gameplay del pipeline; las shapes finas y
// los materiales se añadirán en T6.

import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { tileNode, tileSetFor } from './compose-map.mjs';
import { collectLogicObjects } from './map-objects.mjs';
import { decodeGid } from './parse-tmx.mjs';

function flattenLayers(layers, visible, out) {
	for (const layer of layers ?? []) {
		const nextVisible = visible && layer.visible !== false;
		if (!nextVisible) continue;
		if (layer.kind === 'group') flattenLayers(layer.layers, nextVisible, out);
		else if (layer.kind === 'tile') out.push(layer);
	}
}

function tileCollisionPolygons(ir, gid, cellX, cellY) {
	if (!gid) return [];
	const match = tileSetFor(ir, gid);
	if (match == null) return [];
	const tile = tileNode(match.tileset, match.local);
	const objects = tile?.objectgroup?.objects ?? [];
	const tw = Number(ir.map.tilewidth) || 16;
	const th = Number(ir.map.tileheight) || 16;
	const flags = decodeGid(gid);
	const out = [];
	for (const object of objects) {
		let points = [];
		if (Array.isArray(object.points) && object.points.length >= 6) points = object.points;
		else if (Number(object.width) > 0 && Number(object.height) > 0) {
			points = [0, 0, Number(object.width), 0, Number(object.width), Number(object.height), 0, Number(object.height)];
		}
		if (points.length < 6) continue;
		const local = [];
		for (let i = 0; i < points.length; i += 2) {
			let x = points[i] + (Number(object.x) || 0);
			let y = points[i + 1] + (Number(object.y) || 0);
			if (flags.flipH) x = tw - x;
			if (flags.flipV) y = th - y;
			if (flags.flipD) [x, y] = [y, x];
			local.push(Math.round(cellX * tw + x), Math.round(cellY * th + y));
		}
		out.push({ points: local, material: 1 });
	}
	return out;
}

function tileIsSolid(ir, gid) {
	if (!gid) return false;
	const match = tileSetFor(ir, gid);
	if (match == null) return false;
	const tile = tileNode(match.tileset, match.local);
	if (tile == null) return false;
	if (tile.objectgroup?.objects?.length > 0) return true;
	return tile.properties?.some((p) => p.name === 'solid' && (p.value === true || p.value === 1)) === true;
}

/// \param ir IR `eng.tiled-ir` con capas de tile y tilesets.
/// \param layerNames opcional; si se omite, combina todas las capas visibles.
/// \param plan cook-plan opcional; sus reglas `collider: true` y los objetos de
///        tipo collider/door generan shapes rectangulares además de la máscara.
export function cookCollision({ ir, layerNames = null, plan = null }) {
	const width = ir.map.width | 0;
	const height = ir.map.height | 0;
	if (width <= 0 || height <= 0) return null;
	const allowed = layerNames == null ? null : new Set(layerNames);
	const layers = [];
	flattenLayers(ir.layers, true, layers);
	const cells = new Uint8Array(width * height);
	const tilePolygons = [];
	const maxTilePolygons = 32;
	let solid = 0;
	for (const layer of layers) {
		if (allowed != null && !allowed.has(layer.name)) continue;
		const values = layer.data?.cells ?? layer.cells;
		if (!Array.isArray(values) || values.length < width * height) continue;
		const ox = Number(layer.offsetx) || 0;
		const oy = Number(layer.offsety) || 0;
		for (let y = 0; y < height; ++y) {
			for (let x = 0; x < width; ++x) {
				const gid = values[y * width + x];
				if (tileIsSolid(ir, gid)) {
					cells[y * width + x] = 1;
					++solid;
				}
				if (gid && tilePolygons.length < maxTilePolygons) {
					for (const polygon of tileCollisionPolygons(ir, gid, x, y)) {
						polygon.points = polygon.points.map((value, index) =>
							value + (index % 2 === 0 ? ox : oy));
						tilePolygons.push(polygon);
						if (tilePolygons.length >= maxTilePolygons) break;
					}
				}
			}
		}
	}
	const logic = collectLogicObjects(ir, plan ?? {});
	const shapes = logic.objects
		.filter((object) => object.kind === 'Collider' || object.kind === 'Door')
		.map((object) => ({
			x: Math.round(object.x), y: Math.round(object.y),
			w: Math.max(1, Math.round(object.w)), h: Math.max(1, Math.round(object.h)),
			material: 1,
		}));
	const objectPolygons = logic.objects
		.filter((object) => Array.isArray(object.points) && object.points.length >= 6)
		.map((object) => ({
			points: object.points.map((value) => Math.round(value)),
			material: 1,
		}));
	const polygons = [...objectPolygons, ...tilePolygons].slice(0, 32);
	return { width, height, cells, solid, shapes, polygons, logic: logic.objects };
}

export function collisionHeader(name, collision) {
	const lines = [
		'// Mascara de colision por celda generada por tools/tiled/cook-collision.mjs.',
		'#pragma once',
		`#define TILED_COLLISION_W ${collision.width}u`,
		`#define TILED_COLLISION_H ${collision.height}u`,
		`static const unsigned char ${name}[] = {`,
	];
	for (let i = 0; i < collision.cells.length; i += 16) {
		const row = [...collision.cells.subarray(i, i + 16)].map((v) => String(v)).join(', ');
		lines.push(`	${row},`);
	}
	lines.push('};');
	lines.push('');
	return lines.join('\n');
}

/// Cabecera C de shapes rectangulares de colisión (coordenadas de mundo).
/// \param name nombre del array generado.
/// \param collision salida de `cookCollision`.
/// \returns {string} contenido de `collision_shapes.h`.
export function collisionShapesHeader(name, collision) {
	const shapes = collision.shapes ?? [];
	const lines = [
		'// Shapes de colisión de objetos generadas por tools/tiled/cook-collision.mjs.',
		'#pragma once',
		'#include <eng/map/collision.hpp>',
		`#define TILED_COLLISION_SHAPE_COUNT ${shapes.length}u`,
		`static const eng::map::CollisionShapeView ${name}[TILED_COLLISION_SHAPE_COUNT] = {`,
	];
	for (const shape of shapes) {
		lines.push(`	{${shape.x}, ${shape.y}, ${shape.w}u, ${shape.h}u, ${shape.material}u, 0u},`);
	}
	lines.push('};');
	lines.push('');
	return lines.join('\n');
}

if (process.argv[1] != null && path.resolve(fileURLToPath(import.meta.url)) === path.resolve(process.argv[1])) {
	const fs = await import('node:fs');
	const { parseTmxFile } = await import('./parse-tmx.mjs');
	const input = process.argv[2];
	if (!input) {
		console.error('Uso: node tools/tiled/cook-collision.mjs <mapa.tmx> [--out dir]');
		process.exit(2);
	}
	const ir = parseTmxFile(input);
	const collision = cookCollision({ ir });
	if (collision == null) {
		console.error('[collision] el mapa no es finito o no tiene celdas');
		process.exit(1);
	}
	const out = process.argv.includes('--out') ? process.argv[process.argv.indexOf('--out') + 1] : 'out/assets/tiled/collision';
	fs.mkdirSync(out, { recursive: true });
	fs.writeFileSync(path.join(out, 'collision.bin'), Buffer.from(collision.cells));
	fs.writeFileSync(path.join(out, 'collision.h'), collisionHeader('kTileCollision', collision), 'utf8');
	console.log(`[collision] ${collision.width}x${collision.height}, ${collision.solid} celdas solidas -> ${out}`);
}
