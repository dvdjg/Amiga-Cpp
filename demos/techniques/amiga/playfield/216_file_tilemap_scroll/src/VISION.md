# EVALUACIÓN DE VISIÓN — 216_file_tilemap_scroll

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-19T23:05:41.417Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_002.png, frame_004.png, frame_005.png, frame_007.png (5)
- Secuencia: `out/run/216_file_tilemap_scroll/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**
- **Elementos visibles:** Un edificio de dos pisos de ladrillo marrón con dos ventanas cuadradas de color azul claro y una puerta marrón en la planta baja. A la izquierda del edificio, hay una estructura rectangular de color azul y beige, que parece ser una pared o una puerta de garaje. El suelo es de tierra marrón y está rodeado por un terreno verde con pequeños árboles y flores.
- **Posición y estado:** El edificio está centrado en la parte superior de la imagen. La estructura azul y beige está a la izquierda del edificio. Todo el entorno es estático.

**Imagen 2:**
- **Elementos visibles:** El mismo edificio de ladrillo, ahora sin la estructura azul y beige a su izquierda. El entorno verde y la tierra marrón permanecen igual.
- **Cambio observado:** La estructura azul y beige ha desaparecido. El edificio se ha desplazado ligeramente hacia la izquierda, pero su posición relativa al suelo y al fondo es similar.

**Imagen 3:**
- **Elementos visibles:** Solo se ve la parte izquierda del edificio de ladrillo, incluyendo la puerta y una ventana. El resto del edificio está fuera del encuadre. El entorno verde y la tierra marrón permanecen igual.
- **Cambio observado:** El edificio ha sido recortado o desplazado hacia la izquierda hasta que solo queda una porción visible. La estructura azul y beige ya no está presente.

**Observaciones:**
- **Movimiento y contorno:** No hay objetos que se muevan entre las imágenes. El cambio es un desplazamiento o recorte del edificio, no un movimiento de un objeto.
- **Fondo:** El fondo (tierra y vegetación) permanece igual en todas las imágenes, sin artefactos ni restos de la posición anterior.
- **Elementos extraños:** No hay píxeles cortados, bandas o halos alrededor de los objetos. La transición entre imágenes es limpia, con el edificio desapareciendo gradualmente de la vista.
