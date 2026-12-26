# Toolchain m68k-amiga-elf (GCC) — defectos conocidos y verificación

Defectos **reproducidos** del compilador del toolchain (`m68k-amiga-elf-g++`) que afectan al engine, con
el **caso mínimo** y cómo **re-verificar en cada actualización de versión**. Ver `AGENTS.md` §1.11
(la implementación es la referencia de facto) aplicado al compilador.

Contexto operativo completo (versiones activas, sustituciones hechas, candidatos más modernos/avanzados y enlaces a commits/archivos): [`../../debugging/investigaciones/toolchain-gcc-15-2-y-candidatos.md`](../../debugging/investigaciones/toolchain-gcc-15-2-y-candidatos.md).

> **Versión auditada y activa**: GCC **15.2.0** (`vscode-amiga-debug/bin/win32/opt/bin/m68k-amiga-elf-g++`, ver `--version`), árbol oficial de upstream `BartmanAbyss/vscode-amiga-debug@6e03ed2` portado al fork local en el commit `c19ace2` (sustituye a 15.1.0; también copiado a la extensión VS Code instalada 1.8.2). **Al subir de versión, ejecutar la sección «Re-verificación»** y actualizar el resultado aquí (y los `#pragma`/workarounds que estos defectos obligan a mantener en el engine).

## 1. ICE de CFI con `constexpr`/lambdas a `-O0`

**Síntoma**:
```
internal compiler error: in dwarf2out_frame_debug_adjust_cfa, at dwarf2cfi.cc:1348
```

**Cuándo**: al compilar a **`-O0`** (el modo **debug** de las demos, `tools/build/build-demo.sh`) código
con **lambdas locales** o **bucles `constexpr`** no triviales. A `-O1`/`-O2` **no** ocurre.

**Casos mínimos reproducidos**:
- Un `world_gen.hpp` con **lambdas locales** en un cuerpo grande (`dwarf2cfi.cc:1348`).
- Un **bucle de resta binaria** (`udiv_u32`, `div_norm<Fixed<s32>>`) → ICE también en `arith.hpp`/`fixed.hpp`.

**Workarounds usados**:
- **No usar lambdas locales** en código que se compile a `-O0`; recorrer vecinos con
  `eng::util::Graph::neighbor_count`/`neighbor_at` (sin callback).
- **`#pragma GCC optimize("O1")`** a nivel de función **no sirve para `constexpr`** (el compilador lo
  ignora con esa combinación; el ICE persiste). Solo funciona en funciones no-`constexpr` (p. ej. la
  variante `udiv_u32` no-`constexpr`).

**Impacto en el engine**: obliga a escribir el código de algoritmo **sin lambdas locales** y a no
apoyarse en `constexpr` para rutinas con bucles `-O0`-hostiles (p. ej. división larga).

## 2. Rutinas de soporte (`libgcc`) en `-nostdlib`

**Síntoma**: el enlazado falla con **símbolos indefinidos** (`__mulsi3`, `__udivsi3`, `__modsi3`,
`__divsf3`, `__floatsisf`, `__muldi3`, …). El engine compila con **`-nostdlib`**, así que **no hay
libgcc**: toda operación que el compilador resuelva con una *libcall* **rompe el build**.

**Cuándo**: `u32`/`s32` `*`, `/`, `%`; `float` (soft-float); `u64 *`; `Fixed<s32>` con `div_norm`.
**`u16` `*`/`/`** son nativos (`mulu.w`/`divu.w`) y **no** generan libcall.

**Qué rutinas sí están y cuáles no** (medido con `001_sim_bench`, 2026-09): el libgcc del
`m68k-amiga-elf` **sí** enlaza `__clzsi2`/`__ctzsi2` (los usa el tick del sim a plena
velocidad), pero **no** `__popcountsi2` (el enlazado falla con *undefined reference*). Por eso
`eng::util::popcount` es un SWAR propio, mientras que `countl_zero`/`countr_zero` siguen usando
`__builtin_clz`/`ctz` (sustituirlos por una versión manual **no** mejora; medido).

**Cómo detectarlo**:
```bash
<toolchain>/opt/bin/m68k-amiga-elf-g++ -std=gnu++23 -m68000 -nostdlib -O0 \
  -I engine/include -I <sys-include> -c tu.cpp -o tu.o
nm tu.o | grep -E '__mul|__div|__mod|__float|__fix'
```

