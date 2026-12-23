# Análisis de cierre del API de juego 2D (A500; A1200/AGA aplazado)
> **Alcance vigente (2026-12-13): solo A500/OCS.** El cierre activo del API y del engine se hace contra A500; A1200/AGA queda **aplazado** hasta que el API y el engine estén maduros. B5 y J5 se conservan como referencia futura, no como gate ni deuda de la fase actual.


Este documento es una **síntesis de análisis**, no una segunda fuente de estado: el estado canónico de cada frente sigue en su roadmap (tabla de fuentes abajo). Su objetivo es responder a una pregunta concreta: **qué falta para que el API permita cerrar juegos 2D robustos en A500 y A1200, con buen uso de los recursos de hardware y rendimiento máximo en animación y sonido**, y en qué orden atacarlo.

## Fuentes canónicas

| Tema | Documento |
|---|---|
| Estado global del engine y rumbo | [ROADMAP_UNIFICADO.md](ROADMAP_UNIFICADO.md) |
| Fachada de juego (App/Screen/assets/escenas) | [ROADMAP_GAME_API.md](ROADMAP_GAME_API.md), [PUBLIC_GAME_API.md](../../engine/architecture/PUBLIC_GAME_API.md), [GAME_API_TWO_LEVELS.md](../../engine/architecture/GAME_API_TWO_LEVELS.md) |
| Vertical slice 2D y presupuesto de aceptación | [ROADMAP_VERTICAL_SLICE_2D.md](ROADMAP_VERTICAL_SLICE_2D.md), [games/500_caverna](../../../games/500_caverna/README.md) |
| Sprites, BOBs y capa de juego | [ROADMAP_JUEGO_SPRITES_BOBS.md](ROADMAP_JUEGO_SPRITES_BOBS.md), [SPRITE_DIRECTOR.md](../../engine/architecture/SPRITE_DIRECTOR.md) |
| Sonido | [ROADMAP_AUDIO.md](ROADMAP_AUDIO.md), [GAME_AUDIO.md](../../engine/architecture/GAME_AUDIO.md), [AUDIO_MIXER.md](../../engine/architecture/AUDIO_MIXER.md) |
| Recursos, E/S y carga | [ROADMAP_RESOURCES.md](ROADMAP_RESOURCES.md), [LEVEL_API_STATUS.md](../../engine/architecture/LEVEL_API_STATUS.md) |
| Coste de frame y presupuesto de bus | [ZERO_COST_FRAME_PATH.md](../../engine/architecture/ZERO_COST_FRAME_PATH.md), [BUS_BUDGET.md](../../engine/architecture/BUS_BUDGET.md) |
| Deuda y fallos abiertos | [ROADMAP_DEUDA_TECNICA.md](ROADMAP_DEUDA_TECNICA.md) |

## 1. Veredicto

El API 2D de A500 está en **beta usable**: existe un camino canónico completo (App + Screen + SpriteDirector + capas de scroll/Level + Anim + AudioSystem + input + assets + pila de escenas) y un consumidor real, `games/500_caverna`, que corre a **49,82 fps estático y 49,87 fps con entrada sostenida** con DPF 3+3 y nueve actores. No es un esqueleto vacío: el coste cero del frame está medido y hay presupuestos por subsistema.

No está todavía **cerrado ni es robusto para cualquier juego**. Faltan tres bloqueos de producto y dos frentes de plataforma:

1. **Ciclo de vida dinámico de actores**: el camino canónico (`SpriteDirectorPass` + `request_emit`) ya publica altas/bajas (proyectiles de la Caverna a 49,59 fps); queda la prueba de estrés, la colisión de proyectiles y el camino legacy de la 064.
2. **Assets de juego completos**: el manifiesto cubre bitmap, sprite y música, pero no hay tipo `sfx`/muestra, ni `tilemap` como asset de fachada, ni decodificación tipada `app.load<T>`.
3. **Sonido de juego cerrado**: el bug de one-shot del mixer (074), el coste medido del mixer en emulador, el ritmo de IRQ del streaming y el cuelgue de OctaMED siguen abiertos; `GameAudio` no está integrado en `App` y el mixer es de configuración fija.
4. **Gestión de recursos no exigible**: hay modelo y presupuestos, pero `App::start()` fija el perfil OCS/A500, no hay matriz de Chip RAM por modo, ni informe de presupuesto unificado por frame, ni degradación automática al superarlo.
5. **A1200/AGA (APLAZADO, no bloquea el cierre A500)**: el build 68020/AGA, el runner A1200 y el perfil `aga_a1200` existen, pero la fachada compone siempre con `ocs_a500` y solo el port DK se ha verificado en A1200.

