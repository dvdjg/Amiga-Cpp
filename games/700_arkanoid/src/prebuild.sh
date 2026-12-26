#!/usr/bin/env bash
# Hook prebuild de 700_arkanoid (lo invoca tools/build/build-demo.sh, cwd = raíz del repo).
# Regenera los blobs cocinados (out/assets/700_arkanoid/) y el manifiesto (`assets.manifest.hpp`
# + `assets.manifest.cpp` con el gancho de bootstrap). Determinista: un clon limpio compila sin
# pasos manuales. Uso: build-demo.sh lo llama automáticamente.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
node "$ROOT/games/700_arkanoid/assets/gen-music.mjs"
node "$ROOT/games/700_arkanoid/assets/gen-assets.mjs"
node "$ROOT/tools/assets/gen-manifest.mjs" "$ROOT/games/700_arkanoid/src/assets.manifest.json" --boot-cpp
