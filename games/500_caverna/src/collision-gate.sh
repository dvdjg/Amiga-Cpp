#!/usr/bin/env bash
# Gate de colisión/respawn de 500 Caverna.
# Compila el modo determinista (auto-fire + respawn corto) y espera READY.
# El juego sólo marca READY si ha habido impactos, respawns y reutilización
# de actores; si no, el runner falla con estado Failed.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$ROOT"
export EXTRA_DEFINES="-DCAVERNA_COLLISION_GATE=1 -DCAVERNA_STRESS=1"
bash tools/build/build-demo.sh games/500_caverna --release
bash tools/run/run-demo.sh games/500_caverna \
  --config A500_caverna_collision_gate1dcaverna_stress1_release \
  --wait-ms 8000 --expect-detail 0xca000001
