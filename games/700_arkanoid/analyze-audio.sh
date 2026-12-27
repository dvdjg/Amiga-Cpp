#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Gate de audio real (F7/R2) para 700_arkanoid.
#
# Lanza la demo en WinUAE con `measure-fps.mjs`, captura la salida de audio por
# loopback WASAPI (`tools/audio/capture-winuae-loopback.py`) y contrasta la onda
# con la partitura esperada (`out/assets/700_arkanoid/theme.score.json`) mediante
# `tools/audio/analyze-waveform.py --score`. Exige PASS (>= 80 % de notas
# esperadas) y deja el WAV y el JSON para diagnóstico.
#
# Requisitos host: Python 3 con numpy y soundcard (`pip install soundcard`).
#
# Uso:
#   bash games/700_arkanoid/analyze-audio.sh [--build|--no-build]
#        [--duration-ms N] [--seconds N] [--config CFG]
# Puertos WinUAE: respeta WINUAE_GDB_PORT/WINUAE_SIDE_CHANNEL_PORT (def. 2395/2455).
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

CONFIG="A500_release"
BUILD_MODE="auto"
DURATION_MS="8000"
CAPTURE_SECONDS="30"
OUT_WAV="out/tmp/700_arkanoid/audio-gate.wav"
OUT_JSON="out/tmp/700_arkanoid/audio-gate.json"

usage() {
	sed -n '2,18p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [ "$#" -gt 0 ]; do
	case "$1" in
		--config) CONFIG="${2:-}"; shift 2 ;;
		--duration-ms) DURATION_MS="${2:-}"; shift 2 ;;
		--seconds) CAPTURE_SECONDS="${2:-}"; shift 2 ;;
		--build) BUILD_MODE="force"; shift ;;
		--no-build) BUILD_MODE="never"; shift ;;
		-h|--help) usage; exit 0 ;;
		*) echo "[analyze-audio] argumento desconocido: $1" >&2; exit 2 ;;
	esac
done

if ! command -v python >/dev/null 2>&1; then
	echo "[analyze-audio] python no disponible" >&2; exit 1
fi
if ! python -c "import numpy, soundcard" >/dev/null 2>&1; then
	echo "[analyze-audio] faltan dependencias Python: python -m pip install numpy soundcard" >&2; exit 1
fi

EXE="out/demos/700_arkanoid/${CONFIG}/700_arkanoid.${CONFIG}.exe"
if [ "$BUILD_MODE" = "force" ] || { [ "$BUILD_MODE" = "auto" ] && [ ! -f "$EXE" ]; }; then
	bash tools/build/build-demo.sh games/700_arkanoid --config "$CONFIG"
elif [ ! -f "$EXE" ]; then
	echo "[analyze-audio] falta $EXE (quita --no-build o compila)" >&2; exit 1
fi

node games/700_arkanoid/assets/gen-music.mjs >/dev/null
mkdir -p "$(dirname "$OUT_WAV")"
export WINUAE_GDB_PORT="${WINUAE_GDB_PORT:-2395}"
export WINUAE_SIDE_CHANNEL_PORT="${WINUAE_SIDE_CHANNEL_PORT:-2455}"

echo "[analyze-audio] capturando ${CAPTURE_SECONDS}s con measure-fps (${DURATION_MS} ms)..."
python tools/audio/capture-winuae-loopback.py --out "$OUT_WAV" --seconds "$CAPTURE_SECONDS" -- \
	node tools/debug/measure-fps.mjs 700_arkanoid "$CONFIG" --duration-ms "$DURATION_MS" \
	>"$OUT_WAV.measure.log" 2>&1 || true

if python tools/audio/analyze-waveform.py "$OUT_WAV" \
	--score out/assets/700_arkanoid/theme.score.json --json "$OUT_JSON"; then
	echo "[analyze-audio] PASS: WAV en $OUT_WAV, informe en $OUT_JSON"
else
	echo "[analyze-audio] FAIL: revisar $OUT_JSON y $OUT_WAV" >&2
	exit 1
fi
