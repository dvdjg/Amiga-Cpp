# 700 Arkanoid — juego de referencia de la API de juego 2D v1

Arkanoid clásico single-screen para Amiga 500/OCS (320×256 PAL, 50 Hz, 5 planos) escrito **solo** con `#include <eng/api/game_api.hpp>` como consumidor de referencia del contrato de nivel D. Se ve como una demo de Amiga (fondo a bandas, logos y textos en sprites, ladrillos y BOBs cookie-cut con Blitter, paleta de época, música) y ejercita la superficie completa: escenas título → juego → game over → título, entrada de ratón/pad con modo demo automático, física con ángulo por punto de impacto, 3 niveles de ladrillos, power-up de paddle ancho, vidas, puntuación, HUD por sprites y audio por nombre.

## Estado

- **R0 (completado, commit `291ef2f7`)**: `src/INTENT.md`, inventario/licencia de assets, manifiesto borrador, plan de niveles y casos de prueba.
- **R1 (completado en este hilo)**: vertical slice jugable en `src/main.cpp` (solo D): título → juego (paddle, bola, ladrillos, vidas, puntuación, HUD, power-up, game over) → título; arte final procedural (`assets/gen-assets.mjs`), manifiesto de 15 assets + bootstrap generado `assets.manifest.cpp` (`--boot-cpp`), `prebuild.sh`, build release a `-O2` (workaround `#pragma GCC optimize("no-tree-sra")` solo en la unidad generada del manifiesto, DT-057; sin `build.args`), audio `AudioMode::Game` desde R2 (música P61 + SFX por nombre con mixer; DEC-009 revisada), partida automática de 60 s, 49 fps PASS estable, secuencia + `VISION.md` y `VALIDATION.md`. Además del slice mínimo ya entran los 3 niveles y el power-up previstos para R2.
- **R2 (en curso)**: perfil `AudioMode::Game` con SFX audibles (mixer en AUD0; 49,66 fps en 60 s, `play_sfx` devuelve canal válido), gate determinista de regiones (`tools/analyze/scene-regions.mjs` + `vision-regions.json`), reducción de `main.cpp` a 300–500 líneas (criterio de éxito final del roadmap), fondo a gradiente portable (`GameDisplay::gradients`, `eng::BackgroundGradient` con 32 paradas; el core elige la técnica de cada máquina), flash de paleta portable (`app.pulse_palette` al romper ladrillo), `main.cpp` en 308 líneas y secuencia de título; pendientes scroll fino/HW por frame, efectos dinámicos y secuencias de power-up, game over y transición de nivel.

## Controles

- **Ratón**: mueve el paddle en horizontal según `input.mouse.dx` (acotado al campo); el botón izquierdo es fuego (empezar partida, lanzar la bola, volver al título).
- **Pad/joystick (puertos 0/1)**: izquierda/derecha mueven el paddle 4 px/frame; el botón de fuego lanza la bola, inicia la partida y confirma game over/título.
- **Teclado**: `Return` inicia la partida desde el título (`Input::any_pressed()`), lanza la bola (`key_pressed(Key::Return)` como fuego) y confirma game over; `Escape` sale ordenadamente (`app.request_stop()`): el bucle retorna, se restaura AmigaDOS y `flush_saves()` persiste el récord. El título y el game over siguen avanzando solos a los 300 / 600 frames sin entrada.
- **Récord**: se guarda en `app.save()` (slot `"record"`, 4 bytes LE) al superar el máximo y se lee en `prestart()` antes del takeover; el título muestra `HI` + 6 dígitos. `src/record_flow.mjs` valida el ciclo completo puntuar → `Escape` → `flush_saves()` → `dh1/save_record.sav` → relectura y lectura por píxeles de `HI` + 6 dígitos en el siguiente arranque (gate automático, sin depender del VLM).
- **Modo demo automático**: tras 200 frames sin entrada (4 s) el juego activa `auto_mode`: el paddle se mueve solo mientras la bola baja hacia el punto de caída previsto (con rebotes en muros), apunta al ladrillo vivo más bajo cercano y, cuando quedan ≤24 ladrillos, simula los 13 ángulos discretos una vez por caída para rematar esquinas; lanza la bola cada 20 ticks y sirve para los gates de fps/secuencia sin input externo. Cualquier entrada humana lo desactiva.

## Estructura

