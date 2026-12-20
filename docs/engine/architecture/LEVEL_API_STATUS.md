# Estado real de la API `eng::Level`

Contrato congelado v1: [LEVEL_API_CONTRACT.md](LEVEL_API_CONTRACT.md).

Este documento separa lo **implementado y probado** de lo que sigue siendo **objetivo** en [`TILED_MAP_RUNTIME.md`](TILED_MAP_RUNTIME.md). Si una firma no aparece aquí como implementada, no debe usarse en un juego todavía.

## Implementado

- `Level::open(bytes, options)` valida `MapBundle` v1/v2/v3, cámara, capa base, `EGMP`, `EOBJ`, `EPOL` y `EANM`.
- `Level::close()` devuelve el nivel a vacío.
- `Level::camera()`, `base()`, `layer(i)`, `find_layer(name)` (v2 y v3), `asset()`, `gameplay()`, `stats()`.
- `Level::objects()`, `logic_objects()`, `animation()`, `assets()`, `pages()`, `pin_page()`/`unpin_page()`.
- `Level::open` decodifica automáticamente los objetos lógicos del chunk `EGMP` a una tabla fija de hasta `kLevelMaxLogicObjects` (128); `logic_objects()` queda lista sin `bind_logic_objects`, que sigue disponible para sustituirla por una tabla externa. Si el chunk supera la capacidad, `open` devuelve `LevelError::LogicObjectCapacity` (HOST-507).
- `Level::tile_at`, `visual_id_at`, `material_at`, `solid_at`, `cell_solid_at`, `solid_at_world`, `rect_free`, `sweep_free`, `move_rect`, `collision()`, `bind_collision`, `bind_shapes`, `bind_polygons`.
- `Level::configure_animator`, `bind_animator`, `present_live_layers`, `after_actors`, `configure_layers`.
- `Level::configure_layers_from_animator(animator, cover_layer, occluder_mask)` crea los bindings vivos del `TileAnimator` sin que el juego los monte a mano: `AnimatedOverlay` con prioridad fondo/decor/foreground y `Occluder` para las capas marcadas en `occluder_mask` (se dibujan en `after_actors`); con máscara 0 quedan todas como overlay. `cook-map.mjs` emite `layer_bindings.h` con `kTiledLayerOccluderMask`/`kTiledLayerCoverLayer` y `kTiledParallaxPlane`/`kTiledParallaxDiv` desde `render.parallax` tipado (`{plane, div|factor}`, `tools/tiled/layer-bindings.mjs`, `test-cook-plan.mjs`); las demos 207 y 214 lo consumen y HOST-507 valida overlay y occluders. La composición general de capas, el parallax multi-capa fuera del plano soft-DPF y las propiedades tipadas por objeto siguen pendientes.
- `Level::build_object_sprites` para el catálogo de imágenes y `build_object_sprite` para un objeto concreto.
- `LevelPresenter`: `open`, `configure_animator`, `set_frame_pass`, `bind_shadow`, `bind_page_prefetcher`, `App::add_level`.
- `TilePageChunkPolicy` y `TilePagePrefetcher`: política de chunks/lookahead y copia RAM→Chip; `FileTilePageSource` para lectura asíncrona desde fichero.
- `TilePageSlots`, `PagedLayerView`, `TilePageFence` y `PagedLevelPresenter`: slots fijos con LRU/pin, copia del prefetcher al slot, placeholder de página ausente y presenter mínimo que usa `PagedLayerView`. La demo 213 usa un banco agrupado por bandas y una fuente de páginas desde fichero; precarga las 5 páginas y no ejercita eviction.

## Capacidades y arenas

| Recurso | Fallback interno | Arena del llamador |
|---|---:|---|
| Objetos `EOBJ` | ninguno | `LevelOpenOptions::object_storage` |
| Imágenes de objeto | ninguno | `object_image_storage` |
| Animaciones de objeto | ninguno | `object_animation_storage` |
| Pares interleaved | ninguno | `object_pair_storage` |
| Polígonos `EPOL` | ninguno | `polygon_storage` + `polygon_vertices` |

Un bundle con `EOBJ` exige las cuatro arenas de objetos. El límite lo fija el llamador; `open()` devuelve `ObjectCapacity` si faltan o si el bundle excede sus spans. Un bundle con `EPOL` **exige** arena de polígonos; si no, devuelve `PolygonCapacity`.

`build_object_sprites()` produce un sprite por **imagen**, usando la animación del primer objeto que referencia esa imagen. Para animaciones distintas por objeto usar `build_object_sprite(object_index, out)`; el render debe indexar por objeto y no por imagen.

## Límites gráficos conocidos

- El pipeline normal cuece un **fondo opaco**; las capas vivas generales (`Overlay`/`Occluder`/`Parallax`) solo están integradas en el caso de 207 (`TileLayerStack` + `TileAnimator`), no como composición automática de cualquier mapa.
- Las páginas de tiles tienen metadatos, pin, prefetch, fuente de fichero, slots físicos, fence, vista con placeholder y un presenter paginado (`PagedLevelPresenter`), y la demo 213 valida la carga/precarga de páginas en A500 (512K Chip + 512K Slow); la eviction real sigue pendiente. `LevelPresenter` sigue usando la capa base con banco residente.
- `rect_free()` y `sweep_free()` muestrean puntos; `move_rect()` desliza por ejes sin resolver penetración. Para un platformer exigente hace falta una resolución de contacto más fina.
- No hay runtime jugable para iso/hex, parallax general, opacidad/tint dinámico, escalado/rotación de objetos ni paletas por capa sin Copper/DPF declarado.
- Tiles animados: 16×16 o 32×32. Objetos: arte 1:1 sin escalar/rotar.
- Rendimiento medido: 208 ~49,87 fps; 207 visita ~49,5 fps y el 50 Hz sigue abierto en la peor ventana; X+Y simultáneo ronda 25 fps.
- `Level` no implementa `set_layer_visible`, `set_layer_parallax`, `set_layer_mode`, `set_budget`, `prefetch(camera)` ni `spawn_objects`. Son objetivos de T9, no API actual.

## Contrato de coordenadas

- `solid_at(cx, cy)` y `cell_solid_at(cx, cy)` reciben **celda**.
- `solid_at_world(wx, wy)` recibe **píxel de mundo**.
- `rect_free(x, y, w, h, step)` recibe **píxel de mundo**.
- `rect_free` no bloquea E/S ni busca páginas; solo consulta colisión ya ligada.

## Documentos relacionados

- [`TILED_MAP_RUNTIME.md`](TILED_MAP_RUNTIME.md): modelo y objetivos.
- [`TILED.md`](../../guides/roadmap/TILED.md): subconjunto del importador.
- [`ROADMAP_TILED_WORLD_SUPPORT.md`](../../guides/roadmap/ROADMAP_TILED_WORLD_SUPPORT.md): fases y deuda.

