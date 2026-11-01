# EVALUACIÓN DE VISIÓN — 213_tiled_stream_world

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-11-01T00:00:00.000Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: screenshot.png (1)
- Secuencia: `out/run/213_tiled_stream_world/A500_release`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

La imagen muestra un mapa de tiles visto desde arriba: terreno verde, caminos de tierra, agua, árboles, rocas, flores, una casa con tejado amarillo y varios objetos de madera. El borde superior contiene una fila repetida de troncos/rocas que parece el límite del mapa. No se observan huecos negros, tiles placeholder ni bloques de color uniforme dentro de la ventana. La imagen es estática; no hay una secuencia temporal para comparar movimiento.
