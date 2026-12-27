# HOST-548 - quest_stage_inactive

Test de regresión de `engine/include/eng/rpg/quest.hpp` (`quest_stage`).

## Qué valida

- Quest inactiva con `stage_first = 2` devuelve `quest_stage == 0` (antes `0 - 2` se envolvía a `u8` = 254).
- Al abrir, el stage relativo es 0; tras cumplir el primer stage es 1; al cerrar (`Done`) vuelve a 0.
- Quest inexistente/índice fuera de rango y stage guardado incoherente devuelven 0.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/rpg/548_quest_stage_inactive
```
