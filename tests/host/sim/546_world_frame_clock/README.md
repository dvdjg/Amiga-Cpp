# HOST-546 - world_frame_clock

Test de regresión de `engine/include/eng/sim/world_core.hpp`: dueño único del reloj de frame.

## Qué valida

- `tick_realized` avanza `frame()` una vez por llamada (es el dueño del frame).
- `tick_abstract` ya **no** avanza el reloj: el patrón `tick_realized` + `tick_abstract` por frame incrementa `frame()` exactamente una vez (antes dos).
- `begin_frame()` existe para bucles que solo usan el plano abstracto; `tick_abstract` aislado no mueve el reloj.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/sim/546_world_frame_clock
```
