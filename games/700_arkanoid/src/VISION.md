# EVALUACIÓN DE VISIÓN — 700_arkanoid

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-26T10:03:00.319Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_003.png, frame_004.png, frame_005.png (5)
- Secuencia: `out/run/700_arkanoid/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Análisis de las imágenes:**

Las tres imágenes muestran una secuencia de un juego de *Arkanoid* en una pantalla de 8-bit, con una resolución de 640x480 píxeles. El fondo es negro. Las imágenes están ordenadas temporalmente, como se indica.

---

**Elementos gráficos observables:**

1.  **Encabezado de la pantalla:**
    *   En la parte superior izquierda: texto que dice `ARKANOID 700 v1.0.16538 | F572 49.6FPS`.
    *   En la parte superior central: `SCORE 000010` (en la primera imagen), `SCORE 000020` (en las siguientes dos).
    *   En la parte superior derecha: `LV 1` y `LIVES 3`.

2.  **Tablero de bloques:**
    *   Está compuesto por bloques de colores en cuatro filas:
        *   **Fila superior (roja):** Bloques rojos.
        *   **Fila media (naranja):** Bloques naranjas.
        *   **Fila inferior (verde):** Bloques verdes, con un bloque central de color púrpura que contiene un símbolo de estrella amarilla.
        *   **Fila más baja (azul):** Bloques azules.
    *   Debajo de las filas de bloques, hay una fila de bloques rojos dispersos.
    *   Los bloques están alineados en una cuadrícula, con bordes visibles.

3.  **Paleta y pelota:**
    *   En la parte inferior derecha: una paleta horizontal de color morado y rosa, con bordes definidos.
    *   A la derecha de la paleta, hay una pelota blanca que se mueve hacia la izquierda.

4.  **Bordes laterales:**
    *   Dos barras verticales de color marrón oscuro, una a cada lado del tablero.

---

**Cambios entre imágenes:**

*   **Score:** El puntaje cambia de `000010` a `000020` en la segunda imagen, y permanece en `000020` en la tercera.
*   **Posición de la pelota:** La pelota se mueve hacia la izquierda en cada imagen, lo que indica un movimiento continuo. En la primera imagen, está más a la derecha; en la tercera, está más a la izquierda.
*   **Contorno de la pelota:** El contorno de la pelota es limpio, sin halos ni artefactos. No hay píxeles cortados ni restos de su posición anterior.
*   **Fondo alrededor de la pelota:** El fondo negro permanece uniforme y no se ve afectado por la pelota, lo que indica que no hay artefactos de superposición o recorte.
*   **Bloques:** Los bloques no cambian de posición ni de estado entre las imágenes. El bloque púrpura con la estrella permanece en su lugar.

---

**Observaciones adicionales:**

*   No hay elementos superpuestos ni incompletos.
*   La paleta y los bloques están completamente visibles y no están recortados.
*   El texto y los números son claros y legibles.
*   No hay artefactos visibles en el fondo ni en los bordes de los objetos.

---

**Conclusión:**

Las imágenes muestran una secuencia de juego de *Arkanoid* donde la pelota se mueve hacia la izquierda, el puntaje aumenta y los bloques permanecen intactos. Todo el contenido es coherente y visualmente limpio, sin artefactos ni elementos defectuosos.