En una frase: **la técnica de animación está esencialmente resuelta para A500; lo que falta es el contenido, el sonido y la exigibilidad de presupuestos. A1200/AGA queda aplazado.**

## 1.1 Estado de cierre (2026-12-23)

- **J0 (ciclo de vida dinámico) — cerrado en API**: alta/baja canónica con `SpriteDirectorPass`/`emit` y `request_emit` (Caverna: proyectiles con colisión/respawn), estrés host **HOST-537** (200 ciclos con 2 pares *attached* + anillo de 3 simples; ids invalidados, emisiones `ok`, canales válidos, `refresh_positions` sin diferir DATA) y `collision-gate.sh` PASS. El camino legacy de la 064 queda declarado legacy (no es el camino de la fachada).
- **J1 (assets) — cerrado**: el manifiesto soporta `bitmap/sprite/music/sample/tilemap/palette`; `Assets::load<T>` cubre los cuatro dominios (`HOST-538`: `AudioSample`, `Sprite`, `MusicModule`, `TilemapView`); Caverna registra 7 assets (2 tilemaps + paleta + música + 3 SFX) por manifiesto, sin `INCBIN`/memcpy en el juego; `asset-manifests` OK.
- **J2 (audio de juego) — API cerrada; hardware pendiente**: `App::audio_init/define_sfx/play_sfx/play_music`, `GameAudio` en el backend (política de voces/ducking, poda por frame en `App`, música en VBlank) y `games/500_caverna/src/audio-gate.sh` PASS (música P61 + ≥2 SFX aceptados, detalle `0xca000002`). Buffers de plugins del mixer en **BSS estático** (no exige Slow/Fast). OctaMED/AHX fuera del cierre A500 (P61/Protracker). Medición WinUAE 2026-12-23 con audio por defecto: **49,65 fps / 143 810 ciclos/frame / 1,014 campos/frame** (PASS; el pico de 44,37 fps era `HostHud::draw` cada 8 frames más la IRQ del mixer, **DT-052** resuelta con `tick` por frame y `draw` cada 128 frames). **Sonda CIA-B (`CAVERNA_CIA_PROBE`, `os::ticks_now` con CIA-B Timer A):** trabajo update+render 2 992/10 691 ticks (medio/máx) con audio vs 2 717/10 033 sin audio → audio ≈ 2,75 k ciclos/frame (1,9 % del campo) de media; bloque HUD 4 666 ticks máx cada 128 frames (overlay de host, latencia UaeLib del emulador). WinUAE se acepta como emulador de confianza; no se exige A500 físico.
- **J4 (presupuesto exigible) — parcial**: `FrameBudgetReport::within_budget()`/`over_budget_flags()` en `App` (HOST-494); Caverna degrada con `within_budget()`; matriz de Chip RAM por modo en `ROADMAP_VERTICAL_SLICE_2D.md`; **DT-032 resuelta** (protección del bloque activo en `SchedulerT`/`Plan` + caso en `HOST-214`); DT-017 parcial (221 resuelta y 49,92 fps PASS; pendientes 130/132/214/071).
- **Consumidor de intención pura**: 227 usa `run_demo` + `eng::BitmapStage` (planner §7 con `ScenePlan`, ya no nombra `FlatScrollLayer`) + `SpriteDirectorPass` + `HudTextRow` (sin compositor/memoria/`configure_memory`/Copper en el juego); `HudStrip::clear` O(bytes) y `HudTextRow` delta (**HOST-536**); arte rediseñado (atardecer procedural, sierras, sprites con paletas diferenciadas) y **VERIFICADA** con mediana **49,10 fps PASS**. `eng::TilemapWorld` + `apply_scene_plan` (`HOST-539`) es el planner de Caverna (Dpf) y `500_caverna` ya no nombra `DpfWorld`; `eng::BitmapStage` hace lo propio en 227 (`Single`), ambos con cámara acotada/toroidal desde `ScrollPlan`.
- **Pendiente para «API cerrado»** (§8): criterio 2 (V5 con audio/budget medidos en WinUAE, emulador de confianza), criterio 4 (informe con fallo tipado en `start()` y umbrales de budget), criterio 6 (resto de DT-017), criterio 7 (docs) y que el `App` posea el objeto motor/geometría runtime (§7); J5 (A1200/AGA) aplazado.

