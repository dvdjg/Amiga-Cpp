#!/usr/bin/env bash
# Captura dirigida de disparos de 701 (fuego mantenido via canal lateral) + analisis
# objetivo de bolts/impactos + VLM local. No usa la secuencia GDB (lenta y con huecos).
# Uso: bash games/701_pong/analyze-shots.sh [--no-run] [--config A500_release] [--frames N]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

CONFIG="A500_release"
FRAMES=16
RUN=1
while [ "$#" -gt 0 ]; do
	case "$1" in
		--no-run) RUN=0; shift ;;
		--config) CONFIG="${2:-A500_release}"; shift 2 ;;
		--frames) FRAMES="${2:-16}"; shift 2 ;;
		*) echo "[701 shots] argumento desconocido: $1" >&2; exit 2 ;;
	esac
done

if [ "$RUN" -eq 1 ]; then
	# Prepara runner.uae/run-report.json frescos con el exe actual (una ejecucion corta).
	bash "$ROOT/tools/run/run-demo.sh" games/701_pong --config "$CONFIG" \
		--wait-ms 1200 --settle-ms 200 --screenshot out/tmp/701_prepare.png >/dev/null
	node "$ROOT/games/701_pong/src/directed_shots.mjs" --config "$CONFIG" --frames "$FRAMES"
fi

SEQ_DIR="out/tmp/vision701_shots/sequence"
node "$ROOT/games/701_pong/src/shots_flow.mjs" "$SEQ_DIR" --json out/tmp/701_shots_analysis.json

VISION_DIR="out/tmp/vision701_shots"
mkdir -p "$VISION_DIR/src"
cp "$ROOT/games/701_pong/vision-dynamics.json" "$VISION_DIR/vision-dynamics.json"
node "$ROOT/tools/analyze/vision-final.mjs" 701_pong "$SEQ_DIR" \
	--demo-dir "$VISION_DIR" --frames 6 >/dev/null
echo "[701 shots] VISION: $VISION_DIR/src/VISION.md"
echo "[701 shots] PASS"
