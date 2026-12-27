// Valida el manifiesto del subconjunto header-only (`header_only.json`).
//
//   - Cada modulo/extra existe y contiene cabeceras.
//   - Las cabeceras del subconjunto no incluyen `platform/`, `support/`, `os/`
//     ni `api/` (el subconjunto no depende del runtime Amiga ni del backend).
//   - El TU estricto y las categorias de tests declaradas existen.
//
// Uso: node tools/check/header-only.mjs
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '../..');
const manifestPath = path.join(ROOT, 'header_only.json');

const problems = [];
const manifest = JSON.parse(fs.readFileSync(manifestPath, 'utf8'));
const includeRoot = path.join(ROOT, manifest.include_root || 'engine/include');

const modules = manifest.modules || [];
const extraHeaders = manifest.extra_headers || [];
const collectHeaders = (dir) => {
	const out = [];
	for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
		const p = path.join(dir, e.name);
		if (e.isDirectory()) out.push(...collectHeaders(p));
		else if (e.name.endsWith('.hpp')) out.push(p);
	}
	return out;
};

const headerFiles = [];
for (const mod of modules) {
	const dir = path.join(includeRoot, mod);
	if (!fs.existsSync(dir)) {
		problems.push(`modulo inexistente: ${mod}`);
		continue;
	}
	const found = collectHeaders(dir);
	if (found.length === 0) problems.push(`modulo sin cabeceras: ${mod}`);
	headerFiles.push(...found);
}
for (const h of extraHeaders) {
	const p = path.join(includeRoot, h);
	if (!fs.existsSync(p)) problems.push(`extra_header inexistente: ${h}`);
	else headerFiles.push(p);
}

const forbidden = /^\s*#\s*include\s*[<"](?:eng\/(?:platform|os|api)\/|support\/)/;
for (const file of headerFiles) {
	const text = fs.readFileSync(file, 'utf8');
	const rel = path.relative(ROOT, file).replace(/\\/g, '/');
	text.split(/\r?\n/).forEach((line, i) => {
		if (forbidden.test(line)) problems.push(`${rel}:${i + 1}: include fuera del subconjunto: ${line.trim()}`);
	});
}

if (manifest.strict_tu) {
	const p = path.join(ROOT, manifest.strict_tu);
	if (!fs.existsSync(p)) problems.push(`strict_tu inexistente: ${manifest.strict_tu}`);
}
for (const cat of manifest.test_categories || []) {
	const dir = path.join(ROOT, 'tests/host', cat);
	if (!fs.existsSync(dir)) problems.push(`categoria de tests inexistente: ${cat}`);
}

if (problems.length) {
	for (const p of problems) console.error(`[header-only] FAIL: ${p}`);
	process.exit(1);
}
console.log(`[header-only] OK: ${modules.length} modulos, ${headerFiles.length} cabeceras, sin platform/support.`);
