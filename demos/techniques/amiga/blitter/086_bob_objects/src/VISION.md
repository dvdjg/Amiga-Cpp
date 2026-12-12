# EVALUACIÓN DE VISIÓN — 086_bob_objects

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-12T20:24:27.757Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png, frame_004.png, frame_005.png (6)
- Secuencia: `out/run/086_bob_objects/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Descripción de las imágenes en orden temporal:**

**Imagen 1:**
- **Fondo:** Cielo con bandas horizontales de color que van del azul oscuro (arriba) al rojo/anaranjado (abajo). Suelo naranja en la base.
- **Elementos fijos:**
  - Un terreno verde rectangular en la parte inferior.
  - Tres montañas triangulares marrones sobre el terreno.
  - Una línea de postes marrones verticales, uno entre cada montaña y dos más a los extremos.
- **Elementos móviles (en el cielo, de izquierda a derecha):**
  - Un objeto rojo (casi completamente visible, con una parte cortada por la izquierda).
  - Un objeto verde (completamente visible).
  - Un objeto cian (completamente visible).
  - Un objeto amarillo (completamente visible).
  - Un objeto blanco (completamente visible).
  - Un objeto naranja (completamente visible, en la esquina superior derecha).
- **Observaciones:** Todos los objetos tienen contornos limpios, sin halos ni píxeles cortados. El fondo detrás de cada objeto es el cielo con bandas, sin artefactos.

**Imagen 2:**
- **Fondo y elementos fijos:** Igual que en la imagen 1.
- **Cambio en los objetos móviles:**
  - El objeto rojo ha cambiado de posición: ahora está más a la izquierda, y su contorno es limpio.
  - El objeto cian ha cambiado de posición: ahora está más a la izquierda, y su contorno es limpio.
  - El objeto amarillo ha cambiado de posición: ahora está más a la izquierda, y su contorno es limpio.
  - El objeto blanco ha cambiado de posición: ahora está más a la izquierda, y su contorno es limpio.
  - El objeto naranja y el objeto verde permanecen en la misma posición que en la imagen 1.
- **Observaciones:** Todos los objetos tienen contornos limpios, sin halos ni píxeles cortados. El fondo detrás de cada objeto es el cielo con bandas, sin artefactos.

**Imagen 3:**
- **Fondo y elementos fijos:** Igual que en la imagen 1.
- **Cambio en los objetos móviles:**
  - El objeto rojo ha cambiado de posición: ahora está más a la izquierda, y su contorno es limpio.
  - El objeto verde ha cambiado de posición: ahora está más a la izquierda, y su contorno es limpio.
  - El objeto amarillo ha cambiado de posición: ahora está más a la izquierda, y su contorno es limpio.
  - El objeto blanco ha cambiado de posición: ahora está más a la izquierda, y su contorno es limpio.
  - El objeto naranja y el objeto cian permanecen en la misma posición que en la imagen 1.
- **Observaciones:** Todos los objetos tienen contornos limpios, sin halos ni píxeles cortados. El fondo detrás de cada objeto es el cielo con bandas, sin artefactos.

**Resumen de cambios:**
- En cada imagen, los objetos móviles se desplazan hacia la izquierda en comparación con la imagen anterior.
- El objeto rojo, verde, amarillo y blanco se mueven en conjunto hacia la izquierda en cada paso.
- El objeto naranja y el objeto cian permanecen fijos en la imagen 3.
- Todos los objetos tienen contornos limpios y no hay artefactos visibles.
