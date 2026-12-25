#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Gate de fps estable (H2, R0) para el juego de referencia 700 y consumidores.
#
# Mide con la herramienta canónica `tools/debug/measure-fps.mjs` (8 sub-ventanas,
# contador de ciclos del periférico de depuración) y clasifica con
# `games/700_arkanoid/analyze-lib.mjs` (criterio compartido con el test host):
#   - mediana del núcleo (ventanas 3..N, se descartan las 2 de arranque) >= 49,0 fps;
#   - al menos el 60 % de las ventanas del núcleo >= 49,0 fps (>= 4/6 con 8 ventanas);
#   - dispersión max-min <= max(2,0, 10 % de la mediana) y `stable` no puede ser false;
#   - sin cuantización a 1/N campos (quantizedFields <= 1);
#   - al menos 4 ventanas con fps finito.
# Imprime PASS/FAIL con valores y guarda el JSON crudo para reproducibilidad.
#
# Uso:
#   bash games/700_arkanoid/analyze-fps.sh [<juego|ruta>] [CONFIG] [opciones]
#     --from-json <f>   clasifica un JSON de measure-fps ya existente (sin emulador)
#     --duration-ms N   duración de la medida (def. 20000, como measure-fps)
#     --joy spec        entrada mantenida durante la ventana (p. ej. 1:right,1:fire)
#     --threshold X     umbral de mediana/ventanas (def. 49.0)
#     --build           compila aunque exista el binario
#     --no-build        no compila aunque falte (falla con mensaje)
#     --no-prepare      no prepara runner.uae si falta
#     --save <fichero>  guarda el JSON crudo en esa ruta (def. out/tmp/700_arkanoid/...)
#     --json            imprime además el JSON de clasificación en la última línea
#   Por defecto: target games/700_arkanoid, config A500_release.
# Puertos WinUAE: respeta WINUAE_GDB_PORT/WINUAE_SIDE_CHANNEL_PORT del entorno.
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

TARGET="games/700_arkanoid"
CONFIG="A500_release"
FROM_JSON=""
DURATION_MS="20000"
JOY=""
THRESHOLD="49.0"
BUILD_MODE="auto"
PREPARE=1
SAVE=""
JSON_OUT=0
POSITIONAL=()

usage() {
	sed -n '2,27p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [ "$#" -gt 0 ]; do
	case "$1" in
		--from-json) FROM_JSON="${2:-}"; shift 2 ;;
		--duration-ms) DURATION_MS="${2:-}"; shift 2 ;;
		--joy) JOY="${2:-}"; shift 2 ;;
		--threshold) THRESHOLD="${2:-}"; shift 2 ;;
		--build) BUILD_MODE="force"; shift ;;
		--no-build) BUILD_MODE="never"; shift ;;
		--no-prepare) PREPARE=0; shift ;;
		--save) SAVE="${2:-}"; shift 2 ;;
		--json) JSON_OUT=1; shift ;;
		-h|--help) usage; exit 0 ;;
		--*) echo "[analyze-fps] argumento desconocido: $1" >&2; exit 2 ;;
		*) POSITIONAL+=("$1"); shift ;;
	esac
done

if [ "${#POSITIONAL[@]}" -ge 1 ]; then TARGET="${POSITIONAL[0]}"; fi
if [ "${#POSITIONAL[@]}" -ge 2 ]; then CONFIG="${POSITIONAL[1]}"; fi
if [ "${#POSITIONAL[@]}" -gt 2 ]; then echo "[analyze-fps] demasiados argumentos posicionales" >&2; exit 2; fi
if ! command -v node >/dev/null 2>&1; then echo "[analyze-fps] node no disponible" >&2; exit 1; fi

resolve_target() {
	local arg="${1%/}"
	if [ -d "$ROOT/$arg" ]; then printf '%s\n' "$arg"; return 0; fi
	local found
	found="$(find "$ROOT/games" "$ROOT/demos" -type d -name "$(basename "$arg")" 2>/dev/null | head -1 || true)"
	if [ -n "$found" ]; then printf '%s\n' "${found#"$ROOT"/}"; return 0; fi
	printf '%s\n' "$arg"
}

