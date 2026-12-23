# Vertical slice 2D: «Caverna» (A500)

Estado: **V0–V3 hechos; V4 en su parte de audio (2026-12-23) y V5 parcial** en `games/500_caverna`: mapa fijo `FixedTileLayerMap<256>`, cámara, jugador con colisión/salto/gravedad, DPF 3+3, ocho enemigos con patrulla/animación, HUD de host, **música P61 + 3 SFX por nombre con `App::audio_init/define_sfx/play_sfx/play_music`** (`src/audio-gate.sh` PASS con detalle `0xca000002`, build por defecto con audio y `-DCAVERNA_NO_AUDIO=1` para desactivarlo), assets 100 % por manifiesto (2 tilemaps + paleta + música + 3 muestras) y presupuesto de sprites/animación. Faltan plataformas ricas, dead-zone de cámara, reacción completa de enemigos y la medición automática de latencia. Nota de rendimiento (2026-12-23): con audio activo por defecto mide **49,65 fps / 143 810 ciclos/frame / 1,014 campos/frame** (PASS); DT-052 (44,37 fps) era el `HostHud::draw` cada 8 frames junto a la IRQ del mixer y se resolvió con `tick` por frame y `draw` cada 128 frames. Este documento fija el primer juego que debe cerrar la API de alto nivel y el presupuesto contra el que se medirá. No es una demo de técnica: es el consumidor real que obliga a que la fachada, el planner, los assets y el presupuesto funcionen juntos.

## 1. Qué se construye

Un **side-scroller de plataformas** para A500, de una sola pantalla de juego y tres minutos de recorrido:

- DPF **3+3** a **320×208**, 50 Hz PAL nominal, con el fondo en PF2 y las plataformas/objetos en PF1.
- Mapa de **256×20 tiles de 16×16** (4096×320 px) usando `FixedTileLayerMap<256>`: 256 es potencia de dos y permite resolver el índice X con desplazamiento.
- Un jugador de 16×24 px, salto, gravedad y colisión contra el tilemap; cámara con dead-zone horizontal y clamp al mundo.
- Ocho enemigos de un tipo, animación de dos frames y reacción simple; cuatro BOBs/sprite hardware como máximo simultáneo.
- HUD de una línea en la franja inferior (8 px): nombre, versión, frames y fps; sin robar ancho al área de juego.
- Audio de una música de fondo y cuatro SFX cortos, disparados por eventos; sin mezclador de más de cuatro voces.
- Carga de assets desde manifiesto generado; ni `INCBIN` ni memcpy en el código de juego.

El objetivo no es la cantidad de contenido: es que el juego se escriba **sin `configure_memory`, `FramePlan`, `Block`, `CopperIntent`, planos ni backend**, y que el frame quepa con margen.

## 2. Presupuesto de la slice

Estos números son el contrato de aceptación; si un cambio los supera, se recorta contenido o se optimiza, no se sube el umbral.

| Recurso | Presupuesto | Medición |
|---|---|---|
| Cadencia | 49,9–50,0 fps PAL, 12 s, `stable=true`, sin frames de 2 campos | `measure-fps` |
| CPU activa del frame | **≤ 55k ciclos** para scroll + juego + sprites + audio + HUD | `prof_clock`/`run-headroom-gate` |
| Coste de pared | ≤ 1 campo por frame; p95 ≤ 1,01 campos | `measure-fps` |
| Memoria de escena | ≤ 160 KiB Chip, con headroom explícito para OS/audio | `remaining_chip()` y matriz de memoria |
| Blitter | ≤ 8k palabras y ≤ 48 jobs por frame | `FramePlan::blit_budget()` |
| Sprites | ≤ 5 canales/placements simultáneos (jugador + cuatro enemigos) | reporte del `SpriteDirector` |
| Audio | 1 música + 4 SFX, ≤ 4 voces DMA; sin underrun en 12 s | `AudioPlan`/`AudioFeeder` |
| Latencia de entrada | cambio visible en el siguiente campo | prueba de secuencia |
| Memoria dinámica | 0 reservas/heap por frame | inspección y contadores |

La base de la 202 ya mide **≈32,6k ciclos** de CPU activa con DPF 3+3 y scroll; la slice deja por tanto **≈22k** para lógica, colisión, cuatro sprites y audio. Si no cabe, se reduce el número de enemigos o el alcance del mapa antes de tocar el DPF o el framebuffer.

## 3. Fases de implementación

