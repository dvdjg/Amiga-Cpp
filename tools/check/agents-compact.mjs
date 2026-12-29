// Gate `agents-compact`: AGENTS.md es el contrato operativo diario y debe seguir
// siendo corto; el detalle vive en la referencia interna y los playbooks.
// Falla si AGENTS.md crece por encima del limite, si pierde los enlaces al
// detalle o si la referencia/playbooks dejan de conservar las secciones clave.
//
// Uso: node tools/check/agents-compact.mjs
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const AGENTS = 'AGENTS.md';
const REFERENCE = 'docs/ai-dev-environment/agents-referencia-interna.md';
const PLAYBOOKS = 'docs/ai-dev-environment/playbooks-operativos.md';
const MAX_BYTES = 12400;
const MAX_LINES = 130;

const problems = [];

function read(rel) {
	const full = path.join(ROOT, rel);
	if (!fs.existsSync(full)) {
		problems.push(`${rel}: no existe`);
		return '';
	}
	return fs.readFileSync(full, 'utf8');
}

function checkRequired(rel, text, markers) {
	for (const marker of markers) {
		if (!text.includes(marker)) problems.push(`${rel}: falta marcador obligatorio "${marker}"`);
	}
}

const agents = read(AGENTS);
const reference = read(REFERENCE);
const playbooks = read(PLAYBOOKS);

if (agents) {
	const bytes = Buffer.byteLength(agents, 'utf8');
	const lines = agents.split('\n').length;
	if (bytes > MAX_BYTES) problems.push(`${AGENTS}: ${bytes} bytes > ${MAX_BYTES} (mover detalle a ${REFERENCE})`);
	if (lines > MAX_LINES) problems.push(`${AGENTS}: ${lines} lineas > ${MAX_LINES} (mover detalle a ${REFERENCE})`);
	checkRequired(AGENTS, agents, [
		'## 0.',
		'### 0.1',
		'## 4. Cierre de turno',
		'](docs/ai-dev-environment/agents-referencia-interna.md)',
		'](docs/ai-dev-environment/playbooks-operativos.md)',
	]);
}

checkRequired(REFERENCE, reference, [
	'### 0.1 Presupuesto',
	'### 1.2 Formato de la documentaci',
	'### 1.9 Commits por turno',
	'### 1.15 Disciplina de coste de la m',
	'### 1.16 Literales num',
	'### 2.1 Estructura',
	'### 3.4 WinUAE concurrente',
	'## 4. Reglas espec',
	'## 5. Cierre de turno',
]);

checkRequired(PLAYBOOKS, playbooks, ['## A.', '## B.', '## C.', '## D.', '## E.']);

if (problems.length > 0) {
	console.error(`[agents-compact] FAIL (${problems.length}):`);
	for (const problem of problems) console.error(`  - ${problem}`);
	process.exit(1);
}

const bytes = Buffer.byteLength(agents, 'utf8');
const lines = agents.split('\n').length;
console.log(`[agents-compact] OK: AGENTS.md ${bytes} bytes / ${lines} lineas (limite ${MAX_BYTES} / ${MAX_LINES}); referencia y playbooks conservan secciones clave.`);