```text
games/700_arkanoid/
├── README.md                     -> este fichero
├── VALIDATION.md                 -> evidencia reproducible de R1 (fps, visión, tamaño, checks)
├── analyze-fps.* / analyze-sequence.sh / analyze-size.sh / analyze-lib.mjs  -> gates H2
    vision-regions.json          -> invariantes de píxeles (muros y campo vacío) para tools/analyze/scene-regions.mjs; lo ejecuta analyze-sequence.sh
├── assets/
│   ├── README.md                 -> inventario, procedencia/licencia y pipeline
│   └── gen-assets.mjs            -> generador determinista del arte final y SFX (escribe en out/)
└── src/
    ├── INTENT.md                 -> intención canónica del juego
    ├── main.cpp                  -> constantes, helpers, escenas de título/fin y composición (solo <eng/api/game_api.hpp>)
    ├── play_scene.inc            -> PlayScene (lógica jugable + render), incluido por main.cpp dentro del namespace anónimo
    ├── record_flow.mjs           -> flujo de producto del récord: puntuar, Escape (request_stop), flush_saves y verificación de dh1/save_record.sav
    ├── prebuild.sh               -> regenera assets + manifiesto en cada build
    ├── assets.manifest.json      -> manifiesto de 15 assets lógicos
    ├── assets.manifest.hpp       -> GENERADO (INCBIN + geometría + register_assets)
    ├── assets.manifest.cpp       -> GENERADO (--boot-cpp: gancho eng_game_register_assets)
    └── VISION.md                 -> revisión de visión de la secuencia de R1
```

## Build, ejecución y análisis

```bash
# El prebuild regenera blobs y manifiesto (node gen-assets.mjs + gen-manifest.mjs --boot-cpp)
bash tools/build/build-demo.sh games/700_arkanoid --release

# Ejecución con captura (por defecto tras READY; ENG_SETTLE_MS retrasa la captura/secuencia)
bash tools/run/run-demo.sh games/700_arkanoid --config A500_release --settle-ms 15500 --screenshot out/tmp/700_play.png
ENG_SETTLE_MS=12500 bash games/700_arkanoid/analyze-sequence.sh games/700_arkanoid --config A500_release --no-build --frames 6 --interval-ms 150

# Flujo del récord real con salida ordenada (request_stop + flush_saves)
bash tools/run/run-demo.sh games/700_arkanoid --config A500_release --wait-ms 1500 --screenshot out/tmp/700_record_boot.png
node games/700_arkanoid/src/record_flow.mjs --wait-ms 15000
bash tools/run/run-demo.sh games/700_arkanoid --config A500_release --wait-ms 600 --settle-ms 600 --screenshot out/tmp/700_record_title.png

# Gate del flujo de récord (lo integra test-regression.sh en la columna Record)
bash games/700_arkanoid/analyze-record.sh --config A500_release --no-build

# Gates de R1
bash games/700_arkanoid/analyze-fps.sh games/700_arkanoid A500_release --no-build              # 20 s (defecto)
bash games/700_arkanoid/analyze-fps.sh games/700_arkanoid A500_release --no-build --duration-ms 60000
bash games/700_arkanoid/analyze-size.sh games/700_arkanoid A500_release --load-check
node tools/check/api-contract.mjs
node tests/contract/api_v1/run.mjs

# Verificación automática de la música real (captura loopback de WinUAE + contraste con la partitura)
python tools/audio/capture-winuae-loopback.py --out out/tmp/700_audio.wav --seconds 30 -- \
  node tools/debug/measure-fps.mjs 700_arkanoid A500_release --duration-ms 12000
python tools/audio/analyze-waveform.py out/tmp/700_audio.wav \
  --score out/assets/700_arkanoid/theme.score.json --json out/tmp/700_audio_report.json
```

Puertos WinUAE de los scripts: `WINUAE_GDB_PORT` / `WINUAE_SIDE_CHANNEL_PORT` (por defecto 2395/2455 en la documentación de trabajo; los scripts H2 respetan el entorno).

## Assets y manifiesto

- 15 assets lógicos en `src/assets.manifest.json`: `levels` (tilemap 18×30 = 3 niveles de 10 filas sobre un banco de 10 tiles + fondo), `bricks` (16 frames), `paddle`, `paddle_wide`, `ball` (2 frames), `powerup` (2 frames), `logo`, `digits` (10 frames), `hud_labels`, `texts` (12 frames), `theme` (módulo Protracker `.mod` propio generado por `assets/gen-music.mjs`; su partitura esperada se exporta a `out/assets/700_arkanoid/theme.score.json` para el análisis de onda), `bounce`, `brick`, `powerup_sfx`, `gameover`.
- Todo el arte y los SFX son procedimiento propio determinista (`assets/gen-assets.mjs`); el detalle de procedencia/licencia está en `assets/README.md`.
- El juego consume solo por nombre (`app.assets().sprite("paddle")`, `.tileset("levels")`, `app.play_music("theme")`, `define_sfx`/`play_sfx`); no incluye el manifiesto ni `INCBIN` (el registro lo hace `assets.manifest.cpp` vía gancho débil, DEC-011).
- `eng::Assets::kMaxBlocks = 16` está completo (el tilemap usa 2 bloques): no cabe un asset de bloque nuevo sin liberar otro; la paleta vive en `GameDisplay`, no como asset.

## Reglas implementadas (R1)

