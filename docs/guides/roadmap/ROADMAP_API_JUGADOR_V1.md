# ROADMAP — API de juego 2D estable v1 (A500/OCS)

**Estado:** ACTIVO · **Fecha:** 2026-12-25 · **Prioridad:** máxima; sustituye como guía de trabajo a cualquier
frente de engine/demos que no sirva a este objetivo.

## 1. Objetivo único

Conseguir que **un programador externo** pueda escribir, compilar y ejecutar un juego 2D completo para
Amiga 500/OCS **sin conocer el engine por dentro**: un solo include, sin Copper/Blitter/memoria/planos/
`FramePlan`/presenters/tamaños de pantalla en tipos, con música, SFX, HUD, entrada, escenas y assets.
El juego debe verse como una **demo de Amiga** (Copper, Blitter, sprites/tiles, scroll hardware cuando
aplique) y sostener **≥49 fps estables** con gates de cadencia (no solo mediana).

### Criterio de éxito (no negociable)

Un fichero de juego de **300–500 líneas** con `#include <eng/api/game_api.hpp>` y nada más del engine:

- tiene título → juego → game over, puntuación, vidas, audio y HUD;
- compila en release A500 y arranca en WinUAE-DBG sin fallo de carga ni de memoria;
- mide **49 fps PASS estable** (ventanas y dispersión) y tiene secuencia + `VISION.md` válidos;
- **no se edita el juego** al refactorizar el engine (prueba de contrato congelado);
- un `grep` de su fuente no encuentra símbolos prohibidos (§3.3).

Mientras no exista ese juego de referencia, **no se considera entregado ningún avance de API**.

## 2. Diagnóstico que origina este roadmap

- La API creció desde demos y casos concretos; cada demo añadió nombres y capas. Resultado: fachada
  ancha, filtraciones técnicas y nombres especializados por resolución (`...320x...`), que están
  **prohibidos** en la API pública.
- Sin contrato ni cliente de referencia, engine y juegos se persiguen en círculos; se gastan ciclos en
  medir/ajustar casos aislados sin un resultado de producto visible.
- Los prototipos de mecánicas con rectángulos/CPU a 25 Hz no representan al Amiga y no se versionan.
- Los agentes en paralelo sin contrato producen deriva; con contrato congelado y ficheros disjuntos son
  útiles (§6).

## 3. Arquitectura de la especificación (tres niveles)

| Nivel | Nombre | Consumidor | Estabilidad | Contenido |
|---|---|---|---|---|
| **D** | Developer API | quien hace juegos | **congelado v1.0**; cambios solo por RFC | `eng/api/game_api.hpp`: tipos de juego y verbos de intención |
| **S** | Servicios del engine | implementadores del engine | puede cambiar sin tocar nivel D | mundos, compositores, audio, assets, planificadores, HUD |
| **P** | Plataforma/chipset | backend Amiga | cambia libremente | Copper, Blitter, DMA, playfields, memoria, OS |

**Regla de dependencia:** D puede usar S/P por debajo; S/P **nunca** aparecen en la firma de D.
Ejemplo: D expone `eng::Tilemap` + `eng::Camera`; que por debajo use `TileScroll`, `Xlimited`,
`LevelPresenter` o `Blitter` es decisión de S/P y no se filtra.

### 3.1 Include único

- El juego solo incluye `<eng/api/game_api.hpp>` (nuevo paraguas de nivel D; puede reexportar
  implementaciones actuales mientras se adaptan).
- Prohibido en el juego: `<eng/api/game.hpp>`, `<eng/platform/...>`, `<eng/field/...>`, `<eng/graphics/...>`,
  `support/...`, `INCBIN`, `__asm__`, `eng::amiga`, `eng::playfield`, `eng::copper`, `eng::graphics`.
- El check `tools/check/api-contract.sh` (a crear en R0) falla si el juego referencia esos símbolos.

### 3.2 Superficie inicial de Developer API v0.1 (a congelar en R0)

Nombres y verbos permitidos (la firma exacta se fija en `docs/engine/architecture/GAME_API_V1_SPEC.md`;
esta tabla es el **límite** de lo que puede entrar):