## 2. Lo que ya está cerrado y con evidencia

| Área | Estado | Evidencia principal |
|---|---|---|
| Bucle y fachada | `App` con `init/update/render`, escenas apiladas, input, `present`, modo async de blits, perfil de memoria | `games/000_template`, `games/500_caverna`, HOST-234/240/494 |
| Display y composición | `GameDisplay` declarativo, DPF 3+3, bandas, `copper::Plan`, doble buffer, perfiles de límites | demos 202/203/204/205/213, 500_caverna |
| Dibujo | `Screen` con primitivas, sprites BOB, bitmap planar, C2P, texto/HUD | HOST-232/324; demos 117/122/213 |
| Intención / planner | `IntentQueue` no bloqueante (ticket inválido/retry), `DrawRecipe`/`DrawLayer` con backpressure, `DrawPlanner` (Rect/Line/Text/Sprite) + `SoundPlanner` + `IntentDone` | HOST-368/369/495 |
| Sprites HW y BOBs | `SpriteDirector` + allocator exacto por línea, attached, cadenas DMA, rearme vertical, palette bands, parcheo por placement, alta dinámica por `request_emit` | HOST-003/416/427/428/485; demos 214/216/217/219/221; 500_caverna con proyectiles (49,59 fps) |
| Capa de juego de sprites | Actores compuestos, trayectorias/formaciones/pool, mecanismos, FastCopy, secuenciador | HOST-429…438; demos 063/064/065/126/064 |
| Scroll y tilemaps | `ScrollSpec`, tiras y corcóscru, `Level`/`MapBundle`, objetos, colisión, paginación, **`scene::DpfWorld`** (BG+FG+actores) | HOST-244/405…413; demos 203/204/205/206/207/208/213; 500_caverna 49,67 fps |
| Audio (base) | Modos y cuotas de canales, mixer Photon, P61/Protracker, codecs (ZX0, aPLib, FibDelta, ADPCM, ACP1), streaming por piezas, mensajes | HOST-005/239/257/269/270/271/357…361; demos 058–062/216/217/277/278 |
| Recursos | `AssetCache` con LRU/prioridad/refcount, VFS, `.engz`, HUNK/`.englib` con ownership | HOST-245/246/254/258/400…410; demos 211/212 |
| Presupuesto de frame | Camino de coste cero, `FramePlan`/`BlitBudget`, `AudioBudget`, `SpriteBudget`, modelo de bus A500 | HOST-388/439; 213 a 49,92 fps; [ZERO_COST_FRAME_PATH.md](../../engine/architecture/ZERO_COST_FRAME_PATH.md) |

## 3. Bloqueos actuales (P0)

### B1 — Ciclo de vida dinámico de actores

**Estado 2026-12-23: J0 cerrado en API** (estrés HOST-537 + colisión/respawn en Caverna con `collision-gate.sh` PASS). El texto siguiente es el diagnóstico original.

