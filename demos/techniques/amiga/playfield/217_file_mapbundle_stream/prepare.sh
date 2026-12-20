#!/usr/bin/env bash
# Publica en DH1 el MapBundle por bandas horizontales y su banco de paginas para la demo 217.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../../.." && pwd)"
SRC="$ROOT/out/assets/tiled/beginning-fields-band-x"
DST="$ROOT/out/run/217_file_mapbundle_stream/A500_release/dh1"
if [ ! -f "$SRC/map.bundle" ] || [ ! -f "$SRC/tilebank.xlimited.bin" ]; then
	echo "ERROR: faltan $SRC/map.bundle o tilebank.xlimited.bin; genera el banco de bandas (ver README)." >&2
	exit 1
fi
mkdir -p "$DST"
cp "$SRC/map.bundle" "$DST/map.bundle"
cp "$SRC/tilebank.xlimited.bin" "$DST/pages.bin"
