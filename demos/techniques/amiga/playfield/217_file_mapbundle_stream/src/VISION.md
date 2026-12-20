# EVALUACIÓN DE VISIÓN — 217_file_mapbundle_stream

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-20T09:16:27.770Z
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
- **Escena:** Vista isométrica de un pueblo o aldea con estilo pixel art. Se observa una casa principal de piedra con techo de paja, ventanas con macetas de flores y una puerta de madera. Alrededor hay árboles, arbustos, caminos de tierra y otras estructuras más pequeñas.
- **Elementos destacados:**
  - En la parte superior izquierda, hay un área con un muro de piedra y un árbol grande.
  - En la parte inferior, se ven dos bancos de madera y un camino de tierra.
  - En la parte inferior izquierda, se ve una pequeña estructura con techo de paja.
- **Estado del render:** La imagen muestra un render completo y sin artefactos visibles. No hay elementos superpuestos ni recortes.

**Imagen 2:**
- **Cambios respecto a la imagen 1:**
  - La cámara se ha desplazado ligeramente hacia la derecha y hacia abajo.
  - Se ha revelado más de la casa principal y se ha mostrado una parte de la casa a la derecha, que en la imagen 1 estaba parcialmente oculta.
  - Se ha revelado un árbol grande a la derecha de la casa principal.
  - La parte inferior izquierda de la imagen 1 (con la pequeña estructura) ya no está visible.
- **Estado del render:** La imagen es clara, sin artefactos visibles. No hay elementos superpuestos ni recortes.

**Imagen 3:**
- **Cambios respecto a la imagen 2:**
  - La cámara se ha desplazado hacia la derecha y hacia arriba.
  - Se ha revelado una nueva área a la derecha, que incluye una casa más pequeña con techo de paja y un muro de piedra.
  - Se ha revelado un área de agua azul en la parte superior derecha.
  - La casa principal y los bancos de la parte inferior siguen siendo visibles, pero ahora están más a la izquierda de la composición.
- **Estado del render:** La imagen es clara, sin artefactos visibles. No hay elementos superpuestos ni recortes.

**Imagen 4:**
- **Cambios respecto a la imagen 3:**
  - La cámara se ha desplazado ligeramente hacia la izquierda y hacia abajo.
  - Se ha revelado más de la casa principal y se ha mostrado una parte de la casa a la derecha, que en la imagen 3 estaba parcialmente oculta.
  - Se ha revelado un árbol grande a la derecha de la casa principal.
  - La parte inferior izquierda de la imagen 3 (con la pequeña estructura) ya no está visible.
- **Estado del render:** La imagen es clara, sin artefactos visibles. No hay elementos superpuestos ni recortes.

**Conclusión:**
- Las imágenes muestran una secuencia de desplazamiento de la cámara en una escena de un pueblo pixel art.
- No hay artefactos visibles, elementos superpuestos ni recortes.
- Los objetos tienen contornos limpios y no hay bandas o halos alrededor de ellos.
- El fondo inmediatamente alrededor de los objetos se mantiene igual, sin evidencia de que los objetos los tapen con un rectángulo de color uniforme.
- La secuencia parece ser una animación de desplazamiento de cámara, no un cambio de escena o un render defectuoso.
