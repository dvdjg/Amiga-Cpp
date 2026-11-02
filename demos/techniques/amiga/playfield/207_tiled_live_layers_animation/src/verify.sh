#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../../../.." && pwd)"
cd "$ROOT"
exec node demos/techniques/amiga/playfield/207_tiled_live_layers_animation/src/verify.mjs "$@"