**El camino canónico ya publica altas dinámicas.** La Caverna dispara proyectiles con `m_dir.add` dentro de `update` + `SpriteDirectorPass::request_emit`; la pasada recompone y el compositor reemite al cambiar la estructura. Medido con `--joy 1:fire`: **49,59 fps emulados, 143 037 ciclos/frame, 1,008 campos, `stable=true`**; la secuencia canónica muestra los proyectiles sin artefactos. HOST-485 verifica que `refresh_positions` rechaza un actor nuevo no representado y obliga a `emit`.

El fallo de la 064 queda acotado al camino **legacy** (`SpriteScene` directo y su publicación de copperlist), no al API de juego. Cierre que queda: prueba de estrés de alta/baja (varias balas, muerte y reutilización de canal), colisión de proyectiles y retirar el workaround de la 064 o declararlo explícitamente legacy.

### B2 — Assets de juego completos

**Estado 2026-12-23: J1 cerrado** (manifiesto con sample/music/tilemap/sprite; `Assets::load<T>` en HOST-538; Caverna usa los 7 assets por manifiesto; `asset-manifests` OK). Queda llevar el mismo camino a consumidores nuevos (227 usa arte procedural).

El manifiesto generado (`tools/assets/gen-manifest.mjs`) resuelve bitmap, sprite (con geometría) y música, y `Assets` los registra por nombre. Faltan:

- **Muestras/SFX**: no hay `kind:"sample"` ni registro en `SampleBank`; `GameAudio` existe pero se cablea a mano y el juego no tiene `app.play_sfx("boom")`.
- **Tilemap como asset de fachada**: `Level` abre un `MapBundle` y funciona, pero `app.assets().tilemap("n")` sigue siendo objetivo de [ROADMAP_GAME_API.md](ROADMAP_GAME_API.md) §7.
- **Carga tipada**: `app.load<T>` con decodificación (`Sprite`, `Music`, `Tilemap`, `Sample`) sigue siendo objetivo; existe `res::load<Tag>` y carga asíncrona, pero no el tipo de dominio resuelto.

Progreso 2026-12-13: Caverna registra tilemaps `kind:"tilemap"` y paleta desde manifiesto, usa `app.load<TilemapView>` y alimenta XLimited con el banco del asset; `app.play_sfx(name)` resuelve muestras por nombre. Falta llevar el mismo camino a todos los consumidores.

Cierre exigible: manifiesto con `sample` y `tilemap`, `Assets::sfx/tilemap`, `SampleBank` registrado desde manifiesto, y la Caverna usando **solo** assets de manifiesto (mapa, sprites, música y SFX) sin `INCBIN` en el juego.

### B3 — Sonido de juego cerrado

**Estado 2026-12-23: API cerrada y coste medido con CIA en WinUAE (emulador de confianza)** (`App::audio_init/define_sfx/play_sfx/play_music`, `GameAudio` en backend, `audio-gate.sh` PASS; plugin buffers en BSS; sonda `CAVERNA_CIA_PROBE`). **Pendiente**: streaming IRQ rate y decisión tomada: OctaMED/AHX fuera del cierre A500 (P61/Protracker).

Lo que falta para «gestión de sonido robusta»:

| Hueco | Evidencia | Consecuencia |
|---|---|---|
| Bug one-shot del mixer (074) | Muestras de 074/076 generadas a ±127 y longitudes no múltiplas de 4: incumplen `AUDIO_MIXER.md`; corregido el generador (±31 y 4 B) y el manifiesto valida `sample` | Falta verificación audible en hardware real |
| Coste del mixer en emulador | 2–5 fps con mixer frente a ~3,7 % esperado en A500; sin verificar en hardware real | No se puede afirmar presupuesto de audio |
| Ritmo de IRQ del streaming | ~34× más rápido que `AUDxPER × AUDxLEN`; demo 272 sin verificar | Streaming desde disquete no fiable |
| OctaMED | `_startmusic` cuelga en el modo que espera frames | Formato de título no usable |
| Mixer de configuración fija | `MIXER_SINGLE`, `AUD0`, 4 voces software, 11 kHz; `GameSfxOnly` no reconfigura en runtime; `MIXER_MULTI` existe como opción de build pero no se usa ni valida en el camino de juego | Sin reparto dinámico de los 4 canales ni 8+ voces validado |
| `GameAudio` fuera de `App` | La política de banco/cooldown/prioridad/ducking se cablea manualmente | El juego vuelve a ver fontanería |

