#!/usr/bin/env node
// Convierte un viewer `.cpp` de png2amiga en un asset del engine Amiga-Cpp.
//
// Soporta los dos formatos de datos del viewer:
//   - **Strips** (`--strips`): `*_strips_copper_list`, 62 palabras por línea
//     (9 MOVEs base + WAIT1 + 20 MOVEs de tira + WAIT2).
//   - **Sliced** (`--sliced`, también HAM6+sliced): `*_copper_n_hi`,
//     `*_copper_off_hi` y `*_copper_hi` (cambios de paleta por línea).
//
// El prefijo de los símbolos se autodetecta (`<prefix>_planes`), y el modo
// (single/DPF/HAM) se lee de la cabecera del viewer. La salida es independiente
// del prefijo: `<name>_planes.bin`, `<name>_strips.bin` y `<name>_asset.h`.
//
// Uso:
//   node tools/assets/png2amiga-viewer-to-asset.mjs \
//     --input assets/amiga/fromthe/fromthe.cpp --name fromthe --out out/assets/fromthe
//   node tools/assets/png2amiga-viewer-to-asset.mjs --self-test
import fs from 'node:fs';
import path from 'node:path';
import process from 'node:process';

const args = process.argv.slice(2);
function arg(name, fallback) {
	const i = args.indexOf(name);
	return i >= 0 && i + 1 < args.length ? args[i + 1] : fallback;
}

function arrayWords(lines, symbol) {
	const start = lines.findIndex(
		(l) => l.includes(`static const UWORD ${symbol}`) || l.includes(`const UWORD ${symbol}`));
	if (start < 0) throw new Error(`no encuentro el array ${symbol}`);
	const words = [];
	for (let i = start + 1; i < lines.length; i++) {
		const m = lines[i].match(/0x[0-9A-Fa-f]+/g);
		if (m) for (const h of m) words.push(parseInt(h, 16) & 0xffff);
		if (lines[i].includes('};')) break;
	}
	return words;
}

function arrayNumbers(lines, symbol) {
	const start = lines.findIndex((l) => l.includes(`${symbol}[`));
	if (start < 0) throw new Error(`no encuentro el array ${symbol}`);
	const values = [];
	for (let i = start + 1; i < lines.length; i++) {
		const m = lines[i].match(/\b(?:0x[0-9A-Fa-f]+|\d+)\b/g);
		if (m) for (const h of m) values.push(Number(h));
		if (lines[i].includes('};')) break;
	}
	return values;
}

function copperEntries(lines, symbol) {
	const start = lines.findIndex((l) => l.includes(`${symbol}[`));
	if (start < 0) throw new Error(`no encuentro el array ${symbol}`);
	const values = [];
	for (let i = start + 1; i < lines.length; i++) {
		const re = /\{\s*(\d+)\s*,\s*0x([0-9A-Fa-f]+)\s*\}/g;
		let m;
		while ((m = re.exec(lines[i])) !== null) {
			values.push({ reg: Number(m[1]), color: parseInt(m[2], 16) & 0xffff });
		}
		if (lines[i].includes('};')) break;
	}
	return values;
}

function parseViewerHeader(lines) {
	const image = lines.map((l) => /\/\/ Image:\s+(\d+)x(\d+)/.exec(l)).find(Boolean);
	const bitplane = lines
		.map((l) => /\/\/ Bitplane:\s+(\d+) bytes \((\d+) planes, (\d+) bytes\/row\)/.exec(l))
		.find(Boolean);
	const mode = lines.map((l) => /\/\/ Mode:\s+(.+)/.exec(l)).find(Boolean);
	if (!image || !bitplane || !mode) {
		throw new Error('cabecera del viewer incompleta (Image/Bitplane/Mode)');
	}
	const label = mode[1].trim();
	return {
		width: Number(image[1]),
		height: Number(image[2]),
		planes: Number(bitplane[2]),
		bytesPerRow: Number(bitplane[3]),
		label,
		dpf: label.includes('DPF'),
		ham: label.includes('HAM'),
		strips: label.includes('Strips'),
		sliced: label.includes('Sliced'),
	};
}

