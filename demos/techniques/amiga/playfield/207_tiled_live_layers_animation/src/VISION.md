# EVALUACIÓN DE VISIÓN — 207_tiled_live_layers_animation

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-11-02T22:19:57.619Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_003.png, frame_006.png, frame_008.png, frame_011.png (5)
- Secuencia: `out/run/207_tiled_live_layers_animation/A500_debug/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**
- **Escena:** Vista isométrica de un entorno pixelado, posiblemente un mapa de juego.
- **Elementos visibles:**
  - En la parte superior izquierda, un banco de madera con un cartel.
  - Un camino de tierra marrón que cruza la escena.
  - Un árbol de pino verde en el centro-derecha, sobre un círculo de tierra oscura.
  - Un pequeño arbusto verde a la izquierda del camino.
  - Un grupo de flores blancas en el suelo.
  - En la parte inferior derecha, una estructura de madera con techo de paja (posiblemente un cobertizo o casa).
  - En la parte superior derecha, un montón de paja y una caja de madera.
  - En la parte inferior izquierda, un pequeño arbusto verde.
- **Estado:** La escena está completa y sin elementos superpuestos. No hay objetos en movimiento.

**Imagen 2:**
- **Cambio principal:** La cámara se ha desplazado hacia arriba y a la derecha, mostrando una nueva porción del mapa.
- **Elementos nuevos/visibles:**
  - La estructura de madera con techo de paja ahora está más a la derecha y ocupa la parte inferior derecha de la imagen.
  - Se ve una casa de madera con techo de paja y una ventana, a la derecha de la estructura anterior.
  - Un poste con una bandera morada aparece en la esquina superior derecha.
  - Se ven más árboles y arbustos, incluyendo uno con forma de cono a la izquierda.
  - Se observa una pequeña ventana azul en la parte superior izquierda.
- **Estado:** La escena es coherente con la primera imagen, pero el enfoque ha cambiado. No hay objetos en movimiento.

**Imagen 3:**
- **Cambio principal:** La cámara se ha desplazado hacia la izquierda y hacia abajo, mostrando una nueva porción del mapa.
- **Elementos nuevos/visibles:**
  - Una gran extensión de agua azul aparece en la parte inferior.
  - Un tronco de árbol (stump) está en el centro.
  - Un camino de piedra y tierra rodea el tronco.
  - Se ven más arbustos verdes y flores rojas.
  - En la parte superior izquierda, se ve una ventana azul y un montón de paja.
  - En la parte superior derecha, se ve una casa de madera con techo de paja y una ventana.
  - Un poste con una bandera morada está en la esquina superior derecha.
- **Estado:** La escena es coherente con las imágenes anteriores, pero el enfoque ha cambiado. No hay objetos en movimiento.

**Observaciones:**
- **Consistencia:** Las tres imágenes muestran una misma escena de mapa, pero con diferentes enfoques (camara desplazada). No hay elementos que parezcan defectuosos, recortados o con artefactos visibles.
- **Objetos en movimiento:** No hay objetos en movimiento en ninguna de las imágenes.
- **Contornos y fondo:** Todos los objetos tienen contornos limpios y no hay bandas, halos ni píxeles cortados. El fondo inmediatamente alrededor de los objetos se ve igual que cuando no están encima, o están tapando un rectángulo de color uniforme (en este caso, el suelo o el agua).
