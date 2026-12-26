# VALIDACIÓN — 700 Arkanoid (R1)

Evidencia reproducible de R1 (vertical slice jugable; incluye ya 3 niveles y power-up). Medidas R1 iniciales: 2026-12-25; revisión tras corregir `clear_box` (DT-059): 2026-12-26. Configuración: `A500_release`, WinUAE-DBG, `WINUAE_GDB_PORT=2395`, `WINUAE_SIDE_CHANNEL_PORT=2455` (los scripts H2 respetan el entorno).

## Comandos y resultados

| Gate | Comando | Resultado |
|---|---|---|
| Build release A500 | `bash tools/build/build-demo.sh games/700_arkanoid --release` | OK (`700_arkanoid.A500_release.exe`, GCC 15.2.0; `main.cpp` a `-O2` y `assets.manifest.cpp` generado con `#pragma GCC optimize("no-tree-sra")` (DT-057); sin `build.args`; sin warnings; el prebuild regenera glifos/manifiesto) |
| Includes / contrato D | `node tools/check/api-contract.mjs` | OK: 1 fuente de juego (`src/main.cpp`), 2 manifiestos generados omitidos por política (DEC-007) |
| Contrato host | `node tests/contract/api_v1/run.mjs` | 4 PASS, 0 FAIL |
| fps 20 s | `bash games/700_arkanoid/analyze-fps.sh games/700_arkanoid A500_release --no-build` | **PASS** (build R2 con `BackgroundGradient` portable, 2026-12-26) mediana 49,52 fps; ventanas 5/6 >= 49 (48,9 en una); dispersión 1,38 (límite 4,95); `stable=true`; cuantización 1 campo; ventanas: 49,5/50,3/49,1/49,5/50,1/48,9/49,5/49,5 |
| fps 60 s (gate G1) | `bash games/700_arkanoid/analyze-fps.sh games/700_arkanoid A500_release --no-build --duration-ms 60000` | **PASS** (build R2 con `BackgroundGradient` portable, 2026-12-26) mediana 49,65 fps; ventanas 6/6 >= 49; dispersión 0,38 (límite 4,96); `stable=true`; ventanas: 49,6/49,8/49,5/49,8/49,6/49,6/49,4/49,7 |
| Secuencia + visión | `ENG_SETTLE_MS=12500 bash games/700_arkanoid/analyze-sequence.sh games/700_arkanoid --config A500_release --no-build --frames 6 --interval-ms 150` | PASS: 6 frames en juego activo (`out/run/700_arkanoid/A500_release/sequence`) + gate determinista `scene-regions.mjs` (4 reglas, 6 frames: muros `bad=0`, campo vacío sin estelas sobre fondo a bandas, pala `no-fondo=252 px²`) + `src/VISION.md` (Ollama `qwen3-vl:8b-instruct-q8_0`, 5 frames); revisión visual manual: muros continuos, sin estelas, ladrillos/HUD/pala limpios y fondo a gradiente |
| Tamaño + carga | `bash games/700_arkanoid/analyze-size.sh games/700_arkanoid A500_release --load-check` | **PASS**: `.exe` 345 572 B (62,8 % de 550 000; margen 204 428 B); carga A500 hasta READY = PASS |
| Audio `Game` + SFX | Perfil `AudioMode::Game` en `run_game`; comprobación temporal en `hit_brick`: si `play_sfx("brick") < 0`, sumar 500000 al marcador | **PASS**: `define_sfx` devuelve `true` para `bounce` y `play_music("theme")` arranca; en partida a F1212 el marcador es 80 (sin el +500000 de error) → `play_sfx("brick")` devuelve canal `>= 0`; el mixer y la música avanzan sin tirones (fps finales 20 s PASS 49,52 y 60 s PASS 49,92). Audición subjetiva de cada muestra SIN VERIFICAR (sin grabación de audio) |
| Manifiesto/assets | `node tools/check/asset-manifests.mjs` | OK: 4 manifiestos sincronizados |
| Checks estáticos | `encoding`, `md-wrap`, `links`, `doc-index`, `prior-art`, `raw-text-buffer`, `demo-raw-writes` | Ver sección «Checks» (todos verdes en los ficheros tocados; rojos preexistentes ajenos DT-054/055/056) |
| Host tests afectados | `bash tools/run-host-tests.sh tests/host/scene/354_scene_facade tests/host/ui/234_app_screen tests/host/contract/540_api_v1_contract_gates` | PASS (clear_box interleaved/FBO y contrato) |
| Consumidores | build `games/500_caverna` release A500 y `games/000_template` debug | Compilan/enlazan con los cambios de engine de R1 |