- **Cámara**: 320×256 PAL, 5 planos, 32 colores (`kPalette` en `main.cpp`, idéntica al generador); campo con muros laterales x=0..11 y x=308..319, techo y=24, rejilla de ladrillos 18×10 celdas de 16×16 en (16,40), paddle en y=224.
- **Paddle**: 32×8 px (48×8 con power-up), sigue ratón/pad; `paddle_x` acotado a [12, 308-ancho].
- **Bola**: caja lógica 8×8 centrada en su sprite 16×16; posición en 1/16 px; velocidad base 3,0 px/frame + 5/16 por nivel + 1/16 cada 8 ladrillos destruidos (máx. 4,5); ángulo de salida al golpear el paddle según el punto de impacto con curva redondeada (centro 0..10°, extremos hasta ±60°; tabla `kPaddleCurve` y seno/coseno Q8 en `play_scene.inc`/`main.cpp`).
- **Ladrillos**: ids 1..4 (un golpe, colores por fila), 5 (especial con estrella que suelta el power-up, un golpe), 6..7 (fuerte, 2 golpes), 8..10 (oro, 3 golpes); al romperse se borra/redibuja la celda y se suma 10/20/30 puntos (más 100 al coger el power-up); los 3 mapas están en `levels.map.dat`.
- **Vidas / estados**: 3 vidas; al caer la bola (y > 248) se pierde una y se reposiciona sobre el paddle (pausa de 40 frames); con 0 vidas pasa a `GAME OVER` con puntuación; al vaciar un nivel pasa al siguiente; tras el nivel 3 va a `YOU WIN`; game over/victoria vuelven al título (fuego o 600 frames).
- **Power-up**: cápsula que cae a 1,5 px/frame al romper el ladrillo 5; al recogerla +100, paddle ancho 48 px durante 600 frames; si cae fuera se pierde.
- **Efectos**: flash de paleta al romper ladrillo (la destrucción borra y redibuja la celda); sin fragmentos por Blitter para no introducir caídas de frame en la animación.
- **HUD**: `SCORE` de 6 dígitos, `LV` y `LIVES` dibujados con sprites `hud_labels`/`digits` (redibujado por delta, celdas de dígito opacas para no dejar estelas). `SCORE`/`LV`/`LIVES` se actualizan sin texto rasterizado por CPU.
- **Audio (R2)**: `run_game` usa `AudioMode::Game`: música Protracker propia (`theme.mod`, AUD1..AUD3 con máscara `0x0E`) y mixer de SFX en AUD0; `app.play_music("theme")`, `define_sfx` y `play_sfx` por nombre. `PtPlayer` usa CIA-B Timer A (tempo) y Timer B (DMA diferido); el reloj de µs del mini-SO vive en CIA-A Timer B para no pisarlo (ver `VALIDATION.md`).
- **Rendimiento**: reparto de la carga inicial en fases (fondo, filas de ladrillos en 2 frames, sprites, HUD) para no superar el presupuesto de 50 Hz; bola restaura su núcleo 8×8 (o redibuja solo las celdas de ladrillo que solapa); paddle solo se restaura/redibuja cuando cambia; `FrameHooks` del engine sondean input y pintan el overlay de host (cada 128 frames desde el frame 60).

## Búsqueda previa

Antes de implementar R1 se revisó el engine y sus abstracciones para pedir intención al nivel D en lugar de repetir trabajo de bajo nivel que vigila `tools/check/prior-art.mjs`:

- **Escenas y ciclo de vida**: `eng::Scene` (`enter`/`update`/`render`) + `app.push_scene`/`set_scene`; el juego no ve `App` ni `Backend`.
- **Dibujo**: `Screen::clear_box`, `fill_box` y `sprite` (BOB cookie-cut `InterleavedPair` de un job) y `present()`; sin `FramePlan`, `Blitter`, `Copper`, planos ni registros en el juego.
- **Sprites/tiles**: `app.assets().sprite(nombre)` y `app.assets().tileset("levels")` por nombre; no hay `INCBIN` en la fuente del juego.
- **Entrada**: `app.input()` (pads, ratón, teclado) rellenado por el bootstrap antes de `update`; el juego no sondea hardware.
- **Audio**: `app.play_music`, `app.define_sfx`, `app.play_sfx`, `app.stop_music` por nombre (P61/`GameAudio`/`SampleBank` existentes); sin mezclador ni reproductor propio.
- **Texto/HUD**: se usan sprites pre-renderizados (`digits`, `hud_labels`, `texts`, `logo`) en vez del rasterizador CPU de texto (medido ~60k ciclos/3 palabras en 700, rompía el presupuesto de 50 Hz).

## Antecedentes y plan

Entregable R1/R2 de `docs/guides/roadmap/ROADMAP_API_JUGADOR_V1.md` y consumidor de referencia del contrato D (`docs/engine/architecture/GAME_API_V1_SPEC.md`). Los huecos de contrato y decisiones están en `out/coordination/api_v1/{GAPS,DECISIONS,STATUS}.md`; la evidencia reproducible de R1 está en `VALIDATION.md` y la revisión visual en `src/VISION.md`.
