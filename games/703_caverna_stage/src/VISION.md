# EVALUACIÓN DE VISIÓN — 703_caverna_stage

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-28T23:05:17.345Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png, frame_004.png, frame_005.png (6)
- Secuencia: `out/run/703_caverna_stage/A500_release/live_sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**
- **Fondo:** Un cielo oscuro con un patrón de cuadrícula diagonal. Una franja de tierra marrón con una línea verde en la parte superior. Debajo, una capa de tierra más oscura con puntos verdes dispersos.
- **Objeto:** Un poste azul y blanco, de forma cilíndrica, con tres anillos blancos, situado en la esquina superior derecha, sobre la tierra.

**Imagen 2:**
- **Fondo:** Igual que en la imagen 1.
- **Objetos nuevos:**
  - Dos postes idénticos al anterior, ahora en el centro-derecha.
  - Tres pequeñas estructuras triangulares azules, situadas entre los postes.
  - Un bloque de tierra marrón elevado, a la izquierda de los postes, que parece ser una plataforma o obstáculo.

**Imagen 3:**
- **Fondo:** Igual que en la imagen 1.
- **Objetos nuevos:**
  - Dos postes idénticos al anterior, ahora en el centro-izquierda.
  - Tres pequeñas estructuras triangulares azules, situadas entre los postes.
  - Un bloque de tierra marrón elevado, a la derecha de los postes, que parece ser una plataforma o obstáculo.

**Cambios entre imágenes:**
- La posición de los postes y las estructuras triangulares cambia entre las imágenes.
- La posición de los bloques de tierra elevados también cambia.
- No hay elementos superpuestos ni artefactos visibles. Los contornos de los objetos son limpios y no presentan halos ni píxeles cortados. El fondo permanece igual en las áreas no cubiertas por los objetos.