**Regla del engine**: nada de `float`/`u32 *`/`u32 %` en la ruta que corre en Amiga; `u16` para
aritmética y tablas; `Fixed<s16,E>` (E ≤ 15) en vez de `Fixed<s32,E>`; ver `AGENTS.md` §1.11 y
`tools/analyze/asm-audit.mjs`.

**Coste, no solo el build.** Aunque una libcall esté enlazada (p. ej. vía el soporte del engine),
es **lenta** (`__mulsi3` ≈ 50 ciclos; `__udivsi3`/`__modsi3` ≈ 150) y rompe el *cycle-exact*.
En un **bucle por píxel/línea o en el bucle de juego no es aceptable**: precalcular con
`constexpr` (el compilador evalúa `*`/`/` a coste cero de runtime), usar `mulu.w`/`muls.w`/`divu.w`
(16-bit nativo) y desplazamientos. Ver `docs/guides/optimization/OPTIMIZACION_GPP_68000.md`
§«Disciplina de coste» y `AGENTS.md` §1.15.

## 3. Codegen incorrecto a `-O1` en el bucle de mensajes del mini-SO

**Síntoma**: con `os::add_timer` de **periodo > 1**, los `MsgType::Timer` se postean y el pump los
drena, pero los contadores **miembro** del `App` **no se actualizan** (`msgs`/`timers` = 0); con
periodo 1 sí. En `MessagePumpGame::update`, la llamada a `on_frame` recibe un **`this` erroneo** (el
registro con `&app` queda clobberado en el camino inlineado
`run_frames_polling` → `update` → `pump_messages` → `on_frame`).

**Cuándo**: solo a **`-O1`** (perfil `--debug`, `tools/build/build-demo.sh`). A **`-O2`** (`--release`)
**no** ocurre (los `Timer` llegan). No es la lógica del mini-SO (validada en host con **HOST-222** y
**HOST-309**).

**Caso mínimo**: demo `212_message_loop` con `eng::os::add_timer(1u, 2u)` (un `MessagePumpGame<App>`
con un contador miembro que se incrementa en `on_msg` con `MsgType::Timer`).

**Workarounds usados**:
- Compilar el TU del demo a `-O2` dentro del perfil debug: `DEMO_OPT=-O2 bash tools/build/build-demo.sh <demo> --debug`
  (el bug desaparece; medido `msgs`=16, `timers`=16).
- **No** lo arreglan: contadores `volatile`, referencia local nombrada, reordenar `on_frame` antes del
  pump, `always_inline` en `pump_messages`, barrera `asm volatile("" ::: "memory")`, ni desligar las
  tasks. El `.s` no sirve para bisecar (todo queda inlineado en `main`).

**Impacto**: la demo 212 usa periodo 1 mientras no se arregle; una demo con timer de periodo > 1 debe
compilar su TU a `-O2`. Análisis completo:
[`docs/debugging/investigaciones/pump-timer-o1-codegen.md`](../../debugging/investigaciones/pump-timer-o1-codegen.md).

## 4. Wrong-code a `-O2` con `-ftree-sra` al registrar assets (GCC 15.2.0, 700)

**Síntoma (2026-12-26)**: `games/700_arkanoid` a `-O2` arranca pero `app.assets().sprite(...)` devuelve inválidos `paddle`, `paddle_wide`, `ball`, `powerup` y `logo` (tabla de `eng::Assets` con nombre/geometría corruptos en entradas 1..5). Se reproduce con **GCC 15.2.0** igual que con 15.1: no es un fallo corregido en 15.2.

**Aislamiento**: el código de `assets.manifest.cpp` y los tamaños/símbolos enlazados son correctos; `-fno-tree-sra` en el TU del demo (o `#pragma GCC optimize("no-tree-sra")` en la unidad de bootstrap) da registro correcto y **49,92 fps / 6 de 6** (20 s y 60 s) con `main.cpp` a `-O2`. Por cabeceras, con el pragma solo en `eng/core/types/typed.hpp` se evita; en `memory_kind.hpp`, `span.hpp`, `types.hpp`, `type_traits.hpp`, `block_pool.hpp`, `asset_table.hpp` o `assets.hpp` no. En `typed.hpp`, envolver solo `TaggedSpan` con `no-tree-sra` lo evita (`Block`/`MemView` no); `noinline` solo en el constructor `TaggedSpan(T*,size_type)` o en `as_const()` también lo evita, pero no en `data()/size()/empty()/as_words()/raw()/begin()/subspan()/front()`. `-fno-tree-sra` en todo el TU demo (game+manifest) además degrada fps (~47, 3/6), así que no es un workaround global aceptable.

