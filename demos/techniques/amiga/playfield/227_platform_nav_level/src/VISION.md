# EVALUACIÓN DE VISIÓN — 227_platform_nav_level

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-21T19:52:50.457Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png (4)
- Secuencia: `out/run/227_platform_nav_level/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**

*   **Fondo:** Escena espacial oscura con puntos de luz dispersos que simulan estrellas.
*   **Elementos estáticos:**
    *   **Plataformas:** Dos plataformas horizontales de color azul claro con bordes dentados. La superior está más alta y tiene un bloque amarillo en su centro. La inferior está más baja y es más ancha.
    *   **Bloques:** Un bloque de ladrillo oscuro en el centro, sobre el cual se apoya la plataforma superior. Una pared de ladrillo oscuro en la base, extendiéndose por toda la anchura de la imagen.
    *   **Estructuras verticales:** Dos estructuras amarillas en forma de escalera, una a la izquierda y otra a la derecha.
    *   **Objetos:** Dos diamantes amarillos flotando en el aire, uno a la izquierda y otro a la derecha.
*   **Elementos móviles:**
    *   **Nave principal (azul):** Una nave espacial de color azul claro con detalles blancos y púrpuras, ubicada en el centro de la imagen, justo debajo de la plataforma superior.
    *   **Enemigos (azul y púrpura):** Dos naves enemigas idénticas, de color azul y púrpura, ubicadas a la derecha de la nave principal, cerca de la escalera derecha.
*   **Texto en la parte superior:** "227 PLATFORM NAV LEVEL v1.0.15421 | F165 48.79FPS | NAV A* OBEAR MPEATONHAZ=0".

**Imagen 2:**

*   **Fondo:** Igual que en la imagen 1.
*   **Elementos estáticos:** Todos los elementos estáticos están en la misma posición que en la imagen 1.
*   **Elementos móviles:**
    *   **Nave principal (azul):** La nave ha cambiado de posición. Ahora está más a la izquierda, cerca de la plataforma inferior, y parece estar en movimiento hacia la izquierda.
    *   **Enemigos (azul y púrpura):** Los enemigos han cambiado de posición. Ahora están más a la derecha, cerca de la escalera derecha, y parecen estar en movimiento hacia la derecha.
*   **Texto en la parte superior:** "227 PLATFORM NAV LEVEL v1.0.15421 | F167 49.9FPS | NAV A* ONEWAY MPLAT ON_HAZ=0".

**Cambios entre imágenes:**

*   La nave principal se ha desplazado de la posición central hacia la izquierda.
*   Los enemigos se han desplazado de la posición central hacia la derecha.
*   El texto en la parte superior ha cambiado ligeramente: "OBEAR MPEATONHAZ=0" en la imagen 1 se ha cambiado a "ONEWAY MPLAT ON_HAZ=0" en la imagen 2, y el valor de FPS ha aumentado de 48.79 a 49.9.

**Observaciones:**

*   Los contornos de los objetos son limpios, sin halos ni artefactos visibles.
*   No hay elementos superpuestos ni recortes.
*   El fondo inmediato alrededor de los objetos permanece igual, sin cambios visibles en el fondo.
*   No hay píxeles cortados o colgando en los bordes de los objetos.
*   La imagen parece ser una captura de pantalla de un juego de plataformas espaciales en estilo retro.
