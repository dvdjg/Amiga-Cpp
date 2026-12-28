# VALIDATION - 500 Caverna

## Medición

```text
500_caverna/A500_release (estático)              | emulado=49,82 fps | 142384 ciclos/frame | 1,004 campos/frame | stable=true
500_caverna/A500_release (joystick der., 2 px/f) | emulado=49,87 fps | 142242 ciclos/frame | 1,003 campos/frame | stable=true
500_caverna/A500_release (fuego mantenido)        | emulado=49,67 fps | 142805 ciclos/frame | 1,007 campos/frame | stable=true
```

La tercera fila mide el ciclo de vida **dinámico** sobre la fachada `scene::DpfWorld`: `--joy 1:fire` durante 12 s mantiene proyectiles activos (`add_actor`/`remove_actor` con emisión completa automática, `move_actor` por refresh y baja por vida/salida). El director pasa de nueve actores persistentes a nueve + hasta seis proyectiles; el compositor reemite al cambiar la estructura. La ventana es `measure-fps --duration-ms 12000 --joy 1:fire`. Las filas estática y de joystick son la medición previa del mismo motor antes de la fachada y no se han repetido con el código final.

Ventana de 20 s; `measure-fps`. La fila en movimiento se midió con **entrada real sostenida** (`measure-fps --joy 1:right`, misma ruta de eventos que `run-demo --joy`), no con auto-scroll: 49,87 fps con el jugador avanzando 2 px/frame y la cámara siguiendo. La tabla de parcheo por placement permite que un canal reutilizado por multiplexado vertical (nueve actores) siga parcheando POS/CTL en vez de reemitir la copperlist completa.

El mapa es `FixedTileLayerMap<256>` y la cámara se conduce por la fachada. El display es **DPF 3+3** de 320×208; la fachada `DpfWorld` posee el fondo con scroll, la capa FG y el director de actores (jugador + ocho enemigos). El anillo usa `display_height=240` (`viewport_h + 2·tile`) para el staging del walk horizontal.

## A/B de animación por actor (2026-12-13)

La ruta genérica `Animation` + `DpfWorld::advance_animations` se probó con los 9 actores. El primer intento, avanzando cada frame, midió 44,32 fps; al parchear también `SPRxPTH/L` en `SpritePatchTable` y avanzar cada 8 frames con `ticks=8`, subió a **49,56 fps estables**. Sigue por debajo del arte precalculado de Caverna (**49,80–50,04 fps**), por lo que **no se convierte Caverna** a la ruta genérica según el criterio acordado. `ActorAnimationBudget` define `update_every_frames`, `ticks_per_update`, `max_sprite_data_updates` y `max_bob_jobs`; HOST-522 valida la cadencia y el HOST-497 el parche de punteros DATA. El gate src/animation-gate.sh captura 8 frames y falla si algún frame está vacío o congelado; última ejecución **PASS**.
## Suavidad de animación (2026-12-13)

Secuencia de 8 frames cada 100 ms con `--joy 1:right` sobre `A500_release`: cada transición cambia entre **2.531 y 3.825 píxeles**, con cajas que cubren jugador/enemigos/fondo y sin frames vacíos. La respuesta formal de `vision-final.mjs` (4 frames, `qwen3-vl`) describe movimientos de enemigos, contornos limpios y **sin artefactos, parpadeos, recortes ni superposiciones**. La medición de régimen es **50,04 fps / 141.759 ciclos/frame / stable=true**. El arte de actores cambia cada 8 ticks y el bob cada frame; la pasada de sprites se ejecuta antes del scroll en el `App`.
## Actualización A500 (2026-12-13)

```text
500_caverna/A500_release (manifiesto + X/Y) | emulado=50,04 fps | 141759 ciclos/frame | 1,002 campos/frame | stable=true
500_caverna/A500_caverna_stress1_release      | emulado=28,92 fps | 245282 ciclos/frame | 1,729 campos/frame | stable=false
```

El tilemap se registra desde `assets.manifest.json` (`kind:"tilemap"`) y se consume con `app.load<TilemapView>`; `xlimited_build_blocks_bitmap_from_planar` alimenta el banco X-Limited. La captura normal muestra cueva, terreno y cámara X/Y. El gate `src/collision-gate.sh` (`CAVERNA_COLLISION_GATE=1` + stress) alcanza READY solo con ≥2 impactos, ≥1 respawn, ≥1 reutilización de actores y ≥2 chispas, y valida el detalle `0xca000001` con `--expect-detail`; la última ejecución terminó **PASS**. El stress es una prueba de ciclo de vida, no una medida de 50 Hz.
## Alcance verificado