Cierre exigible: `app.play_sfx`/`play_music` por nombre, 1 música + 4 SFX sin underrun en 12 s, informe de voces/canales, coste medido con contador CIA o hardware real, y decisión explícita sobre OctaMED/AHX (soportado o fuera de alcance).

### B4 — Presupuesto de recursos no exigible

**Estado 2026-12-23: avance J4**: `FrameBudgetReport` incluye `within_budget()`/`over_budget_flags()` (HOST-494) y Caverna lo usa para `budget_tight`; matriz de Chip RAM documentada en `ROADMAP_VERTICAL_SLICE_2D.md`. Siguen abiertos DT-032 (parcheo seguro de lista activa) y DT-017 (crash a ROM) y el fallo tipado de escena imposible en `start()` (existe `StartError` para display/memoria/bus).

La base es buena: memoria Chip tipada, `MemoryManager` por bancos, `validate` de composición, modelo de bus con preflight, `BlitBudget`, `AudioBudget`, `SpriteBudget` y política de Fast RAM. Pero:

- `App::start()` usa el perfil `GameDisplay::limits` (por defecto `ocs_a500`) y el preflight de bus solo tiene modelo A500; declarar `aga_a1200` es opt-in y aún no está validado en el runner A1200.
- No existe una **matriz de Chip RAM por modo** (planos, DPF, EHB, páginas de tiles), prometida en el roadmap del vertical slice.
- `SpriteBudget` marca avisos, pero el juego no recibe un **informe único de frame** (sprites + blits + copper + audio + bus) ni una política de degradación cuando se supera.
- Siguen abiertas DT-032 (parcheo de la copperlist activa puede corromperla), DT-030 (214 fuera de presupuesto) y DT-017 (crash a ROM tras READY en varias demos, incluidas de fachada).

Cierre exigible: perfil de display elegido por `HwInfo`/target, informe de presupuesto consultable desde `App`, matriz de memoria por modo en docs, y contrato de parcheo seguro (solo lista inactiva o validación de la activa) con test host.

### B5 — A1200/AGA

Existen el build `TARGET_MACHINE=A1200` (`-m68020 -DK_AGA=1`), el runner A1200 aislado (2445/2446), el sondeo `hw::is_aga`, el perfil `aga_a1200`, límites con `FMODE` y la declaración de bus de 64 bits en el backend bajo `K_AGA`. Pero:

- Solo el port DK (NES) está verificado en A1200.
- `GameDisplay::limits` existe con `aga_a1200`, pero el defecto sigue siendo OCS y la composición AGA no está validada: una primera prueba de la Caverna en A1200 con el perfil AGA no alcanzó READY (queda por aislar si es composición, memoria o arranque); es el gate de J5.
- El modelo de bus es solo A500; no hay presupuesto A1200/AGA.
- El *CPU Blit Assist* de A1200 sigue solo en roadmap ([ROADMAP_JUEGO_SPRITES_BOBS.md](ROADMAP_JUEGO_SPRITES_BOBS.md) §CPU Blit Assist).

Impacto: «A1200» hoy significa «el binario arranca», no «el API ofrece ventajas AGA». Se puede cerrar A500 primero y A1200 después, pero el objetivo debe declararse.

## 4. Rendimiento de animación: qué falta para el máximo

El camino actual ya aplica las palancas caras:

- Coste cero del frame: nada de `memset`/`memcpy`/objetos grandes en el bucle.
- Asignación exacta de canales por línea y reutilización vertical, con cadenas DMA (219) que reducen 304→114 palabras de copperlist.
- `refresh_positions`: si solo cambian posiciones y el frame de animación, no se re-ejecuta el allocator ni se reemite la estructura; solo se parchean `POS/CTL`.
- Parcheo por placement, no por canal, con tabla semántica que sobrevive a frames.
- Cookie-cut interleaved en un solo blit y copia opaca con padding para DPF.
- Presupuestos y reporte de sprites, culling y orden incremental por Y.

