# Validación 214 - Objetos animados Tiled genéricos

## Estado

**Funcional y validada en el alcance probado.** La demo abre Beginning Fields, selecciona el grupo fusionado por `collect_animated_objects` y dibuja el objeto (fogata) sobre el fondo horneado. `XLimitedPlayfield` construye `m_anim_visible` desde `TileVisibilityIndex` mediante `rebuild_anim_visible_indexed`; el barrido completo queda como fallback.

HUD de la visita completa: `V=10 Q=294 R=10 O=1`, cámara `X=104 Y=120`.

## Medidas

- `A500_debug`, visita completa: **30,03 fps**, 236.212 ciclos/frame, 1,665 campos/frame; ventanas útiles 33,7-44,8.
- `A500_demo_tour_stop2_debug`: **49,87 fps** estables, 142.243 ciclos/frame, 1,003 campos/frame; ventanas 49,5-50,3.
- HOST-517: índice incremental contra barrido completo, 2.048 celdas, mapa 128×128, wrap y movimiento sub-tile.
- HOST-518: grupos fusionados de 32×32, 48×16 y 16×32, modos opaco/enmascarado y truncado.
- `verify.mjs` de la 207 pasa completo con el índice conectado en `XLimitedPlayfield`: humo/scroll, stop0 con 18/18 celdas, agua, esquina, fuego y cobertura precompuesta.

## Validación visual

- Capturas: `out/verify/214_fire.png` y `out/verify/214_index_stop2.png`.
- Secuencia de 6 frames cada 400 ms en `DEMO_TOUR_STOP=2`; el frame-diff de la región de llamas da ~900–1.100 px entre frames consecutivos.
- La consulta amplia a Ollama describe la escena como coherente y sin huecos ni píxeles negros, pero da falso negativo sobre la animación de la llama de 16 px; el frame-diff y el recorte de la región son la evidencia de movimiento.
- En la visita completa la fogata puede quedar fuera del encuadre; `DEMO_TOUR_STOP=2` es la captura de referencia.

## Deuda

- Añadir una segunda animación fusionada de tamaño distinto al mapa de prueba para validar la genericidad visual, no solo HOST-518.
- Repetir la validación canónica de visión con la cámara centrada en el objeto.
- El índice cae al barrido completo si se supera `MaxVisibleTiles` o el animador no está configurado; el fallback conserva el contrato.

## Bindings generados y revalidación (post bed5543d)

- `src/main.cpp` usa `layer_bindings.h` generado (`Level::configure_layers_from_animator` con `kTiledLayerOccluderMask`/`kTiledLayerCoverLayer` y parallax soft-DPF `kTiledParallaxPlane`/`kTiledParallaxDiv`) en lugar de construir `TileLayerBinding` a mano.
- Ejecución con `WINUAE_CHIPMEM=4` (sin él, el fallo de memoria es previo a estos cambios); secuencia de 8 frames, `src/VISION.md` regenerado con `vision-final.mjs --frames 5` y pase C con `ollama-desc.mjs`: «La escena es coherente y bien construida. No hay huecos, bandas, artefactos oscuros, recortes ni parpadeos.» El modelo interpreta el cambio de la puerta como animación; no se afirma que sea un objeto animado concreto.
