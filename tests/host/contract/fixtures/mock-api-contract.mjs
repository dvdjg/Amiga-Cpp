#!/usr/bin/env node
// Check de contrato SIMULADO (fixture de test de H2). No es el checker real de H0:
// solo valida que `run-contract-gates.mjs` invoca el checker con la carpeta src,
// propaga el fallo y muestra un mensaje claro con la salida del checker.
import fs from 'node:fs';
import path from 'node:path';

const srcDir = process.argv[2];
if (!srcDir) {
	console.error('mock-api-contract: falta <src-dir>');
	process.exit(2);
}
if (!fs.existsSync(srcDir)) {
	console.error(`mock-api-contract: no existe ${srcDir}`);
	process.exit(2);
}
const violations = [];
const walk = (dir) => {
	for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
		const p = path.join(dir, e.name);
		if (e.isDirectory()) walk(p);
		else if (/\.(cpp|hpp|h|cc)$/i.test(e.name)) {
			const text = fs.readFileSync(p, 'utf8');
			for (const [i, line] of text.split(/\r?\n/).entries()) {
				const m = /^\s*#\s*include\s*[<"]([^>"]+)[>"]/.exec(line);
				if (m && m[1].startsWith('eng/') && m[1] !== 'eng/api/game_api.hpp') {
					violations.push(`${path.relative(srcDir, p)}:${i + 1}: include prohibido <${m[1]}>`);
				}
				if (/\bFORBIDDEN_FIXTURE\b/.test(line)) {
					violations.push(`${path.relative(srcDir, p)}:${i + 1}: símbolo prohibido FORBIDDEN_FIXTURE`);
				}
			}
		}
	}
};
walk(srcDir);
if (violations.length > 0) {
	for (const v of violations) console.error(`mock-api-contract: VIOLACIÓN ${v}`);
	process.exit(1);
}
console.log(`mock-api-contract: OK (${path.basename(srcDir)})`);
