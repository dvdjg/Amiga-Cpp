# Tests HOST — contract

Categoría `contract` de la batería host (L1), dedicada a los gates de calidad del contrato API v1 (H2). El índice de categorías está en [../README.md](../README.md) y la taxonomía en [docs/testing/TAXONOMY.md](../../../docs/testing/TAXONOMY.md).

## Catálogo

| ID | Test | Qué cubre |
|----|------|-----------|
| HOST-540 | [api_v1_contract_gates](540_api_v1_contract_gates/README.md) | Clasificador fps estable compartido (`games/700_arkanoid/analyze-lib.mjs`) con fixtures PASS/FAIL (mediana, ventanas, dispersión, cuantización); autotest del runner de contrato con fixture simulado; e invocación de `tools/check/api-contract.*` sobre `games/700_arkanoid/src` y compilación de `tests/contract/api_v1` cuando existen (si faltan, SKIP con dependencia H0/H1). |

## Dependencias de otros hilos

- H0: `tools/check/api-contract.{mjs,sh}`, `engine/include/eng/api/game_api.hpp` y `tests/contract/api_v1/**`.
- H1: `games/700_arkanoid/src/**`.
- Mientras esas rutas no existan, el test HOST-540 pasa sus fixtures propios y reporta `SKIP` explícito con la dependencia; al aparecer se ejecutan sin cambios.
