# EVALUACIÓN DE VISIÓN — 216_file_tilemap_scroll

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-19T23:41:34.032Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_002.png, frame_004.png, frame_005.png, frame_007.png (5)
- Secuencia: `out/run/216_file_tilemap_scroll/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**
- **Elementos visibles:** Un edificio de dos pisos de ladrillo marrón con dos ventanas cuadradas azules y una puerta oscura en la planta baja. A la izquierda del edificio, hay una estructura rectangular de color azul y beige, que parece ser una pared o una puerta de entrada. El suelo es de tierra marrón y está rodeado por un terreno verde con pequeños árboles y flores.
- **Posición y estado:** El edificio está centrado en la parte superior de la imagen. La estructura azul y beige está a la izquierda del edificio, parcialmente visible.
- **Observaciones:** La imagen tiene un estilo pixelado, típico de videojuegos antiguos. No hay elementos que parezcan defectuosos o incoherentes.

**Imagen 2:**
- **Elementos visibles:** El mismo edificio de dos pisos de ladrillo marrón con dos ventanas cuadradas azules y una puerta oscura en la planta baja. El suelo es de tierra marrón y está rodeado por un terreno verde con pequeños árboles y flores.
- **Posición y estado:** El edificio está centrado en la parte superior de la imagen. La estructura azul y beige que aparecía en la imagen anterior ya no está visible.
- **Observaciones:** La estructura azul y beige ha desaparecido. El resto del entorno permanece igual.

**Imagen 3:**
- **Elementos visibles:** Solo se ve una parte del edificio de ladrillo marrón, específicamente la planta baja con una ventana azul y una puerta oscura. El suelo es de tierra marrón y está rodeado por un terreno verde con pequeños árboles y flores.
- **Posición y estado:** Solo se ve una parte del edificio, que está en la esquina superior izquierda de la imagen. El resto del edificio no está visible.
- **Observaciones:** El edificio ha sido recortado o desplazado hacia la izquierda, dejando solo una parte visible. El resto del entorno permanece igual.

**Cambios entre imágenes:**
- En la imagen 2, la estructura azul y beige desaparece.
- En la imagen 3, el edificio se recorta o desplaza hacia la izquierda, dejando solo una parte visible.

**Elementos que parecen extraños o defectuosos:**
- En la imagen 3, el edificio parece recortado, lo que puede ser un artefacto de la imagen o un cambio intencional en la escena.