Lo que falta para exprimir la máquina, por valor:

1. **Ciclo de vida dinámico** (B1): sin él no se puede ni medir un juego real con proyectiles.
2. **Arbitraje de paleta con 5+ planos/EHB** (declarado pendiente en F7): es el techo para escenas ricas con sprites y playfield.
3. **Bending y Free Form**: bending está hecho (220); Free Form sigue experimental (212) y el pacing Jim Power DATA-por-línea (215) no está verificado. Son las técnicas de fondos vivos sin gastar planos.
4. **A1200**: `FMODE` 64 bits en Blitter y *CPU Blit Assist* de 32 bits; el render por CPU en A1200 puede ser mucho más barato que en 68000.
5. **Anclaje por frame y hitboxes de animación**: hoy se rechazan cajas parciales y no hay tipo de hitbox que siga a la animación.
6. **Telemetría de coste real en `App`**: el juego debería poder leer el coste del frame y el presupuesto restante, no solo los contadores de debug.

Regla de cierre: ninguna de estas mejoras se acepta si baja el gate de 50 fps o rompe la cadencia uniforme.

## 5. Sonido: contrato objetivo

El contrato para poder decir «sonido de juego cerrado»:

- `app.play_music("level1")` y `app.play_sfx("boom")` por nombre; sin `P61_*`, `reserve<AudioTag>`, `os::set_frame_task` ni formatos en el código de juego.
- 1 música de fondo + 4 SFX simultáneos sin underrun en 12 s, con presupuesto de voces y canales visible.
- Mezcla sin picos de frame: medir con la IRQ de audio y el `MixerCalcTicks`/contador CIA, y decidir si se usa la vía `MIXER_EXTERNAL_IRQ_DMA` para que el IRQ/DMA los lleve el motor.
- Canales: reparto estático documentado (música en AUD1, mixer en AUD0, dos libres) o salto a `MIXER_MULTI` para 8 voces si el juego lo pide; en ambos casos, validado en hardware real.
- Formatos: P61/Protracker como camino de juego; OctaMED y AHX explícitamente soportados o fuera de alcance.

Sin esa medición, el rendimiento de audio en el emulador no es evidencia del hardware real (el propio `AUDIO_MIXER.md` lo advierte).

## 6. Gestión de recursos: modelo actual frente al objetivo

| Recurso | Ya existe | Falta para «máximo y robusto» | Gate propuesto |
|---|---|---|---|
| Chip RAM | Bancos tipados, pools por perfil, headroom, páginas de tiles | Matriz por modo (planos/DPF/EHB/páginas), informe en `App`, fragmentación residual | Matriz documentada + Caverna ≤160 KiB con headroom |
| Bus DMA | Modelo A500 con preflight, ventanas medidas | Modelo A1200/AGA y enforcement por frame | Informe de slots por frame y aviso real |
| Blitter | `FramePlan`, `BlitBudget`, camino async, cola de intención | Arbitraje único con BOBs/clear/copper y deadline | ≤8k palabras y ≤48 jobs en la slice |
| Sprites | Allocator exacto, presupuesto, reporte | Ciclo dinámico y degradación automática visible al juego | 5 canales simultáneos en la slice, sin gap |
| Audio | `AudioPlan`, `AudioBudget`, modos, eventos | Reconfiguración en runtime y medición real | 4 voces + música sin underrun ni picos |
| Copper | Planes, doble buffer, parcheo por placement | Contrato seguro de parcheo (DT-032) y presupuesto de palabras | Test host de lista inactiva y límite de palabras |
| CPU | Sin heap, capacidad fija, Fast RAM para código/datos CPU | Perfil de rendimiento visible y uso de Fast para tareas no DMA | 0 reservas/frame y presupuesto ≤55k ciclos en la slice |

## 7. Plan de cierre propuesto (J0–J6)

Orden por dependencia y valor. Cada fase debe respetar los gates de la 500_caverna.

