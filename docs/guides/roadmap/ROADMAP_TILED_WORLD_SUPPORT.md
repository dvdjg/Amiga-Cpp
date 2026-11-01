# Roadmap: soporte de mundos Tiled en el engine

Plan de adopción para convertir proyectos de Tiled (`.tmx`/`.tsx` e imágenes) en mapas cocinados que el engine monta y renderiza en Amiga sin parsear XML en runtime. El **modelo runtime, los contratos internos y la API de intenciones** están en [`TILED_MAP_RUNTIME.md`](../../engine/architecture/TILED_MAP_RUNTIME.md); este documento fija el alcance, el orden de trabajo, los gates y las demos. El subconjunto que entiende el importador actual está en [`TILED.md`](TILED.md).

## 1. Objetivo y límites

- Admitir mapas **ortogonales** finitos e infinitos y, en una fase posterior, **isométricos** de sala y de scroll.
- Soportar plataformas, *shooters* cenitales, CRPG top-down y CRPG/acción isométrica con un modelo de capas que no destruya el presupuesto del A500.
- Cocinar tilesets, imágenes, paletas, animaciones, objetos y colisión en host; el runtime consume un bundle binario versionado y validado.
- Mantener **IDs estables** de tile/capa/objeto: la residencia en Chip (páginas, chunks) no cambia el significado del mapa.
- Ofrecer una **capa de intenciones de alto nivel** (`eng::Level`) como puerta principal para cargar, consultar y gestionar el mapa; los motores concretos quedan detrás.
- Dejar abierta la composición de capas «tal cual» para prototipos y equipos que la pidan, pero el **perfil A500 por defecto** cuece las capas estáticas y solo mantiene vivas las necesarias.
- No implementar Tiled en el Amiga: XML, TSX, PNG, cuantización y compresión de intercambio se resuelven en host.

## 2. Estado de partida

- `tools/tiled/parse-tmx.mjs` (**T1**) es el parser estructural: XML con anidamiento/entidades, TSX externos, atlas/colecciones, capas/grupos/objetos, propiedades, animaciones, CSV/XML/base64 gzip/zlib, chunks negativos, GID con flips y diagnósticos con línea/columna. Emite `eng.tiled-ir` v1 y tiene fixtures/autotest en `tools/tiled/`.
- `tools/ehb/parse-tmx.mjs` es el extractor legacy con expresiones regulares: mapas finitos/infinitos, CSV/XML/base64 gzip/zlib, resolución básica de TSX y limpieza de flips. No lee grupos, propiedades, animaciones, objetos ni colecciones de imágenes; se conserva como compatibilidad hasta T9.
- `tools/ehb/gid-to-bank.mjs` y `tools/ehb/pack-world.mjs` convierten **una capa** y **un tileset/banco** a `WorldMap`; hay round-trip host. El origen lógico se normaliza y no se conserva para objetos/cámara.
- `engine/include/eng/assets/uaf.hpp` (`WorldView`) y `eng/field/world_layer.hpp` (`WorldLayerSource`, `WorldMapChunkLoader`) montan capas `WorldMap` sobre `SparseTileMap`/`StreamingWorldMap`/`TileMapView`.
- `tools/amiga-tiles/amiga-tiles.mjs` cuantiza una imagen (2..255 colores, EHB, dither, dedupe) y genera tilebanks indexados/interleaved. No conoce Tiled ni cocina por capa/tileset.
- `out/assets/beginning-fields/8c` contiene un banco de 8 colores extraído del **PNG de preview** del mapa (1180 tiles únicos), no de los TSX del proyecto. Es una referencia de calidad, no la salida objetivo del pipeline Tiled.
- `XlimitedScene`/`XlimitedPlayfield`/`XlimitedScrollLayer` cubren un mapa por campo, single/DPF, lienzo FG y HUD; no tienen pila de capas de tiles, máscaras de overlay, parcheo de animación ni pase de oclusión tras actores.
- `TileScroll`/`StripScrollLayer` cubren scroll de tiras con un `TilemapView`; `WorldTileMapView` adapta una capa de `scene::World` al contrato `TileMap`.
- No existe todavía `eng::Level` ni un catálogo runtime `VisualId` → página/tile con caché de páginas separada del `ChunkCache` lógico.

### 2.1 Estado contrastado con el código

