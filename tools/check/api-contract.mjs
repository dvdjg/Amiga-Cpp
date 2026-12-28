#!/usr/bin/env node
// Gate `api-contract`: contrato D de juego v0.1 (ROADMAP_API_JUGADOR_V1 §3, R0).
//
// Comprueba dos cosas:
//   (a) Fuentes de juego (por defecto `games/700_arkanoid/src`, o rutas pasadas por argumento):
//       - solo pueden incluir `<eng/api/game_api.hpp>` del engine (más cabeceras estándar y
//         cabeceras locales del propio juego); prohibidas las de `eng/...` distintas y `support/...`;
//       - no pueden usar `__asm__` ni `INCBIN`;
//       - no pueden nombrar los símbolos prohibidos de §3.3 (Copper, Blitter, DMACON, BPLCON,
//         FramePlan, MemoryManager, Block<, LevelPresenter, XlimitedScene, PagedLevelView,
//         ScrollLayer, Debug, Surface, Rasterizer), ni los espacios `eng::amiga`,
//         `eng::playfield`, `eng::copper`, `eng::graphics` (§3.1), ni nombres de tipo/alias por
//         resolución/geometría concreta (320, 256, 640, Xlimited, TileScroll320, *_A500).
//   (b) Superficie pública:
//       - `engine/include/eng/api/game_api.hpp` no contiene NINGUNO de esos tokens (se revisa el
//         texto crudo, comentarios incluidos) y solo incluye cabeceras de `eng/api/`;
//       - no hay cabeceras públicas nuevas fuera de `engine/include/eng/api/` sin aprobación
//         (se detectan cabeceras no versionadas o añadidas en git fuera de esa carpeta).
//
// POLÍTICA DE COMENTARIOS en fuentes de juego: los comentarios (`//`, `/* */`) y los literales
// de texto/carácter se ignoran al buscar símbolos prohibidos, porque documentan intención (p. ej.
// "sin Copper") y no son uso de la API. Las directivas `#include`, `__asm__` e `INCBIN` se
// detectan en el código ya sin comentarios. En `game_api.hpp` NO se ignoran comentarios: el
// contrato prohíbe incluso menciones en su texto.
//
// POLÍTICA DE MANIFIESTOS GENERADOS: un fichero generado por el pipeline de assets (cabecera con
// la marca «GENERADO» y nombre de manifiesto, p. ej. `assets.manifest.hpp`) no es lógica de juego
// y se omite del escaneo de fuentes D; su contrato de datos lo valida `asset-manifests.mjs` y su
// integración (sin exponer datos incrustados al juego) es tarea del pipeline/bootstrap (GAPS).
// El recuento de omitidos se informa (y va en `--json`).
//
// Uso (desde la raíz del repo):
//   node tools/check/api-contract.mjs [--quiet] [--json] [--self-test] [rutas...]
//
//   --quiet      solo resumen y fallos.
//   --json       salida JSON (para H2 / tests/host/contract).
//   --self-test  demuestra que los detectores cazan violaciones (cadenas internas) y sale.
//   rutas        ficheros o directorios de fuentes de juego a revisar (por defecto el 700).
//
// Salida: 0 si no hay problemas; 1 con la lista de problemas si los hay; 2 error de uso.
import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const GAME_DEFAULT = ['games/700_arkanoid/src', 'games/000_template/src', 'games/701_pong/src', 'games/702_scroll_stage/src', 'games/703_caverna_stage/src'];
const GAME_API = 'engine/include/eng/api/game_api.hpp';
const SOURCE_EXT = new Set(['.cpp', '.hpp', '.h', '.cc', '.cxx', '.hh', '.hxx', '.inc', '.s', '.asm']);