## Defecto visual corregido el 2026-12-26 (DT-059)

- **Síntoma reportado por el usuario:** las columnas laterales se borraban a trozos cuando la bola chocaba contra ellas; al reparar el clear aparecieron estelas de bola/paddle y ladrillos borrados en una primera versión del arreglo (dos errores de base/módulo en el camino interleaved, corregidos antes de cerrar).
- **Causa:** `scene::clear_box` (y `cpu_clear_box`) borraban palabras completas alineadas a 16 px también cuando `x` o `w` no eran múltiplos de 16: la caja de la bola junto al muro (`x=12..19`) ponía a cero el muro (`0..11`). El VLM canónico no lo detectó: en dos pasadas describió «muros y contornos limpios» aunque los huecos eran visibles en los frames.
- **Arreglo:** cajas alineadas siguen con `ClearRect` D-only; las no alineadas usan `FillRect` con `AFWM`/`ALWM` (`D = ~A & C`, `B=0`) en un solo blit interleaved (`height = h*planos`, `DMOD = row_bytes - span*2`, `start_row = row_bytes*planos`) y un `FillRect` por plano en planar. Gate de regresión: `tests/host/scene/354_scene_facade` (campos del job y bordes preservados en CPU).
- **Gate visual determinista nuevo:** `tools/analyze/scene-regions.mjs` + `games/700_arkanoid/vision-regions.json`, invocado automáticamente por `analyze-sequence.sh` antes de Ollama: valida que los muros solo contengan los colores del muro (`#442211`, `#995533`) y que el campo vacío no acumule píxeles no-fondo (≤180 px², ≤2 componentes, bbox ≤16 px, área ≤160 px²). Probado con un frame sintético con un agujero en el muro y tres manchas de estela: falla con `bad=4` y `no-fondo=244`/`comp=4`.
- **Lección de proceso:** el VLM es complementario y no fiable para huecos de 16 px; toda demo/juego con regiones estáticas debe declarar reglas de píxeles en `vision-regions.json` y pasarlas en la secuencia (además de revisar el PNG completo/zoom).

## Ajustes R2 (2026-12-26)

- **Pala tras rebote:** no se reprodujo una muesca en la pala con el build actual (sonda de caída/rebote con la bola congelada en el contacto y revisión de píxeles de la banda `y=224..231`: 252 px² intactos). Se añadió defensa en `PlayScene` para que, si una caja de restauración de bola o power-up solapa la pala, la pala se vuelva a pintar antes de `present()`, y un gate permanente `paddle_completa` en `vision-regions.json` (`min_pixels=252` en la banda de la pala; probado con un píxel borrado a mano: falla con `251.8 px²`). Si reaparece un defecto concreto, hace falta el frame/posición para reproducirlo.
- **Modularización:** `main.cpp` pasa de 948 a 298 líneas (constantes, helpers, escenas de título/fin y composición); `PlayScene` vive en `src/play_scene.inc`, incluido dentro del namespace anónimo; sigue usando solo `<eng/api/game_api.hpp>` y `api-contract` sigue verde.
- **Fondo a gradiente portable (R2.2, 2026-12-26):** `main.cpp` declara un `eng::BackgroundGradient` con 32 paradas (una cada 8 líneas) en `GameDisplay::gradients`; el **core** lo traduce a la técnica de la máquina (en Amiga, cambios de paleta por línea en la lista de display; el juego no nombra chipset ni registros) y el título/juego limpian a índice 0 (el arte usa índices ≠0). El título cambia sus 6 fills de Blitter por el gradiente y el panel pasa a color 1 sólido. Capturas `out/tmp/grad_title.png` y `out/tmp/grad_play.png` revisadas: gradiente azul/violeta con banda luminosa, logo/textos/ladrillos/pala/HUD legibles. `scene-regions` entiende `background_bands` (las reglas de campo vacío y pala comparan contra el color de la banda) y pasa 4 reglas/6 frames. FPS con el efecto: 20 s PASS 49,52 (5/6, disp. 1,38) y 60 s PASS 49,65 (6/6, disp. 0,38); `.exe` 345 572 B. Es un efecto estático; el scroll fino/HW por frame queda pendiente (ver GAP/DEC).
- **Secuencia de título (2026-12-26):** `run-demo --settle-ms 500 --sequence-frames 6 --sequence-interval-ms 150` + `vision-final.mjs` (en `out/tmp/vision_title/src/VISION.md`): el VLM describe «ARKANOID», «THE AMIGA BRICK BREAKER!», «MOUSE OR JOYSTICK!!!», «PRESS FIRE TO START!», marco dorado y barras laterales, sin elementos cortados; las imágenes 2..6 son idénticas salvo el overlay de host. Secuencias de power-up, game over y transición de nivel: SIN VERIFICAR (pendientes de captura dirigida).

