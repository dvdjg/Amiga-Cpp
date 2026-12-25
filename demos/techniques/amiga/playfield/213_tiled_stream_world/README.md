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

El perfil es A500 con 512 KB Chip (+ Slow opcional); el banco fuente no se carga en Chip. La demo usa la fachada `App` (`run_demo` + `prestart(app)` para E/S con AmigaDOS vivo + `app.own<Presenter>()` en BSS estático + `app.add_level(*presenter)`); el tema `theme.p61` se carga de `dh1:` y suena en modo `AudioMode::MusicOnly` (sin SfxMixer). Medida release actual: **49,13 fps PASS** con cámara a **1 px/frame** (50 px/s) y audio activo (`detail=0x21300001`). El título/escenas siguen pendientes de §9.
