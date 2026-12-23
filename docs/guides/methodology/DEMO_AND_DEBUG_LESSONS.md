# Lecciones: cómo se hace una demo y cómo se depura

Notas de método del trabajo sobre la 086 (`demos/techniques/amiga/blitter/086_bob_objects`) y la 054. No es un
documento de arquitectura: es lo que hay que hacer y lo que no, con el porqué y las cifras reales.

## 1. Cómo se hace una demo

**Objetivo visual primero, y comprobable.** Una demo se define por lo que se ve: un efecto
identificable, con movimiento, que se pueda describir en una frase. Antes de escribir código hay que
poder decir qué debe verse y cómo se verifica (secuencia de frames + veredicto de visión, no una foto).

**Cada iteración se mide, no se supone.** El presupuesto de un frame PAL es **141.876 ciclos** (un
campo a 50 Hz). En cuanto la demo tenga objetos, blits o copper, medir en cada paso:
`node tools/debug/measure-fps.mjs <demo>` (total) y `node tools/debug/profile.mjs <demo>` (por
secciones). Una demo "que se ve" pero a 12 fps no es una demo: es un prototipo.

**Llevarla al límite y documentar el límite.** Meter carga (más objetos, más efectos) hasta que el
frame deje de caber, y anotar dónde está el techo y por qué. Ese dato (N objetos a 50 fps) es parte
del resultado, no un detalle.

**Cada objeto declara lo que necesita; no escribe registros.** Un efecto, un actor o un BOB aporta
*intenciones* (blits al `FramePlan`, `CopperIntent` al `Plan`); el compositor decide y materializa.

**Un registro (color, canal) por objeto.** Si dos objetos comparten el mismo `COLORxx` y coinciden en
una línea de raster, el compositor resuelve el conflicto por prioridad y **se ve el color del ganador
en los dos**. Si un objeto pide un degradado en su registro, ese registro tiene que ser suyo: hay que
dar a cada objeto un índice de color distinto (su propio dato de bitmap), no solo pedirlo.

**Nada de medias tintas.** Una demo se termina o se marca explícitamente **NO FINALIZADA** con el
motivo (fps, gate visual pendiente, assets). Dejarla "casi" y pasar a otra cosa es deuda que se paga
después con intereses.

## 2. Cómo se depura

**Medir antes de suponer.** El orden es: (1) total con `measure-fps`; (2) reparto por secciones con
`profile.mjs` (motor: `ENG_PROF_BEGIN/END`); (3) aislar la sección culpable con una matriz de
variantes; (4) leer el código de ESA ruta. Sin el paso 2 se acaba discutiendo hipótesis; con él, el
culpable aparece en una medida.

**Una variable por medida.** Cambiar una cosa (número de objetos, número de intenciones, una política
de borrado) y medir. El orden que funcionó: 1 BOB → 1 campo; 8 BOBs → 2; +256 intenciones → 9. De ahí
se deduce que el coste por BOB y el coste por intención son **dos** problemas distintos.

**Sondas de hardware cuando el código no explica nada.** `decode-copper.mjs` (lista real desde
`COP1LC`), `probe-sprite-emission.mjs` (lista + registros + DATA), `read-sprite-regs.mjs`. Reglas de
oro aprendidas a golpes:
- **No comparar lecturas de custom registers entre ejecuciones**: la base de la arena cambia por run.
  Todo lo que se vaya a cruzar, en **una sola ejecución**.
- `SPRxPT`/`SPRxPOS`/`SPRxCTL` son *write-only*: lo que se lee no es lo que está programado.
- El frame se **cuantiza a campos** (el polling acaba en la línea 311): cualquier trabajo que pase de
  un campo cuesta **dos**, y un poco más puede costar tres. Un "2,0 campos" exacto suele ser "trabajo
  algo mayor que un campo", no "el doble de trabajo".

**Cifras que conviene tener en la cabeza** (evitan buscar donde no está):
- Un cambio de color por línea de copper = **1 WAIT + 1 MOVE ≈ 14 ciclos CPU** (~3 % de la línea):
  el Copper **no** es una excusa de rendimiento, cabe en el HBlank.
- Un blit pequeño (16-32 px, 1-3 planos) con sus registros ≈ **cientos de ciclos**, no miles.
- Un objeto de bitmap con borrado por caja debería costar **unos miles de ciclos**, no decenas de
  miles.