// Símbolos prohibidos de §3.3 (nombres de tipo/alias/espacio interno). Se busca en crudo para la
// superficie pública y sobre código sin comentarios/literales para las fuentes de juego.
const FORBIDDEN_SYMBOLS = [
	[/(?<![A-Za-z0-9_])Copper(?![A-Za-z0-9_])/, 'Copper (§3.3)'],
	[/(?<![A-Za-z0-9_])Blitter(?![A-Za-z0-9_])/, 'Blitter (§3.3)'],
	[/(?<![A-Za-z0-9_])DMACON(?![A-Za-z0-9_])/, 'DMACON (§3.3)'],
	[/(?<![A-Za-z0-9_])BPLCON[A-Za-z0-9_]*/, 'BPLCON* (§3.3)'],
	[/(?<![A-Za-z0-9_])FramePlan(?![A-Za-z0-9_])/, 'FramePlan (§3.3)'],
	[/(?<![A-Za-z0-9_])MemoryManager(?![A-Za-z0-9_])/, 'MemoryManager (§3.3)'],
	[/(?<![A-Za-z0-9_])Block\s*</, 'Block< (§3.3)'],
	[/(?<![A-Za-z0-9_])LevelPresenter(?![A-Za-z0-9_])/, 'LevelPresenter (§3.3)'],
	[/(?<![A-Za-z0-9_])XlimitedScene(?![A-Za-z0-9_])/, 'XlimitedScene (§3.3)'],
	[/(?<![A-Za-z0-9_])PagedLevelView(?![A-Za-z0-9_])/, 'PagedLevelView (§3.3)'],
	[/(?<![A-Za-z0-9_])ScrollLayer(?![A-Za-z0-9_])/, 'ScrollLayer (§3.3)'],
	[/(?<![A-Za-z0-9_])Debug(?![A-Za-z0-9_])/, 'Debug (§3.3)'],
	[/(?<![A-Za-z0-9_])Surface(?![A-Za-z0-9_])/, 'Surface (§3.3)'],
	[/(?<![A-Za-z0-9_])Rasterizer(?![A-Za-z0-9_])/, 'Rasterizer (§3.3)'],
	[/(?<![A-Za-z0-9_])Xlimited[A-Za-z0-9_]*/, 'Xlimited* (nombre por geometría, §3.3)'],
	[/(?<![A-Za-z0-9_])TileScroll320(?![A-Za-z0-9_])/, 'TileScroll320 (nombre por resolución, §3.3)'],
	[/(?<![A-Za-z0-9_])[A-Za-z_][A-Za-z0-9_]*_A500(?![A-Za-z0-9_])/, 'nombre *_A500 (§3.3)'],
	[/(?<![A-Za-z0-9_])[A-Za-z_][A-Za-z0-9_]*(?:320|256|640)[A-Za-z0-9_]*/,
		'identificador con resolución/geometría 320/256/640 (§3.3)'],
	[/(?<![A-Za-z0-9_])eng::amiga(?![A-Za-z0-9_])/, 'eng::amiga (§3.1)'],
	[/(?<![A-Za-z0-9_])eng::playfield(?![A-Za-z0-9_])/, 'eng::playfield (§3.1)'],
	[/(?<![A-Za-z0-9_])eng::copper(?![A-Za-z0-9_])/, 'eng::copper (§3.1)'],
	[/(?<![A-Za-z0-9_])eng::graphics(?![A-Za-z0-9_])/, 'eng::graphics (§3.1)'],
	[/(?<![A-Za-z0-9_])__asm__(?![A-Za-z0-9_])/, '__asm__ (§3.1)'],
	[/(?<![A-Za-z0-9_])INCBIN(?![A-Za-z0-9_])/, 'INCBIN (§3.1)'],
];

// Símbolos que la superficie pública (`game_api.hpp`) tampoco puede mencionar ni en comentarios.
const SURFACE_FORBIDDEN = FORBIDDEN_SYMBOLS.filter(
	([, label]) =>
		!label.startsWith('eng::') && label !== '__asm__ (§3.1)' && label !== 'INCBIN (§3.1)',
);

const INCLUDE_RE = /^\s*#\s*include\s*[<"]([^>"]+)[>"]/;

// --- Utilidades de lectura y recorrido --------------------------------------

/** Normaliza una ruta a barras POSIX relativas a la raíz del repo. */
function rel(abs) {
	return path.relative(ROOT, abs).replace(/\\/g, '/');
}

/** Recorre una ruta (fichero o directorio) y devuelve las fuentes con extensión de código. */
function collectFiles(absPath) {
	const st = fs.statSync(absPath);
	if (st.isFile()) {
		return SOURCE_EXT.has(path.extname(absPath).toLowerCase()) ? [absPath] : [];
	}
	const out = [];
	const walk = (dir) => {
		for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
			const p = path.join(dir, e.name);
			if (e.isDirectory()) {
				if (e.name === 'node_modules' || e.name === 'out' || e.name === '.git') continue;
				walk(p);
			} else if (SOURCE_EXT.has(path.extname(e.name).toLowerCase())) {
				out.push(p);
			}
		}
	};
	walk(absPath);
	return out;
}

/**
 * Quita comentarios y literales de cadena/carácter conservando saltos de línea, para que los
 * números de línea de los problemas sigan siendo los del fuente original.
 */
