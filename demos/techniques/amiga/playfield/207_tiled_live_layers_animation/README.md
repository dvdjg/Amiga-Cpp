# 207 - Beginning Fields con capas vivas animadas

> **Estado vigente (2026-12-13):** el asset actual tiene **62 grupos, 220 frames, 172 celdas y 3 capas** (34 `Flowers`, 137 `Water`, 1 fogata fusionada), sin capa `Covers`. La prioridad es `Flowers=0`, `Water=0`, `Object Layer 1=128`; `TileAnimator::priority_order()` atiende primero la fogata/personajes y el fondo se difiere. Con el tope de 8 jobs, `measure-fps` (`A500_release`) da **stop0 45,71 fps** (155.185 ciclos/frame, 1,094 campos, estable) y **stop1 45,61 fps** (155.519, 1,096, estable), frente a 37,93/43,72 antes de prioridad. `verify.sh` completo termina en **PASS** (flores 11/11 visibles, `vision.flowers_change` es aviso). El scroll por defecto se mantiene a **2 px**; `ScrollSubTile4` es capacidad opcional. Las cifras de las secciones siguientes son históricas.

## Prioridad de animación (2026-12-13)

El cook-plan declara `animations.priorities`; `cook-animations.mjs` lo copia al byte reservado del grupo y `TileAnimator` construye `priority_order()` una vez. `XLimitedPlayfield::patch_animations` recorre ese orden, así que la fogata/foreground se actualiza antes que el agua o las flores cuando el presupuesto de blits no cubre todo. La prioridad no altera el orden de capas ni la silueta; solo decide qué animación se atiende y cuál queda diferida. En este mapa el fondo es 0 y la fogata 128; el resultado es 45,7 fps estables en stop0/stop1, sin el coste de reordenar grupos cambiados por frame.

Demo T5: la base se cuece sin las celdas de `Flowers`, `Water` y `Object Layer 1`. La capa viva de cada parada se parchea por Blitter; la fogata se precompone como BOB opaco para animarse también durante el scroll. La cámara recorre todo el mapa con paradas de 3 s. El contrato completo está en [`TILED_COOK_PLAN.md`](../../../../../docs/engine/architecture/TILED_COOK_PLAN.md).

## Controles

- **Ratón:** mueve el cursor hardware (flecha) y, con el botón izquierdo pulsado, arrastra el mapa; al soltar vuelve a flecha. El cursor usa el canal 6 porque el `DDFSTRT=$30` del scroll fino consume el slot DMA del sprite 7 (AHRM 3.ª, «Horizontal Scrolling», p. 82: *this will disable sprite 7*). No es un defecto: el sprite 7 sigue disponible para juegos con `DDFSTRT=$38` o sin scroll horizontal; Intuition usa el sprite 0 para su puntero.
- **Teclado:** flechas o WASD desplazan la cámara 8 px por pulsación; la repetición de AmigaOS permite mantener la tecla. La primera entrada manual detiene el recorrido automático.
- **Paso del tour:** `DEMO_TOUR_STEP` acepta 1..4 (por defecto 2 para conservar la cadencia de 50 Hz); el arrastre manual permite hasta 16 px/eje. Un build con `EXTRA_DEFINES="-DDEMO_TOUR_STEP=4"` valida el límite de 4 px en cualquier dirección, pero el scroll sostenido a 4 px no entra en el presupuesto de 50 Hz de la visita con dos playfields.

## Qué demuestra

