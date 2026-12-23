# Roadmap de compilación y cabeceras

Objetivo: reducir el coste de compilación y el acoplamiento por cabeceras sin sacrificar el inline que sostiene el presupuesto de 50 fps en 68000. La regla no es «todo `.cpp`» ni «todo header-only»: cada pieza se coloca según su naturaleza y su coste real.

## 1. Estado de partida medido

| Métrica | Valor |
|---|---|
| Cabeceras en `engine/include/eng` | 626 (~5,5 MB) |
| Dependencias transitivas de `eng/api/api.hpp` | 273 cabeceras |
| Dependencias de `eng/api/game.hpp` | 191 cabeceras |
| Dependencias de `eng/api/scene.hpp` | 134 cabeceras |
| Dependencias de `eng/platform/amiga/backend.hpp` | 87 cabeceras |
| Demos que incluyen `eng/api/api.hpp` | 191 |
| Demos que incluyen el backend Amiga | 171 |
| TU de 086 en `-O2` | ~1,9 s |
| TU mínima que solo incluye `api.hpp` | ~0,5 s |
| Build limpio de 086 | ~7,5 s |

El coste no está solo en la sintaxis: `tools/build/build-demo.sh:393` compila todas las fuentes de `engine/src` en cada demo y `tools/build/build-demo.sh:204` guarda los objetos en un directorio por demo, así que dos demos de la misma configuración no comparten nada. Un cambio en una cabecera común obliga además a reconstruir todos los consumidores que la alcancen.

## 2. Criterio de diseño

| Caso | Destino | Motivo |
|---|---|---|
| Plantilla genérica, `constexpr` o tipo-valor pequeño | Cabecera | Necesita instanciación y no existe una implementación única. |
| Ruta caliente por frame (Copper, Blitter, raster, scroll, colas) | Cabecera, `inline`/`always_inline` | Una frontera de unidad añade `jsr` y puede romper la cadena de optimización. |
| No plantilla, frío, pesado y con dependencias | Cabecera de declaración + `.cpp` | No necesita inline; la declaración puede usar forward declarations y dejar de arrastrar implementación. |
| No plantilla, frío, pequeño y autocontenido | Cabecera | El `.cpp` añade ceremonia sin ahorrar dependencias. |
| Fachada pública de juego | Cabeceras temáticas; `api.hpp` queda como paraguas de compatibilidad | El consumidor paga solo por los contratos que usa. |
| Tipo concreto de backend o servicio | Cabecera de declaración + `.cpp` | El backend ya sigue este patrón; el estado y los detalles de hardware no pertenecen a cada TU de demo. |

No se usa `virtual`, `std::function` ni type-erasure para «clásico» si eso añade coste en el frame. Tampoco se mueve a `.cpp` código caliente solo para reducir líneas de cabecera.

## 3. Fases

Estado: **C0–C3 hechos o revisados; C4 evaluado (no adoptado); C5 con gate `api-deps`, flota 170/170 y suite host completa verde; la deuda histórica de `doc-coverage` queda aceptada en su baseline**.

### C0 — Instrumentación (hecha)

Medir con `-ftime-report`, `-M`, build limpio y build repetido antes de tocar la estructura. Las cifras de arriba son la referencia inicial. Toda fase posterior se compara contra ellas.

### C1 — Objetos del engine compartidos por configuración (hecho)

Compilar `engine/src/**/*.cpp` una vez por configuración (`CONFIG_ID` + `ENGINE_OPT` + `FAST_STACK` + versión de GCC), reutilizar los objetos entre demos y reconstruirlos solo si cambia una fuente o una cabecera del engine o el compilador. El build de la demo conserva sus propios objetos.

Estado: los objetos viven en `obj/engine/<CONFIG_ID>_<OPT>_fs<N>_g<GCC>_v<schema>`; una segunda demo de la misma configuración muestra `C++ ... (cache)`. El build limpio de 086 baja de ~7,5 s a ~5,0 s. Un cambio en `engine/include` o en la versión de GCC invalida la caché (comprobado) y el ejecutable conserva el comportamiento. La fase de engine usa un lock por configuración para que `build-all-demos.sh -j N` no escriba el mismo objeto desde dos procesos; la demo y el enlazado siguen en paralelo.

### C2 — Fachada granular (piloto hecho)

Partir `eng/api/api.hpp` en cabeceras temáticas y dejar el actual como paraguas:

- `eng/api/core.hpp`: tipos, memoria, `expected`, secuencias, presupuesto y carga de recursos.
- `eng/api/render.hpp`: `Screen`, display, framebuffer, `FramePlan`, composición, paleta y efectos.
- `eng/api/world.hpp`: escena, `DpfWorld`, capas, actores, sprites y planificación de mundo.
- `eng/api/audio.hpp`: assets de audio, `GameAudio` y `SoundPlanner` (Amiga-only por el reproductor de módulos).
- `eng/api/ui.hpp`: HUD y GUI.
- `eng/api/debug.hpp`: run-status, HUD de host, telemetría y profiling.
- `eng/api/game.hpp` se mantiene como fachada de `App` y enlaza lo que necesita su contrato.

