# Librería de IA de juego y técnicas de diseño (`eng::ai`)

`engine/include/eng/ai/` reúne los algoritmos de **IA clásica de videojuego** que el
engine puede ejecutar en el A500 sin `malloc`, sin excepciones y de forma determinista:
planificación de acciones, decisión, navegación, movimiento y percepción. Es la capa
de la «lógica de juego» (ver la separación de capas de [CODING_STYLE.md](CODING_STYLE.md)):
no conoce hardware, no incluye registros ni DMA y compila igual en host que en el
cruce `m68k`.

Las **técnicas de diseño de videojuego** (pacing, dificultad dinámica, recompensas,
diseño de niveles) son conocimiento y patrones, no código: su catálogo y su orden de
adopción viven en [ROADMAP_GAME_AI.md](../../guides/roadmap/ROADMAP_GAME_AI.md).
Cuando una de ellas necesite una pieza de engine (un director de dificultad, un
programador de recompensas), se implementa en `eng::ai::design` con consumidor real.

## 1. Encaje con lo que ya existe

`eng::ai` **complementa** `eng::util` y las matemáticas de `eng::math`; no las duplica:

```
   eng/core/ + eng/core/util/               eng/ai/  (esta librería)
   ──────────────────────────               ──────────────────────────────
   BitSet<N>        conjunto de bits  ◄──── WorldState  (hechos del mundo)
   HashMap<K,V,N>   tabla fija        ◄──── cierre de A* + deduplicación de estado
   PriorityQueue    heap fijo         ◄──── cola abierta del planner A*
   pathfinding.hpp  BFS/A* en rejilla       navigation/  (navmesh, flow field)
   random/noise     variación               decision/    (utilidad, comportamiento)
```

Puntos de reutilización explícitos:

- `WorldState` encapsula un `eng::util::BitSet<32>` (tope `max_facts`); el significado de
  cada hecho (`Fact`, un `u16`) lo fija el juego con un `enum`.
- El planificador usa `eng::util::HashMap` (estado → mejor coste, deduplicación `O(1)`)
  y `eng::util::PriorityQueue` (min-heap por `f`), ya verificados por HOST-083/089.
- La búsqueda en rejilla (`eng::util::bfs`/`astar`) es para mapas **densos**; la
  navegación sobre geometría/topología de `eng::ai::navigation` la usará como
  primitiva cuando exista.
- La máquina de estados genérica existe en `eng::util` (`core/util/state_machine.hpp`,
  HOST-108); `eng::ai::decision` se construye **sobre** ella (no se duplica una FSM).
- La capa de **ecosistema vivo** `eng::sim` ([SIM_ECOSYSTEM.md](SIM_ECOSYSTEM.md)) se
  construye **sobre** esta librería (utilidad, percepción, navegación y GOAP) y añade el
  estado de criatura (necesidades, personalidad, mente, conocimiento, jerarquía, genética,
  sociedad) y el LOD abstracto/realizado; `sim/planner.hpp` **envuelve** `Goap`/`NumericGoap`
  (dominio por plantilla) para las criaturas que planifican. No reimplementa las primitivas
  de `eng::ai`.

## 2. Organización por familias

Cada familia de técnicas tiene su subcarpeta y su espacio de nombres (`eng::ai`), de
modo que añadir una técnica nueva no reordena nada:

```
engine/include/eng/ai/
├── planning/     → PLANIFICACIÓN de acciones (goap.hpp; futuro HTN, planificador jerárquico)
├── decision/     → DECISIÓN por tick (agent_fsm.hpp; futuro utility AI, behavior trees, selectores)
├── navigation/   → NAVEGACIÓN en el mapa (navmesh lite tipo Recast/Detour, flow fields)
├── steering/     → MOVIMIENTO continuo (seek/flee/arrive, flocking, evasión)
├── perception/   → MEMORIA y creencias (influence maps, blackboard, sensores, threat)
└── design/       → DISEÑO con consumidor (director de dificultad, recompensas, pacing)
```