## Cómo se jugó / automatizó la partida de 60 s

La partida no requiere input externo: tras 300 frames (6 s) de título el juego pasa a `PlayScene`; a los 200 frames sin entrada del jugador se activa `auto_mode` (el paddle predice la caída de la bola y solo corrige mientras baja, con paso de 8 px; la bola se lanza cada 20 ticks). El modo demo se desactiva al primer input de ratón/pad. El ciclo completo título → juego (3 niveles, power-up, vidas, score) → game over → título cabe dentro de los 60 s de la medida.

## Notas de rendimiento (R1)

- Causa raíz de la mejora: `FramePlan::blit_job_within`/`commit_blit_job` optimizados, `clear_box` interleaved parcial en **un** blit (`height = h * planos`, `DMOD = row_bytes - words*2`), audio `MusicOnly` con `audio_config_for(MusicOnly)` (modo + máscaras válidas, sin mixer ni IRQ), y `App::play_sfx` con una sola búsqueda `bank().find_id`. Ver DT-058 y DEC-009.
- Repartos de carga inicial: `PlayScene` dibuja fondo → ladrillos 0..5 → ladrillos 5..10 + paddle + bola → HUD en 4 frames; `TitleScene`/`OverScene` reparten su fondo/textos en 4 frames para no superar el presupuesto de 50 Hz al entrar.
- `HostHud` (overlay de host) se pinta en el frame 60 y cada 128 frames (cadencia heredada de DT-052); `before_update` sondea pad/ratón/teclado.

## Limitaciones conocidas en R1 (no bloquean G1)

- **SFX y perfil de audio (R2)**: `run_game` usa `AudioMode::Game` (música P61 en AUD1..AUD3 + mixer de SFX en AUD0). `define_sfx` registra las 4 muestras y `play_sfx` devuelve canal `>= 0` (comprobado en partida: los impactos de ladrillo no disparan el marcador de error del experimento y el marcador sube de 10 en 10; el mixer avanza y la música suena). El coste del mixer está absorbido: 20 s PASS 49,79 fps (6/6, dispersión 1,05) y 60 s PASS 49,66 fps (6/6, dispersión 0,48). La audición subjetiva de cada muestra (timbre/volumen) no está verificada con grabación de audio; queda como comprobación manual cuando el usuario lo indique.
- **GCC 15.2.0 m68k `-O2` + `-ftree-sra`**: el registro del manifiesto generado se miscompilaba (la tabla perdía sprites); aislado a `-ftree-sra` en funciones inline de `eng/core/types/typed.hpp` y resuelto con `#pragma GCC optimize("no-tree-sra")` en la unidad de bootstrap generada (`assets.manifest.cpp`, `--boot-cpp`), sin bajar la demo a `-O1` ni `build.args` (DT-057).
- `src/main.cpp` mide 892 líneas (criterio de éxito final 300–500 líneas); la reducción queda para R2.
- Visión validada sobre la secuencia de juego activo; faltan secuencias de título, impacto/power-up, game over y transición de nivel (R2).
- Gates preexistentes rojos en HEAD, ajenos a R1: DT-054 (`casts`), DT-055 (`doc-coverage`), DT-056 (`215_scene_compose`, `391_sprite_scene`).