- Cook-plan validado: `Ground` es la base cocida; `Flowers`, `Water` y la fogata se emiten como overlays animados. `Road`, `Shadows`, `Object Shadows` y `RockSlopes_Auto` siguen cocidos por encima de las flores; el validador lo declara como aviso, no como error.
- **Celdas vivas y objetos:** las flores/agua no componen píxeles de objetos estáticos. La antigua cobertura precompuesta se descartó: añadía manchas oscuras sobre flores que no forman parte del asset de tiles. El overlay vivo conserva su máscara original y el save-under.
- **Diferencia flores vs. fogata:** las flores son celdas de 16×16 dispersas, con máscara variable y parche por save-under; la fogata es un **grupo fusionado mayor que el tile** (32×32, una celda compuesta, BOB opaco/`MapSprite`) y se detecta por metadatos de geometría (`collect_animated_objects`), no por nombre ni por índice fijo.
- La visita empieza en el cluster visible más denso de la primera capa, pasa por las demás capas vivas, recorre las cuatro esquinas y el centro, y vuelve al inicio. Durante el desplazamiento la fogata se mueve y anima como BOB opaco; en las paradas de 3 s se habilitan las capas vivas visibles. En la parada de fogata manda el **presupuesto de un solo grupo** (BOB), y en las demás el parche reparte las capas vivas con la capa protagonista priorizada.
- `TileLayerStack` compone las celdas vivas y `XLimitedPlayfield::patch_animations` redibuja solo los grupos cuyo frame cambia. La lista de candidatos se recorre en **round-robin entre capas**: antes el agua podía consumir el presupuesto y dejar flores visibles sin actualizar. El overlay se coloca en la **columna de mundo** (`wx`) y la visibilidad se decide con `sx`/`sy`; las celdas vivas conservan su máscara original y entran en la tabla como cualquier overlay.
- `MapCellSaveCacheSet` guarda el fondo real: arena pequeña de 96 × 192 B (18 KB) para tiles y arena grande de 8 × 1,5 KB (12 KB) para sprites fusionados. Captura una vez, restaura antes del frame nuevo y libera la entrada al salir de la ventana. **El agua no la usa**: sus grupos tienen la misma máscara en todos los frames (`kTileAnimationFlagStableMask`), el cookie-cut conserva el fondo por sí solo y se repinta con un solo blit. Flores y fogata, con máscara variable, mantienen save-under.
- **Fusión automática**: el cooker detecta clusters rectangulares de celdas contiguas con la misma cadencia y gids de un solo uso, y los emite como **un grupo de un sprite** (la fogata 2×2 pasa a 32×32). El runtime dibuja un blit enmascarado por segmento y un único save-under. La decisión no conoce la fogata: cualquier mapa que cumpla las reglas entra solo.
- **Visibilidad cacheada**: la posición de una celda viva es fija en el mundo; su visibilidad solo cambia al mover la cámara. `rebuild_anim_visible` construye una tabla `grupo → celdas visibles (celda, target_x, ring_y)` y el parche por frame la reutiliza en vez de recalcular `wx/wy/ring_y` de todas las celdas de cada grupo cambiado.
- `TileAnimationPriority` ordena `Flowers` (fondo), `Water` (decorado) y la fogata (foreground). `kBudgetedAnimations=false` mantiene las tres activas para la validación funcional.

## Memoria del runner

El HUNK de la 207 (assets Chip + código + estado) no cabe en un A500 de 512 KB de Chip: `configure_memory` necesita 128 KB contiguos y el cargador deja ~32 KB. Para ejecutarla:

- **VS Code/F5:** `launch.json` ya fija `"chipmem": "2m"` (2 MB Chip; el HUNK necesita 128 KB contiguos y el cargador fragmenta el mapa de 1 MB).
- **run-demo:** exporta `WINUAE_CHIPMEM=4` (unidades de 512 KB = 2 MB) antes de lanzar:

```bash
WINUAE_CHIPMEM=4 bash tools/run/run-demo.sh \
  demos/techniques/amiga/playfield/207_tiled_live_layers_animation \
  --config A500_demo_tour_stop0_debug
```

Sin ese override el runner falla con `0x20701` (Chip libre insuficiente), no con un fallo de la demo.

## Cursor reutilizable

