# API pública del engine (principios)

Reglas de diseño de la **interfaz que consume el desarrollador de juego/demo**. El modelo interno
(algoritmo/superficie/composición/máquina) está en `PLAYFIELD_SCROLL_ARCHITECTURE.md`; aquí se fija
cómo se **oculta** al llamador.

## 1. Objetivo

La aplicación se escribe **sin ningún concepto de hardware**: no conoce bitplanes, planos,
`BPLCON`, Copper, Blitter, registros, punteros ni modos de vídeo. Describe **qué quiere ver**
(capas, cámaras, sprites, efectos) y el engine decide **cómo** materializarlo en el chipset.

### 1.1 Regla de diseño prioritaria (intuitivo, simple, sin restricciones)

El **API público final** —no necesariamente las interfaces intermedias del engine— debe ser:

- **Lo más intuitivo y simple posible**: un desarrollador de juego lo entiende **sin conocer el
  engine** (nombres del dominio del juego, no del chipset ni de la implementación; la llamada
  habitual en una línea).
- **Tan bien diseñado que no restrinja funcionalidad**: la simplicidad no puede venir de recortar
  lo que el juego puede hacer. Si una capacidad exige una API retorcida, el diseño está mal: se
  rediseña, no se limita.

Mientras falten módulos, se **escribe el API de lo que ya existe** (aunque sea parcial) y se
**adapta** cuando lleguen los demás; es preferible un API claro y evolutivo que esperar al final.
Guía concreta para lo ya disponible: [PUBLIC_GAME_API.md](PUBLIC_GAME_API.md). Los **criterios concretos del usuario** (bootstrap de plataforma, cero números mágicos, vocabulario de intención, reutilización) están en [API_ERGONOMICS.md](API_ERGONOMICS.md) y son criterio de aceptación al añadir o tocar una API.

Corolario de proceso: al añadir o tocar un módulo, preguntar «¿cómo lo pediría un juego?» y exponer
esa llamada; los tipos internos (planos, `FramePlan`, `Rasterizer`, `Scheduler`) se quedan dentro.

**Estado de implementación:** este contrato describe el API público final, no la cobertura actual.
La revisión contrastada con código está en [`ROADMAP_API_COHERENCE.md`](../../guides/roadmap/ROADMAP_API_COHERENCE.md)
§2.1. Siguen visibles `configure_memory`/reservas vía `Device`, `Screen::target()` y strides/planos
en `Screen::blit`; la fachada todavía no cumple el contrato para un juego completo.

## 2. Frontera público / interno

- Público: `engine/include/eng/api/` (y tipos de valor de `eng/core/`). Interno: el resto de
  `engine/include/eng/**`, `engine/src/platform/**`.
- «Tipos de valor de `eng/core/`» son datos **sin hardware**: los escalares numéricos
  (`Fixed<Repr,Exp,Policy>`, `MiniFloat16` — ver [MINIFLOAT16.md](MINIFLOAT16.md)) y utilidades
  como `Span`/`Rect`. Se pueden usar en la app, pero la escena se describe con capas, actores y
  efectos, **no** con tipos de coma flotante: la elección de escalar para un efecto es interna.
- En el código de la aplicación **está prohibido**: incluir headers de hardware
  (`<hardware/*.h>`), nombrar registros (`BPL1MOD`, `DMACON`, `COLOR00`…), manejar planos o
  punteros de bitplane, llamar a `hardware_view()`, o elegir explícitamente un modo de display
  (single/DPF/HAM/chunky). Esas decisiones son del planner interno.
- El backend y la composición son los **únicos** que ven el hardware.

## 2.1 Animaciones Tiled

La fachada de animaciones Tiled vive en `engine/include/eng/api/tiled.hpp` y se incluye desde `api.hpp`. Expone `eng::TiledAnimator`, `TiledAnimationGroup`, `TiledAnimationCell`, `TiledAnimationLayer`, `TiledAnimatedObject`, `TiledObjectMode`, la pila `TiledLayerStack` y `collect_tiled_objects`; el render por parche, save-under y BOBs sigue siendo interno. Un juego puede detectar y consultar animaciones cocinadas sin incluir `eng/field/`.

## 3. Modelo de alto nivel

