# EVALUACIÓN DE VISIÓN — 700_arkanoid

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-27T22:00:47.525Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_003.png, frame_004.png, frame_005.png (5)
- Secuencia: `out/run/700_arkanoid/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Análisis de las imágenes en orden temporal:**

**Elementos gráficos fijos:**
*   **Encabezado superior:** Muestra "ARKANOID 700 v1.0.16677 | F572 49.6FPS", "SCORE 000010", "LV 1", "LIVES 3". Estos elementos permanecen inalterados en todas las imágenes.
*   **Tablero de bloques:** Un conjunto de bloques rectangulares de colores (rojo, naranja, verde, azul) dispuestos en filas. Un bloque central en la fila verde es de color púrpura con un símbolo amarillo en su interior. La estructura del tablero es idéntica en todas las imágenes.
*   **Barra de juego:** Una barra horizontal de color púrpura con un borde amarillo, ubicada en la parte inferior del área de juego.
*   **Fondo:** Un fondo degradado con franjas horizontales de azul oscuro a púrpura.
*   **Postes laterales:** Dos postes verticales de color marrón oscuro, uno a cada lado del tablero.

**Elementos gráficos móviles (la pelota):**
*   **Imagen 1:** La pelota (un círculo amarillo) está en la parte superior central del área de juego, justo debajo de los bloques. Su contorno es limpio, sin halos ni artefactos. El fondo inmediatamente alrededor es uniforme.
*   **Imagen 2:** La pelota se ha movido hacia abajo y a la izquierda. Su contorno es limpio. El fondo alrededor es uniforme.
*   **Imagen 3:** La pelota se ha movido aún más hacia abajo y a la izquierda, ahora cerca del centro inferior del área de juego. Su contorno es limpio. El fondo alrededor es uniforme.

**Cambios entre imágenes:**
*   **Posición de la pelota:** Cambia de posición en cada imagen, indicando movimiento.
*   **Puntuación:** En la imagen 1, la puntuación es "000010". En las imágenes 2 y 3, la puntuación es "000020". Esto sugiere que la pelota ha golpeado un bloque entre la imagen 1 y la 2, y posiblemente otro entre la 2 y la 3.

**Observaciones:**
*   **Contorno de la pelota:** En todas las imágenes, el contorno de la pelota es limpio, sin artefactos visibles.
*   **Fondo:** El fondo inmediatamente alrededor de la pelota es uniforme en cada imagen, sin restos de su posición anterior.
*   **Elementos fijos:** Todos los elementos fijos (bloques, barra, postes, texto) permanecen en la misma posición y apariencia en todas las imágenes.
*   **No hay artefactos visibles.**