**Workaround usado**: `tools/assets/gen-manifest.mjs <json> --boot-cpp` emite `#pragma GCC optimize("no-tree-sra")` al principio de `assets.manifest.cpp` (DT-057); `main.cpp`/engine siguen a `-O2`. Pendiente de repro mínimo para reportar el wrong-code de SRA a GCC.

## Re-verificación (al actualizar GCC)

Script reproducible (adaptar rutas). Falla si **alguno** de los defectos ya no se reproduce (¡buena
noticia: quitar el workaround!) o si **aparece** otro:

```bash
GX=<toolchain>/opt/bin/m68k-amiga-elf-g++
SDK=<toolchain>/opt/m68k-amiga-elf/sys-include
# (a) ICE de CFI: un lambda local + bucle a -O0
cat > /tmp/ice.cpp <<'EOF'
int f(int n) { int s = 0; auto add = [&](int x) { s += x; }; for (int i = 0; i < n; ++i) add(i); return s; }
EOF
"$GX" -std=gnu++23 -m68000 -nostdlib -O0 -c /tmp/ice.cpp -o /tmp/ice.o 2>&1 | grep -i 'internal compiler error' && echo "DEFECTO 1 PRESENTE" || echo "defecto 1 resuelto"
# (b) libcalls prohibidas
cat > /tmp/lc.cpp <<'EOF'
unsigned f(unsigned a, unsigned b) { return a * b + a / b + a % b; }
EOF
"$GX" -std=gnu++23 -m68000 -nostdlib -O0 -c /tmp/lc.cpp -o /tmp/lc.o && nm /tmp/lc.o | grep -E '__mul|__div|__mod' && echo "DEFECTO 2 PRESENTE (esperado)" || echo "defecto 2 resuelto"
# (c) codegen -O1: demo 212 con add_timer(1u, 2u) -> READY con msgs/timers != 0 (si sale 0, defecto 3 presente)
```

### Verificación con GCC 15.2.0 (versión activa, 2026-12-23)

Se comparó el toolchain 15.1.0 con los binarios oficiales Windows 15.2.0 de upstream `vscode-amiga-debug` (`6e03ed2`) y se sustituyó el árbol activo `bin/win32/opt` del fork (`c19ace2`, idéntico byte a byte a ese commit de upstream; también aplicado a la extensión VS Code instalada 1.8.2). Evidencia:

- **Sin cambios de backend/optimización m68k**: `gcc/config/m68k` no cambia entre `releases/gcc-15.1.0` y `releases/gcc-15.2.0`, `gcc-barto.patch` es idéntico y las sondas de bucles/autoincremento y `codegen-report` dan el mismo asm (salvo `.ident`); detalle y límites en `docs/guides/optimization/OPTIMIZACION_GPP_68000.md` §0.1. 15.2 es una release de correcciones (más de 123 PRs genéricos), no una mejora de rendimiento.
- **Defecto 1 (ICE CFI a `-O0`)**: la sonda mínima del script compila sin ICE **con 15.1.0 y con 15.2.0**; el caso original de cuerpo grande/`constexpr` no se reprodujo en esta pasada, así que no hay evidencia de que 15.2 lo arregle. Mantener los workarounds hasta probar el caso real (la sonda mínima actual no lo dispara).
- **Defecto 2 (libcalls)**: igual en ambos (`U __mulsi3` en la sonda); las reglas de `u16`/`Fixed<s16>` siguen vigentes.
- **Defecto 3 (codegen `-O1` de la 212)**: con `DEMO_OPT=-O1` en `build.args` y el engine actual, `212_message_loop` llega a `READY` con `detail=0x21230008` (`timers=8`) **tanto con 15.1.0 como con 15.2.0**; no es una mejora atribuible a 15.2. El workaround `DEMO_OPT=-O2` puede revisarse aparte, pero no se elimina con esta comparación.
- **Correcciones genéricas de 15.2** útiles de conocer (no son optimizaciones m68k): `2efe8cc555` (`rtl-ssa` rechaza usos de registros `autoinc` fuera de dirección, PR120347), `d8a9467163` (ICE de rango con IVOPTS, PR120654) y `44792a6c42` (*wrong-code* de DSE RTL con direcciones constantes, PR120182). Son correcciones de robustez/correctitud, no nuevos pases de bucle o autoincremento.
- **Tras el port**: con el toolchain ya sustituido se compiló `000_toolchain_cpp23` (`[build] toolchain: ... (gcc 15.2.0)`, caché `A500_debug_O1_fs0_g15.2.0_v1`) y pasaron `test-regression.sh --demo` de `000_toolchain_cpp23`, `116_flatshade_convex` y `212_message_loop`.