```cpp
eng::AppConfig cfg { .arena = eng::chip_ram(512_KiB), .screen = eng::Screen::pal(320, 256) };
eng::App app { cfg };

auto& world = app.world();
// Capas: el dev describe contenido y rol; el planner elige la composición.
auto bg  = world.add_layer({ .tiles = "levels/forest.tmx", .scroll = eng::Scroll::xy(2, 1) });
auto fg  = world.add_layer({ .tiles = "levels/towers.tiles", .role = eng::Role::Foreground });
auto hud = world.add_layer({ .text = score, .role = eng::Role::Overlay, .height = 48 });
// Efectos reutilizables, no código que toca registros.
world.add_effect(eng::effects::RasterGradient { .region = {200, 256}, .colors = sky });
world.add_effect(eng::effects::CopperChunky { .region = {224, 256}, .source = plasma });

world.add_actor({ .sprite = hero, .at = { x, y } });
app.run();
```

- **El dev no elige DPF/HAM/chunky**: añade capas/efectos y el planner deduce la composición.
- Cámaras y mundo: el dev trabaja en **coordenadas de mundo**; el engine traduce a pantalla.
- Los recursos (tiles, paletas, sprites, audio) son **handles** a assets cocinados (UAF-R), no
  punteros.

### 3.1 Dos caminos de dibujo: plan y streaming (coste cero)

El dev **no elige registros**, pero el engine ofrece dos caminos con el mismo vocabulario de
intención, y elige el que corresponde:

- **Plan** (`screen().sprite/clear_box/fill_box/...` + `present()`): el frame se **construye** en un
  `FramePlan` y se **ejecuta** al publicar. Aporta lo que el streaming no puede: **reordenar** por
  estado del Blitter, **lotes**, y la **cadena async** con avisos (`set_async_present`). Es el
  camino cuando la escena es heterogénea o se quiere diferir/encadenar. `clear_box` borra
  (`D=0`) y `fill_box` **rellena un color sólido** (`D = (A & B) | (~A & C)`, `$CA`: máscara de
  borde por A, color por B, destino por C — preserva lo de debajo aunque el rect no esté alineado a
  16) — ambos diferidos y en orden con los sprites.
- **Streaming** (`screen().stamp(sheet)` / `screen().clear_now(box)`): los blits se **emiten en el
  momento** (espera al anterior y escribe solo lo que cambia), **sin `FramePlan` ni pasada de
  ejecución**. Es el bucle del `main.c` de referencia envuelto como API, y es **coste cero**. Es el
  camino cuando el frame es una **secuencia homogénea** de objetos que no necesita reordenarse.

```cpp
auto s = app.screen();
s.clear_now(band);
auto run = s.stamp(sheet);                 // fija el estado común una vez
for (/* cada objeto */) run.at(x, y, frame);
run.done();
app.present();                              // commit (doble buffer)
```

Regla práctica: si el frame cabe en un campo y no se necesita reordenar ni encadenar, **streaming**;
si hay estados mezclados, orden a optimizar o ejecución diferida, **plan**. Medido en la 213: plan
32,9→38,0 fps; **streaming 49,9 fps** (1 campo) en debug y release.

## 4. Planner (compilación de escena)

Entre la descripción de la app y el frame hay un **planner** (`RenderCompiler`) que:

- resuelve la **composición** (single / EHB / DPF / soft-DPF / HAM / tramos con `ModeSwitchZone` y
  capas efectistas) a partir de las capas/efectos;
- **falla rápido en init** si la escena no cabe en el hardware (planos, DMA, Chip RAM, ancho de
  fetch), con un diagnóstico legible — nunca degrada en silencio;
- produce el **plan por frame** (buffers, splits, presupuesto de Blitter, lista de Copper), de
  forma determinista.

El planner es el único componente que traduce "capas/efectos" a "modo de vídeo + registros".

## 5. Seguridad de tipos y errores

- **Tipos fuertes** en la API (`eng::ColorIndex`, `eng::LayerId`, `eng::Pixels`, `eng::TileCoord`),
  no enteros sueltos; evita mezclar color/plano/coordenada.
- **Handles** con generación para recursos vivos; nunca punteros crudos ni offsets.
- **Vistas** (`eng::Span`/`eng::mdspan`) para buffers de assets; el tamaño viaja con la vista.
- **Errores sin excepciones**: `eng::Result<T>`/`std::expected` y `[[nodiscard]]` en toda operación
  que pueda fallar; los errores nombran la causa (no "false").
