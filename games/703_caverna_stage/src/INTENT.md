# 703 - caverna stage: intención detallada

## Qué hace

Corte D-only de `500_caverna`: mundo tilemap DPF 3+3 con la cueva y el terreno de 500, un jugador controlable con salto/gravedad y colisión contra tiles sólidos, y ocho enemigos como sprites HW. La cámara sigue al jugador con scroll hardware (anillo X/Y de 240 px, Copper) sin copias de pantalla llena ni trabajo de blits del juego. El modo automático (sin entrada) avanza y salta los montículos para que la secuencia sea reproducible; flechas/pads izquierda-derecha mueven al jugador, Space/Up/fuego salta, Escape sale con `request_stop()`.

## Qué pretende demostrar

1. **Mundo DPF D**: `StageTilemap` + `StageApp::set_tilemap` permiten a un juego D declarar dos `Tilemap`/`Palette` de 500 y obtener `TilemapWorld`/Xlimited con scroll hardware sin nombrar motores ni planos.
2. **Actores HW D**: `add_sprite`/`move_sprite`/`remove_sprite` sobre bitmaps 16×16×2 interleaved (DAT/DATB) exponen el canal de sprites hardware del mundo DPF; el juego no ve `SpriteDirector`, `Visual` ni Copper.
3. **Lógica de juego en D**: movimiento, salto, gravedad y colisión contra celdas sólidas usando `Tilemap::tile_at` y `eng::Collision`/AABB en el juego; la cámara mueve el mundo.
4. **Presupuesto**: 0 jobs de Blitter del juego por frame; 9 sprites HW y DPF 3+3 con Copper; <= 142k ciclos/frame y 6/6 ventanas en 60 s.
5. **Migración incremental de 500**: el corte usa los assets reales de 500; los puntos pendientes (IA/proyectiles/HUD/audio) quedan acotados para el siguiente corte.

## Elementos en pantalla

- **PF1 (fondo)**: cueva de 500 (muro, grietas, columnas, cristales) en 256×32 celdas de 16×16, 3 planos.
- **PF2 (terreno)**: césped, tierra con brillos y rocas, 3 planos; filas de staging 14..19 vacías en el asset de 500 corregido.
- **Jugador**: sprite HW 16×16 (tipo 0 de `caverna_art`), naranja/blanco.
- **Enemigos**: 8 sprites HW 16×16 con tipos 1..3 de `caverna_art` en posiciones de mundo de 500.
- **Overlay de host**: `CAVERNA STAGE 703 v1.2.<build>` + frame/FPS.

## Evolución temporal

- Al entrar, el jugador está en el suelo (y=112) y la cámara en scroll_x=48; en auto avanza 2 px/frame, salta automáticamente al detectar un tile sólido delante y la cámara lo sigue hasta el máximo del mapa (3776 px).
- La gravedad es +1/frame y el salto -8/frame; la colisión horizontal/vertical se resuelve contra las celdas sólidas (tiles 2..13) de `terrain`.
- Los enemigos permanecen en sus posiciones de mundo y se desplazan en pantalla con la cámara; cada frame se actualizan sus posiciones con `move_sprite`.
- Flechas/pads desactivan el auto y controlan al jugador; `Escape` pide terminar el bucle.
