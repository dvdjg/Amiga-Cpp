#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Presupuesto de tamaño de ejecutable y comprobación de carga A500 (H2, R0).
#
# Límite empírico documentado (AmigaDOS, A500/OCS, quickstart A500 del runner):
#   - `demos/techniques/amiga/playfield/213_tiled_stream_world/VALIDATION.md`:
#     559.404 bytes cargan (READY); 572.060 bytes fallan al cargar con error 103
#     de AmigaDOS (`Unable to load :a.exe`); incrustar +5 KB también lo provocó.
# El gate usa un presupuesto conservador de 550.000 bytes para el `.exe` HUNK
# (el fichero que carga AmigaDOS; el `.elf` es artefacto de depuración y no se carga),
# dejando ~9,4 KB de margen bajo el último tamaño conocido que carga.
#
# Uso:
#   bash games/700_arkanoid/analyze-size.sh [<juego|ruta>] [CONFIG] [opciones]
#     --config <cfg>       build a medir (def. A500_release)
#     --max-bytes N        presupuesto del perfil en bytes (def. 550000)
#     --build              compila aunque exista el binario
#     --load-check         además ejecuta `run-demo.sh` para validar la carga real en A500
#     --wait-ms N          espera de `--load-check` (def. 8000)
#     --json               imprime una línea JSON con las métricas al final
#   Por defecto: target games/700_arkanoid, config A500_release.
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

TARGET="games/700_arkanoid"
CONFIG="A500_release"
MAX_BYTES=550000
BUILD_MODE="auto"
LOAD_CHECK=0
WAIT_MS=8000
JSON_OUT=0
POSITIONAL=()

# Presupuesto por defecto y evidencia empírica (para el informe).
KNOWN_GOOD_BYTES=559404
KNOWN_FAIL_BYTES=572060
LIMIT_EVIDENCE="demos/techniques/amiga/playfield/213_tiled_stream_world/VALIDATION.md"

usage() {
	sed -n '2,25p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [ "$#" -gt 0 ]; do
	case "$1" in
		--config) CONFIG="${2:-}"; shift 2 ;;
		--max-bytes) MAX_BYTES="${2:-}"; shift 2 ;;
		--build) BUILD_MODE="force"; shift ;;
		--load-check) LOAD_CHECK=1; shift ;;
		--wait-ms) WAIT_MS="${2:-}"; shift 2 ;;
		--json) JSON_OUT=1; shift ;;
		-h|--help) usage; exit 0 ;;
		--*) echo "[analyze-size] argumento desconocido: $1" >&2; exit 2 ;;
		*) POSITIONAL+=("$1"); shift ;;
	esac
done
if [ "${#POSITIONAL[@]}" -ge 1 ]; then TARGET="${POSITIONAL[0]}"; fi
if [ "${#POSITIONAL[@]}" -ge 2 ]; then CONFIG="${POSITIONAL[1]}"; fi
if [ "${#POSITIONAL[@]}" -gt 2 ]; then echo "[analyze-size] demasiados argumentos posicionales" >&2; exit 2; fi
if ! [[ "$MAX_BYTES" =~ ^[0-9]+$ ]]; then echo "[analyze-size] --max-bytes debe ser entero" >&2; exit 2; fi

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

file_bytes() {
	wc -c <"$1" | tr -d ' '
}

TARGET_PATH="$(resolve_target "$TARGET")"
DEMO_ID="$(demo_id_from_path "$TARGET_PATH")"
EXE="$ROOT/out/demos/$DEMO_ID/$CONFIG/$DEMO_ID.$CONFIG.exe"
ELF="$ROOT/out/demos/$DEMO_ID/$CONFIG/$DEMO_ID.$CONFIG.elf"
BUILD_FLAG="--debug"
case "$CONFIG" in *release*) BUILD_FLAG="--release" ;; esac

if [ "$BUILD_MODE" = "force" ] || { [ "$BUILD_MODE" = "auto" ] && [ ! -f "$EXE" ]; }; then
	if [ ! -d "$ROOT/$TARGET_PATH/src" ] || [ -z "$(find "$ROOT/$TARGET_PATH/src" -maxdepth 3 -name '*.cpp' -print -quit 2>/dev/null || true)" ]; then
		echo "[analyze-size] falta código fuente en $TARGET_PATH/src (¿H1 aún no lo ha creado?); no hay .exe que medir" >&2
		exit 2
	fi
	echo "[analyze-size] build $TARGET_PATH ($CONFIG)…"
	bash "$ROOT/tools/build/build-demo.sh" "$TARGET_PATH" "$BUILD_FLAG"
