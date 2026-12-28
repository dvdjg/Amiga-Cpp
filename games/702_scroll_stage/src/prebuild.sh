#!/usr/bin/env bash
# Hook prebuild de 702_scroll_stage: genera el bitmap de fondo y el manifiesto con bootstrap.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
node "$ROOT/games/702_scroll_stage/assets/gen-assets.mjs"
node "$ROOT/tools/assets/gen-manifest.mjs" "$ROOT/games/702_scroll_stage/src/assets.manifest.json" --boot-cpp