- **Dos fases explícitas**: `init` (asigna y valida) y `frame` (no asigna, no falla si la escena
  fue válida). El tipo lo hace imposible de mezclar.

## 6. Presupuesto y determinismo

- El dev puede dar **pistas** de presupuesto en términos abstractos (p. ej. "este efecto es caro,
  tolero bajar a 25 fps"), nunca en registros ni ciclos. El engine lo aplica y lo mide.
- Sin heap en `frame`; matemática **fixed-point** determinista (reproducible/testable).
- La API expone **telemetría** (fps, carga, motivos de caída) como datos, no como registros.

## 7. Extensibilidad

- Los **efectos** son conceptos (template/concept) con parámetros, no herencia virtual: un dev puede
  añadir un efecto propio sin tocar el engine.
- Configs con **designated initializers** y campos añadibles sin romper llamadas existentes.
- Ninguna funcionalidad nueva debe obligar a la app a conocer el hardware: si lo necesita, es que
  falta una abstracción.

## 8. Fugas actuales a eliminar

Las demos consultan directamente la superficie y el display (`hardware_view()`, `mapposx()`,
`display_offset()`, `make_bg_plane_copy_*`). En el modelo objetivo eso es **interno**:

- la app usa una **cámara** (`world.camera(layer)`) para posicionar/leer el scroll;
- el acceso a la vista hardware queda **solo** para la composición/debug (`eng::debug::`), no para
  la lógica.

### 8.1 Huecos detectados al portar la demo 213 (`abyss`)

El port de `BartmanBasic/main.c` al mini-SO dejó la lógica a ~50 fps, pero cada mecanismo tuvo que bajarse a mano al nivel de blit/copper/puntero. Estos son los huecos de «API de juego» que el port descubrió, de mayor a menor impacto:

| Hoy en la app | Abstracción que falta (game-API) | Nota |
|---|---|---|
| `make_interleaved_masked_bob(job, src, dest, w, h, planes, row_bytes, shift)` con `u16*`/`u8*` y cuenta de planos | `ctx.blit_bob(sprite, x, y)` / `ctx.draw(actor)` | El helper ya evita conocer módulos y minterm, pero sigue viendo punteros y el layout interleaved. Debería ser el **contexto de dispositivo** de §12. |
| `m_scroll = m_sched.patchable(copper::Register::BPLCON1, 0)` + `m_scroll.set(...)` | `layer.scroll_x = ...` (cámara, §8) | Un `PatchHandle` tipado es buena señal, pero la app aún nombra `Register::BPLCON1`; la cámara debe ser el vocabulario. |
| `for k: m_sched.wait_line(...); m_sched.move(color_register(i), pal[i])` (degradado) | `palette.color(i, c)` / `background.fade(line, c)` | Efectos de raster expresados como copper crudo, no como intención. |
| `takeover_display(m_copper_words)` + mantener vivo `m_sched` | `display.present(scene)` | La app no debería poseer la copperlist ni su almacenamiento. |
| `Block<MusicTag>`/`Block<AudioTag>` copiados a Chip a mano | `res::load<Music>("testmod.p61")` | Caché de assets de `RESOURCE_SYSTEM.md`; el `Block<Tag>` y la copia Chip son internalizables. |
| `set_frame_task(&Demo::fn, this)` (puntero a función + `void*`) | `music.play(port)` como recurso + concepto/`Game` | Los callbacks con `void*` son estilo C; el patrón del engine es `Game`/concept, no un puntero suelto. |
| `m_quit = true` en `on_msg` | `ctx.request_quit()` | Intención de ciclo de vida sin campo propio. |
| `debug::set_status(state, detail)` manual (bit 17 = música ok) | telemetría del engine | El estado de la app puede inferirse de `world.inspect()`/presupuesto. |

Ninguno bloquea; son el **siguiente escalón** hacia que la lógica de juego no vea `u16*`, `Register::` ni punteros de copper. El helper `make_interleaved_masked_bob` y el `PatchHandle` del scheduler son el primer paso (subir el descriptor al engine sin cambiar el modelo).

## 9. Herramientas C++23 que se aprovechan

- **concepts** para policies (`ScrollStrategy`, `Effect`, `Sink`) y para el `Game`.
- **`std::expected`/`Result`**, `[[nodiscard]]`, `enum class` + `std::to_underlying`.
- **`std::span`/`std::mdspan`** (o `eng::Span`) para vistas de assets; **`<bit>`** para máscaras.
- **`constexpr`/`consteval`** para validar configuración en compile-time cuando es posible.
- **Designated initializers** y NTTP para geometría (sin `__udivsi3`).
- **`[[likely]]`/`[[unlikely]]`** en ramas del frame.
- **Sin** STL hosted, `std::function`, contenedores dinámicos ni virtuals en el hot path.

## 10. Escena retenida, recursos e introspección

La app trabaja sobre una **escena persistente** (`World`: capas, actores, cámaras, efectos) que es
la fuente única de verdad de los recursos y que el engine compila a display. El engine lleva la
**ocupación** de cada recurso del chipset y la expone (`used`/`available`/`headroom`/`can_add`) para
saber dónde hay hueco antes de saturar; y ofrece **introspección de depuración** (`world.inspect()`,
overlay, telemetría) de la composición elegida y del presupuesto.

La **representación de un actor** (sprite hardware / BOB / playfield de un DPF / CPU) la decide el
engine, no la app: el dev describe el actor y su preferencia, y el engine la materializa y la puede
reasignar si el presupuesto cambia (p. ej. un enemigo grande con scroll propio → capa, patrón Jim
Power). Detalle: `SCENE_AND_RESOURCES.md`.

El motor se compone en **compile-time** (templates/concepts/policies): solo se instancia lo que la
app usa y el linker descarta el resto; no hay `switch` runtime sobre modos ni virtuals, para no
arrastrar código no usado.

## 11. Qué NO debe aparecer nunca en la app

`Bitplane`, `Playfield`, `BPLCON*`, `Copper`/`CopperList`, `Blitter`, `DMACON`, `planes`, `split`,
`DPF`/`HAM`/`chunky` como flags, punteros, offsets de memoria, ni la elección de modo de display.

## 12. Reglas obligatorias y prueba de diseño

- **El programador no ve funciones de bajo nivel**: todo dibujo y acceso a la imagen pasa por una **abstracción de alto nivel** (tipo **contexto de dispositivo**), análoga al `RastPort` de la ROM de Amiga (graphics.library) o a un device-context de Windows. La app pide «surface/contexto» y dibuja sobre él sin conocer la memoria subyacente; no hay `draw_text` que reciba puntero a bitplanes, índices de planos ni `u8*`.
- **Sin punteros ni mecanismos inseguros en el API**: no exponer `u8*`, offsets crudos, layouts, planos, registros custom ni direcciones DMA en la interfaz pública (ver §11). Esas decisiones viven en la implementación (driver/surface), nunca en la firma que consume la lógica de juego.
- **Versátil para cualquier configuración**: el API debe funcionar igual para EHB, single/double playfield, 4/5/6 planos, interleaved/separate y cualquier resolución. No diseñar funciones o clases que solo funcionen en EHB, en DPF o en un tamaño concreto; la abstracción expone un «pincel/contexto» que la propia superficie configura internamente según sus parámetros.
- **Prueba de diseño**: una función de dibujo debe poder expresarse igualmente sobre un contexto EHB de 6 planos, uno single de 4 planos y uno DPF, con la misma llamada y solo cambiando la configuración del contexto; el llamador nunca ve qué modo es.
- Lo que sí puede ser específico de un modo (registros, copper, DMA) queda **dentro del driver/surface** o en capas backend, nunca filtrado al llamador.
- **Genericidad de cabeceras (regla de oro)**: una cabecera es lo más genérica posible y no fija el escalar; lo concreto vive en el propio escalar o en `retro/`/`platform/`/`cpu/`. Se detalla en `CODING_STYLE.md` (§Reglas obligatorias) y lo verifica `tools/check/generic-headers.mjs`.

## 13. Referencias

- Modelo interno: `PLAYFIELD_SCROLL_ARCHITECTURE.md`.
- Escena retenida y recursos: `SCENE_AND_RESOURCES.md`.
- Contenido (tiles/mundo disperso/sprites/audio): `CONTENT_AND_TILEMAP.md`.
- Efectos (intenciones): `VISUAL_EFFECT_SPRITE_DESIGN.md`.
- Estilo y restricciones: `CODING_STYLE.md`.
- Escalar de coma flotante de 16 bits y sus matemáticas: `MINIFLOAT16.md`.
- Assets cocinados: `docs/tools/UAF_PACK.md`.