| Fase | Entregable | Gate de cierre | Depende de |
|---|---|---|---|
| **J0 — ciclo de vida dinámico** | Alta/baja canónica entregada (Caverna: proyectiles con `request_emit`; HOST-485); estrés y camino legacy 064 | Balas en 1 canal a 50 fps (49,59 medidos), alta/baja y colisión de proyectiles | — |
| **J1 — assets de juego** | `sample` y `tilemap` en manifiesto; `Assets::sfx/tilemap`; `SampleBank` desde manifiesto | Caverna carga todo por manifiesto; HOST del generador | — |
| **J2 — audio de juego** | Muestras del mixer ya conformes (074); `app.play_sfx`, `GameAudio` en `App`; medición real; decisión OctaMED/AHX | 1 música + 4 SFX, 0 underrun en 12 s, 50 fps; informe de voces | J1 |
| **J3 — slice V4/V5** | Audio, plataformas ricas, dead-zone, reacción de enemigos, latencia, sin placeholders | Presupuesto congelado: 50 fps, ≤55k ciclos, ≤160 KiB Chip, ≤8k palabras, 0 heap/frame | J0–J2 |
| **J4 — presupuesto exigible** | Perfil por `HwInfo`/target, informe único de frame, matriz Chip, contrato de parcheo seguro | Informe dentro de umbral y fallo rápido si no cabe; HOST de parcheo | J3 |
| **J5 — A1200/AGA** | Display AGA en el camino de juego (`FMODE`, 8 planos, `aga_a1200`), bus A1200, slice en runner A1200 | Misma slice a 50 fps en A1200 (o suelo documentado) con visión | J3/J4 |
| **J6 — robustez y QA** | DT-017 y DT-032 cerrados o acotados; flota de regresión; batería de estrés | Cero crashes conocidos en arranque/READY/salida; gates verdes | continuo |

La secuencia recomendada es **J0 y J1 en paralelo, después J2, después J3**; J4 puede empezar con J3 y J5 tras J4. No abrir 3D, RPG, aventura, GUI avanzada ni CD32 hasta que J0–J4 estén cerrados: son frentes independientes y no desbloquean el juego 2D.

## 8. Criterio de «API cerrado»

Se puede declarar cerrado el API de juego 2D cuando:

1. Un juego de ejemplo compila con **un solo include** (`eng/api/api.hpp`) y un arranque sin plomería (`run_demo` o equivalente), sin `configure_memory`, `FramePlan`, `Block`, `CopperIntent`, planos ni registros.
2. La 500_caverna V5 cumple el contrato de [ROADMAP_VERTICAL_SLICE_2D.md](ROADMAP_VERTICAL_SLICE_2D.md) §2: 50 fps, ≤55k ciclos, ≤160 KiB Chip, ≤8k palabras/48 jobs, ≤5 canales de sprite, 1 música + 4 SFX sin underrun, latencia al siguiente campo, 0 reservas/frame.
3. Existe una prueba de **alta/baja dinámica** (balas/enemigos) a 50 fps y con visión válida.
4. El informe de presupuesto del frame es consultable desde `App` y una escena imposible falla en `start()` con error tipado, no en mitad del juego.
5. La misma slice corre en A1200 con perfil AGA (o el alcance A1200 queda explícitamente recortado y documentado).
6. La flota de regresión está verde o con deuda declarada; DT-017 (crash a ROM) y DT-032 (parcheo de lista activa) están cerrados o acotados con test.
7. La documentación tiene una única fuente de estado y los gates `encoding`, `links`, `doc-index`, `demo-docs` y `md-wrap` pasan.

## 9. Riesgos y decisiones abiertas

