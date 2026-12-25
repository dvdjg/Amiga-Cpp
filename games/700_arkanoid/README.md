# 700 Arkanoid — juego de referencia de la API de juego 2D v1

Juego clásico single-screen para Amiga 500/OCS (320×256 PAL, 50 Hz, 5 planos) que sirve como consumidor de referencia del contrato de nivel D (`eng/api/game_api.hpp`). Se ve como una demo de Amiga (gradiente y zonas de color por Copper, ladrillos y BOBs con Blitter, paleta de época, música y SFX) y ejercita el contrato completo: escenas título→juego→game over→título, input de ratón y pad, física con ángulo por punto de impacto, tiles destructibles, power-up, HUD, audio por nombre y assets por manifiesto.

## Estado

- **R0 (completado en este hilo)**: `src/INTENT.md` (intención canónica), inventario de assets con procedencia/licencia y pipeline (`assets/README.md`), manifiesto borrador `src/assets.manifest.json` + cabecera generada `src/assets.manifest.hpp`, plan de niveles/reglas y casos de prueba (este README), fila en `games/README.md` y huecos de contrato anotados en `out/coordination/api_v1/GAPS.md`. No hay código de juego todavía: R1 arranca tras G0 (spec y `game_api.hpp` congelados por H0).
- **R1 (pendiente, tras G0)**: vertical slice con solo `#include <eng/api/game_api.hpp>`: título→juego con paddle, bola, nivel 1, vidas, puntuación, HUD, audio por nombre y game over; build/run/analyze verdes; 60 s jugables con input automatizado; 49 fps PASS estable; `VISION.md` de secuencia; `api-contract` verde.
- **R2 (pendiente)**: 3 niveles, power-up, música + SFX completos, efectos Copper/Blitter pulidos, título presentable, game over/restart, `VALIDATION.md` y carga real en AmigaDOS sin error 103.

## Controles

- **Ratón**: mueve el paddle en horizontal con posición absoluta acotada al campo (`input.mouse`); el botón izquierdo equivale a fuego (empezar partida, lanzar la bola, volver al título).
- **Pad/joystick (puerto 2)**: izquierda/derecha mueven el paddle 4 px/frame; el botón de fuego lanza la bola, inicia la partida y confirma game over/título.
- **Teclado**: sin controles de juego; el overlay de depuración del host no consume input del juego.

## Estructura

```text
games/700_arkanoid/
├── README.md                     → este fichero: reglas, niveles, pruebas, búsqueda previa
├── assets/
│   ├── README.md                 → inventario, procedencia/licencia, pipeline y cocina
│   └── gen-draft-assets.mjs      → generador determinista de blobs BORRADOR en out/ (R0)
└── src/
    ├── INTENT.md                 → intención canónica (gate demo-docs)
    ├── assets.manifest.json      → manifiesto borrador (draft=true) de 14 assets lógicos
    └── assets.manifest.hpp       → GENERADO por tools/assets/gen-manifest.mjs (no editar)
```

A partir de R1 se añadirá `src/main.cpp` (juego, solo nivel D), más `src/VISION.md` y `VALIDATION.md` generados en la validación. Los scripts `analyze-fps.mjs`, `analyze-fps.sh`, `analyze-lib.mjs`, `analyze-sequence.sh` y `analyze-size.sh` son de H2 (calidad y gates) y H1 no los edita.

## Build, ejecución y análisis

```bash
# Blobs borrador R0 (cuando se parte de un clon sin out/) y cabecera del manifiesto
node games/700_arkanoid/assets/gen-draft-assets.mjs
node tools/assets/gen-manifest.mjs games/700_arkanoid/src/assets.manifest.json

# Compilar debug y release (perfil A500)
bash tools/build/build-demo.sh games/700_arkanoid --debug --clean
bash tools/build/build-demo.sh games/700_arkanoid --release

# Ejecutar con captura/automatización (tras G0, cuando exista main.cpp)
bash tools/run/run-demo.sh games/700_arkanoid --config A500_release --wait-ms 800
bash tools/run/run-demo.sh games/700_arkanoid --config A500_release --sequence-frames 8 --sequence-interval-ms 100
bash tools/analyze/analyze-demo.sh games/700_arkanoid

# Medición estable de fps (mediana por ventanas, PASS ≥ 49) y gates
node tools/debug/measure-fps.mjs 700_arkanoid A500_release --json
bash tools/test-regression.sh --demo games/700_arkanoid
node tools/check/asset-manifests.mjs
```

