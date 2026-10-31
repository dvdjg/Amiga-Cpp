# Coste del overlay del HUD del host y alternativa guest PF1

## Síntoma

Con `HostHud::draw` en cada frame, la demo 212 bajaba a ~24,9 fps (2 campos/frame). Con `HostHud::tick` cada frame y `draw` cada 5 s se mantiene 49,9 fps. El cálculo de fps (`tick`) cuesta ~10-15 ciclos; el overlay es lo caro.

## Causa

`HostHud::draw` llama a `DebugOverlay::clear`/`text` (`engine/src/platform/amiga/amiga.cpp:131`), que llaman a `debug_clear`/`debug_text` (`support/gcc8_c_support.c:278` y `:289`), que ejecutan `debug_cmd` (`support/gcc8_c_support.c:231`) y cruzan a la UaeLib del host (`0xf0ff60`). Es una llamada síncrona al host: puede hacer perder un VBlank. No es coste de CPU emulada (el contador de ciclos emulado no lo refleja; `measure-fps` lo ve como 2 campos/frame).

`clear=false` no permite actualizar cada frame: la capa de texto del host no tiene fondo y los glifos viejos quedan (probado; HUD garbled). El `clear` es obligatorio.

## Medidas (demo 212, `A500_debug`)

| Variante | fps | campos/frame | ciclos/frame |
|---|---|---|---|
| `draw` cada frame | ~24,9 | 2,000 | — |
| `tick` cada frame + `draw` cada 5 s | 49,92 | 1,002 | 142.102 |
| Guest PF1 (`DiffText`, texto reconstruido 1/s) | 48,93 | 1,022 | 144.979 |

El `tick` es una resta y una comparación por frame; la división se paga solo al cerrar la ventana de 1 s (`HudFpsWindow`). El guest PF1 añade ~2.900 ciclos/frame; reconstruir el texto cada frame (la celda del contador de frames cambia siempre) cuesta ~1 campo (24,9 fps), por eso el texto se reconstruye solo cuando cambia la ventana de fps.

## Alternativa guest PF1

El canvas PF1 fijo (3 planos, BPL1/3/5, `BPL1MOD=80`) recibe `DiffText`; PF2 scrollea (BPL2/4/6, `BPL2MOD=200`). El texto `F<frame> <fps>FPS` se pinta en el canvas fijo y no cruza al host. El `DiffText` repinta por celdas de 16 px.

## Regla

Para fps/telemetría por frame: `HostHud::tick` + overlay a baja cadencia; si el texto debe ir cada frame, HUD guest en PF1 (o sprites), no `draw` del host. No usar `clear=false` para un HUD vivo sobre el overlay del host.

## Referencias

- `engine/include/eng/debug/host_hud.hpp` (`tick`, `draw`, `clear`).
- `engine/include/eng/debug/prof.hpp` (`HudFpsWindow`).
- `support/gcc8_c_support.c:231`, `:278`, `:289`.
- Demo 212: `README.md`, `VALIDATION.md` y `src/main.cpp` (canvas PF1 + `DiffText`).
