# EVALUACIÓN DE VISIÓN — 215_asset_tilemap_scroll

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-13T18:34:55.237Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png, frame_004.png (5)
- Secuencia: `out/run/215_asset_tilemap_scroll/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

Las tres imágenes muestran un patrón de líneas diagonales en color morado oscuro sobre un fondo negro. El patrón se compone de líneas paralelas que se extienden verticalmente, formando una textura de rayas diagonales.

**Cambio entre imágenes:**
- En las primeras dos imágenes, el patrón es idéntico: líneas diagonales que se extienden verticalmente.
- En la tercera imagen, el patrón cambia: las líneas diagonales ahora se extienden horizontalmente, formando una textura de rayas diagonales en dirección opuesta.

**Elementos observables:**
- **Patrón:** Líneas diagonales en color morado oscuro.
- **Fondo:** Negro uniforme.
- **Contorno de los elementos:** Los bordes de las líneas son nítidos, sin halos ni artefactos visibles.
- **Posición:** El patrón se repite de forma uniforme en toda la imagen, sin recortes ni elementos superpuestos.
- **Estado del fondo:** El fondo negro permanece uniforme en todas las imágenes, sin cambios visibles.

**Observaciones:**
- No hay elementos que parezcan defectuosos, incoherentes o extraños.
- No hay parpadeos ni movimientos visibles entre las imágenes, ya que se trata de patrones estáticos.
- El cambio entre las imágenes es un cambio de orientación del patrón, no un movimiento de objetos.

**Conclusión:** Las imágenes muestran un patrón de líneas diagonales que cambia de dirección entre la segunda y la tercera imagen, manteniendo la misma textura y color en las primeras dos.