Los comandos de build/run/analyze son los canónicos de `tools/` documentados en `docs/build/BUILD_AND_RUN.md`; `measure-fps` acepta `--duration-ms` para ventanas de 20 s y `--joy`/`--mouse` para input automatizado. La medición de fps y la secuencia/visión definitivas se registran en `VALIDATION.md`/`VISION.md` en R1/R2.

## Plan de niveles y reglas del juego

### Pantalla y presentación

```text
320x256 PAL, 5 planos
+------------------------------------------+ y=0
| HUD: SCORE 000000   LV 1   LIVES 3       | 16 px (texto por delta)
+------------------------------------------+ y=16
| [zona Copper A: gradiente azul-violeta]  | 8 px margen
|   +----------------------------------+   | y=40
|   | rejilla de ladrillos 18 x 10     |   | 16x16 celdas (hasta y=199)
|   | x=16..303, 288 px de ancho       |   |
|   +----------------------------------+   |
|                                          | campo: paredes x=8 / x=311
|               (bola)                     | techo y=24
|                                          |
|            [=== paddle ===]              | y=224, 32/48 x 8 px
+------------------------------------------+ y=248 fondo de pérdida
| fila inferior limpia (sin HUD de bits)   | y=248..255 (overlay host aparte)
+------------------------------------------+ y=256
```

- **Display**: 320×256 PAL a 50 Hz, OCS/A500, 5 planos, 32 colores OCS de época (azul-violeta-magenta con acentos cian y ámbar); nada de fondo negro plano ni rectángulos como estética final.
- **Copper**: gradiente vertical por zonas en el campo (5 bandas), marco/techo con línea cian, barras raster animadas tras el logo del título y flash de paleta en impactos/cambios de escena; el juego lo pide como intención de display, no escribe registros.
- **Blitter**: ladrillos como celdas de tile (borrado/cambio de celda por Blitter), fragmentos de rotura, paddle/bola/power-up como BOBs cookie-cut con máscara (sin halos) y HUD incremental; el juego usa `Screen`/`SpriteLayer` de nivel D.
- **Título**: logo `title_logo` (320×64, 5 planos) sobre gradiente Copper con barras raster, «PRESS FIRE» parpadeando cada 25 frames, música `theme` y HUD de host (nombre, número, versión, frames, fps).

### Reglas de física y colisiones

- **Unidades**: posición de bola y paddle en píxeles con subpíxel fijo 1/16 px (enteros de 16 bits, sin coma flotante); velocidades en 1/16 px/frame. Tabla de seno/coseno precalculada en `constexpr` con 61 entradas para ángulos de −60° a +60°.
- **Paddle**: X sigue al ratón (absoluto, acotado a `8..311−ancho`) o al pad a 4 px/frame; Y fijo en 224; ancho 32 px normal y 48 px con power-up. El paddle no abandona los límites laterales del campo.
- **Lanzamiento**: la bola reposa centrada sobre el paddle hasta fuego/clic; se lanza hacia arriba con ángulo inicial ±35° alternando signo cada lanzamiento; velocidad base por nivel (3,0 / 3,3 / 3,6 px/frame) que sube +0,08 px/frame cada 8 ladrillos destruidos hasta un máximo de 4,5 px/frame.
- **Ángulo por punto de impacto**: al colisionar con la cara superior del paddle, `r = clamp((ball_cx − paddle_cx) / (paddle_w / 2), −1, 1)`; ángulo saliente `θ = r × 60°` respecto a la vertical (`vx = speed·sin θ`, `vy = −speed·cos θ`); se impone `|vx| ≥ 0,30·speed` y `|vy| ≥ 0,45·speed` para evitar trayectorias casi horizontales o verticales infinitas.
- **Paredes y techo**: paredes laterales en x=8 y x=311 y techo en y=24; rebote especular invirtiendo `vx` o `vy` y recolocando la bola fuera de la pared para no quedar atrapada; suena `bounce` con cooldown.
- **Ladrillos**: rejilla de 18 columnas por 10 filas, celda 16×16, origen x=16, y=40; colisión AABB contra las celdas solapadas por la bola en cada paso; se resuelve el eje de menor penetración (o el signo de la velocidad previa) para invertir `vx`/`vy`; un impacto puede romper como máximo una celda por eje y frame, encadenando si la bola atraviesa dos.
- **Dureza de ladrillos**: ids 1..4 (color por fila) y 5 (especial con estrella) se rompen de un golpe; id 6 fuerte aguanta 2 golpes (pasa a id 7 agrietado al primer golpe); id 8 oro aguanta 3 golpes (pasa a id 9 y luego a id 10 agrietado); al romperse la celda se borra/cambia con Blitter, se suma puntuación, se dispara flash de fila, 2–3 fragmentos y SFX `brick`.
- **Pérdida de vida**: si `ball_cy > 248`, la bola desaparece, flash de paleta, suena `gameover` (golpe grave), pausa de 50 frames, `lives−1`, la bola vuelve a reposar sobre el paddle; con `lives=0` se pasa a la escena de game over.
- **Power-up**: al romper el ladrillo id 5 cae una cápsula `powerup` a 1,5 px/frame; si toca el paddle suma 100 puntos, activa paddle ancho 48 px durante 600 frames (12 s, parpadeo en los últimos 120) y suena `powerup_sfx`; si cae al vacío se pierde; recoger otro reinicia el contador; no se apila ni cambia a otros tipos en v1.
- **Determinismo**: sin aleatoriedad en la física; la única variación (signo de lanzamiento y elección de fragmentos) usa una secuencia fija ligada a `frame()` para que la automatización sea reproducible.

