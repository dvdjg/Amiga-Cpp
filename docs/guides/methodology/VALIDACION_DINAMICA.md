# Validación dinámica cuantitativa + Ollama local

Esta guía define cómo se comprueba que una escena animada **tiene sentido en movimiento** y no solo en capturas estáticas. Nace de un fallo real: en `700_arkanoid` la bola podía quedarse pegada a un muro lateral por un error de subpasos y la pala no desviaba como el Arkanoid original; se lanzó el juego más de veinte veces con capturas, visión y fps verdes, pero ninguna comprobación medía la **trayectoria** de la bola ni la respuesta de la pala. El VLM describía escenas plausibles y los gates estáticos miraban píxeles quietos; el defecto solo apareció cuando el usuario lo vio jugando.

## 1. Regla obligatoria para demos y juegos animados

Toda demo o juego con elementos en movimiento debe declarar su contrato dinámico en `vision-dynamics.json` y pasar la auditoría `tools/analyze/motion-audit.mjs` **antes** de darse por VERIFICADO. El contrato no es un asset de trayectoria grabada ni una excepción de 700: es una declaración pequeña y reusable de qué entidades deben moverse y qué fenómenos deben cumplir (recorrido, rebote, no atasco, no saltos), aplicable a cualquier juego o efecto futuro.

La validación tiene tres capas y las tres son necesarias:

1. **Cuantitativa determinista (obligatoria):** `motion-audit.mjs` mide diferencias entre frames y sigue entidades por color conectado; falla si la secuencia está congelada, duplicada, con saltos, con una entidad quieta más de lo permitido, pegada a un borde o sin el rebote exigido.
2. **Semántica local con Ollama (obligatoria para demos animadas):** el mismo tool compone una hoja de contacto compacta y hace **una** llamada al modelo de visión local (`qwen3-vl:8b-instruct-q8_0` por defecto) pidiendo un JSON corto (`escena_animada`, `movimiento_coherente`, `objetos_atascados`, `saltos_o_parpadeos`, `rebote_o_cambio_direccion`, `entidades`, `motivo`). Es local y gratuito; no se gasta ningún token de nube para estas comprobaciones. Con `--require-vlm` un veredicto sospechoso o inválido hace fallar la auditoría.
3. **Inspección del agente y contraste con `INTENT.md`:** el agente mira la secuencia/montaje (pase C) y confirma que lo que se mueve y cómo se mueve coincide con la intención; una anomalía de contenido sigue siendo bloqueante hasta confirmarla o refutarla.

Regla de interpretación: el **fallo determinista bloquea siempre**; el VLM es un filtro de sospecha, pero en dinámica también es bloqueante si no se ha revisado. Si el VLM señala un atasco falso, se corrige el spec/selector o la hoja de contacto, no se ignora sin más. Si el VLM no ve un fallo que el tracker sí detecta, manda el tracker.

## 2. `vision-dynamics.json`: qué declara una demo

El spec vive en la carpeta de la demo/juego (junto a `vision-regions.json` si existe). Ejemplo real de 700: [`games/700_arkanoid/vision-dynamics.json`](../../../games/700_arkanoid/vision-dynamics.json). Esquema completo en la cabecera de [`tools/analyze/motion-audit.mjs`](../../../tools/analyze/motion-audit.mjs):

```json
{
  "content": { "x": 76, "y": 36, "scale": 2, "width": 320, "height": 256 },
  "diff_threshold": 24,
  "min_frames": 4,
  "require_motion": true,
  "max_duplicate_pairs": 0,
  "min_changed_pairs": 3,
  "min_changed_ratio": 0.0001,
  "tracks": [{
    "name": "ball",
    "colors": ["#ddeeff", "#ffddaa", "#aa8844"],
    "tolerance": 8,
    "roi": [12, 24, 296, 196],
    "min_pixels": 12,
    "max_pixels": 300,
    "max_bbox": 12,
    "pick": "nearest",
    "expect": {
      "min_visible_frames": 4,
      "min_total_travel_px": 20,
      "max_step_px": 80,
      "stuck_px": 1.0,
      "max_stuck_frames": 2,
      "edge": { "left": 30, "right": 290, "max_consecutive": 2 },
      "bounces": [{ "axis": "x", "side": "any", "left": 30, "right": 290, "min_reversal_px": 4, "min_count": 1 }]
    }
  }],
  "ollama": {
    "expect": "qué debe verse y moverse, en una frase",
    "expect_bounce": false
  }
}
```

Claves que importan al escribir el spec:

- `content` es el encuadre del framebuffer Amiga dentro del PNG (origen y escala) igual que en `vision-regions.json`; las coordenadas de `roi`, `edge` y `bounces` son píxeles de juego.
- `capture` (opcional) le dice a `tools/test-regression.sh` cómo capturar la secuencia para este spec: `{ "wait_ms", "settle_ms", "frames", "interval_ms", "joy", "joy_through", "extra_args" }`. Así `--demo` puede repetir la auditoría sin argumentos ad-hoc por demo.
- `scroll` (opcional) mide **movimiento global** por correlación de bloques en un `roi` y exige desplazamiento mínimo y dirección (`left`/`right`/`up`/`down`/`any`) en al menos `min_moving_pairs` pares. Es la vía cuantitativa para demos de scroll sin una entidad discreta; ejemplo en `228_parallax_stage/vision-dynamics.json`.
- `allow_no_tracks: true` declara que la demo se valida con métricas globales (`diff`/`scroll`) + VLM local sin track por color (plataformas, cuevas, escenas con muchos sprites pequeños que comparten paleta; ejemplos `227_platform_nav_level` y `500_caverna`). No es una exención de la auditoría: el diff global y el VLM siguen siendo obligatorios.
- `tracks[].background` / `background_bands` + `band_height` cambian el selector de color por **máscara contra fondo** (píxel distinto del fondo esperado en su banda), útil para elementos multicolor como la pala de 700. Se combina con `min_width`/`max_width`/`min_height`/`max_height` y `min_pixels`/`max_pixels` para quedarse con la pala y no con la bola u otros objetos. En 700 la pala se trackea en `roi=[12,224,296,8]` con fondo `#112233` y se le exige visibilidad, recorrido, no atasco, salto máximo y ancho 24..56 px (`min_width_px`/`max_width_px` en `expect`).
- `colors` debe incluir **todos** los colores del elemento a seguir en sus distintos frames de animación o fases de paleta. En 700 la bola alterna núcleo blanco (`#ddeeff`) y amarillo (`#ffddaa`) y usa `#aa8844` en el otro frame; mirar solo un color deja sin detección la mitad de las capturas. Evita colores compartidos con HUD/ladrillos/fondo; si un color aparece en varios elementos, acota `roi`, `min_pixels`/`max_pixels`, `max_bbox` y usa `pick: "nearest"` con `max_jump_px` (el tool ya usa `expect.max_step_px` como distancia máxima de asociación).
- `pick: "nearest"` sigue al elemento más cercano a la observación anterior y rechaza asociaciones más lejanas que `max_jump_px`; así un destello o una estrella decorativa no suplanta a la bola cuando una captura la pierde.
- `edge` detecta el fallo clásico de “bola pegada al muro”: si permanece `max_consecutive` muestras o más en la franja del borde, falla. `bounces` exige un pico de borde con entrada y salida de al menos `min_reversal_px`; admite mesetas de 2 muestras si la cadencia de captura coincide con el contacto.
- `max_stuck_frames` admite pausas legítimas (bola en la pala antes de lanzar, power-up); para una captura de transición con varios frames de bola apoyada hay que declararlo en su spec (`vision-dynamics-level.json` permite 4). No se relaja sin motivo.
- `min_max_changed_ratio` (opcional) exige que algún par de frames cambie mucho (transición de nivel, cambio de escena); `max_duplicate_pairs` permite pares idénticos cuando la escena tiene fases estáticas legítimas.
- `ollama.expect` es la frase corta de intención para el modelo local; `expect_bounce` activa la exigencia semántica de rebote.

Para una demo estática deliberada se declara `{"require_motion": false}`; no se puede omitir el fichero (el gate `demo-dynamics` lo pide).

## 3. Cómo se ejecuta

```bash
# Sobre la secuencia capturada por run-demo / analyze-sequence:
node tools/analyze/motion-audit.mjs out/run/700_arkanoid/A500_release/sequence \
  --spec games/700_arkanoid/vision-dynamics.json --ollama --require-vlm

# Auditoría determinista sola (rápida, sin modelo):
node tools/analyze/motion-audit.mjs <dir_seq> --spec <vision-dynamics.json>

# Secuencia normal de 700 (dinámica + regiones + visión canónica):
bash games/700_arkanoid/analyze-sequence.sh games/700_arkanoid --config A500_release --no-build

# Capturas dirigidas de rebote o transición (incluyen su propio spec y auditoría):
node games/700_arkanoid/src/directed_capture.mjs --goal wall --side right --timeout-s 120
node games/700_arkanoid/src/directed_capture.mjs --goal level --timeout-s 260
```