- **Ciclo de vida:** `eng::App` (registro de escenas, `set_scene`/`push_scene`/`pop_scene`, `screen()`,
  `input()`, `audio()`, `assets()`, `present()`, `frame()`), `eng::GameDisplay` (datos de geometría/
  paleta; **sin** plantillas por píxel), `eng::Scene` (`enter/exit/update/render`).
- **Dibujo de juego (`eng::Screen`):** `fill_box`, `clear_box`, `frame`, `line`, `circle`, `pixel`,
  `text`, `text_words`, `sprite`, `bobs`, `present`. Semántica de juego documentada (qué pinta y cuándo);
  el juego no ve `FramePlan`, `Rasterizer`, `Surface` ni el orden interno de planos.
- **Sprites/animación:** `eng::Sprite`, `eng::Anim`, `eng::Actor`/`eng::SpriteLayer` (si el juego no
  necesita actores, no aparecen).
- **Mundo/tiles/cámara:** `eng::Tilemap`, `eng::World`, `eng::Camera`, `eng::Collision`/`Box` (reglas
  de colisión de juego; sin `TileLayerMap`/`Xlimited`/`LevelPresenter`).
- **Entrada:** `eng::Input` con `pad0`, `pad1`, `mouse` (`dx/dy/buttons`) y teclado por scancode;
  sin `JOYxDAT` ni `input_poll`.
- **Audio:** `play_music(nombre)`/`stop_music()` por escena y `define_sfx`/`play_sfx(nombre)`; el juego
  no nombra `AudioMode`, `SfxMixer`, `P61Player` ni canales. El engine elige el perfil (`MusicOnly`,
  `Game`, etc.) y lo documenta en la especificación.
- **Assets:** acceso tipado por nombre (`tileset`, `sprite`, `music`, `sample`, `palette`, `bitmap`) desde
  manifiesto generado; el juego no usa `INCBIN`, `AllocMem`, `Block` ni leases.
- **Utilidades de juego:** `eng::util::Random`/`lerp`/`clamp` mínimos que use el juego de referencia; no
  se añaden “por si acaso”.

**No entran en v1.0:** 3D, octaMED/AHX, multijugador, red, herramientas dentro del juego, pipelines
Tiled dinámicos, guardado genérico, GUI. Si el juego de referencia no lo usa, **no está en el contrato**.

### 3.3 Prohibiciones en nivel D (gate automático)

- Nombres de clase/tipo que contengan resolución o geometría concreta: `320`, `256`, `640`, `Xlimited`,
  `TileScroll320`, `..._A500`; la geometría es **dato/configuración** (`width`, `height`, `planes`,
  `tile_w`, `tile_h`).
- Fugas: `Copper`, `Blitter`, `DMACON`, `BPLCON`, `FramePlan`, `MemoryManager`, `Block<`,
  `LevelPresenter`, `XlimitedScene`, `PagedLevelView`, `ScrollLayer`, `Debug`, `Surface`, `Rasterizer`.
- `using`/alias de compatibilidad con esos nombres en cabeceras públicas.
- Cabeceras públicas nuevas fuera de `engine/include/eng/api/` salvo aprobación R0.

## 4. Juego de referencia: `games/700_arkanoid`

**Por qué este:** single-screen clásico, alcance corto, ejercita todo el contrato (título/juego/game over,
input, física simple, tiles/bloques destructibles, sprites/Bobs, HUD, música + SFX, Copper/raster de
fondo), se entiende de un vistazo y es una demo lucible del Amiga.

Especificación mínima vinculante (`INTENT.md` a crear en R0/R1):

- 320×256 PAL, 50 Hz, OCS/A500; 4–5 planos; paleta de época, **sin** fondos negros planos ni rectángulos
  como estética final.
- Título con logo/presentación (Copper/raster o bitmap pre-renderizado), “PRESS FIRE”, música.
- Juego: paddle (ratón o pad), bola con ángulo por punto de impacto, 3 niveles de ladrillos (tiles EHB o
  bitmap + Blitter para destrucción), power-up simple (paddle ancho o multibola), 3 vidas, puntuación,
  game over → título. Efectos: gradiente/zonas Copper, flashes de impacto, sonido de rebote/rotura.
- Solo `#include <eng/api/game_api.hpp>`; sin editar engine; assets por manifiesto; sin `INCBIN` en código.
- Criterios de aceptación: `READY` + partida completa automatizable; **49 fps PASS estable** (mediana,
  ventanas y dispersión); secuencia de 6+ frames con dinámica; `VISION.md` generado y revisado; sin
  glitches de borde/fila inferior; build release sin error103 de AmigaDOS; tamaño de ejecutable dentro
  del presupuesto del perfil.

