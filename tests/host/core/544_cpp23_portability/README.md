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

Para MSVC (x64, VS 2022/18 con `/std:c++latest`):

```cmd
cl /nologo /std:c++latest /permissive- /Zc:__cplusplus /W3 /Iengine\include ^
   /Fe:%TEMP%\544_msvc.exe tests\host\core\544_cpp23_portability\src\main.cpp
%TEMP%\544_msvc.exe
```

`tools/run-host-tests.sh` compila con `-std=gnu++23`; para auditar extensiones usar además `g++ -std=c++23 -pedantic-errors -fsyntax-only -Iengine/include <tu.cpp>`.

## Referencia

`engine/include/eng/core/types/types.hpp` (sección de primitivas portables), `docs/engine/architecture/CODING_STYLE.md`.
