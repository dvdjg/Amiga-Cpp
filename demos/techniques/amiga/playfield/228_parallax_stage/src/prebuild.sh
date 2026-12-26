#!/usr/bin/env bash
# Prebuild de la demo 228: genera el arte propio (tiles, mapas y paleta) en
# out/assets/228_parallax_stage/art.h antes de compilar.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../../../.." && pwd)"
cd "$ROOT"
node demos/techniques/amiga/playfield/228_parallax_stage/assets/gen-art.mjs
