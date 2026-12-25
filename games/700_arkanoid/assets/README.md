# Assets de 700 Arkanoid

Inventario de assets fuente y blobs cocinados del juego de referencia `games/700_arkanoid`. En R0 (esta fase) los blobs cocinados son un **borrador determinista** generado por `gen-draft-assets.mjs` solo para validar el formato y la geometría del manifiesto con `tools/check/asset-manifests.mjs`; el arte final con procedencia y licencia documentadas se incorpora en R1/R2 y se cocina en `out/assets/700_arkanoid/` (nunca se versiona media generada).

## Inventario de assets

| Nombre lógico (manifiesto) | Tipo (`kind`) | Fuente / procedencia | Formato | Dimensiones / geometría | Planos / paleta | Destino cocinado |
|---|---|---|---|---|---|---|
| `pal` | `palette` | Paleta propia de época (azul-violeta-magenta con acentos cian y ámbar), creada para el juego | Palabras COLOR OCS `0x0RGB` big-endian | 32 colores | 12 bits por color, sin negro plano como fondo | `out/assets/700_arkanoid/arkanoid.pal` |
| `level1`, `level2`, `level3` | `tilemap` (comparten tileset) | Arte propio de ladrillos (tiles procedurales en host o `png2amiga`); mapas propios de los 3 niveles descritos en el README | Banco de tiles `[tile][line][plane]` + mapa de ids BE | Tiles 16×16; banco 11 tiles; mapa 18×10 celdas; `bank_stride_words=80` | 5 planos (32 colores) por tile; ids 0..10 | `out/assets/700_arkanoid/bricks.bank.dat` + `bricks_l1.map.dat`, `bricks_l2.map.dat`, `bricks_l3.map.dat` |
| `title_logo` | `bitmap` | Logo propio «ARKANOID» (bitmap pre-renderizado con `png2amiga` o generador host); alternativa: logo por sprites/tiles si el contrato D no expone `bitmap` | Bitmap planar interleaved | 320×64 | 5 planos, 32 colores de `pal` | `out/assets/700_arkanoid/title_logo.bpl` |
| `paddle` | `sprite` | Arte propio de paddle normal (32×8) con bisel cian/blanco | Hoja BOB planar interleaved pair (imagen+guarda+máscara+guarda) | 32×8, 1 frame, `frame_stride=320` | 5 planos + máscara 1 bit | `out/assets/700_arkanoid/paddle.bob` |
| `paddle_wide` | `sprite` | Arte propio de paddle ancho (48×8) para el power-up | Hoja BOB planar interleaved pair | 48×8, 1 frame, `frame_stride=480` | 5 planos + máscara 1 bit | `out/assets/700_arkanoid/paddle_wide.bob` |
| `ball` | `sprite` | Arte propio de bola 8×8 con brillo en ventana 32×16, 2 frames de animación | Hoja BOB planar interleaved pair | 32×16, 2 frames, `frame_stride=640` | 5 planos + máscara 1 bit | `out/assets/700_arkanoid/ball.bob` |
| `powerup` | `sprite` | Arte propio de cápsula de paddle ancho (16×8 en ventana 32×16), 2 frames (parpadeo) | Hoja BOB planar interleaved pair | 32×16, 2 frames, `frame_stride=640` | 5 planos + máscara 1 bit | `out/assets/700_arkanoid/powerup.bob` |
| `theme` | `music` | R0: módulo de ejemplo del repo `assets/amiga/audio/testmod.p61` («P61.testmod» de Skylord/Sector 7, uso interno de prueba, ya usado por demos y `500_caverna`); R2: módulo P61/MOD propio o libre con autor, origen y licencia documentados en este README | Módulo P61 (o MOD cocinado a P61 con el pipeline existente) | bucle completo de título y partida | 3 canales de música (AUD1..AUD3 con el perfil de juego) | se referencia la fuente `assets/amiga/audio/testmod.p61`; si se cocina, `out/assets/700_arkanoid/theme.p61` |
| `bounce` | `sample` | SFX propio sintetizado por script (rebote en paddle/pared) | PCM 8 bits con signo, mono, big-endian por byte, múltiplo de 4 B | 800 B | pico ≤ 40 con `voices=2` (límite 63) | `out/assets/700_arkanoid/bounce.raw` |
| `brick` | `sample` | SFX propio sintetizado por script (rotura de ladrillo) | PCM 8 bits con signo, mono, múltiplo de 4 B | 1000 B | pico ≤ 56 con `voices=2` | `out/assets/700_arkanoid/brick.raw` |
| `powerup_sfx` | `sample` | SFX propio sintetizado por script (recoger power-up) | PCM 8 bits con signo, mono, múltiplo de 4 B | 1200 B | pico ≤ 48 con `voices=2` | `out/assets/700_arkanoid/powerup.raw` |
| `gameover` | `sample` | SFX propio sintetizado por script (pérdida de vida y game over) | PCM 8 bits con signo, mono, múltiplo de 4 B | 1600 B | pico ≤ 60 con `voices=2` | `out/assets/700_arkanoid/gameover.raw` |

