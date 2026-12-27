#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Analiza una secuencia de frames (huellas, diff por pares, hoja de contacto).
# Sustituye a analyze-frame-sequence.ps1. Delega en analyze_frame_sequence.js.
# Uso: tools/analyze/analyze-frame-sequence.sh <carpeta> [opciones]
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

# Gate determinista de regiones si la demo/juego declara `vision-regions.json`:
# `out/run/<demo_id>/<config>/sequence` -> se busca en games/ y demos/ el directorio
# `<demo_id>/vision-regions.json`. `VISION_REGIONS_SPEC` lo fuerza o desactiva (vacío).
SEQ_DIR="${1:-}"
# Gate dinamico si la demo/juego declara `vision-dynamics.json`:
# `out/run/<demo_id>/<config>/sequence` -> se busca en games/ y demos/ el directorio
# `<demo_id>/vision-dynamics.json`. `VISION_DYNAMICS_SPEC` lo fuerza o desactiva (vacio).
DYNAMICS_SPEC="${VISION_DYNAMICS_SPEC:-}"
if [ -n "$SEQ_DIR" ] && [ -z "${VISION_DYNAMICS_SPEC+x}" ]; then
	DEMO_ID_DYN="$(basename "$(dirname "$(dirname "$SEQ_DIR")")")"
	DYNAMICS_SPEC="$(find "$ROOT/games" "$ROOT/demos" -type f -path "*/$DEMO_ID_DYN/vision-dynamics.json" 2>/dev/null | head -n 1 || true)"
fi
if [ -n "$DYNAMICS_SPEC" ] && [ -f "$DYNAMICS_SPEC" ] && [ -d "$SEQ_DIR" ]; then
	DYN_ARGS=("$SEQ_DIR" "--spec" "$DYNAMICS_SPEC" "--out-dir" "$SEQ_DIR")
	if [ "${MOTION_OLLAMA:-1}" != "0" ]; then DYN_ARGS+=(--ollama --require-vlm); fi
	if ! node "$ROOT/tools/analyze/motion-audit.mjs" "${DYN_ARGS[@]}"; then
		echo "[analyze-frame-sequence] FALLO: auditoria dinamica (motion-audit)." >&2
		exit 1
	fi
fi
REGIONS_SPEC="${VISION_REGIONS_SPEC:-}"
if [ -n "$SEQ_DIR" ] && [ -z "${VISION_REGIONS_SPEC+x}" ]; then
	DEMO_ID="$(basename "$(dirname "$(dirname "$SEQ_DIR")")")"
	REGIONS_SPEC="$(find "$ROOT/games" "$ROOT/demos" -type f -path "*/$DEMO_ID/vision-regions.json" 2>/dev/null | head -n 1 || true)"
fi
if [ -n "$REGIONS_SPEC" ] && [ -f "$REGIONS_SPEC" ] && [ -d "$SEQ_DIR" ]; then
	node "$ROOT/tools/analyze/scene-regions.mjs" "$SEQ_DIR" --spec "$REGIONS_SPEC"
fi

exec node "$ROOT/dist/tools/analyze/analyze_frame_sequence.js" "$@"
