// ---------------------------------------------------------------------------
// Gate `demo-dynamics`: toda demo/juego con lógica debe declarar su contrato
// dinámico en `<demo>/vision-dynamics.json` para poder auditar la animación
// con `tools/analyze/motion-audit.mjs` (seguimiento cuantitativo + VLM local).
//
// El gate exige el fichero y valida su estructura mínima:
//   - objeto JSON con `tracks` no vacío (entidades a seguir) o `require_motion:false`
//     (demostración estática deliberada);
//   - cada track declara `name` y `colors` (o `color`);
//   - los specs de 700_arkanoid son la referencia viva.
// Las demos históricas sin spec están en `demo-dynamics-baseline.txt` (solo puede
// encoger; una demo nueva sin spec FALLA). El procedimiento está en
// `docs/guides/methodology/VALIDACION_DINAMICA.md`.
//
// Uso: node tools/check/demo-dynamics.mjs [--list|--update-baseline]
// ---------------------------------------------------------------------------
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const BASELINE_PATH = path.join(ROOT, 'tools/check/demo-dynamics-baseline.txt');
const rel = (p) => path.relative(ROOT, p).replace(/\\/g, '/');

function findTargets() {
	const out = [];
	const addDir = (dir) => {
		const src = path.join(dir, 'src');
		if (fs.existsSync(src) && fs.readdirSync(src).some((f) => f.endsWith('.cpp'))) {
			out.push(dir);
		}
	};
	const walk = (dir, isDemo) => {
		let entries;
		try { entries = fs.readdirSync(dir, { withFileTypes: true }); } catch { return; }
		for (const e of entries) {
			if (!e.isDirectory()) continue;
			const p = path.join(dir, e.name);
			if (isDemo && /^\d{3}_/.test(e.name)) addDir(p);
			walk(p, isDemo);
		}
	};
	walk(path.join(ROOT, 'demos'), true);
	if (fs.existsSync(path.join(ROOT, 'games'))) {
		for (const e of fs.readdirSync(path.join(ROOT, 'games'), { withFileTypes: true })) {
			if (e.isDirectory()) addDir(path.join(ROOT, 'games', e.name));
		}
	}
	return out.sort();
}

function checkSpec(dir) {
	const problems = [];
	const specPath = path.join(dir, 'vision-dynamics.json');
	if (!fs.existsSync(specPath)) {
		problems.push(`${rel(specPath)}: no existe (declara tracks/expectaciones; ver VALIDACION_DINAMICA.md)`);
		return problems;
	}
	let spec;
	try { spec = JSON.parse(fs.readFileSync(specPath, 'utf8')); }
	catch (e) { problems.push(`${rel(specPath)}: JSON inválido (${e.message})`); return problems; }
	if (!spec || typeof spec !== 'object' || Array.isArray(spec)) {
		problems.push(`${rel(specPath)}: debe ser un objeto JSON`);
		return problems;
	}
	const tracks = spec.tracks;
	if (!Array.isArray(tracks) || tracks.length === 0) {
		if (spec.require_motion !== false && !spec.scroll && spec.allow_no_tracks !== true) {
			problems.push(`${rel(specPath)}: sin tracks; declara "require_motion": false, "allow_no_tracks": true (global+VLM) o un bloque "scroll"`);
		}
		return problems;
	}
	tracks.forEach((t, i) => {
		if (!t || typeof t !== 'object') { problems.push(`${rel(specPath)}: tracks[${i}] no es objeto`); return; }
		if (!t.name || typeof t.name !== 'string') problems.push(`${rel(specPath)}: tracks[${i}].name obligatorio`);
		const colors = t.colors || (t.color ? [t.color] : []);
		const hasBg = Boolean(t.background || Array.isArray(t.background_bands));
		if (!hasBg && (!Array.isArray(colors) || colors.length === 0)) {
			problems.push(`${rel(specPath)}: tracks[${i}] (${t.name || '?'}) necesita colors/color o background/background_bands`);
		}
	});
	return problems;
}

const args = process.argv.slice(2);
const targets = findTargets();
const baseline = fs.existsSync(BASELINE_PATH)
	? new Set(fs.readFileSync(BASELINE_PATH, 'utf8').split('\n').map((l) => l.trim()).filter((l) => l && !l.startsWith('#')))
	: new Set();
const results = targets.map((dir) => ({ target: rel(dir), problems: checkSpec(dir) }));

if (args.includes('--list')) {
	for (const r of results) {
		console.log(`${r.problems.length === 0 ? 'OK ' : 'MAL'} ${r.target}` + (r.problems.length ? ' :: ' + r.problems[0] : ''));
	}
	process.exit(0);
}
if (args.includes('--update-baseline')) {
	const lines = [
		'# Baseline del gate demo-dynamics (ver tools/check/demo-dynamics.mjs): demos/juegos históricos sin vision-dynamics.json.',
		'# NO-REINCIDENCIA: solo puede encoger; una demo/juego nuevo debe declarar su spec dinámico.',
	];
	for (const r of results) if (r.problems.length) lines.push(r.target);
	fs.writeFileSync(BASELINE_PATH, lines.join('\n') + '\n', 'utf8');
	console.log(`[demo-dynamics] baseline actualizado (${results.filter((r) => r.problems.length).length} entradas)`);
	process.exit(0);
}
const violations = results.filter((r) => r.problems.length && !baseline.has(r.target));
if (violations.length) {
	for (const v of violations) for (const p of v.problems) console.error(`[demo-dynamics] FALLO: ${p}`);
	console.error(`[demo-dynamics] ${violations.length} demo(s)/juego(s) sin contrato dinámico.`);
	process.exit(1);
}
console.log(`[demo-dynamics] OK: ${results.length} demos/juegos, spec dinámico presente (o en baseline histórico).`);
