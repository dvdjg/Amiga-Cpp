#!/usr/bin/env node
// Agrupa tiles por bandas espaciales y duplica los compartidos entre bandas.
// Cada banda ocupa una página; una celda solo referencia la página de su banda.
// Genera un MapBundle v2 plano (sin EANM/EOBJ/EGMP) y el banco X-Limited por
// páginas, listo para PagedLevelPresenter.
//
// Uso:
//   node tools/tiled/page-band-bank.mjs --bundle map.bundle --raw tilebank.raw.bin \
//     --out out/assets/tiled/foo-band --band-rows 16 --page-tiles 560

import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { packMapBundleV2, bundleHeader } from './map_bundle.mjs';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const EMIT = path.join(ROOT, 'tools/ehb/emit-xlimited-bank.mjs');
const arg = (name, fallback = null) => {
	const at = process.argv.indexOf(name);
	return at >= 0 ? process.argv[at + 1] : fallback;
};
const bundlePath = arg('--bundle');
const rawPath = arg('--raw');
const outDir = arg('--out');
const bandRows = Number(arg('--band-rows', '16'));
const pageTiles = Number(arg('--page-tiles', '560'));
const bandAxis = arg('--band-axis', 'y');
if (!bundlePath || !rawPath || !outDir || bandRows <= 0 || pageTiles <= 0) {
	console.error('[page-band] uso: --bundle <map.bundle> --raw <raw> --out <dir> --band-rows 16 --page-tiles 560');
	process.exit(2);
}
const bundle = Buffer.from(fs.readFileSync(bundlePath));
const version = bundle.readUInt16BE(4);
if (version !== 2 && version !== 3) throw new Error('[page-band] bundle v2/v3 requerido');
const tileW = bundle[8];
const tileH = bundle[9];
const planes = bundle[10];
const layerCount = bundle.readUInt16BE(12);
const paletteCount = bundle.readUInt16BE(14);
const oldTileCount = bundle.readUInt16BE(16);
const visualCount = bundle.readUInt16BE(18);
const layersAt = bundle.readUInt32BE(24);
const paletteAt = bundle.readUInt32BE(28);
const catalogAt = bundle.readUInt32BE(36);
const oldCatalog = Array.from({ length: visualCount }, (_, i) => bundle.readUInt16BE(catalogAt + i * 2));
const oldLayers = [];
for (let i = 0; i < layerCount; i++) {
	const at = layersAt + i * 32;
	const width = bundle.readUInt16BE(at + 4);
	const height = bundle.readUInt16BE(at + 6);
	const cellsAt = bundle.readUInt32BE(at + 20);
	const cellsBytes = bundle.readUInt32BE(at + 24);
	const cells = [];
	for (let off = 0; off < cellsBytes; off += 2) cells.push(bundle.readUInt16BE(cellsAt + off));
	oldLayers.push({
		id: bundle.readUInt16BE(at + 0),
		mode: bundle.readUInt16BE(at + 2),
		width, height, cells,
		originX: bundle.readInt16BE(at + 8),
		originY: bundle.readInt16BE(at + 10),
		wrapX: bundle.readUInt16BE(at + 12),
		wrapY: bundle.readUInt16BE(at + 14),
		emptyTile: bundle.readUInt16BE(at + 16),
	});
}

const tileBytes = tileW * tileH;
const raw = fs.readFileSync(rawPath);
if (raw.length < oldTileCount * tileBytes) throw new Error('[page-band] raw demasiado corto');

const bandSize = bandRows;
const bandCount = bandAxis === 'x'
	? Math.ceil(Math.max(...oldLayers.map((l) => l.width)) / bandSize)
	: Math.ceil(Math.max(...oldLayers.map((l) => l.height)) / bandSize);
