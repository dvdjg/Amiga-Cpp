#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Hook prebuild de la demo 212 (lo invoca tools/build/build-demo.sh, cwd = raiz).
#
# Convierte el viewer de png2amiga (assets/amiga/fromthe/fromthe.cpp) en los
# binarios y el header que incbina la demo. Solo re-ejecuta si el asset fuente
# es mas nuevo que el resultado.
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../../../.." && pwd)"
SRC="$ROOT/assets/amiga/fromthe/fromthe.cpp"
TOOL="$ROOT/tools/assets/png2amiga-viewer-to-asset.mjs"
OUT="$ROOT/out/assets/fromthe"

if [ -f "$OUT/fromthe_asset.h" ] && [ "$OUT/fromthe_asset.h" -nt "$SRC" ] && \
   [ "$OUT/fromthe_asset.h" -nt "$TOOL" ]; then
	exit 0
fi

node "$TOOL" --input "$SRC" --name fromthe --out "$OUT"