- **207 usa `MapCursor`** en la build normal (canal 6, flecha/mano y terminador DMA). Las builds `DEMO_TOUR_STOP` lo desactivan para capturar solo la animación de tiles; `SpriteCursor` y `MiniOsCursor` siguen disponibles como variantes reutilizables.
- `eng::ui::SpriteCursor` (`engine/include/eng/ui/sprite_cursor.hpp`): cursor manual sobre el `SpriteManager` de cualquier escena; canal configurable (por defecto 6), bitmap DAT/DATB y posición explícita.
- `eng::ui::MiniOsCursor` (`engine/include/eng/ui/mini_os_cursor.hpp`): modo `MiniOs` (consume `MouseMove`/`MouseButton` de la cola del mini-SO y actualiza la posición) o `Manual` (`set_position` explícito). El mismo cursor sirve para mapas, menús o cualquier juego.
- `eng::ui::HardwareCursor`/`eng::ui::Pointer` siguen siendo la variante de bajo nivel para la estructura DMA del `App`.
- El arrastre usa un ancla: al pulsar se guardan posición del cursor y cámara; cada frame `camera = camera_inicial - (cursor - cursor_inicial)`, con un máximo de **16 px por eje y frame**. Al detectar el botón izquierdo se detiene la visita automática; mientras el mapa se mueve el parche de tiles se suspende para no competir con el scroll. Al soltar, la animación se reanuda. Para saltos de hasta 6 px el objetivo es mantener 50 Hz.

## Verificación

```bash
bash demos/techniques/amiga/playfield/207_tiled_live_layers_animation/src/verify.sh
```

Ejecuta build, app viva, secuencia de frames, paradas fijas en flores, agua y esquina, una sonda de fogata centrada (`DEMO_FIRE_PROBE`), arrastre relativo de ratón (`--mouse-drag-at`) y una segunda lectura semántica con Ollama sobre recortes ampliados de la zona animada. Falla si la app se congela, si los frames no avanzan o si el frame-diff de las animaciones no cambia; la sonda de fogata exige cambios en el recorte de sus llamas (132,72,32,32) para que una regresión de la preparación lazy no pase desapercibida. El script reintenta una vez si el canal lateral no alcanza READY y borra la secuencia anterior antes de capturar, para que un timeout no se confunda con frames viejos. Incluye `tests/host/debug/486_host_hud` como gate de `host_hud.tick` y el runner rechaza lecturas de `g_eng_run_status` con magic/versión válidos pero estado imposible (`0xF000`), re-resolviendo la dirección hasta encontrar el estado real. La última ejecución completa terminó en **PASS**.

## Pipeline

```bash
node tools/tiled/validate-cook-plan.mjs \
  "../../../Assets/2D/The Fan-tasy Tileset (Free) 1.5.9/Tiled/Tilemaps/Beginning Fields.tmx" \
  tools/tiled/fixtures/beginning-fields.live-flowers.cook-plan.json

node tools/tiled/cook-map.mjs \
  "../../../Assets/2D/The Fan-tasy Tileset (Free) 1.5.9/Tiled/Tilemaps/Beginning Fields.tmx" \
  --plan tools/tiled/fixtures/beginning-fields.live-flowers.cook-plan.json \
  --profiles ehb --dither none --no-gameplay \
  --out out/assets/tiled/beginning-fields-live-flowers --select ehb

bash tools/build/build-demo.sh demos/techniques/amiga/playfield/207_tiled_live_layers_animation --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/207_tiled_live_layers_animation --config A500_release --sequence-frames 12 --sequence-interval-ms 250
```

Presets:

- `beginning-fields.live-flowers.cook-plan.json`: flores, agua y fogata vivas; es el que usa esta demo.
- `beginning-fields.live.cook-plan.json`: agua y fogata vivas; flores cocidas.
- `beginning-fields.fire.cook-plan.json`: solo la fogata viva.
- `beginning-fields.baked.cook-plan.json`: todo cocido.

La paleta la genera el cooker a partir de la composición completa del mapa (incluye capas animadas y objetos, no solo el bake) y la cuantiza a 32 bases EHB con `quantize-ehb.mjs`; no se usa una paleta fija del repositorio.

`selected/` contiene `map.bundle`, `tilebank.xlimited.bin` (233 KB), `animations.h`, `anim_sheet.bin` (45,7 KB) y `anim_masks.bin` (5,3 KB): 71 grupos, 220 frames y 217 celdas (61 de `Flowers`, 155 de `Water` y la fogata fusionada). No hay capa `Covers` ni píxeles de objetos inyectados en las flores.