### Puntuación, vidas y transiciones

- **Puntuación**: ladrillo normal/especial 10 puntos; fuerte 20 por golpe (50 al romperlo); oro 30 por golpe (100 al romperlo); power-up recogido +100; bonus de nivel completado `500 × nivel`; vidas restantes al ganar `200 × vidas`. La puntuación se muestra con 6 dígitos en el HUD y no se pierde al cambiar de nivel.
- **Vidas**: 3 al empezar; se pierde una al caer la bola; se muestra `LIVES n` en el HUD con icono de texto o sprite.
- **Nivel completado**: cuando no queda ninguna celda con tile ≠ 0 se suma el bonus, se muestra «LEVEL n CLEAR» durante 30 frames con flash de paleta y se carga el siguiente mapa; la bola se reinicia sobre el paddle y la velocidad base sube.
- **Victoria**: tras completar el nivel 3 se muestra «YOU WIN» con puntuación final y vidas restantes + bonus; fuego/clic o 300 frames vuelven al título.
- **Game over → título**: «GAME OVER» con puntuación final durante 300 frames o hasta fuego/clic; se detiene la partida, se reinicia el estado (vidas 3, score 0, nivel 1, power-up apagado) y se vuelve a la escena de título con música `theme` en bucle.
- **Entrada al juego**: desde título, fuego/clic o 300 frames sin input (modo demo) pasan a juego con fundido de paleta de 8 frames.

### Tabla de niveles

| Nivel | Mapa (manifiesto) | Patrón de ladrillos (18×10) | Tipos presentes | Velocidad base | Notas |
|---|---|---|---|---|---|
| 1 — Muralla | `level1` | 5 filas completas (filas 0..4) en franjas de color; estrella en (8,2) | ids 1..4 + 5 | 3,0 px/frame | Introducción: todos los ladrillos de 1 golpe; power-up garantizado. |
| 2 — Fortaleza | `level2` | Castillo de 7 filas: torres laterales en columnas 1 y 16, almenas en filas 0, hueco central en filas 2–3 (columnas 6..11), tablero 2/3 en el resto; estrella en (3,8) | ids 2, 3, 6 (fuerte) + 5 | 3,3 px/frame | Mezcla de fuertes de 2 golpes y hueco central para ángulos. |
| 3 — Núcleo | `level3` | Rombo/diamante de 9 filas (semianchos 1,3,5,7,8,7,5,3,1) con núcleo de oro en fila 4 (columnas 6..11) y base de fuertes en filas 7–8; estrella en (2,8) | ids 1..4, 6, 8 (oro 3 golpes) + 5 | 3,6 px/frame | Núcleo de oro y fuertes en los bordes; mayor velocidad. |

Los mapas son datos de los assets `level1`/`level2`/`level3` (18×10 ids de tile, banco compartido de 11 tiles); el juego no contiene los mapas en código. El layout exacto de los borradores R0 está en `assets/gen-draft-assets.mjs` y se fija como arte definitivo en R1/R2.

## Casos de prueba

Los casos se ejecutan en R1/R2 con el runner canónico y los gates de H2; cada uno deja evidencia reproducible en `VALIDATION.md`/`VISION.md`/`STATUS.md`.