- **Host**: `parse-tmx.mjs` (T1) está hecho y conserva IR completo; `compose-map.mjs`/`cook-map.mjs` cubren bake, perfiles **8c/16c/32c/EHB**, tilebank, animaciones y objetos parciales. El parser no es el cuello de botella.
- **Runtime de mapa**: `eng::map::MapAssetView`/`LayerView` aceptan `MapBundle` v1/v2; v2 tiene capas con nombre/modo, celdas `VisualId`, catálogo estable por hash de contenido, nombres y un chunk EANM opcional de animaciones. `MapObjectsView` expone arte `Foreground`/`Occluder`; `MapLogicObjectsView` expone spawn/trigger/collider/door/mechanism/decor; `TileAnimator` consume el chunk EANM y `TileLayerStack` las capas vivas. `TilePageCache` ofrece estado/pin/LRU lógico.
- **Presentación**: `XlimitedScene` compone una o dos capas de playfield con `TileLayerStack`, animación y pase `after_actors`; `LevelPresenter` une `Level`+escena+adaptador y `App::add_level` lo arranca y conduce.
- **Perfiles**: `cook-map.mjs` declara **8c/16c/32c/EHB** y la vía genérica `--planes 1..6`; `test-cook` cubre 3bpp/5bpp con y sin `shadow_mode=bitplane`, reserva de índices y golden 8c. 209 sigue usando una tubería ad hoc.
- **Formato**: `MapBundle` v2 incluye capa nombrada, modo, celdas `VisualId` y catálogo estable por hash de contenido; no incluye `MapManifest`/`MapLayers` separadas, catálogo no identidad, `TilePages`, animaciones, objetos tipados ni colisión dentro del bundle. Los chunks objetivo están en `TILED_MAP_RUNTIME.md` §4; T3/T4 siguen parciales.
- **API de juego**: `eng::Level` cubre contenido (v1/v2, cámara, base, `find_layer`, objetos, `TileCollisionView`, stats) y `LevelPresenter` une `Level`+escena+adaptador; 206 usa el presenter y 208 integra colisión/shapes en el movimiento.

### 2.2 Foco de implementación actual

1. **Perfil 8c/3bpp** en el cooker (3 planos, 8 colores, índices reservados, máscaras, alineación y paridad con Tiled).
2. **MapBundle v2**: manifiesto, capas tipadas, catálogo `VisualId`, celdas por capa y metadatos que el runtime pueda validar sin heap.
3. **`eng::Level` mínimo**: abrir/validar bundle, cámara, capa base, consultas y `stats`; migrar 206 como consumidor de referencia.
4. **Integración de presentación**: `TileLayerStack`/`after_actors` en `Level`, objetos tipados y una primera capa de colisión consultable. Páginas/streaming (T8) e isométrico (T7) quedan fuera de este corte.

## 3. Decisiones de arquitectura

Las decisiones canónicas y su justificación están en [`TILED_MAP_RUNTIME.md`](../../engine/architecture/TILED_MAP_RUNTIME.md) §2. Resumen operativo para este roadmap:

- **D1**: Tiled es autoría; el runtime no parsea TMX/TSX/PNG. Un cooker host produce UAF-R + manifiesto + informe.
- **D2**: una sola tubería y una sola fuente de verdad; `png2amiga` solo como referencia de algoritmos host, no como segunda tubería.
- **D3**: IDs estables (`VisualId`/`LayerId`/`ObjectId`); nunca slots de caché en las celdas.
- **D4**: política de capas explícita (`Baked`, `Base`, `Overlay`, `Occluder`, `Parallax`, `CollisionOnly`); estáticas cocidas por defecto.
- **D5**: XYLimited es el presenter ortogonal; el isométrico es un presenter aparte (sala cocida primero).
- **D6**: base opaca + overlays enmascarados + pase de oclusión tras actores; DPF solo para un campo de paralaje cuando encaje.
- **D7**: DMA tipado por banco (`Chip`); sin `Span` agnóstico en la frontera de render.
- **D8**: perfiles de compilación para eliminar cachés/streaming cuando el mapa cabe residente.

## 4. Matriz de soporte (resumen)

La matriz detallada, con semántica y límites, está en [`TILED_MAP_RUNTIME.md`](../../engine/architecture/TILED_MAP_RUNTIME.md) §1 y §11. Resumen:

