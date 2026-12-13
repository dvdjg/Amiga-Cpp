#!/usr/bin/env node
// Autotest del bake y del cooker de perfiles (T2/T3).
//
// Usa el fixture `ortho.tmx` (64x48, atlas + colección + objetos + imagen) para
// comprobar que `compose-map` produce un PNG coherente y que `cook-map` cocina
// 16c/32c/EHB, emite el informe, promueve `selected/` e impone una paleta con
// `--palette`. No valida en Amiga: eso lo hace la demo 206.

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { PNG } from 'pngjs';
import { parseTmxFile } from './parse-tmx.mjs';
import { composeMap } from './compose-map.mjs';
import { findFusedClusters } from './cook-animations.mjs';
import { packAnimationChunk, packGameplayChunk, packPolygonChunk, ANIM_GROUP_SIZE } from './map_bundle.mjs';
import { cookShadowMask } from './cook-shadow.mjs';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const FIXTURE = path.join(ROOT, 'tools/tiled/fixtures/ortho.tmx');
const ANIM_OBJECTS = path.join(ROOT, 'tools/tiled/fixtures/animated-objects.tmx');
const FUSED_TILES = path.join(ROOT, 'tools/tiled/fixtures/fused-tiles.tmx');
const SHADOW_FIXTURE = path.join(ROOT, 'tools/tiled/fixtures/shadow.tmx');
const COMPOSE = path.join(ROOT, 'tools/tiled/compose-map.mjs');
const COOK = path.join(ROOT, 'tools/tiled/cook-map.mjs');

let failures = 0;
function test(name, fn) {
	try {
		fn();
		console.log(`OK   ${name}`);
	} catch (error) {
		++failures;
		console.error(`FAIL ${name}`);
		console.error(error?.stack ?? error);
	}
}

function fnv1a(buffer) {
	let hash = 0x811c9dc5;
	for (const byte of buffer) { hash ^= byte; hash = Math.imul(hash, 0x01000193) >>> 0; }
	return hash >>> 0;
}

function run(script, args) {
	const result = spawnSync(process.execPath, [script, ...args], { cwd: ROOT, encoding: 'utf8' });
	if (result.status !== 0) throw new Error(`${path.basename(script)} falló\n${result.stdout}\n${result.stderr}`);
	return result.stdout;
}