Estado: 086 deja de incluir `api.hpp` y baja de **326 a 255** dependencias transitivas usando las cabeceras específicas; Caverna usa `api/game.hpp` + `api/world.hpp` + `api/debug.hpp` y queda en **274**; 062 usa `api/audio.hpp` + `api/game.hpp` + `api/debug.hpp` y queda en **267**. La fachada `world` sola son 184 cabeceras, `render` 127, `audio` 56, `core` 33 y `debug` 16. `302_hud_band` conserva `api.hpp` porque la unión `core` + `debug` + `game` + `ui` mide 299 dependencias: el paraguas sigue siendo la opción correcta cuando la demo usa varias áreas a la vez, y la fachada granular se elige por medida, no por dogma. `api.hpp` sigue compilando como paraguas (host y target) y no incluye audio por el asm de módulos.

### C3 — Cabeceras clásicas para código concreto y frío (revisado)

La inspección posterior a C1/C2 descarta mover `Screen` y `Assets` en bloque:

- `Screen` es un envoltorio pequeño sobre `playfield::DrawTarget` y está en la ruta de dibujo; sacar sus métodos a `.cpp` añadiría llamadas y no eliminaría la dependencia del miembro, que exige el tipo completo.
- `Assets` mezcla la tabla de recursos con métodos template; mover solo las partes frías exige enlazar `engine/src` en host y no reduce de forma clara las dependencias de las demos que lo usan.
- `AmigaBackend` ya tiene el setup no-plantilla fuera de línea; el contrato y las operaciones de frame siguen en cabecera.

C3 queda como una revisión por medida, no como una mudanza masiva: solo se moverá una pieza concreta si `-ftime-report` y el número de dependencias demuestran una ganancia y si `build-host-lib.sh` mantiene su cobertura. La regla de `HEADER_POLICY.md` sigue vigente: una cabecera grande se parte por tema; `.cpp` se usa cuando la pieza es no-plantilla, fría y pesada.

### C4 — PCH e instanciación explícita, solo con medida

La prueba de PCH sobre `api.hpp` (compilador cruzado, mismas flags, `-fsyntax-only`) reduce la TU de **531 ms a 82 ms**, a cambio de **1,16 s** de construcción del `.gch` por configuración. La ganancia es real para la flota, pero exige que el PCH se incluya como preludio y que cualquier cambio de flags/cabeceras lo invalide; no se adopta en `build-demo.sh` hasta que C1–C3 estén cerrados y exista un gate de frescura. La instanciación explícita de plantillas queda aplazada: no hay evidencia de que el codegen sea el cuello. No se adopta PCH ni instanciación explícita antes de que C1–C3 estén medidos.

### C5 — Gates y documentación

Estado: `build-all-demos.sh -j 8 --release` compila **170/170 demos** con la caché compartida. La flota quedó verde tras regenerar los assets Tiled de 206/208/209/213, corregir la ruta de 213 y migrar 107 a la API actual de `XLimitedPlayfield`; `tools/tiled/prepare-beginning-fields-assets.sh` reproduce esos assets desde un `out/` limpio cuando el TMX externo está disponible. El gate `api-deps` está implementado con baseline (`core=33`, `debug=17`, `audio=56`, `ui=100`, `render=127`, `world=184`, `game=190`, `api=279`) y se ejecuta en la pasada completa de host tests. El baseline de casts se actualizó para conversiones numéricas ya existentes, `tile_visibility_index` usa `eng::Ref`, 214 dejó de declarar `SysBase`/`g_eng_run_status` y el baseline de `doc-coverage` recoge la deuda histórica; `run-host-tests.sh -j 6` termina con **exit 0**.

- Gate de presupuesto de dependencias por fachada: **hecho** en `tools/check/api-deps.mjs` + `api-deps-baseline.json`, integrado en la pasada completa de host tests; la deuda histórica de documentación queda en `doc-coverage-baseline.txt`.
- `api-facade` actualizado para aceptar las fachadas temáticas y evitar que código nuevo vuelva al paraguas por comodidad.
- Medición de build limpio y de segunda demo en cada fase, registrada en este roadmap o en el `VALIDATION.md` correspondiente.
- `HEADER_POLICY.md` y `BUILD_AND_RUN.md` enlazan este plan.

## 4. No objetivos

- C++ modules: el toolchain m68k y el flujo actual no lo justifican.
- Unity builds: ocultan dependencias y no reducen el coste real por cabecera.
- Mover a `.cpp` rutas calientes o plantillas para maquillar el tiempo de compilación.
- Cambiar `.hpp` por `.h` como fin en sí mismo: la «cabecera clásica» aquí significa declaración separada de implementación, no una extensión distinta.
