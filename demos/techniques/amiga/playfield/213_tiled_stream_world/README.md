# Demo 213: Tiled streaming por bandas

Beginning Fields se cuece en 5 páginas de 320 tiles agrupadas por bandas de 8 columnas. El banco de páginas vive en `dh1:pages.bin` y las 5 páginas se precargan en 5 slots de Chip; el scroll horizontal usa `PagedLayerView` para resolver `VisualId -> página -> slot`.

## Preparar y ejecutar

```bash
node tools/tiled/page-band-bank.mjs \
  --bundle out/assets/tiled/beginning-fields/selected/map.bundle \
  --raw out/assets/tiled/beginning-fields/profiles/ehb/tilebank.raw.bin \
  --out out/assets/tiled/beginning-fields-band \
  --band-rows 8 --page-tiles 320

bash demos/techniques/amiga/playfield/213_tiled_stream_world/prepare.sh
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/213_tiled_stream_world --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/213_tiled_stream_world --config A500_release
```

El perfil es A500 con 512 KB Chip + 512 KB Slow; el banco fuente no se carga en Chip. La demo usa la fachada `App` (`run_demo` + `prestart` para la E/S con AmigaDOS vivo + `app.add_level(presenter)`); la medida release actual es **42,39 fps** (coste base del Tiled EHB de 6 planos, pendiente de optimizar) y el título/escenas/música por escena siguen pendientes de §9.
