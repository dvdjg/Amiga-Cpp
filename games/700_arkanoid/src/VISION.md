# EVALUACIÓN DE VISIÓN — 700_arkanoid

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-25T23:26:57.092Z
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
*   **Encabezado superior:** En la parte superior de la pantalla, se muestra el texto "ARKANOID 700 v1.0.16424 | F572 47.5FPS". Debajo, en una barra azul oscuro, se muestran los indicadores: "SCORE 000010", "LV 1" y "LIVES 3".
*   **Bloques:** Una estructura de bloques en forma de cuadrícula, compuesta por cuatro filas de bloques de colores (rojo, naranja, verde, azul). Un bloque central en la fila verde es de color púrpura con un símbolo amarillo en su interior. En la fila inferior, hay algunos bloques rojos dispersos.
*   **Pala:** En la parte inferior derecha, una pala horizontal de color morado y blanco.
*   **Bola:** Una bola amarilla que se mueve en el área de juego.
*   **Postes laterales:** Dos postes verticales de color marrón oscuro, uno a la izquierda y otro a la derecha del área de juego.

**Cambios entre imágenes:**
*   **Puntuación:** La puntuación cambia de "000010" en la primera imagen a "000020" en la segunda y tercera.
*   **Posición de la bola:** La bola se mueve de la derecha hacia la izquierda en la segunda imagen, y luego se mueve hacia arriba en la tercera imagen. Su contorno es limpio y no presenta halos ni artefactos.
*   **Posición de la pala:** La pala se desplaza ligeramente hacia la izquierda en la segunda imagen, y luego se desplaza hacia la derecha en la tercera imagen. Su contorno también es limpio.
*   **Fondo:** El fondo es uniforme y oscuro en todas las imágenes. No hay artefactos ni restos de posiciones anteriores.

**Observaciones:**
*   No hay elementos superpuestos ni incompletos.
*   Los contornos de los objetos (bola y pala) son limpios y no presentan bandas ni píxeles cortados.
*   El fondo inmediatamente alrededor de los objetos permanece uniforme y no se ve afectado por la presencia de los objetos.
*   La secuencia de imágenes muestra una animación fluida y coherente del juego.