**Trampas concretas encontradas (y su síntoma)**
- `emit_palette` recorta `count` a `colors.size() - first`: una intención con `first = 1` necesita una
  vista de **`first + count`** entradas. Con una vista de 1, el scheduler emite **cero** MOVEs y el
  objeto "pide" en vano (síntoma: el efecto de copper no se ve).
- La caja de borrado y el save-under deben cubrir **las mismas palabras que el dibujo**
  (`base + (shift != 0)`), porque el barrel shifter escribe una palabra extra; si no, queda un
  **rastro de hasta 15 px por fila** en el borde derecho.
- Los objetos deben colocarse **dentro de la ventana de display** (`DIWSTRT`): lo que cae en el borde
  no se ve (síntoma: "solo se dibujan 2 objetos" cuando en realidad se emiten los 8).
- La DATA de un sprite necesita **dos palabras a cero** de terminación (AHRM); el DMA de sprites es
  **un solo bit** (`SPREN`), no un bit por canal.

**Y la regla que resume todo**: cada cosa que se programa tiene un impacto en el rendimiento. Si no se
mide, no se sabe; y si no se sabe, no se puede afirmar que la demo funciona.

## 3. Lecciones de la sesion del mini-SO / audio (2026-09)

**El 68000 solo usa 24 bits de direccion.** Comparar punteros de 32 bits engaña: el byte alto es
basura y dos valores que difieren solo ahi apuntan a la **misma** direccion fisica. Se perdio tiempo
persiguiendo un "objeto distinto" (`on_msg` vs `on_frame`) que era un falso positivo de la
comparacion. Al comparar direcciones en el 68000, enmascarar a `0x00ffffff`.

