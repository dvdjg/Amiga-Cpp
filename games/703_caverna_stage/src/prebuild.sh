#!/usr/bin/env bash
# Hook prebuild de 703_caverna_stage: registra los tilemaps/paleta de 500 en el manifiesto.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
node "$ROOT/tools/assets/gen-manifest.mjs" "$ROOT/games/703_caverna_stage/src/assets.manifest.json" --boot-cpp
