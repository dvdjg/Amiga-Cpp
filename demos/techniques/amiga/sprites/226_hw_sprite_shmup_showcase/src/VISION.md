# EVALUACIÓN DE VISIÓN — 226_hw_sprite_shmup_showcase

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-20T22:26:40.424Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png (4)
- Secuencia: `out/run/226_hw_sprite_shmup_showcase/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**

*   **Fondo:** Un cielo nocturno azul oscuro con un patrón de puntos que simula profundidad y estrellas dispersas.
*   **Objetos:**
    *   **Sprite 1 (izquierda):** Un objeto rectangular con un patrón de líneas horizontales, de color azul claro y morado, situado en la parte superior izquierda.
    *   **Sprite 2 (derecha):** Un objeto rectangular con un patrón de líneas horizontales, de color azul claro y morado, situado en la parte superior derecha.
    *   **Sprite 3 (centro-derecha):** Un objeto más pequeño, de forma irregular, con un patrón de colores (azul, verde, morado), situado en la parte inferior derecha.
*   **Estado:** Todos los sprites están estacionarios en sus posiciones.

**Imagen 2:**

*   **Fondo:** Igual que en la imagen 1.
*   **Objetos:**
    *   **Sprite 1 (izquierda):** El sprite original en la parte superior izquierda ha desaparecido.
    *   **Sprite 2 (derecha):** El sprite original en la parte superior derecha ha desaparecido.
    *   **Sprite 3 (centro-derecha):** El sprite original en la parte inferior derecha ha desaparecido.
    *   **Sprite 4 (derecha):** Un nuevo sprite, más grande y vertical, con un patrón de líneas horizontales y un efecto de "pulso" o "parpadeo" en su parte inferior, aparece en la parte superior derecha.
    *   **Sprite 5 (centro):** Un nuevo sprite, más pequeño y con un patrón de colores, aparece en la parte central.
    *   **Sprite 6 (izquierda):** Un nuevo sprite, más pequeño y con un patrón de colores, aparece en la parte izquierda.
*   **Estado:** Los sprites originales han desaparecido y se han reemplazado por tres nuevos sprites en posiciones diferentes.

**Cambios entre imágenes:**

*   Los tres sprites originales (en la parte superior izquierda, superior derecha y inferior derecha) han desaparecido.
*   Tres nuevos sprites (uno grande en la parte superior derecha, uno pequeño en el centro y uno pequeño en la izquierda) han aparecido en nuevas posiciones.
*   El fondo permanece igual en ambas imágenes.
