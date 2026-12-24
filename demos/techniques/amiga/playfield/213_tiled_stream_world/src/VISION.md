# EVALUACIÓN DE VISIÓN — 213_tiled_stream_world

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-24T19:37:57.961Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png (4)
- Secuencia: `out/run/213_tiled_stream_world/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Análisis de las imágenes:**

**Imagen 1:**
- **Escena general:** Vista isométrica de un entorno rural en estilo pixel art. Se observa una casa de piedra con techo de paja en la parte superior derecha, y otra casa más pequeña con techo de paja en la parte inferior izquierda.
- **Elementos visibles:**
  - **Casa superior derecha:** Tiene una puerta de madera, ventanas con marcos de madera, y macetas con flores blancas en el alféizar. A su izquierda hay un árbol de conífera y un pequeño jardín con flores rojas y verdes.
  - **Casa inferior izquierda:** Solo se ve la parte superior, con techo de paja y una escalera de madera.
  - **Entorno:** Tierra de color marrón claro, césped verde, árboles y arbustos verdes, y un muro de piedra en la parte superior.
  - **Objetos móviles:** No hay objetos en movimiento. El contorno de todos los elementos es limpio, sin halos ni artefactos visibles. El fondo está completamente cubierto por los elementos gráficos, sin áreas de color uniforme expuestas.

**Imagen 2:**
- **Escena general:** La misma escena, pero con una modificación en la casa superior derecha.
- **Cambio observable:**
  - La puerta de la casa superior derecha está **abierta** en esta imagen, mientras que en la imagen 1 estaba cerrada.
  - El contorno de la puerta y los elementos circundantes es limpio, sin artefactos ni halos.
  - El fondo inmediato alrededor de la puerta está completamente tapado por la imagen de la puerta abierta, sin dejar áreas de color uniforme expuestas.
- **Otros elementos:** Todos los demás elementos (casas, árboles, flores, muros, etc.) permanecen en la misma posición y apariencia que en la imagen 1.

**Conclusión:**
- Las imágenes están en orden temporal, con la imagen 2 mostrando un estado posterior a la imagen 1.
- El único cambio observable es que la puerta de la casa superior derecha pasa de estar cerrada a estar abierta.
- No hay elementos extraños, defectuosos o incoherentes. Todos los contornos son limpios y los fondos están completamente cubiertos por los elementos gráficos.