function stripCommentsAndStrings(text) {
	const out = [];
	let mode = 'code';
	let quote = '';
	for (let i = 0; i < text.length; i++) {
		const c = text[i];
		const n = text[i + 1];
		if (mode === 'code') {
			if (c === '/' && n === '/') {
				mode = 'line';
				out.push(' ', ' ');
				i++;
				continue;
			}
			if (c === '/' && n === '*') {
				mode = 'block';
				out.push(' ', ' ');
				i++;
				continue;
			}
			if (c === '"' || c === "'") {
				mode = 'string';
				quote = c;
				out.push(' ', ' ');
				continue;
			}
			out.push(c);
			continue;
		}
		if (mode === 'line') {
			if (c === '\n') {
				mode = 'code';
				out.push('\n');
			} else {
				out.push(' ');
			}
			continue;
		}
		if (mode === 'block') {
			if (c === '*' && n === '/') {
				mode = 'code';
				out.push(' ', ' ');
				i++;
			} else {
				out.push(c === '\n' ? '\n' : ' ');
			}
			continue;
		}
		// string
		if (c === '\\' && i + 1 < text.length) {
			out.push(' ', ' ');
			i++;
			continue;
		}
		if (c === quote) {
			mode = 'code';
			out.push(' ', ' ');
			continue;
		}
		out.push(c === '\n' ? '\n' : ' ');
	}
	return out.join('');
}

/** Devuelve `{line, col}` (1-based) de un índice de carácter en `text`. */
function lineCol(text, index) {
	const before = text.slice(0, index);
	const line = (before.match(/\n/g) || []).length + 1;
	const lastNl = before.lastIndexOf('\n');
	const col = index - lastNl;
	return { line, col };
}

// --- (a) Escaneo de fuentes de juego ----------------------------------------

