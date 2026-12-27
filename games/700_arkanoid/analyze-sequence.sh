#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Secuencia + visión (H2, R0) para el juego de referencia 700 y consumidores.
#
# 1) Ejecuta `tools/run/run-demo.sh` con captura de secuencia (mínimo 6 frames por
#    defecto) sobre la build indicada (A500_release por defecto).
# 2) Comprueba que la secuencia tiene los frames pedidos y no está vacía.
# 3) Ejecuta `tools/analyze/vision-final.mjs` con el prompt canónico
#    (`tools/analyze/vision-prompt.txt`) para generar `<demo-dir>/src/VISION.md`.
#
# Por defecto escribe en `games/700_arkanoid/src/VISION.md`. Para probar con una demo
# existente sin sobrescribir su VISION.md, usa `--demo-dir out/tmp/...`; si el objetivo
# no es 700 y no se pasa --demo-dir, se usa automáticamente `out/tmp/vision-<demo>`.
#
# Uso:
#   bash games/700_arkanoid/analyze-sequence.sh [<juego|ruta>] [opciones]
#     --config <cfg>       build a ejecutar (def. A500_release)
#     --frames N           frames a capturar (mínimo 6; def. 6)
#     --interval-ms N      intervalo entre capturas (def. 150)
#     --wait-ms N          espera tras READY antes de capturar (def. 8000)
#     --joy spec           entrada mantenida durante la captura (p. ej. 1:right)
#     --joy-through-sequence  mantener la entrada hasta acabar la secuencia
#     --warp               ejecutar el emulador en warp durante la captura
#     --demo-dir <dir>     carpeta de la demo donde escribir src/VISION.md
#     --model <modelo>     modelo Ollama (def. el de vision-final.mjs)
#     --vision-frames K    frames que pasa a vision-final.mjs (def. 5)
#     --build              compila aunque exista el binario
#     --no-build           no compila (falla si falta el binario)
#   Puertos WinUAE: respeta WINUAE_GDB_PORT/WINUAE_SIDE_CHANNEL_PORT del entorno.
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

TARGET="games/700_arkanoid"
CONFIG="A500_release"
FRAMES=6
INTERVAL_MS=150
WAIT_MS=8000
JOY=""
JOY_THROUGH=0
WARP=0
DEMO_DIR=""
MODEL=""
VISION_FRAMES=5
BUILD_MODE="auto"
POSITIONAL=()

usage() {
	sed -n '2,35p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [ "$#" -gt 0 ]; do
	case "$1" in
		--config) CONFIG="${2:-}"; shift 2 ;;
		--frames) FRAMES="${2:-}"; shift 2 ;;
		--interval-ms) INTERVAL_MS="${2:-}"; shift 2 ;;
		--wait-ms) WAIT_MS="${2:-}"; shift 2 ;;
		--joy) JOY="${2:-}"; shift 2 ;;
		--joy-through-sequence) JOY_THROUGH=1; shift ;;
		--warp) WARP=1; shift ;;
		--demo-dir) DEMO_DIR="${2:-}"; shift 2 ;;
		--model) MODEL="${2:-}"; shift 2 ;;
		--vision-frames) VISION_FRAMES="${2:-}"; shift 2 ;;
		--build) BUILD_MODE="force"; shift ;;
		--no-build) BUILD_MODE="never"; shift ;;
		-h|--help) usage; exit 0 ;;
		--*) echo "[analyze-sequence] argumento desconocido: $1" >&2; exit 2 ;;
		*) POSITIONAL+=("$1"); shift ;;
	esac
done
if [ "${#POSITIONAL[@]}" -ge 1 ]; then TARGET="${POSITIONAL[0]}"; fi
if [ "${#POSITIONAL[@]}" -gt 1 ]; then echo "[analyze-sequence] demasiados argumentos posicionales" >&2; exit 2; fi
if ! [[ "$FRAMES" =~ ^[0-9]+$ ]] || [ "$FRAMES" -lt 6 ]; then
	echo "[analyze-sequence] --frames debe ser un entero >= 6" >&2
	exit 2
fi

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

TARGET_PATH="$(resolve_target "$TARGET")"
DEMO_ID="$(demo_id_from_path "$TARGET_PATH")"
EXE="$ROOT/out/demos/$DEMO_ID/$CONFIG/$DEMO_ID.$CONFIG.exe"
BUILD_FLAG="--debug"
case "$CONFIG" in *release*) BUILD_FLAG="--release" ;; esac

if [ ! -d "$ROOT/$TARGET_PATH/src" ] || [ -z "$(find "$ROOT/$TARGET_PATH/src" -maxdepth 3 -name '*.cpp' -print -quit 2>/dev/null || true)" ]; then
	echo "[analyze-sequence] falta código fuente en $TARGET_PATH/src (¿H1 aún no lo ha creado?); no hay secuencia que capturar" >&2
	exit 2
fi

if [ "$BUILD_MODE" = "force" ] || { [ "$BUILD_MODE" = "auto" ] && [ ! -f "$EXE" ]; }; then
	echo "[analyze-sequence] build $TARGET_PATH ($CONFIG)…"
	bash "$ROOT/tools/build/build-demo.sh" "$TARGET_PATH" "$BUILD_FLAG"
