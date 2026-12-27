# Validación — 227 nivel G1.1 con colisión, interacción y flujo

## Build y ejecución

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release --settle-ms 1500 --sequence-frames 4 --sequence-interval-ms 500 --screenshot out/check227.png
node tools/debug/measure-fps.mjs 227_platform_nav_level A500_release
```

Build OK; `run-demo` termina en `ok` con READY (`detail=0x22700`).

## Rendimiento

```text
[fps] 227_platform_nav_level/A500_release | emulado=49.57 fps | host=49.53 fps | 143094 ciclos/frame (1.009 campos/frame) | por ventana=49.5/49.9/49.9/49.1/49.5/49.5/49.5/49.5 | detail=0x22700
```

`HostHud` usa `tick` cada frame y `draw` cada 16 frames. Sin trabajos de Blitter; DMA de 2 planos + 4 entidades HW (7 placements) y Copper.

## Cobertura funcional

- Colisión del jugador con suelo/bloque sólido, one-way, plataforma móvil y límites `320x208`; `HOST-524` cubre `move_kinematic_axes`, `OneWayTileQuery`, `MovingPlatform` y jinete.
- Interacción: bloques rompibles (`TileFlag::Breakable`) golpeados desde abajo desaparecen de flags, colisión y bitmap; monedas recogibles limpian su tile y actualizan el contador. Captura tardía (`F361`) confirma `BRK 1` y bloques/estado coherentes.
- Navegación: dos enemigos comparten el campo de flujo de `build_flow` hacia `(17,11)` y avanzan con `index_at_pixel`/`flow_target`/`flow_next`; `HOST-535` cubre `build_flow`, `flow_next`, `TileNavGrid::find_path`, margen de agente y flags.
- Arte con `HwSpriteWriter<4>` (jugador y enemigos) y `<2>` (plataforma).

## Revisión visual

- Captura y secuencia de 4 frames (tras scroll y aparcado en -32/336): zoom 2x limpio, sin fragmento de sprite en los bordes; `VISION.md` regenerado con VLM sobre la secuencia actual. HUD de host `AUTO/MAN Cx/8 By SFX a/2 Nn MXc`.
- Captura tardía a 7 s confirma progreso (`BRK 1`, enemigos desplazados hacia la meta, jugador saltando).
- `vision-final` (Ollama) revisa la secuencia de 4 frames; se revisa además zoom 2x.

## Control manual y modo automático

- `poll_input` sobre joystick puerto 0: izquierda/derecha y fuego/arriba (flanco) toman control 150 frames; se neutralizan left+right y up+down simultáneos (lectura idle del puerto). HUD muestra `MAN` o `AUTO`.
- Política automática: salto -10 con gravedad 1, cadencia 28 frames apoyado y al chocar. Captura a 7 s: `AUTO COINS 2/4 BRK 0`; captura a 12 s: `COINS 2/4`; el jugador automático no garantiza romper ambos bloques ni recoger las 4 monedas (con joystick sí es controlable).
- Medida tras control: **49,38 fps / 143660 ciclos/frame**.

## Scroll horizontal (FlatScrollPlayfield + XlimitedDisplayComposer)

- Fondo migrado de bitmap propio 320×208 a `FlatScrollPlayfield` con mundo **640×256**, 2 planos **interleaved** (`fetch_bytes=42`, DDF `$30/$d0`) y `XlimitedDisplayComposer`; los sprites HW se publican con `set_sprite_placements()` y se instalan con `patch/compose + install` (doble buffer Copper del compositor).
- Cámara: sigue al jugador entre x=1 y x=320; jugador, enemigos y plataforma se convierten a pantalla restando cámara; los actores fuera de encuadre se aparcan en -32/336 (HSTART válido, fuera de visible).
- Nivel ampliado a 40 columnas: dos bloques sólidos, cuatro rompibles, cuatro plataformas one-way, cuatro escaleras, dos pinchos y ocho monedas; navegación en dos rejillas 20×16 (`TileNavGrid<32,16>` por pantalla, campo de flujo separado) para no cargar un heap de 1024 nodos en la pila 68k.
- `build_bitmap()` optimizado por tiles (sin bucle de 8 monedas por píxel) para que el init termine dentro del timeout de WinUAE.
- Medida con scroll + audio + sprites HW + HUD: **46,51 fps / 152516 ciclos/frame** (media repetida; ver lección de medida abajo). Captura tardía a 9 s muestra la segunda pantalla (escaleras x21/x38, bloque x32, `C2/8 B2 SFX0/2 N4 MX461`).

## HUD de juego con eng::hud sobre OverlayZone

- `eng::hud::HudStrip` ligado a un bloque Chip de 640×48×2 planos (mismo `row_bytes`/layout que el mundo 640×256 para compartir `BPLMOD` en el split del compositor) y compuesto como `XlimitedDisplayComposer::OverlayZone` en la franja inferior (`view_h=208` + `48` = 256 líneas).
- Operaciones `HudDrawOp` (`Fill` de línea separadora + `Text` con Font8): `SCORE` de 6 dígitos (`coins*100 + broken*50`), `COINS` 2 dígitos y `BRK` 1 dígito; `m_strip.apply()` sólo al cambiar marcador.
- El compositor permite `patch()` con overlay HUD estático (antes forzaba emisión completa cada frame). Investigación posterior: el `SpritePatchTable` fallaba al reordenarse placements por `vstart` (17 emisiones completas en 145 frames); se añadió ruta por canal único y bajó a **2 full emits / 143 patch hits**, pero el fps siguió en ~46,5 (no era la causa principal).
- **Lección de medida:** el único 49,57 fps registrado tras quitar el debug P/F fue una medida atípica; repeticiones posteriores dan **46,2–46,6 fps / ~152k ciclos/frame**. Desactivar temporalmente el overlay HUD (`m_has_hud=false`) sigue dando 46,66 fps: el HUD **no** es la causa; el origen de la deriva frente a los 49,2 fps previos al HUD queda abierto (revisar refactor `ScrollStage`/cambios de layout o carga del host). No aceptar una sola medida: exigir varias ventanas/mediana en el gate.
- Zoom 2x y `VISION.md` regenerados tras el HUD: etiquetas amarillas y dígitos blancos nítidos (`SCORE 000200`, `COINS 02`, `BRK 0`), sin artefactos ni recortes.
- Captura WAV real sigue sin estar disponible en el harness; `MX` + canales devueltos sigue siendo la evidencia de mezcla.

## SFX y presupuesto de voces

- `SfxMixer::init()` tras `takeover_copper`; muestras cuadradas en Chip (256 B moneda, 512 B rotura); `set_master_volume(48)`.
- `trigger_sfx()` limita a 2 voces de juego activas; si ambas están ocupadas roba por turnos la más antigua; cuenta disparos (`m_sfx_played`).
- Captura tardía a 9 s: `AUTO C2/4 B0 SFX0/2 N2` — HUD completo sin truncar, dos monedas y dos SFX disparados (`SfxMixer::play` devolvió canal).
- **Contador de mezcla verificable (`MX`):** `SfxMixer::reset_counter()` tras `init`; el HUD muestra `m_sfx.counter()`. Capturas: a F129 `C2/4 B0 SFX0/2 N2 MX130`; a F401 `C2/4 B0 SFX0/2 N2 MX403`. El contador de interrupciones del mixer avanza con el tiempo y `N2` confirma que las dos recogidas dispararon SFX (`play()` devolvió canal).
- Medida con audio: **49,13 fps / 144389 ciclos/frame**. No hay captura WAV/audio en el harness; la prueba es el contador `MX` + canales devueltos, no una verificación auditiva.

## Pendiente conocido

Scroll horizontal, HUD de juego con `eng::hud` y SFX con presupuesto de 2 voces integrados; sin bloques power-up; el jugador automático no siempre rompe los cuatro bloques ni recoge las ocho monedas. Salida audible no verificada con captura WAV (no disponible en el harness); `VISION.md` y zoom 2x regenerados tras el HUD.


## Rollback de HUD temporal (bisecci?n de fps)

- Bisecci?n: el `main.cpp` de `2e2716f5` compilado contra el engine actual (incluyendo `SpritePatchTable` por canal ?nico y `ScrollStage`) mide **49,53 fps / 143232 ciclos/frame**. La regresi?n de 49,5?46,5 vive en el `main.cpp` con integraci?n HUD (no en el engine ni en la medida).
- Siguiendo la regla de volver a versi?n estable si no se cierra el objetivo, 227 vuelve al `main.cpp` de `2e2716f5` (sin `HudStrip`/`ScrollStage` en el juego); `ScrollStage`, `HudStrip` y el parcheo siguen en el engine y commits. HUD de juego con `eng::hud` queda pendiente de reintegrar aislando el coste del `main`.


## Aislamiento final del coste HUD

- `main` e4baa148 con overlay desactivado (`compose(view)` sin HUD) sigue en 46,66 fps; sin ninguna llamada a `draw_hud()` vuelve a **49,57 fps**. Con `draw_hud()` solo cada 16 frames también baja a 46,61: el coste no es el overlay del compositor ni el binding, está ligado a la ruta de dibujo/llamada de `HudStrip` en el `main` (posible código/registro/alineación o estado dirty).
- Se revierte de nuevo la demo al `main` estable 2e2716f5: **49,47 fps / 143382 ciclos/frame**; HUD de juego pendiente de resolver esa ruta.

- Aislamiento adicional: en e4baa148 sin overlay ni draw_hud 49,57 fps; con draw_hud solo al cambiar contadores o movido a render() sigue 46,6 fps. El coste aparece al ejecutar draw_hud una vez (la escritura del HUD en Chip/cambio de estado dispara el coste), no por llamadas repetidas. Pendiente perfilar `HudStrip::apply`/`clear` (posible CPU alto o interferencia con el compositor) y bajar el HUD a operaciones/delta.

## Fondo por sellos, coste de máquina y rampas inclinadas (2026-12-23)

- **Fondo/tiles**: el paisaje se cocina una sola vez en init por celdas de 16 px empaquetadas en dos palabras de plano (16 píxeles por palabra); los tiles se estampan con sellos `16x16` (16 fusiones de palabra por plano en vez de 256 píxeles por celda). El coste por frame del fondo es cero. Las 12 celdas que el gameplay restaura (8 monedas + 4 bloques rompibles) tienen su fondo pre-cocinado en `g_restore_cache`; `clear_tile_bitmap` copia 16 palabras por plano, sin divisiones ni bucle de píxeles.
- **Rampas**: dos colinas de rampa de 16 px (columnas 8-9 y 26-27, fila 11) con `g_slopes` (`/` y `\`). La colisión trata la rampa por la superficie de cada columna (no como caja completa): `snap_to_slope_surface` fija los pies a <=4 px de la pendiente si el cuerpo no asciende, permitiendo subir/bajar sin atravesar el triángulo; el resto de sólidos sigue usando `TileBoxQuery`/`OneWayTileQuery`.
- **Medida**: `227_platform_nav_level/A500_release` con audio + HUD + multipose + rampas: **49,25 fps PASS** (145 269 ciclos/frame, 1,024 campos; ventanas 48,3/47,5/47,9/49,2/49,2/49,4/49,1/49,9; `detail=0x22700`). Secuencia de 4 frames y `VISION.md` regenerados.

## Animación multipose de actores (2026-12-23)

- **Arte**: cada actor (jugador, dos enemigos y plataforma) tiene dos frames en su hoja Chip; el segundo desplaza una columna las filas inferiores (piernas, tentáculos y propulsores) para dar ciclo de marcha/aleteo. La hoja 4-planos ocupa 64 words/frame (`frame_stride=128 B`) y la de 2 planos 32 words/frame (`frame_stride=64 B`).
- **Motor**: el `SpriteDirector` avanza `Animation` cada 8 frames (`m_dir.tick(1u)`) y `SpriteDirectorPass::refresh_positions` actualiza solo la DATA/POS/CTL de los actores, sin reemitir la copperlist; mismo coste de presupuesto que el refresco de posiciones.
- **Medida**: `227_platform_nav_level/A500_release` con audio + HUD + animación multipose: **49,13 fps PASS** (145 564 ciclos/frame, 1,026 campos, ventanas 47,1/48,7/47,9/49,1/49,1/48,7/49,9/49,1; `detail=0x22700`). Captura de 4 frames y `VISION.md` regenerados: movimiento del jugador, enemigos y HUD sin artefactos ni recortes.

## Cierre del coste HUD: clear directo + HudTextRow delta + fachada (2026-12-23)

- **Causa raíz medida** (instrumentación en init/update): el `draw_hud()` completo de e4baa148 costaba **~1,4 M ciclos por llamada** (`clear` ~984 k + `apply` ~430 k); cada moneda/rotura disparaba un draw y el promedio caía a 46,5 fps. No era el compositor, el overlay ni el binding.
- **Fix en el engine** (`HUD_SYSTEM`/`strip.hpp`, HOST-536): `HudStrip::clear()` escribe el lienzo directamente (`CanvasPlayfield::clear`, O(bytes)); `eng::hud::HudTextRow<MaxChars>` envuelve `DiffText` y repinta **solo las celdas de 16 px cuyo par de glifos cambia** (x alineada a 16). 227 pinta estático una vez (línea + `SCORE/COINS/BRK`) y actualiza los tres valores con `HudTextRow<8>`.
- **Fachada de juego** (`FlatScrollLayer`, `SpriteDirectorPass`, `App`): el juego ya no nombra `FlatScrollPlayfield`/`XlimitedDisplayComposer`/`configure_memory`/`takeover`/`Block<PlaneTag>` ni `FramePlan`; registra la capa con `app.add_scroll_layer(m_layer)` (mundo 640×256, ventana 320×208 + HUD 640×48, 2 planos) y la pasada con `app.add_sprite_pass(m_pass)`; el audio usa `app.audio_init()` + `app.audio()` (muestras en `game_assets().create<AudioTag>`).
- **Bug de compositor corregido**: `XlimitedDisplayComposer::patch()` hacía `flip()` y `compose()` volvía a hacerlo → la lista mostrada quedaba congelada (la VLM lo detectó: «las dos imágenes son idénticas»; diff objetivo: solo 120 px de la línea de host). Ahora `patch()` no hace flip y `compose()` es el único punto que avanza el doble buffer (y reemite ambos bloques si cambia la estructura). Secuencia nueva: diff 21 415 / 25 984 / 26 776 px entre frames consecutivos (antes 0 en la escena).
- **Medida final** (`measure-fps`, 8 ventanas): `emulado=49.38 fps | host=49.29 | 143670 ciclos/frame (1.013 campos) | ventanas 49.5/49.8/49.3/49.1/49.5/49.1/49.5/49.1 | mediana=49.33 fps (PASS)`. Screenshot a 3 s: HUD `SCORE 000200 / COINS 02 / BRK 0` y host `AUTO C2/8 B0 SFX0/2 N2 MX162`.
- **Visión**: `src/VISION.md` regenerado con la secuencia nueva (4 frames, 400 ms): describe jugador y enemigos moviéndose, contornos limpios, sin artefactos ni superposiciones; el frame 2 muestra `F193 46.7FPS` en la ventana de host (pico de captura), la mediana de régimen es 49,33.
- **Estado de atractivo: NO VERIFICADA** (AGENTS §3/§6.1): el arte sigue siendo provisional (4 colores, tiles geométricos, sin animación de arte multipose, sin parallax/partículas). Pendiente rediseño visual y nueva validación VLM+zoom.

## Rediseño visual y cierre (2026-12-23): VERIFICADA

- **Arte del mundo** (`build_bitmap`): fondo procedural por píxel con tramado ordenado 4x4 (cielo de atardecer índigo→malva→naranja→crema), 96 estrellas LFSR, sol romboidal con halo, dos sierras (lejana y cercana) y horizonte; crestas precalculadas por columna (sin divisiones/modulos en el bucle de píxeles) y restauración exacta del fondo al romper un bloque o recoger una moneda (`backdrop_color` + `write_pixel`). Tiles texturizados: suelo de piedra con ladrillo/musgo, plataformas de madera con enredaderas, escaleras con sombra, pinchos en cresta y bloques rompibles con remaches; monedas de oro de 9x9 con brillo interior.
- **Sprites**: `HwSpriteWriter<4>` con filas de 16x16 (sin espejo): jugador astronauta/explorador naranja con visor amarillo y botas azules; dos enemigos con la misma silueta y **paletas diferenciadas** (violeta/rosa y verde/rojo/teal, `alt_enemy_digit`); plataforma 2-planos dorada/blanca con propulsores. `m_coin_taken[8]` y el bucle de recogida cubren las **8 monedas** (antes sólo 4); el campo de flujo de cada enemigo se cachea por celda objetivo y se recalcula al llegar/reaparecer; `HostHud::draw` cada 256 frames con `tick` por frame (DT-052). El escenario usa `eng::BitmapStage` (planner §7) en vez de `FlatScrollLayer`.
- **Medida final** (`measure-fps`, 8 ventanas, `A500_release`, audio + HUD): **emulado=48.85 fps | 145 223 ciclos/frame (1,024 campos) | mediana=49,10 fps PASS** (ventanas 48,3–49,1); `detail=0x22700`. Sin trabajos de Blitter; la pérdida residual (~1,5%) son latidos sueltos de host/mezcla, no un pico de juego.
- **Visión e inspección**: secuencia nueva de 4 frames (400 ms) inspeccionada a zoom 4x (jugador/enemigo/contorno limpios, sin halos ni restos); `src/VISION.md` regenerado con el prompt canónico: describe la escena de plataformas con cielo anaranjado/púrpura, montañas, escaleras, plataformas, monedas blancas, HUD `SCORE/COINS/BRK`, al personaje amarillo moviéndose/saltando, un enemigo verde nuevo y contornos limpios sin artefactos ni fondo rectangular.
- **Estado: VERIFICADA** (2026-12-23) en contrato técnico, presupuesto (49,10 fps PASS) y atractivo visual (arte rediseñado + VLM + zoom). Queda como mejora estética opcional la animación de arte multipose/parallax adicional, no bloqueante para la fachada.
- **Validación dinámica (2026-12-27):** `vision-dynamics.json` usa métricas globales (`allow_no_tracks: true`, diff por pares) y VLM local con expectativa de movimiento de jugador/enemigos/plataforma/HUD; `motion-audit.mjs --ollama --require-vlm` sobre secuencia de 4 frames: **PASS** (`changedPairs=3/3`, `maxChange=22,37 %`, VLM local `OK`: jugador avanza, enemigos y plataforma se mueven). Incluido en el gate `demo-dynamics` (fuera del baseline) y en la captura automática de `tools/test-regression.sh --demo` (`capture: settle 1500 ms, 4 frames cada 500 ms`).
