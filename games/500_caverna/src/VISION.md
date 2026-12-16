# EVALUACIÓN DE VISIÓN — 500_caverna

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-14T00:03:34.486Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_002.png, frame_004.png, frame_005.png, frame_007.png (5)
- Secuencia: `out/run/500_caverna/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Análisis de las imágenes en orden temporal:**

**Imagen 1:**
- **Elementos visibles:**
  - **Personaje principal (naranja):** En el centro de la pantalla, sobre el fondo oscuro.
  - **Enemigos:**
    - Dos enemigos rojos (forma de insecto) a la izquierda del personaje.
    - Dos enemigos rosados (forma de cangrejo) a la derecha del personaje.
  - **Obstáculos:**
    - Dos triángulos rojos en la parte superior izquierda.
    - Dos triángulos verdes en la parte superior izquierda, justo debajo de los rojos.
    - Dos triángulos azules en la parte inferior izquierda, sobre el suelo.
  - **Suelo:** Una franja marrón con patrones de puntos verdes y líneas verticales.
  - **Fondo:** Textura de malla oscura con líneas diagonales.
- **Estado del personaje:** Inmóvil.
- **Estado de los enemigos:** Inmóviles.
- **Estado de los obstáculos:** Inmóviles.

**Imagen 2:**
- **Cambios respecto a la imagen 1:**
  - **Enemigos rojos:** Se han movido hacia la izquierda, más cerca del borde izquierdo de la pantalla.
  - **Enemigos rosados:** Se ha reducido a un solo enemigo rosado, que ahora está a la derecha del personaje principal.
  - **Obstáculos:** Los triángulos rojos y verdes en la parte superior izquierda han cambiado de posición: ahora están más a la izquierda y ligeramente más arriba.
  - **Personaje principal:** Inmóvil.
- **Estado del fondo y suelo:** Inalterado.

**Imagen 3:**
- **Cambios respecto a la imagen 2:**
  - **Enemigos rojos:** Se han movido aún más hacia la izquierda, casi al borde izquierdo.
  - **Enemigos rosados:** Se ha reducido a un solo enemigo rosado, que ahora está más a la derecha del personaje principal.
  - **Obstáculos:**
    - Los triángulos rojos y verdes en la parte superior izquierda han cambiado de posición: ahora están más a la izquierda y ligeramente más arriba.
    - Aparece un nuevo triángulo naranja en la parte superior derecha.
  - **Personaje principal:** Inmóvil.
- **Estado del fondo y suelo:** Inalterado.

**Observaciones:**
- **Contornos de los objetos:** Todos los objetos tienen contornos limpios, sin halos ni artefactos visibles.
- **Fondo:** El fondo permanece uniforme y sin alteraciones alrededor de los objetos.
- **Posiciones:** Las posiciones de los objetos son coherentes con su movimiento en el tiempo.
- **Elementos extraños:** No se observan elementos superpuestos, recortes, píxeles cortados o artefactos visibles. La animación es fluida y los objetos se mueven de forma coherente.
