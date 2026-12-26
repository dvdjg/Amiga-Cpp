# Build y ejecucion de demos

El engine usa un sistema de demos independientes para evitar mezclar el código nuevo
con el ejemplo C historico del workspace.

## Requisitos

- Plugin `BartmanAbyss/vscode-amiga-debug` instalado en Cursor o VS Code.
- Toolchain `m68k-amiga-elf` incluido en el plugin.
- Kickstart A500 configurada en el workspace para ejecucion manual desde el debugger.

En este workspace, el toolchain que se usa habitualmente está en el repositorio hermano
`../vscode-amiga-debug/bin/win32` (relativo a `Amiga-Cpp`), con el compilador en
`opt/bin/m68k-amiga-elf-g++.exe`. También hay copias dentro de
`%USERPROFILE%\.vscode\extensions\bartmanabyss.amiga-debug-*\bin\win32` y
`%USERPROFILE%\.cursor\extensions\bartmanabyss.amiga-debug-*\bin\win32`. No hay que instalar otro
toolchain si ya está disponible en cualquiera de esas ubicaciones.

El script recoge **todos** los candidatos y elige el de **GCC más moderno** (comparando la versión
con `sort -V`), no el primero que aparezca:

1. `AMIGA_BIN_PATH`, si apunta a un candidato válido.
2. Extensiones de Cursor `bartmanabyss.amiga-debug-*`.
3. Extensiones de VS Code `bartmanabyss.amiga-debug-*`.
4. Si no encuentra ninguno, los ejecutables `m68k-amiga-elf-*` del `PATH`.

El resolver compara las versiones GCC de todos los candidatos encontrados y elige la más nueva;
`AMIGA_BIN_PATH` permite añadir explícitamente una ubicación, pero una copia con GCC más reciente
puede ganar. El build imprime la ruta y versión elegidas (`[build] toolchain: ... (gcc X.Y.Z)`).
El toolchain de **Windows** activo es **GCC 15.2.0**: `bin/win32/opt` del fork `vscode-amiga-debug` es el árbol oficial de upstream `BartmanAbyss/vscode-amiga-debug@6e03ed2` (portado en el commit `c19ace2`; también copiado a la extensión VS Code instalada 1.8.2). Extensiones antiguas instaladas pueden seguir en 15.1/14.2; el resolver elige la versión más nueva (`sort -V`). La caché de objetos del engine incluye la versión de GCC en la clave (`obj/engine/..._g15.2.0_v1`), así que el cambio de toolchain no mezcla objetos de 15.1 y 15.2. Contexto completo y candidatos: [`../debugging/investigaciones/toolchain-gcc-15-2-y-candidatos.md`](../debugging/investigaciones/toolchain-gcc-15-2-y-candidatos.md).

## Compilar una demo

En Windows, ejecútalos desde PowerShell invocando **Git Bash por su ruta absoluta** y configura
`AMIGA_BIN_PATH` para que el proceso Bash reciba la misma ruta Windows. No uses el comando ambiguo
`bash`: en algunas terminales resuelve a WSL (`C:\Windows\System32\bash.exe`), que no puede ejecutar
los `.exe` del toolchain Bartman y cuyo `$HOME` no contiene las extensiones de Windows.

```powershell
$env:AMIGA_BIN_PATH = "$env:USERPROFILE/Documents/programa/AI/Amiga/vscode-amiga-debug/bin/win32"
Test-Path "$env:AMIGA_BIN_PATH/opt/bin/m68k-amiga-elf-g++.exe" # debe devolver True
& 'C:\Program Files\Git\bin\bash.exe' ./tools/build/build-demo.sh demos/techniques/amiga/setup/000_toolchain_cpp23 --debug --clean
```

Los objetos del engine se comparten por configuración en `obj/engine/<CONFIG_ID>_<OPT>_fs<N>_g<GCC>_v<schema>`: una segunda demo de la misma configuración muestra `C++ ... (cache)` en las fuentes del engine. `--clean` limpia los objetos y la salida de la demo, no la caché compartida; cualquier cambio en `engine/src` o `engine/include`, o en la versión de GCC del toolchain, la invalida. Ver `docs/guides/roadmap/ROADMAP_COMPILATION.md`.

**Gate «compilar la flota»** (DT-010): compila **todas** las demos sin ejecutarlas; falla si alguna no compila (deriva de API acumulada) y deja el detalle en `out/build-all-demos/`:

```bash
bash tools/build/build-all-demos.sh -j 6      # paralelo; contador de versión atómico
```

Si el toolchain solo está en una extensión, asigna en `AMIGA_BIN_PATH` su carpeta `bin/win32`, por
ejemplo `$env:USERPROFILE/.vscode/extensions/bartmanabyss.amiga-debug-1.8.2/bin/win32`. Conserva esa
variable en la sesión al ejecutar `tools/test-regression.sh`; la regresión compila las demos mediante
los mismos scripts. Comprueba en el log la línea `[build] toolchain: ...`; debe señalar la carpeta
esperada y mostrar la versión GCC detectada.

La salida queda en:

```text
out\demos\<demo>\<demo>.elf
out\demos\<demo>\<demo>.exe
out\demos\<demo>\<demo>.map
out\demos\<demo>\<demo>.s
```

### Overrides por demo (`build.args`)

Si una demo necesita un nivel de optimizacion distinto para su **TU** sin cambiar el `CONFIG_ID` (el resto del perfil sigue igual), puede incluir un fichero `build.args` en su carpeta con una asignacion `CLAVE=valor` por linea (comentarios con `#`). Claves admitidas: `ENGINE_OPT`, `DEMO_OPT`, `C_OPT`, `DEMO_FLAGS` y `FAST_STACK`. Es el analogo de `run.args` para el build. Caso de uso: la demo 212 fija `DEMO_OPT=-O2` por un bug de codegen de gcc 15 m68k a `-O1` (ver `docs/debugging/investigaciones/pump-timer-o1-codegen.md`).

> **Sin BOM**: guardar `build.args`/`run.args` **sin BOM UTF-8** (p. ej. con el editor del repo o `printf`, no `Set-Content -Encoding utf8` de PowerShell 5.1). Un BOM hacía que la **primera** clave se leyese como `\ufeffDEMO_FLAGS` y se ignorase **en silencio** (dos builds «distintos», mismo binario; detectado por hash idéntico). El parser tolera el BOM desde el fix de `build-demo.sh` (2026-10), pero la norma del repo es sin BOM.

### Perfil nativo A1200/68020

