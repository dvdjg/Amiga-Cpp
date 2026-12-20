# EVALUACIÓN DE VISIÓN — 217_file_mapbundle_stream

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-20T08:31:32.632Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_003.png, frame_007.png, frame_010.png, frame_013.png, frame_016.png, frame_020.png, frame_023.png (8)
- Secuencia: `out/run/217_file_mapbundle_stream/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Análisis de las imágenes en orden temporal:**

**Imagen 1:**
- **Escena:** Vista isométrica de un pueblo o aldea con estilo pixel art.
- **Elementos visibles:**
  - En la parte superior izquierda: una cerca de piedra con arbustos y flores rojas.
  - En el centro: una casa grande de piedra con techo de paja amarilla, ventanas con flores blancas y una puerta de madera. A su izquierda, un poste de madera con una estructura de techo.
  - En la parte inferior: dos bancos de madera, un camino de tierra y una casa más pequeña con techo de paja.
  - En la parte inferior derecha: dos árboles de conífera.
- **Estado:** La escena está completa y sin elementos superpuestos.

**Imagen 2:**
- **Cambios respecto a la imagen 1:**
  - La cámara se ha desplazado ligeramente hacia la derecha y hacia abajo.
  - Se ha revelado una nueva parte de la escena a la derecha de la casa grande: una segunda casa más pequeña con techo de paja y una puerta de madera.
  - Se ha revelado más de la cerca de piedra en la parte superior.
  - La casa grande y los bancos siguen en la misma posición relativa.
- **Estado:** La escena es coherente, sin artefactos visibles.

**Imagen 3:**
- **Cambios respecto a la imagen 2:**
  - La cámara se ha desplazado hacia la derecha y hacia arriba.
  - La casa grande ahora está más a la izquierda del encuadre.
  - Se ha revelado más de la casa pequeña a la derecha, incluyendo su puerta y una ventana.
  - Se ha revelado más de la cerca de piedra en la parte superior.
  - Se ha revelado más de la vegetación en la parte inferior derecha.
- **Estado:** La escena es coherente, sin artefactos visibles.

**Imagen 4:**
- **Cambios respecto a la imagen 3:**
  - La cámara se ha desplazado hacia la derecha y hacia arriba.
  - La casa grande está ahora fuera del encuadre a la izquierda.
  - Se ha revelado más de la casa pequeña a la derecha, incluyendo su puerta y una ventana.
  - Se ha revelado más de la cerca de piedra en la parte superior.
  - Se ha revelado más de la vegetación en la parte inferior derecha.
- **Estado:** La escena es coherente, sin artefactos visibles.

**Conclusión:**
- Las imágenes muestran una secuencia de desplazamiento de la cámara hacia la derecha y hacia arriba, revelando gradualmente más de la escena.
- No hay elementos que parezcan defectuosos, superpuestos o incompletos.
- No hay parpadeos ni artefactos visibles.
- El fondo permanece intacto y coherente en cada imagen.
