# Demo 217: Beginning Fields desde fichero con streaming y eviction

Consumidor A500 que carga un `MapBundle` real por bandas horizontales desde `DH1:` con `eng::LevelFile<8192>`, reparte su banco de 5 páginas entre **4 slots Chip + 1 página de staging** y recorre el mapa en horizontal. El hook `prestart()` se ejecuta con AmigaDOS vivo antes de que la escena tome el display: valida `map.bundle` con `LevelFile` y lee `pages.bin` en los slots y el staging. El scroll cruza las 5 bandas de 8 columnas (128 px): al entrar una banda nueva, `TilePageSlots` desaloja la víctima LRU de la caché lógica y del banco DMA, y `PageSwapSource` intercambia en sitio la página entrante (staging) con la víctima (slot) en slices de 4096 B por frame. La ventana de prefetch incluye las bandas visibles y la banda de guarda envolvente, de modo que el anillo nunca pinta una página ausente en el borde.

## Preparar y ejecutar

```bash
# Requiere el bundle por bandas horizontales (ver 213 para el pipeline Tiled base):
node tools/tiled/page-band-bank.mjs \
  --bundle out/assets/tiled/beginning-fields/selected/map.bundle \
  --raw out/assets/tiled/beginning-fields/profiles/ehb/tilebank.raw.bin \
  --out out/assets/tiled/beginning-fields-band-x \
  --band-rows 8 --page-tiles 320 --band-axis x

bash demos/techniques/amiga/playfield/217_file_mapbundle_stream/prepare.sh
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/217_file_mapbundle_stream --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/217_file_mapbundle_stream --config A500_release
```

`prepare.sh` copia `map.bundle` y `tilebank.xlimited.bin` (como `pages.bin`) al `DH1:` de la ejecución. El build es directo como la 213 (`ensure_boot` + `Engine::run_frames`) porque la demo bombea E/S de AmigaDOS en `prestart()` y durante la carga inicial antes del takeover.

## Qué demuestra

- `LevelFile<Capacity>` carga y valida un `MapBundle` v2 desde `DH1:` con `FileBuffer` + `Level::open`; no usa `INCBIN` del bundle.
- `TilePagePrefetcher` y `TilePageSlots` implementan desalojo LRU real: el test 507/515 valida que la víctima pasa a `Missing` en la caché lógica y se recarga desde staging.
- `PageSwapSource` mantiene las 5 páginas en 4 slots + 1 staging con un intercambio en sitio por slices (4096 B/frame), sin reservar los 307.200 B completos en RAM.
- La ventana de bandas pinea visibles + guarda con wrap toroidal; el HUD muestra `miss`, `evict`, `pages` y `KB` recargados.
- `measure-fps` y `VALIDATION.md` documentan la excepción de presupuesto (6 planos + scroll 2 px + streaming: ~33 fps, suelo admitido 25 fps).

## Geometría 320x256 y límites del corkscrew

Esta demo usa **sólo scroll X** (`x_mode = Ring`, `y_mode = Off`), por lo que el campo visible puede ocupar 320x256 sin split vertical. Un campo de scroll **Y o XY corkscrew** (YLimited/XYLimited) de 320x256 no cabe en el comparador vertical de 8 bits del Copper (split en `0x2c+256=300 > 255`; el two-WAIT no es fiable en OCS, ver `AMIGA_8WAY_SCROLLING.md`): el límite canónico es un campo de **208 líneas + 48 de HUD** (split `0x2c+208=252`) o usar `linear_display` (espejo vertical sin split, ~2× blits y más Chip). Un display total de 320x256 con campo de scroll de 208 y HUD de 48 sí es compatible con XYLimited; el campo completo de 256 no.

## Búsqueda previa

Usa `eng::LevelFile`, `eng::playfield::PagedLevelPresenter`, `eng::map::TilePagePrefetcher`, `eng::map::TilePageSlots` y `TilePageSource`; no construye Copper, Blitter ni `FramePlan` a mano. El pipeline de assets vive en `tools/tiled/page-band-bank.mjs`.
