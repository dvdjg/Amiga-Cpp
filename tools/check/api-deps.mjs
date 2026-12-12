#!/usr/bin/env node
// Gate del presupuesto de dependencias de la fachada pública.
//
// Cuenta las cabeceras transitivas que arrastra cada fachada de `eng/api` usando
// el compilador host (`-M`) y falla si una fachada crece por encima de su
// baseline. El baseline se actualiza a mano tras una reducción deliberada:
//
//   node tools/check/api-deps.mjs --update-baseline
//
// Uso normal (en la pasada completa de host tests):
//   node tools/check/api-deps.mjs
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const BASELINE = path.join(ROOT, 'tools/check/api-deps-baseline.json');
const FACADES = ['core', 'debug', 'audio', 'ui', 'render', 'world', 'game', 'api'];
const CXX = process.env.CXX || 'g++';
const update = process.argv.includes('--update-baseline');

function countHeaders(facade) {
	const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'eng-api-deps-'));
	const src = path.join(tmp, 'probe.cpp');
	fs.writeFileSync(src, `#include <eng/api/${facade}.hpp>\n`, 'utf8');
	const dep = path.join(tmp, 'probe.d');
	const out = spawnSync(CXX, ['-std=gnu++23', '-I', path.join(ROOT, 'engine/include'), '-M', '-MF', dep, src], {
		encoding: 'utf8',
	});
	if (out.error || out.status !== 0) {
		const detail = out.error ? out.error.message : out.stderr.trim().split('\n').slice(0, 3).join(' ');
		fs.rmSync(tmp, { recursive: true, force: true });
		throw new Error(`${facade}: no se pudo obtener el grafo con ${CXX}: ${detail}`);
	}
	const text = fs.readFileSync(dep, 'utf8').replace(/\\\r?\n/g, ' ');
	fs.rmSync(tmp, { recursive: true, force: true });
	const headers = new Set();
	const engineRoot = path.join(ROOT, 'engine/include').replaceAll('\\', '/');
	for (const token of text.split(/\s+/)) {
		if (!/\.(hpp|h)$/i.test(token)) continue;
		const file = path.resolve(ROOT, token).replaceAll('\\', '/');
		if (file.startsWith(engineRoot)) headers.add(file);
	}
	return headers.size;
}

const counts = {};
for (const facade of FACADES) counts[facade] = countHeaders(facade);

if (update) {
	fs.writeFileSync(BASELINE, `${JSON.stringify(counts, null, 2)}\n`, 'utf8');
	console.log(`[api-deps] baseline actualizado: ${BASELINE}`);
	process.exit(0);
}

const baseline = JSON.parse(fs.readFileSync(BASELINE, 'utf8'));
const problems = [];
for (const facade of FACADES) {
	const limit = baseline[facade];
	const count = counts[facade];
	if (limit === undefined) {
		problems.push(`${facade}: sin baseline (${count})`);
	} else if (count > limit) {
		problems.push(`${facade}: ${count} > baseline ${limit}`);
	}
}
if (problems.length) {
	for (const p of problems) console.error(`[api-deps] FAIL: ${p}`);
	console.error('[api-deps] Si la subida es deliberada, actualiza tools/check/api-deps-baseline.json con --update-baseline.');
	process.exit(1);
}
console.log(`[api-deps] OK: ${FACADES.length} fachadas dentro del presupuesto (${FACADES.map((f) => `${f}=${counts[f]}`).join(', ')}).`);
