# 500 Caverna (vertical slice 2D, V0/V1/V2/V3 parciales)

Primer consumidor de la fachada de juego para la slice «Caverna»: mapa de tiles fijo de **256×32** celdas, cámara horizontal, jugador con salto/gravedad y **proyectiles dinámicos**, **ocho enemigos** repartidos por el nivel y HUD de host. El juego usa `scene::DpfWorld` + `App`/`Screen`/`input` y no ve `XlimitedScene`, `FramePlan`, planos, Copper ni memoria.

Estado actual: **esqueleto jugable V0/V1/V2/V3**. La fachada `DpfWorld` posee el fondo `FixedTileLayerMap<256>` con scroll XLimited X/Y, **DPF 3+3** (320×208), la capa FG y el director de actores; el juego declara el plan con `world.begin(app, plan)` y usa `add_actor`/`move_actor`/`set_camera`. Nueve actores y hasta **seis proyectiles** en runtime. El arte de actores y callbacks vive en `src/caverna_art.cpp`; los tilemaps se registran desde `assets.manifest.json` (`kind:"tilemap"`). La instancia del juego vive en **BSS**. El jugador colisiona con el tilemap y salta; los enemigos patrullan, son impactados y reaparecen. El HUD muestra `CAVERNA DEMO 500` y el presupuesto de frame. No hay audio ni pitidos. Quedan plataformas de tilemap más ricas y la reacción completa de enemigos.

## Cierre A500: manifiesto, scroll X/Y, colisión y gate (2026-12-13)

El juego registra su contenido desde `src/assets.manifest.json` con `kind:"tilemap"` (`cave`, `terrain`) y una paleta; `caverna_assets::register_assets(app.game_assets())` lo da de alta y `app.load<TilemapView>` resuelve ids, banco y paleta. El banco planar del asset es la **única fuente de tiles**: `xlimited_build_blocks_bitmap_from_planar` lo convierte al BlocksBitmap interleaved que consume XLimited; los callbacks procedurales quedan solo como fallback de otras escenas.

La cámara sigue al jugador en X e Y por el scroll hardware XLimited (`y_mode=Ring`, anillo 240 px). El mapa tiene 32 filas, con el suelo en la fila 8, de modo que el salto mueve la cámara vertical y el terreno permanece visible; el HUD del host muestra `J/HW/BOB/A/B` y los contadores `H` (impactos), `R` (respawns) y `U` (reutilizaciones).

Los proyectiles resuelven colisión AABB contra enemigos: el impacto retira bala y enemigo, y el enemigo reaparece por dd_actor (alta/baja real de canal). El impacto genera chispas decorativas; BudgetPolicy permite congelar arte/bob de enemigos y desactivar chispas cuando udget_tight. CAVERNA_STRESS=1 automatiza el disparo y acorta el respawn. collision-gate.sh exige ≥2 impactos, ≥1 respawn, ≥1 reutilización y ≥2 chispas emitidas, y valida RunStatus.detail=0xca000001 con --expect-detail.

A500/OCS es el único target activo. A1200/AGA queda aplazado; este juego no introduce dependencias AGA.

## Pasada de sprites

El `DpfWorld` registra la pasada de sprites en el `App`: el `App` ejecuta el director antes del scroll y la escena recibe placements HW y el plan de BOB/CPU. La pasada **no es una capa visual**: el director decide HW/BOB/CPU y la prioridad frente a playfields es `SpriteHint::sprite_priority` por actor. `refresh_positions` actualiza X/Y, alto y DATA animada; el compositor parchea POS/CTL **por placement** (también los rearmes de un canal reutilizado por multiplexado vertical) y solo reemite si cambia la estructura. Los actores fuera de pantalla se culled.

El anillo del corcóscru usa `viewport_h + 2·tile` (240 px) para el staging del walk horizontal. Las filas 14..19 del mapa PF2 son staging no visible y se dejan vacías; con contenido ahí, el scroll las revelaba como un bloque de terreno en la parte alta.

## Animación de actor y presupuesto

El enemigo 0 usa `graphics::Animation` con dos frames y `DpfWorld::advance_animations`; los demás enemigos conservan el arte manual. El perfil `ActorAnimationBudget` fija 8 frames por tick y el tope de actualizaciones DATA/BOB, que `DpfWorld::set_animation_budget` propaga al `SpriteBudget`. El motor aplica `max_sprite_data_updates` en `refresh_simple_positions`; si se agota, mantiene la DATA anterior y la reintenta al siguiente frame. El reporte de sprites publica `data_updates`/`data_deferred` y `DataBudget`; el HUD muestra `D` con las DATA diferidas. El gate `src/animation-actor-gate.sh` congela escena/actores y verifica los frames del actor; el gate general `src/animation-gate.sh` sigue midiendo la secuencia completa. Medición con la ruta activa: **49,87–49,92 fps**; no se repite el A/B global porque no supera 50,04 fps.
## Controles

- **Ratón**: el movimiento horizontal desplaza al jugador y la cámara; el botón izquierdo salta y **dispara un proyectil**. Se procesa por mensajes `MouseMove`/`MouseButton` del mini-OS (`eng::os`), no por sondeo directo de `JOY0DAT`.
- **Joystick**: conectar en el **puerto 2**; izquierda/derecha mueven al jugador; arriba salta; el botón de fuego salta y **dispara**. Los mensajes `Joystick` también llegan por `eng::os`.
- Los proyectiles son un alta/baja **dinámica** a través de `DpfWorld`: `add_actor`/`remove_actor` piden la emisión completa y el compositor reemite la estructura cuando cambia; `move_actor` usa el camino rápido. Medido con fuego mantenido: **49,67 fps** (142 805 ciclos/frame, 1,007 campos, `stable=true`).
- La velocidad horizontal es 2 px/frame; con la tabla de parcheo por placement, nueve actores y DPF 3+3 el frame cabe a 50 fps.
- El programa no reproduce audio.

## Ejecutar

```bash
bash tools/build/build-demo.sh games/500_caverna --release
bash tools/run/run-demo.sh games/500_caverna --config A500_release
```

Medición: `2026-10-25`, A500_release, ventana de 20 s: **49,82 fps** estático (142384 ciclos/frame) y **49,87 fps** con entrada real sostenida a 2 px/frame (142242 ciclos/frame), `stable=true`. La evaluación de visión y el band-diff están en `src/VISION.md` y `VALIDATION.md`.