const temp = fs.mkdtempSync(path.join(ROOT, 'out/tmp/tiled-cook-test-'));
try {
	test('compose: capas, objeto tile y aviso de repeat', () => {
		const ir = parseTmxFile(FIXTURE);
		const result = composeMap(ir);
		assert.equal(result.bounds.width, 64);
		assert.equal(result.bounds.height, 48);
		assert.equal(result.errors.length, 0);
		assert.ok(result.stats.objects >= 1);
		assert.ok(result.warnings.some((warning) => warning.includes('repeatx')));
		const png = PNG.sync.read(PNG.sync.write(result.png));
		assert.equal(png.width, 64);
		assert.equal(png.height, 48);
	});

	test('cook: 3 perfiles, propuesta y selected', () => {
		const out = path.join(temp, 'profiles');
		run(COOK, [FIXTURE, '--out', out, '--profiles', '16c,32c,ehb', '--dither', 'checker', '--select', '32c']);
		const proposal = JSON.parse(fs.readFileSync(path.join(out, 'proposal.json'), 'utf8'));
		assert.equal(proposal.profiles.length, 3);
		assert.equal(proposal.recommended, '16c'); // 2 colores únicos en el fixture
		for (const name of ['16c', '32c', 'ehb']) {
			const dir = path.join(out, 'profiles', name);
			for (const file of ['tiles.json', 'tilebank.raw.bin', 'tilebank.xlimited.bin', 'tilebank_indexed.h', 'reconstruct.png']) {
				assert.ok(fs.existsSync(path.join(dir, file)), `${name}/${file}`);
			}
		}
		const selected = JSON.parse(fs.readFileSync(path.join(out, 'selected.json'), 'utf8'));
		assert.equal(selected.profile, '32c');
		assert.equal(selected.planes, 5);
		for (const file of ['tiled_map.h', 'map.bundle', 'map_bundle.h']) assert.ok(fs.existsSync(path.join(out, 'selected', file)), `selected/${file}`);
		const header = fs.readFileSync(path.join(out, 'selected', 'tiled_map.h'), 'utf8');
		assert.match(header, /TILED_MAP_W 4u/);
		assert.match(header, /TILED_MAP_PLANES 5u/);
		const bundleHeader = fs.readFileSync(path.join(out, 'selected', 'map_bundle.h'), 'utf8');
		assert.match(bundleHeader, /TILED_MAP_PLANES 5u/);
		assert.ok(fs.statSync(path.join(out, 'selected', 'map.bundle')).size > 88);
	});

	test('bundle: chunk EANM de animación big-endian', () => {
		const chunk = packAnimationChunk({
			groups: [{ first_frame: 2, frame_count: 1, flags: 0, first_cell: 0, cell_count: 1,
				durations: [3], pixel_width: 0, pixel_height: 0, sheet_offset: 0,
				frame_stride: 0, mask_offset: 0, mask_stride: 0, opaque_mask: 1, phase: 7, priority: 9 }],
			cells: [{ x: 4, y: 5, layer: 0 }],
			layers: [{ width: 2, height: 1, wrap_x: 2, wrap_y: 1, cells: [1, 0] }],
			frame_stride: 384, mask_stride: 32, tile: 16, planes: 6, frame_count: 7,
		});
		assert.equal(chunk.subarray(0, 4).toString('ascii'), 'EANM');
		assert.equal(chunk.readUInt16BE(4), 1);
		assert.equal(chunk.readUInt16BE(6), 1);
		assert.equal(chunk.readUInt16BE(8), 1);
		assert.equal(chunk.readUInt16BE(10), 1);
		assert.equal(chunk.readUInt32BE(24), 48);
		assert.equal(chunk.readUInt32BE(28), 48 + ANIM_GROUP_SIZE);
		assert.equal(chunk.readUInt16BE(48 + 0), 2);
		assert.equal(chunk.readUInt8(48 + 2), 1);
		assert.equal(chunk.readUInt8(48 + 8), 3);
		assert.equal(chunk.readUInt8(48 + 37), 7, 'phase en el byte reservado');
		assert.equal(chunk.readUInt8(48 + 38), 9, 'priority en el byte reservado');
	});

	test('bundle: EPOL dentro de EGMP v3', () => {
		const polygons = [{ points: [10, 10, 20, 10, 15, 20], material: 1 }];
		const epol = packPolygonChunk(polygons);
		assert.equal(epol.subarray(0, 4).toString('ascii'), 'EPOL');
		assert.equal(epol.readUInt16BE(6), 1);
		const chunk = packGameplayChunk({ polygons });
		assert.equal(chunk.readUInt16BE(4), 3);
		const at = chunk.readUInt32BE(48);
		assert.equal(chunk.subarray(at, at + 4).toString('ascii'), 'EPOL');
		assert.equal(chunk.readUInt32BE(52), epol.length);
	});

	test('cook: máscara de sombra bitplane', () => {
		const mask = cookShadowMask(parseTmxFile(SHADOW_FIXTURE), {});
		assert.ok(mask != null);
		assert.equal(mask.width, 32);
		assert.equal(mask.height, 16);
		assert.equal(mask.rowBytes, 4);
		assert.equal(mask.bytes.length, 64);
		assert.ok(mask.bytes.some((value) => value !== 0xff));
	});

	test('cook: perfil 8c/3bpp', () => {
		const out = path.join(temp, '3bpp');
		run(COOK, [FIXTURE, '--out', out, '--profiles', '8c', '--dither', 'checker', '--select', '8c']);
		const proposal = JSON.parse(fs.readFileSync(path.join(out, 'proposal.json'), 'utf8'));
		assert.equal(proposal.profiles.length, 1);
		assert.equal(proposal.profiles[0].name, '8c');
		assert.equal(proposal.profiles[0].planes, 3);
		assert.equal(proposal.profiles[0].colors, 8);
		const selected = JSON.parse(fs.readFileSync(path.join(out, 'selected.json'), 'utf8'));
		assert.equal(selected.planes, 3);
		const tiles = JSON.parse(fs.readFileSync(path.join(out, 'profiles', '8c', 'tiles.json'), 'utf8'));
		assert.equal(tiles.palette.length, 8);
		const header = fs.readFileSync(path.join(out, 'selected', 'tiled_map.h'), 'utf8');
		assert.match(header, /TILED_MAP_PLANES 3u/);
		const bundleHeader = fs.readFileSync(path.join(out, 'selected', 'map_bundle.h'), 'utf8');
		assert.match(bundleHeader, /TILED_MAP_PLANES 3u/);
		const bundle = fs.readFileSync(path.join(out, 'selected', 'map.bundle'));
		assert.equal(bundle.readUInt16BE(4), 3);
		const gameplayOffset = bundle.readUInt32BE(56);
		assert.ok(gameplayOffset > 0);
		assert.equal(bundle.subarray(gameplayOffset, gameplayOffset + 4).toString('ascii'), 'EGMP');
		assert.equal(bundle.readUInt32BE(60), bundle.length - gameplayOffset);
		assert.equal(bundle.readUInt16BE(16), tiles.stats.unique);
		assert.equal(bundle.readUInt16BE(18), tiles.stats.unique);
		const catalogOffset = bundle.readUInt32BE(36);
		let nonIdentity = false;
		for (let i = 0; i < tiles.stats.unique; ++i) {
			if (bundle.readUInt16BE(catalogOffset + i * 2) !== i) nonIdentity = true;
		}
		assert.ok(nonIdentity, 'el catalogo VisualId no es identidad');
		const collision = fs.readFileSync(path.join(out, 'selected', 'collision.bin'));
		assert.equal(collision.length, 4 * 3);
		assert.ok(collision.some((value) => value !== 0));
		const collisionHeader = fs.readFileSync(path.join(out, 'selected', 'collision.h'), 'utf8');
		assert.match(collisionHeader, /TILED_COLLISION_W 4u/);
		assert.match(collisionHeader, /TILED_COLLISION_H 3u/);
	});

	test('cook: perfil 8c con indices reservados', () => {
		const out = path.join(temp, '3bpp-reserved');
		run(COOK, [FIXTURE, '--out', out, '--profiles', '8c', '--reserve', '6,7', '--select', '8c']);
		const tiles = JSON.parse(fs.readFileSync(path.join(out, 'profiles', '8c', 'tiles.json'), 'utf8'));
		const palette = JSON.parse(fs.readFileSync(path.join(out, 'profiles', '8c', 'quant', 'palette.json'), 'utf8'));
		assert.deepEqual(palette.reserved, [6, 7]);
		assert.equal(palette.bases.length, 8);
		assert.deepEqual(tiles.palette[6], [0, 0, 0]);
		assert.deepEqual(tiles.palette[7], [0, 0, 0]);
		const raw = fs.readFileSync(path.join(out, 'profiles', '8c', 'tilebank.raw.bin'));
		assert.equal(Math.max(...raw), 5);
		assert.equal(fnv1a(raw), 0xa5e43669);
		const reconstruct = fs.readFileSync(path.join(out, 'profiles', '8c', 'reconstruct.png'));
		assert.equal(fnv1a(reconstruct), 0x015ac823);
	});

	test('cook: 3bpp con y sin sombra en bitplane', () => {
		const planFile = path.join(temp, '3bpp-shadow-plan.json');
		fs.writeFileSync(planFile, JSON.stringify({ render: { shadow_mode: 'bitplane' } }), 'utf8');
		for (const [tag, extra] of [['baked', []], ['bitplane', ['--plan', planFile]]]) {
			const out = path.join(temp, `3bpp-shadow-${tag}`);
			run(COOK, [FIXTURE, ...extra, '--out', out, '--profiles', '8c', '--select', '8c']);
			const header = fs.readFileSync(path.join(out, 'selected', 'tiled_map.h'), 'utf8');
			assert.match(header, /TILED_MAP_PLANES 3u/);
			const bundle = fs.readFileSync(path.join(out, 'selected', 'map.bundle'));
			assert.equal(bundle.readUInt8(10), 3);
			assert.equal(bundle.readUInt16BE(14), 8);
			assert.ok(fs.existsSync(path.join(out, 'selected', 'tilebank.xlimited.bin')));
		}
	});

	test('cook: 5bpp con y sin sombra en bitplane', () => {
		const planFile = path.join(temp, '5bpp-shadow-plan.json');
		fs.writeFileSync(planFile, JSON.stringify({ render: { shadow_mode: 'bitplane' } }), 'utf8');
		for (const [tag, extra] of [['baked', []], ['bitplane', ['--plan', planFile]]]) {
			const out = path.join(temp, `5bpp-shadow-${tag}`);
			run(COOK, [FIXTURE, ...extra, '--out', out, '--profiles', '32c', '--select', '32c']);
			const header = fs.readFileSync(path.join(out, 'selected', 'tiled_map.h'), 'utf8');
			assert.match(header, /TILED_MAP_PLANES 5u/);
			const bundle = fs.readFileSync(path.join(out, 'selected', 'map.bundle'));
			assert.equal(bundle.readUInt8(10), 5);
			assert.equal(bundle.readUInt16BE(14), 32);
			const raw = fs.readFileSync(path.join(out, 'profiles', '32c', 'tilebank.raw.bin'));
			assert.ok(Math.max(...raw) < 32);
		}
	});

	test('compose: objetos foreground no se hornean', () => {
		const ir = parseTmxFile(FIXTURE);
		const plan = {
			render: { modes: { Objects: 'foreground' } },
			objects: { Objects: { default: 'skip', rules: [{ name: 'icon', cook: 'foreground' }] } },
		};
		const result = composeMap(ir, plan);
		assert.equal(result.errors.length, 0);
		assert.equal(result.stats.skippedRuntimeObjects, 1);
		assert.equal(result.stats.objects, 0);
	});

	test('cook: poligono de objeto viaja en EPOL', () => {
		const out = path.join(temp, 'polygons');
		const planFile = path.join(temp, 'polygons-plan.json');
		fs.writeFileSync(planFile, JSON.stringify({ objects: { Objects: { default: 'collision' } } }), 'utf8');
		run(COOK, [FIXTURE, '--plan', planFile, '--out', out, '--profiles', '16c', '--select', '16c']);
		const bundle = fs.readFileSync(path.join(out, 'selected', 'map.bundle'));
		const gameplay = bundle.readUInt32BE(56);
		assert.equal(bundle.readUInt16BE(gameplay + 4), 3);
		const at = gameplay + bundle.readUInt32BE(gameplay + 48);
		assert.equal(bundle.subarray(at, at + 4).toString('ascii'), 'EPOL');
		assert.ok(bundle.readUInt16BE(at + 6) >= 3);
		assert.ok(bundle.readUInt16BE(at + 8) >= 6);
	});

	test('cook: objetos foreground emiten EOBJ, objects.h y arte planar', () => {
		const out = path.join(temp, 'objects');
		const planFile = path.join(temp, 'objects-plan.json');
		fs.writeFileSync(planFile, JSON.stringify({
			render: { modes: { Objects: 'foreground' } },
			objects: { Objects: { default: 'skip', rules: [{ name: 'icon', cook: 'foreground', sort_y: 'base', collider: true }] } },
		}), 'utf8');
		run(COOK, [FIXTURE, '--plan', planFile, '--out', out, '--profiles', '16c', '--select', '16c']);
		for (const file of ['objects.h', 'object_sheet.bin', 'object_masks.bin', 'object_pair.bin', 'objects.json', 'logic_objects.h', 'collision_shapes.h']) {
			assert.ok(fs.existsSync(path.join(out, 'selected', file)), `selected/${file}`);
		}
		const objects = JSON.parse(fs.readFileSync(path.join(out, 'selected', 'objects.json'), 'utf8'));
		assert.equal(objects.foreground, 1);
		assert.equal(objects.occluders, 0);
		assert.equal(objects.images.length, 1);
		assert.ok(objects.logic >= 1);
		const logic = fs.readFileSync(path.join(out, 'selected', 'logic_objects.h'), 'utf8');
		assert.match(logic, /MapObjectKind::Collider/);
		const shapes = fs.readFileSync(path.join(out, 'selected', 'collision_shapes.h'), 'utf8');
		assert.match(shapes, /TILED_COLLISION_SHAPE_COUNT 1u/);
		assert.ok(objects.bytes.sheet > 0);
		assert.equal(objects.bytes.pair, objects.images[0].pair_bytes);
		const compose = JSON.parse(fs.readFileSync(path.join(out, 'compose.json'), 'utf8'));
		assert.equal(compose.stats.skippedRuntimeObjects, 1);
		const selected = JSON.parse(fs.readFileSync(path.join(out, 'selected.json'), 'utf8'));
		assert.ok(selected.objects != null);
		assert.ok(selected.objects.header.endsWith('objects.h'));
		const bundle = fs.readFileSync(path.join(out, 'selected', 'map.bundle'));
		const gameplay = bundle.readUInt32BE(56);
		assert.ok(gameplay > 0);
		const objectAt = gameplay + bundle.readUInt32BE(gameplay + 32);
		assert.equal(bundle.subarray(objectAt, objectAt + 4).toString('ascii'), 'EOBJ');
		assert.equal(bundle.readUInt16BE(objectAt + 6), 1);
		assert.equal(bundle.readUInt16BE(objectAt + 8), 1);
		assert.ok(bundle.readUInt16BE(objectAt + 10) >= 1);
	});

	test('cook: objeto animado no alineado conserva frames y cadencia', () => {
		const out = path.join(temp, 'animated-objects');
		const planFile = path.join(temp, 'animated-plan.json');
		fs.writeFileSync(planFile, JSON.stringify({
			render: { modes: { Objects: 'foreground' } },
			objects: { Objects: { default: 'foreground' } },
		}), 'utf8');
		run(COOK, [ANIM_OBJECTS, '--plan', planFile, '--out', out, '--profiles', '16c', '--select', '16c']);
		const objects = JSON.parse(fs.readFileSync(path.join(out, 'selected', 'objects.json'), 'utf8'));
		assert.equal(objects.foreground, 1);
		assert.equal(objects.images[0].frame_count, 2);
		assert.equal(objects.images[0].animated, true);
		assert.equal(objects.objects[0].x, 11);
		assert.equal(objects.objects[0].y, -13);
		const header = fs.readFileSync(path.join(out, 'selected', 'objects.h'), 'utf8');
		assert.match(header, /kMapObjectAnimations/);
		assert.match(header, /\{128u, 2u, 0u, \{5u,8u/);
	});

	test('cook: fusiona un 2x2 en otro mapa con presupuesto de gids repetidos', () => {
		const out = path.join(temp, 'fused-tiles');
		const planFile = path.join(temp, 'fused-plan.json');
		fs.writeFileSync(planFile, JSON.stringify({
			animations: {
				mode: 'live',
				layers: ['Animated'],
				fusion: { max_cells: 8, max_duplicate_bytes: 8192 },
			},
			layers: { Animated: 'animated' },
		}), 'utf8');
		run(COOK, [FUSED_TILES, '--plan', planFile, '--out', out, '--profiles', '16c', '--select', '16c']);
		const animations = JSON.parse(fs.readFileSync(path.join(out, 'selected', 'animations.json'), 'utf8'));
		assert.equal(animations.fused.length, 1);
		assert.equal(animations.fused[0].width, 32);
		assert.equal(animations.fused[0].height, 32);
		assert.ok(animations.fused[0].bytes > 0);
		assert.ok(animations.fused[0].origin.includes('32x32'));
		const bundle = fs.readFileSync(path.join(out, 'selected', 'map.bundle'));
		const animOffset = bundle.readUInt32BE(48);
		assert.ok(animOffset > 0);
		assert.equal(bundle.subarray(animOffset, animOffset + 4).toString('ascii'), 'EANM');
		assert.ok(bundle.readUInt16BE(animOffset + 6) >= 1);
	});

	test('cook: paleta impuesta (custom)', () => {
		const out = path.join(temp, 'custom');
		const source = path.join(temp, 'profiles', 'profiles', '32c', 'quant', 'palette.json');
		assert.ok(fs.existsSync(source));
		run(COOK, [FIXTURE, '--out', out, '--palette', source, '--planes', '5', '--dither', 'checker', '--select', 'custom']);
		const selected = JSON.parse(fs.readFileSync(path.join(out, 'selected.json'), 'utf8'));
		assert.equal(selected.profile, 'custom');
		assert.equal(selected.planes, 5);
		const proposal = JSON.parse(fs.readFileSync(path.join(out, 'proposal.json'), 'utf8'));
		assert.equal(proposal.profiles[0].name, 'custom');
	});

	test('fuse: clusters rectangulares con la misma cadencia', () => {
		const layer = { cells: [] };
		const frames = [{ ticks: 5 }, { ticks: 5 }];
		const make = (x, y, key, timeline = frames) => ({
			layer, x, y, gid: key, key, frames: timeline, dither: false,
		});
		const g1 = { cells: [make(0, 0, 'a')] };
		const g2 = { cells: [make(1, 0, 'b')] };
		const groups = new Map([['a', g1], ['b', g2]]);
		const fused = findFusedClusters({ layers: [layer], groups });
		assert.equal(fused.length, 1);
		assert.equal(fused[0].cells.length, 2);
		assert.equal(fused[0].maxx - fused[0].minx, 1);

		const gapLayer = { cells: [] };
		const g3 = { cells: [make(0, 0, 'c')] };
		const g4 = { cells: [make(2, 0, 'd')] };
		const gap = findFusedClusters({ layers: [gapLayer], groups: new Map([['c', g3], ['d', g4]]) });
		assert.equal(gap.length, 0, 'un hueco rompe la fusión');

		const slow = [{ ticks: 5 }, { ticks: 7 }];
		const g5 = { cells: [make(0, 0, 'e')] };
		const g6 = { cells: [make(1, 0, 'f', slow)] };
		const mismatch = findFusedClusters({ layers: [layer], groups: new Map([['e', g5], ['f', g6]]) });
		assert.equal(mismatch.length, 0, 'cadencias distintas no se fusionan');

		const g7 = { cells: [make(0, 0, 'g'), make(1, 0, 'g')] };
		const g8 = { cells: [make(0, 1, 'h'), make(1, 1, 'h')] };
		const repeated = new Map([['g', g7], ['h', g8]]);
		const noBudget = findFusedClusters({ layers: [layer], groups: repeated });
		assert.equal(noBudget.length, 0, 'gids repetidos: sin presupuesto no se fusionan');
		const budget = findFusedClusters({
			layers: [layer], groups: repeated, tile: 16, planes: 6, maxDuplicateBytes: 4096,
		});
		assert.equal(budget.length, 1, 'gids repetidos: el presupuesto permite fusionar');
		assert.equal(budget[0].duplicate_bytes, 1536);
		assert.equal(budget[0].jobs_saved, 6);
	});
} finally {
	try {
		fs.rmSync(temp, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
	} catch (error) {
		if (error.code !== 'EPERM' && error.code !== 'EBUSY') throw error;
	}
}

console.log(`\n[tiled-cook] ${failures === 0 ? 'OK' : 'FALLO'}: ${failures} fallo(s).`);
process.exit(failures === 0 ? 0 : 1);