/** Escanea un fuente de juego y devuelve la lista de problemas `{file, line, message}`. */
function scanGameSource(file, text) {
	const problems = [];
	const stripped = stripCommentsAndStrings(text);
	const rawLines = text.split(/\r?\n/);
	const codeLines = stripped.split(/\r?\n/);

	// 1) Includes: solo game_api.hpp del engine; nada de support/. Se leen de la línea original
	//    (la ruta es un literal que `stripCommentsAndStrings` borra) pero solo si la línea no
	//    está dentro de un comentario (el código sin comentarios conserva `#include`).
	for (let i = 0; i < rawLines.length; i++) {
		const m = rawLines[i].match(INCLUDE_RE);
		if (!m) continue;
		const code = codeLines[i] || '';
		if (!/#\s*include/.test(code)) continue;
		const inc = m[1].replace(/\\/g, '/');
		if (inc.startsWith('eng/') && inc !== 'eng/api/game_api.hpp') {
			problems.push({
				file,
				line: i + 1,
				message: `incluye <${inc}>; el juego solo puede incluir <eng/api/game_api.hpp> (§3.1)`,
			});
		} else if (inc.startsWith('support/') || inc.includes('/support/')) {
			problems.push({
				file,
				line: i + 1,
				message: `incluye <${inc}> de support/ (prohibido en nivel D, §3.1)`,
			});
		}
	}

	// 2) Símbolos prohibidos en el código sin comentarios/literales (sin distinguir mayúsculas).
	for (const [re, label] of FORBIDDEN_SYMBOLS) {
		const g = new RegExp(re.source, 'gi');
		let match;
		while ((match = g.exec(stripped)) !== null) {
			const { line, col } = lineCol(stripped, match.index);
			problems.push({
				file,
				line,
				col,
				message: `símbolo prohibido en nivel D: ${label} ('${match[0]}')`,
			});
			if (match[0].length === 0) g.lastIndex++;
		}
	}
	return problems;
}

/** `true` si el fichero es un manifiesto generado por el pipeline de assets (no lógica de juego). */
function isGeneratedManifest(file, text) {
	const base = path.basename(file).toLowerCase();
	if (!base.includes('manifest')) return false;
	return /GENERADO/.test(text.slice(0, 800));
}

// --- (b) Superficie pública -------------------------------------------------

/** Escanea el texto crudo de `game_api.hpp` (comentarios incluidos). */
function scanSurfaceText(text, file = GAME_API) {
	const problems = [];
	const lines = text.split(/\r?\n/);
	for (const [re, label] of SURFACE_FORBIDDEN) {
		const g = new RegExp(re.source, 'gi');
		let match;
		while ((match = g.exec(text)) !== null) {
			const { line, col } = lineCol(text, match.index);
			problems.push({
				file,
				line,
				col,
				message: `game_api.hpp menciona un símbolo prohibido en nivel D: ${label} ('${match[0]}')`,
			});
			if (match[0].length === 0) g.lastIndex++;
		}
	}
	// Includes permitidos en la superficie pública: solo cabeceras de eng/api/.
	for (let i = 0; i < lines.length; i++) {
		const m = lines[i].match(INCLUDE_RE);
		if (!m) continue;
		const inc = m[1].replace(/\\/g, '/');
		if (!inc.startsWith('eng/api/')) {
			problems.push({
				file,
				line: i + 1,
				message: `game_api.hpp incluye <${inc}> fuera de eng/api/ (superficie D)`,
			});
		}
	}
	return problems;
}

/// Cabeceras nuevas fuera de `engine/include/eng/api/` aprobadas explícitamente (R0/roadmap).
/// F8 del `ROADMAP_DISPLAY_PORTABLE`: perfiles portables de capacidades por máquina; no los incluye
/// la fachada de juego (`game_api.hpp`), solo los backends/plataforma y sus tests.
const APPROVED_NEW_PUBLIC_HEADERS = new Set([
	'engine/include/eng/platform/atari_st/effect_caps.hpp',
	'engine/include/eng/platform/megadrive/effect_caps.hpp',
	'engine/include/eng/platform/neogeo/effect_caps.hpp',
]);

/** Detecta cabeceras públicas nuevas fuera de `engine/include/eng/api/` sin aprobación. */
function scanNewPublicHeaders() {
	const problems = [];
	const git = (args) => spawnSync('git', args, { cwd: ROOT, encoding: 'utf8' });
	const untracked = git(['ls-files', '--others', '--exclude-standard', '--', 'engine/include/eng']);
	const added = git(['diff', '--name-only', '--diff-filter=A', 'HEAD', '--', 'engine/include/eng']);
	if (untracked.error || untracked.status !== 0) {
		return [{
			file: 'engine/include/eng',
			line: 0,
			message: 'no se pudo consultar git para detectar cabeceras nuevas fuera de eng/api (revisa el checkout)',
		}];
	}
	const candidates = new Set(
		[...(untracked.stdout || '').split(/\r?\n/), ...(added.status === 0 ? (added.stdout || '').split(/\r?\n/) : [])]
			.map((s) => s.trim())
			.filter(Boolean),
	);
	for (const f of candidates) {
		if (!/\.(hpp|hh|hxx|h|inl)$/i.test(f)) continue;
		if (f.startsWith('engine/include/eng/api/')) continue;
		if (APPROVED_NEW_PUBLIC_HEADERS.has(f.replace(/\\/g, '/'))) continue;
		problems.push({
			file: f,
			line: 0,
			message: 'cabecera pública nueva fuera de engine/include/eng/api/ sin aprobación R0 (§3.3)',
		});
	}
	return problems;
}

// --- Autotest ---------------------------------------------------------------

function selfTest() {
	const cases = [
		['limpio con literal 320 y comentario sobre Copper', false, true, `
			#include <eng/api/game_api.hpp>
			// No usamos Copper ni Blitter: solo game_api.
			static constexpr int kWidth = 320;
			void f() { int x = 256; (void)x; (void)kWidth; }
		`],
		['include prohibido eng/api/game.hpp', false, false, '#include <eng/api/game.hpp>\n'],
		['include prohibido support', false, false, '#include "support/gcc8_c_support.h"\n'],
		['símbolo eng::playfield', false, false, 'auto x = eng::playfield::TilemapView {};\n'],
		['__asm__', false, false, 'void f() { __asm__ volatile("nop"); }\n'],
		['INCBIN', false, false, 'INCBIN(foo, "bar.bin");\n'],
		['FramePlan', false, false, 'eng::FramePlan* p;\n'],
		['nombre por resolución', false, false, 'struct TileScroll320 {};\n'],
		['identificador con 320', false, false, 'struct Terrain320x {};\n'],
		['sufijo _A500', false, false, 'using Foo_A500 = int;\n'],
		['BPLCON0', false, false, 'regs.bplcon0 = 0;\n'],
	];
	let ok = true;
	const fail = (msg) => {
		ok = false;
		console.log(`[self-test] FAIL: ${msg}`);
	};
	for (const [name, wantSurface, wantClean, text] of cases) {
		if (wantSurface) {
			const p = scanSurfaceText(text, 'selftest.hpp');
			if (wantClean ? p.length !== 0 : p.length === 0) fail(`superficie '${name}'`);
		} else {
			const p = scanGameSource('selftest.cpp', text);
			if (wantClean ? p.length !== 0 : p.length === 0) fail(`fuente '${name}'`);
		}
	}
	// Superficie pública: la mención en comentario también cuenta.
	const surfaceBad = scanSurfaceText('/// usa Copper en el comentario\n', 'selftest.hpp');
	if (surfaceBad.length === 0) fail('superficie: comentario con Copper no detectado');
	const surfaceGood = scanSurfaceText('/// contrato de juego sin nombres internos\n#include <eng/api/game_api.hpp>\n', 'selftest.hpp');
	if (surfaceGood.length !== 0) fail('superficie: texto limpio marcado como violación');
	if (ok) {
		console.log(`[api-contract] self-test OK: ${cases.length + 2} casos de detección validados.`);
	} else {
		console.log('[api-contract] self-test FAIL');
	}
	return ok ? 0 : 1;
}

// --- CLI --------------------------------------------------------------------

function main() {
	const argv = process.argv.slice(2);
	const quiet = argv.includes('--quiet');
	const json = argv.includes('--json');
	const help = argv.includes('--help') || argv.includes('-h');
	const known = new Set(['--quiet', '--json', '--self-test', '--help', '-h']);
	const unknown = argv.filter((a) => a.startsWith('-') && !known.has(a));
	if (unknown.length > 0) {
		console.error(`[api-contract] error de uso: opción desconocida ${unknown.join(' ')} (usa --help)`);
		return 2;
	}
	if (help) {
		console.log(`Gate api-contract (nivel D v0.1).
Uso: node tools/check/api-contract.mjs [--quiet] [--json] [--self-test] [rutas...]
  --quiet      solo resumen y fallos.
  --json       salida JSON (para H2 / tests/host/contract).
  --self-test  valida los detectores con casos internos y sale.
  rutas        fuentes/dirs de juego (por defecto games/700_arkanoid/src).`);
		return 0;
	}
	if (argv.includes('--self-test')) {
		return selfTest();
	}

	const paths = argv.filter((a) => !a.startsWith('-'));
	const explicit = paths.length > 0;
	const targets = explicit ? paths : GAME_DEFAULT;
	const problems = [];
	let filesScanned = 0;
	const skippedGenerated = [];

	for (const p of targets) {
		const abs = path.resolve(ROOT, p);
		if (!fs.existsSync(abs)) {
			if (explicit) {
				console.error(`[api-contract] error de uso: la ruta de fuentes de juego no existe: ${p}`);
				return 2;
			}
			if (!quiet && !json) {
				console.log(`[api-contract] aviso: ${p} no existe; no hay fuentes de juego que revisar.`);
			}
			continue;
		}
		for (const f of collectFiles(abs)) {
			const file = rel(f);
			const text = fs.readFileSync(f, 'utf8');
			if (isGeneratedManifest(file, text)) {
				skippedGenerated.push(file);
				continue;
			}
			filesScanned += 1;
			problems.push(...scanGameSource(file, text));
		}
	}

	const apiAbs = path.join(ROOT, GAME_API);
	if (!fs.existsSync(apiAbs)) {
		problems.push({ file: GAME_API, line: 0, message: 'no existe el paraguas game_api.hpp del contrato D' });
	} else {
		problems.push(...scanSurfaceText(fs.readFileSync(apiAbs, 'utf8')));
	}
	problems.push(...scanNewPublicHeaders());

	if (json) {
		console.log(JSON.stringify({
			ok: problems.length === 0,
			filesScanned,
			skippedGenerated,
			problems,
		}, null, 2));
	} else if (problems.length > 0) {
		for (const p of problems) {
			const loc = p.line > 0 ? `${p.file}:${p.line}${p.col ? `:${p.col}` : ''}` : p.file;
			console.error(`${loc}: ${p.message}`);
		}
		console.error(`[api-contract] FAIL: ${problems.length} problema(s).`);
	} else if (!quiet) {
		const skipped = skippedGenerated.length > 0
			? `; ${skippedGenerated.length} manifiesto(s) generado(s) omitido(s)`
			: '';
		console.log(`[api-contract] OK: fuentes de juego y superficie D limpias (${targets.join(', ')}; ${filesScanned} fuente(s)${skipped}).`);
	}
	return problems.length === 0 ? 0 : 1;
}

process.exit(main());