## 5. Fases y gates

Cada fase termina con evidencia en el repo y **no se abre la siguiente sin el gate**. Los tiempos son
orientativos; el gate manda.

### R0 — Contrato y banco de pruebas (arranca YA)

Entregables:
1. `docs/engine/architecture/GAME_API_V1_SPEC.md` con firmas exactas de §3.2, semántica, errores y
   ejemplos compilables de cada tipo; versión `v0.1` congelada.
2. `engine/include/eng/api/game_api.hpp` (paraguas) y, si hace falta, adaptadores mínimos S→D para que
   los ejemplos compilen contra lo existente.
3. `tests/contract/api_v1/` con ejemplos de compilación/ejecución de contrato (solo `game_api.hpp`).
4. `tools/check/api-contract.sh` (o `.mjs`) que falla si un juego de referencia incluye/vocifera
   símbolos prohibidos (§3.3) y que revisa la superficie pública.
5. `games/700_arkanoid/INTENT.md` + lista de assets + plan de niveles + casos de prueba de juego.
6. Plantillas de coordinación `out/coordination/api_v1/{STATUS,GAPS,DECISIONS}.md`.

Gate G0: spec + ejemplos + check + INTENT existen; ningún símbolo de §3.2 carece de firma/semántica;
ningún forbidden aparece en `game_api.hpp`.

### R1 — Vertical slice del juego de referencia

Entregables: título → juego (paddle/bola/ladrillos/nivel 1) → game over con puntuación y audio; solo D;
assets por manifiesto; build/run verdes.

Gate G1: partida jugable de 60 s con input automatizado; 49 fps PASS estable; `VISION.md` de secuencia;
cero includes prohibidos; ningún cambio de juego al hacer un refactor interno del engine.

### R2 — Juego completo y pulido Amiga

Entregables: 3 niveles, vidas, power-up, HUD completo, música + SFX, efectos Copper/Blitter, título
presentable, game over y restart; documentación de controles y `VALIDATION.md`.

Gate G2: partida completa automatizada; 49 fps PASS estable; secuencia revisada por visión/Ollama;
sin artifacts; `VALIDATION.md` con comandos reproducibles; `api-contract` verde.

### R3 — Congelar v1.0 y segundo consumidor

Entregables: spec `v1.0`; migrar **un** juego existente (candidato: `206` o `500_caverna`) para usar solo
nivel D (las piezas S que falten se adaptan debajo, no en el juego); prueba de que el juego de referencia
no cambia de fuente.

Gate G3: dos consumidores externos compilan/ejecutan sin tocar internos; API surface check verde.

### R4 — Paralelización controlada (agentes)

Solo tras G3:
- **A-audio:** optimizar/mantener audio tras D (música por escena, SFX, perfiles; no romper contrato).
- **A-gráficos:** sprites/BOBs/blitter/Copper de efectos dentro de S, con tests target.
- **A-assets:** pipeline de manifiesto/cocina y ejemplos.
- **A-juegos:** segundo juego clásico (p. ej. `701_joust` o `701_shooter`) usando solo D.
Cada agente posee ficheros disjuntos, tests propios y no toca `eng/api/game_api.hpp` ni la spec sin RFC.

Gate G4: cada rama mantiene G1–G3 verdes; contrato sin cambios incompatibles.

### R5 — difusión y siguientes juegos

Tutorial de 30 minutos actualizado (`TU_PRIMER_JUEGO.md` / manual), plantilla `games/template`, y cola
de juegos clásicos (`701+`) que no requieran cambios de API; el engine solo crece por huecos
justificados.

## 6. Organización de hilos (agentes)

### Comunicación por ficheros compartidos (obligatoria)

Directorio de trabajo: `out/coordination/api_v1/` (no versionado):
- `STATUS.md`: una sección por hilo (hilo, fase, última evidencia, bloqueo, siguiente acción, ficheros
  que posee). Cada hilo **solo** edita su sección.
- `GAPS.md`: huecos de contrato encontrados por un consumidor (contexto, tipo/verbo que falta, caso de
  uso, propuesta, impacto). El owner de contrato responde `ACCEPTED`/`REJECTED`/`DEFERRED`.
