# Subconjunto header-only para consumidores C++23 (GDExtension)

El engine expone un **subconjunto lógico header-only** consumible desde un proyecto host C++23 sin depender de `engine/src/platform`, de `support/` ni del runtime Amiga. Está pensado para librerías que comparten lógica con `Amiga-Cpp` (p. ej. la GDExtension de Real Politics) con MSVC `/std:c++23` (toolset 14.52+) o `/std:c++latest` (14.51) y con GCC/Clang/NDK `-std=c++23`.

## Qué incluye

El manifiesto [`header_only.json`](../../../header_only.json) es la fuente única: módulos, cabeceras sueltas, dependencias condicionales, categorías de test y dialectos por compilador.

| Módulo | Uso principal | Verificación |
|--------|---------------|--------------|
| `eng/core` | tipos, matemáticas, `Fixed`/`MiniFloat16`, utilidades sin STL | HOST-544 y categoría `core` |
| `eng/ai` | `planning`, `decision`, `navigation`, `perception`, `steering` | HOST-544 y categoría `ai` |
| `eng/rpg` | hechos, objetos, inventario/equipo, stats, reloj, quest, save | HOST-544 y categoría `rpg` |
| `eng/sim` | ecosistema vivo, cuerpo, clima, biomas, planificador numérico | HOST-544 y categoría `sim` |
| `eng/adv` | walkboxes, ruta, cámara, verbos, diálogo | HOST-544 y categoría `adv` |
| `eng/assets` | `Model3D`/UAF | HOST-544 |
| `eng/hud` | modelo/regiones/tema HUD | HOST-544 |
| `eng/memory` | arenas | HOST-544 |
| `eng/field/tile_access.hpp` | política de coordenadas de tile (incluida por `eng/assets/uaf.hpp`) | HOST-544 |
| `eng/cpu/m68k` | **solo** instalación condicional para builds Amiga (`__mc68000__`) | no se barre en host |

**Fuera del subconjunto**: `engine/src/platform`, `support/`, `eng/platform`, `eng/os` y `eng/api` (fachada de juego con backend/plataforma). Las cabeceras del manifiesto no incluyen ninguna de esas raíces; lo vigila `node tools/check/header-only.mjs`.

## Consumir con CMake

Target `INTERFACE` exportado como `AmigaCpp::headers` (C++23, sin binarios ni fuentes de plataforma):

```cmake
add_subdirectory(path/a/Amiga-Cpp)          # o FetchContent / find_package(AmigaCppHeaders CONFIG REQUIRED)
target_link_libraries(mi_gdextension PRIVATE AmigaCpp::headers)
```

Instalación y paquete:

```bash
cmake -S . -B out/cmake-build -DCMAKE_BUILD_TYPE=Release
cmake --install out/cmake-build --prefix <prefijo>
# consumidor: find_package(AmigaCppHeaders CONFIG REQUIRED); target_link_libraries(... AmigaCpp::headers)
```

Los tests host del subconjunto se registran con `-DAMIGA_CPP_HEADER_ONLY_BUILD_TESTS=ON` (`ctest` ejecuta las 163 pruebas de `core`, `ai`, `sim`, `rpg` y `adv`).

Sin CMake, basta `-I engine/include` y el dialecto C++23 del compilador; no hace falta ninguna librería de enlace.

## Matriz de compiladores y dialectos

| Compilador | Flags recomendados | Estado verificado |
|------------|--------------------|-------------------|
| GCC 16.2 (WinLibs UCRT) | `-std=c++23 -pedantic-errors -Wall -Wextra` | TU estricto, 212 cabeceras por separado, 163 tests host y CMake/CTest |
| Clang 23.1.8 (llvm-mingw UCRT) | `-std=c++23 -pedantic-errors -Wall -Wextra` | TU estricto, 212 cabeceras por separado, 163 tests host |
| MSVC 19.52 (14.52) | `/std:c++23 /permissive- /Zc:__cplusplus /utf-8` | 163 tests host y HOST-544 |
| MSVC 19.52 con fallback 14.51 | `/std:c++latest /permissive- /Zc:__cplusplus /utf-8` | HOST-544 (el script MSVC elige `c++latest` si detecta < 19.52) |
| m68k GCC 15.2 (`m68k-amiga-elf`) | `gnu++23` (scripts de demos Amiga sin cambios) | build Amiga existente |

Diferencias encapsuladas en cabecera: `eng/core/types/types.hpp` centraliza `ENG_TRAP`/`ENG_UNREACHABLE`/`ENG_ALWAYS_INLINE`/`ENG_NOINLINE`/`ENG_USED`/`ENG_WEAK`/`ENG_SECTION`, `bit_cast` y builtins de bits; `eng/core/util/type_traits.hpp` alterna los rasgos triviales de Clang 23+ con los de GCC/MSVC. No se usa C++20 como fallback: `if consteval` es requisito de `core/math/{fixed,minifloat_math,noise}.hpp`.

