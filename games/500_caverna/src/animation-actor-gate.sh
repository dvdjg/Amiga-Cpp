#!/usr/bin/env bash
# Gate específico del actor animado de 500 Caverna: compila la variante que
# congela escena/actores y solo avanza el enemigo 0 (graphics::Animation), captura
# una secuencia y exige varios pares de frames cambiados por su arte.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$ROOT"
EXTRA_DEFINES="-DCAVERNA_ANIMATION_GATE" \
  bash tools/build/build-demo.sh games/500_caverna --release
bash tools/run/run-demo.sh games/500_caverna \
  --config A500_caverna_animation_gate_release \
  --wait-ms 1800 --sequence-frames 8 --sequence-interval-ms 50
node games/500_caverna/src/animation-actor-gate.mjs \
  out/run/500_caverna/A500_caverna_animation_gate_release/sequence
