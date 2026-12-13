#!/usr/bin/env bash
# Gate automático de animación de 500 Caverna: captura una secuencia con CPU viva y
# exige que cada par de frames tenga cambios y que ningún frame quede vacío/congelado.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$ROOT"
bash tools/build/build-demo.sh games/500_caverna --release
bash tools/run/run-demo.sh games/500_caverna --config A500_release \
  --wait-ms 1800 --joy 1:right --sequence-frames 8 --sequence-interval-ms 100
node games/500_caverna/src/animation-gate.mjs \
  out/run/500_caverna/A500_release/sequence
