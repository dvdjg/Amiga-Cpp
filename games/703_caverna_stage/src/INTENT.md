# 703 - caverna stage: intención detallada

## Qué hace

Corte D-only de la capa de mundo de `500_caverna`: muestra la cueva de fondo (`cave`), el terreno jugable (`terrain`) y el relieve de la paleta de 500 mediante un `eng::StageTilemap` DPF 3+3 declarado en el juego. El host `run_stage_game` construye `TilemapWorld`/Xlimited con los bancos de tiles del manifiesto y mueve la cámara con scroll hardware (Copper, anillo X/Y, punteros), sin copias de pixeles por frame. El scroll recorre el mapa horizontalmente (0..3776 px) en ping-pong; flechas/pads permiten invertir dirección o cambiar velocidad y `Escape` sale ordenadamente.

## Qué pretende demostrar

1. **Ruta D de mundo/tilemap/DPF sin tipos internos**: `eng::StageTilemap` + `app.assets().tileset()` + `app.set_tilemap()` son suficientes para un mundo DPF 3+3 con bancos de tiles, paleta y cámara; el juego no nombra `TilemapWorld`, `DpfWorld`, `XlimitedScene`, planos, Copper ni Blitter.
2. **Reutilización de contenido real de 500**: los mismos `cave_bank.dat`, `cave_tiles.dat`, `terrain_bank.dat`, `terrain_tiles.dat` y paleta que usa `500_caverna`, registrados con manifiesto generado (`assets.manifest.cpp`), sin `INCBIN` en la lógica.
3. **Scroll hardware con presupuesto**: ningún blit de juego por frame; el motor Xlimited/DPF mantiene el anillo y la copperlist; se mide 50 Hz y 6/6 ventanas con `game-quality-gate.sh`.
4. **Primer paso verificable de la migración**: deja la API D de mundo/DPF probada sobre assets de 500 y documenta el siguiente corte (actores/colisiones/HUD/audio) sin sustituir aún `main.cpp` de 500.

## Elementos en pantalla

- **PF1 (fondo)**: muro de cueva teal/gris con ladrillos, grietas, columnas y cristales (`cave`), 256×32 celdas de 16×16, DPF 3 planos.
- **PF2 (terreno)**: césped superior, tierra con brillos y rocas (`terrain`, índice 0 transparente), 3 planos; las filas 14..19 del mapa (asset de 500 corregido) son staging vacío para el anillo de 240 px.
- **Paleta**: 32 colores RGB444 de 500 (`caverna_palette.dat`).
- **Overlay de host**: `CAVERNA STAGE 703 v1.1.<build>` + frame/FPS (compuesto por el host).

## Evolución temporal

- Al entrar, la cámara arranca en `scroll_x=64` y avanza 2 px/frame hacia la derecha; al llegar al máximo del mapa (3776 px) invierte la dirección (ping-pong) y el terreno/cueva se desplazan de forma continua sin saltos.
- Flechas/pads izquierda-derecha fijan la dirección; arriba/abajo cambian la velocidad entre 4 y 2 px/frame; `Escape` pide terminar el bucle con `request_stop()`.
- El anillo Y de 240 px permanece listo para el siguiente corte (cámara vertical/actores) aunque este corte mantiene `scroll_y=0`.
