# 500 Caverna (vertical slice 2D, V0/V1/V2/V3 parciales)

Primer consumidor de la fachada de juego para la slice «Caverna»: mapa de tiles fijo de **256×20** celdas, cámara horizontal, jugador con salto/gravedad y **proyectiles dinámicos**, **ocho enemigos** repartidos por el nivel y HUD de host. El juego usa `scene::DpfWorld` + `App`/`Screen`/`input` y no ve `XlimitedScene`, `FramePlan`, planos, Copper ni memoria.

Estado actual: **esqueleto jugable V0/V1/V2/V3**. La fachada `DpfWorld` posee el fondo `FixedTileLayerMap<256>` con scroll XLimited, **DPF 3+3** (320×208), la capa FG y el director de actores; el juego declara el plan con `world.begin(app, plan)` y usa `add_actor`/`move_actor`/`set_camera`. Nueve actores persistentes y hasta **seis proyectiles** en runtime. El arte procedural (cueva, terreno, cuatro tipos de actor y proyectil) vive en `src/caverna_art.cpp`; `main.cpp` solo contiene la lógica de juego. La instancia del juego vive en **BSS** (escena + director + buffers son grandes; en la pila de `main` podían corromper los locales de `init`). El jugador colisiona con el tilemap y salta; los enemigos patrullan y animan. El HUD muestra `CAVERNA DEMO 500`. No hay audio ni pitidos. Siguen pendientes las plataformas de tilemap más ricas, el manifiesto de assets, la reacción completa de enemigos, la colisión de proyectiles y la prueba automática de latencia.

## Cierre A500: assets, colisión y stress (2026-12-13)

El juego registra sus dos tilemaps en `app.game_assets()` (`caverna_bg` y `caverna_fg`): banco de tiles, ids de mapa y paleta se copian a Chip y el `DpfWorld` consume los ids/paleta del asset. El motor DPF sigue construyendo su banco X-Limited desde los callbacks de fila; el banco del asset queda como la representación canónica para el pipeline y para `TileScroll`/`Assets::tilemap`.

Los proyectiles ahora resuelven colisión AABB contra enemigos: el impacto retira bala y enemigo, y el enemigo reaparece tras un tiempo usando otra vez `add_actor` (alta/baja real de canal). Con `CAVERNA_STRESS=1` el juego dispara automáticamente cada 8 frames y acorta el respawn, para probar reutilización de canales; es un modo de test, no el equilibrio de juego. Medido en A500: fuego normal **49,53 fps** (`stable=true`) y stress **30,69 fps** (`stable=true`), con arte válido en captura y sin corrupción visible.

A500/OCS es el único target activo. A1200/AGA queda aplazado hasta que el API y el engine estén maduros; no se introduce ninguna dependencia AGA en este juego.

## Pasada de sprites

El `DpfWorld` registra la pasada de sprites en el `App`: el `App` ejecuta el director antes del scroll y la escena recibe placements HW y el plan de BOB/CPU. La pasada **no es una capa visual**: el director decide HW/BOB/CPU y la prioridad frente a playfields es `SpriteHint::sprite_priority` por actor. `refresh_positions` actualiza X/Y, alto y DATA animada; el compositor parchea POS/CTL **por placement** (también los rearmes de un canal reutilizado por multiplexado vertical) y solo reemite si cambia la estructura. Los actores fuera de pantalla se culled.

El anillo del corcóscru usa `viewport_h + 2·tile` (240 px) para el staging del walk horizontal. Las filas 14..19 del mapa PF2 son staging no visible y se dejan vacías; con contenido ahí, el scroll las revelaba como un bloque de terreno en la parte alta.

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
