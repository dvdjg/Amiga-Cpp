# EVALUACIÓN DE VISIÓN — 226_hw_sprite_shmup_showcase

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-21T00:07:55.966Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png (4)
- Secuencia: `out/run/226_hw_sprite_shmup_showcase/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**
- **Fondo:** Espacio profundo azul oscuro con un patrón de puntos (halftone) que crea una sensación de profundidad. Dispersas por todo el fondo hay estrellas blancas de tamaño variable.
- **Objetos en movimiento:**
  - En la parte superior izquierda, un sprite de nave espacial de diseño futurista, con forma de "T" invertido y colores azules y morados. Está orientado hacia la derecha.
  - En la parte inferior izquierda, un sprite de nave espacial más pequeña, de color azul claro, con forma de cohete. Está orientado hacia arriba.
  - En la parte inferior derecha, otro sprite de nave espacial idéntico al de la izquierda, también orientado hacia arriba.
  - En la parte superior derecha, un sprite de nave espacial similar al de la izquierda, orientado hacia la izquierda.
  - En el centro, dos proyectiles rectangulares rojos, uno más alto y otro más bajo, ambos apuntando hacia abajo.
- **Texto en la parte superior:** "226 HW SPRITE SHOWCASE v1.0.15400 | F144 49.9FPS | HWSPR 0CH".

**Imagen 2:**
- **Fondo:** Igual que en la imagen 1.
- **Objetos en movimiento:**
  - La nave de la parte superior izquierda ha cambiado de posición: ahora está más a la derecha, cerca del centro superior, y su orientación es hacia la derecha.
  - La nave de la parte inferior izquierda ha cambiado de posición: ahora está más a la izquierda, cerca del centro izquierdo, y su orientación es hacia arriba.
  - La nave de la parte inferior derecha ha cambiado de posición: ahora está más a la derecha, cerca del centro derecho, y su orientación es hacia arriba.
  - La nave de la parte superior derecha ha cambiado de posición: ahora está más a la izquierda, cerca del centro superior derecho, y su orientación es hacia la izquierda.
  - Los dos proyectiles rojos han cambiado de posición: ahora están más centrados, uno más alto y otro más bajo, ambos apuntando hacia abajo.
- **Texto en la parte superior:** "226 HW SPRITE SHOWCASE v1.0.15400 | F145 49.3FPS | HWSPR 0CH".

**Cambios entre imágenes:**
- Las naves y los proyectiles se han desplazado ligeramente en sus respectivas direcciones.
- El texto en la parte superior cambia el valor de "F" (de F144 a F145) y el valor de "HWSPR" (de 0CH a 0CH, pero el valor numérico cambia de 0 a 0, lo que parece un error o una actualización de estado).

**Observaciones:**
- Los sprites de las naves tienen contornos limpios, sin halos ni artefactos visibles.
- El fondo se mantiene uniforme y no hay artefactos ni restos de posiciones anteriores.
- No hay elementos superpuestos ni incompletos.
- El texto en la parte superior parece ser información de estado del programa, que cambia entre las imágenes.
