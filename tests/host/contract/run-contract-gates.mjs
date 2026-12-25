#!/usr/bin/env node
// Runner de apoyo de contrato API v1 (H2, R0).
//
// Ejecuta:
//  (a) el check de contrato de H0 (`tools/check/api-contract.mjs` o `.sh`) sobre
//      `games/700_arkanoid/src` si existe la herramienta y el juego; falla con mensaje
//      claro si reporta violaciones. Mientras H0/H1 no los creen, informa SKIP.
//      Para autotest usa `--api-contract <script>` y `--src-dir <dir>` con un checker
//      simulado (`fixtures/mock-api-contract.mjs`) sobre fixtures bloqueado/limpio.
//  (b) el clasificador fps estable compartido (`games/700_arkanoid/analyze-lib.mjs`)
//      contra los casos JSON de `fixtures/fps-cases/` (mediana, ventanas, dispersión,
//      cuantización y entrada inválida), y el CLI `analyze-fps.mjs` sobre los mismos.
//  (c) si existen `tests/contract/api_v1` y `engine/include/eng/api/game_api.hpp`,
//      valida que cada ejemplo solo incluya `<eng/api/game_api.hpp>` como header del
//      engine y lo compila con `CXX` (def. g++). Si faltan (H0), informa SKIP.
//
// Uso: node tests/host/contract/run-contract-gates.mjs
//      [--api-contract <script>] [--src-dir <dir>] [--examples-dir <dir>]
//      [--game-api <fichero>] [--no-fixtures]
// Sale 0 si todo lo ejecutado pasa (aunque haya SKIP por dependencias ausentes) y 1 si falla.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath, pathToFileURL } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(HERE, '../../..');
const { classifyFps, FPS_THRESHOLD } = await import(
	pathToFileURL(path.join(ROOT, 'games/700_arkanoid/analyze-lib.mjs')).href
);
const ANALYZE_CLI = path.join(ROOT, 'games/700_arkanoid/analyze-fps.mjs');

const argv = process.argv.slice(2);
const opt = (name, fallback = '') => {
	const i = argv.indexOf(name);
	return i >= 0 && argv[i + 1] !== undefined ? argv[i + 1] : fallback;
};
const apiContractArg = opt('--api-contract', '');
const srcDirArg = opt('--src-dir', '');
const examplesDirArg = opt('--examples-dir', '');
const gameApiArg = opt('--game-api', '');
const noFixtures = argv.includes('--no-fixtures');

const skipped = [];
const failures = [];
const passes = [];
const log = (msg) => console.log(msg);

// ---------- (a) check de includes/símbolos (H0) ----------
function detectApiContract() {
	if (apiContractArg) return apiContractArg;
	for (const rel of ['tools/check/api-contract.mjs', 'tools/check/api-contract.sh']) {
		const p = path.join(ROOT, rel);
		if (fs.existsSync(p)) return p;
	}
	return '';
}

function runApiContract(checkPath, srcDir) {
	const ext = path.extname(checkPath).toLowerCase();
	let cmd;
	let args;
	if (ext === '.mjs' || ext === '.js') {
		cmd = process.execPath;
		args = [checkPath, srcDir];
	} else if (ext === '.sh') {
		cmd = 'bash';
		args = [checkPath, srcDir];
	} else {
		return { ok: false, missingDependency: false, output: `extensión de checker no soportada: ${checkPath}` };
	}
	const res = spawnSync(cmd, args, { cwd: ROOT, encoding: 'utf8' });
	const combined = `${res.stdout ?? ''}${res.stderr ?? ''}`.trim();
	if (res.error) {
		return { ok: false, missingDependency: false, output: `no se pudo ejecutar ${cmd}: ${res.error.message}` };
	}
	return { ok: res.status === 0, status: res.status, output: combined, missingDependency: false };
}

const checkPath = detectApiContract();
const srcDir = path.resolve(ROOT, srcDirArg || 'games/700_arkanoid/src');
if (!checkPath) {
	skipped.push('api-contract: falta tools/check/api-contract.{mjs,sh} (dependencia H0)');
	log('[contract-gates] SKIP api-contract: falta tools/check/api-contract.{mjs,sh} (dependencia H0)');
} else if (!fs.existsSync(srcDir)) {
	skipped.push(`api-contract: falta ${path.relative(ROOT, srcDir)} (dependencia H1)`);
	log(`[contract-gates] SKIP api-contract: falta ${path.relative(ROOT, srcDir)} (dependencia H1)`);
} else {
	const res = runApiContract(checkPath, srcDir);
	const label = `${path.relative(ROOT, checkPath)} -> ${path.relative(ROOT, srcDir)}`;
	if (res.ok) {
		passes.push(`api-contract (${label})`);
		log(`[contract-gates] PASS api-contract (${label})${res.output ? `: ${res.output}` : ''}`);
	} else {
		const detail = res.output ? `\n${res.output}` : '';
		failures.push(`api-contract (${label}) reportó violaciones${detail}`);
		log(`[contract-gates] FAIL api-contract (${label}) reportó violaciones${detail}`);
	}
}

