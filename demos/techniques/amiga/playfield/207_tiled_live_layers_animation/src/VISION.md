# EVALUACIÓN DE VISIÓN — 207_tiled_live_layers_animation

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-20T09:15:10.636Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_002.png, frame_004.png, frame_005.png, frame_007.png (5)
- Secuencia: `out/run/207_tiled_live_layers_animation/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Análisis de las imágenes:**

**Imagen 1:**
- **Escena:** Vista isométrica de un entorno pixelado, posiblemente un mapa de juego.
- **Elementos visibles:**
  - En la parte superior izquierda: una estructura de madera con un panel rectangular (parece una puerta o un tablero).
  - En el centro: un árbol de conífera verde con tronco y raíces visibles, rodeado de tierra oscura.
  - A la izquierda del árbol: un camino de piedra y tierra, con arbustos verdes y flores blancas.
  - En la parte inferior derecha: una estructura de madera con techo amarillo (parece una casa o cobertizo).
  - En la parte superior derecha: una pila de heno amarillo y una estructura de madera con ventanas.
  - En la parte inferior: una franja negra que ocupa toda la parte inferior de la imagen.
- **Estado del cursor:** Un cursor de ratón blanco apunta hacia el suelo, justo debajo del árbol, en una zona de tierra oscura.

**Imagen 2:**
- **Escena:** Exactamente igual que la imagen 1. No hay cambios visibles en la escena, ni en la posición del cursor.

**Imagen 3:**
- **Escena:** La escena es idéntica a la imagen 1, excepto por el cursor.
- **Cambio observable:**
  - El cursor de ratón blanco ha cambiado de posición. Ahora apunta hacia la estructura de madera con techo amarillo en la parte inferior derecha, específicamente sobre el techo.
- **Estado del fondo:** El fondo inmediatamente alrededor del cursor en la imagen 3 es el mismo que en la imagen 1: el techo amarillo y la pared de piedra de la estructura. No hay artefactos, bandas, halos ni píxeles cortados. El cursor se superpone limpiamente al techo, sin dejar restos de su posición anterior.

**Conclusión:**
- Las imágenes 1 y 2 son idénticas.
- La imagen 3 es una variación de la imagen 1, con el cursor movido a una nueva posición.
- No hay elementos defectuosos, recortes, parpadeos ni artefactos visibles. El cursor se mueve de forma limpia y natural sobre los objetos.