- **No rediseñar el motor para cerrar el API.** El camino de intención y las tres estrategias de composición (Single/Dpf/Bands) ya están decididos; el trabajo es cerrar huecos, no abrir un compilador de escenas general.
- **A1200: alcance explícito.** Empezar por display AGA y presupuesto; dejar *CPU Blit Assist* para una fase posterior. Si no se valida en el runner A1200, no se anuncia soporte.
- **Audio: medir antes de optimizar.** El emulador exagera el coste del mixer; la decisión de voces/canales debe basarse en CIA o hardware real, no en fps emulados.
- **Un solo formato de música de juego** (P61 o Protracker) para el cierre; OctaMED/AHX como extra solo si hay presupuesto de validación.
- **Compatibilidad 68000 como base.** Cualquier ruta 68020/AGA debe ir tras el target y seguir pasando `asm-audit`; no contaminar el binario A500.

## 10. Higiene de roadmaps (hallazgos de esta revisión)

Hay deriva de estado entre documentos que conviene corregir al tocar cada frente, para que el análisis no se apoye en datos viejos:

- [ROADMAP_GAME_API.md](ROADMAP_GAME_API.md) abre diciendo que el contrato de 30 líneas «aún no compila del todo», pero la plantilla y la Caverna ya usan la fachada; el hueco real es de assets/audio, no de compilación.
- [ROADMAP_AUDIO.md](ROADMAP_AUDIO.md) A4 marca aPLib como pendiente, pero `engine/include/eng/audio/aplib.hpp` y `support/aplib_68000.s` existen y están documentados en [AUDIO_STREAMING.md](../../engine/architecture/AUDIO_STREAMING.md).
- [ROADMAP_UNIFICADO.md](ROADMAP_UNIFICADO.md) §2.2 dice que falta escribir el `AudioPlan` análogo, pero `AudioPlan`/`AudioMixer`/`SoundPlanner` ya existen ([AUDIO_MIXER.md](../../engine/architecture/AUDIO_MIXER.md), [INTENT_PLANNER.md](../../engine/architecture/INTENT_PLANNER.md)).
- [amiga-implementation-roadmap.md](../../engine/c-engine/amiga-implementation-roadmap.md) sigue apuntando a rutas de `Cursor-Amiga-C` y a estados de batería antiguos; debe tratarse como histórico o actualizarse en bloque.
- [ROADMAP_JUEGO_SPRITES_BOBS.md](ROADMAP_JUEGO_SPRITES_BOBS.md) conserva en su cabecera la fachada antigua (`SpriteScene`) aunque la tabla de fases ya refleja `SpriteDirector`.

Acción: mantener **ROADMAP_UNIFICADO** como estado global y cada roadmap como estado de su dominio; este documento solo fija el orden de cierre y los gates, y debe actualizarse cuando cambie alguno de los bloqueos B1–B5.

## 11. Relación con otros documentos

- Detalle de fachada y fases: [ROADMAP_GAME_API.md](ROADMAP_GAME_API.md), [PUBLIC_GAME_API.md](../../engine/architecture/PUBLIC_GAME_API.md).
- Presupuesto y gates de la slice: [ROADMAP_VERTICAL_SLICE_2D.md](ROADMAP_VERTICAL_SLICE_2D.md).
- Sprites y capa de juego: [ROADMAP_JUEGO_SPRITES_BOBS.md](ROADMAP_JUEGO_SPRITES_BOBS.md), [SPRITE_DIRECTOR.md](../../engine/architecture/SPRITE_DIRECTOR.md).
- Audio: [ROADMAP_AUDIO.md](ROADMAP_AUDIO.md), [GAME_AUDIO.md](../../engine/architecture/GAME_AUDIO.md), [AUDIO_MIXER.md](../../engine/architecture/AUDIO_MIXER.md).
- Recursos y niveles: [ROADMAP_RESOURCES.md](ROADMAP_RESOURCES.md), [LEVEL_API_STATUS.md](../../engine/architecture/LEVEL_API_STATUS.md).
- Fallos abiertos citados: [ROADMAP_DEUDA_TECNICA.md](ROADMAP_DEUDA_TECNICA.md), `docs/debugging/investigaciones/064-sprite-hw-creado-en-update-no-publica.md`, `docs/debugging/investigaciones/audio-stream-irq-rate.md`, `docs/debugging/investigaciones/octamed-startmusic-hang.md`.