Notas de nomenclatura: el sprite del power-up se llama `powerup` y su muestra de sonido `powerup_sfx` porque el registro `AssetTable`/`Assets` de `eng` indexa todos los tipos por un nombre único; `sfx` es prefijo lógico de muestra, no de audio del engine.

## Fuente, formato y límites de hardware

- **Display objetivo**: 320×256 PAL a 50 Hz en OCS/A500 con 5 planos (32 colores); el arte usa la misma paleta de 32 colores de `pal` y no depende de EHB ni de 6 planos, de modo que los ladrillos y sprites comparten índices de color con el fondo.
- **Fuentes editables (R1/R2)**: las fuentes de arte viven en `assets/amiga/arkanoid/` (PNG/hoja de sprites/paleta fuente) o, si el pipeline lo exige, como datos de tile/sprites en `games/700_arkanoid/assets/`, con su procedencia y licencia anotadas en este README; nada de `out/` se versiona en git.
- **Blobs cocinados**: los bancos de tiles, mapas, bitmaps, hojas de sprites, paleta y muestras cocinados se escriben en `out/assets/700_arkanoid/`; el manifiesto `../src/assets.manifest.json` los referencia por ruta relativa a la raíz del repo y `gen-manifest.mjs` emite `../src/assets.manifest.hpp` con la geometría y `register_assets`.
- **Límites de BOB**: ancho múltiplo de 16 (hojas `interleaved_pair` con imagen + guarda + máscara + guarda), 5 planos, altura libre; `frame_stride` en bytes por frame; el cookie-cut lo ejecuta el Blitter con `Screen::sprite`/`SpriteLayer` (sin halos ni rectángulos porque la máscara viaja en la hoja).
- **HUD y fuente**: el HUD de juego usa la fuente 8×8 del engine (`Screen::text`/`text_words`) y no requiere un asset de fuente nuevo; existe `assets/amiga/sprites/spr_layer/font8x8.raw` como referencia si en R2 se quiere una fuente estilizada propia. El HUD de host (nombre + versión + frames + fps) lo compone el overlay del host, no consume bitplanes.
- **Música y SFX**: `theme` debe sonar en bucle en título y partida; los SFX se declaran con `app.define_sfx(nombre, SfxSpec)` usando los nombres lógicos del manifiesto (`bounce`, `brick`, `powerup_sfx`, `gameover`) y se disparan con `app.play_sfx(nombre)`. Las muestras cumplen el contrato del mixer: PCM 8 bits con signo, longitud múltiplo de 4 B y pico ≤ `floor(127 / voices)`.
- **Memoria**: el tamaño total de blobs del borrador ronda 25 KB (paleta 64 B, banco 2,0 KB, 3 mapas 1,1 KB, logo 12,8 KB, sprites 3,2 KB, SFX 4,6 KB) y cabe en Chip RAM con holgura; el presupuesto de ejecutable release se mide en R1 con AmigaDOS real (error 103) y se anota en `VALIDATION.md`.

## Procedencia y licencia

- **Arte, paleta, mapas y SFX**: creación propia para este juego (original, sin material de terceros); los blobs de R0 son un borrador procedural determinista sin valor artístico final y se regeneran con `node games/700_arkanoid/assets/gen-draft-assets.mjs`.
- **Música R0**: `assets/amiga/audio/testmod.p61` es el módulo de ejemplo del repo («P61.testmod» de Skylord/Sector 7), usado como banco de pruebas del reproductor P61; su trazabilidad está en `assets/README.md`. En R2 se sustituye por una pieza propia o por un módulo libre cuya URL, autor y licencia (p. ej. CC-BY / dominio público / permiso explícito) queden escritos aquí antes de considerarlo entrega final.
- **Cualquier asset externo** que se incorpore en R1/R2 (gráfico o sonoro) debe añadir su fila con origen, autor, URL y licencia; no se admite arte placeholder como entrega final.

## Cocina y manifiesto

