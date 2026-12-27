# EVALUACIÓN DE VISIÓN — 700_arkanoid

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-27T15:15:48.007Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_003.png, frame_004.png, frame_005.png (5)
- Secuencia: `out/run/700_arkanoid/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

Las tres imágenes son idénticas. No hay cambios en la posición, estado o apariencia de ningún elemento entre ellas.

**Descripción de la escena:**

*   **Juego:** Es una captura de pantalla del juego "ARKANOID 700 v1.0.16630".
*   **Estado del juego:** Nivel 1 (LV 1), Puntuación 000000, Vidas 3.
*   **Elementos gráficos:**
    *   **Paredes laterales:** Dos postes verticales de color marrón oscuro, uno a cada lado del campo de juego.
    *   **Bloques:** Una estructura de bloques en forma de escalera, compuesta por cuatro filas:
        *   **Fila superior (roja):** Bloques rojos.
        *   **Fila media (naranja):** Bloques naranjas.
        *   **Fila inferior (verde):** Bloques verdes, con un bloque central de color púrpura que contiene un símbolo amarillo en forma de diamante.
        *   **Fila más baja (azul):** Bloques azules.
        *   **Fila más baja (roja):** Una fila de bloques rojos incompleta, con 7 bloques en la parte inferior.
    *   **Raqueta:** Una raqueta de color morado con un borde amarillo, ubicada en la parte inferior derecha de la pantalla.
    *   **Pelota:** Una pelota amarilla, situada justo encima de la raqueta.
    *   **Fondo:** Un fondo degradado de azul oscuro a púrpura, con franjas horizontales.
    *   **Texto de interfaz:** En la parte superior, se muestra el nombre del juego, la versión, el número de frames por segundo (FPS) y los indicadores de puntuación, nivel y vidas.

**Observaciones:**

*   **Consistencia:** Todos los elementos están en la misma posición en las tres imágenes.
*   **Contornos y fondo:** No hay artefactos, parpadeos, restos de posiciones anteriores ni píxeles cortados. Los contornos de los objetos son limpios y el fondo inmediatamente alrededor de cada objeto es uniforme y no muestra artefactos.
*   **Incoherencias:** No hay elementos superpuestos, recortes o defectos visibles. La escena es estática y coherente.
