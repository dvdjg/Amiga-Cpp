# INTENT - 207_tiled_live_layers_animation

## Qué hace

Extiende el bake de `Beginning Fields` con **celdas animadas vivas**: flores, agua y fogata se resuelven en runtime desde un banco planar de frames y máscaras 1bpp. La base cocida contiene `Ground` y las capas estáticas que quedan por encima; el animador parchea las celdas visibles cuando su grupo cambia de frame. La cámara recorre el mapa completo en una visita con paradas de 3 s. Durante el scroll la fogata se dibuja como BOB opaco y sigue animándose; en cada parada se recuperan juntas el agua y las flores, repartiendo el parche en varios frames.

## Qué pretende demostrar

- Que el cooker host conserva animaciones de capa (`Flowers`, `Water`) y de tile objects (`Campfire`) sin que el Amiga parsee TMX/TSX/PNG ni cuantice.
- Que un `TileAnimator` determinista (ticks de 50 Hz, frames y duraciones) puede parchear por Blitter sin recomponer la capa completa, repartiendo grupos cuando el `FramePlan` se llena.
- Que tres capas vivas pueden convivir con una base que conserva `Road`, `Shadows` y `RockSlopes` cocidos, con el aviso explícito de posible solape, mientras la cámara recorre el mapa.
- Que el frame-diff objetivo distingue las animaciones aunque el modelo de visión local no vea detalles de 16 px.
- Que un objeto estático por encima de una celda viva (la banca junto a la fogata) no congela la animación: el cooker emite una capa de cobertura con sus píxeles y el runtime la reestampa después del parche.
- Que una silueta constante (el agua) se repinta con un solo cookie-cut, sin save-under ni `restore`, porque el propio cookie-cut conserva el fondo de los píxeles transparentes.

## Elementos en pantalla

- Mapa `Beginning Fields` completo, EHB 6 planos, 320×208 visibles (más 48 px de franja HUD negra), cámara en una visita que empieza centrada en la fogata, pasa por agua y flores y recorre las cuatro esquinas y el centro del mapa.
- Flores rojas/blancas y agua animadas por parche de tiles; fogata de 32×32 fusionada automáticamente en un sprite; banderolas, edificios y terreno estáticos.
- HUD de host con nombre/número/versión/frames/fps y, como diagnóstico, `X`, `Y`, frame de animación (`A`) y número de grupos (`G`). Las builds `DEMO_BLIT_STATS`/`DEMO_PROF` añaden jobs, celdas por capa y estado del cache.

## Evolución temporal

1. **Init**: base cocida con `Ground` y capas estáticas, se construye la lista de paradas desde las celdas vivas (fogata, agua, flores) y las esquinas, `pre_scroll` a la fogata, se captura el fondo real de cada celda visible con máscara variable en `MapCellSaveCache` y se compone la pila de capas vivas. Las celdas de agua (máscara fija) no capturan fondo; las celdas con cobertura se estampan al final para dejar el objeto por encima.
2. **Frames**: la cámara avanza 2 px por eje y frame. La fogata se precompone una vez como BOB opaco sobre el fondo estático de su celda y el scroll mueve sus píxeles con el anillo; solo se copia cuando cambia el frame de arte. En cada parada de 3 s se habilitan **agua y flores a la vez**; `patch_animations` usa la tabla de visibilidad cacheada, restaura el fondo de las celdas de máscara variable, pinta el frame nuevo y reestampa la cobertura de la celda si la tiene. El overlay va en la columna de mundo (`wx`) y la visibilidad se decide con `sx`/`sy`; el parche reparte 3 jobs por frame para no romper el VBlank. La fusión de clusters y el anillo de vencimientos de `set_tick` se mantienen.
3. **Cierre**: bucle continuo de visita. La visita mide **49,45 fps** (mínimo 48,56) y el scroll puro **49,94**; la fogata se anima como BOB y agua/flores se recuperan en cada parada. El HUD se refresca en parada para no competir con el parche.

## Verificación funcional

El documento de intenciones es este `INTENT.md`; `VISION.md` es el informe generado por `tools/analyze/vision-final.mjs` y no se edita a mano. La verificación ejecutable de esta demo está en `src/verify.sh` (Node + WinUAE + Ollama):

```bash
bash demos/techniques/amiga/playfield/207_tiled_live_layers_animation/src/verify.sh
```

Genera `out/verify/207_tiled_live_layers_animation.md` y `.json`. Cada fila es un test con salida PASS/FAIL:

| Característica | Test | Estado actual |
|---|---|---|
| Compila A500 debug | `build.A500_debug` | PASS |
| Host: entrada de ratón y animación | `host.cursor_input_animation` | PASS si `252/500/428` pasan |
| App viva tras READY y frames avanzando | `live.ready`, `live.frame_progress`, `live.state_ready` | PASS |
| Scroll/cámara produce movimiento real | `scroll.frames_change` | PASS |
| Cursor hardware visible | `vision.cursor_visible` | FAIL actual; cursor desactivado en la versión estable |
| Arrastre de mapa 1:1 | `mouse.injection_alive`, `vision.mouse_drag_visible` | FAIL actual (no se ve cursor ni se mueve el mapa) |
| Teclado flechas/WASD | prueba host + secuencia | PENDIENTE |
| Agua/flores cambian con cámara fija | `flowers_water.frames_change`, `vision.flowers_water_change` | FAIL actual; frame-diff y Ollama coinciden |
| Sin artefactos/huecos al parar | `vision.stop2_no_artifacts` | PENDIENTE de corregir animación |
| Fogata/BOB y cobertura | `vision.frames_change` + inspección | PENDIENTE |
| Agua con máscara estable | `flowers_water.frames_change` | FAIL actual |
| Ollama disponible y usado como segunda opinión | `vision.ollama_available` | PASS si el servicio local responde |

La regla del test es deliberadamente dura: si falla `live.frame_progress`, la app se ha congelado aunque exista un PNG; si falla `flowers_water.frames_change`, no hay animación aunque Ollama diga que “parece” correcta.