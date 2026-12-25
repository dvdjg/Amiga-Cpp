#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
SRC="$ROOT/out/assets/tiled/beginning-fields-band/tilebank.xlimited.bin"
DST="$ROOT/out/run/213_tiled_stream_world/A500_release/dh1"
mkdir -p "$DST"
cp "$SRC" "$DST/pages.bin"
cp "$ROOT/assets/amiga/audio/testmod.p61" "$DST/theme.p61"
