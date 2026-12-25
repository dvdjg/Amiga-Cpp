#!/usr/bin/env node
// Clasificador offline de un JSON de `tools/debug/measure-fps.mjs --json`.
// Comparte la lógica con `analyze-lib.mjs`; lo invoca `analyze-fps.sh` y los tests host.
//
// Uso: node games/700_arkanoid/analyze-fps.mjs --from-json <fichero|-> [--threshold 49]
//        [--json]
// Sale con 0 si PASS y 1 si FAIL; 2 si no se pudo leer/parsear la entrada.
import fs from 'node:fs';
import { classifyFps, formatFpsReport } from './analyze-lib.mjs';

const argv = process.argv.slice(2);
let fromJson = '';
let threshold = 49.0;
let jsonOut = false;
for (let i = 0; i < argv.length; ++i) {
	const a = argv[i];
	if (a === '--from-json') fromJson = argv[++i] ?? '';
	else if (a === '--threshold') threshold = Number(argv[++i]);
	else if (a === '--json') jsonOut = true;
	else if (a === '-h' || a === '--help') {
		console.log('uso: node games/700_arkanoid/analyze-fps.mjs --from-json <fichero|-> [--threshold 49] [--json]');
		process.exit(0);
	} else {
		console.error(`[analyze-fps] argumento desconocido: ${a}`);
		process.exit(2);
	}
}
if (!fromJson) {
	console.error('uso: node games/700_arkanoid/analyze-fps.mjs --from-json <fichero|-> [--threshold 49] [--json]');
	process.exit(2);
}
if (!Number.isFinite(threshold)) {
	console.error('[analyze-fps] --threshold debe ser numérico');
	process.exit(2);
}

let raw = '';
try {
	raw = fromJson === '-' ? fs.readFileSync(0, 'utf8') : fs.readFileSync(fromJson, 'utf8');
} catch (err) {
	console.error(`[analyze-fps] no se pudo leer ${fromJson}: ${err.message}`);
	process.exit(2);
}

// Acepta el JSON crudo o el log completo de measure-fps (toma la última línea que sea JSON).
function parseResult(text) {
	const trimmed = text.trim();
	if (trimmed === '') return null;
	try { return JSON.parse(trimmed); } catch { /* probar última línea JSON */ }
	const lines = trimmed.split(/\r?\n/);
	for (let i = lines.length - 1; i >= 0; --i) {
		const line = lines[i].trim();
		if (!line.startsWith('{')) continue;
		try { return JSON.parse(line); } catch { /* seguir */ }
	}
	return null;
}
const result = parseResult(raw);
if (!result) {
	console.error('[analyze-fps] el fichero no contiene un JSON válido de measure-fps');
	process.exit(2);
}

const cls = classifyFps(result, { threshold });
console.log(formatFpsReport(result, cls));
if (jsonOut) console.log(JSON.stringify(cls));
process.exit(cls.pass ? 0 : 1);
