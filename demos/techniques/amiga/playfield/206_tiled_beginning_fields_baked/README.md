# 206 — Beginning Fields cocido desde Tiled (EHB) con XYLimited

Primera demo del pipeline Tiled: el proyecto `The Fan-tasy Tileset / Beginning Fields.tmx` se compone en host, se cuece a EHB y se reproduce en Amiga con la familia XYLimited. El objetivo es validar **contenido cocinado**, no parsear Tiled en runtime.

## Pipeline

```bash
# 1) Componer el bake (capas, grupos, objetos, sombras, primer frame de animaciones)
node tools/tiled/compose-map.mjs "C:/Users/dvdjg/Documents/programa/Assets/2D/The Fan-tasy Tileset (Free) 1.5.9/Tiled/Tilemaps/Beginning Fields.tmx" \
  --plan tools/tiled/fixtures/beginning-fields.cook-plan.json \
  --out out/assets/tiled/beginning-fields

# 2) Cocinar perfiles y promover EHB
node tools/tiled/cook-map.mjs "C:/Users/dvdjg/Documents/programa/Assets/2D/The Fan-tasy Tileset (Free) 1.5.9/Tiled/Tilemaps/Beginning Fields.tmx" \
  --plan tools/tiled/fixtures/beginning-fields.cook-plan.json \
  --out out/assets/tiled/beginning-fields \
  --profiles 8c,16c,32c,ehb --dither checker --select ehb

# 3) Compilar y ejecutar
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/206_tiled_beginning_fields_baked --debug --clean
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/206_tiled_beginning_fields_baked
```

Para regenerar de una vez los assets de 206/207/208/209/213 desde un `out/` limpio (con el TMX externo disponible), usa `bash tools/tiled/prepare-beginning-fields-assets.sh`.

La propuesta automática queda en `out/assets/tiled/beginning-fields/proposal.md`; `selected/` contiene `map.bundle` (v2 con catálogo), `tiled_map.h`, `tilebank_indexed.h`, `tilebank.xlimited.bin` y `collision.bin`/`collision.h`. La demo abre el bundle con `eng::Level`; cambiar 8c/16c/32c/EHB o imponer una paleta no requiere tocar el juego.

## Perfiles medidos

| Perfil | Planos | Tiles únicos | Banco interleaved | PSNR (checker) | Chip estimado |
|---|---:|---:|---:|---:|---:|
| 8c | 3 | 1173 | 111 KB | 24.03 | 149 KB |
| 16c | 4 | 1191 | 150 KB | 28.72 | 198 KB |
| 32c | 5 | 1241 | 197 KB | 36.49 | 255 KB |
| **ehb** | 6 | 1241 | 236 KB | 37.58 | 304 KB |

EHB se recomienda por la capa de sombras (`Shadows`/`Object Shadows`) y los 121 colores únicos del bake: el sexto plano aporta los half-brights sin gastar una paleta plana de 64 colores. El informe lo decide el usuario/IA con los datos; `--palette` impone la paleta final y `--planes` su profundidad.

## Búsqueda previa

Se reutiliza la familia existente en vez de crear un renderer nuevo: `playfield::XlimitedScene` + `XlimitedSceneConfig` (single EHB, `AxisPolicy::Off` en Y), el formato de banco interleaved de `tools/ehb/emit-xlimited-bank.mjs` y el corte/cuantización de `tools/ehb/slice-tiles.mjs`/`quantize-ehb.mjs`. `scene_cfg.map.cells` usa el mismo contrato `TileMap` que `WorldTileMapView`/`TileLayerMap`; `blocks_prebuilt` evita la conversión indexado→planar en el Amiga.

## Alcance

- **Verificado**: scroll horizontal continuo, 49,97 fps en A500_debug, imagen EHB coherente con el bake de Tiled.
- **Incluido**: `MapBundle` v3 con catálogo estable por hash de contenido, `eng::Level` (apertura, capa base, cámara, stats, pila de capas, objetos, colisión y helpers de presentación) y la colisión por celda. Las 408 formas `EPOL` se abren con dos arenas estáticas del llamador (`512` polígonos, `8192` vértices). El nivel se registra con **`App::add_level(presenter)`**: el `App` conduce la capa y el HUD usa `tick` cada frame/`draw` cada 512; El presentador (`64 392 B`) lo posee el `App` con `app.own<Presenter>()` (RAM CPU si se configura; si no, respaldo estático BSS; no exige el add-on Slow), no en la pila; `VblankWait::Active`. Medida release actual: **49,91 fps PASS** con `Slow=0` (`~144 100` ciclos/frame).
- **No incluido aún**: capas `Overlay`/`Occluder` en runtime, animación de tiles por Blitter y objetos como actores. Esas fases son T5/T6 y se validan en las demos 207/208; el pipeline emite perfiles 8c/16c/32c/EHB.