fi
if [ ! -f "$EXE" ]; then
	echo "[analyze-size] falta $EXE; compila con: bash tools/build/build-demo.sh $TARGET_PATH $BUILD_FLAG" >&2
	exit 2
fi

EXE_BYTES="$(file_bytes "$EXE")"
ELF_BYTES=""
if [ -f "$ELF" ]; then ELF_BYTES="$(file_bytes "$ELF")"; fi
MARGIN=$((MAX_BYTES - EXE_BYTES))
PCT="$(awk -v b="$EXE_BYTES" -v m="$MAX_BYTES" 'BEGIN { printf "%.1f", (b * 100.0) / m }')"
STATUS="PASS"
if [ "$EXE_BYTES" -gt "$MAX_BYTES" ]; then STATUS="FAIL"; fi

echo "[analyze-size] $DEMO_ID/$CONFIG"
echo "  exe: $EXE"
echo "       $EXE_BYTES bytes (presupuesto $MAX_BYTES; $PCT %; margen $MARGIN bytes)"
if [ -n "$ELF_BYTES" ]; then
	echo "  elf: $ELF"
	echo "       $ELF_BYTES bytes (artefacto de depuración; no lo carga AmigaDOS)"
fi
echo "  evidencia del límite: $KNOWN_GOOD_BYTES bytes cargan y $KNOWN_FAIL_BYTES fallan con error 103 ($LIMIT_EVIDENCE)"

if [ "$STATUS" = "FAIL" ]; then
	EXCESS=$((EXE_BYTES - MAX_BYTES))
	echo "[analyze-size] $STATUS: el .exe supera el presupuesto por $EXCESS bytes (riesgo de error 103 de AmigaDOS)" >&2
else
	if [ "$MARGIN" -lt 10240 ]; then
		echo "[analyze-size] AVISO: margen bajo ($MARGIN bytes < 10 KB) respecto al presupuesto"
	fi
fi

LOAD_STATUS="SKIP"
LOAD_DETAIL=""
if [ "$LOAD_CHECK" -eq 1 ]; then
	LOG_FILE="$ROOT/out/tmp/700_arkanoid/analyze-size-load-$DEMO_ID-$CONFIG.log"
	mkdir -p "$(dirname "$LOG_FILE")"
	LOAD_ARGS=("$TARGET_PATH" --config "$CONFIG" --wait-ms "$WAIT_MS")
	echo "[analyze-size] comprobación de carga A500: bash tools/run/run-demo.sh ${LOAD_ARGS[*]}"
	set +e
	bash "$ROOT/tools/run/run-demo.sh" "${LOAD_ARGS[@]}" >"$LOG_FILE" 2>&1
	LOAD_RC=$?
	set -e
	if [ "$LOAD_RC" -eq 0 ]; then
		LOAD_STATUS="PASS"
		LOAD_DETAIL="run-demo READY"
	else
		LOAD_STATUS="FAIL"
		LOAD_DETAIL="run-demo exit $LOAD_RC"
		echo "[analyze-size] carga A500 FAIL: $(tail -3 "$LOG_FILE" | tr '\n' ' ')" >&2
		echo "[analyze-size] log: $LOG_FILE" >&2
	fi
fi

if [ "$STATUS" = "PASS" ] && [ "$LOAD_STATUS" != "FAIL" ]; then
	echo "[analyze-size] PASS: tamaño $EXE_BYTES <= $MAX_BYTES bytes; carga=$LOAD_STATUS"
	FINAL_RC=0
else
	echo "[analyze-size] FAIL: tamaño=$STATUS carga=$LOAD_STATUS"
	FINAL_RC=1
fi

if [ "$JSON_OUT" -eq 1 ]; then
	printf '{"demo":"%s","config":"%s","exeBytes":%s,"elfBytes":%s,"maxBytes":%s,"marginBytes":%s,"sizePass":%s,"loadStatus":"%s","loadDetail":"%s"}\n' \
		"$DEMO_ID" "$CONFIG" "$EXE_BYTES" "${ELF_BYTES:-null}" "$MAX_BYTES" "$MARGIN" \
		"$([ "$STATUS" = "PASS" ] && echo true || echo false)" "$LOAD_STATUS" "$LOAD_DETAIL"
fi
exit "$FINAL_RC"
