#!/usr/bin/env node
// Reordena el banco de tiles por primera aparición en el mapa y reescribe el
// catálogo VisualId->tile del MapBundle. Las celdas no cambian; el runtime sigue
// resolviendo VisualId, pero las páginas consecutivas quedan agrupadas por uso.
//
// Uso:
//   node tools/tiled/page-group-bank.mjs \
//     --bundle out/assets/tiled/beginning-fields/selected/map.bundle \
//     --raw out/assets/tiled/beginning-fields/profiles/ehb/tilebank.raw.bin \
//     --out out/assets/tiled/beginning-fields-paged
//
// Salida: map.bundle, tilebank.xlimited.bin, tilebank.xlimited.h, page-order.json.

import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const EMIT = path.join(ROOT, 'tools/ehb/emit-xlimited-bank.mjs');
const arg = (name, fallback = null) => {
	const at = process.argv.indexOf(name);
	return at >= 0 ? process.argv[at + 1] : fallback;
};
const bundlePath = arg('--bundle');
const rawPath = arg('--raw');
const outDir = arg('--out');
const pageTiles = arg('--page-tiles', null) == null ? 0 : Number(arg('--page-tiles'));
if (!bundlePath || !rawPath || !outDir) {
	console.error('[page-group] uso: --bundle <map.bundle> --raw <tilebank.raw.bin> --out <dir>');
	process.exit(2);
}

const bundle = Buffer.from(fs.readFileSync(bundlePath));
const version = bundle.readUInt16BE(4);
if (version !== 2 && version !== 3) throw new Error(`[page-group] MapBundle v${version} no soportado`);
const headerSize = version === 3 ? 64 : 56;
if (bundle.length < headerSize) throw new Error('[page-group] bundle truncado');
const tileW = bundle[8];
const tileH = bundle[9];
const planes = bundle[10];
const layerCount = bundle.readUInt16BE(12);
const tileCount = bundle.readUInt16BE(16);
const visualCount = bundle.readUInt16BE(18);
const layersAt = bundle.readUInt32BE(24);
const catalogAt = bundle.readUInt32BE(36);
if (catalogAt + visualCount * 2 > bundle.length) throw new Error('[page-group] catálogo fuera de rango');

const catalog = Array.from({ length: visualCount }, (_, i) => bundle.readUInt16BE(catalogAt + i * 2));
const firstUse = new Int32Array(tileCount).fill(-1);
let serial = 0;
for (let layer = 0; layer < layerCount; ++layer) {
	const at = layersAt + layer * 32;
	const cellsAt = bundle.readUInt32BE(at + 20);
	const cellsBytes = bundle.readUInt32BE(at + 24);
	for (let off = 0; off + 1 < cellsBytes; off += 2) {
		const visual = bundle.readUInt16BE(cellsAt + off);
		if (visual === 0xffff) continue;
		const tile = visual < visualCount ? catalog[visual] : visual;
		if (tile < tileCount && firstUse[tile] < 0) firstUse[tile] = serial++;
	}
}
const order = Array.from({ length: tileCount }, (_, i) => i)
	.sort((a, b) => (firstUse[a] < 0 ? 0x7fffffff : firstUse[a]) - (firstUse[b] < 0 ? 0x7fffffff : firstUse[b]) || a - b);
const oldToNew = new Uint16Array(tileCount);
order.forEach((old, next) => { oldToNew[old] = next; });

const tileBytes = tileW * tileH;
const raw = fs.readFileSync(rawPath);
if (raw.length < tileCount * tileBytes) throw new Error(`[page-group] raw ${raw.length} < ${tileCount * tileBytes}`);
const groupedRaw = Buffer.alloc(order.length * tileBytes);
order.forEach((old, next) => raw.copy(groupedRaw, next * tileBytes, old * tileBytes, old * tileBytes + tileBytes));

fs.mkdirSync(outDir, { recursive: true });
const groupedBundle = Buffer.from(bundle);
if (pageTiles > 0 && version === 3) {
	const gameplayAt = bundle.readUInt32BE(56);
	const gameplayBytes = bundle.readUInt32BE(60);
	if (gameplayAt !== 0 && gameplayBytes >= 48) groupedBundle.writeUInt16BE(pageTiles, gameplayAt + 46);
}
for (let visual = 0; visual < visualCount; ++visual) {
	const old = catalog[visual];
	const next = old < tileCount ? oldToNew[old] : old;
	groupedBundle.writeUInt16BE(next, catalogAt + visual * 2);
}
const bundleOut = path.join(outDir, 'map.bundle');
const rawOut = path.join(outDir, 'tilebank.grouped.raw.bin');
const xlOut = path.join(outDir, 'tilebank.xlimited.bin');
const xlHOut = path.join(outDir, 'tilebank.xlimited.h');
fs.writeFileSync(bundleOut, groupedBundle);
fs.writeFileSync(rawOut, groupedRaw);
const emit = spawnSync(process.execPath, [
	EMIT, '--tw', String(tileW), '--th', String(tileH), '--planes', String(planes),
	'--in', rawOut, '--out-bin', xlOut, '--out-h', xlHOut,
], { cwd: ROOT, encoding: 'utf8' });
if (emit.status !== 0) throw new Error(`[page-group] emit falló\n${emit.stdout}\n${emit.stderr}`);
fs.writeFileSync(path.join(outDir, 'page-order.json'), JSON.stringify({
	tileCount, visualCount, pageOrder: order, firstUse: [...firstUse],
}, null, 2));
console.log(`[page-group] ${outDir}: ${tileCount} tiles, ${visualCount} visuales, ${raw.length} B raw`);