| ID | Caso | Comando / método | Criterio de PASS |
|---|---|---|---|
| TC-700-01 | Título → juego | `run-demo --config A500_release --joy 1:fire` o clic de ratón | READY con escena título visible (logo + PRESS FIRE + música); tras fuego/clic entra en juego con fundido y bola sobre el paddle; 300 frames sin input también entran. |
| TC-700-02 | Movimiento del paddle por ratón/pad | `--mouse-from 120,120 --mouse-to 220,120` y `--joy 1:left`/`1:right` | El paddle sigue el X del ratón acotado a `8..311−w` sin salir del campo; el pad mueve 4 px/frame; visible cada frame (sin saltos de gate). |
| TC-700-03 | Rebote y ángulo por punto de impacto | Modo gate determinista (`ARKANOID_GATE=1`) con impactos en centro y extremos; diff de trayectoria | Centro sale vertical; extremos salen a ±60° con `|vx| ≥ 0,30·speed`; paredes y techo invierten el eje correcto; ninguna bola queda atrapada. |
| TC-700-04 | Rotura de ladrillo + puntuación | Secuencia por paso de frame sobre nivel 1; inspección de HUD y mapa | La celda cambia/desaparece por Blitter sin halo; `SCORE` sube +10 (normal), +20/+50 (fuerte), +30/+100 (oro); suena `brick`; flash de fila visible en el frame del impacto. |
| TC-700-05 | Power-up paddle ancho | Golpear el ladrillo estrella (8,2) del nivel 1; dejar caer la cápsula y recogerla | La cápsula cae a 1,5 px/frame y se dibuja como BOB; al tocarla el paddle pasa a 48 px durante 600 frames (parpadeo últimos 120), suma 100 y suena `powerup_sfx`; al agotarse vuelve a 32 px. |
| TC-700-06 | Pérdida de vida y game over → título | Modo gate: dejar caer la bola 3 veces; en game over pulsar fuego o esperar 300 frames | Cada caída resta 1 vida con flash/SFX y reposiciona la bola; con 0 vidas aparece GAME OVER + puntuación; luego vuelve al título con estado reiniciado (score 0, vidas 3, nivel 1). |
| TC-700-07 | Música y SFX por nombre | `play_music("theme")` en título/juego; `define_sfx("bounce"/"brick"/"powerup_sfx"/"gameover")`; gate de audio | Suena música en bucle y cada SFX por nombre al evento correspondiente; todos los assets resuelven del manifiesto; `audio-gate` PASS con música y ≥2 SFX aceptados. |
| TC-700-08 | HUD y overlay de host | Secuencia con cambios de score/vidas/nivel; captura de HUD | `SCORE`, `LV`, `LIVES` se actualizan por delta sin parpadeo ni basura; overlay de host muestra nombre + número 700 + versión + frame + fps; fila inferior limpia. |
| TC-700-09 | Contrato de includes y símbolos | `grep` sobre `src/*.cpp` + `tools/check/api-contract.sh`/`.mjs` (H0/H2) | Único include de engine `<eng/api/game_api.hpp>`; sin `INCBIN`, `__asm__`, `Copper`, `Blitter`, `FramePlan`, `BPLCON`, `Xlimited`, `320`/`256`/`640` en tipos, ni includes de `eng/platform`, `eng/field`, `eng/graphics`, `support/`. |
| TC-700-10 | 49 fps PASS estable | `node tools/debug/measure-fps.mjs 700_arkanoid A500_release --json --duration-ms 20000` con audio y partida activa | Mediana ≥ 49 fps PASS, ventanas dentro de umbral y dispersión estable, `stable=true`, sin frames de 2 campos ni picos repetidos; medir también transición de nivel y power-up. |
| TC-700-11 | Secuencia + visión | `run-demo --sequence-step-frames N` con 6+ frames en título, juego, impacto, power-up y game over; `vision-final.mjs` | `VISION.md` generado con prompt canónico y revisado; la dinámica se describe correctamente; sin halos, recortes, glitches de borde ni de fila inferior; inventario visual coincide con `INTENT.md`. |
| TC-700-12 | Tamaño y error 103 de AmigaDOS | Build release A500 y arranque real desde AmigaDOS/runner; `ls -l` del ejecutable y `MemoryConfig` | Carga sin error 103, sin fallos de memoria; tamaño del ejecutable dentro del presupuesto del perfil del repo (se registra la cifra); `asm-audit` 68000 sin 68020/FPU. |
| TC-700-13 | Manifiesto y assets | `node games/700_arkanoid/assets/gen-draft-assets.mjs`; `node tools/assets/gen-manifest.mjs games/700_arkanoid/src/assets.manifest.json --check`; `node tools/check/asset-manifests.mjs` | `assets.manifest.hpp` sincronizado con 14 assets; `register_assets` devuelve true en init; la geometría de bitmap/paleta/sprites/tilemaps/samples valida. |
| TC-700-14 | Tres niveles y transiciones | Modo gate/autoplay limpia nivel 1 → nivel 2 → nivel 3 → victoria; partida repetida | Cada mapa carga sus ladrillos y velocidad; bonus y mensajes de nivel; tras nivel 3 aparece victoria y vuelve al título; segunda partida arranca limpia y determinista. |
| TC-700-15 | Efectos Copper/Blitter y estética demo | Capturas de título y juego; inspección visual y `check-elements`/band-diff | Gradiente/zonas Copper visibles (sin fondo negro plano), barras raster en título, ladrillos y BOBs con máscara limpia, flashes de impacto, fragmentos por Blitter; arte legible de un vistazo, no rectángulos placeholder. |