- build y ejecución en WinUAE/A500;
- mapa fijo, scroll horizontal, jugador visible y cámara que sigue al jugador;
- colisión de la caja 16×16 del jugador contra los tiles sólidos del mapa (suelo, colinas y pilares);
- gravedad y aterrizaje; el salto por joystick/ratón existe en el código, pero su confirmación visual automática sigue pendiente (ver abajo);
- nueve actores (jugador + ocho enemigos) con arte legible, tipos y poses diferenciadas, patrulla cada frame y animación de arte cada 8 frames; el director reparte canales y culled los actores fuera del clip;
- **proyectiles dinámicos**: el fuego da de alta hasta seis balas de 16×16 con arte propio (slot 9), las mueve en mundo a 4 px/frame y las retira por vida/salida con `DpfWorld::remove_actor` (emisión automática); la secuencia canónica los muestra y la medición con fuego mantenido queda en 49,67 fps;
- `scene::DpfWorld` registra la capa de scroll y la pasada de actores en el `App`; conduce el director antes del scroll; `refresh_positions` actualiza X/Y, alto y DATA animada y el compositor parchea POS/CTL **por placement** (también los rearmes de un canal reutilizado); `SpriteBank` ya no se usa en Caverna;
- fix de scroll: el walk horizontal lee hasta la fila de staging 17. Con filas 14..19 de PF2 vacías (`caverna_art.cpp`) y anillo de 240 px, no aparece el bloque de terreno que se veía en la parte alta al desplazar la cámara; verificado con captura paso a paso antes/después;
- HUD de host con `CAVERNA DEMO 500`, versión, frame y fps;
- sin audio ni pitidos;
- ratón y joystick procesados como mensajes del mini-OS (`MouseMove`/`MouseButton`/`Joystick`), no por sondeo directo de `JOY0DAT`.

## Visión y movimiento

`src/VISION.md` es la evaluación canónica (5 frames de la secuencia con fuego, `vision-final.mjs`). El modelo describe la cueva, el terreno, el jugador y los enemigos, observa cambios de posición, incluye los proyectiles (los describe como objetos blancos que aparecen y desaparecen) y no reporta halos, recortes ni bandas rectangulares. El band-diff de `check-elements` entre el primer y el último frame cambia en el HUD (y=0..15) y en las bandas de los enemigos (y=96..127 y 160..191); las bandas de fondo y terreno quedan estáticas, lo que descarta el bloque de staging.

## Pendiente / NO VERIFICADO

- plataformas de tilemap más ricas y colisión del jugador contra todas las caras de un tile (hoy es caja contra celdas sólidas);
- reacción completa con enemigos (hoy se invierte la patrulla y se revierte el movimiento horizontal);
- **colisión de proyectiles con enemigos** (hoy los proyectiles se dibujan y caducan, pero no aplican daño);
- latencia input→visible automatizada y confirmación automática del salto: `vision-jump.mjs` responde `SALTO: NO` en las secuencias probadas;
- manifiesto de assets y presupuesto completo de la slice;
- audio: **diferido por decisión del usuario**, sin tono provisional.

## Física de jugador con piezas reutilizables (2026-12-16)

El jugador de Caverna compone `eng::scene::KinematicBody`/`move_kinematic`/`probe_contact` (colisión por ejes y contactos), `eng::util::ActionBuffer` (buffer de salto) y `eng::util::FrameTimer` (coyote), con gravedad/salto/límites como política del juego. `box_hits_solid` queda como consulta de tiles. Regresión: `collision-gate.sh` PASS, `animation-gate.sh` PASS, `animation-actor-gate.sh` PASS; medición final **49,92 fps** (142102 ciclos/frame, 1,002 campos/frame, `stable=true`).
## Consumidor `graphics::Animation` en la slice (2026-12-14)

El enemigo 0 usa un **visual de dos frames** y `graphics::Animation`; los otros siete enemigos conservan el arte manual. `DpfWorld::advance_animations` avanza su estado cuando vence `ActorAnimationBudget` (8 frames, 1 tick) y `set_animation_budget` propaga `max_sprite_data_updates=8` y `max_bob_jobs=8` al `SpriteBudget`. El motor aplica el tope de DATA en `SpriteScene::refresh_simple_positions`, no solo el juego: HOST-485 fuerza `max_sprite_data_updates=0` y comprueba que conserva el puntero anterior y que al retirar el tope vuelve al frame nuevo.

