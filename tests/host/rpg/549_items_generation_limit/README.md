# HOST-549 - items_generation_limit

Test de regresión de `engine/include/eng/rpg/items.hpp`: límite de reciclado de `ItemStore`.

## Qué valida

- Cada hueco recorre las generaciones `1..255`; durante 254 reciclados los handles de la generación 1 siguen caducados.
- El reciclado 256 vuelve a la generación 1 y el handle antiguo vuelve a coincidir (ABA), tal como documenta `ItemHandle`/`ItemStore`/`RPG_LAYER.md`.
- Si un juego recicla más de 255 veces un hueco con referencias vivas debe retirarlo o ampliar handle/save.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/rpg/549_items_generation_limit
```
