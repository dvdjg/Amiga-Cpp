#!/usr/bin/env bash
# Hook prebuild de 701_pong: genera bitmaps/sprites procedurales y el manifiesto con bootstrap.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
node "$ROOT/games/701_pong/assets/gen-assets.mjs"
node "$ROOT/tools/assets/gen-manifest.mjs" "$ROOT/games/701_pong/src/assets.manifest.json" --boot-cpp