Para la demo DK, `tools/build/build-demo-a1200.sh` es el preset aislado A1200: fija `TARGET_MACHINE=A1200` (`-m68020 -DK_AGA=1`) y conserva `ENGINE_OPT=-O0` como perfil seguro, mientras `DEMO_OPT=-O1` viene de `demos/nes/dk_port_xl/build.args`. El cuelgue con engine `-O1` había sido reportado antes, pero las re-pruebas limpias de la matriz histórica con GCC 15.1 llegan a READY (pendiente repetirla con el 15.2 activo); `-O2` sí se cuelga. El parámetro o condición que explique la diferencia histórica no está aislado. Evidencia y matriz de re-verificación: [`../reference/toolchain/m68k-gcc.md`](../reference/toolchain/m68k-gcc.md#5-arranque-a120068020-sensible-a-la-optimizacion-o2-falla-el-cuelgue-historico-de-o1-no-se-reproduce).

```bash
./tools/build/build-demo-a1200.sh demos/nes/dk_port_xl --release --clean
./tools/run/run-demo-a1200.sh dk_port_xl --config A1200_release \
  --settle-ms 11000 --sequence-frames 12 --sequence-interval-ms 500
```

El runner A1200 usa GDB/canal lateral **2445/2446**, un `runner.uae` propio y `RUN_DEMO_STRICT_READY=1`; no cambia el `default.uae` ni interfiere con la pareja A500 2345/2346. El modo estricto resuelve `g_eng_run_status` desde el hunk `.data` del HUNK_HEADER y no acepta coincidencias accidentales dentro de BSS. Para DK, el settle de 11 s deja que termine la transición del título antes de capturar gameplay; una espera más corta puede recoger un frame negro de transición. El test unitario del parser y del gate A500 se ejecuta con `npm run test:run-status-resolver`. El preset A500 y su optimización `-O1` siguen siendo los predeterminados.

## Compilar todas las demos (barrido)

```bash
bash ./tools/build/build-all-demos.sh            # --debug --clean, todas
bash ./tools/build/build-all-demos.sh --demo 077 # solo las que contengan "077"
bash ./tools/build/build-all-demos.sh --strict   # falla tambien por asset ausente
```

Clasifica cada demo en `OK` / `ASSET` (falta un asset generado en `out/`, p. ej. un `.raw`
de audio o un header del pipeline de tiles) / `FAIL` (rotura de código). Devuelve 1 si hay
`FAIL`; con `--strict` tambien si hay `ASSET`. Detalle en `out/tmp/build-all.log`.

La regresion puede incluir el barrido estricto con `--build-all`:

```bash
bash ./tools/test-regression.sh --build-all                 # barrido --strict y luego la regresion
bash ./tools/test-regression.sh --build-all --demo demos/techniques/amiga/playfield/101_ehb_tile_scroll_driver
```

Las demos 201 y 202 se autogeneran los assets en `src/prebuild.sh` (como la 078), asi que el
barrido limpio las deja en `OK` sin pasos manuales. Las demos de audio (072-076) siguen
dependiendo de WAVs no versionados (ver `tools/audio/README.md`) y salen `ASSET` hasta aportarlos.

## Hook de assets (`src/prebuild.sh`)

Si la demo incluye `src/prebuild.sh`, `tools/build/build-demo.sh` lo ejecuta **antes de compilar** (con cwd = raíz del repo). Es el gancho para regenerar assets derivados de forma reproducible, por ejemplo un blob UAF-R que luego se incbina:

```text
demos/techniques/amiga/3d/078_math3d_solid/src/prebuild.sh
  -> node dist/tools/assets/uaf-pack.js out/assets/uaf/cube.uafr --mesh
```

Así el flujo `exportador -> incbin -> runtime` se reconstruye en cada build sin pasos manuales.

## Analizar una demo

```bash
bash ./tools/analyze/analyze-demo.sh demos/techniques/amiga/setup/000_toolchain_cpp23
```

Esta primera version comprueba que existen los artefactos y que el mapa contiene
simbolos basicos de arranque. Si ya existe una captura en `out/run/<demo>`, tambien
ejecuta un analisis visual automatico de la imagen.

## Ejecutar una demo

```bash
bash ./tools/run/run-demo.sh demos/techniques/amiga/setup/000_toolchain_cpp23
```

El runner:

- copia la demo a un directorio temporal como `dh1:a.exe`;
- genera una configuracion WinUAE temporal basada en `config\mcp-amiga-c-debug.uae`;
- fuerza opciones anti-captura del raton para que WinUAE no atrape el puntero
  del sistema durante pruebas automatizadas;
- desactiva `warp` por defecto para que las demos que esperan VBlank se vean a
  ritmo real y permitan juzgar suavidad de scroll/animación;
- escribe un `startup-sequence` temporal;
- resuelve el emulador en este orden: `WINUAE_GDB_DIR` → **nuestro** `../WinUAE-DBG/bin` (el fork
  con canal lateral y parches GDB) → la extension `bartmanabyss.amiga-debug-*` (su WinUAE stock).
  Asi **actualizar la extension no nos cambia el emulador** por el stock de Bartman (la extension
  sigue usandose para `bin/dh0` y la config). **El emulador se lanza con `cwd` = su propio `bin/`**:
  en `-portable` lee de ahi su `winuae.ini`, y cambiar ese `cwd` (p. ej. con `WINUAE_CWD` a un dir de
  scratch) le da otra configuracion y **rompe las demos** (medido). Efecto colateral: el conector
  escribe su `default.uae` en ese `bin/` (inocuo: el runner pasa `-f <config>`);
- lanza `winuae-gdb.exe`;
- conecta al servidor GDB de WinUAE-DBG;
- continua la ejecucion tras el `debugging_trigger`;
- intenta conectar al canal lateral de WinUAE-DBG en `127.0.0.1:2346`;
- si la demo expone `g_eng_run_status`, espera `READY` leyendo memoria por el
  canal lateral sin detener el 68000;
- si el canal no esta disponible, deja constancia en `run-report.json` y usa el
  timeout de compatibilidad;
- guarda una captura PNG con el monitor de WinUAE;
- cierra el emulador y restaura el `startup-sequence` anterior.

**Los `.uae` (runner incluido) van SIN BOM**: un BOM UTF-8 al principio de un `.uae` tumba a WinUAE en el arranque (BEX `0xC0000409`, sin ventana ni log; medido 2026-10 al crear a mano un runner con `Set-Content` de PowerShell). No editar runners con cmdlets de PowerShell (`Set-Content`/`Out-File` anaden BOM y CRLF): usar las herramientas del agente o `sed -i`, y si se usa PowerShell, `[System.IO.File]::WriteAllText` con `UTF8Encoding($false)`.

La captura queda en:

```text
out\run\<demo>\screenshot.png
out\run\<demo>\run-report.json
```

## Telemetria de ejecucion

Las demos modernas definen un simbolo global `g_eng_run_status` con magia
`ENGR`. El runner resuelve su dirección desde el `.map`, consulta las secciones
runtime que expone WinUAE-DBG por el canal lateral y espera estados cortos:

- `InitStarted`: la demo entro en `init`.
- `Ready`: la demo instalo sus recursos y ya esta renderizando frames.
- `Failed`: la demo fallo de forma controlada y deja un código `detail`.

Esto evita usar capturas como única senal de vida. Las capturas siguen siendo la
evidencia visual final, pero el runner ya sabe si el programa llego a READY antes
de pedir la imagen. Además, una lectura solo se acepta si el magic y la versión coinciden **y** el estado pertenece a `RunState`; una copia accidental del magic con `state=0xF000` se descarta y la dirección se vuelve a resolver en el siguiente sondeo, en vez de provocar un timeout falso.

Opciones utiles:

```bash
bash ./tools/run/run-demo.sh demos/techniques/amiga/copper/030_ehb_palette_zones \
  --side-channel-timeout-ms 10000 --side-channel-port 2346
```

Para observar una demo manualmente sin que el runner cierre WinUAE al terminar la
captura:

```bash
bash ./tools/run/run-demo.sh demos/techniques/amiga/playfield/101_ehb_tile_scroll_driver --keep-running
```

Tambien hay un lanzador con menu **interactivo** para uso humano:

```bash
bash ./tools/run/demo-menu.sh
```

Desde el menu se elige la demo y la accion (compilar, lanzar a ritmo real, analizar
capturas, canal lateral, regresion) y se puede dejar WinUAE abierto para depuracion.
Por defecto no usa warp. Para automatizar, invoca directamente los wrappers
(`tools/build/build-demo.sh`, `tools/run/run-demo.sh`, `tools/analyze/analyze-demo.sh`)
sin pasar por el menu.

`--warp` existe solo como opcion explicita para pruebas de rendimiento bruto o
diagnostico. No se usa por defecto porque acelera los VBlank del emulador y puede
hacer que una animación correcta parezca demasiado rapida.

La demo `040_palette_cycle_effect` usa ademas `run-report.json` como evidencia:
su analizador comprueba que `g_eng_run_status.detail` contiene la marca
`0x04xxxxxx` y una fase de ciclo distinta de cero.

### Convencion de `detail` (telemetria de juego)

Ademas del código de estado, `detail` (u32) transporta telemetria que el runner decodifica
sin conocer la demo. La única parte que el runner interpreta de forma general es **`cameraX`
en los bits 16-23** (`detail >>> 16 & 0xff`); el resto de campos son de la demo:

| bits | campo | uso |
|---|---|---|
| 24-31 | base / marca | identifica el tipo de estado (p. ej. `0x11` en la 101, `0x04` en la 040) |
| 16-23 | `cameraX` | posición horizontal de camara (0-255) del ultimo `update`; **lo lee el runner** |
| 8-15 | `cameraY` | posición vertical (0-255), si la demo la publica |
| 4-7 | flags / trabajos | p. ej. `tile_jobs` o `prefetch_flags` |
| 0-3 | verificacion | bits de checks propios de la demo |

Con `cameraX` el runner captura **frame-exacto** por telemetria (congela la CPU, lee el run
status y reanuda; no depende del tiempo real):

- `--sequence-camera-x a,b,c` captura un frame por cada valor de `cameraX`.
- `--sequence-fine-x a,b,c` hace lo mismo con `cameraX & 15` (fine scroll 0..15).
- `--sequence-step-frames N [--sequence-step-start-fine F]` captura **N frames consecutivos**
  (1 frame entre capturas) usando el breakpoint de `eng_debug_ready_probe`, que las demos
  llaman una vez por frame desde `probe_when_ready`: al congelar la CPU en cada impacto, el
  run status y la imagen quedan en el MISMO frame (sin la latencia del polling de los modos
  anteriores). Con `--sequence-step-start-fine F` se alinea la captura a ese `fine scroll`
  (p. ej. `2`) para evitar el cruce de word (`15 -> 0`) de cada 16 frames.
  **Aviso (DT-035):** en este entorno el modo por paso puede servir **vídeo congelado** (frames consecutivos idénticos aunque la demo avance: los contadores lo desmienten). Para gates visuales de demos **animadas** usar `--sequence-frames N --sequence-interval-ms T` (CPU viva: el vídeo se refresca); el modo por paso queda para depuración puntual.
- `--sequence-frames N --sequence-interval-ms T` captura **N frames** a intervalos de pared con la **CPU viva** (sin breakpoint): es el modo fiable para validar movimiento por visión (ver DT-035).
- Con la CPU detenida en el probe, el canal lateral no puede servir `screenshot` hasta reanudar: el runner usa el monitor GDB directamente (evita 3 s de espera por frame) y una corrida sin ninguna opción de secuencia borra `sequence/` antes de empezar para no reutilizar capturas rancias.
- `--hide bpl,spr,blt,cop` captura con **canales de render apagados** (escena simplificada para
  el análisis con visión; procedimiento en `DEMO_VISUAL_DEBUG.md` §6.4.2) **sin recompilar la
  demo**: parchea por canal lateral el `MOVE DMACON` *dentro* de las copperlist en Chip (la lista
  lo re-escribe cada frame, así que un `poke` al registro `$dff096` no persiste; el parche
  sustituye el `SET` por un `CLEAR` y conserva el `BPLCON3` de cabecera). `bpl` = planos
  (RASTER), `spr` = sprites, `blt` = blitter, `cop` = copper (congela la lista: «freeze frame»).
  Ojo: apagar RASTER quita **todos** los planos; si el contenido de la capa se alimenta por
  cobre/línea (p. ej. la 218), puede quitar más de lo que se pretende y conviene recortar una
  zona limpia del frame en su lugar.

Las capturas se guardan en `out/run/<demo>/sequence` como `frame_NNN_cameraXNN.png` /
`frame_NNN_fineXNN.png`. Que la demo publique su scroll fino en `cameraX` es lo que habilita
esta via (ejemplo: `210_copper_blitter` escribe `detail = (fine << 16) | 0x1FFF`).

Para consultar una instancia viva manualmente:

```bash
bash ./tools/debug/winuae-side-channel.sh state
bash ./tools/debug/winuae-side-channel.sh regs
bash ./tools/debug/winuae-side-channel.sh mem 0xdff000 32
```

## Automatizar el raton emulado

Para mover el raton del Amiga sin usar ni capturar el raton fisico de Windows:

```bash
bash ./tools/run/run-demo.sh demos/techniques/amiga/setup/000_toolchain_cpp23 \
  --wait-ms 3000 --mouse-from 32,40 --mouse-to 280,170 --mouse-click
```

La herramienta envia comandos `input mouse abs` e `input mouse button` por el
monitor de WinUAE-DBG. El camino integrado en el runner es el recomendado para
regresiones; el script `tools/input/mouse-path.sh` (`--from`, `--to`, `--control`
lineal/quadratic/cubic, `--click`, `--drag`) queda disponible para sesiones donde ya
haya un servidor GDB aceptando conexiones. Ver `docs/emulation/MOUSE_AUTOMATION.md`.

**Rutas naturales para probar la UI sin intervención** (`--mouse-route`): waypoints separados por `;`, un tramo curvo por par (arco perpendicular que alterna de signo), aceleración/desaceleración ease-in-out, pausa (`--mouse-dwell-ms`) y click opcional en cada llegada (`--mouse-click-waypoints`). La lectura de contadores (`--read-debugperiph counters`) ocurre **después** de inyectar la entrada, así que el estado de la UI refleja los clicks:

```bash
bash ./tools/run/run-demo.sh demos/features/ui/amiga/306_hud_crpg \
  --settle-ms 5000 --mouse-route "48,219;132,223;212,223" \
  --mouse-click-waypoints --read-debugperiph counters
```

Ajustes: `--mouse-arc 0.18` (curvatura), `--mouse-ease inout|linear`, `--mouse-steps-per-segment 24`, `--mouse-step-delay-ms 16`, `--mouse-button 0|1`. El modo antiguo (`--mouse-from/--mouse-to` con `--mouse-control`, `--mouse-drag`, `--mouse-click`) sigue disponible.

## Watchdog de heartbeat (`--watchdog`)

`run-demo` puede armar el watchdog del canal lateral después de READY. Sin `--watchdog-address`, vigila `g_eng_run_status.frame` (offset 8): si deja de avanzar durante N campos, marca `watchdog_timeout` y devuelve exit 1. `ENG_RUN_WATCHDOG=1` activa el mismo watchdog para scripts que invocan `run-demo`; `tools/test-on-target.sh` lo activa por defecto (opt-out `--no-watchdog`), `tools/test-regression.sh --watchdog` lo activa en barridos normales y `tools/debug/measure-fps.mjs --watchdog` lo arma y devuelve exit 4 si dispara.

```bash
./tools/run/run-demo.sh games/500_caverna \
  --watchdog --watchdog-timeout-frames 300
```

Opciones:

- `--watchdog`: activa el watchdog sobre el frame de `g_eng_run_status`.
- `--watchdog-address 0x...`: vigila una dirección concreta (4 bytes).
- `--watchdog-timeout-frames N`: campos sin cambio antes de disparar (def. 600).
- `--watchdog-mode latch|pause`: solo aviso o parada en GDB (si hay cliente).
- `--hard-timeout-ms N`: timeout externo del proceso; aborta aunque WinUAE no responda.

El estado aparece en `run-report.json` (`watchdog.status`) y en el canal lateral (`state.watchdog` / `watchdog status`); `status all` devuelve `watchdogs`.

## Protect/cheat de memoria durante el run (`--protect`, WinUAE-DBG v2.1)

El runner aplica reglas `monitor protect` (bloquear escrituras o forzar valor)
tras alcanzar READY, antes de las capturas. Sintaxis (repetible):

```bash
./tools/run/run-demo.sh demos/techniques/amiga/playfield/101_ehb_tile_scroll_driver \
  --protect g_eng_run_status,set:0x5,8 \
  --protect 0x40000,block,16
```

- `target`: simbolo del `.map` (se reloca a dirección runtime via canal lateral)
  o dirección hex `0x...`.
- `mode`: `block` (impide escrituras) o `set:0xVALUE` (fuerza el valor).
- `size`: 8|16|32 (default 16).

Las reglas aplicadas quedan en `out/run/<demo>/run-report.json` (`protects[]`
con `runtimeAddr` y `reply` del emulador). Requiere el build **x86** de
WinUAE-DBG (el x64 tiene un problema preexistente de handshake GDB).

## Analizar una captura

```bash
bash ./tools/analyze/analyze-screenshot.sh out/run/000_toolchain_cpp23/screenshot.png
```

El analizador actual verifica dimensiones y presencia de los colores de overlay
esperados por la demo 000. Las siguientes demos tendran analizadores mas especificos
para paletas, sprites, scroll y profiler.

Si una demo define:

```text
demos/<demo>/analyze-screenshot.sh
```

`analyze-demo.sh` usa ese analizador especifico en lugar del generico. Esto permite
que demos close-to-the-metal, como una prueba de Copper a pantalla completa, validen
la imagen por criterios propios.

**Aviso (2026-10, DT-023/DT-035): en este entorno el refresco de vídeo se congela a tramos.** Las capturas (`--screenshot` y la secuencia por paso) pueden devolver **frames viejos** (un objeto "ausente" o una pantalla "congelada" con el framebuffer correcto). Consecuencias prácticas: (a) para **medir** fps usar la **telemetría por contador** (`--read-debugperiph counters` con el `fps10` de la demo), no el número leído de un PNG; (b) para **verificar render** añadir un **auto-chequeo de memoria** en la demo (leer los bitplanes y exponer un contador, patrón `cut_bad` de la 302 — regla 25 del procedimiento) o mirar la ventana visible; (c) el `measure-fps.mjs` (que arranca su propia instancia) es **poco fiable** aquí: reintenta o usa la vía del contador.

## Regresion completa

```bash
bash ./tools/test-regression.sh
```

La regresion descubre las carpetas dentro de `demos`, y para cada una ejecuta:

1. build;
2. run/captura;
3. analisis.

Si la demo incluye `analyze-sequence.sh`, tambien ejecuta esa comprobacion y el
informe muestra una columna `Sequence`.

Para validación determinista por pixel en secuencias (sin IA visual), ver:

```text
docs/testing/PIXEL_FRAME_ASSERTIONS.md
```

Ese documento define contratos por ROI/frame y checks como
`shifted_region_match`, `equal_region` y `forbidden_color_ratio` para decidir
`pass/fail` con razon explicita.

Uso rapido sobre la demo 101:

```bash
bash ./tools/test-regression.sh --demo demos/techniques/amiga/playfield/101_ehb_tile_scroll_driver \
  --pixel-assert --require-pixel-assert-ok
```

El informe de regresion incluye columna `PixelAssert`.

Para ejecutar tambien la bateria sintetica (casos positivos/negativos) antes de
la regresion de demos:

```bash
bash ./tools/test-regression.sh \
  --demo demos/techniques/amiga/playfield/101_ehb_tile_scroll_driver \
  --pixel-assert --require-pixel-assert-ok --pixel-assert-selftest
```

El informe queda en:

```text
out\regression\<timestamp>\regression-report.md
out\regression\<timestamp>\regression-report.json
```

Opciones utiles:

```bash
bash ./tools/test-regression.sh --skip-run
bash ./tools/test-regression.sh --demo demos/techniques/amiga/setup/000_toolchain_cpp23
bash ./tools/test-regression.sh --release-build
bash ./tools/test-regression.sh --keep-going
bash ./tools/test-regression.sh --warp
```

`--warp` en regresion es util para ciclos internos rapidos de la IA. Para observar
suavidad o depurar visualmente, usa el menu o `run-demo.sh` sin `--warp`.

## Herramientas locales requeridas

- Windows + Git Bash + Node.js son obligatorios para el flujo de ejecución automatizada (`tools/run/run-demo.sh` → `dist/tools/run/run-demo.js`).
- **NO usar WSL** para este proyecto: el entorno operativo es **Windows nativo**. Todo comando que invoque `node`, `g++`/el toolchain Amiga, WinUAE o el runner debe ejecutarse con los binarios de Windows (p. ej. `C:\Program Files\nodejs\node.exe`, el `.exe` de la extensión Bartman), no con el `bash` de WSL (que mangla rutas y rompe `cc1plus`/lanzamiento de WinUAE). Si un script necesita bash en Windows, usar Git Bash, nunca WSL. Usar rutas Windows (`C:\...`, `out\run\...`) o montajes `/mnt/c` solo para lectura.
- El toolchain Amiga se elige por **versión de gcc más moderna** entre `AMIGA_BIN_PATH` y las extensiones de Cursor/VS Code `bartmanabyss.amiga-debug-*`; a día de hoy el fork local y la extensión VS Code instalada usan **GCC 15.2.0** (árbol oficial de upstream `6e03ed2`, fork commit `c19ace2`; ver `docs/reference/toolchain/m68k-gcc.md`).
- `tools/run/run-demo.ts` importa dinámicamente `../mcp-winuae-emu/dist/winuae-connection.js` desde el repositorio hermano; si falta, el runner falla antes de abrir WinUAE.
- **Python + OpenCV (opcional)** para la capa determinista de análisis visual de parpadeo (`tools/vision-review/temporal-detect.py`): `pip install opencv-python numpy`. Si no está, `flicker-check.mjs` avisa y usa el fallback de rejilla de luminancia; el resto del pipeline no depende de Python. La `tools/vision-review/PROMPTS.md` detalla el flujo híbrido (determinista → visión).

## Reglas del runner/emulador

- `run-demo` configura WinUAE con `warp=false` por defecto. Usar `--warp` solo para throughput/diagnóstico rápido, no para evaluar suavidad visual.
- Las demos modernas deben exponer `g_eng_run_status`; el runner espera `READY` por canal lateral en `127.0.0.1:2346` y falla rápido si no llega.
- El fallback por timeout es opt-in (`--allow-timeout-fallback`) y es para diagnóstico.
- Las capturas de secuencia se limpian antes de cada ejecución (`out/run/<demo>/sequence`) para no mezclar frames antiguos.
- Orden de verificación por defecto: `build -> run -> analyze`; `analyze-demo.sh` espera `.exe/.elf/.map` y valida `out/run/<demo>/screenshot.png` si existe. `tools/test-regression.sh` impone ese orden por demo y ejecuta `analyze-sequence.sh` automáticamente cuando existe.
- La regresión usa build estilo debug por defecto (`--debug` interno). Usar `--release` solo cuando se necesite comportamiento de optimización release.
- Varias instancias de WinUAE a la vez: puertos propios, no matar ajenas y limpiar las propias; ver [debug-winuae-v2-guide.md](../debugging/system/debug-winuae-v2-guide.md) §1.3.