## Cierre de rendimiento 2026-10-31

> Las etiquetas `DEMO_TOUR_STOP` de esta sección son las de esa campaña; el mapeo vigente es 0=flores, 1=agua, 2=fogata.

La política de capas cambió para eliminar el parpadeo y el coste del parche:

- **Scroll:** la fogata es un BOB opaco precompuesto; el scroll mueve sus píxeles con el anillo y solo se reescribe cuando cambia el frame de arte. El scroll puro mide 49,94 fps.
- **Parada:** se habilitan todas las capas vivas visibles; el parche reparte 2 jobs por frame en capas densas y 4 en ligeras. Las builds `DEMO_TOUR_STOP=0` y `=1` fijan la cámara en flores y agua para verificarlas por separado.
- El parche de las capas visibles se ejecuta cada frame (2 jobs en agua, 4 en flores) y el HUD cada 8.

| Caso | fps | Ciclos/frame | Campos/frame |
|---|---:|---:|---:|
| Visita completa (BOB + paradas) | **49,45** | 143.290 | 1,011 |
| Scroll puro (`DEMO_SCROLL_NOW=1`) | **49,94** | 142.058 | 1,001 |
| Base sin capas vivas (`DEMO_NO_LIVE=1`) | 49,87 | 142.243 | 1,003 |

La secuencia de 30 frames no muestra bandas ni parpadeo; la fogata cambia de frame (diff en la zona central). La visita completa se queda a 1,010 campos: le faltan ~1,4k ciclos para el campo exacto, no hay un defecto visual.
- Perfil final: `rebuild_anim_visible` llega a **189k ciclos** una vez al entrar en una parada; la lista de candidatos cuesta 13–17k por pase y el grupo de la fogata (32×32, una celda) solo ~4,4k en `patch_exec`. El pico grande no es el cookie-cut por celda; el A/B de granularidad queda descartado.

## Medidas

Medidas con `measure-fps.mjs` sobre `A500_release`, build del árbol de trabajo sobre el commit `33882349`, 2026-10-29.

- Visita completa: **39,54 fps de media**, mínimo de ventana **35,7**, máximo 46,0, **179.404 ciclos/frame**, **1,265 campos/frame** (8 ventanas). La cadencia es variable por diseño (paradas y desplazamiento); la media no se usa como presupuesto. La visita incluye la **fogata animándose también durante el scroll** (parche de la capa 2 cada 5 frames) y la **guarda beam-safe** de los BOBs; sin ese parche la misma visita medía 47,60 fps (mínimo 44,0). Las flores y el agua se quedan en su último frame durante el desplazamiento; `DEMO_WATER_IN_SCROLL=1` mantiene las tres capas y prioriza el agua.
- Parada de la fogata (`DEMO_TOUR_STOP=0`): **42,46 fps**, 167.052 ciclos/frame, 1,177 campos/frame, ventanas 39,7–44,3; la guarda beam-safe cuesta ~1,6 fps frente a 44,09. La política de degradación por trabajo congela el agua (capa ambiente) mientras la fogata y las flores siguen a 50; con `DEMO_NO_BUDGET` (tope fijo de 8 jobs) la misma parada mide **37,41 fps**. El anillo de `set_tick` subió la parada fija de 35,7 a 37,4.
- Parada de agua (`DEMO_TOUR_STOP=1`): **48,58 fps**, 146.009 ciclos/frame, 1,029 campos/frame.
- Parada de flores (`DEMO_TOUR_STOP=2`): **48,32 fps**, 146.819 ciclos/frame, 1,035 campos/frame.
- El objetivo de 50 Hz queda abierto en la visita completa (ventanas útiles 32,6–44,0; media global 30,11 por el arranque). La fogata centrada alcanza **49,87 fps** con el presupuesto de un solo grupo y stop2 **48,73**; la parada de flores está en 41,66. El HUD muestra `--.-` hasta la primera ventana y después se redibuja también durante el scroll. El pico sigue siendo la llegada con el redraw completo, no el régimen.
- **Fogata durante el scroll**: sus frames se precomponen una vez sobre el fondo estático de la celda (incluida la banca) y se dibujan como BOB opaco solo cuando cambia el frame de arte; el scroll mueve el bloque con el anillo. En las paradas de flores/agua se habilitan sus capas y el parche reparte 2 jobs/frame en agua y 4 en flores; en la parada de fogata manda el BOB de un solo grupo y el parche de tiles se desactiva. La recuperación de flores y agua se valida con `DEMO_TOUR_STOP=0` y `=1` y frame-diff.
- **Interleaved de un solo blit (experimento)**: el banco mixto (agua planar, flores/fogata/coberturas interleaved) dio 43,48 fps en la fogata y 47,60 en la visita, sin mejora frente al planar (44,09/47,60) y con 32,8 KB más de hoja; el interleaved completo (104 KB) no deja contiguos los 104 KB de pool en el A500 de 512K. Queda como opción explícita `animations.interleaved` en el plan de cocina, por defecto apagada.
- **Opacidad por frame y clusters**: el campo `opaque_mask` está implementado (frame opaco = copia sin restore), pero en este arte los frames opacos pertenecen a grupos ya opacos; no hay ganancia medible. Los clusters de restore no aplican: el agua es de silueta fija (sin restore) y las flores vivas no son adyacentes.