| Fase | Entregable | Gate |
|---|---|---|
| **V0 - contrato** | `MiniGame` de alto nivel con `App`/`Screen`/`input`/`present`; sin plomería | HOST-494 compila; revisión de imports |
| **V1 - mundo** | cámara, mapa fijo 256×20, scroll DPF y colisión de cajas | V1 parcial: cámara/mapa/DPF 3+3 y colisión 16×16 contra tiles sólidos; faltan plataformas de mapa ricas |
| **V2 - jugador** | movimiento, salto, gravedad, suelo/plataformas, cámara dead-zone | V2 parcial: movimiento, salto/gravedad y suelo; faltan dead-zone y plataformas |
| **V3 - enemigos y sprites** | ocho actores, animación, prioridad y reacción; cinco canales | V3 parcial: ocho enemigos con patrulla y animación; faltan reacción completa y el presupuesto de cinco canales simultáneos |
| **V4 - audio y HUD** | música + cuatro SFX, HUD 1 línea, eventos de sonido | V4 audio integrado (música P61 + SFX por nombre, `audio-gate.sh` PASS; build por defecto con audio) y HUD 1 línea con nombre/fps; queda la verificación audible en hardware real |
| **V5 - cierre** | carga por manifiesto, sin memoria dinámica, presupuesto congelado | V5 parcial: manifiesto completo (7 assets, `load<T>` HOST-538), sin reservas/heap por frame en el juego; faltan presupuesto congelado con audio en hardware real y `run-headroom-gate` |

### Matriz de Chip RAM por modo (A500)

Fórmulas para presupuestar una escena antes de pedirla (bytes; `row = width_px/8`, `row_cork = row + 2` con fetch $30):

| Elemento | Fórmula | Ejemplos medidos/canónicos |
|---|---|---|
| Playfield single `P` planos | `row * height * P` | 320×208×2 = 16 640; 320×256×4 = 40 960; 320×256×6 (EHB) = 61 440 |
| Mundo bitmap con scroll (227) | `row * world_h * P` + HUD `row_hud * hud_h * P` | 640×256×2 = 40 960 + 640×48×2 = 7 680 → 48 640 |
| DPF 3+3 (PF1 + PF2) | `row * height * 6` (o `row_cork` si corcóscru) | 320×208: 49 920; anillo 240 (Caverna): `40×240×6` = 57 600 |
| Banco de tiles | `tiles * (tile_w/8) * tile_h * P` | 128 tiles 16×16×3 = 12 288 por campo; ×4 planos = 16 384 |
| Mapa de celdas | `cols * rows * 2` (`u16` por celda) | 256×32 = 16 384 por capa (Caverna: 2 capas) |
| Copper doble buffer | `2 * copper_bytes` | 2 × 4 096 = 8 192 |
| Sprites HW (par attached) | `2 canales * 2 estructuras * (2*height + 4) words * 2 B` por par | 16 filas → 2×2×36×2 = 288 B + DATA cocinada |
| Audio (mixer + música) | salida Chip `mixer_buffer_size` (~672 B) + estáticos BSS 960 B; buffer P61 en Chip solo si el módulo lo pide | P61 empaquetado: `p61_sample_buffer_size()` (reserva Chip) |
| Pool recomendado A500 (`game_memory_a500`) | 384 KiB Chip + 448 KiB Slow (conserva 128/64 para el SO) | `App::frame_budget().chip_used/chip_free` (HUD de Caverna) |

Cada fase conserva el juego jugable; no se aplaza la integración al final.

## 4. Dependencias que deben estar cerradas antes de V1

1. La fachada de juego debe permitir el contrato de **30 líneas** (HOST-494) y no obligar a `FramePlan`/`Block`.
2. El planner de intención debe entregar un `FramePlan`/`AudioPlan` y completar por `IntentDone` sin bloquear el bucle.
3. Los assets deben cargarse por nombre desde manifiesto (sprite, tilemap, música, SFX) sin `INCBIN` en el juego.
4. El mapa debe poder declararse con `FixedTileLayerMap<256>` y el pipeline debe generar ese ancho.

## 5. Qué queda fuera

- Multijugador, scroll vertical libre, parallax de más de dos capas y efectos de raster por línea.
- 3D, RPG, aventura, GUI de ventanas y HUD avanzado.
- AGA/A1200; la slice se valida primero en A500 OCS/ECS.
- Contenido artístico definitivo; los placeholders deben ser deterministas y medibles.

La regla es simple: **una slice jugable y medida vale más que diez demos técnicas**. Hasta que V5 pase, no se abre un frente nuevo de contenido.
