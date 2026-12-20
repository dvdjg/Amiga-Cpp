#!/usr/bin/env bash
# Genera el terreno propio de la demo 216 y lo publica en su DH1 antes de ejecutar.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
OUT="$ROOT/out/assets/playfield-216"
DST="$ROOT/out/run/216_file_tilemap_scroll/A500_release/dh1"
node "$ROOT/tools/assets/gen-216-terrain.mjs"
mkdir -p "$DST"
cp "$OUT/terrain.bank" "$DST/terrain.bank"
cp "$OUT/terrain.ids" "$DST/terrain.ids"
cp "$OUT/terrain.palette" "$DST/terrain.palette"