fi
if [ ! -f "$EXE" ]; then
	echo "[analyze-sequence] falta $EXE; compila con: bash tools/build/build-demo.sh $TARGET_PATH $BUILD_FLAG" >&2
	exit 2
fi

RUN_ARGS=("$TARGET_PATH" --config "$CONFIG" --wait-ms "$WAIT_MS"
	--sequence-frames "$FRAMES" --sequence-interval-ms "$INTERVAL_MS")
if [ -n "$JOY" ]; then RUN_ARGS+=(--joy "$JOY"); fi
if [ "$JOY_THROUGH" -eq 1 ]; then RUN_ARGS+=(--joy-through-sequence); fi
if [ "$WARP" -eq 1 ]; then RUN_ARGS+=(--warp); fi
echo "[analyze-sequence] comando: bash tools/run/run-demo.sh ${RUN_ARGS[*]}"
bash "$ROOT/tools/run/run-demo.sh" "${RUN_ARGS[@]}" >/dev/null

SEQ_DIR="out/run/$DEMO_ID/$CONFIG/sequence"
if [ ! -d "$ROOT/$SEQ_DIR" ]; then
	echo "[analyze-sequence] no existe la secuencia $SEQ_DIR" >&2
	exit 1
fi
FRAME_COUNT="$(find "$ROOT/$SEQ_DIR" -maxdepth 1 -type f -name 'frame_*.png' | wc -l | tr -d ' ')"
if [ "$FRAME_COUNT" -lt "$FRAMES" ]; then
	echo "[analyze-sequence] secuencia incompleta: $FRAME_COUNT/$FRAMES frames en $SEQ_DIR" >&2
	exit 1
fi
EMPTY_FRAMES="$(find "$ROOT/$SEQ_DIR" -maxdepth 1 -type f -name 'frame_*.png' -size 0 | wc -l | tr -d ' ')"
if [ "$EMPTY_FRAMES" -ne 0 ]; then
	echo "[analyze-sequence] hay $EMPTY_FRAMES frame(s) vacío(s) en $SEQ_DIR" >&2
	exit 1
fi
echo "[analyze-sequence] secuencia OK: $FRAME_COUNT frames en $SEQ_DIR"

if [ -z "$DEMO_DIR" ]; then
	if [ "$TARGET_PATH" = "games/700_arkanoid" ]; then
		DEMO_DIR="games/700_arkanoid"
	else
		DEMO_DIR="out/tmp/vision-$DEMO_ID"
	fi
fi
echo "[analyze-sequence] destino VISION.md: $DEMO_DIR/src/VISION.md"

# Auditoría dinámica (cuantitativa + VLM local) si la demo declara su spec.
# Obligatoria antes de la visión estática: detecta trayectorias atascadas,
# saltos y rebotes que una descripción estática del VLM no ve.
DYNAMICS_SPEC="$ROOT/$DEMO_DIR/vision-dynamics.json"
if [ -f "$DYNAMICS_SPEC" ]; then
	DYNAMICS_ARGS=("$ROOT/$SEQ_DIR" "--spec" "$DYNAMICS_SPEC" "--out-dir" "$ROOT/$SEQ_DIR")
	if [ "${MOTION_OLLAMA:-1}" != "0" ]; then DYNAMICS_ARGS+=(--ollama --require-vlm); fi
	echo "[analyze-sequence] auditoría dinámica: node tools/analyze/motion-audit.mjs ${DYNAMICS_ARGS[*]}"
	if ! node "$ROOT/tools/analyze/motion-audit.mjs" "${DYNAMICS_ARGS[@]}"; then
		echo "[analyze-sequence] FALLO: auditoría dinámica en $SEQ_DIR (ver VALIDACION_DINAMICA.md)" >&2
		exit 1
	fi
fi

REGIONS_SPEC="$ROOT/$DEMO_DIR/vision-regions.json"
if [ -f "$REGIONS_SPEC" ]; then
	echo "[analyze-sequence] invariantes de píxeles: node tools/analyze/scene-regions.mjs $SEQ_DIR --spec $DEMO_DIR/vision-regions.json"
	if ! node "$ROOT/tools/analyze/scene-regions.mjs" "$ROOT/$SEQ_DIR" --spec "$REGIONS_SPEC"; then
		echo "[analyze-sequence] FALLO: invariantes visuales (muros/estelas) en $SEQ_DIR" >&2
		exit 1
	fi
fi

VISION_ARGS=("$DEMO_ID" "$SEQ_DIR" "--demo-dir" "$DEMO_DIR" "--frames" "$VISION_FRAMES")
if [ -n "$MODEL" ]; then VISION_ARGS+=(--model "$MODEL"); fi
echo "[analyze-sequence] comando: node tools/analyze/vision-final.mjs ${VISION_ARGS[*]}"
node "$ROOT/tools/analyze/vision-final.mjs" "${VISION_ARGS[@]}"
VISION_FILE="$ROOT/$DEMO_DIR/src/VISION.md"
if [ ! -s "$VISION_FILE" ]; then
	echo "[analyze-sequence] vision-final no generó $VISION_FILE" >&2
	exit 1
fi
echo "[analyze-sequence] PASS: secuencia ($FRAME_COUNT frames) + VISION.md generada en $DEMO_DIR/src/VISION.md"
