# Assets de 700 Arkanoid

Inventario, procedencia y pipeline de los assets de `games/700_arkanoid` (estado R1). Todos los blobs cocinados se generan de forma **determinista** con `gen-assets.mjs` en `out/assets/700_arkanoid/` (nunca se versiona media generada); el manifiesto `../src/assets.manifest.json` los referencia y `tools/assets/gen-manifest.mjs` emite la cabecera `../src/assets.manifest.hpp` (INCBIN + geometría + `register_assets`) y la unidad de bootstrap `../src/assets.manifest.cpp` (`--boot-cpp`, gancho débil `eng_game_register_assets`, DEC-011).

## Inventario de assets

| Nombre lógico | Tipo | Fuente / procedencia | Formato y geometría | Planos / paleta | Blob cocinado |
|---|---|---|---|---|---|
| `levels` | `tilemap` | Mapas propios de 3 niveles (18×10 celdas cada uno, apilados en 18×30) sobre un banco de 10 tiles + fondo; generados por `gen-assets.mjs` | Banco de tiles `[tile][line][plane]` (`bank_stride_words=80`) + mapa de ids BE; `cols=18`, `rows=30` | 5 planos, 32 colores (`kPalette`) | `bricks.bank.dat` (1 760 B) + `levels.map.dat` (1 080 B) |
| `bricks` | `sprite` | Arte propio procedural: 10 frames de ladrillo (colores por fila, agrietados, fuerte, oro y especial con estrella) | BOB `InterleavedPair` cookie-cut: ventana 32×16 (arte 16×16 + guarda), 16 frames, `frame_stride=640` | 5 planos + máscara 1 bit | `bricks.bob` (10 240 B) |
| `paddle` | `sprite` | Arte propio: paddle 32×8 con bisel cian, cuerpo crema y franja magenta | Ventana 64×8 (arte 32×8 + guarda), 1 frame, `frame_stride=640` | 5 planos + máscara | `paddle.bob` (640 B) |
| `paddle_wide` | `sprite` | Arte propio: paddle ancho 48×8 para el power-up | Ventana 96×8 (arte 48×8 + guarda), 1 frame, `frame_stride=960` | 5 planos + máscara | `paddle_wide.bob` (960 B) |
| `ball` | `sprite` | Arte propio: bola 8×8 (radio 4 px, brillo y sombra) centrada en ventana 16×16, 2 frames de animación | Ventana 32×16, 2 frames, `frame_stride=640` | 5 planos + máscara | `ball.bob` (1 280 B) |
| `powerup` | `sprite` | Arte propio: cápsula 12×8 con rombo magenta y destello, 2 frames | Ventana 32×16, 2 frames, `frame_stride=640` | 5 planos + máscara | `powerup.bob` (1 280 B) |
| `logo` | `sprite` | Arte propio: «ARKANOID» 192×48 con degradado oro/naranja, contorno violeta, sombra y destellos | Ventana 384×48 (arte 192×48 + guarda), 1 frame, `frame_stride=23040` | 5 planos + máscara | `logo.bob` (23 040 B) |
| `digits` | `sprite` | Arte propio: dígitos 0..9 en fuente 5×7 sobre **celda 8×8 opaca de color 0** (redibujar borra el glifo anterior) | Ventana 32×8 (celda 8×8), 10 frames, `frame_stride=320` | 5 planos + máscara | `digits.bob` (3 200 B) |
| `hud_labels` | `sprite` | Arte propio: «SCORE», «LV», «LIVES» en una tira 320×8 (fuente 5×7 con sombra) | Ventana 640×8 (arte 320×8 + guarda), 1 frame, `frame_stride=6400` | 5 planos + máscara | `hud_labels.bob` (6 400 B) |
| `texts` | `sprite` | Arte propio: 12 frames de texto de 192×8 (título, PRESS FIRE on/off, GAME OVER, BALL LOST, RETURN on/off, YOU WIN, ALL CLEAR, SCORE, HI) | Ventana 384×8 (arte 192×8 + guarda), 12 frames, `frame_stride=3840` | 5 planos + máscara | `texts.bob` (46 080 B) |
| `theme` | `music` | **Propia**: `assets/gen-music.mjs` genera `out/assets/700_arkanoid/theme.mod` (ProTracker M.K., 2 patrones Am–F–C–G, 6 muestras sintetizadas: bajo, melodía, bombo, caja y charles; sin material de terceros) | Módulo Protracker de 6 288 B; `PtPlayer` con máscara `0x0E` (música en AUD1..AUD3; AUD0 para el mixer de SFX) | `AudioMode::Game` (DEC-009, revisado): música en AUD1..AUD3 + mixer en AUD0 | se incrusta desde `out/assets/700_arkanoid/theme.mod` (6 288 B), regenerado por `src/prebuild.sh` |
| `bounce` | `sample` | SFX propio sintetizado por `gen-assets.mjs` (rebote en paddle/pared) | PCM 8 bits con signo, mono, 800 B, `voices=2`, pico ≤ 40 (límite `floor(127/2)=63`) | — | `bounce.raw` (800 B) |
| `brick` | `sample` | SFX propio (rotura de ladrillo) | PCM 8 bits con signo, 1 000 B, `voices=2`, pico ≤ 56 | — | `brick.raw` (1 000 B) |
| `powerup_sfx` | `sample` | SFX propio (recoger power-up) | PCM 8 bits con signo, 1 200 B, `voices=2`, pico ≤ 48 | — | `powerup.raw` (1 200 B) |
| `gameover` | `sample` | SFX propio (pérdida de vida / game over) | PCM 8 bits con signo, 1 600 B, `voices=2`, pico ≤ 60 | — | `gameover.raw` (1 600 B) |