## 3.1 ICE al envolver ASM con ABI de registro (inline-asm)

**Síntoma**: `internal compiler error: in print_operand_address` (pass `final`) o
`in dwarf2out_frame_debug_adjust_cfa` (`dwarf2cfi`) al compilar una función que llama a una
rutina ASM por **registros fijos** (patrón `register T x asm("a0")` + `asm volatile("jsr ...")`).
Reproducido con el wrapper de aPLib (`support/aplib_68000.s`, ABI `a0`/`a1`); el de ZX0 con la
misma forma sí compila, así que depende de la presión de registros/lista de clobbers.

**Workaround (aplicado)**: **no envolver el ASM con inline-asm por registros fijos**. En su lugar,
un **stub en el propio `.s`** con ABI C (lee los argumentos de la pila, los pone en `a0`/`a1`, hace
`jsr` a la rutina y devuelve el resultado en `d0`) y se llama como una función C normal. Es lo que
hace `eng_aplib_decompress` en `support/aplib_68000.s`; compila sin ICE y está verificado en
hardware (demo 277, `detail=0`). Los otros wrappers ASM (ZX0, fib/ima/delta-integrate) usan
inline-asm con `register asm("a0")` y sí compilan; este ICE depende de la presión de registros y
de la lista de clobbers, así que ante un caso nuevo, aplicar el mismo patrón de stub.

## 4. Riesgo: las optimizaciones propias pueden OCULTAR defectos

Las libcalls (`__mulsi3`, `__divsf3`…) son una **señal barata**: si aparecen, sabes que algo es caro o
incorrecto para `-nostdlib`. Al sustituirlas por rutinas propias (p. ej. `div_norm<Fixed<s32>>` sin
libgcc) **esa señal desaparece**, y con ella la detección pasiva de fallos. Un defecto puede colarse
sin que el build falle ni se vea una libcall en el asm.

**Estrategia por capas (ninguna basta sola):**

1. **Corrección → tests host + referencia.** Toda rutina propia (división larga, RNG, ruido) se valida
   contra una **referencia independiente** (la operación nativa o el algoritmo clásico), con casos
   límite; idealmente equivalencia **byte a byte** (patrón del repo: `zx0` vs compresor de referencia,
   `c2p` vs `c2p_1x1_naive`). Un número "parecido" no vale.
2. **Instrucciones inválidas → `asm-audit` (columna `bad020`).** Detecta **68020+/FPU** en el binario
   (`muls.l`, `fmove`, `extb.l`, `bf*`, `cas.l`…) que **cuelga en 68000/OCS**. Falla siempre (`exit 1`),
   aunque no haya libcalls. Es la salvaguarda que no depende de la señal antigua.
3. **Ineficiencia residual → `asm-audit --strict`.** Sigue contando libcalls/soft-float/shifts; si una
   rutina propia es **más lenta** que el libgcc que sustituye, el conteo de `calls` y el coste medido
   (`codegen-report.mjs`, `Timeline`) lo delatan.
4. **Criterio de diseño**: una optimización propia **debe** venir con su test de equivalencia y (si es
   caliente) con la medición A/B; sin eso no se acepta (AGENTS §1.5/§1.11, `OPTIMIZACION_GPP_68000` §12).

> Regla: **nunca** sustituir una libcall por una rutina propia sin (a) test de equivalencia contra una
> referencia y (b) comprobar que el binario sigue en 68000 (`asm-audit`). El silencio de las libcalls
> no es prueba de corrección.

## 5. Arranque A1200/68020 sensible a la optimización: `-O2` falla; el cuelgue histórico de `-O1` no se reproduce

**Observación histórica (GCC 15 m68k)**: se había reportado que `dk_port_xl` A1200/AGA (`-m68020 -DK_AGA=1`) con engine `-O1` se quedaba en `g_eng_run_status.state=1`, `frame=0`. La prueba original no conservó el comando completo ni un binario reproducible.