| Función de Tiled | N0 | N1 | N2 | N3 | N4 | Notas |
|---|---|---|---|---|---|---|
| Ortogonal finito/infinito | Sí | Sí | Sí | — | Sí | Chunks negativos con origen lógico |
| Isométrico de sala | Sí | — | — | Sí | — | N3a; scroll iso en N3b |
| Capas `tile` | Sí | Sí | Sí | Sí | Sí | `Baked`/`Base`/`Overlay`/`Occluder` |
| Capas `group`/`image` | Sí | Sí | Sí | Sí | Sí | Opacidad/tint se hornean o se rechazan |
| Tilesets atlas/colección | Sí | Sí | Sí | Sí | Sí | Imágenes de colección como sprites |
| Animación de tile | Sí | — | Sí | Sí | Sí | Parche por Blitter; frames agrupados |
| Objectgroup / tile objects | Sí | Sí | Sí | Sí | Sí | Tipos + propiedades + colisión |
| Colisión por tile/objeto | Sí | Sí | Sí | Sí | Sí | Bitset/materials + shapes |
| Flips H/V/D | Sí | Sí | Sí | Sí | Sí | Variantes precocinadas; runtime como escape |
| Hex/staggered/zstd | — | — | — | — | — | Rechazo explícito |

## 5. Fases

Cada fase termina con un gate reproducible. Las fases no se solapan en implementación: un cambio de formato o de contrato cierra antes de que la demo dependa de él.

### T0 — Fixtures, IR y contrato de soporte — **HECHO (fixtures/IR; golden render se cierra en T2)**

- Entregado: `tools/tiled/xml.mjs`, `parse-tmx.mjs` con IR v1, fixtures en `tools/tiled/fixtures/` (ortogonal, infinito/negativo, iso, colección), `beginning-fields.cook-plan.json` y autotest `tools/tiled/test-parse-tmx.mjs` (integrado en `tools/run-host-tests.sh`). Golden renders con `tmxrasterizer` quedan como gate de T2 cuando exista cooker.
- Fijar la versión de Tiled objetivo (1.10/1.11), la lista de funciones soportadas y la lista de rechazos con diagnóstico.
- Definir el esquema `eng.tiled-ir` v1, el `cook-plan` y el manifiesto del bundle.
- Crear fixtures deterministas: ortogonal finito, infinito con chunks negativos, isométrico de sala, grupo con opacidad, tile animado, colección de imágenes, flips H/V/D, objectgroup con polígonos, zstd (rechazo).
- Inventariar `Beginning Fields` (capas, tilesets, animaciones, objetos, colisión) y escribir su `cook-plan`.
- Usar `tmxrasterizer` del proyecto Tiled para golden renders completos y por capa.
- **Gate**: los fixtures existen y están catalogados; el esquema IR/cook-plan está fijado; cada rechazo previsto tiene diagnóstico. La validación de parseo se cierra en T1; el golden render con `tmxrasterizer` se cierra en T2 junto al preview del cooker.

### T1 — Parser estructural e IR — **HECHO**

- Entregado: parser XML propio, resolución TSX, atlas/colecciones con IDs locales con huecos, capas/grupos/imágenes/objetos, propiedades tipadas/clase, animaciones, GID con flips, chunks negativos, validación de rangos/conteos y rechazos de zstd/hex/template. Integración local con `Beginning Fields`: 18 tilesets, 7 capas de tiles, 2 objectgroups, 169 objetos, 256 GID únicos, 0 errores/0 warnings.
- Sustituir la extracción por regex por un parser XML estructural (host-only), con entidades, anidamiento y rutas relativas.
- Resolver TSX externos e inline, atlas y colecciones, `firstgid`/`tilecount`/`columns`/`margin`/`spacing`/`tileoffset`/`objectalignment`.
- Leer `layer`, `objectgroup`, `imagelayer` y `group` con visibilidad, opacidad, offsets, paralaje, propiedades y clases; preservar propiedades opacas. Resolver plantillas de objeto (`template`) en host o rechazarlas explícitamente.
- Interpretar GID completo: `id = gid & 0x1FFFFFFF`, flags H/V/D, rechazo de rotaciones hexagonales; conservar `origin` de mapas infinitos.
- Validar conteos, longitudes, índices y rutas; emitir `diagnostics` con severidad y localización.
- **Gate**: IR equivalente a Tiled en los fixtures; ningún atributo soportado se pierde en silencio; los rechazos son accionables.

### T2 - Cooker de tilesets, paleta y páginas - **PARCIAL (bake + 8c)**

