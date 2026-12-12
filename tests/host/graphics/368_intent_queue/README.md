# Test HOST-368: `eng::graphics::IntentQueue` (intención no bloqueante + completación)

El frente común de lo asíncrono del engine: **declarar una intención ENCOLA** (no ejecuta, no
bloquea), `flush()` avanza sin esperar, `wait(ticket)` es el **único** bloqueo, y al ejecutarse
cada petición se **avisa** por la política `Done`. Ver
[`INTENT_PLANNER.md`](../../../../docs/engine/architecture/INTENT_PLANNER.md).

## Respalda

| Cabecera | Qué |
|---|---|
| [engine/include/eng/graphics/intent_queue.hpp](../../../../engine/include/eng/graphics/intent_queue.hpp) | `IntentQueue<N, Item, Executor, Done>`, `Ticket`, `DrawIntent`/`DrawQueue` |

## Comprueba

- **Declarar no ejecuta** (no bloquea): `enqueue` solo encola y devuelve un `Ticket` creciente.
- **Cola llena no bloquea**: devuelve `kInvalidTicket`; `pending()`/`capacity()` publican la presión.
- Un ejecutor que devuelve `false` pide **reintento**: el frente no se marca `Done` y `flush()` no se bloquea.
- `flush()` ejecuta la cola **sin esperar** y **avisa por ticket** (`Done`).
- `wait(t)` espera —solo si se pide— a que la petición `t` se haya ejecutado.
- **`DrawRecipe`** (setup): `emit` devuelve cuántas intenciones entraron; el bucle la reproduce con trabajo mínimo.
- **`scene::DrawLayer`** (el caso general, en `eng/scene/layer.hpp`): `add(forma, x, y)` en el setup + `move`/`emit` por frame — el frame **solo** toca lo dinámico (la posición); `emit` devuelve el número de intenciones encoladas y se detiene si la cola se llena.
- **`scene::DrawPlanner`**: fachada cola + ejecutor + `IntentDonePoster` (simétrica con `SoundPlanner`); `Rect`/`Line` se dibujan por `DrawTarget` y `Sprite` por `FramePlan`. También cubre la construcción vacía + `bind` del planner persistente que usa la demo 086.

**Nota de diseño**: el `Done` se **copia** en la cola, así que debe ser un **handle** (referencia a
un posteador/puerto), no un valor con estado propio.

## Ejecución

```
CXX=<g++ del entorno> bash tools/run-host-tests.sh tests/host/graphics/368_intent_queue
```