**Cuando un comportamiento cambia entre perfiles de optimizacion, sospechar del codegen.** El bug de
`os::add_timer` con periodo > 1 (los `Timer` no llegaban al `App`) reproducia a **`-O1`** (perfil
`--debug`) y **no** a `-O2` (`--release`): era un fallo de codegen de gcc 15 m68k en el camino
inlineado del bucle de mensajes, no de la logica (validada en host con **HOST-222**/**HOST-309**).
Leccion: aislar con `-O0`/`-O1`/`-O2` antes de tocar la logica; y al instrumentar, usar **globales
planos** (no funciones `inline` con estatico local, que pueden no fusionarse entre TUs). Detalle:
[`pump-timer-o1-codegen.md`](../../debugging/investigaciones/pump-timer-o1-codegen.md).

**`takeover_display` apaga TODO el DMA y congela las IRQs del sistema.** Tras el, dos.library /
trackdisk (que necesitan DMA de disco + IRQ) **se cuelgan**: por eso la E/S de disco de una demo debe
hacerse **antes** del takeover. No es un fallo del fichero ni del `file_open`.

**Las extensiones de depuracion no son de fiar como fuente del emulador.** `bartmanabyss.amiga-debug`
trae su **propio** `winuae-gdb.exe` (stock), y el runner cogia el de la extension de version mas alta:
actualizar la extension **cambio** el emulador por el stock y rompio las demos (sin canal lateral ni
parches GDB). Leccion: el runner debe priorizar **nuestro** `../WinUAE-DBG/bin` (o `WINUAE_GDB_DIR`);
nunca depender del orden ni de la version de las extensiones. Igual con el toolchain: elegirlo por
**version de gcc mas moderna**, no por el primero que aparezca.

**El log de WinUAE no va al fichero del runner.** `write_log` sale por **paquete GDB `O`**
(`barto_gdbserver::log_output`), no por `stderr` (WinUAE en Windows es app GUI sin consola). Para
volcarlo a un fichero hay que hacer que `log_output` escriba al `log_file` del gdbserver
(`%TEMP%\winuae-gdb.log`). Y ojo: el toolchain de **Windows** de la extension iba por detras del README
(anuncia gcc 15.2; el binario real era **15.1.0**, byte-identico entre 1.8.1 y 1.8.2; corregido en el fork local con el commit `c19ace2`, arbol oficial 15.2.0).

**Un diagnostico puede ser un artefacto de la ventana temporal.** El informe de A5 ("la IRQ de audio
dispara ~34x mas rapido") era falso: asumia 50 fps cuando la demo corria mucho mas lento. El log del
emulador mostro `SETIRQ3` ≈ `looped` (**una IRQ por bloque**); el problema real eran los *underruns*
por el feeder CPU-bound. Leccion: medir la ventana temporal real antes de concluir una tasa.

**Buscar PRIMERO si ya hay una ficha de ese hardware en `docs/reference/emulators/`.** Cuando algo
del chipset no cuadra, antes de razonar de cero (o de sondear) hay que mirar si ya existe una ficha
escrita del fuente del emulador. En el floppy (214) **la respuesta ya estaba** en
`docs/reference/emulators/winuae/trackdisk.md` §5.1: (a) hay que **escribir `DSKLEN=0`** antes de
rearmar (quitarlo, razonando sobre `disk.cpp:4887`, fue justo el bug) y (b) el DMA arranca en el
primer `$4489`, asi que hay que **alinear por el pulso INDEX**. Con las dos, la lectura quedó
determinista (20/20). Leccion: la referencia propia del repo se consulta **antes** de reinventar el
analisis; ahorra horas.

**Ante hardware que no cuadra, leer el codigo del emulador ANTES de sondear.** Es la regla de
`AGENTS.md` §1.11 y se pago caro no aplicarla desde el principio en el floppy (214): despues de varias
rondas de "leer el buffer y contar cosas", la lectura de `../WinUAE-DBG/disk.cpp` dio en minutos el
mapa del DMA de disco — las condiciones exactas de `doreaddma` (`:4256`: `dmaen(DMA_DISK)` +
`bitoffset==15` + `dma_enable` + `dskdmaen==READ` + `dsklength>0`, escribiendo en `dskpt`), el armado
por doble escritura de `DSKLEN` (`:4853`: con `dskdmaen==READ` y bit 14 a 0 **no re-arma**, hace
`return`) y que el dato sale de `drv->bigmfmbuf` en `drv->mfmpos` (`getonebit`, `:4435`). Leccion:
para el **comportamiento del chipset**, el fuente del emulador es la referencia de facto; el sondeo
con contadores es el ultimo recurso, no el primero.

## 4. Regla de depuración: aislar el fallo antes de tocar la demo (2026-10)

**El error de proceso**: depurar un fallo dentro de la demo completa (animación, doble buffer, varias capas y estado acumulado). Con tantas variables a la vez el mismo síntoma tiene varios candidatos, y un frame suelto no los distingue; se acaba cambiando cosas de la escena y «probando», que es la forma más lenta y menos fiable de depurar. **No se depura la demo: se depura el fallo.**

**Método (obligatorio; regla operativa en [AGENTS.md §1.17](../../../AGENTS.md)):**

1. **Reproducir SOLO lo que falla** en una **sonda mínima**: estática y determinista a ser posible (una postura/instante, sin animación ni doble buffer, el menor número de elementos, una sola variable). Debe fallar igual que el caso real; si no lo reproduce, la sonda no es la correcta: se simplifica más, no se vuelve a la demo.
2. **Mirar la salida real**: framebuffer/planos (volcado o captura), variables del programa, registros, contadores, telemetría. Y **dibujar por fases** (p. ej. solo contornos antes del relleno) para ver qué produce cada paso, en vez de razonar sobre lo que «debería» producir.
3. **Corregir en la capa correcta** (la primitiva del engine si el contrato es del engine, no el llamador) y **verificar con A/B**: la sonda pasa con el fix y **falla** con el comportamiento anterior; así se demuestra que el test caza el fallo y no es un adorno.
4. **Subir un peldaño**: otra prueba un poco más compleja (también estática si se puede) y repetir el ciclo hasta cubrir el caso real. La demo compleja es el **veredicto final**, nunca el banco de depuración.
5. **Dejar la sonda en el repo** (host u on-target con veredicto en `detail`) para que el siguiente la repita sin pensar.

**Aplicación (2026-10)**: el residuo del borde derecho de la 088 se persiguió en la demo con deriva y no se resolvió ahí; se aisló en `tests/amiga/l1_backend/003_plane_fill_bounds` (cinco caras sintéticas, una pasada, comparación con la CPU y modo «solo contornos»). El detalle técnico del hallazgo vive en la ficha de la técnica y en la `VALIDATION.md` de la demo: **esta lección es de método**, no del Blitter.