- Entregado: `compose-map.mjs` compone capas/grupos/objetos/opacidad en host; `cook-map.mjs` prueba presets 8c/16c/32c/EHB y la vía genérica `--planes 1..6`, escribe `proposal.json`/`proposal.md`, permite `--palette`/`--planes`, usa `--dither checker` (optimal-checker portado de `amiga-tiles`) y promueve `selected/`. `test-cook.mjs` cubre el perfil 8c/3bpp. Medido en Beginning Fields: 8c = 3 planos, 1173 tiles, 111 KB de banco y PSNR 24,03; 16c = 28,72; 32c = 36,49; EHB = 37,58. `slice-tiles.mjs` acepta `--dither checker`; `emit-xlimited-bank.mjs` acepta 1..6 planos. Medido en `Beginning Fields`: 16c 25,17 dB, 32c 28,16 dB, EHB 28,53 dB; banco 153/188/225 KB.
- Entregado: `cook-objects.mjs` cuece objetos `foreground`/`occluder` como planar 6bpp + máscara 1bpp con guarda por fila (`object_sheet.bin`, `object_masks.bin`, `objects.h`), y `map-objects.mjs` resuelve `cook`/`sort_y`/`occluder` por objeto y emite `MapObject` con `foot_y`. La sombra viva usa `shadow_mode: baked|dither|bitplane|ehb`; `bitplane`/`ehb` omiten la capa de sombra del bake para materializarla una vez, y `shadow_color` controla el dither. `ehb` es el camino normal EHB: OR de la máscara en el plano 5 (half-bright), con rutas `paint_ehb_halfbright` y `paint_cpu_ehb_halfbright`; `bitplane` mantiene el keep negro. `paint` por Blitter queda limitado a `src_x` múltiplo de 16 y L1-008 lo verifica contra CPU. `Level::bind_shadow` publica ruta/geometría/bytes en `LevelStats` para el HUD.
- Pendiente para el gate completo: páginas de tiles con catálogo, máscara 1bpp para overlays y agrupación explícita de frames de animación; el bake actual usa una imagen compuesta y un banco único.
- Recolectar solo los tiles referenciados (capas + objetos + frames + flips usados).
- Cuantizar contra una paleta global por campo (16/32/EHB/DPF) y medir la calidad con `compare-palettes.mjs` + visión.
- Generar páginas de tiles con layout DMA, dedupe, máscara 1bpp para overlays y alineación/guarda; agrupar frames de animación.
- Cocinar objetos de colección como sprites/BOBs con tamaño variable, anclaje y máscara.
- Producir el informe de bytes Chip/Fast y el preview de reconstrucción.
- **Gate**: reconstrucción índice a índice al 100 %; preview de contenido equivalente a Tiled con las diferencias de paleta documentadas; informe de página/paleta; sin tiles huérfanos ni duplicados.

### T3 - Cooker de mapa y `MapBundle` - **PARCIAL (bake + v3 gameplay)**

- Entregado: capas estáticas fundidas en una imagen bake 640×640 respetando orden, offsets, opacidad de grupo, tile objects e image layers; salida `composed.png` + `compose.json` + `proposal.*` + `selected/tiled_map.h`/`tilebank_indexed.h`/`tilebank.xlimited.bin` y `MapBundle` v2/v3 con capa nombrada, modo, catálogo estable por hash de contenido `VisualId`→tile, chunk `EGMP` v3 con objetos lógicos, colisión y shapes, y chunk `EOBJ` con metadatos de objetos de arte/animación. Los píxeles de objetos siguen en bancos DMA externos. La demo 206 consume v2 a través de `eng::Level`; 207/208 abren su mapa por `Level`; HOST-507/511 y `test-cook` cubren formato, perfiles, colisión y gameplay.
- Pendiente para el gate completo: catálogo no identidad, `TilePages`/residencia, píxeles de frames/máscaras y de arte de objetos dentro del bundle, y round-trip multicapa. Los metadatos ya viajan en `EOBJ`. El gameplay ya viaja en `EGMP`; el perfil actual sigue siendo un **bake opaco** y las capas vivas/overlay no viajan separadas.
- Clasificar capas (`Baked`/`Base`/`Overlay`/`Occluder`/`Parallax`/`CollisionOnly`) desde propiedades + `cook-plan`.
- Fundir las capas estáticas en el fondo base respetando orden, offsets, opacidad horneada y paleta.
- Emitir `WorldMap` v1 para capas de banco único y `MapLayerCells` (o `WorldMap` v2) para capas con catálogo/páginas, más los chunks nuevos: `MapManifest`, `MapLayers`, `TileCatalog`, `TilePages`, `TileAnimations`, `MapObjects`, `Collision` (nombres; tipos/números se fijan al implementar).
- Asignar `VisualId`, `LayerId`, `ObjectId`, `PageId` estables; conservar origen lógico y wrap; resolver coordenadas negativas con floor division.
- Validar el bundle y el presupuesto; fallar si una capa `Occluder` se intenta hornear o si la paleta no encaja.
- **Gate**: bundle determinista (hash), round-trip de mapa/capas/objetos, presupuesto declarado, preview por capa.