La decisión se apoya en la FSM genérica de `eng::util` (`state_machine.hpp`, HOST-108) y en el
emisor de eventos (`event.hpp`, HOST-109): `AgentFsm` (en `decision/`) **contiene** la
`StateMachine` y añade los efectos de entrada/salida; no reimplementa transiciones.

```
   percepción          decisión            planificación
   ┌──────────┐       ┌──────────┐        ┌──────────────┐
   │ influence│──────►│ FSM /    │───────►│ GOAP         │
   │ blackboard│      │ utility  │        │ (plan de      │
   └──────────┘       │ behavior │        │  acciones)    │
        ▲             └────┬─────┘        └──────┬───────┘
        │                  ▼                     ▼
        │            navegación            steering (seguir
        └────────────(navmesh/flow)◄────── el plan / moverse)
```

## 3. Planificación: GOAP (`eng/ai/planning/goap.hpp`)

**GOAP** (Goal-Oriented Action Planning) describe al agente con **hechos booleanos** y
las acciones como **precondiciones + efectos + coste**; el planificador busca con A*
la secuencia de coste mínimo que lleva del estado actual al objetivo. Referencia de la
técnica: A. Alex, *Using GOAP for Advanced Gaming AI Techniques*
(<https://arnauld-alex.com/using-goap-for-advanced-gaming-ai-techniques>), basada en el
planificador de *F.E.A.R.* (Orkin). La implementación es propia, freestanding y sin
heap.

### 3.1 Modelo

Los tipos cuelgan de un **dominio** `Goap<MaxFacts>`, que se declara una sola vez con un
alias (`using Ai = eng::ai::Goap<>;`); así la capacidad se escribe una vez y no se repite
por el código.

| Tipo | Papel |
|---|---|
| `Fact` (`u16`) | índice de un hecho booleano; su significado lo fija el juego |
| `Ai::State` | `MaxFacts` hechos booleanos (`BitSet`); `key()` los empaqueta en `u32` (o en dos palabras si son 64) |
| `Ai::state(hechos…)` | construye un estado a partir de sus hechos (constantes o de runtime) |
| `Ai::Action` | `pre_true`, `pre_false`, `eff_add`, `eff_del`, `cost`, `name` |
| `Ai::Builder` | constructor fluido (`named`/`cost`/`require`/`forbid`/`produce`/`consume`) |
| `Ai::Goal` | `want_true` (hechos exigidos a 1) y `want_false` (exigidos a 0) |
| `Ai::goal(hechos…)` | construye un `Goal` con los hechos exigidos a 1 |
| `Ai::Domain<MaxActions>` | dominio listo: `actions` (`Array`) + `goal`; el planner lo acepta directo |
| `Ai::Planner<MaxNodes>` | A* hacia delante; `plan()`, `found()`, `plan_cost()`, `expansions()` |
| `Ai::Planner::set_budget` | **presupuesto de expansiones**; si no alcanza el objetivo, `partial()` y el **mejor plan parcial** (prefijo; no se cachea). Ver HOST-320 |
| `Ai::Planner::plan_cached` | como `plan()` pero con **caché** por `(estado, objetivo)`; `clear_plan_cache()` (vaciado total) |
| `Ai::Planner::invalidate_selective` | descarta solo las entradas cuyo plan **depende** (`used_facts`) de un hecho cambiado; compacta el pool. Ver HOST-321 |

`MaxFacts` solo admite dos valores: **32** (por defecto, clave `u32`) o **64** (clave de
64 bits empaquetada en dos palabras). No hay valores intermedios útiles: `BitSet<N>` ocupa
una sola palabra para todo `N ≤ 32` y el código generado es idéntico, así que lo único que
cambia de verdad es el ancho de la clave. El otro parámetro de la API es el presupuesto de
búsqueda del `Planner<MaxNodes>`, con valor por defecto. Consulta de estado:
`applicable(s, a)`, `apply(s, a)`, `satisfies(s, g)` y `goal_distance(s, g)`, que deducen
`MaxFacts` de sus argumentos.

El Bloom del planner es **opt-in** mediante el cuarto parámetro de `Planner` (`BloomBits`; 0
por defecto). `false` en `may_contain` garantiza que el estado es nuevo y omite la búsqueda en
`m_best`; `true` siempre se confirma en el `HashMap` exacto, que sigue siendo la autoridad del
coste. Por tanto los falsos positivos pueden reducir el ahorro, pero no alterar la solución. La
memoria adicional queda limitada a `BloomBits / 8` bytes de bits más los contadores del filtro y
se instancia dentro del planner; `bloom_stats()` informa consultas, negativas, posibles y falsos
positivos confirmados. HOST-426 compara sin filtro y con 32/256 bits: en Hanoi de tres discos,
256 bits evitan 22 de 50 búsquedas exactas y no producen falsos positivos en esa muestra; 32 bits
evitan 10 y producen 12 falsos positivos. Es un resultado de ese escenario, no una garantía de
tasa para otros dominios.

**Medido: el prefiltro no mejora el planner y por eso queda desactivado.** Aunque omite búsquedas
exactas, `may_contain` **recalcula** el `Hash<KeyT>` de la clave que `m_best.find` volvería a
calcular, y la sonda del `HashMap` que se evita es más barata que ese hash: el Bloom paga su
trabajo (hash del `step` + pruebas de bit) en **todas** las consultas y solo ahorra la sonda de
las negativas. En una microbenchmark con clave de 64 bits (Hanoi 6 discos, `-O2`, mapa de
768-2048 nodos) el planner con Bloom resultó **~13-16 % más lento** (plan, coste y expansiones
idénticos), y la penalización no depende del tamaño del filtro ni de la carga del mapa; en el
68000 el hash es relativamente más caro que la sonda, así que la brecha sería mayor. Un filtro
Bloom ayuda cuando la comprobación exacta es cara (disco/red), no sobre un mapa in-memory O(1).
`BloomBits` se conserva como opt-in documentado y **no debe activarse en GOAP**; el cacheo
`next_key = next.key()` (calcular la clave una vez por sucesor) sí es una micro-mejora que se
mantiene.

### 3.2 Uso

```cpp
enum : eng::u16 { kHarina, kHuevos, kMezcla, kHorneado };
using Ai = eng::ai::Goap<>;                  // 32 hechos (el caso normal)
constexpr eng::util::Array<Ai::Action, 3> acciones { {
    Ai::Builder{}.named("comprar").produce(kHarina, kHuevos).build(),
    Ai::Builder{}.named("batir").require(kHarina, kHuevos).produce(kMezcla).build(),
    Ai::Builder{}.named("hornear").require(kMezcla).produce(kHorneado).build(),
} };
Ai::Goal meta;
meta.want_true.facts.set(kHorneado);

Ai::Planner<64> planner;            // en Amiga: instancia estatica, no de pila
eng::u16 plan[8];
const eng::usize n = planner.plan(Ai::state(), meta, acciones.span(),
                                  eng::Span<eng::u16> {plan, 8u});
```

`plan()` escribe en `plan` los índices de acción (de primero a último) y devuelve su
número. Un plan vacío con `found() == true` significa que el estado ya cumplía el
objetivo; `found() == false` con `0` significa que no hay solución (o no cabe en
`out`/`MaxNodes`).

Para no repetir `Array` + `Goal`, `Ai::Domain<MaxActions>` agrupa ambos y el planner tiene
una sobrecarga: `Ai::Domain<3> problema { { a0, a1, a2 }, Ai::goal(kMeta) };
planner.plan(start, problema, out);`. Ahorra un argumento y una declaración; compensa cuando
hay varios dominios o agentes, y aporta poco con uno solo.

### 3.3 Coste y límites (A500)

- El planificador usa `HashMap`, `PriorityQueue` y los nodos **inline** en el objeto
  `Ai::Planner`. `MaxNodes` dimensiona los tres: con la clave de 32 bits, `Ai::Planner<256>`
  ocupa **8486 B** (`Ai::Planner<128>`, 4358 B); con la de 64 bits, **12 630 B**
  (`Ai::Planner<128>`, 6454 B). La **caché de planes** (`plan_cached`, 4 entradas y 64
  acciones por defecto) suma ~200 B a esas cifras. Se instancia en **memoria estática** (no
  en la pila del 68000) y se ejecuta en `init` o en una tarea de fondo (`eng::task`), nunca en
  el camino por frame. Tamaños medidos con el compilador cruzado (sonda `Show<sizeof(T)>`,
  `-mcpu=68000`): `State` 4 B (32 hechos) / 8 B (64), `Action` 22 B / 38 B.
- La clave de 64 bits se empaqueta en **dos `u32`** (`StateKey64`), no en un
  `unsigned long long`: el 68000 no tiene aritmética nativa de 64 bits y `long long` acabaría
  en libcalls (`__ashldi3`, `__lshrdi3`). El hash combina las dos palabras con `hash_u32` y el
  gate de codegen (`c_goap64_ops`) comprueba que esas libcalls no aparecen. Un índice de hecho
  fuera del rango del dominio dispara `illegal` (contrato de `BitSet`).
- La heurística es el número de hechos del objetivo pendientes. Es **admisible cuando
  cada acción satisface como mucho un hecho del objetivo** (el caso de estos planes); si
  una acción resolviera varios hechos de golpe, la heurística puede sobreestimar y el
  plan deja de estar garantizado como óptimo (sigue siendo válido). Con un único hecho
  objetivo degenera en búsqueda de anchura.
- Agotar `MaxNodes` no corrompe nada: `plan()` devuelve `0` y `found()` queda a `false`.
  `expansions()` informa del trabajo real y sirve para dimensionar el presupuesto.

### 3.4 Escenarios verificados

HOST-107 ejercita el planner con tres dominios clásicos (y los reproduce paso a paso):

| Escenario | Modelo | Plan | Coste | Nodos |
|---|---|---|---:|---:|
| Torres de Hanoi (3 discos) | un hecho «disco d en poste p» por disco/poste; 18 acciones generadas en `constexpr`; `forbid` de los discos menores | 7 | 7 | 17 |
| Receta de un pastel | 8 hechos (ingredientes, mezcla, horno, horneado, decorado); coste por acción | 8 | 20 | 35 |
| Misión de un soldado | obstáculo (alambre) + utensilio (alicates) + llave/puerta + máquina (generador/puerta eléctrica) + arma/munición | 13 | 26 | 81 |

Además, el test cubre los casos límite (objetivo ya cumplido, objetivo sin solución y
`forbid`) y declara **dos dominios de distinta clave** en la misma unidad de traducción: el de
32 hechos (`Goap<>`, el de los escenarios) y uno de 64 (`Goap<64>`) que usa el hecho `63`, el
último válido, y ejercita la clave de dos palabras (`StateKey64`). El contenedor `Ai::Domain`
se prueba con un problema mínimo (3 acciones encadenadas, coste 3).

### 3.5 GOAP numérico (cuantizado) — `NumericGoap`, alias de `goap.hpp`

`eng::ai::NumericGoap<MaxVars>` (alias de `eng::ai::Goap<32, MaxVars>`) añade al GOAP
booleano hasta **4 variables de
nivel** (`u8`, 0..255): los enteros son niveles directos y los **decimales**, niveles
escalados (p. ej. `Fixed` q4.4 = nivel/16). La clave sigue siendo **exacta** (32 bits de
hechos + 32 de niveles) y el planner es el mismo A* determinista, sin heap.

- **Acción**: booleanos (`require`/`forbid`/`produce`/`consume`) + numéricos
  (`var_ge`, `var_le`, `add`, `sub`, `set_var`), saturados a 0..255.
- **Cachés**: `plan_cached` (memo de planes por `(start, goal)` con pool) y
  `plan_reusing` (reutiliza el **sufijo** del plan anterior tras ejecutar un paso).
- **Invalidación selectiva**: cada entrada guarda `used_facts`/`used_vars` (unión de
  precondiciones y efectos del plan); `invalidate_selective` descarta solo lo afectado y la
  política **LRU+menos-usos** desaloja al llenarse. Ver HOST-316.
- **Heurística relajada** (`plan_relaxed`): `h_max` sobre hechos (relajación por
  borrado) + cota numérica por el mayor delta por acción, con **memo de `h` por estado
  entre llamadas** (`heuristic_hits`). Guía mejor; no garantiza optimalidad estricta.
- Límites: `MaxFacts <= 32` y `MaxVars <= 8` (clave exacta de 64 bits hasta 4 variables;
  **ancha**, `StateKeyNVWide<2>`, de 5 a 8). Para más, componer dominios.

En `eng::sim` el dominio es un **parámetro de plantilla** de `PlannerDriver` y de
`SimWorld`: `SimGoap` (booleano, por defecto y más ligero) o `SimNumericGoap<N>`
(magnitudes). Ver `SIM_ECOSYSTEM.md` §9 y HOST-322.

La **versión ampliada** de la planificación (estado híbrido hechos+niveles, acciones con `target` y
coste dinámico, *anytime* con presupuesto, caché con invalidación selectiva, plan coordinado y HTN
ligero) se especifica en [`GOAP_EXTENDED.md`](GOAP_EXTENDED.md); se adopta por fases en
`ROADMAP_GAME_AI.md` (G7).

Verificación: HOST-185 (enteros, decimales, saturación, memo y sufijo) y HOST-186
(heurística relajada con memo).

### 3.6 HTN: planificación jerárquica (`htn.hpp`)

`eng::ai::Htn<MaxFacts, MaxActions, ...>` es la **otra familia** de planificación: no busca
con A\* sino que **descompone** una tarea compuesta en subtareas por **métodos**
(precondición → lista de subtareas) hasta acciones primitivas, comprobando que cada una sea
aplicable en el estado que va resultando, con **backtracking acotado** (`MaxDepth`/`MaxPlan`).
Explora **todas** las descomposiciones y elige la de **coste mínimo** (coste de las acciones
+ coste propio del método); la `priority` desempata a igual coste. Los subtasks pueden ser
**compuestos anidados** (`compound(i)`) y el estado resultante se propaga al llamador.
Reutiliza `Goap`'s `State`/`Action` y `applicable`/`apply`; determinista y sin heap.

Codificación de una subtarea (`u16`): `< MaxActions` = acción primitiva; `>= MaxActions` =
compuesta (`compound(i)`). Consumidor real: `sim/domain.hpp::build_shelter_htn` («conseguir
refugio»), cuyo plan coincide con el GOAP del mismo dominio. Ver HOST-318.

## 4. Decisión por tick (`eng/ai/decision/`)
La decisión se apoya en dos motores genéricos de `eng::util` (no se duplican):
`StateMachine` (transiciones) y `Event` (difusión). Encima:

| Cabecera | Qué aporta |
|---|---|
| `agent_fsm.hpp` | `AgentFsm<State,Event,MaxStates>`: FSM con **efectos de entrada/salida** de estado, conteniendo `util::StateMachine`. |
| `utility.hpp` | `Utility` (media ponderada de consideraciones normalizadas en `[0,1000]`) y `UtilitySelector<MaxOptions>` (mejor opción, empate → índice menor). Sin `float` ni libcalls (`muls.w`/`divs.w`). |
| `behavior_tree.hpp` | `BehaviorTree<MaxNodes>` sin heap: secuencia y selector sobre hojas `FunctionRef<BtStatus()>`; tick síncrono y acotado. |
| `blackboard.hpp` | `Blackboard<Key,Value,MaxKeys>`: memoria compartida por claves densas, `find` `O(1)`. No emite; para difundir se usa `util::Event`. |

Coste medido (sondas m68k): `Blackboard::find` 3 instrucciones; `Utility` 40 instrucciones con
2 `muls.w`; `BehaviorTree::tick` (árbol de 3 nodos) 271 instrucciones (recursivo, sin
libcalls). Verificación: HOST-110 (FSM), HOST-111 (blackboard), HOST-112 (utility), HOST-113
(árbol).

## 5. Navegación (`eng/ai/navigation/`)

`flow_field.hpp`: `compute_flow_field<W,H>` corre un **Dijkstra multi-fuente** desde los
objetivos sobre una rejilla con coste de terreno y rellena `integration` (coste al objetivo
más cercano) y `direction` (`FlowDir`). Muchos agentes comparten el campo: cada uno avanza
con `flow_next<W>` leyendo una celda, sin recalcular camino. `terrain_cost(idx)` es el coste
de entrar (≥1; `0xffff` = bloqueado). Reutiliza la malla de 4 vecinos de
`eng::util::pathfinding`.

Coste medido: `compute_flow_field<8,8>` (sonda `c_flow_field_ops`) 40 instrucciones, sin
libcalls. El `PriorityQueue` interno es `W*H` inline: se calcula en `init`/fondo.
Verificación: HOST-114.

`waypoints.hpp`: `WaypointGraph<S,MaxNodes,MaxEdges>` (nodos con posición `NavPoint<S>` y aristas
bidireccionales con coste) y A* sobre el grafo con heurística Manhattan y `scratch` del
llamador. **Genérico sobre el escalar** `S`. Es el complemento del campo de flujo: aquí el destino
cambia por agente y el camino se calcula a petición. Verificación: HOST-116.

`navmesh_lite.hpp`: versión mínima de Recast/Detour. El mundo transitable se divide en
**polígonos convexos** (`add_polygon`) unidos por **portales** (`add_portal`, la arista
compartida); A* recorre la adyacencia. `find_path` devuelve los puntos medios de los
portales y `find_smooth_path` aplica **string-pulling** con el algoritmo del embudo (*simple
stupid funnel*) para quedarse solo con las esquinas visibles. Es **genérico sobre el escalar**
(`NavPoint<S>`), con el producto cruz como **política** (`Cross`; `NavCrossWide` para `s16`: diferencias en `s32`, producto 16×16→32 con `mulu.w` y saturación con signo si la cruz excede `s32`; HOST-545). `locate_from(p, hint)` es la **caché de `locate`** por agente (prueba el polígono anterior
y sus vecinos); `add_portal` admite **coste** y **terreno**, y `MovementProfile` filtra los portales
que el agente puede cruzar. Usa el primer vértice como ancla (evita dividir). Verificación:
HOST-118.

## 6. Movimiento: steering (`eng/ai/steering/steering.hpp`)

Velocidades de movimiento continuo genéricas sobre el escalar: `seek`/`flee`/`arrive`, los
tres términos del flocking (`separation`/`cohesion`/`alignment`, combinados en `flock` con
`FlockWeights`) y las técnicas G4.4 `pursue`/`evade` (posición prevista del objetivo en
movimiento), `wander` (objetivo que orbita por delante) y `avoid_circles` (evasión de
obstáculos con empuje lateral). Se apoyan en `eng::math` (`Vec<2,S>`, `length`, `normalize`,
`vscale`). Con `q12` usan `div_norm`/tablas nativas; `normalize` de un vector nulo devuelve
cero.

Coste medido: `seek`+`arrive` con q12 (sonda `c_steering_ops`) 411 instrucciones y 27
`muls.w`, sin libcalls. Límite q12: `length_sq` desborda si las componentes pasan de ~2.
Verificación: HOST-115.

`crowd.hpp`: orquestador de **movimiento local** para muchos agentes. Actualiza un pool
(`Span<CrowdAgent<S>>`, sin heap) con **separación**, **evasión de obstáculos** y un vector
**deseado** (del path/flow/seek), e integra posición y velocidad. Es **genérico sobre el escalar**
`S` (como `steering.hpp`): vale para `float`/`double`, fixed-point y enteros (`s16`/`s32`), con
`eng::math` (`Vec<2,S>`, `scalar_traits`, `scalar_sqrt`, `div_norm`/`mul_norm`). La **fase amplia
de vecinos es una política de plantilla** (`Crowd<S, Broadphase>`): `SpatialHashBroadphase`
(rejilla uniforme `s16`, la que evita el `O(N²)`) o `BruteForceBroadphase` (cualquier escalar).
`neighbor_checks()` informa del trabajo real. La aritmética evita truncar a cero con enteros
(escala componente a componente y suaviza dividiendo el numerador). Verificación: HOST-249 (con
`s32` y `float`).

## 7. Percepción (`eng/ai/perception/`)

- `influence_map.hpp`: `InfluenceMap<W,H>`, rejilla de influencia (`s32` por celda) con
  `deposit`/`decay`/`at`/`strongest`. Para amenaza/cobertura/interés: el agente huye de lo
  «caliente» o se concentra donde conviene.
- `agent_memory.hpp`: `AgentMemory`, la última posición vista del objetivo y su antigüedad
  (`see`/`tick`/`fresh`/`stale`/`forget`), para decidir con información caducada pero útil.

Coste medido: `deposit`+`decay`+`strongest` (sonda `c_influence_map_ops`) 62 instrucciones;
`AgentMemory` (sonda `c_agent_memory_ops`) 11 instrucciones; sin libcalls. Verificación:
HOST-117.

## 8. Inventario

| Cabecera | Tipos / funciones | Estado |
|---|---|---|
| `planning/goap.hpp` | **Cabecera única**: `Goap<MaxFacts, MaxVars>` (dominio: `State`/`state`/`Action`/`Builder`/`Goal`/`Planner`), `plan`/`plan_relaxed`, cachés (`plan_cached`/`plan_reusing`/`invalidate_selective`), anytime (`set_budget`/`partial`), filtro Bloom opt-in para descartar consultas exactas negativas, `Fact`, `applicable`, `apply`, `satisfies`, `goal_distance` | Implementado, HOST-107/185/186/320/321/415 |
| `planning/numeric_goap.hpp` | Alias de la cabecera única: `NumericGoap<MaxVars> = Goap<32, MaxVars>` (y las constantes `numeric_goap_*`) | Implementado, HOST-185/186/316 |
| `planning/htn.hpp` | `Htn<...>`: planificación **jerárquica** (descomposición por métodos, backtracking acotado); reutiliza `Goap`'s `State`/`Action` | Implementado, HOST-318 |
| `decision/agent_fsm.hpp` | `AgentFsm<State,Event,MaxStates>`: FSM de agente con efectos de entrada/salida sobre `eng::util::StateMachine` | Implementado, HOST-110 |
| `decision/utility.hpp` | `Utility`/`UtilitySelector<MaxOptions>`: utilidad ponderada; entero y determinista | Implementado, HOST-112 |
| `decision/behavior_tree.hpp` | `BehaviorTree<MaxNodes>`, `BtStatus`, `BtTask`: secuencia/selector sin heap | Implementado, HOST-113 |
| `decision/blackboard.hpp` | `Blackboard<Key,Value,MaxKeys>`: memoria compartida `O(1)` | Implementado, HOST-111 |
| `navigation/flow_field.hpp` | `compute_flow_field<W,H,Index,Cost>`, `flow_next<W,Index>`, `FlowDir`: campo de flujo multi-fuente | Implementado, HOST-114 |
| `navigation/waypoints.hpp` | `WaypointGraph<S,MaxNodes,MaxEdges>`, `find_path` (A* Manhattan) | Implementado, HOST-116 |
| `navigation/navmesh_lite.hpp` | `NavMesh<S,...>` (cruz como política), `locate`/`locate_from`, `find_path`/`find_smooth_path`, coste+terreno por portal, `MovementProfile` | Implementado, HOST-118 |
| `steering/steering.hpp` | `seek`/`flee`/`arrive`, `separation`/`cohesion`/`alignment`/`flock`, `pursue`/`evade`/`wander`/`avoid_circles` | Implementado, HOST-115 |
| `steering/crowd.hpp` | `Crowd<S, Broadphase>`: crowd genérico sobre el escalar (separación + evasión + integración), con fase amplia de vecinos como política (`SpatialHash`/fuerza bruta) | Implementado, HOST-249 |
| `perception/influence_map.hpp` | `InfluenceMap<W,H>`: deposit/decay/strongest | Implementado, HOST-117 |
| `perception/agent_memory.hpp` | `AgentMemory`: see/tick/fresh/stale/forget | Implementado, HOST-117 |
| `design/…` | director de dificultad, recompensas | Planificado (ROADMAP_GAME_AI) |

> Estado de verificación: los módulos de `eng::ai` están **verificados por test host**
> (GOAP: HOST-107; decisión: HOST-110…113). Al no tener todavía consumidor en una demo,
> están **NO VERIFICADOS por demo** (ver [docs/testing/README.md](../../testing/README.md));
> pueden cambiar sin aviso. La primera demo/juego con un personaje con objetivos los
> verificará en el 68000.

## 9. Cómo añadir una técnica

1. Comprobar que no existe ya en `eng/core/`, `eng/core/util/` ni `eng/ai/` (§1.6 de
   `AGENTS.md`); decidir si se reutiliza una primitiva existente.
2. Cabecera en `engine/include/eng/ai/<familia>/`, en `namespace eng::ai`, con comentario
   didáctico: intención, coste, límites por plataforma y ejemplo de uso.
3. Test host en `tests/host/` con su `README.md` y entrada en el catálogo
   ([tests/host/README.md](../../../tests/host/README.md)).
4. Si la pieza entra en un bucle por frame, añadir una sonda a
   `tools/analyze/codegen-report.mjs` (sin libcalls de libgcc ni instrucciones 68020).
   Las de planificación no lo necesitan: se ejecutan en `init`/fondo y el coste se acota
   con presupuesto.
5. Actualizar este documento (inventario y estado) y el roadmap, en la misma pasada.
6. Verificación por demo cuando exista consumidor; entonces deja de ser «NO VERIFICADA».

> **Convención de tests.** El número de `tests/host/NNN_<nombre>/` es **único y no
> reutilizable**: un test nuevo toma el siguiente libre (y, ante una colisión, se renumera
> el más nuevo). `tools/check/test-numbering.mjs` (que corre dentro de
> `tools/run-host-tests.sh`) falla si hay prefijos duplicados o si el catálogo
> `tests/host/README.md` no cuadra 1:1 con los directorios. Antes de añadir una pieza de
> `eng::ai`, comprobar que no duplica una primitiva de `eng::util`
> (`docs/engine/architecture/TEMPLATE_LIBRARY.md`): la FSM, los eventos, el grafo, el DSU,
> `SparseSet`, etc. se **reutilizan**, no se reimplementan en `eng::ai`.

Plan de crecimiento y catálogo completo de técnicas:
[ROADMAP_GAME_AI.md](../../guides/roadmap/ROADMAP_GAME_AI.md).
