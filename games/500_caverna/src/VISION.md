# EVALUACIÓN DE VISIÓN — 500_caverna

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-13T20:15:02.564Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_002.png, frame_005.png, frame_007.png (4)
- Secuencia: `out/run/500_caverna/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**

*   **Elementos gráficos:**
    *   **Fondo:** Un fondo de pared de bloques oscuros con un patrón de líneas diagonales. En la parte inferior, hay una capa de tierra marrón con un patrón de puntos y líneas verticales, y una línea verde en la frontera superior de la tierra.
    *   **Personaje principal (jugador):** Un personaje naranja con forma de rectángulo y un cuadrado blanco en la parte superior, ubicado en el centro de la pantalla.
    *   **Enemigos:**
        *   Dos enemigos rojos en forma de "X" (o "crustáceos") a la izquierda del jugador.
        *   Dos enemigos rosados en forma de "crustáceos" a la derecha del jugador.
        *   Dos enemigos verdes en forma de "crustáceos" en la parte superior izquierda.
    *   **Obstáculos:** Dos triángulos rojos en la parte superior izquierda, y cuatro triángulos azules en la parte superior izquierda, justo encima de la tierra.
*   **Movimiento y cambios:** El personaje principal está inmóvil. Los enemigos rojos y rosados están en movimiento, pero en esta imagen, los enemigos rosados están más a la derecha que en la imagen 2. Los enemigos verdes están en movimiento, pero en esta imagen, están más a la izquierda que en la imagen 2.

**Imagen 2:**

*   **Elementos gráficos:**
    *   **Fondo:** Igual que en la imagen 1.
    *   **Personaje principal (jugador):** Igual que en la imagen 1, en la misma posición.
    *   **Enemigos:**
        *   Los dos enemigos rojos en forma de "X" han avanzado hacia la izquierda.
        *   Los dos enemigos rosados en forma de "crustáceos" han avanzado hacia la izquierda.
        *   Los dos enemigos verdes en forma de "crustáceos" han avanzado hacia la derecha.
    *   **Obstáculos:** Igual que en la imagen 1.
*   **Movimiento y cambios:** El personaje principal está inmóvil. Todos los enemigos han avanzado hacia la izquierda, excepto los enemigos verdes, que han avanzado hacia la derecha. Los enemigos rosados están más a la izquierda que en la imagen 1. Los enemigos verdes están más a la derecha que en la imagen 1.

**Comparación entre imágenes:**

*   **Cambio principal:** La posición de los enemigos ha cambiado. Los enemigos rojos y rosados se han movido hacia la izquierda, mientras que los enemigos verdes se han movido hacia la derecha. El personaje principal y los obstáculos permanecen en la misma posición.
*   **Elementos extraños o incoherentes:** No se observan artefactos, parpadeos, recortes o elementos superpuestos. Los contornos de los objetos son limpios y no presentan halos ni píxeles cortados. El fondo inmediatamente alrededor de los objetos permanece igual, sin cambios visibles.