demo_id_from_path() {
	local rel="${1//\\//}"
	case "$rel" in
		demos/features/*) printf '%s' "${rel#demos/features/}" | tr '/' '_' ;;
		*) basename "$rel" ;;
	esac
}

if [ -n "$FROM_JSON" ]; then
	if [ ! -f "$FROM_JSON" ]; then echo "[analyze-fps] no existe $FROM_JSON" >&2; exit 2; fi
	echo "[analyze-fps] fuente JSON: $FROM_JSON"
	CLS_ARGS=(--from-json "$FROM_JSON" --threshold "$THRESHOLD")
	if [ "$JSON_OUT" -eq 1 ]; then CLS_ARGS+=(--json); fi
	node "$ROOT/games/700_arkanoid/analyze-fps.mjs" "${CLS_ARGS[@]}"
	exit $?
fi

TARGET_PATH="$(resolve_target "$TARGET")"
DEMO_ID="$(demo_id_from_path "$TARGET_PATH")"
EXE="$ROOT/out/demos/$DEMO_ID/$CONFIG/$DEMO_ID.$CONFIG.exe"
RUNNER_UAE="$ROOT/out/run/$DEMO_ID/$CONFIG/runner.uae"
BUILD_FLAG="--debug"
case "$CONFIG" in *release*) BUILD_FLAG="--release" ;; esac

if [ ! -d "$ROOT/$TARGET_PATH/src" ] || [ -z "$(find "$ROOT/$TARGET_PATH/src" -maxdepth 3 -name '*.cpp' -print -quit 2>/dev/null || true)" ]; then
	echo "[analyze-fps] falta código fuente en $TARGET_PATH/src (¿H1 aún no lo ha creado?); no hay binario que medir" >&2
	exit 2
fi

if [ "$BUILD_MODE" = "force" ] || { [ "$BUILD_MODE" = "auto" ] && [ ! -f "$EXE" ]; }; then
	echo "[analyze-fps] build $TARGET_PATH ($CONFIG)…"
	bash "$ROOT/tools/build/build-demo.sh" "$TARGET_PATH" "$BUILD_FLAG"
fi
if [ ! -f "$EXE" ]; then
	echo "[analyze-fps] falta $EXE; compila con: bash tools/build/build-demo.sh $TARGET_PATH $BUILD_FLAG" >&2
	exit 2
fi
if [ "$BUILD_MODE" = "never" ] && [ ! -f "$RUNNER_UAE" ] && [ "$PREPARE" -eq 1 ]; then
	echo "[analyze-fps] falta $RUNNER_UAE (--no-build no prepara)" >&2
	exit 2
fi
if [ "$PREPARE" -eq 1 ] && [ ! -f "$RUNNER_UAE" ]; then
	echo "[analyze-fps] preparando runner.uae con run-demo.sh…"
	bash "$ROOT/tools/run/run-demo.sh" "$TARGET_PATH" --config "$CONFIG" --wait-ms 500 >/dev/null 2>&1 || {
		echo "[analyze-fps] aviso: falló la preparación de runner.uae" >&2
	}
fi

SAVE_PATH="${SAVE:-$ROOT/out/tmp/700_arkanoid/analyze-fps-${DEMO_ID}-${CONFIG}.json}"
mkdir -p "$(dirname "$SAVE_PATH")"
LOG_PATH="$(dirname "$SAVE_PATH")/.analyze-fps-${DEMO_ID}-${CONFIG}.log"

MEASURE_ARGS=("$DEMO_ID" "$CONFIG" "--json" "--duration-ms" "$DURATION_MS")
if [ -n "$JOY" ]; then MEASURE_ARGS+=("--joy" "$JOY"); fi
echo "[analyze-fps] comando: node tools/debug/measure-fps.mjs ${MEASURE_ARGS[*]}"
set +e
node "$ROOT/tools/debug/measure-fps.mjs" "${MEASURE_ARGS[@]}" >"$LOG_PATH" 2>&1
MEASURE_RC=$?
set -e
if [ "$MEASURE_RC" -ne 0 ]; then
	echo "[analyze-fps] measure-fps terminó con código $MEASURE_RC; log:" >&2
	cat "$LOG_PATH" >&2
	exit "$MEASURE_RC"
fi
grep -E '^\[fps\]' "$LOG_PATH" || true
if ! grep '^{' "$LOG_PATH" | tail -1 >"$SAVE_PATH" || [ ! -s "$SAVE_PATH" ]; then
	echo "[analyze-fps] measure-fps no emitió JSON; log:" >&2
	cat "$LOG_PATH" >&2
	exit 2
fi
echo "[analyze-fps] JSON guardado en $SAVE_PATH"
CLS_ARGS=(--from-json "$SAVE_PATH" --threshold "$THRESHOLD")
if [ "$JSON_OUT" -eq 1 ]; then CLS_ARGS+=(--json); fi
set +e
node "$ROOT/games/700_arkanoid/analyze-fps.mjs" "${CLS_ARGS[@]}"
ANALYZE_RC=$?
set -e
exit "$ANALYZE_RC"
