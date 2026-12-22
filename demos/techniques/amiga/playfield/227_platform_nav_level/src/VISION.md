# EVALUACIÓN DE VISIÓN — 227_platform_nav_level

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-22T00:45:51.982Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png (4)
- Secuencia: `out/run/227_platform_nav_level/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**

*   **Escena general:** Un nivel de plataforma en un entorno espacial, con fondo negro y estrellas dispersas.
*   **Personaje principal (nave):** Una nave espacial de color azul claro con detalles blancos y púrpuras, ubicada en el centro superior de la imagen. Está en movimiento hacia la derecha.
*   **Elementos del nivel:**
    *   **Plataformas:** Hay varias plataformas horizontales de color azul claro. Una está en la parte inferior, otra más arriba y a la derecha, y una tercera más arriba y a la izquierda.
    *   **Escaleras:** Dos escaleras amarillas verticales, una a la izquierda y otra a la derecha de la imagen.
    *   **Bloques:** Dos bloques cuadrados amarillos con un borde azul, situados en la parte inferior, a la izquierda y a la derecha de la plataforma principal.
    *   **Bloque de pared:** Un bloque de pared de color gris oscuro, con un patrón de cuadrícula, está en el centro de la plataforma inferior.
    *   **Elemento de peligro:** Un pequeño bloque con rayas amarillas y negras, situado en la plataforma inferior, a la derecha del bloque de pared.
*   **Texto en la parte superior:** "227 PLATFORM NAV LEVEL v1.0.15443 | F05 49.2FPS | AUTO C2/B B0 SFX0/2 N2 MX08".

**Imagen 2:**

*   **Escena general:** La misma escena, pero con el personaje y los elementos reubicados.
*   **Personaje principal (nave):** La nave ha avanzado hacia la derecha y ahora está posicionada sobre una escalera amarilla central, más cerca de la parte superior de la imagen.
*   **Elementos del nivel:**
    *   **Plataformas:** La plataforma inferior sigue en la misma posición. Las plataformas superiores han cambiado de posición: la que estaba a la izquierda ahora está más a la derecha, y la que estaba a la derecha ahora está más a la izquierda.
    *   **Escaleras:** Las escaleras amarillas ahora están en posiciones diferentes. La escalera de la izquierda ha desplazado su posición hacia la derecha, y la escalera de la derecha ha desplazado su posición hacia la izquierda.
    *   **Bloques:** Los bloques amarillos y el bloque de pared permanecen en la misma posición relativa a la plataforma inferior.
    *   **Elemento de peligro:** El bloque con rayas amarillas y negras también ha cambiado de posición, ahora está más a la derecha de la plataforma inferior.
*   **Texto en la parte superior:** "227 PLATFORM NAV LEVEL v1.0.15443 | F145 49.9FPS | AUTO C2/B B0 SFX0/2 N2 MX178".

**Cambios entre imágenes:**

*   **Posición del personaje:** La nave se ha movido hacia la derecha y ahora está sobre una escalera.
*   **Posición de las plataformas:** Las plataformas superiores han cambiado de posición, creando un nuevo patrón de obstáculos.
*   **Posición de las escaleras:** Las escaleras amarillas han cambiado de posición, desplazándose hacia el centro.
*   **Posición del bloque de peligro:** El bloque con rayas amarillas y negras ha cambiado de posición.
*   **Texto en la parte superior:** El valor de "F" ha cambiado de "F05" a "F145", y el valor de "MX" ha cambiado de "MX08" a "MX178", lo que indica que el juego ha avanzado en el tiempo.

**Observaciones:**

*   **Contorno de los objetos:** Los contornos de los objetos son limpios y no presentan bandas, halos ni píxeles cortados.
*   **Fondo:** El fondo se mantiene uniforme y no hay artefactos visibles.
*   **Elementos superpuestos:** No hay elementos superpuestos.
*   **Posiciones raras:** Las posiciones de los elementos cambian de forma coherente con el movimiento del personaje, lo que sugiere que es un nivel de juego en curso.
