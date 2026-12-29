#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Regresion completa del engine: para cada demo ejecuta build -> run -> analyze
# y, si la demo tiene analyze-sequence.sh, la secuencia de verificacion temporal
# (FrameScope, PixelAssert, Vision Review). Si declara `vision-dynamics.json`,
# captura su secuencia (bloque `capture` del spec) y ejecuta `motion-audit`
# (seguimiento cuantitativo + VLM local; columna Dynamics del informe).
# Genera un informe Markdown/JSON en out/regression/<timestamp>/. Sustituye a test-regression.ps1.
#
# Uso: tools/test-regression.sh [--demo <ruta>] [--release-build] [--skip-run]
#       [--keep-going] [--warp] [--pixel-assert] [--require-pixel-assert-ok]
#       [--pixel-assert-selftest] [--vision-review] [--require-vision-review-ok]
#       [--vision-provider <ruta>] [--vision-send-mode multi-image|contact-sheet]
#       [--require-essential-ok] [--skip-essential] [--flicker] [--require-flicker-ok]
#          (vision Ollama: frames esenciales; parpadeo determinista+VLM)
#       [--build-all]                                      (barrido de compilacion de TODAS las demos)
#       [--protect <target>,<block|set:0xVALUE>,<size>]   (repetible; WinUAE-DBG v2.1)
#       [--fps-gate] [--fps-warn-only] [--fps-threshold <n>]  (gate de fps, opt-in)
#       [--audio-gate]                                     (captura loopback y analiza la música de 700, opt-in)
#       [--watchdog]                                      (heartbeat watchdog en cada run)
#       [--on-target]                                      (incluye tests/amiga/verify.sh)
# ---------------------------------------------------------------------------
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
. "$ROOT/tools/lib/demos.sh"

# --- Argumentos -------------------------------------------------------------
DEMO=""
RELEASE_BUILD=0
SKIP_RUN=0
KEEP_GOING=0
WARP=0
VISION_REVIEW=0
REQUIRE_VISION_REVIEW_OK=0
PIXEL_ASSERT=0
REQUIRE_PIXEL_ASSERT_OK=0
PIXEL_ASSERT_SELFTEST=0
BUILD_ALL=0
VISION_PROVIDER=""
VISION_SEND_MODE="multi-image"
REQUIRE_ESSENTIAL_OK=0
SKIP_ESSENTIAL=0
FLICKER=0
REQUIRE_FLICKER_OK=0
PROTECTS=()
FPS_GATE=0
FPS_WARN_ONLY=0
FPS_THRESHOLD=""
AUDIO_GATE=0
ON_TARGET=0
WATCHDOG=0

next_arg() {
	if [ -z "${2:-}" ]; then
		echo "Falta el valor de $1" >&2
		exit 2
	fi
}

while [ "$#" -gt 0 ]; do
	case "$1" in
		--demo) next_arg "$1" "$2"; DEMO="$2"; shift 2 ;;
		--release-build) RELEASE_BUILD=1; shift ;;
		--skip-run) SKIP_RUN=1; shift ;;
		--keep-going) KEEP_GOING=1; shift ;;
		--warp) WARP=1; shift ;;
		--vision-review) VISION_REVIEW=1; shift ;;
		--require-vision-review-ok) REQUIRE_VISION_REVIEW_OK=1; shift ;;
		--pixel-assert) PIXEL_ASSERT=1; shift ;;
		--require-pixel-assert-ok) REQUIRE_PIXEL_ASSERT_OK=1; shift ;;
		--pixel-assert-selftest) PIXEL_ASSERT_SELFTEST=1; shift ;;
		--build-all) BUILD_ALL=1; shift ;;
		--vision-provider) next_arg "$1" "$2"; VISION_PROVIDER="$2"; shift 2 ;;
		--vision-send-mode) next_arg "$1" "$2"; VISION_SEND_MODE="$2"; shift 2 ;;
		--require-essential-ok) REQUIRE_ESSENTIAL_OK=1; shift ;;
		--skip-essential) SKIP_ESSENTIAL=1; shift ;;
		--flicker) FLICKER=1; shift ;;