## Alcance y deuda

- **Cobertura de objetos**: no se emite para celdas animadas en este mapa. El cooker no emite la capa Covers; el runtime conserva ese camino solo como legacy para assets externos; las celdas animadas se dibujan sin píxeles de objetos estáticos. Las sombras siguen contando para la regla de visibilidad pero no se incorporan a la flor.
- **Silueta fija**: el agua se repinta con 1 blit y sin save-under porque su máscara no cambia entre frames. Es una propiedad del arte, no de la capa; el cooker la deduce comparando las máscaras y la registra en `animations.json`.
- **Save-under y fondo**: el fondo real de cada celda con máscara variable se captura una vez en `MapCellSaveCacheSet`; nunca se reconstruye con `add_draw` ni con el tile del bake. La captura se libera al salir de la ventana (sin restaurar: el scroll repinta la columna).
- **Solape estático**: el bake incluye el primer frame de las capas animadas, de modo que las celdas bajo un objeto quedan con agua/flores + objeto desde el arranque. Las celdas animadas no incorporan el objeto: el overlay usa su frame original y no se reestampa ningún objeto estático.
- **Artefactos oscuros**: el save-under de un solo blit y la cobertura de solo objetos opacos se validan con el pase de artefactos base-vs-vivo (`DEMO_NO_LIVE=1` + `tools/analyze/dark-clusters.mjs`) descrito en `DEMO_VISUAL_DEBUG.md` §6.4.4. Es el gate que cazó la cuña de 196 px junto al tocón que la visión canónica no vio.
- El **fps** de la visita sigue siendo la deuda principal: la primera ventana incluye el arranque y las ventanas útiles quedan en 32,9-43,6; la parada de flores mide 41,62 fps, stop1 43,55, stop2 48,73 y la fogata centrada 49,87. Las flores ya no reciben píxeles de objetos estáticos: la cobertura precompuesta que causaba manchas oscuras fue retirada. El doble buffer de 256 KB sigue como alternativa documentada, no como valor por defecto.
- La **evaluación canónica de visión** (`src/VISION.md`, prompt sin pistas) describe la escena como estática: es un falso negativo sobre detalles de 16 px. La evidencia que prevalece es la secuencia + `frame-diff` + los recortes por entidad; la validación dirigida con Ollama confirma que las flores y el agua cambian, y que el recorte 6× de la fogata muestra llamas distintas. La secuencia amplia de la visita completa detecta coherencia y ausencia de huecos, pero no distingue el detalle de 16 px; se usa para artefactos globales, no para afirmar que una capa concreta se anima.

## Telemetría opcional

