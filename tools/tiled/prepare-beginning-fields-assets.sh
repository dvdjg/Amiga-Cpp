#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Prepara los assets Tiled de Beginning Fields usados por 206/207/208/209/213.
#
# Desde un `out/` limpio, este script ejecuta los pipelines documentados en los
# README de esas demos. Necesita el TMX fuente (por defecto el del workspace de
# assets) y `png2amiga` para la variante 3bpp.
#
# Uso:
#   tools/tiled/prepare-beginning-fields-assets.sh
#   BEGINNING_FIELDS_TMX=/ruta/Beginning\ Fields.tmx tools/tiled/prepare-beginning-fields-assets.sh
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

TMX="${BEGINNING_FIELDS_TMX:-$ROOT/../../../Assets/2D/The Fan-tasy Tileset (Free) 1.5.9/Tiled/Tilemaps/Beginning Fields.tmx}"
PNG2AMIGA="${PNG2AMIGA:-$ROOT/../png2amiga/build-msvc/png2amiga.exe}"

if [ ! -f "$TMX" ]; then
	echo "ERROR: no existe el TMX: $TMX" >&2
	echo "Define BEGINNING_FIELDS_TMX con la ruta del mapa." >&2
	exit 1
fi

echo "[assets] 206 Beginning Fields EHB"
node tools/tiled/compose-map.mjs "$TMX" \
	--plan tools/tiled/fixtures/beginning-fields.cook-plan.json \
	--out out/assets/tiled/beginning-fields
node tools/tiled/cook-map.mjs "$TMX" \
	--plan tools/tiled/fixtures/beginning-fields.cook-plan.json \
	--out out/assets/tiled/beginning-fields \
	--profiles 8c,16c,32c,ehb --dither checker --select ehb

echo "[assets] 208 objetos/occluders"
node tools/tiled/cook-map.mjs "$TMX" \
	--plan tools/tiled/fixtures/beginning-fields.objects.cook-plan.json \
	--profiles ehb --dither none \
	--out out/assets/tiled/beginning-fields-objects --select ehb

echo "[assets] 207/209 capas vivas"
node tools/tiled/cook-map.mjs "$TMX" \
	--plan tools/tiled/fixtures/beginning-fields.live-flowers.cook-plan.json \
	--profiles ehb --dither none --no-gameplay \
	--out out/assets/tiled/beginning-fields-live-flowers --select ehb

echo "[assets] 213 banco por bandas"
node tools/tiled/page-band-bank.mjs \
	--bundle out/assets/tiled/beginning-fields/selected/map.bundle \
	--raw out/assets/tiled/beginning-fields/profiles/ehb/tilebank.raw.bin \
	--out out/assets/tiled/beginning-fields-band \
	--band-rows 8 --page-tiles 320

echo "[assets] 209 mundo 3bpp"
OUT3="out/assets/tiled/beginning-fields-3bpp"
mkdir -p "$OUT3"
"$PNG2AMIGA" out/assets/tiled/beginning-fields-live-flowers/composed.png \
	-o "$OUT3/map.idx" --mode lores --depth 3 --dither floyd-steinberg \
	--no-scale --chipset ocs --print-palette-json > "$OUT3/palette_raw.txt" 2>/dev/null
awk '/^\{"palette"/{print; exit}' "$OUT3/palette_raw.txt" > "$OUT3/palette_anim.json"
rm -f "$OUT3/palette_raw.txt"
node tools/tiled/make-3bpp-anim-map.mjs \
	--idx "$OUT3/map.idx" --palette "$OUT3/palette_anim.json" \
	--animations out/assets/tiled/beginning-fields-live-flowers/selected/animations.h \
	--out "$OUT3"
node tools/tiled/compose-3bpp-live-sprites.mjs \
	--idx "$OUT3/map.idx" --palette "$OUT3/palette_anim.json" \
	--animations out/assets/tiled/beginning-fields-live-flowers/selected/animations.h \
	--anim-json out/assets/tiled/beginning-fields-live-flowers/selected/animations.json \
	--sheet out/assets/tiled/beginning-fields-live-flowers/selected/anim_sheet.bin \
	--masks out/assets/tiled/beginning-fields-live-flowers/selected/anim_masks.bin \
	--bundle out/assets/tiled/beginning-fields-live-flowers/selected/map.bundle \
	--out "$OUT3"

echo "[assets] listo. Ejecuta build-all o las demos 206/207/208/209/213."