// ---------- (b) clasificador fps estable ----------
function testFpsFixtures() {
	const dir = path.join(HERE, 'fixtures/fps-cases');
	const expectedPath = path.join(dir, 'expected.json');
	if (!fs.existsSync(expectedPath)) {
		failures.push(`faltan fixtures fps: ${path.relative(ROOT, expectedPath)}`);
		return;
	}
	const expected = JSON.parse(fs.readFileSync(expectedPath, 'utf8'));
	let count = 0;
	for (const [file, exp] of Object.entries(expected)) {
		const fixturePath = path.join(dir, file);
		if (!fs.existsSync(fixturePath)) {
			failures.push(`falta fixture fps ${file}`);
			continue;
		}
		const result = JSON.parse(fs.readFileSync(fixturePath, 'utf8'));
		const cls = classifyFps(result, { threshold: FPS_THRESHOLD });
		count++;
		if (cls.pass !== exp.pass) {
			failures.push(`fps ${file}: se esperaba pass=${exp.pass} y salió ${cls.pass} (${cls.reasons.join('; ')})`);
		}
		for (const needle of exp.reasonIncludes ?? []) {
			if (!cls.reasons.some((r) => r.includes(needle))) {
				failures.push(`fps ${file}: falta motivo '${needle}' en [${cls.reasons.join('; ')}]`);
			}
		}
		const cli = spawnSync(process.execPath, [ANALYZE_CLI, '--from-json', fixturePath], {
			cwd: ROOT, encoding: 'utf8',
		});
		const cliPass = cli.status === 0;
		if (cli.status !== 0 && cli.status !== 1) {
			failures.push(`fps CLI ${file}: exit inesperado ${cli.status}: ${(cli.stderr || '').trim()}`);
		} else if (cliPass !== exp.pass) {
			failures.push(`fps CLI ${file}: exit ${cli.status} no coincide con pass=${exp.pass}`);
		}
	}
	if (failures.length === 0) {
		passes.push(`fps classifier (${count} casos)`);
		log(`[contract-gates] PASS fps classifier (${count} casos: PASS/FAIL y CLI)`);
	}
}

// ---------- autotest de la lógica del runner con fixtures ----------
function testRunnerFixtures() {
	const mock = path.join(HERE, 'fixtures/mock-api-contract.mjs');
	const blocked = path.join(HERE, 'fixtures/blocked-src');
	const clean = path.join(HERE, 'fixtures/clean-src');
	const bad = runApiContract(mock, blocked);
	if (bad.ok) {
		failures.push('fixture api-contract bloqueado: el runner no propagó el fallo del checker');
	} else if (!/VIOLACIÓN|include prohibido/.test(bad.output)) {
		failures.push(`fixture api-contract bloqueado: salida sin mensaje claro: ${bad.output}`);
	}
	const good = runApiContract(mock, clean);
	if (!good.ok) {
		failures.push(`fixture api-contract limpio: falló: ${good.output}`);
	}
	if (bad.ok !== false || !good.ok) {
		log('[contract-gates] FAIL autotest api-contract con fixtures');
	} else {
		passes.push('runner api-contract con fixtures (bloqueado/limpio)');
		log('[contract-gates] PASS runner api-contract con fixtures (bloqueado/limpio)');
	}

	// Detección de includes de ejemplo: fixtures temporales.
	const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'h2-contract-examples-'));
	try {
		const goodExample = path.join(tmp, 'good.cpp');
		const badExample = path.join(tmp, 'bad.cpp');
		const compileProbe = path.join(tmp, 'compile_probe.cpp');
		fs.writeFileSync(goodExample, '#include <eng/api/game_api.hpp>\n#include <cstdio>\nint f(){return 0;}\n');
		fs.writeFileSync(badExample, '#include <eng/api/game_api.hpp>\n#include <eng/platform/amiga/backend.hpp>\n');
		fs.writeFileSync(compileProbe, 'int probe() { return 7; }\n');
		const goodV = scanExampleIncludes(goodExample);
		const badV = scanExampleIncludes(badExample);
		if (goodV.length !== 0) failures.push(`scanner de includes: ejemplo bueno reportó ${goodV.join('; ')}`);
		if (badV.length === 0) failures.push('scanner de includes: no detectó un include prohibido');
		const compileGood = compileExample(compileProbe);
		if (!compileGood.ok) failures.push(`compilador de ejemplos: falló un .cpp trivial: ${compileGood.output}`);
	} finally {
		fs.rmSync(tmp, { recursive: true, force: true });
	}
	if (failures.length === 0) {
		passes.push('scanner de includes y compilador de ejemplos con fixtures temporales');
		log('[contract-gates] PASS scanner de includes y compilador de ejemplos (fixtures temporales)');
	}
}

