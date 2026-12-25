#!/usr/bin/env node
// Compila y ejecuta los ejemplos de contrato del nivel D (`tests/contract/api_v1/*.cpp`).
//
// Cada ejemplo incluye SOLO `<eng/api/game_api.hpp>` (más cabeceras estándar si hace falta) y
// valida con el compilador de host del repo los tipos y el ciclo de vida del contrato v0.1:
// `eng::run_game` ejecuta en host un número acotado de frames con un backend mínimo, por lo que
// los ejemplos terminan solos. La validación en A500 real (píxeles, audio, fps) se hace en R1/R2.
//
// Uso (desde la raíz del repo):
//   node tests/contract/api_v1/run.mjs
//   node tests/contract/api_v1/run.mjs --keep
//
// Variables de entorno:
//   CXX   compilador de host (por defecto `g++`)
//   CXXFLAGS  banderas extra opcionales (se añaden a las de contrato)
import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(HERE, '../../..');
const OUT = path.join(ROOT, 'out/tmp/api_v1_contract');
const KEEP = process.argv.includes('--keep');
const CXX = process.env.CXX || 'g++';
const EXTRA = (process.env.CXXFLAGS || '').split(/\s+/).filter(Boolean);
const EXE = process.platform === 'win32' ? '.exe' : '';

const BASE_FLAGS = [
	'-std=gnu++23',
	`-I${path.join(ROOT, 'engine/include')}`,
	'-Wall',
	'-Wextra',
	'-Werror=narrowing',
	'-fno-rtti',
	'-O0',
	...EXTRA,
];

function run(cmd, args) {
	return spawnSync(cmd, args, { cwd: ROOT, encoding: 'utf8' });
}

if (run(CXX, ['--version']).status !== 0) {
	console.error(`[api_v1] ERROR: no se encontró el compilador de host '${CXX}' (usa CXX=...).`);
	process.exit(1);
}

fs.mkdirSync(OUT, { recursive: true });
const examples = fs
	.readdirSync(HERE)
	.filter((f) => f.endsWith('.cpp'))
	.sort();
if (examples.length === 0) {
	console.error('[api_v1] ERROR: no hay ejemplos .cpp en tests/contract/api_v1.');
	process.exit(1);
}

let failures = 0;
for (const file of examples) {
	const name = path.basename(file, '.cpp');
	const src = path.join(HERE, file);
	const bin = path.join(OUT, name + EXE);
	const compile = run(CXX, [...BASE_FLAGS, src, '-o', bin]);
	if (compile.status !== 0) {
		failures += 1;
		console.error(`[api_v1] COMPILA FAIL: ${file}`);
		if (compile.stdout) process.stdout.write(compile.stdout);
		if (compile.stderr) process.stderr.write(compile.stderr);
		continue;
	}
	const exec = run(bin, []);
	if (exec.status !== 0) {
		failures += 1;
		console.error(`[api_v1] EJECUTA FAIL: ${file} (exit ${exec.status})`);
		if (exec.stdout) process.stdout.write(exec.stdout);
		if (exec.stderr) process.stderr.write(exec.stderr);
		continue;
	}
	const line = (exec.stdout || '').trim().split(/\r?\n/).pop() || 'OK';
	console.log(`[api_v1] PASS: ${file} -> ${line}`);
}

if (!KEEP) {
	try {
		fs.rmSync(OUT, { recursive: true, force: true });
	} catch {
		// El directorio de salida es temporal (out/tmp); un fallo de limpieza no cambia el gate.
	}
}

if (failures > 0) {
	console.error(`[api_v1] FAIL: ${failures} ejemplo(s) de contrato fallaron.`);
	process.exit(1);
}
console.log(`[api_v1] OK: ${examples.length} ejemplo(s) de contrato compilan y ejecutan (host).`);