### T4 - Runtime de contenido y catálogo - **PARCIAL (v3 + Level)**

- Implementado: `MapAssetView` v1/v2/v3, catálogo estable por hash de contenido, `LayerView` con `visual_id_at`/resolución, `MapGameplayView` `EGMP` v2 (sombra y `page_tiles`), `MapObjectTableView` `EOBJ`, `ShapeGrid`/`PolygonGrid` y `eng::Level` de contenido (cámara, capas, objetos, colisión, gameplay, páginas, stats, helpers de presentación); demos 206/207/208 migradas.
- Pendiente: catálogo no identidad, `TileResolver`/`LayerCellSource`, páginas Chip/pin y `MapRuntime` completo.
- Adaptar `WorldLayerSource`/`WorldMapChunkLoader` para capas del bundle sin romper `WorldView`.
- Añadir `TilePageCache` residente (sin LRU todavía) con pin por frame y vistas Chip tipadas.
- Exponer consultas de celda/colisión y un `LevelStats` mínimo.
- **Gate**: host tests de validación, catálogo, resolución de página, capas y pin; un mapa residente se monta sin heap ni XML.

### T5 - Presenter XYLimited extendido - **PARCIAL (demos 206/207/208 + Level)**

- Entregado: `206_tiled_beginning_fields_baked` usa la familia XYLimited existente (single EHB, X-only/toroidal) con banco prehecho; 49,87 fps en debug, 142 070 ciclos/frame, flicker OK y visión de secuencia sin artefactos.
- Entregado: `207_tiled_live_layers_animation` (T5a) con `TileAnimator` cocinado (73 grupos, 224 frames, 224 celdas), overlay en la columna de mundo `wx` (no `sx`), `MapCellSaveCacheSet` de save-under por celda (arenas pequeña/grande, captura única, restore antes del frame, release al salir) y parche por capas con tope de 24 jobs; 28,06 fps de media y mínimo 22,19 en release (1,782 campos/frame); la parada de agua con HUD cada 4 frames alcanza 25,50. El cooker fusiona automáticamente la fogata 2×2 en un sprite 32×32 (una regla general de clusters rectangulares con cadencia común y gids únicos por defecto, ampliable con presupuesto de bytes); el 50 Hz sigue pendiente.
- Entregado: 207 conduce scroll, parche y presentación a través de `LevelPresenter` externo + `LevelFramePass`; el `after_actors` queda como pase no-op explícito y la Copperlist solo se recompone si la cámara cambia. La fogata se precompone como BOB opaco (frames sobre el fondo estático, copia solo al cambiar de arte) y agua/flores se recuperan juntas en cada parada con presupuesto 3. `A500_release` mide **49,51 fps**, 143.290 ciclos/frame y 1,011 campos; scroll puro **49,94 fps**.
- Entregado parcial: `TileLayerStack` con modos/prefijos/prioridad, cook-plan validado y demo 207 con base limpia + overlays de `Flowers`/`Water`/fogata. Pendiente: overlays estáticos por encima de capas vivas no-sufijo, cruce por detrás del cartel, `after_actors` completo y el mínimo de fps.
- Entregado: demo `208_tiled_occlusion_objects` (casa cocida + árbol foreground id 43 + farola occluder id 143 + explorador móvil + guardia horneado) sobre `MapObjectsView`. Props estáticos pre-renderizados, actor con save-under, overlays solo cuando quedan delante; bucle por VBlank IRQ. Visión confirma movimiento, oclusión y ausencia de artefactos; **49,87 fps**, 142.243 ciclos/frame, 1,003 campos.
- El ghosting de los frames transparentes queda resuelto en 207 con el save-under por celda; las celdas que entran capturan su fondo real y las que cambian restauran antes de pintar. Las celdas no visibles se liberan y el scroll repinta su columna al volver.
- X+Y simultáneo baja a ~25 fps; el recorrido entregado es Y-only.
- Integración con `ScrollLayer`/`App`: `Level` expone `configure_layers`, `layer_stack`, `present_live_layers` y `after_actors`; 206/207/208 usan `LevelPresenter` con `LevelFramePass` (208 actores + occluders, 207 parche de animación) y `App::add_level` está disponible.
- DPF/paralaje: un segundo campo cuando la paleta y la prioridad lo permitan; sin prometer N campos.
- **Gate**: demos 206/207/208; 50 fps sin tirones en el alcance medido; flicker; visión de secuencia; no regresión de 201–205.
### T6 - Objetos, colisión y gameplay - **HECHO (rectangular; polígonos de TSX en deuda)**

