# HOST-544 - cpp23_portability

Test host de **portabilidad C++23** del subconjunto lógico: incluye en un solo TU todas las cabeceras de `eng/core`, `eng/ai/planning`, `eng/ai/navigation`, `eng/rpg`, `eng/sim/world.hpp` y `eng/adv/navigation.hpp`, y ejercita lo que sustituye a las extensiones GNU/Clang.

## Qué valida

- Compilación del TU completo con GCC/Clang `-std=c++23` y con MSVC `/std:c++latest` (ver README de `tests/host` para el comando MSVC).
- Tipos exactos `eng::u8/u16/u32/u64`/`s*` y `uintptr` sin depender de `int`/`long` del host.
- `ENG_TRAP`/`ENG_ASSERT` (vía `Span::at`/`Optional`), `eng::util::bit_cast`, `countl_zero`/`countr_zero`/`popcount` y `hash_string` sin `reinterpret_cast` en `constexpr`.
- Convivencia de `eng::util::Hex` (coordenada hexagonal, `grid.hpp`) con `HexValue`/`hex()` (`text_line.hpp`), que antes chocaban al incluir ambas.
- Instanciación mínima de `eng::sim::SimWorld`, `eng::rpg::ItemStore` y `eng::ai::NavMesh<..., NavCrossWide>`.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/core/544_cpp23_portability
```

Para MSVC (x64; detecta 14.52+ y usa `/std:c++23`, o `/std:c++latest` en 14.51):

```bash
bash tools/run-host-tests-msvc.sh tests/host/core/544_cpp23_portability
MSVC_STD=c++latest bash tools/run-host-tests-msvc.sh tests/host/core/544_cpp23_portability
```

También se puede compilar a mano con `cl /std:c++23 /permissive- /Zc:__cplusplus /Iengine\include` (o `/std:c++latest`).

`tools/run-host-tests.sh` usa `-std=gnu++23` por defecto y `--strict` cambia a `-std=c++23 -pedantic-errors` (sin extensiones GNU). `tools/check/cpp23-portability.sh` barre el manifiesto `header_only.json` (TU 544 + TU combinado + cada cabecera por separado) con GCC y Clang; este TU incluye ya todas las cabeceras de `core`, `ai`, `rpg`, `sim`, `adv`, `assets`, `hud`, `memory` y `field/tile_access.hpp`. Para auditar a mano, además `g++ -std=c++23 -pedantic-errors -fsyntax-only -Iengine/include <tu.cpp>`.

## Referencia

`engine/include/eng/core/types/types.hpp` (sección de primitivas portables), `docs/engine/architecture/CODING_STYLE.md`.