Notas de nomenclatura: el sprite del power-up se llama `powerup` y su muestra `powerup_sfx` porque `AssetTable`/`Assets` indexa todos los tipos por un nombre único; `sfx` es prefijo lógico de muestra. La paleta no es un asset de bloque: el juego declara los 32 colores en `GameDisplay.palette` (`kPalette` en `main.cpp`, idéntica a la del generador), porque `eng::Assets::kMaxBlocks = 16` y los 15 assets + el segundo bloque del tilemap ya agotan el presupuesto de bloques.

## Formato de las hojas de sprites (InterleavedPair)

- Cada frame se empaqueta en filas físicas `(y, plano)` con `[imagen k palabras][guarda k][máscara k][guarda k]`, `k = W_arte / 16`, y `width` del manifiesto = ventana = `2 * W_arte` (arte + guarda). Con `shift = x & 15 != 0` el blit lee `k+1` palabras usando la guarda; con `shift = 0` lee `k` palabras (la guarda solo ocupa espacio).
- `layout: "interleaved"`, `draw: "cookie_cut"`, `mask_pack: "interleaved_pair"`: un solo `Screen::sprite` = un job = un blit de `height = alto * 5` filas sobre bitplanes intercalados (DEC-010). El generador de manifiesto marca estas hojas con guarda con `d.pair_guarded = true`, de modo que el dibujo procesa solo las palabras de arte (+1 con `shift`) y caben pegadas al borde derecho; el par denso (`width = W`, `[imagen k][máscara k]`) mantiene el camino de ventana completa.
- La máscara es opaca en el arte (color 0 incluido si se pinta) y transparente fuera; `digits` usa celda 8×8 con máscara completa para borrar glifos antiguos; `texts` frames «off» usan la misma máscara que su par «on» con píxeles en color 0 (parpadeo sin borrar el fondo).
- La bola concentra su arte en el núcleo 8×8 (x,y 4..11 de la ventana 16×16): la restauración del juego limpia exactamente esa caja y no quedan píxeles fuera.

## Límites y memoria

- **Display**: 320×256 PAL, 5 planos, 32 colores OCS; sin EHB/6 planos ni paleta extra.
- **Bloques**: `eng::Assets::kMaxBlocks = 16` (tilemap = 2 bloques: banco + celdas; 9 sprites; música; 4 muestras = 16). `AssetTable::kMaxAssets = 16` (14 entradas en tabla: la tilemap no va a la tabla de nombres).
- **Tamaño**: blobs propios ~ 80 KB (sprites 89 280 B incl. logo/texts; banco+mapa 2 840 B; SFX 4 600 B) + módulo de música 5 240 B; el `.exe` release A500 mide **344 696 B** (62,7 % del presupuesto de 550 000 B, ver `VALIDATION.md`).
- **Chip RAM**: perfil de juego 384 KiB; los bloques DMA (sprites, banco, música, muestras) los copia `Assets` a Chip y caben con holgura.

## Procedencia y licencia

- **Arte, mapas, paleta y SFX**: creación propia para este juego, generada proceduralmente por `games/700_arkanoid/assets/gen-assets.mjs` (original, sin material de terceros).
- **Música**: `assets/amiga/audio/testmod.p61` es el módulo de ejemplo del repo («P61.testmod» de Skylord/Sector 7, trazabilidad en `assets/README.md`), usado como banco de pruebas del reproductor P61 en demos y `500_caverna`. En R2 se sustituirá por una pieza propia o por un módulo libre cuya URL, autor y licencia queden escritas aquí antes de considerarlo entrega final.
- Cualquier asset externo que se añada debe incluir su fila con origen, autor, URL y licencia.

## Pipeline

```bash
# 1) Genera los blobs en out/assets/700_arkanoid/ (determinista, sin dependencias)
node games/700_arkanoid/assets/gen-assets.mjs

# 2) Regenera la cabecera y la unidad de bootstrap generadas desde el manifiesto
node tools/assets/gen-manifest.mjs games/700_arkanoid/src/assets.manifest.json --boot-cpp

# 3) Gate de sincronización del manifiesto
node tools/check/asset-manifests.mjs
```

`src/prebuild.sh` ejecuta los pasos 1 y 2 automáticamente en cada `tools/build/build-demo.sh games/700_arkanoid`. `assets.manifest.hpp` y `assets.manifest.cpp` están marcados como GENERADOS (no se editan a mano; el checker `api-contract` los omite por política, DEC-007). El generador está en `gen-assets.mjs` (sustituye al borrador R0 `gen-draft-assets.mjs`, retirado).