## Búsqueda previa

Antes de diseñar el juego se revisó el engine y sus abstracciones para no repetir a bajo nivel lo que ya existe. En R0 no hay código de juego; en R1+ todo el dibujo de objetos, sprites y tiles irá por la fachada de nivel D (`Screen::sprite`, `Screen::bobs`, `Screen::fill_box`/`clear_box`, `SpriteLayer`/`Actor`, `Tilemap`/`Tilemap::set_cell`), no por las rutas de bajo nivel que vigila `tools/check/prior-art.mjs`.

- **Patrón de objetos/actores** (`planar_band.hpp`, `blob_batch.hpp`, `add_world_bitmap`, `add_world_window`): existen en el engine `ActorStore`, `bob_from_visual` y `build_sprite_intents`; el juego no los usa directamente y pide objetos/animation a través de `eng::Sprite`, `eng::Anim`, `eng::Actor`/`eng::SpriteLayer` y `eng::Screen` (ver `docs/engine/architecture/OBJECT_SYSTEM.md`).
- **Patrón de sprites hardware** (`sprite_chain.hpp`, `emit_sprite_horizontal_rearm`, `arm_dma_chain`): existen en el engine `SpriteManager`, `SpriteAllocator` y `actor_to_sprite_intent`; el juego no emite cadenas ni rearmados y deja que el engine decida HW/BOB/CPU tras `Screen::sprite`/`SpriteLayer` (ver `docs/engine/architecture/OBJECT_SYSTEM.md`).
- **Copper y Blitter**: el juego no nombra `Copper`, `Blitter`, `FramePlan` ni registros; pide intención de display (gradiente/zonas/efectos), tilemap y sprites a nivel D. Los huecos concretos de la superficie D que el juego necesita se registran en `out/coordination/api_v1/GAPS.md` (ver también `docs/engine/architecture/PUBLIC_GAME_API.md` y el borrador de spec de H0).
- **Audio**: se reutiliza el camino existente de audio por nombre (`App::play_music`/`define_sfx`/`play_sfx`, `GameAudio`/`P61`) con las muestras del manifiesto; no se crea mezclador ni reproductor propio.
- **Assets**: se usa el manifiesto existente (`tools/assets/gen-manifest.mjs`, `docs/tools/ASSET_MANIFEST.md`) y las herramientas de `tools/assets/` y `png2amiga` documentadas en `assets/README.md`; no se inventa un formato de carga paralelo ni `INCBIN` en el código.

## Antecedentes y plan

Este juego es el entregable R0/R1/R2 de `docs/guides/roadmap/ROADMAP_API_JUGADOR_V1.md` (§4 y §5) y sustituye a los prototipos de fachada anteriores (`games/000_template`, `games/500_caverna`) como consumidor de referencia de nivel D. Los planes de API previos (`ROADMAP_GAME_API.md`, `ROADMAP_GENEROS_2D.md`) quedan subordinados a `ROADMAP_API_JUGADOR_V1.md`; el juego se escribe solo con `eng/api/game_api.hpp` cuando H0 cierre G0, y los huecos detectados pasan por `GAPS.md`/`DECISIONS.md` sin editar el contrato congelado.