Salidas: `motion-audit.json` (medidas y posiciones), `motion-vlm.md` (prompt y respuesta cruda) y `motion-sheet.png` (hoja usada por el VLM) junto a la secuencia. El tool imprime una línea `[motion-audit] PASS|FAIL ...`; el pipeline la muestra sin volcar el JSON completo para gastar pocos tokens de contexto. El detector tiene selftest sintético: `node tools/check/motion-audit-selftest.mjs` (rebote con reversión = PASS; bola pegada al borde y escena estática = FAIL) y se ejecuta en `tools/run-host-tests.sh`.

## 4. Integración en el pipeline (no repetir el fallo)

- **Gate de contrato:** `node tools/check/demo-dynamics.mjs` (en `tools/run-host-tests.sh`) exige `vision-dynamics.json` a toda demo/juego nuevo. Las 178 demos/juegos históricos sin spec están en `tools/check/demo-dynamics-baseline.txt`; el baseline **solo puede encoger**. Un directorio nuevo sin spec falla con el mensaje de esta guía.
- **Secuencia normal:** `games/700_arkanoid/analyze-sequence.sh` ejecuta `motion-audit --ollama --require-vlm` antes de `scene-regions` y de `vision-final`. `tools/analyze/analyze-frame-sequence.sh` autodetecta `vision-dynamics.json` por `demo_id` (como hace con `vision-regions.json`); `MOTION_OLLAMA=0` solo para depuración local sin Ollama.
- **Regresión:** `tools/test-regression.sh --demo <ruta>` captura la secuencia con el bloque `capture` del spec sobre la config construida y ejecuta `motion-audit --ollama --require-vlm`; la columna `Dynamics` del informe es `ok`/`fail` y un fallo tumba la regresión de esa demo. Sirve igual para demos con `analyze-sequence.sh` y para las que no lo tienen.
- **Secuencias dirigidas:** `directed_capture.mjs` ejecuta al final la auditoría con `vision-dynamics-wall.json` / `vision-dynamics-level.json` (y `vision-dynamics-powerup.json` si existe) y falla el objetivo si la dinámica no pasa, aunque el detector de eventos sí lo haya visto.
- **Evidencia:** el `VALIDATION.md` de la demo resume el resultado (`PASS`, métricas de `motion-audit` y veredicto VLM) y enlaza los ficheros de la última pasada; no se copian crudos largos al documento.

## 5. Qué mirar si falla

1. **Congelado/duplicado:** ¿se capturó antes de `READY` o durante una pausa? Ajusta `wait-ms`/frames; no subas `max_duplicate_pairs` sin justificar.
2. **Entidad no visible o viaja a un decorado:** revisa colores de todos los frames, ROI y tamaños; imprime componentes con un probe o mira la hoja de contacto. Un tracker que salta a una estrella fija da “atasco” falso.
3. **Atasco real en borde:** confirma con las posiciones de `motion-audit.json` y el frame; si es un fallo de física, sonda mínima y test/regresión (caso 700: subpasos con velocidad vieja → 4 flips y bola pegada al muro; se corrigió recalculando el delta por subpaso).
4. **Sin rebote:** el elemento puede no acercarse lo suficiente al borde en la ventana capturada; amplía la captura o usa `directed_capture` con `--goal wall --side left|right`. No bajes `min_reversal_px` para maquillar.
5. **VLM discrepa:** puede alucinar un objeto o una dirección; enseña la hoja de contacto, prueba otra ventana de frames o usa `ollama stop <modelo>` si degenera. Si el determinista y los frames muestran movimiento correcto, corrige el prompt/hoja y repite; si el VLM ve un atasco que el tracker no mide, añade una regla al spec antes de darlo por bueno.

## 6. Alcance y límites

El tracker por color es ligero y determinista, pero **no hace oclusión ni asociación por forma**: si dos entidades comparten color y tamaño conviene darles ROIs distintas o colores únicos (la guía de diseño de demos ya pide al menos un elemento de color único con trayectoria observable). El VLM local ve una hoja de contacto reducida: sirve para coherencia global y presencia, no para medir píxeles. Una secuencia de 4-8 frames a 150 ms puede saltarse un rebote entre muestras; para eventos concretos se usa `directed_capture` que coloca la ventana alrededor del evento y captura el antes/después. La auditoría no sustituye `measure-fps`, `flicker-check`, `scene-regions` ni la revisión visual del marco completo: son gates independientes.

Ver [DEMO_VISUAL_DEBUG.md](DEMO_VISUAL_DEBUG.md) (protocolo general de visión y prompts), [PROCEDIMIENTO_DEMOS_Y_JUEGOS.md](PROCEDIMIENTO_DEMOS_Y_JUEGOS.md) (fases F0-F5) y [demo-docs / demo-dynamics](../../../tools/check/).
