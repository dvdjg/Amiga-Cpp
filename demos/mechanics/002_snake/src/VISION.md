# EVALUACIÓN DE VISIÓN — 002_snake

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-24T22:06:06.913Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png (4)
- Secuencia: `out/run/002_snake/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**
- **Elementos gráficos:**
  - En la parte inferior izquierda: un rectángulo verde horizontal.
  - En la parte derecha, centrado verticalmente: una fila de cinco cuadrados pequeños, alineados horizontalmente.
    - Los tres primeros cuadrados son de color cian.
    - El cuarto cuadrado es de color verde oscuro (o gris oscuro con un toque de verde).
    - El quinto cuadrado es de color verde oscuro (o gris oscuro con un toque de verde).
  - En la parte inferior derecha: un cuadrado rojo pequeño.

**Imagen 2:**
- **Elementos gráficos:**
  - En la parte inferior izquierda: un rectángulo verde horizontal (idéntico al de la imagen 1).
  - En la parte derecha, centrado verticalmente: una fila de cinco cuadrados pequeños, alineados horizontalmente.
    - Los tres primeros cuadrados son de color cian.
    - El cuarto cuadrado es ahora de color verde brillante (más claro que en la imagen 1).
    - El quinto cuadrado es de color verde oscuro (o gris oscuro con un toque de verde).
  - En la parte inferior derecha: un cuadrado rojo pequeño (idéntico al de la imagen 1).

**Cambio entre imágenes:**
- El cuarto cuadrado de la fila de cinco cuadrados cambia de color: de verde oscuro/gris oscuro en la imagen 1 a verde brillante en la imagen 2.

**Observaciones:**
- Todos los elementos tienen contornos limpios, sin halos ni artefactos.
- No hay superposición ni recortes.
- El fondo es negro uniforme en ambas imágenes.
- La posición de todos los elementos es idéntica en ambas imágenes, excepto por el cambio de color del cuarto cuadrado de la fila.
