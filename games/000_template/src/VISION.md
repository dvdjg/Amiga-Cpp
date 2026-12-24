# EVALUACIÓN DE VISIÓN — 000_template

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-24T14:31:22.492Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png (4)
- Secuencia: `out/run/000_template/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

Las dos imágenes son idénticas.

**Descripción de los elementos gráficos:**

*   **Fondo:** Un rectángulo de color azul intenso que ocupa toda la imagen.
*   **Objeto central:** Un rectángulo horizontal de color verde brillante, centrado horizontalmente en la imagen. Está situado en la mitad superior del área visible.
*   **Texto inferior:** En la esquina inferior izquierda, hay una línea de texto en color blanco que dice: `TEMPLATE v1.0.16220 F 0`.

**Análisis de cambios y artefactos:**

*   **Cambios entre imágenes:** No hay ningún cambio. Las dos imágenes son exactamente iguales.
*   **Elementos extraños o defectuosos:** No se observan artefactos, parpadeos, recortes, píxeles cortados, bandas o halos alrededor de los objetos. Los contornos de los rectángulos son limpios y completos. El fondo inmediatamente alrededor de los objetos es uniforme y no muestra restos de posiciones anteriores. No hay elementos superpuestos ni incompletos.

**Conclusión:**

La imagen muestra una pantalla estática con un fondo azul, un rectángulo verde en el centro y texto en la esquina inferior izquierda. No hay movimiento ni cambio entre las dos imágenes proporcionadas.