**Matriz controlada con GCC 15.1.0 (histórica; el toolchain activo es 15.2.0 desde el fork commit `c19ace2`; pendiente repetir esta matriz con 15.2)**:

| Engine | Perfil y flags adicionales | Resultado A1200/KS 3.1 |
|---|---|---|
| `-O0` | preset del wrapper; resto de flags comunes | `READY` (`state=3`), conocido como seguro |
| `-O1` | release, sin `EXTRA_DEFINES` ni flags extra | `READY` (`state=3`), `.exe` 262.228 B |
| `-O1` | debug (C y demo también `-O1`) | `READY` (`state=3`) |
| `-O1` | release + `-fno-omit-frame-pointer` | `READY` (`state=3`) |
| `-O2` | release, flags habituales, sin `EXTRA_DEFINES` | compila; se queda en `state=1`, `frame=0` |
| `-O2` | además `-fno-omit-frame-pointer`, `-fno-tree-vectorize`, `-fno-inline` o `-fstrict-aliasing` | no llega a `READY` (`state=1` o `state=0`) |

Las variantes con flag adicional usan un `-DK_CODEGEN_PROBE_*` **sin referencias en el código**, solo para aislar cada artefacto en su propio `CONFIG_ID`; el control `-O2` sin ese macro también falla. El `-O1` release limpio sin macros es la prueba más importante: sí alcanza `READY` en la fuente actual.

El `build-demo.sh` común aporta `-fomit-frame-pointer`, `-fno-strict-aliasing`, excepciones/RTTI desactivadas y secciones por función/datos; añade `-m68020 -DK_AGA=1` al engine A1200. Los cambios probados en frame pointer, vectorización, inlining y aliasing **no** arreglaron `-O2`; `-fstrict-aliasing` se probó solo como diagnóstico y no es un candidato de preset para este engine. En cambio, `-O1` limpio funciona ahora tanto en release como en debug, así que el cuelgue histórico específico de `-O1` **no se reproduce** con esta matriz. No hay evidencia actual de que un flag adicional sea la causa de aquel episodio; la diferencia puede depender de una configuración/build anterior aún no identificada.

**Política conservadora**: `tools/build/build-demo-a1200.sh` mantiene `ENGINE_OPT=-O0` por defecto hasta repetir y explicar la diferencia histórica. Se puede probar `ENGINE_OPT=-O1` explícitamente; no usar `-O2` para este engine A1200. El preset A500/68000 y su `-O1` no se modifican.

**FPS (separar título de gameplay)**: la medida inicial A1200 de **52,0 fps** (5 × 500 ms, frame 189) capturó el título. Con gameplay ya estable, `measure-side-fps.mjs` tomó 41 muestras de canal lateral: `runstatus.frame` avanzó de 1340 a 1863 en 10.909 ms (**47,94 fps**, `state=3`), y el contador de updates coincidió. Las ventanas repetidas quedan entre 47,05 y 48,98 fps. El GDB telemetry había dado 52,7 al dividir por los 10 s nominales sin sumar la latencia de lectura; esa cifra no confirma 52 fps durante gameplay.
- Una variante de sondeo `ENGINE_OPT=-O1` con un `K_CODEGEN_PROBE_*` no usado midió **48,52 fps** en gameplay (41 muestras laterales, `state=3`), frente a **47,94 fps** para O0 en ventanas comparables. La diferencia es pequeña y no justifica cambiar el preset mientras el fallo histórico de O1 siga sin reproducción determinista.

**Re-verificación tras cambiar GCC, flags o el engine**: compilar y ejecutar A1200 con `ENGINE_OPT=-O0`, `-O1` limpio y `-O2` limpio, manteniendo `DEMO_OPT=-O1`; registrar comando/flags completos, número de build, estado de arranque y una ventana de frames. Para cerrar el informe histórico de `-O1`, hay que recuperar su combinación exacta de flags o minimizar un caso que vuelva a fallar.

## Referencias

- `docs/guides/optimization/OPTIMIZACION_GPP_68000.md` (reglas de codegen y libcalls).
- `tools/analyze/asm-audit.mjs` (libcalls + `bad020` por función), `tools/analyze/codegen-report.mjs`.
- `docs/reference/emulators/` (mismo patrón, para el emulador).