- `DECISIONS.md`: decisiones de contrato con fecha, motivo y alternativa descartada; una decisión
  `ACCEPTED` se refleja en la spec y en los ejemplos.

Reglas: contrato congelado **no se edita inline por otros hilos**; un hilo que necesita un símbolo nuevo
escribe en `GAPS.md` y espera decisión del owner. Los hilos no editan ficheros de otro hilo.

### Hilos que arrancan YA (en paralelo)

**H0 — Owner de contrato e integración**
- Posee: `docs/engine/architecture/GAME_API_V1_SPEC.md`, `engine/include/eng/api/game_api.hpp`,
  `engine/include/eng/api/**` (público), `tests/contract/api_v1/**`, `tools/check/api-contract.*`,
  `out/coordination/api_v1/DECISIONS.md`.
- Entrega: R0 completo; después arbitra `GAPS.md` y valida que cada PR mantiene G0–G2.
- Prohibido: cambiar internos S/P sin updatear la spec; añadir nombres por resolución; aceptar gaps
  sin ejemplo compilable.

**H1 — Juego de referencia**
- Posee: `games/700_arkanoid/**` (código, INTENT, assets manifest, README/VALIDATION/VISION).
- Entrega: R1 y R2 del juego; no edita engine; registra huecos en `GAPS.md`; propone assets al pipeline
  de assets existente.
- Prohibido: includes fuera de `game_api.hpp`, `INCBIN`, Copper/Blitter/registros, geometrías
  especializadas, prototipos de rectángulos/CPU como entrega.

**H2 — Calidad y gates**
- Posee: `tests/host/contract/**` de apoyo, scripts de verificación del juego de referencia
  (`games/700_arkanoid/analyze*.sh`), plantillas de validación; no edita `engine/include`.
- Entrega: runner de contrato, comprobación de includes/símbolos, medición de fps estable, secuencia +
  visión, presupuesto de tamaño de ejecutable; informes reproducibles.
- Debe usar WinUAE-DBG/Ollama según AGENTS §0; toda medida documenta comando y ventanas.

**H3 — Auditoría y adaptadores S→D (solo lectura hasta G0)**
- Posee: `docs/audits/API_V1_LEAK_AUDIT.md` y, tras G0, adaptadores internos en `engine/include/eng/**`
  que **no** sean cabeceras públicas.
- Entrega: inventario de cada símbolo actual que hoy usa 213/206/227/500 y cómo se mapea a D; lista de
  bloqueos de plataforma (p. ej. límites de tamaño de binario como el error103 de AmigaDOS); implementa
  adaptadores pedidos por H0 sin cambiar contrato.

### Hilos que arrancan después de G0

- **H4 — Audio interno** (`engine/include/eng/audio/**`): mantener perfiles (`MusicOnly` etc.) y
  asegurar que D (`play_music`/`play_sfx`) no filtra canales/mixer; tests HOST-269 y variantes.
- **H5 — Render/efectos internos** (sprites, BOBs, Copper/Blitter de juego): solo por debajo de D;
  efectos demostrables con 49 fps y visión.
- **H6 — Assets/cocina** (`tools/assets/**` + adaptadores de lectura): manifiesto único para 700 y
  plantilla; sin tocar `game_api.hpp`.
- **H7 — Segundo juego clásico** tras G3 (`games/701_*`): distinto género, mismo contrato; es la prueba
  de que la API sirve para más de un juego.

### Prompt base para lanzar un hilo nuevo

Copiar y completar:

```text
Trabajas en C:\Users\dvdjg\Documents\programa\AI\Amiga\Amiga-Cpp.
Lee primero AGENTS.md y docs/guides/roadmap/ROADMAP_API_JUGADOR_V1.md (completo).
Objetivo de ESTE hilo: <H0/H1/H2/H3/...> — fase <R0/R1/R2/R3>.
Posees SOLO estos ficheros/dirs: <lista>. No edites ficheros de otros hilos ni el contrato público
sin pasar por out/coordination/api_v1/GAPS.md y DECISIONS.md.
Antes de tocar nada, lee STATUS.md/GAPS.md/DECISIONS.md y escribe tu sección en STATUS.md.
Reglas duras: nivel D cerrado (solo <eng/api/game_api.hpp> en el juego), prohibido especializar
nombres por resolución o filtrar Copper/Blitter/FramePlan/memoria/presenters; toda demo debe verse
como demo Amiga (Copper/Blitter/scroll HW si aplica) y cumplir 49 fps PASS estable + visión.
No cierres el hilo hasta que el gate de tu fase esté verde o declares bloqueo técnico con evidencia;
no dejes prototipos ni demos no verificadas. Da evidencia reproducible (comandos, logs, capturas,
VISION.md) y actualiza STATUS.md con el resultado.
```

