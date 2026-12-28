# EVALUACIÓN DE VISIÓN — 000_template

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-28T11:33:38.761Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png (4)
- Secuencia: `out/run/000_template/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**
- **Fondo:** Un rectángulo azul sólido que ocupa toda la pantalla.
- **Elemento central:** Un rectángulo verde sólido, horizontal, centrado en la pantalla. Su contorno es limpio, sin halos ni artefactos. El fondo inmediatamente alrededor es el azul uniforme.
- **Texto inferior:** La palabra "TEMPLATE" en letras mayúsculas blancas, ubicada en la esquina inferior izquierda.

**Imagen 2:**
- **Fondo:** Igual que en la imagen 1, un rectángulo azul sólido.
- **Elemento central:** El rectángulo verde está en la misma posición, contorno limpio, sin artefactos, y el fondo alrededor es azul uniforme.
- **Texto superior:** Aparece una línea de texto en la esquina superior izquierda: "TEMPLATE v1.0.16700 | F60 49.3FPS". El texto es blanco y está superpuesto sobre el fondo azul.
- **Texto inferior:** La palabra "TEMPLATE" en la esquina inferior izquierda permanece igual.

**Cambios entre imágenes:**
- Se añade un texto en la esquina superior izquierda en la segunda imagen.
- No hay cambios en la posición, forma ni apariencia del rectángulo verde central.
- No hay parpadeos, recortes ni artefactos visibles en ninguna parte de las imágenes.