--require-flicker-ok) FLICKER=1; REQUIRE_FLICKER_OK=1; shift ;;
		--protect) next_arg "$1" "$2"; PROTECTS+=("$2"); shift 2 ;;
		--fps-gate) FPS_GATE=1; shift ;;
		--fps-warn-only) FPS_GATE=1; FPS_WARN_ONLY=1; shift ;;
		--fps-threshold) next_arg "$1" "$2"; FPS_THRESHOLD="$2"; shift 2 ;;
		--audio-gate) AUDIO_GATE=1; shift ;;
		--on-target) ON_TARGET=1; shift ;;
		--watchdog) WATCHDOG=1; shift ;;
		*) echo "Argumento desconocido: $1" >&2; exit 2 ;;
	esac
done

BUILD="$ROOT/tools/build/build-demo.sh"
RUN="$ROOT/tools/run/run-demo.sh"
ANALYZE="$ROOT/tools/analyze/analyze-demo.sh"
ESSENTIAL="$ROOT/tools/vision-review/essential-frames.mjs"
FLICKER_TOOL="$ROOT/tools/vision-review/flicker-check.mjs"
PIXEL_SELFTEST="$ROOT/tools/analyze/verify-pixel-assert.sh"
TYPE_CHECK="$ROOT/tools/check/type-tagging.mjs"
ENCODING_CHECK="$ROOT/tools/check/encoding.mjs"
LINKS_CHECK="$ROOT/tools/check/links.mjs"
RAW_TEXT_CHECK="$ROOT/tools/check/raw-text-buffer.mjs"

TIMESTAMP="$(date +%Y%m%d-%H%M%S)"
REPORT_DIR="$ROOT/out/regression/$TIMESTAMP"
mkdir -p "$REPORT_DIR"

# Propagar reglas protect a run-demo y analyze-sequence (WinUAE-DBG v2.1)
if [ "${#PROTECTS[@]}" -gt 0 ]; then
	export ENG_PROTECT_SPECS="${PROTECTS[*]}"
	echo "Protect specs: $ENG_PROTECT_SPECS"
fi

if [ -n "$DEMO" ]; then
	DEMO_DIRS=("$ROOT/$DEMO")
else
	# Descubrimiento por contenido (dirs con src/*.cpp): la profundidad varia con
	# techniques/features (tools/lib/demos.sh).
	mapfile -t DEMO_DIRS < <(list_demos "$ROOT")
fi