## 7. Reglas de trabajo (anti-retrabajo)

1. **Un solo resultado visible por fase:** primero `700_arkanoid` jugable; nada de abrir más frentes
   visuales antes de G2.
2. **No ampliar la API por comodidad de un juego**: todo hueco pasa por `GAPS.md` y se justifica con
   código del juego de referencia.
3. **No medir dos veces sin cambio**: cada ejecución de WinUAE/tests responde a una hipótesis escrita o
   valida un commit nuevo; registrar comando y resultado en `STATUS.md`/`VALIDATION.md`.
4. **No usar prueba y error en chipset**: si algo de hardware no cuadra, parar y leer WinUAE-DBG/AHRM
   (AGENTS §0, `amiga-chipset-debug`), citar `fichero:línea`.
5. **Presupuesto de ejecutable y memoria es gate**: en A500/OCS cualquier demo que crezca debe comprobar
   carga real en AmigaDOS (error 103) y `MemoryConfig`; los early limits se miden antes de pulir.
6. **Calidad de demo no negociable**: nada de fondos negros planos/rectángulos CPU a 25 Hz; si un
   concepto no llega a demo lucible, no se versiona.
7. **Cambios de contrato son versionados**: v1.0 sin breaking changes; v2.0 solo con decisión explícita.

## 8. Backlog priorizado (IDs para hilos)

| ID | Tarea | Hilo | Depende | Gate |
|---|---|---|---|---|
| R0.1 | Redactar `GAME_API_V1_SPEC.md` con firmas y semántica de §3.2 | H0 | — | G0 |
| R0.2 | Crear `eng/api/game_api.hpp` + ejemplos `tests/contract/api_v1` | H0 | R0.1 | G0 |
| R0.3 | Check de includes/símbolos prohibidos y de superficie | H0/H2 | R0.2 | G0 |
| R0.4 | `games/700_arkanoid/INTENT.md`, assets y plan de pruebas | H1 | — | G0 |
| R0.5 | `out/coordination/api_v1/` inicializado | H0 | — | G0 |
| R1.1 | Título + juego nivel 1 con input/colisión/HUD | H1 | G0 | G1 |
| R1.2 | Audio por nombre y escenas en 700 | H1 | G0 | G1 |
| R1.3 | Gate fps/visión/contrato del slice | H2 | R1.1 | G1 |
| R2.1 | Niveles 2–3, vidas, power-up, game over/restart | H1 | G1 | G2 |
| R2.2 | Efectos Copper/Blitter y pulido visual | H1/H5 | G1 | G2 |
| R2.3 | Validación completa y carga A500 | H2 | R2.1 | G2 |
| R3.1 | Congelar spec v1.0 y migrar 206/500 a nivel D | H0/H3 | G2 | G3 |
| R4.x | Módulos paralelos (audio/render/assets/701) | H4–H7 | G3 | G4 |
| R5.1 | Tutorial + plantilla + guía de inicio de juego | H0/H1 | G3 | G5 |

## 9. Relación con otros roadmaps

- Este documento **manda** sobre `ROADMAP_GAME_API.md`, `ROADMAP_GENEROS_2D.md`,
  `ROADMAP_API_COHERENCE.md` y `ROADMAP_VERTICAL_SLICE_2D.md` en lo relativo a la API de juego 2D y al
  orden de trabajo; los roadmaps de dominio (audio, sprites, Tiled, HUD, 3D, etc.) siguen siendo
  referencia de implementación **por debajo** del nivel D y se retoman solo cuando el juego de
  referencia los exige.
- Los trabajos ya verdes (206, 213 con música, 227, 500_caverna) se conservan y sirven de laboratorio
  S/P; no se abren nuevas demos de mecánicas ni features fuera del alcance de las fases R.
```