const bands = Array.from({ length: bandCount }, () => new Map());
const visualForBandTile = new Map();
const visualToPhysical = [];
let nextVisual = 0;
for (let band = 0; band < bandCount; band++) {
	for (const layer of oldLayers) {
		if (bandAxis === 'x') {
			for (let y = 0; y < layer.height; y++) {
				for (let x = band * bandSize; x < Math.min(layer.width, (band + 1) * bandSize); x++) {
				const visual = layer.cells[y * layer.width + x];
				if (visual === 0xffff) continue;
				const oldTile = visual < visualCount ? oldCatalog[visual] : visual;
				if (oldTile >= oldTileCount) continue;
				const key = `${band}:${oldTile}`;
				if (!visualForBandTile.has(key)) {
					const local = bands[band].get(oldTile) ?? bands[band].size;
					bands[band].set(oldTile, local);
					visualForBandTile.set(key, nextVisual);
					visualToPhysical.push(band * pageTiles + local);
					++nextVisual;
				}
				}
			}
		} else {
			for (let y = band * bandSize; y < Math.min(layer.height, (band + 1) * bandSize); y++) {
				for (let x = 0; x < layer.width; x++) {
					const visual = layer.cells[y * layer.width + x];
					if (visual === 0xffff) continue;
					const oldTile = visual < visualCount ? oldCatalog[visual] : visual;
					if (oldTile >= oldTileCount) continue;
					const key = `${band}:${oldTile}`;
					if (!visualForBandTile.has(key)) {
						const local = bands[band].get(oldTile) ?? bands[band].size;
						bands[band].set(oldTile, local);
						visualForBandTile.set(key, nextVisual);
						visualToPhysical.push(band * pageTiles + local);
						++nextVisual;
					}
				}
			}
		}
	}
	if (bands[band].size > pageTiles) {
		throw new Error(`[page-band] banda ${band}: ${bands[band].size} tiles > pageTiles ${pageTiles}`);
	}
}
const newLayers = oldLayers.map((layer) => ({
	id: layer.id, mode: layer.mode, width: layer.width, height: layer.height,
	originX: layer.originX, originY: layer.originY,
	wrapX: layer.wrapX, wrapY: layer.wrapY, emptyTile: layer.emptyTile,
	cells: layer.cells.map((visual, index) => {
		if (visual === 0xffff) return 0xffff;
		const x = index % layer.width;
		const y = Math.floor(index / layer.width);
		const band = bandAxis === 'x' ? Math.floor(x / bandSize) : Math.floor(y / bandSize);
		const oldTile = visual < visualCount ? oldCatalog[visual] : visual;
		return visualForBandTile.get(`${band}:${oldTile}`) ?? 0xffff;
	}),
}));

const groupedRaw = Buffer.alloc(bandCount * pageTiles * tileBytes);
for (let band = 0; band < bandCount; band++) {
	for (const [oldTile, local] of bands[band]) {
		const dst = (band * pageTiles + local) * tileBytes;
		const src = oldTile * tileBytes;
		raw.copy(groupedRaw, dst, src, src + tileBytes);
	}
}

const palette = [];
for (let i = 0; i < paletteCount; i++) {
	const word = bundle.readUInt16BE(paletteAt + i * 2);
	palette.push([((word >> 8) & 0xf) << 4, ((word >> 4) & 0xf) << 4, (word & 0xf) << 4]);
}
fs.mkdirSync(outDir, { recursive: true });
const rawOut = path.join(outDir, 'tilebank.band.raw.bin');
const xlOut = path.join(outDir, 'tilebank.xlimited.bin');
const xlHOut = path.join(outDir, 'tilebank.xlimited.h');
fs.writeFileSync(rawOut, groupedRaw);
const emit = spawnSync(process.execPath, [
	EMIT, '--tw', String(tileW), '--th', String(tileH), '--planes', String(planes),
	'--in', rawOut, '--out-bin', xlOut, '--out-h', xlHOut,
], { cwd: ROOT, encoding: 'utf8' });
if (emit.status !== 0) throw new Error(`[page-band] emit falló\n${emit.stdout}\n${emit.stderr}`);
const tileCount = bandCount * pageTiles;
const packed = packMapBundleV2({
	tileWidth: tileW, tileHeight: tileH, planes,
	tileCount, bankBytes: fs.statSync(xlOut).size,
	palette, catalog: visualToPhysical, layers: newLayers,
});
fs.writeFileSync(path.join(outDir, 'map.bundle'), packed);
fs.writeFileSync(path.join(outDir, 'map_bundle.h'), bundleHeader('kMapBundle', packed), 'utf8');
fs.writeFileSync(path.join(outDir, 'page-band.json'), JSON.stringify({
	bandRows, bandAxis, pageTiles, bandCount, tileCount, visualCount: nextVisual,
	bands: bands.map((b) => [...b.keys()]),
}, null, 2));
console.log(`[page-band] ${outDir}: ${bandCount} páginas de ${pageTiles}, ${nextVisual} visuales, ${tileCount} tiles físicos`);
