# HOST-540 — api_v1_contract_gates

Test host de apoyo de H2 (R0). `src/main.cpp` es un envoltorio mínimo que localiza la raíz del repo y lanza `tests/host/contract/run-contract-gates.mjs` con `node`.

## Qué valida

- **Clasificador fps estable**: `games/700_arkanoid/analyze-lib.mjs` sobre los casos de `tests/host/contract/fixtures/fps-cases/` (PASS con mediana `>= 49` y dispersión baja; PASS cerca del umbral; FAIL por mediana baja, dispersión alta, ventanas insuficientes, cuantización a 2 campos/frame y muestras vacías). También ejecuta el CLI `games/700_arkanoid/analyze-fps.mjs --from-json` y comprueba que su código de salida coincide.
- **Runner de contrato (autotest)**: invoca el checker simulado `fixtures/mock-api-contract.mjs` sobre `fixtures/blocked-src` (debe fallar con mensaje claro) y `fixtures/clean-src` (debe pasar); valida además el escáner de includes de ejemplos y la compilación `-fsyntax-only` con fixtures temporales.
- **`tools/check/api-contract.*` real (H0)**: si existe, se ejecuta con `games/700_arkanoid/src` como argumento (si el juego aún no tiene `src`, SKIP con dependencia H1). Un código de salida distinto de 0 se reporta como violación con la salida del checker.
- **Ejemplos `tests/contract/api_v1` (H0)**: si existen junto a `engine/include/eng/api/game_api.hpp`, comprueba que cada `.cpp/.hpp` solo incluye `<eng/api/game_api.hpp>` como header del engine (`eng/` o `support/`), y compila los `.cpp` con `CXX` (defecto `g++`) en `-std=gnu++23 -I engine/include -fsyntax-only`.

## Dependencias y SKIP

- H0: `tools/check/api-contract.{mjs,sh}`, `engine/include/eng/api/game_api.hpp`, `tests/contract/api_v1/**`.
- H1: `games/700_arkanoid/src/**`.
- Si faltan, el test sigue pasando sus fixtures propios y muestra `SKIP` en el resumen; no se convierte en fallo hasta que exista la dependencia.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/contract/540_api_v1_contract_gates
node tests/host/contract/run-contract-gates.mjs
```
