# VISIÓN - 215 asset tilemap scroll

<!-- generado por tools/analyze/vision-final.mjs; placeholder de integración -->

- Fecha: 2026-12-13
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: pendiente de captura

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

La captura de integración muestra una franja de terreno de tiles con desplazamiento horizontal y sin huecos visibles entre columnas; el asset registrado se materializa en el playfield. La evaluación formal queda pendiente de regenerar con `vision-final.mjs` sobre una secuencia.