function scanExampleIncludes(file) {
	const text = fs.readFileSync(file, 'utf8');
	const violations = [];
	const engIncludes = [];
	for (const [i, line] of text.split(/\r?\n/).entries()) {
		const m = /^\s*#\s*include\s*[<"]([^>"]+)[>"]/.exec(line);
		if (!m) continue;
		const inc = m[1];
		if (inc.startsWith('eng/') || inc.startsWith('support/')) {
			engIncludes.push(inc);
			if (inc !== 'eng/api/game_api.hpp') {
				violations.push(`${path.basename(file)}:${i + 1}: include del engine prohibido <${inc}>`);
			}
		}
	}
	if (!engIncludes.includes('eng/api/game_api.hpp')) {
		violations.push(`${path.basename(file)}: falta #include <eng/api/game_api.hpp>`);
	}
	return violations;
}

function compileExample(file) {
	const cxx = process.env.CXX || 'g++';
	const res = spawnSync(cxx, [
		'-std=gnu++23', `-I${path.join(ROOT, 'engine/include')}`, '-fsyntax-only', file,
	], { cwd: ROOT, encoding: 'utf8' });
	const output = `${res.stdout ?? ''}${res.stderr ?? ''}`.trim();
	if (res.error) return { ok: false, output: `no se pudo ejecutar ${cxx}: ${res.error.message}` };
	return { ok: res.status === 0, output };
}

// ---------- (c) ejemplos de contrato tests/contract/api_v1 (H0) ----------
function testContractExamples() {
	const examplesDir = path.resolve(ROOT, examplesDirArg || 'tests/contract/api_v1');
	const gameApi = path.resolve(ROOT, gameApiArg || 'engine/include/eng/api/game_api.hpp');
	if (!fs.existsSync(examplesDir)) {
		skipped.push('ejemplos tests/contract/api_v1: no existe (dependencia H0)');
		log('[contract-gates] SKIP ejemplos: no existe tests/contract/api_v1 (dependencia H0)');
		return;
	}
	if (!fs.existsSync(gameApi)) {
		skipped.push('ejemplos tests/contract/api_v1: falta engine/include/eng/api/game_api.hpp (dependencia H0)');
		log('[contract-gates] SKIP ejemplos: falta engine/include/eng/api/game_api.hpp (dependencia H0)');
		return;
	}
	const files = [];
	const walk = (dir) => {
		for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
			const p = path.join(dir, e.name);
			if (e.isDirectory()) walk(p);
			else if (/\.(cpp|cc|cxx|hpp|h)$/i.test(e.name)) files.push(p);
		}
	};
	walk(examplesDir);
	if (files.length === 0) {
		failures.push('tests/contract/api_v1 existe pero no tiene ejemplos .cpp/.hpp');
		return;
	}
	for (const file of files) {
		const violations = scanExampleIncludes(file);
		for (const v of violations) failures.push(`ejemplo ${path.relative(ROOT, file)}: ${v}`);
		if (/\.(cpp|cc|cxx)$/i.test(file) && violations.length === 0) {
			const comp = compileExample(file);
			if (!comp.ok) {
				failures.push(`ejemplo ${path.relative(ROOT, file)} no compila: ${comp.output}`);
			}
		}
	}
	if (!failures.some((f) => f.startsWith('ejemplo '))) {
		passes.push(`ejemplos api_v1 (${files.length} ficheros)`);
		log(`[contract-gates] PASS ejemplos api_v1: ${files.length} ficheros solo con <eng/api/game_api.hpp> y compilados`);
	}
}

if (!noFixtures) {
	testFpsFixtures();
	testRunnerFixtures();
}
testContractExamples();

log(`[contract-gates] resumen: ${passes.length} PASS, ${failures.length} FAIL, ${skipped.length} SKIP`);
for (const s of skipped) log(`[contract-gates] SKIP: ${s}`);
if (failures.length > 0) {
	for (const f of failures) console.error(`[contract-gates] FAIL: ${f}`);
	process.exit(1);
}
process.exit(0);
