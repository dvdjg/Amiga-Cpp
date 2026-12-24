# Demos de mecánicas de arcade

Experimentos autocontenidos de mecánicas de los 8/16 bits usando **solo la fachada**
(`eng::App`, `eng::Screen`, `app.input()`), sin heap, Copper ni registros:

| Demo | Mecánica | Controles | Medida |
|---|---|---|---|
| [`001_breakout`](001_breakout/README.md) | paddle + pelota + ladrillos destructibles, vidas y ángulo por punto de impacto | izquierda/derecha; fuego lanza/reinicia | 49,74 fps PASS |
| [`002_snake`](002_snake/README.md) | rejilla de celdas, cuerpo creciente, comida y choque consigo misma/paredes | cruceta; fuego reinicia | 49,92 fps PASS |

Reglas de render aprendidas en estos experimentos:
- `clear_box`/`fill_box` del plan tienen coste por trabajo y no recortan fino por palabra en cajas pequeñas; para sprites de 6-14 px conviene `s.fill` inmediato y actualizar solo cuando cambia el estado.
- Limpiar a negro con índice de color 0 mediante `s.fill` es exacto; los borrados grandes y alineados pueden emitirse con `clear_box`.
- El repintado completo (50 ladrillos / reset) se reparte en varios frames para no romper la cadencia de 50 Hz.
- Simulación a 25 Hz en 001 (física cada 2 frames) y avance por ticks de rejilla en 002 mantienen 50 fps de presentación.