```bash
# R0: genera los blobs borrador en out/assets/700_arkanoid/ (determinista, sin dependencias)
node games/700_arkanoid/assets/gen-draft-assets.mjs

# Genera/actualiza la cabecera C++ desde el manifiesto (no editar a mano)
node tools/assets/gen-manifest.mjs games/700_arkanoid/src/assets.manifest.json

# Gate de sincronización (además de gen-manifest --check)
node tools/check/asset-manifests.mjs
```

El manifiesto `../src/assets.manifest.json` está marcado con `"draft": true` en R0 y apunta a los blobs de `out/assets/700_arkanoid/`; para R1/R2, cuando existan las fuentes definitivas, se cambian las rutas del JSON a su ubicación en `assets/amiga/arkanoid/` o `games/700_arkanoid/assets/` (previa cocina a `out/`) y se regenera la cabecera. El juego consumirá los assets solo por nombre lógico a través del manifiesto (`register_assets` y `app.load<T>`), nunca con `INCBIN` propio.

## Herramientas del pipeline disponibles

| Herramienta | Qué hace | Uso en 700 Arkanoid |
|---|---|---|
| [`tools/assets/gen-manifest.mjs`](../../../tools/assets/gen-manifest.mjs) | Genera `assets.manifest.hpp` (INCBIN + accesores + `register_assets`) desde `assets.manifest.json` y valida tamaños, geometría de bitmap/paleta/sprite/tilemap y contrato de samples (`voices`, pico). | Obligatoria: fuente única de la geometría de los 14 assets; gate `node tools/check/asset-manifests.mjs`. |
| [`tools/assets/gen-sfx-samples.mjs`](../../../tools/assets/gen-sfx-samples.mjs) | Sintetiza SFX PCM8 deterministas (múltiplo de 4 B, pico ≤ `floor(127/voices)`) en un directorio de salida (por defecto `games/500_caverna/assets`). | Patrón para los SFX definitivos; el borrador de 700 replica el contrato en `gen-draft-assets.mjs` y en R1 se puede generalizar/parametrizar para 700. |
| [`tools/assets/hud-atlas.mjs`](../../../tools/assets/hud-atlas.mjs) | Convierte una hoja PNG en atlas planar interleaved por filas (`.bin` Chip + `.hpp` + `.json` + preview) con cuantización y máscara opcional; `--check`/`--selftest`. | Útil si R2 añade iconos de HUD (corazones/vidas, logo por frames) o un tileset atlas; no necesario para el borrador R0. |
| [`tools/assets/gen-caverna-assets.cpp`](../../../tools/assets/gen-caverna-assets.cpp) | Ejemplo del repo de generador C++ host que emite blobs big-endian (bancos de tiles, mapas, paleta) desde arte procedural; se compila con `g++ -std=gnu++23 -I engine/include`. | Patrón para el generador definitivo de ladrillos/mapas/paleta si no se usa `png2amiga`; en R0 el generador es `gen-draft-assets.mjs`. |
| [`png2amiga`](../../../docs/tools/png2amiga-cli.md) (`../png2amiga/build-msvc/png2amiga.exe`) | Pipeline externo PNG/JPG/WebP → Amiga: cuantización OCS/AGA, paleta externa o compartida (`--palette`, `--quantize-from`, `--joint-input`), planar/interleaved, EHB/DPF/HAM, sliced/strips, dither y preview. | Vía prevista para el logo de título y las hojas de sprites definitivas (PNG fuente → `.bpl`/paleta/planar) con paleta `pal` compartida. |
| [`tools/assets/uaf-pack.ts`](../../../tools/assets/uaf-pack.ts) y [`docs/tools/UAF_PACK.md`](../../../docs/tools/UAF_PACK.md) | Empaquetado UAF-R de assets cocinados para carga desde disco. | Opcional en R2 si se mueve la carga a disco; R0/R1 usan assets incrustados por manifiesto. |
| `tools/assets/gen-215-atlas.mjs`, `gen-216-terrain.mjs`, `demo-terrain.mjs`, `sprite-pad.ts`, `png2amiga-viewer-to-asset.mjs` | Generadores/adaptadores existentes para atlas de tiles, terrenos, relleno de sprites y conversión de assets de visor. | Referencia de convenciones de salida y alineación; no se editan desde este hilo. |

Herramienta que **falta** en el pipeline (se anota como propuesta para H6/pipeline, sin tocar `tools/` desde H1): un generador/cocinador genérico de juegos que, a partir de PNG fuente + paleta compartida, emita banco de tiles, mapas y hojas de BOB con la geometría declarada y ejecute `gen-manifest.mjs` en un paso; en R0 se suple con `gen-draft-assets.mjs` dentro de `games/700_arkanoid/`.
