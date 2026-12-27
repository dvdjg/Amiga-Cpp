# Estilo C++ del engine

El objetivo no es escribir C con clases. El engine debe usar C++ como herramienta de
abstraccion, pero sin perder control sobre memoria, coste y layout.

## Reglas base

- Dialecto: `gnu++23` en el runtime Amiga (m68k GCC); el subconjunto header-only debe compilar además en C++23 estricto (`-std=c++23 -pedantic-errors` en GCC/Clang y `/std:c++23` o `/std:c++latest` en MSVC; ver `HEADER_ONLY_SUBSET.md`).
- Sin exceptions.
- Sin RTTI.
- Sin asignacion dinamica durante gameplay.
- Sin dependencias de STL pesada en runtime Amiga.
- Interfaces calientes mediante templates/concepts o funciones simples, no virtuales.
- Polimorfismo runtime solo donde el coste este fuera de bucles criticos.
- **Coste ~cero en el bucle de animación** (regla del API): la fachada **no debe añadir ciclos** sobre el
  algoritmo del juego en el `update`/`render` por frame. El **setup** (init, carga, composición) **sí** puede
  ser costoso o lento; lo que no se admite es **sobrecarga por frame**: `virtual`/dispatch runtime, copias,
  reservas, `switch` de modo o consultas que podrían resolverse antes. El dato conocido en compilación se
  resuelve con **C++23** (`consteval`/`constexpr`, plantillas, `if constexpr`, `concept`, parámetros
  `constexpr`); el dato de runtime se pasa como **parámetro**, no se relee en el bucle. Cuando una
  **composición de operaciones** deba fusionarse en una sola pasada (sin temporales ni reescrituras),
  usar las **expression templates** de `eng/core/math/expr.hpp` (`eval<S>(expr)`). Criterio de diseño:
  si una abstracción del API cuesta ciclos por frame, o se elimina en compilación o no entra en la capa A.
- Recursos con ownership explicito: arena, pool o handle.
- Datos para DMA siempre marcados por memoria objetivo: Chip, Slow, Fast o Any.
- Cada unidad de codigo fuente debe estar comentada como un tutorial pequeno.
- Las cabeceras compartidas deben explicar intencion, coste, restricciones y uso
  esperado, pensando en generar documentacion mas adelante.
- Los comentarios deben aclarar decisiones close-to-the-metal: registros, DMA,
  memoria, blitter, copper, VBlank/HBlank o uso del ROM kernel.

### Portabilidad C++23 y cabeceras públicas

- **Estándar C++23 primero.** Toda cabecera pública (`engine/include/eng/**`) debe compilar con `-std=c++23 -pedantic-errors` (GCC/Clang) y `/std:c++23 /permissive- /Zc:__cplusplus` (MSVC 14.52+; `/std:c++latest` en 14.51). No se degrada a C++20: `if consteval`/`consteval` son requisito del engine.
- **Sin extensiones sin encapsular.** En cabeceras no se usan sueltos `__attribute__`, `__builtin_*`, `asm`, `typeof`, VLAs, statement expressions ni `__has_*` directos. Las diferencias por compilador viven en `eng/core/types/types.hpp` (macros `ENG_*`) o `eng/core/util/type_traits.hpp`, con alternativa estándar o específica de MSVC y comentario del motivo.
- **Ramas Amiga/m68k guardadas.** `asm`, `__mc68000__`, `__m68k__` y `eng/cpu/m68k` quedan bajo su guarda de arquitectura y nunca se compilan en host; el host usa la ruta portable equivalente.
- **Cabeceras autocontenidas.** Cada cabecera pública compila por separado (incluye lo que usa y no depende del orden de includes de otra).
- **Subconjunto header-only sin plataforma.** Las cabeceras de `header_only.json` no incluyen `eng/platform`, `eng/os`, `eng/api`, `support/` ni `engine/src/platform`; el consumidor CMake las enlaza como `AmigaCpp::headers`.
- **Gate al tocar cabeceras.** Ejecutar `node tools/check/header-only.mjs`, `bash tools/check/cpp23-portability.sh` y `bash tools/run-host-tests.sh --strict --category <cat>` (MSVC: `bash tools/run-host-tests-msvc.sh`). CI: `.github/workflows/header-only.yml`; detalle en `HEADER_ONLY_SUBSET.md`.

### Documentación de código (obligatoria)

- **Toda función** lleva al menos un comentario descriptivo: **qué hace**, **quién la usa** y en
  **qué contexto**, y **qué otras funciones/clases usa** desde ahí (si es relevante). Se
  documentan **parámetros de entrada y de salida** (incluido el valor de retorno y su rango).
- **Estructuras y clases auxiliares, constantes, variables globales, macros y `enum`** también
  llevan su comentario (cometido y, si aplica, unidades/rango/layout/ABI).
- **Miembros de clase: uno a uno, todos documentados.** Cada **método** (público o privado) y cada
  **dato miembro** (público, protegido o privado) lleva **su propia descripción** de al menos una
  línea, aunque el nombre parezca obvio; igual para **constantes** (`constexpr`/`static constexpr`),
  **variables estáticas** (de clase o de función) y **campos de `struct`**. No se admite un miembro
  sin comentario (p. ej. `m_buffer_count`, handles, contadores, punteros de estado): describe qué
  guarda, su rango/unidades y, si aplica, su relación con el layout/hardware. Un grupo de miembros
  homogéneo puede documentarse con un comentario de bloque **siempre que** cada campo quede
  explicitado (no vale un comentario que solo cubra el primero).