if [ ${#DEMO_DIRS[@]} -eq 0 ]; then
	echo "No se encontraron demos para ejecutar." >&2
	exit 1
fi

if [ "$WATCHDOG" -eq 1 ]; then
	export ENG_RUN_WATCHDOG=1
fi

if [ "$ON_TARGET" -eq 1 ]; then
	echo "== on-target =="
	if ! bash "$ROOT/tools/test-on-target.sh"; then
		echo "Regresion on-target fallo." >&2
		exit 1
	fi
fi

if [ "$PIXEL_ASSERT_SELFTEST" -eq 1 ]; then
	echo "== pixel-assert selftest =="
	if ! "$PIXEL_SELFTEST"; then
		echo "Pixel Assert selftest fallo." >&2
		exit 1
	fi
fi

# --- Sistema de tipos: "el campo nace etiquetado" (INTERNAL_TYPE_SYSTEM.md §1) ---
# Falla si aparece un MemoryBlock crudo convertido a dominio (salvo excepciones
# documentadas en el propio script). Es una comprobacion estatica y barata.
if [ -f "$TYPE_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== type-tagging =="
		if ! node "$TYPE_CHECK"; then
			echo "type-tagging fallo: hay MemoryBlock crudo convertido a dominio." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite type-tagging." >&2
	fi
fi

# --- Encoding: todo archivo de texto debe ser UTF-8 valido y sin mojibake ---
if [ -f "$ENCODING_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== encoding =="
		if ! node "$ENCODING_CHECK"; then
			echo "encoding fallo: hay archivos no-UTF8 o con mojibake." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite encoding." >&2
	fi
fi

# --- Enlaces: la documentacion canonica no debe tener enlaces relativos rotos ---
if [ -f "$LINKS_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== links =="
		if ! node "$LINKS_CHECK"; then
			echo "links fallo: hay enlaces relativos rotos en la documentacion." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite links." >&2
	fi
fi

# --- Texto de HUD: sin `char buf[N]` + `char* p = buf` (CODING_STYLE §Texto formateado) ---
# --- Códigos de fallo: sin hexadecimales opacos nuevos en mark_failed/mark_ready ---
MAGIC_FAIL_CHECK="$ROOT/tools/check/magic-fail.mjs"
if [ -f "$MAGIC_FAIL_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== magic-fail =="
		if ! node "$MAGIC_FAIL_CHECK"; then
			echo "magic-fail fallo: usa un enum/constante documentado para el código de fallo." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite magic-fail." >&2
	fi
fi

if [ -f "$RAW_TEXT_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== raw-text-buffer =="
		if ! node "$RAW_TEXT_CHECK"; then
			echo "raw-text-buffer fallo: texto crudo con puntero; usa StaticString + to_chars." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite raw-text-buffer." >&2
	fi
fi

# --- Regla de oro: cabeceras genericas sin escalares concretos ---
GENERIC_HEADERS_CHECK="$ROOT/tools/check/generic-headers.mjs"
if [ -f "$GENERIC_HEADERS_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== generic-headers =="
		if ! node "$GENERIC_HEADERS_CHECK"; then
			echo "generic-headers fallo: tipo concreto en cabecera generica." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite generic-headers." >&2
	fi
fi

# --- Fachada publica: la logica de demo/juego no incluye headers cubiertos ni tipos del backend ---
API_FACADE_CHECK="$ROOT/tools/check/api-facade.mjs"
if [ -f "$API_FACADE_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== api-facade =="
		if ! node "$API_FACADE_CHECK"; then
			echo "api-facade fallo: la logica de demo/juego debe usar eng/api/api.hpp (AGENTS 1.9)." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite api-facade." >&2
	fi
fi

# --- Docs de hallazgos: indexados en su README y con nombre kebab-case (AGENTS 1.3) ---
DOC_INDEX_CHECK="$ROOT/tools/check/doc-index.mjs"
if [ -f "$DOC_INDEX_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== doc-index =="
		if ! node "$DOC_INDEX_CHECK"; then
			echo "doc-index fallo: doc de hallazgo huerfano o con nombre fuera de la convencion." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite doc-index." >&2
	fi
fi

# --- Docs de arranque: rutas de herramientas citadas que no existen ---
ENTRYPOINTS_CHECK="$ROOT/tools/check/entrypoints.mjs"
if [ -f "$ENTRYPOINTS_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== entrypoints =="
		if ! node "$ENTRYPOINTS_CHECK"; then
			echo "entrypoints fallo: un doc de arranque cita una ruta de herramienta que no existe." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite entrypoints." >&2
	fi
fi

# --- AGENTS.md compacto: limite de tamano y enlaces a referencia/playbooks ---
AGENTS_COMPACT_CHECK="$ROOT/tools/check/agents-compact.mjs"
if [ -f "$AGENTS_COMPACT_CHECK" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== agents-compact =="
		if ! node "$AGENTS_COMPACT_CHECK"; then
			echo "agents-compact fallo: AGENTS.md crecio o perdio los enlaces/secciones de referencia." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite agents-compact." >&2
	fi
fi

# --- Manifiestos de assets: el header generado debe coincidir con su JSON (ROADMAP_GAME_API 4) ---
ASSET_MANIFESTS="$ROOT/tools/check/asset-manifests.mjs"
if [ -f "$ASSET_MANIFESTS" ]; then
	if command -v node >/dev/null 2>&1; then
		echo "== asset-manifests =="
		if ! node "$ASSET_MANIFESTS"; then
			echo "asset-manifests fallo: manifiesto desincronizado (regenera con gen-manifest.mjs)." >&2
			exit 1
		fi
	else
		echo "node no disponible; se omite asset-manifests." >&2
	fi
fi

# --- Gate de codegen: ningun ELF de demo con instrucciones 68020+/FPU (no corren en 68000/OCS) ---
# Audita los `.elf` ya compilados (`out/demos/**`). Falla si aparece `muls.l`/`fmove`/`extb.l`/`bf*`.
# Es la salvaguarda que sustituye a las libcalls cuando el engine las evita (ver
# docs/reference/toolchain/m68k-gcc.md). Solo corre si hay ELFs (no compila por si mismo).
ASM_AUDIT="$ROOT/tools/analyze/asm-audit.mjs"
if [ -f "$ASM_AUDIT" ] && command -v node >/dev/null 2>&1 && [ -d "$ROOT/out/demos" ]; then
	echo "== codegen (68000) =="
	if ! node "$ASM_AUDIT" --all; then
		echo "codegen fallo: hay instrucciones 68020+/FPU en un binario (no corre en 68000/OCS)." >&2
		exit 1
	fi
else
	echo "node/out-demos no disponible; se omite el gate de codegen." >&2
fi

# --- Gate de fps (opt-in): mide las demos de la bitacora y detecta deriva ---
# Lanza WinUAE por cada fila de la tabla trazable; por eso es opt-in. Falla si una
# demo medida en la misma fase (`detail`) baja del umbral (por defecto -10 %).
if [ "$FPS_GATE" -eq 1 ]; then
	FPS_CHECK="$ROOT/tools/debug/check-fps.mjs"
	if [ -f "$FPS_CHECK" ] && command -v node >/dev/null 2>&1; then
		echo "== fps gate =="
		FPS_ARGS=()
		[ -n "$FPS_THRESHOLD" ] && FPS_ARGS+=(--threshold "$FPS_THRESHOLD")
		[ "$FPS_WARN_ONLY" -eq 1 ] && FPS_ARGS+=(--warn-only)
		if ! node "$FPS_CHECK" ${FPS_ARGS[@]+"${FPS_ARGS[@]}"}; then
			echo "fps gate fallo: deriva de fps por encima del umbral." >&2
			exit 1
		fi
	else
		echo "node o check-fps no disponible; se omite fps gate." >&2
	fi
fi

# --- Codegen 68000: el camino caliente no debe llamar a libgcc (__mulsi3/__divsi3) ---
# Una operacion que deberia ser `muls.w`/`mulu.w` nativos convertida en llamada cuesta
# ~50+ ciclos. Se omite si no hay compilador cruzado disponible.
CODEGEN="$ROOT/tools/analyze/codegen-report.mjs"
if [ -f "$CODEGEN" ] && command -v node >/dev/null 2>&1; then
	CODEGEN_CXX="${AMIGA_BIN_PATH:-C:/Users/dvdjg/.vscode/extensions/bartmanabyss.amiga-debug-1.8.1/bin/win32}/opt/bin/m68k-amiga-elf-g++.exe"
	if [ -f "$CODEGEN_CXX" ]; then
		echo "== codegen (68000) =="
		if ! node "$CODEGEN"; then
			echo "codegen fallo: hay libcalls en el camino caliente." >&2
			exit 1
		fi
	else
		echo "codegen: sin compilador cruzado ($CODEGEN_CXX); se omite." >&2
	fi
fi

# --- Barrido de compilacion de TODAS las demos (opt-in: --build-all) ---------
# Compila la flota entera (no ejecuta): caza deriva de API acumulada. El barrido
# falla si alguna demo no compila (errores en out/build-all-demos/<demo>.log).
if [ "$BUILD_ALL" -eq 1 ]; then
	echo "== build-all (barrido de demos) =="
	if ! bash "$ROOT/tools/build/build-all-demos.sh"; then
		echo "build-all fallo: hay demos que no compilan (logs en out/build-all-demos/)." >&2
		exit 1
	fi
fi

MD="$REPORT_DIR/regression-report.md"
{
	echo "# Regression $TIMESTAMP"
	echo ""
	echo "| Demo | Build | Run | Analyze | Sequence | PixelAssert | Vision | Flicker | Dynamics | Record | Notes |"
	echo "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|"
} >"$MD"

JSON_RESULTS="[]"
FAILED=0

for demo_path in "${DEMO_DIRS[@]}"; do
	demo_name="$(basename "$demo_path")"
	# build/run/analyze esperan rutas relativas a ROOT (demos/<nombre>/).
	relative_demo="${demo_path#"$ROOT"/}"
	# Id de build/out (misma regla que build-demo.sh y las tools de vision): una feature usa la
	# ruta relativa a `demos/features/` con `/`→`_` (p. ej. `ui_amiga_300_gui_compositor`).
	if [[ "$relative_demo" == demos/features/* ]]; then
		demo_id="${relative_demo#demos/features/}"; demo_id="${demo_id//\//_}"
	else
		demo_id="$demo_name"
	fi
	build="pending"; run="skipped"; analyze="pending"; sequence="none"; pixel_assert="none"; essential="none"; flicker="none"; dynamics="none"; record="none"; notes=""
	reg_cfg="A500_debug"
	[ "$RELEASE_BUILD" -eq 1 ] && reg_cfg="A500_release"

	echo "== ${demo_name}: build =="
	build_args=("$BUILD" "$relative_demo")
	if [ "$RELEASE_BUILD" -eq 0 ]; then
		build_args+=("--debug")
	fi
	if ! "${build_args[@]}"; then
		build="fail"; notes="build"
	else
		build="ok"
		if [ "$SKIP_RUN" -eq 0 ]; then
			echo "== ${demo_name}: run =="
			run="pending"
			run_args=("$RUN" "$relative_demo")
			if [ "$WARP" -eq 1 ]; then run_args+=("--warp"); fi
			# Args por demo: fichero `run.args` en el dir de la demo, una opcion por linea
			# (ignora lineas vacias y comentarios `#`). Sirve para demos que necesitan extras
			# (p. ej. `--disk <adf>` en 214, o un timeout mayor).
			if [ -f "$demo_path/run.args" ]; then
				while IFS= read -r _a; do
					[ -z "$_a" ] && continue
					case "$_a" in \#*) continue ;; esac
					# Cada linea puede traer varios tokens (`--flag valor`): separar por palabras.
					read -r -a _words <<< "$_a"
					run_args+=("${_words[@]}")
				done < "$demo_path/run.args"
			fi
			# En un barrido, el emulador de la demo anterior puede quedar colgado ocupando el
			# puerto GDB 2345 (falso fallo "puerto ocupado"); libera SOLO los PIDs que escuchan
			# esos puertos (los de este barrido). No usar el script en paralelo con otro emulador.
			run_args+=("--reset-emulator")
			# --protect se propaga por env (ENG_PROTECT_SPECS) para que llegue
			# tambien a analyze-sequence.sh sin tocar sus parsers de args.
			if "${run_args[@]}"; then
				run="ok"
				echo "== ${demo_name}: analyze =="
				analyze="pending"
				if "$ANALYZE" "$relative_demo"; then
					analyze="ok"
				else
					analyze="fail"; notes="analyze"
				fi
			else
				run="fail"; notes="run"
			fi
		else
			analyze="pending"
			echo "== ${demo_name}: analyze =="
			if "$ANALYZE" "$relative_demo"; then analyze="ok"; else analyze="fail"; notes="analyze"; fi
		fi

		sequence_script="$demo_path/analyze-sequence.sh"
		if [ "$SKIP_RUN" -eq 0 ] && [ -f "$sequence_script" ]; then
			echo "== ${demo_name}: sequence =="
			sequence="pending"
			[ "$PIXEL_ASSERT" -eq 1 ] || [ "$REQUIRE_PIXEL_ASSERT_OK" -eq 1 ] && pixel_assert="pending"
			seq_args=("$sequence_script")
			[ "$WARP" -eq 1 ] && seq_args+=("--warp")
			[ "$PIXEL_ASSERT" -eq 1 ] && seq_args+=("--pixel-assert")
			[ "$REQUIRE_PIXEL_ASSERT_OK" -eq 1 ] && seq_args+=("--require-pixel-assert-ok")
			[ "$VISION_REVIEW" -eq 1 ] && seq_args+=("--vision-review")
			[ "$REQUIRE_VISION_REVIEW_OK" -eq 1 ] && seq_args+=("--require-vision-review-ok")
			[ -n "$VISION_PROVIDER" ] && seq_args+=("--vision-provider" "$VISION_PROVIDER")
			# `--vision-send-mode` solo tiene sentido con vision review; pasarlo siempre
			# rompia los `analyze-sequence.sh` por demo que no lo conocen.
			if [ "$VISION_REVIEW" -eq 1 ] || [ "$REQUIRE_VISION_REVIEW_OK" -eq 1 ]; then
				seq_args+=("--vision-send-mode" "$VISION_SEND_MODE")
			fi
			if "${seq_args[@]}"; then
				sequence="ok"
				{ [ "$PIXEL_ASSERT" -eq 1 ] || [ "$REQUIRE_PIXEL_ASSERT_OK" -eq 1 ]; } && pixel_assert="ok"
			else
				sequence="fail"; notes="sequence"
			fi
		fi
	fi

	# Gate de flujo de record/salida ordenada (opcional por demo: <demo>/analyze-record.sh).
	if [ "$SKIP_RUN" -eq 0 ] && [ "$build" = "ok" ] && [ -f "$demo_path/analyze-record.sh" ] && command -v node >/dev/null 2>&1; then
		echo "== ${demo_name}: record =="
		record="pending"
		if bash "$demo_path/analyze-record.sh" --config "$reg_cfg" --no-build; then
			record="ok"
		else
			record="fail"; notes="${notes:+$notes,}record"
		fi
	fi

	# Auditoria dinamica (obligatoria si la demo/juego declara vision-dynamics.json):
	# captura una secuencia con los parametros `capture` del spec (o defaults) sobre la
	# configuracion construida y ejecuta motion-audit (cuantitativo + VLM local).
	if [ -f "$demo_path/vision-dynamics.json" ] && [ "$SKIP_RUN" -eq 0 ] && command -v node >/dev/null 2>&1; then
		echo "== ${demo_name}: dynamics =="
		dynamics="pending"
		reg_cfg="A500_debug"
		[ "$RELEASE_BUILD" -eq 1 ] && reg_cfg="A500_release"
		DYN_SPEC_FILE="$demo_path/vision-dynamics.json"
		dyn_meta="$(DYN_SPEC_FILE="$DYN_SPEC_FILE" node -e "const fs=require('fs');const s=JSON.parse(fs.readFileSync(process.env.DYN_SPEC_FILE,'utf8'));const c=s.capture||{};const a=c.extra_args||[];process.stdout.write([c.wait_ms??'',c.settle_ms??'',c.frames??6,c.interval_ms??200,c.joy??'',c.joy_through===false?'0':'1',Array.isArray(a)?a.join(' '):''].join('|'))" 2>/dev/null || printf '||6|200||1|')"
		IFS='|' read -r cap_wait cap_settle cap_frames cap_interval cap_joy cap_joythrough cap_extra <<<"$dyn_meta"
		dyn_run_args=("$relative_demo" --config "$reg_cfg" --sequence-frames "${cap_frames:-6}" --sequence-interval-ms "${cap_interval:-200}")
		[ -n "$cap_wait" ] && dyn_run_args+=(--wait-ms "$cap_wait")
		[ -n "$cap_settle" ] && dyn_run_args+=(--settle-ms "$cap_settle")
		if [ -n "$cap_joy" ]; then
			dyn_run_args+=(--joy "$cap_joy")
			[ "$cap_joythrough" != "0" ] && dyn_run_args+=(--joy-through-sequence)
		fi
		if [ -n "$cap_extra" ]; then
			read -r -a _extra_words <<<"$cap_extra"
			dyn_run_args+=("${_extra_words[@]}")
		fi
		if bash "$ROOT/tools/run/run-demo.sh" "${dyn_run_args[@]}" >/dev/null 2>&1; then
			dyn_seq_dir="$ROOT/out/run/$demo_id/$reg_cfg/sequence"
			dyn_audit_args=("$dyn_seq_dir" "--spec" "$DYN_SPEC_FILE" "--out-dir" "$dyn_seq_dir")
			if [ "${MOTION_OLLAMA:-1}" != "0" ]; then dyn_audit_args+=(--ollama --require-vlm); fi
			if node "$ROOT/tools/analyze/motion-audit.mjs" "${dyn_audit_args[@]}"; then
				dynamics="ok"
			else
				dynamics="fail"; notes="${notes:+$notes,}dynamics"
			fi
		else
			dynamics="fail"; notes="${notes:+$notes,}dynamics-capture"
		fi
	fi

	# Frames esenciales con modelo de visión (solo si la demo los declara en
	# `vision-points.json` y Ollama está disponible; ver tools/vision-review/).
	# Salida del tool: 0=ok, 3=skip (sin Ollama/secuencia), 4=mismatch (informativo),
	# 1=fail (mismatch con --require-ok).
	if [ "$SKIP_ESSENTIAL" -eq 0 ] && [ "$SKIP_RUN" -eq 0 ] && [ -f "$demo_path/vision-points.json" ] && command -v node >/dev/null 2>&1; then
		echo "== ${demo_name}: essential-frames =="
		ess_args=("$ESSENTIAL" --demo "$relative_demo")
		[ "$REQUIRE_ESSENTIAL_OK" -eq 1 ] && ess_args+=(--require-ok)
		"${ess_args[@]}"; ec=$?
		case "$ec" in
			0) essential="ok" ;;
			3) essential="skip" ;;
			4) essential="mismatch"; notes="${notes:+$notes,}vision" ;;
			*) essential="fail"; notes="${notes:+$notes,}vision" ;;
		esac
	fi

	# Parpadeo/glitch (opt-in `--flicker`): detector determinista (OpenCV) + modelo de visión solo
	# sobre la sospecha localizada. Columna `Flicker`: ok (sin candidatos), candidates (hay zonas
	# sospechosas), skip (sin secuencia/detector).
	# Gate por demo: si existe `<demo>/flicker-baseline.json`, se comprueban sus límites:
	#   - `max_candidates` (nº de candidatos del detector);
	#   - `max_blocks_low` (máx. de bloques con SSIM bajo del frame-diff = cambio estructural).
	# Superar un límite es fallo aunque no se pase `--require-flicker-ok`. Así una demo declara
	# explícitamente su estabilidad (p. ej. ambos a 0).
	# Bandas alternas (flicker 1-de-cada-2 frames): check objetivo por luminancia de
	# bandas (el modelo de visión no lo caza; ver DEMO_VISUAL_DEBUG §6.4.1). Opt-in con
	# `--flicker`; solo actúa si hay una secuencia por paso del run.
	if [ "$FLICKER" -eq 1 ] && [ "$SKIP_RUN" -eq 0 ] && command -v node >/dev/null 2>&1; then
		seq_dir="$(ls -d "$ROOT/out/run/${demo_id}"/*/sequence 2>/dev/null | head -1)"
		if [ -n "$seq_dir" ] && ls "$seq_dir"/frame_*_f*.png >/dev/null 2>&1; then
			if ! node "$ROOT/tools/analyze/check-alternating-bands.mjs" "$seq_dir" >/dev/null 2>&1; then
				flicker="fail"; notes="${notes:+$notes,}bandas-alternas"
			fi
		fi
	fi

	if [ "$FLICKER" -eq 1 ] && [ "$SKIP_RUN" -eq 0 ] && command -v node >/dev/null 2>&1; then
		echo "== ${demo_name}: flicker =="
		flicker_json="$ROOT/out/vision-review/${demo_id}/flicker-report.json"
		rm -f "$flicker_json"
		node "$FLICKER_TOOL" --demo "$relative_demo" >/dev/null 2>&1
		if [ -f "$flicker_json" ]; then
			ncand="$(node -e "const j=require('$flicker_json');const d=j.detector;process.stdout.write(String(d&&d.candidates?d.candidates.length:0))" 2>/dev/null || echo 0)"
			nblocks="$(node -e "const j=require('$flicker_json');const p=(j.frameDiff||[]).map(x=>x.blocks_low||0);process.stdout.write(String(p.length?Math.max(...p):0))" 2>/dev/null || echo 0)"
			base_c=""; base_b=""
			[ -f "$demo_path/flicker-baseline.json" ] && base_c="$(node -e "try{process.stdout.write(String(require('$demo_path/flicker-baseline.json').max_candidates))}catch{}" 2>/dev/null)"
			[ -f "$demo_path/flicker-baseline.json" ] && base_b="$(node -e "try{const v=require('$demo_path/flicker-baseline.json').max_blocks_low;if(v!==undefined)process.stdout.write(String(v))}catch{}" 2>/dev/null)"
			over="no"
			# Una demo con baseline exige el detector temporal y el análisis compensado. Si OpenCV
			# no está disponible, no convertir la falta de datos en cero candidatos/bloques.
			if { [ -n "$base_c" ] || [ -n "$base_b" ]; } && ! node -e "const j=require('$flicker_json');const p=j.frameDiff||[];const a=j.motionAlignment||{};if(!j.detector||!Array.isArray(j.detector.candidates)||j.detector.candidates.some(c=>c.type&&c.type.includes('analysis-unavailable'))||(!a.applied&&a.reason!=='no_global_translation')||!p.length||p.some(x=>!Number.isFinite(x.blocks_low)))process.exit(1)" >/dev/null 2>&1; then
				over="yes"
				flicker="fail"; notes="${notes:+$notes,}flicker-analysis-unavailable"
			fi
			[ -n "$base_c" ] && [ "${ncand:-0}" -gt "$base_c" ] && over="yes"
			[ -n "$base_b" ] && [ "${nblocks:-0}" -gt "$base_b" ] && over="yes"
			if [ "$over" = "yes" ]; then
				flicker="fail"; notes="${notes:+$notes,}flicker"
			elif [ -n "$base_c" ] || [ -n "$base_b" ]; then
				flicker="ok"
			elif [ "${ncand:-0}" = "0" ]; then
				flicker="ok"
			else
				flicker="candidates"
				notes="${notes:+$notes,}flicker"
			fi
		else
			if [ -f "$demo_path/flicker-baseline.json" ]; then
				flicker="fail"; notes="${notes:+$notes,}flicker-report-missing"
			else
				flicker="skip"
			fi
		fi
	fi

	{
		echo "| $demo_name | $build | $run | $analyze | $sequence | $pixel_assert | $essential | $flicker | $dynamics | $record | $notes |"
	} >>"$MD"

	if [ "$build" != "ok" ] || { [ "$run" != "ok" ] && [ "$run" != "skipped" ]; } || \
	   [ "$analyze" != "ok" ] || { [ "$sequence" != "ok" ] && [ "$sequence" != "none" ]; } || \
	   { [ "$pixel_assert" != "ok" ] && [ "$pixel_assert" != "none" ]; } || \
	   [ "$essential" = "fail" ] || \
	   [ "$flicker" = "fail" ] || \
	   { [ "$dynamics" != "ok" ] && [ "$dynamics" != "none" ]; } || \
	   { [ "$record" != "ok" ] && [ "$record" != "none" ]; } || \
	   { [ "$REQUIRE_FLICKER_OK" -eq 1 ] && [ "$flicker" = "candidates" ]; }; then
		FAILED=$((FAILED + 1))
		if [ "$KEEP_GOING" -eq 0 ]; then
			break
		fi
	fi
done

if [ "$AUDIO_GATE" -eq 1 ]; then
	echo "== audio gate (700_arkanoid) =="
	if bash "$ROOT/games/700_arkanoid/analyze-audio.sh"; then
		echo "audio gate OK."
	else
		echo "audio gate FAIL." >&2
		FAILED=$((FAILED + 1))
	fi
fi

echo ""
echo "Regression report: $MD"
if [ "$FAILED" -gt 0 ]; then
	echo "Regression failed: $FAILED demo(s)." >&2
	exit 1
fi
echo "Regression OK."
exit 0