Medición con la ruta de animación activa: **49,92 fps** (142102 ciclos/frame, 1,002 campos/frame, `stable=true`), dentro del ruido del arte precocinado anterior. No se repite el A/B completo porque no hay una mejora que supere el umbral de **50,04 fps**; la conversión global de los nueve actores sigue descartada.

El reporte de sprites expone `data_updates` y `data_deferred`, y la pasada activa `SpriteWarning::DataBudget` cuando el tope deja DATA pendiente; el HUD de Caverna muestra `D<diferidas>`. La ruta de offset de sheets de dos frames evita el producto de 32 bits en `actor_frame_word_offset`; las mediciones de esta ruta quedan en **49,87–49,92 fps**, sin superar 50,04 fps.

Gate específico `src/animation-actor-gate.sh`: compila `CAVERNA_ANIMATION_GATE`, congela escena/actores y deja avanzar solo el actor con `Animation`; la secuencia de 8 frames exige al menos dos pares con cambio real (el actor mueve 144 px de arte) y ningún frame vacío. Última ejecución: **PASS**. `animation-gate.sh` normal sigue validando la secuencia completa con cámara y enemigos.
## Pruebas de entrada

Salto con joystick del puerto 2 (mantener arriba o fuego):

```bash
bash tools/run/run-demo.sh games/500_caverna --config A500_release --wait-ms 800 --joy 1:up --joy-through-sequence --sequence-frames 6 --sequence-interval-ms 40
```

Salto con ratón (botón izquierdo) y desplazamiento horizontal:

```bash
bash tools/run/run-demo.sh games/500_caverna --config A500_release --wait-ms 800 --mouse-from 120,100 --mouse-to 220,100 --sequence-frames 3 --sequence-interval-ms 200
```

La comprobación semántica específica de salto se ejecuta con:

```bash
node tools/analyze/vision-jump.mjs out/run/500_caverna/A500_release/sequence --require
```

La sonda actual responde `SALTO: NO`: detecta desplazamiento horizontal, pero el VLM no confirma la subida/bajada vertical. Se deja como NO VERIFICADO hasta ajustar la inyección del salto o la captura temporal.

## Audio de juego por nombre + assets tipados (J1/J2, 2026-12-23)

- **Manifiesto** (`src/assets.manifest.json`, 7 assets): 2 tilemaps (`cave`, `terrain`), paleta (`pal`), música P61 (`theme` → `assets/amiga/audio/testmod.p61`) y 3 SFX (`jump.raw` 1200 B, `shot.raw` 800 B, `hit.raw` 1000 B; generados por `tools/assets/gen-sfx-samples.mjs`, PCM8 con signo, múltiplo de 4, pico ≤ 26/26/30 con `voices=2`). `gen-manifest --check` y `asset-manifests.mjs` OK.
- **Fachada**: `app.audio_init()` tras `world.begin`; `app.define_sfx("jump"/"shot"/"hit", {priority, max_instances, cooldown_frames, duck_music})`; `app.play_music("theme")`; `app.play_sfx(nombre)` en salto, disparo e impacto. El `App` poda voces/ducking por frame (`GameAudio::update`) y avanza P61 en VBlank; el juego no ve `SfxMixer`/`SfxDef`/canales. `-DCAVERNA_NO_AUDIO=1` deja el audio fuera.
- **Gate de audio** (`src/audio-gate.sh`, `-DCAVERNA_AUDIO_GATE=1 -DCAVERNA_STRESS=1`): PASS — READY con detalle `0xca000002` (música sonando + `mixer counter > 0` + ≥2 SFX aceptados por `app.play_sfx`). **Gate de colisión** (`src/collision-gate.sh`): PASS. **Estrés host J0**: HOST-537 OK; **assets tipados J1**: HOST-538 OK; HOST-494 ampliado con `FrameBudgetReport::within_budget`/`over_budget_flags`.
- **Medidas** (`measure-fps`, ventana de 20 s, A500_release, WinUAE, audio activo por defecto): **49,65 fps / 143 810 ciclos/frame / 1,014 campos/frame** (medianas por ventana 48,0–49,9, PASS). La causa de los 44,37 fps previos era el `HostHud::draw` cada 8 frames (latencia de host que pierde un VBlank) sumado a la IRQ del mixer: el HUD de host ahora hace `tick` cada frame y `draw` cada 128 frames, y el presupuesto se muestrea cada 8 (`DT-052` resuelta). Sin el dibujo del HUD y con audio, la medida de diagnóstico era 49,92 fps; en un worktree limpio a HEAD, 49,22 fps.
- **VISIÓN**: captura final 2026-12-23 tras el arreglo de DT-052 (audio activo, HUD sin `M`): la escena y el HUD de host coinciden con `src/VISION.md` (el HUD de host muestra `J/H/R/U/HW/BOB/D/A/B`; en la captura con pausas de screenshot su ventana de fps marca `44.5FPS`, mientras `measure-fps` en régimen estable da **49,52–49,65 fps**).
- **Pendiente**: verificación audible/coste real en hardware A500 (CIA) y plataformas ricas/dead-zone/reacción de enemigos (V1–V3).