- **Bug arreglado u optimización**: se documenta **en el código** (y en el commit) *por qué* se
  hizo así, para que una refactorización futura **no lo deshaga** (p. ej. "no copiar 512 B por
  frame: `retarget`"; "no zero-init de la timeline: bitset de tocadas").
- **Preservar los comentarios antiguos**: adaptarlos o corregirlos, no reescribirlos; **sólo se
  borran** si ya no aplican o son falsos.
- **Los comentarios de línea no se parten artificialmente**: un comentario ocupa **una sola línea
  lógica**, por larga que sea; no se corta en varios `//` para «respetar» una anchura de columna
  (mismo criterio que §1.2 de `AGENTS.md` para los párrafos de documentación: una idea, una línea).
  Un comentario largo no es un problema: es señal de que explica un porqué que merece estar ahí.
- **Explicitud antes que brevedad**: en el código conviven dos tipos de comentario — el *doc* del
  miembro (qué es, unidades, rango, quién lo usa) y el *porqué* de una decisión no obvia. Ante la
  duda, documentar de más: es preferible un comentario largo a un lector que tenga que deducir por
  qué un puntero es crudo, por qué se reordena una espera o de dónde sale una constante.
- **Clase fundamental de la arquitectura** (mucha del engine): acompañarla de un **diagrama
  ASCII** de arquitectura que deje claro su **cometido** y su **relación** con las demás piezas
  (formato: cajas `┌─┐` para layout/relaciones; ver §2 de `AGENTS.md`).

- **Parámetros de plantilla: uno a uno y con contrato.** Todo `template <...>` de una cabecera del engine documenta **cada** parámetro de plantilla (tipo, capacidad, política, escalar, etc.) en el bloque de comentario que precede a la declaración, con su nombre entre backticks. La línea de cada parámetro explica **qué controla**, **rango/restricciones** (y el `static_assert` que las cierra), **valor por defecto y por qué**, y **efecto en huella/comportamiento** (arrays fijos, coste, límites de hardware o de API). No basta con describir el conjunto («capacidades»): un lector debe poder elegir los valores sin leer la implementación. Formato recomendado: `\tparam MaxX ...` o una lista `- \`MaxX\`: ...` inmediatamente antes del `template`; el nombre debe aparecer literalmente.
- **Contrato de cada función/método:** además de qué hace y quién la usa, documenta **cada parámetro** (nombre, unidades, rango válido, nulabilidad/lifetime/ownership, in/out/inout), **valor de retorno** (rango y significado de cada valor, incluido el de fallo) y **pre/postcondiciones**, **efectos laterales** y **modo de rechazo** (excepción no existe: `false`, id inválido, `ok == false`, truncado con aviso). Si un parámetro tiene un valor mágico (`0xff`, `0xffff`, `0` como «sin límite»), se documenta aquí. Los parámetros de plantilla y los de función siguen la misma exigencia.
- **No repetir reglas transversales en la documentación de cada tipo.** La doc de una clase/header describe **su contrato específico** (qué representa, unidades, rangos, lifetime, coste, pre/postcondiciones y fallos). Las reglas globales del proyecto —«sin punteros crudos», «sin heap/STL», «sin excepciones/RTTI», «sin tipos de backend»— viven en este documento y en `AGENTS.md`; no se copian en cada clase porque no cambian cómo se usa esa clase. Solo se menciona una restricción transversal si **afecta al contrato de uso** de ese tipo (p. ej. «la DATA debe ser Chip», «no asigna memoria en el frame», «el buffer debe sobrevivir al objeto»). El lector de la clase debe encontrar información de la clase, no un recordatorio de estilo.
- **Miembros y campos con unidades:** cada dato miembro/campo de `struct` documenta qué guarda, unidades, rango y relación con el layout/hardware; los arrays fijos indican su capacidad y qué ocurre al llenarse. Los contadores y handles indican si son generacionales y qué invalidación sufren.
- **Aplicación retroactiva al tocar:** la regla se aplica a toda cabecera nueva y a cualquier cabecera existente que se modifique (añadir/cambiar un template, parámetro, campo o función). No se acepta un cambio que deje el contrato nuevo sin documentar; la deuda histórica se corrige en la misma pasada cuando se toca esa pieza. El gate `tools/check/doc-coverage.mjs` comprueba la presencia de comentario; la exhaustividad de parámetros/plantilla es revisión obligatoria (no hay atajo mecánico que sustituya el contrato).

- **Unidades y espacios de coordenadas:** todo parámetro numérico documenta su unidad y, si aplica, el espacio de coordenadas (pantalla, mundo, superficie, índice). El nombre no sustituye el contrato; la aritmética directa con variables nombradas por unidad es preferible a crear tipos envoltorio para números ordinarios.
- **El nombre es una pista, nunca el contrato.** No deduzcas unidades, espacio de coordenadas, nulabilidad, ownership ni efecto lateral de un nombre (`x`, `row`, `base`, `data`, `count`, `stats`, `saver`): el contrato está en el comentario, en el `\param` y en el **tipo**. Si el nombre sugiere algo distinto de la documentación, se renombra; si la documentación no lo dice, se escribe antes de usar el valor. Todo **parámetro** y toda **variable local con rol, unidad o efecto lateral** se documenta en su declaración (o en la cabecera de la función); los parámetros de una función pública, **sin excepción**.
- **Corrección sobre la marcha:** si al tocar un fichero aparece una violación de estas reglas, se corrige en la misma pasada.

## Arquitectura

La logica de juego debe depender de abstracciones del engine, no del Amiga. El Amiga
es un backend. La misma logica deberia poder compilar algun dia contra otro backend
como Mega Drive, Neo Geo o PC de herramientas.

Separaciones importantes:

- `Game`: reglas, entidades, scripts, intencion de render.
- `Engine`: scheduling, memoria, recursos, escena.
- `GraphicsDriver`: traduce intenciones a una estrategia grafica concreta.
- `PlatformBackend`: hardware, input, audio, reloj, display y debug.
- `UAF-R`: datos cocinados de runtime.

## Frontera de API publica

- La aplicacion (juego/demo) **no conoce hardware**: no incluye `<hardware/*.h>`, no nombra
  registros, planos, bitplanes, punteros, Copper ni modos de display, y **no elige** la composicion
  (single/DPF/HAM/chunky): la deduce el planner interno.
- El codigo de aplicacion usa solo `engine/include/eng/api/` (mas tipos de valor de `eng/core/`).
- El acceso a la vista de hardware (`hardware_view()` y similares) es **interno** (composicion) o
  de **debug**; nunca de la logica de juego.
- Si una funcion nueva obliga a la app a conocer el hardware, falta una abstraccion.
- Detalle y ejemplos: `PUBLIC_API.md`. **Ergonomía del usuario** (arranque de plataforma fuera del juego, cero números mágicos, vocabulario de intención, reutilización y HUD por defecto): `API_ERGONOMICS.md`.

## Criterio de diseno

Una abstraccion es buena si:

- elimina decisiones repetidas del juego;
- mantiene visible el coste hardware;
- puede verificarse con tests o profiler;
- no oculta asignaciones ni copias caras;
- permite cambiar de driver grafico sin reescribir la logica de juego.

Antes de implementar, **compara al menos dos opciones** y elige la mas simple, clara y legible que cumpla el contrato. Evita los literales opacos: usa `enum class`, un tipo, una constante con nombre o un parametro de plantilla, y documenta unidades/rango/significado. Ejemplo: `mark_failed(g_eng_run_status, Fail::SceneBegin)`, no `mark_failed(..., 0x00020102u)`; gate `magic-fail` (baseline por fichero). Si un lienzo necesita estado inicial, el engine lo deja limpio en `begin`/`HudStrip::bind`; el llamador no hace plomeria de Chip RAM. Si detectas un problema claro de arquitectura, usabilidad o funcionalidad, corrigelo directamente y explica el cambio; si hay una disyuntiva de diseno o coste relevante, planteala antes de seguir.

**Contratos de API pública:** cada campo/enum publico debe tener un consumidor o un test que lo ejercite; no se aceptan placeholders ni opciones "por si acaso". Los ejemplos y tests usan constantes con nombre y **designated initializers** para agregados con mas de dos campos; nunca posicionales con `60000u`/`0xffffu`. Un ejemplo del header debe ser copiable sin numeros opacos.

## `inline` no es una sugerencia de inline

En una libreria **header-only** como esta, `inline` en una funcion de cabecera es un
especificador de **enlace** (permite la definicion en varias unidades de traduccion sin
colision de simbolo, requisito ODR), **no** una orden ni una sugerencia de inline. Los
`template` y las funciones `constexpr` (con cuerpo en la cabecera) ya son implicitamente
`inline`; marcarlos `inline` es redundante pero es la convencion del repo (explicita).

Que una funcion sea `inline` **no obliga** al compilador a inlinearla: la decision es suya,
por coste/tamaño. Una funcion grande marcada `inline` (p. ej. `mesh_render_poly_filled`)
simplemente se emite una vez por programa y se llama como cualquier otra; no hay que
"quitarle el inline" para evitar inlinarla (quitarlo, de hecho, romperia el enlace si la
cabecera se incluye en mas de una unidad).

El control real de inlining son los atributos, y se usan con criterio:

- `[[gnu::always_inline]]`: **forzar** el inline. Reservado a helpers **diminutos y
  calientes** donde el `jsr` pesa mas que el cuerpo (`lerp`, `move_towards`, `bezier*`,
  `Scheduler::move`, los accesos de nodo de `expr.hpp` que deben fundirse en el bucle). Si
  se pone en una funcion grande, se hincha el binario y crece el tiempo de compilacion.
- `[[gnu::noinline]]`: **prohibir** el inline (p. ej. para aislar un punto de medida).

Regla: no marcar `always_inline` por costumbre; justificarlo con el perfil o el `.s`.

## Seguridad de tipos sobre punteros crudos

El runtime Amiga es freestanding (`-nostdlib`, sin STL hosted), asi que el engine
aporta sus propias piezas de seguridad de C++23 sin depender de `std::span`:

- `eng::Span<T>` (`engine/include/eng/core/types/span.hpp`): vista contigua con tamaño.
  Prohibe el fallo clasico de pasar puntero y contador por separado
  (`clear_bytes(u8*, u32)`): el tamaño viaja con la vista, `operator[]` es de coste
  cero como en `std::span`, y `at()` verifica el rango disparando `illegal`
  (0x4afc) en m68k ante una violacion.
- Regla: los buffers de arenas, bitplanes, caches de tiles y listas de comandos se
  manipulan mediante `Span`; solo las capas de hardware (Blitter, Copper, DMA)
  pueden recibir el puntero crudo, y solo el tiempo justo para programar registros.
- Evitar "puntero + count" en firmas de API; si una funcion necesita memoria
  propia, pedir `Span` por valor y devolver `Span` (mutable solo si escribe).
- **`Span` con o sin count explicito**: un array de tamano conocido se pasa **sin contar**
  (`Span{arr}` o `arr` a secas; el ctor `Span(T (&)[N])` deduce el tamano), y asi el
  artefacto de C++ no se ve en la llamada. El count **explicito** (`Span{ptr, n}`) se reserva
  para cuando `n` es una **capacidad** distinta del tamano del array (pasos de un plan,
  hits de una consulta, muestras de un buffer mayor): deducir el array cambiaria el contrato.
  Regla: `arr` = vista completa; `{ptr, n}` = tope semantico del contrato.
- **Nada de punteros crudos ni `char*` en la frontera**: el texto de solo lectura se pasa
  como `StringView`; las tablas de tamano fijo, como `eng::util::Array`; los datos
  empaquetados se leen/escriben con `ByteReader`/`ByteWriter` (`core/util/binary.hpp`),
  nunca con `reinterpret_cast` (falla por alineacion en 68000) ni con aritmetica de
  punteros. El sufijo `*` solo vive dentro del almacenamiento de estas vistas.
- **Polimorfismo estatico**: cuando un backend o politica varia (fuente de bloques, reloj,
  escalar, juego), se usa un tipo/`concept` en plantilla, no un puntero a funcion ni `void*`.
- **Puntero crudo a OBJETO: prohibido; solo memoria cruda.** Un `Tipo*` que apunta a un **objeto**
  (da igual el sitio: **miembro, parámetro, retorno o local**) es un error de estilo. La alternativa
  **de coste cero** (mismo tamaño y codegen, sin STL/heap/excepciones) es del propio engine:
  - observador no propietario y anulable → **`eng::Ref<T>`** (`core/types/ptr.hpp`);
  - observador que no puede ser nulo → **`eng::NonNull<T>`**;
    `Ref` se construye **implícitamente** desde `T&`, `T*` o `nullptr`, de modo que la llamada
    no expone el tipo: `f(t, table, range)` o `f(t, nullptr)`, nunca `f(t, eng::Ref<const Tabla>(table))`.
    Los artefactos de C++ quedan ocultos; el llamador pasa el objeto (o su puntero) y ya está.
  - opcional en sitio (sin `std::optional`) → **`eng::util::Optional<T>`**;
  - buffer/vista contigua → **`eng::Span<T>`** (ver arriba), no "puntero + count";
  - **callback** → **política de plantilla** (`template <class Source>` o `template <auto Fn>`), con
    la llamada directa y verificada por el compilador; **no** `void*`+puntero a función ni
    `std::function`/`std::move_only_function` (pueden reservar).
  El `T*` crudo queda **solo** para buffers escalares (`u8*`/`u16*`/`s16*`…) y la **frontera de
  hardware** (Copper/Blitter/DMA), y **citando el motivo**. Regla: si existe una alternativa C++23
  del engine que sea de coste cero, **usarla**; el `*` crudo hay que justificarlo.
  - **Cero aritmética de punteros en la lógica (obligatorio).** Un cursor `u8* p` recorrido con `p++`, `p + n`, `p[i]` o `&p[off]` es un defecto de estilo **aunque el puntero sea crudo legítimo**: el tamaño/offset se pierde y el índice no se valida. Se calcula el **offset como entero** (`u32`/`s32`, en bytes o palabras) y se construye la dirección con `Address<Bank>::operator+`, `BlitPtr::operator+`, `Span::subspan`, `MemView::subview` o `TaggedSpan`. El único `T*` permitido es un **local transitorio de frontera** (`Address::ptr()`/`ChipView::raw()` para programar un registro) que **no se avanza** y se usa en la misma sentencia. Los errores de dirección se previenen con `box_within`/validadores de setup, no con aritmética manual.
  - **Parámetros opcionales de objeto/cache: `Ref` o referencia, nunca `T*`.** Un `TilePatchStats*`, un `MapCellSaveCache*` o un `TileAnimator*` en una firma es el patrón que esta regla prohíbe: usa `eng::Ref<T>` (anulable) o una **referencia** (no nula) y un `concept` para las dependencias (`CellSaveUnder`). El cache/telemetría lo posee la escena/demo; el motor sólo lo observa.
  - **Gate**: `tools/check/raw-pointer-members.mjs` vigila **todo** `engine/include/eng/` (no solo
    la frontera): falla ante cualquier `Tipo*` nuevo no escalar en **miembro, parámetro, retorno o
    local**. La deuda histórica vive en `raw-pointer-members-baseline.txt` (triaje) y **se migra
    borrando entradas**; al tocar un fichero, migrar los `T*` de ese fichero a `Ref`/`Span`.
  - **`T*` legitimo (no migrar a `Ref`/`Span`)**: hay punteros cuyo `*` **es** el mecanismo del
    dominio, no un observador externo. El gate los señala igual, así que se distinguen a mano:
    - **Enlace estructural intrusivo**: `parent`/`first_child`/`next` de una estructura enlazada
      (arbol de `ui::Widget`). No es un observador anulable de un objeto ajeno: es la *forma* del
      nodo, y a menudo se compara por identidad. Forzar `Ref` solo añadiria `.get()` sin seguridad.
    - **Propiedad sobre memoria cruda propia**: punteros que el objeto **asigna y libera** con un
      alocador, o que navegan un **formato binario** por offsets (`dynamic_hash_map`: `m_used`;
      `platform/amiga`: `object3d`/`lib3d` sobre el `object3d.dat`). `Ref` no aplica (no es
      observador) y `Span` tampoco (hay `nullptr`, se libera, o se indexa a mano).
    - **Buffer de salida con capacidad**: arrays prestados por el llamador para que la funcion
      escriba N elementos (`ActorId* order`, `SpriteIntent* intents`); cuando el contrato lo permite
      ya es `Span`, y los restantes viajan con una capacidad explicita y a veces `nullptr` opcional.
    El criterio no es «todo `T*` es malo», sino «si existe una alternativa de coste cero que
    **exprese mejor la intencion**, usarla»; si no, el `*` documentado es lo correcto.
- **Enteros de maquina**: para acumuladores e indices cuyo rango cabe en palabra, usar el
  entero elegido en compilacion (`eng::intw`; p. ej. `eng::board::board_int`), no `s32`
  por defecto. Reservar `s32`/`u64` para cuando el rango lo exige (puntuaciones de
  ordenacion, nodos) y el coste es irrelevante.
- **Buffers con dominio, escalares sin envolver**: los buffers/punteros internos usan tipos de
  dominio (`Bytes<Tag>`/`Words<Tag>`, `eng/core/types/typed.hpp`; p. ej. `PlaneBytes`, `Pattern`,
  `AudioSample`). **No** se envuelven escalares (ancho/alto/stride/planes): van como `u8`/`u16`/`u32`.
  Un error de dominio (p. ej. audio como origen gráfico, base ≠ front) debe **no compilar**.
  Inventario y reglas: `INTERNAL_TYPE_SYSTEM.md`.
- **Los productores devuelven tipos de dominio**: quien entrega un buffer (p. ej. `bitplanes()`,
  `MemoryBlock::buffer<Tag>()`) lo devuelve ya tipado, de modo que el consumidor conecta **sin
  casts**; forzar un cast explícito anula la detección del compilador y hay que evitarlo.
- **El campo nace etiquetado**: al reservar memoria, guardar directamente `eng::Block<Tag>`
  (dominio + `MemoryKind`) con `allocate_block<Tag>()`, en vez de un `MemoryBlock` crudo que luego
  se convierte a vista. Así el tipo se conoce desde el origen y un uso indebido no compila.

  ```cpp
  // Sí: reserva tipada, el dominio y el medio viajan con el objeto.
  eng::Block<eng::CopperTag> m_copper = memory.chip.allocate_block<eng::CopperTag>(2048u, 16);
  copper::Scheduler sched { m_copper };            // valida Chip RAM en el builder

  // No: reserva cruda + conversión posterior (pierde la comprobación).
  eng::MemoryBlock m_copper = memory.chip.allocate(2048u, 16);
  eng::CopperWords words = m_copper.view<eng::CopperTag>();
  ```

  Excepciones (documentadas en el sitio): buffers que consume asm/backend crudo, el núcleo de
  memoria (`Bitmap`), descriptores que alternan memoria propia y aliaseada y scratch genérico.
  Detalle e inventario: `INTERNAL_TYPE_SYSTEM.md` §1.
- **Descriptor propio o aliaseado**: cuando un dato puede ser memoria reservada (Chip) **o** una
  región incrustada de solo lectura (un `incbin`), usa un descriptor con la **vista de dominio +
  `MemoryKind`** en vez de un `MemoryBlock` crudo. Ejemplo canónico:
  `struct XlimitedTileBank { TileBankBytes view; MemoryKind kind; }` con `valid()`/`words()`
  (`engine/include/eng/field/xlimited_scene.hpp`); así el banco aliaseado no exige `const_cast` y
  el propietario recibe el dominio correcto.
- **El tipo dueño expone la conversión al dominio**: si un tipo posee el array/puntero (p. ej.
  `Palette32` con `color[32]`), ofrece la vista (`operator PaletteWords`, `words()`) para que el
  llamador pase el objeto; no se escribe `PaletteWords{ arr }` a mano.
- **Frontera `unsafe`**: `from_raw()`/`raw()` son explícitos y solo los usa la capa de
  backend/`BlitJob`; el resto del engine consume tipos de dominio.
- **`bool` para booleanos, bytes para layout**: usa `bool` en flags de estado semánticos
  (`valid`, `visible`, `enabled`); reserva `u8`/`s8` para **bytes empaquetados, IDs/índices
  pequeños, máscaras de bits y structs de ABI/DMA/`incbin`** (el `objdat` de lib3d, campos
  de registro). Nunca uses `bool` en un struct que cruza a hardware o a una herramienta
  externa. Detalle y plan: `docs/guides/roadmap/REFACTOR_SCALAR_GENERICO.md`.
- Referencia de rendimiento para 68000: `docs/guides/optimization/OPTIMIZACION_GPP_68000.md`
  (documento vivo: [✓] verificado / [✗] corregido / [P] pendiente contra el toolchain,
  con bitácora de descubrimientos en su §8 y sonda reproducible en
  `docs/guides/optimization/_probe_gpp68000.cpp`).
- **GCC 15.2 no mejora por sí solo el codegen m68k**: la release 15.2 es de correcciones y el backend `gcc/config/m68k` no cambia frente a 15.1; las sondas de bucles/autoincremento y `codegen-report` dan el mismo asm (ver `docs/guides/optimization/OPTIMIZACION_GPP_68000.md` §0.1). No asumir que actualizar el toolchain vaya a generar `dbra`/`(%aN)+` en bucles que hoy no lo hacen: escribir el patrón countdown, usar punteros en registros de dirección y verificar el `.s` (o bajar a asm), y mantener las reglas de `u16`/`Fixed<s16>` y los workarounds de `docs/reference/toolchain/m68k-gcc.md`.

## Texto formateado (HUD/diagnóstico)

- El texto dinámico se compone con `eng::util::TextLine<N>` y su `operator<<` de dominio (texto, enteros y los manipuladores `hex(v, dígitos)`, `dec(v, ancho)` y `fixed(valor, decimales)`); por dentro usa `StaticString`/`to_chars`/`to_chars_hex`. **Nunca** `char buf[N]` + `char* p` + un `append` local, ni una cadena de `(void)append(...)`/`(void)to_chars(...)`: eso es el nivel bajo, no la fachada. La capacidad es parte del tipo; si no cabe, `truncated()` queda a `true` y no se toca más memoria.
- No dupliques conversiones (`append_u32`, `append_hex`, `digits[]`): viven en `eng/core/util/text.hpp`/`text_line.hpp` y se prueban en HOST-096. Si falta una conversión, se añade allí, no en la demo.
- El HUD del host (`app.debug().text`) y la franja (`draw_hud`) usan `TextLine`; una línea de HUD no puede desbordar la pila ni depender de un `append` sin límite.
- **Los lienzos del engine nacen limpios**: `CanvasPlayfield::begin` y `XlimitedScene::begin` dejan el HUD a negro (índice 0); `HudStrip::bind` limpia su franja. La demo no limpia Chip RAM a mano con `fill_rect(0, 0, …, 0)`/`fill_span`; si necesita otro fondo, usa `CanvasPlayfield::clear(color)` una vez en el setup. `CanvasPlayfield::bind` sobre buffers externos conserva su contenido. Gate: `demo-ergonomics` regla `hud-manual-clear`.
- **Gate:** `tools/check/raw-text-buffer.mjs` (baseline histórico decreciente) prohíbe nuevas parejas `char buf[N]` + `char* = buf` en demos/juegos. El baseline solo puede encoger.

## Reglas obligatorias de diseño

Estas reglas hay que preservarlas en todo el código. `AGENTS.md` las enruta aquí.

- **APIs paramétricas, nunca de tamaño fijo**: no generar funciones con geometría/tamaño embebido (p. ej. `emit_ehb_320x256_display`); el engine expone métodos paramétricos (registros/planos/ancho, etc.) y el llamador decide los valores. Los «magic numbers» de un caso concreto viven en la demo/config, no como API.
- **Sin wrappers elementales ni nombres de caso concreto**: no crear funciones «preset» que solo rellenan 2-3 campos de un struct de configuración o que empaquetan una llamada trivial (`planar4`, `canvas`, `ham`, `ehb`, `make_*` de una línea). Desde fuera sugieren implementaciones distintas y son *vanilla*; además **reducen** la comprensión. Preferir **una función paramétrica** reutilizable y bien documentada; si hay escenarios de uso que destacar, ponerlos en **comentarios de uso** (doc-comment con ejemplos), no como funciones nuevas. Regla general: **los nombres de métodos y clases deben ser genéricos y describir el mecanismo, no una configuración concreta**. Batida de deuda y detalle: `docs/debugging/investigaciones/pending-verification.md` §1.
- **Generalista primero; la optimización es una ruta interna, no una API**: toda función o método nuevo se diseña para el **caso general** — **argumentos de función** (cualquier número de planos, cualquier color/valor, cualquier tamaño o geometría que el algoritmo permita) o **parámetros de plantilla** — nunca con un caso concreto en el nombre o en la firma (`…_mono`, `…_1bpp`, `…_4planos`, `…_320`). Si hace falta una ruta rápida para un caso concreto, se implementa **dentro** de la misma función (rama sobre el argumento, `if constexpr` o **especialización de plantilla** del caso), de modo que la API general no cambie y el caso rápido se sirva por ella (p. ej. con 1 plano y color 1 la escritura por palabra es una única escritura, dentro del bucle general de planos). Prueba al declarar la API: **«¿esto valdría igual con N planos / otro color / otro tamaño?»**; si la respuesta es no, decidir si la restricción es **del algoritmo** (se documenta en la firma; p. ej. «x múltiplo de 16», con la alternativa general —`draw_text`— citada) o **de la implementación** (no debe verse desde fuera). El test cubre el **caso general** (p. ej. 4 planos con color no contiguo) y, cuando exista ruta especializada, **contrasta la equivalencia** entre la ruta rápida y la general. Ejemplo real: `store_mono_word`/`print_line_mono` se generalizaron a `store_plane_word(bits, color)`/`draw_text_words(text, color)` (HOST-449).
- **El medio/la configuración es un DATO, no una especialización**: no crear una clase por banco de memoria, modo o plataforma cuando el **mecanismo es el mismo** (p. ej. `ChipPool` → `BlockPool`, que opera sobre cualquier buffer y lleva su `MemoryKind` en cada reserva; el medio Chip/Fast/Slow es un parámetro, no un tipo). Antes de crear una clase, preguntar **«¿qué varía aquí?»**: si varía el medio/escalar/configuración, **parametrizar** (plantilla `Tag`/`S`/política) en vez de duplicar N clases casi idénticas. Misma regla que el escalar: **un mecanismo, un nombre genérico**; lo concreto viaja como dato o política.
- **Ante un `cast`, revisar el tipo de origen**: una conversión (`static_cast`/`reinterpret_cast` o construir un tipo fuerte desde un `void*`) es un indicio de **tipo de dato mal elegido**. Antes de forzarla, comprobar si el origen **garantiza** lo que el destino afirma; si no, cambiar el tipo o la **procedencia** del dato, nunca forzar el cast. Ejemplo: un `Address<MemoryKind::Chip>` solo se obtiene de una fuente cuya procedencia es Chip —una arena/`MemBank<MemoryKind::Chip>`, un `gfx::Bitmap` (siempre Chip) o un búfer en `.MEMF_CHIP`—; construirlo con un cast desde un array de pila/Fast **oculta el error** que el sistema de tipos debía revelar. El puente desde una dirección de almacenamiento es `Address<K>::from_storage(ptr)`, y solo es lícito donde la procedencia está garantizada (backend o almacén tipado); un test host no tiene Chip RAM, así que ahí no se prueba el medio. Si necesitas una tabla **estática** en Chip, usa `eng::ChipStorage<Tag, N>` declarado con `ENG_CHIP_RAM` (`eng/memory/chip_storage.hpp`): coloca el búfer en `.MEMF_CHIP` y entrega la `Address<Chip>`/vista **sin cast**; para assets, `INCBIN_CHIP` (`support/gcc8_c_support.h`). **Preferible a reservarla dinámicamente.** **Fronteras declaradas**: hay puntos donde el motor **debe** traducir dominio→chipset y ahí el cast es legítimo y citado —`BlitterJob blitter_job_from(const BlitJob&)` (el único encoder de registros), los roles `BlitPtr`/`BlitPtr` (que se construyen desde una vista tipada) y el backend (`amiga_blitter.cpp`)—; su línea en `tools/check/casts-baseline.txt` **no es deuda**, es la frontera. Los que **siempre** traducen dominio→chipset (`blitter_job_from`, los roles `BlitPtr`/`BlitPtr`) se listan en **`tools/check/casts-frontier.txt`**, que el gate de casts **exime** (no entran en el baseline). Fuera de esos puntos, un cast nuevo es un tipo mal elegido.
- **Todo `cast` debe demostrar que hace falta**: antes de dejar un `static_cast`/`reinterpret_cast`, **quitar el cast y compilar con las mismas banderas** (`-Wall -Wextra -Werror=narrowing`). Si no aparece aviso y el destino ya admite el valor, el cast es **ruido** (repite una conversión implícita que el lenguaje ya hace) y se elimina; deja solo el que **cambia semántica** (narrowing en *list-init* `T{…}`, `void*`→tipo, truncado intencionado) o el que **documenta una frontera**. Clave: los argumentos y las copias (`T x = expr;`, `f(expr)`) **no** disparan `-Wnarrowing` —solo la inicialización de lista—, así que ahí casi nunca hace falta; deja que el compilador convierta y reserva el cast para cuando el valor entra en un agregado `T{…}` o para conversiones de punteros. Un cast que no silencia un aviso real **oculta** el tipo mal elegido en vez de señalarlo (complementa la regla anterior). Ejemplo real: `static_cast<s16>(a.x - fine_scroll)` como `const s16 fx = …` sobra (promoción `int`→`s16` implícita); el mismo valor dentro de `PRect { …, }` sí necesita el cast (narrowing de list-init).
- **Operaciones de memoria básicas con *builtins*, no a mano**: para rellenar o copiar buffers usa `__builtin_memset`/`__builtin_memcpy`/`__builtin_memmove` (o `memset`/`memcpy`/`memmove`, provistos por `support/gcc8_c_support.c`) en vez de bucles `for` elemento a elemento. **No son STL** y la restricción freestanding **no** los prohíbe; con `-O2` GCC los incentiva (inlinea el tamaño constante y usa el camino a palabra alineada en variable), mejor que un bucle manual. Reserva la aritmética de punteros a mano para casos con **alineación o rendimiento justificados** (p. ej. escribir `u32` en planos alineados) y coméntalo. La *serialización* con formato (campos empaquetados) sigue usando los cursores seguros de `binary.hpp`, no `memcpy`.
- **El target Amiga se detecta con `ENG_AMIGA`, no con `__m68k__`**: el build de Amiga define `-DENG_AMIGA=1` (`tools/build/build-demo.sh`). `__m68k__`/`__mc68000__` solo indican **CPU** m68k (también lo son Mega Drive y Atari ST, que **no** tienen Chip RAM ni el periférico de depuración de WinUAE): úsalos solo para **codegen** (instrucciones, endianness, aritmética `mulu16`…). Para lo específico de Amiga (Chip RAM, `debug_*`, Exec, `0xB7xxxx`) gatea con `ENG_AMIGA`.
- **El estado observable debe estar modelado, no leerse crudo**: si la única forma de consultar/verificar algo (a qué bitmap apunta un `BPLxPT`, qué registro está activo…) es recorrer palabras de Copper o punteros raw desde la app/los tests, **falta una abstracción**: añadir la consulta tipada (p. ej. `Scene::display_plane_address/display_plane_uses`) en vez de exponer `active_words()`/`u16*`.
- **La lógica de juego es agnóstica del backend**: los registros/DMA específicos de Amiga viven en las capas backend/driver, nunca en la lógica de alto nivel (ver «Arquitectura»).
- **Comentarios didácticos**: el código nuevo de hardware Amiga debe incluir comentarios breves, en español y con estilo de tutorial, que expliquen qué registro o mecanismo del chipset interviene, qué invariantes mantiene el algoritmo y por qué una alternativa aparentemente más simple consumiría más CPU, Blitter o Chip RAM. Cuando una decisión sea difícil de inferir, enlazar al MD técnico correspondiente y usar un pequeño esquema ASCII si aclara la geometría de buffers, Copper, bitplanes o zonas visibles.
- **El bucle de frame no hace trabajo evitable: coste cero, no «casi cero»** ([`ZERO_COST_FRAME_PATH.md`](ZERO_COST_FRAME_PATH.md)). **Prohibido `memset`/`memcpy` y el cierre de buffers fuera del setup** (init de escena, carga de assets, reserva): la regla anterior de usar *builtins* vale para el **setup**, no para el frame. **Prohibido construir/destruir objetos con estado grande por frame** (un `BlitJob job {}` local, un `Screen`/`DrawTarget` copiado por valor): se construyen **in situ** (`FramePlan::begin_blit_job`/`commit_blit_job`) o se pasan por **referencia**. **Prohibida la contabilidad por elemento al encolar** (recalcular agregados en cada `add`): se **difiere** a `finalize()`/acceso perezoso. El objetivo es caber en un campo PAL (50 Hz); un `= {}`, un `std::memset` o una copia implícita en el árbol del frame es la señal de alarma.
- **Regla de oro de genericidad de cabeceras**: una cabecera debe ser **lo más genérica posible**. Sólo las de una **implementación concreta** específica de hardware (`eng/retro/`, `eng/platform/`, `eng/cpu/`) o del **propio escalar** (`fixed*.hpp`, `minifloat*.hpp`) pueden nombrar representaciones concretas (`Fixed<s16,…>`/`Fixed<s32,…>`, `q0/q8/q12/q24`, `MiniFloat16`). Un algoritmo **no fija el escalar**: lo recibe por plantilla (`S`) y pide lo que necesite por los **puntos de extensión** (`scalar_traits`, `scalar_div`, `scalar_const`, `numeric_traits`, `noise_traits`, `scalar_sin`/`scalar_cos`…, `mesh_traits`), que el escalar especializa en **su** cabecera. Ejemplo: `mesh3d` se plantilla sobre el escalar de coordenada y el culling 16 bits (`muls.w`) vive en `eng/retro/fixed_mesh.hpp`. **Lo que no pueda ser genérico se decopla como política de plantilla** (parámetro de tipo), no se hardcodea en el algoritmo: p. ej. la fase amplia de vecinos del crowd es `Crowd<S, Broadphase>` (`eng/ai/steering/crowd.hpp`), con `SpatialHashBroadphase` (rejilla `s16`) o `BruteForceBroadphase` (cualquier escalar) como políticas. El gate `tools/check/generic-headers.mjs` lo verifica en cada pasada (con baseline de la deuda histórica en `generic-headers-baseline.txt`); el resumen operativo está en `AGENTS.md` §1.11.
- **Plantillas no atadas a un tipo de dato (especializar, no ramificar)**: un `template` cuyo algoritmo no depende de un tipo concreto **no lo fija** en ningún punto —campos internos, `ct_array<s32,…>`, retornos `s32`, parámetros o alias `using T = s16`—: el tipo que varía (también la **representación de salida** de un generador o tabla) es **parámetro de plantilla** (`template <class T, …>`, con defecto si no debe romper los usos existentes) o **punto de extensión** (`scalar_traits`, `numeric_traits`, `scalar_const`…). Cuando un tipo concreto necesite comportamiento o representación propia, se aporta como **especialización explícita** del template para ese tipo —patrón del repo: `scalar_div<Fixed<s16,E,P>>`, `scalar_sqrt<Fixed<R,E,P>>`, `FixedSineTable<R,E,Size,Iter>`—, no con ramas internas que asuman el tipo ni conversiones implícitas. Ejemplo ya aplicado: `SineTable<Amp, Steps, T, Offset>` con la conversión de muestra como punto de extensión (`sine_sample<T>`, especializada por `Fixed`) y `audio/wave_tables.hpp` (`wave_traits<T>`, `synth_tone<Len,T>`). Test: instanciar con **dos tipos distintos** (p. ej. `u8` y `Fixed<s16,12>`), además de los casos límite. El gate `tools/check/generic-headers.mjs` cubre hoy las representaciones conocidas (`Fixed<s16…>`, `MiniFloat16`, `q…`) y los `#include` de escalar, y **vigila con tope por fichero** los tipos crudos en contexto genérico (`generic-headers-raw-baseline.txt`, solo puede bajar); detalle en `docs/guides/roadmap/ROADMAP_GENERICIDAD_PLANTILLAS.md` (F4.4).

**Plan de corrección:** el repaso sistemático de tipos y la eliminación de casts por fases (con medición y gate de no-reincidencia) está en [`ROADMAP_TIPOS_Y_CASTS.md`](../../guides/roadmap/ROADMAP_TIPOS_Y_CASTS.md). El medidor es `node tools/analyze/cast-audit.mjs` (`--check` es el gate).

Las reglas de la **frontera de API pública** (sin hardware, sin punteros ni mecanismos inseguros, versátil para cualquier configuración) están en [PUBLIC_API.md](PUBLIC_API.md).