- Entregado: roles por objeto (`cook`, `sort_y`, `occluder`) en el cook-plan, `MapObject` con `foot_y`/`sort_key`, orden estable foreground/occluder, `eng::map::MapObjectsView::upper_bound_foreground` y `MapLogicObjectsView`; el cooker rechaza objetos escalados/rotados/sin `gid`. La demo 208 consume la tabla y valida la oclusión visual a **49,87 fps**.
- Entregado: `cook-collision.mjs` emite `collision.bin`/`collision.h` desde tiles con `objectgroup` de colisión o propiedad `solid`; `Level` liga `MapObjectsView`, `MapLogicObjectsView`, `TileCollisionView` y `CollisionShapeView`; HOST-507/test-cook validan solidez, formato, shapes y conteo de objetos.
- Gate cerrado: 208 comprueba en `init` que la tabla lógica trae un `Collider`, que su shape está ligada y que el rectángulo del actor que cruza el collider no es libre; el movimiento usa `Level::rect_free` con celdas + shapes. La demo mantiene **49,94 fps** con la telemetría de sombra en el HUD.
- Entregado: `MapObjects` tipados (`spawn`, `trigger`, `collider`, `door`, `mechanism`, `decor`) en `MapLogicObjectsView`; `cook-objects` aplica `tileoffset`/`objectalignment` y flips H/V/D al arte de colección, y `map-objects` conserva el ancla y `foot_y`.
- Entregado: colisión por celda + `CollisionShapeView` rectangular, broadphase hash de shapes por bloques de 128 px (16×16; 64 shapes residentes; fallback lineal), polígonos de objeto en `EPOL` v3 y externos con `PolygonGrid`, consulta O(1) de la shape y `Level::rect_free` que muestrea el rect del actor contra celdas y formas; el mapa no posee actores (208 los conduce).
- Deuda explícita: colliders poligonales de TSX; `CollisionShapeView` solo expresa rectángulos. Los polígonos se resolverán en T9 sin cambiar la consulta de gameplay.
- **Gate**: HOST-507 valida anclaje/colisión/shapes; 208 comprueba en `init` el `Collider` y el bloqueo de su rect, y recorre el escenario con `rect_free`.

### T7 — Isométrico - **PARCIAL (utilidades + HOST-510; falta demo 214)**

- Entregado: `engine/include/eng/map/iso.hpp` con `IsoProjection` (forward/inverse, elevación), picking de rombo y `IsoDepthKey` (`u+v`, sublayer, tie-break); HOST-510 lo instancia con `s32` y `float`.
- Pendiente: cocer la sala iso, presentador de actores/occluders y demo 214; el gate no se cierra sin esa demo.
- Cocer salas iso estáticas a bitmaps/bandas con la paleta elegida; actores ordenados por foot point; occluders como BOBs de primer plano.
- Soportar `tileoffset`, `objectalignment` y flips/rotaciones precocinadas; informar del coste de variantes.
- Dejar N3b (scroll iso continuo) como presenter separado con presupuesto medido; no forzarlo en XYLimited.
- **Gate**: golden tests de proyección/picking/orden; demo 214 con sala, actores y oclusión; visión de secuencia.

### T8 — Streaming y mundos grandes

- Entregado: `TilePageSlots` (slots fijos, LRU, pin y generación), `PagedLayerView` (VisualId → página → slot, placeholder sin bloquear) y copia del prefetcher al slot. `TilePageCache` conserva request/pending/ready/pin.
- Entregado: `TilePageFence` para pin por frame, `PagedLevelPresenter` y `page-group-bank.mjs` y `page-band-bank.mjs` para agrupar/duplicar tiles por bandas; HOST-515 cubre fallo de fuente y liberación de slot.
- Entregado: agrupación por bandas (`page-band-bank.mjs`), demo 213 con `FileTilePageSource` y perfil A500 512K+512K. La demo precarga las 5 páginas; pendiente eviction real, fence ligado a `FramePlan` y chunks lógicos.
- `MapChunkCache`/`StreamingWorldMap` para celdas lógicas; prefetch de la ventana visible + guarda + overhang de objetos/arte.
- Carga asíncrona desde `BackgroundQueue`/VFS; publicar completions por mensaje; nunca bloquear el render.
- Invalidación por tile editado, animación, recarga de tileset y cambio de paleta.
- **Gate**: tests de residencia, pin durante Blit, eviction/reload en otro slot, page miss no bloqueante y recuperación de error; demo 213 con mapa grande.