## Cámara con zonas muertas y coste de inversión de scroll (2026-12-23)

- **Síntoma**: al mover el ratón los fps caían de forma visible. El jugador cambiaba de dirección con el temblor del ratón y la cámara invertía el scroll ring XLimited en cada frame; la inversión bidireccional añade blits de costura por campo y desborda el presupuesto de un campo PAL.
- **A/B aislado**: con mensajes `MouseMove` sintéticos inyectados por el propio juego (`dx` alternando `+2/-2` cada frame), el código previo daba **40,02 fps** (179 998 ciclos/frame, 1,269 campos, mediana de 8 ventanas); con las zonas muertas en `follow_camera()` el mismo patrón da **49,52 fps PASS** (143 813 ciclos/frame, 1,014 campos).
- **Entrada real de ratón** (WinUAE `win32.absolute_mouse=yes`, movimiento alternante del puntero sobre la ventana; llegada al invitado confirmada con marcador `0xBEEF` en `MouseMove`): antes, ventanas iniciales de **45,1/45,8/47,0 fps** al mover; tras el arreglo, medida final **49,52 fps PASS** con ventanas 49,1–49,6 y **49,13 fps PASS** en reposo. El movimiento horizontal sostenido sintético (`dx=+2` cada frame) sigue midiendo **49,52 fps PASS**.
- **Política**: la cámara solo sigue cuando el jugador sale de una ventana segura (`±32 px` en X; `48 px` arriba/abajo en Y); el relieve y los saltos normales ya no mueven el scroll vertical.
- **Sonda mínima del motor** (cámara forzada por `set_camera`, sin lógica de jugador): oscilar ±2 px dentro de un tile mide **49,52 fps PASS**; oscilar cruzando una frontera de tile añade un bloque de relleno por campo y, junto con el refresco de actores, desborda el campo (~44 fps). El coste de inversión del motor XLimited **no es la causa principal** del síntoma del ratón; la corrección efectiva es la zona muerta de cámara. El caso de frontera + actores queda como deuda de optimización del motor (`ROADMAP_GAME_API.md` §7).
- **Gate de regiones (R2, 2026-12-26):** `games/500_caverna/vision-regions.json` declara `content` (x=76, y=30, escala 2, 320×208) y la regla `banda_inferior_negra` (rect `[0,208,320,48]` solo `#000000`). `tools/analyze/analyze-frame-sequence.sh` lo autodetecta por `demo_id` y lo ejecuta antes del análisis de secuencia; comprobado sobre la secuencia de 6 frames de `out/run/500_caverna/A500_release/sequence` (`PASS: 1 regla(s) en 6 frame(s)`, `bad=0`). No sustituye a la visión ni al `audio-gate`/`collision-gate`.
- **Validación dinámica (2026-12-27):** `vision-dynamics.json` con `allow_no_tracks: true`, diff global y VLM local (jugador, enemigos y proyectiles en movimiento); `motion-audit.mjs --ollama --require-vlm` sobre secuencia de 6 frames: **PASS** (`changedPairs=5/5`, `maxChange=1,13 %`, VLM local `OK`: movimiento fluido sin atascos ni artefactos). Captura declarada en el spec (`wait 2000 ms`, 6 frames cada 100 ms, `joy 1:right` con `joy_through`), lo que permite a `tools/test-regression.sh --demo` ejecutar la auditoría automáticamente; fuera del baseline de `demo-dynamics`.

## Staging 14..19 (2026-12-28)

`terrain_tiles.dat` ten?a terreno en las filas 14..19 (staging del anillo de 240 px) y asomaba un bloque arriba a la derecha al usar el mapa desde la ruta DPF D de 703; `caverna_art::build_map` deja esas filas a 0 y el asset se regener?. Captura de control: `out/tmp/500_caverna_fixed.png` sin bloque; 703 usa ya el asset de 500.