function findPrefix(lines) {
	const re = /static const UWORD\s+([A-Za-z_]\w*)_planes\s*\[/;
	for (const line of lines) {
		const m = re.exec(line);
		if (m) return m[1];
	}
	throw new Error('no encuentro <prefix>_planes en el viewer');
}

const hex = (v, w) => `0x${v.toString(16).toUpperCase().padStart(w, '0')}`;
const fmtWords = (arr, perLine) => {
	const out = [];
	for (let i = 0; i < arr.length; i += perLine) {
		out.push('    ' + arr.slice(i, i + perLine).map((v) => hex(v, 4)).join(', ') + ',');
	}
	return out.join('\n');
};

function emitHeader({ name, width, height, planes, bytesPerRow, palette, baseMoves, movesPerLine, dpf, ham }) {
	const paletteCount = palette.length;
	const rowBytes = bytesPerRow * planes;
	const planeBytes = rowBytes * height;
	const entryMoves = baseMoves + movesPerLine;
	const header = `// Generado por tools/assets/png2amiga-viewer-to-asset.mjs desde
// ${name} (viewer de png2amiga). No editar a mano.
#pragma once

namespace ${name}_asset {
inline constexpr unsigned kWidth = ${width}u;
inline constexpr unsigned kImageHeight = ${height}u;
inline constexpr unsigned kPlanes = ${planes}u;
inline constexpr unsigned kBytesPerRow = ${bytesPerRow}u;
inline constexpr unsigned kRowBytes = ${rowBytes}u;
inline constexpr unsigned kPlaneBytes = ${planeBytes}u;
inline constexpr unsigned kStripLines = ${height}u;
inline constexpr unsigned kPaletteCount = ${paletteCount}u;
inline constexpr unsigned kBaseMoves = ${baseMoves}u;
inline constexpr unsigned kMovesPerLine = ${movesPerLine}u;
inline constexpr unsigned kEntryMoves = ${entryMoves}u;
inline constexpr unsigned kDpf = ${dpf ? 1 : 0}u;
inline constexpr unsigned kHam = ${ham ? 1 : 0}u;
inline constexpr unsigned kFirstRasterLine = 44u;
inline constexpr unsigned kWait1Hpos = 0x38u;
inline constexpr unsigned kWait2Hpos = 0xE0u;

inline constexpr unsigned short kPalette[${paletteCount}] = {
${fmtWords(palette, 8)}
};
} // namespace ${name}_asset

extern "C" const unsigned short ${name}_planes[];
extern "C" const unsigned short ${name}_strips[];
`;
	return { header, planeBytes, entryMoves };
}

function convert(input, name, outDir) {
	const src = fs.readFileSync(input, 'utf8');
	const lines = src.split(/\r?\n/);
	const meta = parseViewerHeader(lines);
	const prefix = findPrefix(lines);
	const planes = arrayWords(lines, `${prefix}_planes`);
	const palette = arrayWords(lines, `${prefix}_palette`);
	const wordsPerRow = meta.width / 16;
	const expectedPlanes = wordsPerRow * meta.planes * meta.height;
	if (planes.length !== expectedPlanes) {
		throw new Error(`planes: ${planes.length} palabras, esperaba ${expectedPlanes}`);
	}
	if (palette.length === 0 || palette.length > 64 || (palette.length & 1) !== 0) {
		throw new Error(`paleta: ${palette.length} colores no válidos`);
	}

	let baseMoves = 0;
	let movesPerLine = 0;
	const moves = [];
	if (meta.strips) {
		const copper = arrayWords(lines, `${prefix}_strips_copper_list`);
		const entryWords = 62;
		baseMoves = 9;
		movesPerLine = 20;
		if (copper.length !== meta.height * entryWords) {
			throw new Error(
				`strips: ${copper.length} palabras, esperaba ${meta.height * entryWords}`);
		}
		for (let y = 0; y < meta.height; y++) {
			const off = y * entryWords;
			for (let i = 0; i < baseMoves + movesPerLine; i++) {
				const pos = off + (i < baseMoves ? i : baseMoves + 1 + (i - baseMoves)) * 2;
				const reg = copper[pos];
				const val = copper[pos + 1];
				if ((reg & 1) !== 0 || (reg & 0x1fe) < 0x180 || (reg & 0x1fe) > 0x1be) {
					throw new Error(`linea ${y}: MOVE ${i} con registro 0x${reg.toString(16)}`);
				}
				moves.push([((reg & 0x1fe) - 0x180) >> 1, val]);
			}
			const wait1 = copper[off + baseMoves * 2];
			const wait2 = copper[off + (baseMoves + 1 + movesPerLine) * 2];
			const vp = (44 + y) & 0xff;
			if (wait1 !== (((vp << 8) | 0x39) & 0xffff) ||
			    wait2 !== (((vp << 8) | 0xe1) & 0xffff)) {
				throw new Error(`linea ${y}: WAITs 0x${wait1.toString(16)}/0x${wait2.toString(16)}`);
			}
		}
	} else if (meta.sliced) {
		const n = arrayNumbers(lines, `${prefix}_copper_n_hi`);
		const off = arrayNumbers(lines, `${prefix}_copper_off_hi`);
		const entries = copperEntries(lines, `${prefix}_copper_hi`);
		if (n.length !== meta.height || off.length !== meta.height) {
			throw new Error(`sliced: ${n.length}/${off.length} lineas, esperaba ${meta.height}`);
		}
		baseMoves = Math.max(...n);
		movesPerLine = 0;
		for (let y = 0; y < meta.height; y++) {
			const count = n[y];
			const start = off[y];
			if (start + count > entries.length) {
				throw new Error(`linea ${y}: cambios fuera de rango`);
			}
			for (let i = 0; i < baseMoves; i++) {
				const e = i < count ? entries[start + i] : { reg: 0, color: 0 };
				moves.push([e.reg & 31, e.color]);
			}
		}
	} else {
		throw new Error(`modo del viewer no soportado: ${meta.label}`);
	}

	const { header, planeBytes } = emitHeader({
		name,
		width: meta.width,
		height: meta.height,
		planes: meta.planes,
		bytesPerRow: meta.bytesPerRow,
		palette,
		baseMoves,
		movesPerLine,
		dpf: meta.dpf,
		ham: meta.ham,
	});

	fs.mkdirSync(outDir, { recursive: true });
	const planesBin = Buffer.alloc(planes.length * 2);
	for (let i = 0; i < planes.length; i++) planesBin.writeUInt16BE(planes[i], i * 2);
	fs.writeFileSync(path.join(outDir, `${name}_planes.bin`), planesBin);

	const stripsBin = Buffer.alloc(moves.length * 4);
	let p = 0;
	for (const [idx, val] of moves) {
		stripsBin.writeUInt16BE(idx, p);
		p += 2;
		stripsBin.writeUInt16BE(val, p);
		p += 2;
	}
	fs.writeFileSync(path.join(outDir, `${name}_strips.bin`), stripsBin);
	fs.writeFileSync(path.join(outDir, `${name}_asset.h`), header);

	console.log(`[png2amiga-viewer-to-asset] ${input} -> ${outDir}`);
	console.log(`  prefijo=${prefix} modo=${meta.label}`);
	console.log(`  planes: ${planes.length} palabras (${planeBytes} B), ${meta.width}x${meta.height}x${meta.planes}`);
	console.log(`  moves: ${baseMoves} base + ${movesPerLine} tira = ${baseMoves + movesPerLine}/linea (${stripsBin.length} B)`);
	console.log(`  paleta: ${palette.length} colores`);
}

function selfTest() {
	const dir = path.join('out', 'tmp', 'png2amiga-viewer-to-asset-selftest');
	fs.mkdirSync(dir, { recursive: true });
	const stripsWords = [];
	for (let i = 0; i < 9; i++) stripsWords.push(0x0180 + i * 2, 0x100 + i);
	stripsWords.push(0x2c39, 0xfffe);
	for (let i = 0; i < 20; i++) stripsWords.push(0x0192, 0x200 + i);
	stripsWords.push(0x2ce1, 0xfffe);
	const stripsViewer = `// Image:    16x1, OCS (12-bit palette)
// Mode:     lores 1bpl + Strips
// Bitplane: 2 bytes (1 planes, 2 bytes/row)
static const UWORD test_planes[] = {
    0x1234
};
static const UWORD test_palette[] = {
    0x0000, 0x0FFF, 0x0F00, 0x00F0
};
static const UWORD test_strips_copper_list[62] = {
    ${stripsWords.map((v) => hex(v, 4)).join(',')}
};
`;
	fs.writeFileSync(path.join(dir, 'strips.cpp'), stripsViewer);
	const slicedViewer = `// Image:    16x1, OCS (12-bit palette)
// Mode:     lores 1bpl + Sliced
// Bitplane: 2 bytes (1 planes, 2 bytes/row)
static const UWORD test_planes[] = {
    0x1234
};
static const UWORD test_palette[] = {
    0x0000, 0x0FFF, 0x0F00, 0x00F0
};
static const UBYTE test_copper_n_hi[1] = {
    1
};
static const USHORT test_copper_off_hi[1] = {
    0
};
static const struct CopperEntry test_copper_hi[1] = {
    {9,0x0123}
};
`;
	fs.writeFileSync(path.join(dir, 'sliced.cpp'), slicedViewer);

	convert(path.join(dir, 'strips.cpp'), 'test_strips', dir);
	convert(path.join(dir, 'sliced.cpp'), 'test_sliced', dir);
	const stripsHeader = fs.readFileSync(path.join(dir, 'test_strips_asset.h'), 'utf8');
	const slicedHeader = fs.readFileSync(path.join(dir, 'test_sliced_asset.h'), 'utf8');
	const stripsBin = fs.readFileSync(path.join(dir, 'test_strips_strips.bin'));
	const slicedBin = fs.readFileSync(path.join(dir, 'test_sliced_strips.bin'));
	const ok =
		stripsHeader.includes('kBaseMoves = 9u') &&
		stripsHeader.includes('kMovesPerLine = 20u') &&
		stripsHeader.includes('kEntryMoves = 29u') &&
		slicedHeader.includes('kBaseMoves = 1u') &&
		slicedHeader.includes('kMovesPerLine = 0u') &&
		slicedHeader.includes('kEntryMoves = 1u') &&
		stripsBin.length === 29 * 4 &&
		slicedBin.length === 4 &&
		slicedBin.readUInt16BE(0) === 9 &&
		slicedBin.readUInt16BE(2) === 0x0123;
	if (!ok) {
		console.error('[self-test] FAIL');
		process.exit(1);
	}
	console.log('[self-test] OK: prefijo, strips y sliced');
}

const self = args.includes('--self-test');
if (self) {
	selfTest();
} else {
	const input = arg('--input', 'assets/amiga/fromthe/fromthe.cpp');
	const name = arg('--name', 'fromthe');
	const outDir = arg('--out', `out/assets/${name}`);
	convert(input, name, outDir);
}