### T9 - Cierre de API y endurecimiento - **PARCIAL (API de contenido)**

- `eng::Level` cubre carga/validación v1/v2/v3, cámara con wrap X/Y independiente, capas por nombre (v2/v3), objetos, colisión, animación, stats y helpers de presentación. `close()` existe.
- Arenas del llamador: polígonos y las cuatro tablas EOBJ. No hay fallback interno: un mapa con EOBJ exige arena propia (`docs/engine/architecture/LEVEL_API_STATUS.md`).
- Pendiente de T9: composición automática de capas vivas generales, render por páginas, presupuesto declarativo, `set_layer_visible/parallax/mode`, `prefetch(camera)` y `spawn_objects`. La tabla de `TILED_MAP_RUNTIME.md` §7.2 distingue implementado de objetivo.
- La API no se congela hasta cerrar 213 y probar un mapa distinto de Beginning Fields; 208 sigue siendo el consumidor de referencia.
- **Gate**: un juego de ejemplo carga un mapa Tiled y usa `Level` sin nombrar tipos internos; demos verificadas; documentación enlazada.

## 6. Fixtures y demos

- **Fixture principal**: `Beginning Fields.tmx` (40×40, 16×16, 7 capas de tiles, 2 objectgroups, 18 tilesets, 169 objetos, animaciones de agua/flores/campfire, polígonos de colisión). El PNG `Beginning Fields.png` es el render plano del mapa y se usa como referencia visual; la fuente de tiles son los TSX y sus imágenes.
- **Puente sintético**: capa `Occluder` sobre base + actor; mide el pase `after_actors` y la restauración al salir.
- **Iso de sala**: mapa pequeño con objetos altos y picking; mide orden y oclusión.
- **Infinito/negativo**: chunks con coordenadas negativas; mide origen lógico y floor division.
- **Flips/colecciones**: tiles H/V/D y tileset de colección; mide catálogo y anclajes.
- **Rechazos**: zstd, hex/staggered, opacidad no horneable, paleta incompatible, GID fuera de rango; cada uno con diagnóstico.

Demos previstas (números a confirmar con `tools/check/next-number.mjs`):

| Demo | Nivel | Gate |
|---|---|---|
| `206_tiled_beginning_fields_baked` | N1 | Cooker + base cocida + cámara X/Y + 50 fps + visión |
| `207_tiled_live_layers_animation` | N2 | Animación por parche (flores/agua/fogata) + fusión automática de objetos + save-under + presupuesto; 28,06 fps media/22,19 mínimo y 25,50 en la parada de agua (50 fps pendiente) |
| `208_tiled_occlusion_objects` | N2 | Occluder tras actores + objetos + colisión + profundidad |
| `209_tiled_beginning_fields_3bpp` | N1/N2 | Demo existente de perfil 3bpp; no es la sala iso. |
| `213_tiled_stream_world` | N4 | Chunks/páginas + prefetch/pin/eviction + mapa grande. |
| `214_tiled_iso_room` | N3a | Proyección/picking/orden iso + sala + actores. |

## 7. Criterios de aceptación global

1. Un proyecto Tiled soportado se convierte en un bundle determinista sin requerir XML/TSX/PNG ni cuantización en el Amiga.
2. El cooker no pierde capas, flips, propiedades soportadas, animaciones, objetos ni coordenadas negativas; lo no soportado falla con diagnóstico.
3. Las capas estáticas se cuecen por defecto; las vivas se limitan a animación/visibilidad/paralaje/oclusión y su coste se mide.
4. Un `Occluder` se dibuja después de los actores y no se hornea; un puente/edificio tapa y destapa al personaje correctamente en secuencia.
5. Los tiles animados se parchean por Blitter con presupuesto; no se recompone la capa completa cada frame.
6. XYLimited ortogonal conserva sus invariantes y demos; el isométrico usa un presenter propio y no rompe el contrato de scroll.
7. Un mundo grande no bloquea el render por un page miss; IDs estables y páginas pinneadas durante DMA.
8. `eng::Level` permite a un juego cargar y gestionar el mapa sin nombrar `WorldView`, `TileCatalog`, `TilePageCache` ni registros.
9. Las demos 206-214 quedan VERIFICADAS con fps/cadencia/flicker y visión de secuencia, o documentan su deuda y alcance no verificado.
10. Los consumidores actuales (`WorldMap` v1, `XlimitedScene`, `TileScroll`, demos 201–205) siguen funcionando sin cambios de contrato.

