#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# analyze-sequence.sh — Demo 212 (DPF strips background): build + run + verify.
#   bash demos/techniques/amiga/playfield/212_dpf_strips_background/analyze-sequence.sh [--warp] [--config A500_debug]
#
# 1) La secuencia debe estar ANIMADA (analyze_frame_sequence --expect-animated):
#    la ventana de 212 lineas se desplaza sobre el framebuffer de 427.
# 2) La telemetria `detail` lleva el marcador 0x21 y el scroll Y (bits 15..8).
# ---------------------------------------------------------------------------
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../../.." && pwd)"
cd "$ROOT"

CONFIG=A500_debug
WARP=()
while [ "$#" -gt 0 ]; do
  case "$1" in
    --warp) WARP=(--warp) ;;
    --config) CONFIG="$2"; shift ;;
    --release) CONFIG=A500_release ;;
    --pixel-assert|--require-pixel-assert-ok|--vision-review|--require-vision-review-ok) : ;;
    --vision-provider|--vision-send-mode) shift ;;
    *) echo "arg desconocido: $1" >&2; exit 2 ;;
  esac
  shift
done

echo "[212] build (${CONFIG})..."
MODE=debug; [ "$CONFIG" = A500_release ] && MODE=release
bash ./tools/build/build-demo.sh demos/techniques/amiga/playfield/212_dpf_strips_background --"$MODE" --clean >/dev/null

echo "[212] run + secuencia..."
bash ./tools/run/run-demo.sh demos/techniques/amiga/playfield/212_dpf_strips_background --config "$CONFIG" \
  --sequence-frames 6 --sequence-interval-ms 800 --side-channel-timeout-ms 60000 "${WARP[@]}" >/dev/null

echo "[212] verificacion de movimiento (secuencia animada)..."
node ./dist/tools/analyze/analyze_frame_sequence.js \
  "./out/run/212_dpf_strips_background/$CONFIG/sequence" --min-frames 4 --expect-animated

echo "[212] telemetria de scroll (marcador 0x21)..."
node - "$CONFIG" <<'NODE'
const cfg = process.argv[2];
const r = require('./out/run/212_dpf_strips_background/' + cfg + '/run-report.json');
const d = (r.finalSideChannel && r.finalSideChannel.detail) || 0;
const marker = (d >>> 24) & 0xff;
const y = (d >>> 8) & 0xff;
const dir = d & 1;
console.log(`[verify-212] marker=0x${marker.toString(16)} Y=${y} dir=${dir ? 'down' : 'up'}`);
const ok = marker === 0x21 && (y > 0 || dir === 1);
console.log(ok ? '[verify-212] PASS: framebuffer 320x427 con ventana DPF desplazandose'
               : '[verify-212] FAIL: marcador ausente o scroll sin movimiento');
process.exit(ok ? 0 : 1);
NODE