La build normal no paga instrumentación. Para diagnosticar operaciones de Blitter y fases:

```bash
EXTRA_DEFINES="-DDEMO_BLIT_STATS=1" bash tools/build/build-demo.sh <demo> --release
EXTRA_DEFINES="-DDEMO_PROF=1" bash tools/build/build-demo.sh <demo> --release
```

`DEMO_BLIT_STATS` añade al HUD `J` (jobs), `B0/B1/B2` (celdas parcheadas por capa) y `S/F` (entradas y fallos del `MapCellSaveCache`); `DEMO_PROF` instrumenta las secciones de update/execute/compose para `tools/debug/profile.mjs`. `DEMO_TOUR_STOP=N` congela la visita en una parada concreta (0=flores, 1=agua, 2=fogata, 3.. esquinas/centro) para capturar su secuencia sin esperar el recorrido. `DEMO_FIRE_PROBE` centra la cámara en el BOB fusionado de la fogata y la deja quieta para verificar su animación lazy; `DEMO_FIRE_EDGE_PROBE` la deja parcialmente recortada por un borde para comprobar que entra sin aparecer de golpe. `DEMO_NO_LIVE=1` deja solo la base cocida (referencia para el pase de artefactos base-vs-vivo), `DEMO_NO_FIRE=1` omite el BOB de la fogata para aislar su coste, `DEMO_FPS_GATE=1` falla si `host_hud.tick` deja el contador a cero y `DEMO_NO_BUDGET=1` usa el tope fijo de 8 jobs sin la degradación por capas (referencia A/B). El código queda fuera cuando no se define, por lo que la build normal no tiene coste adicional.

```bash
bash tools/run/run-demo.sh <demo> --config A500_demo_blit_stats1_release \
  --telemetry-samples 8 --telemetry-interval-ms 100
node tools/debug/blitter-report.mjs <demo> A500_demo_blit_stats1_release
```

El informe muestra jobs, palabras, palabras de Copper y el extra de fillup por frame; el runner ya lo deja también en `run-report.json`.

La telemetría general (`-DENG_METRICS=1`) añade `TilePatchStats`: grupos recorridos, repintados y diferidos, celdas pintadas/descartadas y bloques base restaurados. Es la lectura recomendada antes de ajustar el reparto de trabajos:

```bash
EXTRA_DEFINES="-DENG_METRICS=1" bash tools/build/build-demo.sh <demo> --release
bash tools/run/run-demo.sh <demo> --config A500_eng_metrics1_release \
  --telemetry-samples 8 --telemetry-interval-ms 100
node tools/debug/metrics-report.mjs <demo> A500_eng_metrics1_release
```

La demo abre el `MapBundle` v2 con `eng::Level`, configura su `TileLayerStack` y usa `present_live_layers` para la pasada inicial; el animador y el save-under siguen siendo expl?citos.

## Oclusión conservadora (sin flicker)

El plan `beginning-fields.live-flowers` usa `animations.occlusion: "skip_all"`: las celdas vivas bajo una capa superior (sprite/objeto o tile estático) se cuecen con el primer frame y no se parchean. No se repinta la copa del árbol en cada frame, que era la fuente del flicker y del coste. El asset resultante conserva **64 grupos, 220 frames y 181 celdas** (43 `Flowers`, 137 `Water`, 1 fogata); las celdas descartadas siguen visibles con su frame horneado. `skip` limita la regla a sprites/objetos y `threshold` mantiene el comportamiento anterior para otros mapas.

## Rendimiento: conclusiones cerradas

La ablación de `stop0` está documentada en [`VALIDATION.md`](VALIDATION.md): el HUD de host aporta ~1,2 fps (no es el cuello), `DEMO_NO_PATCH` llega a **49,90 fps** y el coste que rompe 50 Hz es el parche de tiles por celda. `DEMO_PATCH_PERIOD=2` se probó y empeoró, así que no se repite. La siguiente técnica es el batch de save-under/draw por clúster; el tour se mantiene a **2 px** y `ScrollSubTile4` queda como capacidad opcional.