## 8. Riesgos y decisiones abiertas

- **Calidad de paleta**: 16 colores puede ser insuficiente para los 18 tilesets de `Beginning Fields`; hay que comparar 16/32/EHB/DPF con visión antes de fijar el perfil. La decisión afecta a bytes y a la composición.
- **Opacidad/tint de Tiled**: no hay blending alfa general en el camino caliente; se hornea contra la capa inferior o se rechaza. Falta decidir el comportamiento por defecto para grupos con opacidad.
- **Objetos grandes**: las imágenes de colección (edificios de 175×128) no son tiles; decidir si se hornean, se convierten en BOBs o se comparten como sprites. Afecta a memoria y a profundidad.
- **Máscaras**: la máscara 1bpp de overlay añade memoria y un fetch de Blitter; medir si conviene generarla para todos los tiles o solo para los que se usan en overlays.
- **Oclusión**: el redibujado de occluders tras actores puede ser caro si el actor se mueve mucho; el presupuesto de dirty rects y la política de “solo intersección” deben validarse en la demo 208.
- **Isométrico con scroll**: N3b no está dimensionado; puede requerir un presenter con anillo/proyección y un presupuesto distinto. No prometerlo hasta medirlo.
- **`zstd`**: si un proyecto de Tiled lo usa, hace falta una dependencia host o un rechazo claro; decidir en T0.
- **Licencia del tileset**: `The Fan-tasy Tileset (Free) 1.5.9` se lee de su ruta local; antes de copiar arte al repo hay que revisar la licencia y añadir trazabilidad en `assets/README.md`.
- **Nombre/forma final de `eng::Level`**: la fachada objetivo está definida por intención; los parámetros de plantilla y el alias por defecto se cierran en T9 con un juego real.

## 9. Orden de implementación

T0 fixtures/IR → T1 parser estructural → T2 cooker de tilesets/paleta → T3 cooker de mapa/`MapBundle` → T4 runtime/catálogo → T5 presenter XYLimited extendido (demos 206–208) → T6 objetos/colisión → T7 isométrico (214) → T8 streaming (213) → T9 cierre de API. Cada fase actualiza `TILED_MAP_RUNTIME.md` solo si cambia un contrato; las notas de transición y los descartes van a `docs/debugging/` o a la bitácora, no al documento de referencia.

## 10. Referencias

- [`TILED_MAP_RUNTIME.md`](../../engine/architecture/TILED_MAP_RUNTIME.md) — modelo runtime, formato, contratos y API de intenciones.
- [`TILED.md`](TILED.md) — subconjunto actual del importador y límites.
- [`WORLD_FORMAT.md`](../../engine/architecture/WORLD_FORMAT.md) — `WorldMap` v1 y mapeo al runtime.
- [`CONTENT_AND_TILEMAP.md`](../../engine/architecture/CONTENT_AND_TILEMAP.md) — contenido, tiles y mundo disperso.
- [`PLAYFIELD_SCROLL_ARCHITECTURE.md`](../../engine/architecture/PLAYFIELD_SCROLL_ARCHITECTURE.md) — algoritmo/superficie/composición/máquina.
- [`SCROLL_VARIANTS.md`](../../engine/architecture/SCROLL_VARIANTS.md) — variantes y huecos de scroll.
- [`XYLIMITED_ALGORITMO_GENERICO.md`](../../engine/architecture/XYLIMITED_ALGORITMO_GENERICO.md) — invariantes del corkscrew.
- [`PIXEL_ART_2D_ISOMETRIC.md`](../../engine/architecture/PIXEL_ART_2D_ISOMETRIC.md) — proyección, picking y profundidad iso.
- [`PUBLIC_GAME_API.md`](../../engine/architecture/PUBLIC_GAME_API.md) y [`ROADMAP_GAME_API.md`](ROADMAP_GAME_API.md) — fachada por intenciones.
- [`ROADMAP_UNIFICADO.md`](ROADMAP_UNIFICADO.md) — estado vigente del engine y las demos.