## Reglas para no salirse del estándar

- Las cabeceras públicas compilan en C++23 estricto (`-std=c++23 -pedantic-errors` en GCC/Clang; `/std:c++23 /permissive- /Zc:__cplusplus` en MSVC 14.52+ y `/std:c++latest` en 14.51). No se admite C++20 como fallback.
- Las extensiones de compilador (`__attribute__`, `__builtin_*`, `asm`, `typeof`, VLAs, statement expressions, `__has_*`) solo aparecen encapsuladas en `eng/core/types/types.hpp` (`ENG_*`) o `eng/core/util/type_traits.hpp`, con alternativa estándar/MSVC y comentario del motivo.
- Las ramas Amiga/m68k (`__mc68000__`, `asm`, `eng/cpu/m68k`) permanecen guardadas por arquitectura; el host compila la ruta portable equivalente sin `engine/src/platform` ni `support/`.
- Cada cabecera es autocontenida y el manifiesto `header_only.json` no puede incluir `eng/platform`, `eng/os` ni `eng/api`.
- Regla operativa completa en `docs/engine/architecture/CODING_STYLE.md` §Portabilidad C++23 y `AGENTS.md` §1.20.

## Comandos reproducibles

```bash
node tools/check/header-only.mjs                     # valida el manifiesto y la frontera sin platform/support
bash tools/check/cpp23-portability.sh                # GCC + Clang estricto; TU 544 + TU combinado + barrido por cabecera
CXX=g++ bash tools/run-host-tests.sh --strict --category core   # idem para ai, sim, rpg, adv
bash tools/run-host-tests-msvc.sh                    # MSVC: categorias del subconjunto (c++23 o c++latest automatico)
MSVC_STD=c++latest bash tools/run-host-tests-msvc.sh tests/host/core/544_cpp23_portability
```

CI: `.github/workflows/header-only.yml` (Linux GCC 14, Linux Clang 18 y Windows MSVC) ejecuta el manifiesto, el barrido estricto, CMake/CTest y los tests por categoría.

## Regresiones cubiertas

- Reloj de `SimWorldCore` (`begin_frame`/`tick_realized`/`tick_abstract`): HOST-546.
- `NavMesh<..., NavCrossWide>` (cruces anchos `s16`): HOST-545.
- `NavMesh::manhattan` con `s16` grande sin desbordar: HOST-547 y HOST-552.
- `quest_stage` inactivo: HOST-548.
- `walkbox_route` sin cadena fija de 64, ruta de un punto y `line_clear`: HOST-475 y HOST-550.
- `ItemStore` límite de generación (255 vidas + ABA documentado): HOST-549.
- `noise_grid_cache` / `NoiseGrid2` equivalencia bit a bit y reconstrucción por seed/periodo: HOST-444.

## Límites y deuda conocidos

- **`noise_grid_cache`**: la rejilla `static` por escalar no es reentrante ni segura para hilos; dos contextos con seed/periodo distintos se pisan si comparten la caché. Un consumidor multihilo debe usar un `NoiseGrid2<S>` propio por contexto (o serializar las llamadas `*_cached`); `fbm2`/`turbulence2`/`ridged2` libres no comparten estado. En `if consteval` se usa la ruta pura (sin caché) con resultado idéntico bit a bit.
- **`ItemHandle`**: la generación es `u8` sin 0; cada hueco tiene 255 vidas y el reciclado 256 vuelve a 1, por lo que un handle de hace 255 vidas puede coincidir (ABA). Documentado en `eng/rpg/items.hpp` y `docs/engine/architecture/RPG_LAYER.md`; no se amplía el handle para no cambiar el layout de 2 bytes ni el formato de save.
- **`line_clear`**: muestreo de `samples + 1` puntos (por defecto 8 intervalos), no intersección exacta; un hueco más estrecho que `longitud / samples` puede caer entre muestras (HOST-550 fija el límite: hueco de 3 px se escapa con 8 y se detecta con 200). Para rutas que necesiten precisión, subir `samples`.
- **`double`**: los únicos usos en el subconjunto son metadatos de compilación (`numeric_traits`, generación `constexpr` de tablas de `fixed_math.hpp`) y el soporte explícito de `scalar_traits<double>` en host; los generadores (`sim/gen/world_gen.hpp`, `SimWorldCore`) no usan `double` en runtime.
- **Amiga/m68k**: los scripts de build/run/analyze y `support/` no se modifican; `eng/cpu/m68k` se instala para builds cruzados y las ramas `__mc68000__` permanecen encapsuladas en `core/math/{arith,fixed_affine,light}.hpp`.
