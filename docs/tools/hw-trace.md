# `hw-trace.mjs`: traza de hardware por frame (WinUAE-DBG)

Herramienta de `tools/debug/hw-trace.mjs` que arranca una demo/juego en WinUAE-DBG con su `runner.uae` y la build `out/demos/...`, espera `READY` y captura por frame los registros custom vivos (`$DFF000-$DFF1FE`) y el CRC32 del framebuffer activo, en NDJSON. Sirve de evidencia reproducible para los gates de display portable (F5 del [ROADMAP_DISPLAY_PORTABLE.md](../guides/roadmap/ROADMAP_DISPLAY_PORTABLE.md)) y para comparar trazas entre commits.

## Uso

```bash
node tools/debug/hw-trace.mjs <demo> [CONFIG] [opciones]
```

Por defecto `CONFIG` es `A500_debug`. El tool copia la build compilada a `out/run/<demo>/<config>/dh1/a.exe`, lanza WinUAE con `out/run/<demo>/<config>/runner.uae`, elige un par de puertos GDB/lateral libre si los de entorno están ocupados y cierra el emulador al terminar (instancia propia y desechable). Si falta `runner.uae`, ejecuta una vez `bash tools/run/run-demo.sh <demo> --config <cfg> --wait-ms 500`.

| Opción | Efecto |
|---|---|
| `--frames N` | Muestras a capturar (def. 8). |
| `--baseline N` | Muestras antes de `--disable` (def. 2). |
| `--out <ruta>` | NDJSON de salida (def. `out/tmp/hw-trace/<demo>-<config>.ndjson`). |
| `--port N` / `--gdb-port N` | Puertos del canal lateral y GDB (si se fijan y están ocupados, falla con aviso). |
| `--delay-ms N` | Espera tras `READY` antes de la primera muestra (def. 250). |
| `--interval-ms N` | Pausa extra tras cambiar de frame (def. 0). |
| `--disable bpl,spr,blt,cop` | Apaga canales de render (`render <chans> off`, lock `takeover`) entre `--baseline` y `--baseline + --disabled-frames`; los restaura al terminar. |
| `--disabled-frames N` | Muestras con canales apagados (def. 2). |
| `--poke-reg <reg\|offset> <valor>` | Escribe un registro custom de 16 bits antes de la muestra `--poke-at` (def. 1) y lo restaura antes de `N+2`. |
| `--poke-at N` | Índice (0-based) de la muestra tras la que se aplica el poke (realmente antes de capturarla; def. 1). |
| `--expect-change REG` | Sale con código 3 si `REG` no toma al menos dos valores distintos en la traza. |
| `--watch <addr> <r\|w\|rw> <src>` | Fija un watchpoint con origen (`cpu`, `copper`, `blitter`, `dma`…) vía monitor GDB, espera el primer impacto (`--watch-timeout-ms`, def. 3000) y registra `watch last`; luego lo limpia. |
| `--compare <ndjson>` | Compara con una traza previa: valores de registro y CRC por índice de muestra. |
| `--no-crc` | Omite el CRC del framebuffer (solo registros). |
| `--raw` | Añade `customHex` (510 bytes de `$DFF000-$DFF1FE`) por muestra. |
| `--json` | Imprime el resumen JSON completo como última línea. |

## Salida NDJSON

Una cabecera y una línea por muestra:

```json
{"kind":"header","tool":"hw-trace","demo":"227_platform_nav_level","config":"A500_release","port":2455,"runStatusAddress":"0x00c43b62","registers":["VPOSR","VHPOSR","..."],"exeBytes":...}
{"kind":"sample","seq":0,"atMs":...,"state":3,"frame":34,"frameAfter":40,"regs":{"BPLCON0":8704,"BPLCON1":0,"DMACON":929,"BPL1PTL":47488,"...":0},"fbCrc":"0x1ba71161","fbBytes":21504,"fbPlanes":2,"fbLayout":"interleaved","fbBase":"0x0000b980"}
```

Los registros capturados incluyen `VPOSR`/`VHPOSR`, `INTENAR`/`INTREQR`, `COP1LC`, `COPCON`, `DIWSTRT`/`DIWSTOP`, `DDFSTRT`/`DDFSTOP`, `DMACON`, `CLXCON`, `INTENA`, `ADKCON`, `BPL1..6PT`, `BPLCON0..3`, `BPL1MOD`/`BPL2MOD`, `SPR0PT`, `COLOR00` y `COLOR31`. El resumen (`--json`) añade `registerChanges` (registros con más de un valor en la traza), `fbCrc.unique`, `disable`, `poke`, `watch`, `compare` y `changedRegisters`.

## Origen de los datos

- **Registros custom vivos**: una lectura `mem 0xdff000 510` por muestra por el canal lateral (el último word de `$1FE` no es legible; los registros usados acaban en `COLOR31`). El stub refresca la instantánea de `save_custom()` al empezar cada `m`/`mem` (`WinUAE-DBG/od-win32/barto_gdbserver.cpp:908-926`); la corrección del fork está compilada en `../WinUAE-DBG/bin/winuae-gdb.exe` (ver [docs/debugging/hw-trace.md](../debugging/hw-trace.md)). Con un binario antiguo los valores saldrían congelados y habría que usar `profile 1`.
- **CRC del framebuffer**: se calcula con lecturas de RAM del canal lateral (`mem`, sin cache) usando los punteros/módulos del frame capturado. `fbLayout` distingue `interleaved` (planos de cada fila contiguos desde `BPL1PT`, `BPL1MOD`/`BPL2MOD` > 0 o punteros a distancia `rowBytes`), `planar` (un bloque por plano) y `single`; el ancho de fila sale de `DDFSTRT`/`DDFSTOP` (40 B en 320 lores, ×2 en hires) y el alto es 256 líneas.
- **Deshabilitar canales**: `render <bpl,spr,blt,cop> off/on` del canal lateral (lock `takeover`). En la traza se refleja en `DMACON` (medido en 700: `0x3c3` → `0x2c3` → `0x3c3` al apagar/encender `bpl`) y en `disable.statusBefore/statusDuring/statusAfter`.
- **Watchpoints con origen**: monitor GDB `watch <addr> <r|w|rw> size=16 src=<origen>` y `watch last`; el texto devuelto trae `addr`, `rwi`, `src`, `val` y `pc`. Es útil para distinguir quién escribe un registro o memoria (CPU, Copper, Blitter, DMA).

### `--poke-reg`

El canal lateral escribe los registros custom de 16 bits por **palabras** (`wput`, `WinUAE-DBG/od-win32/barto_gdbserver.cpp:1673-1692`), no byte a byte: cualquier valor de 16 bits llega exacto y la restauración (`rollback` interno con `poke` del valor original) también es exacta. Requiere el fork recompilado; con un binario anterior `bput` replicaba el byte y solo funcionaban valores con bytes iguales (`0x0202`). En registros que el Copper o el juego reescriben en cada VBlank (paleta con `FrameEffects`, `BPLCON1`/`BPLCON2`, `ADKCON` con música) el valor poked se pierde antes de la siguiente captura; `BPL6PTH` (con 5 planos activos) y `COPCON` son estables en 700. La instancia la lanza y cierra `hw-trace`, así que el poke es para provocar/detectar el cambio en la traza, no para dejar el emulador modificado.

## Recetas

Traza de una demo existente y comparación entre commits:

```bash
node tools/debug/hw-trace.mjs 227_platform_nav_level A500_release --frames 4 \
  --out out/tmp/hw-trace/227-baseline.ndjson
node tools/debug/hw-trace.mjs 227_platform_nav_level A500_release --frames 4 \
  --out out/tmp/hw-trace/227-cambio.ndjson --compare out/tmp/hw-trace/227-baseline.ndjson
```

Gate de cambio de registro provocado y apagado de bitplanes en 700:

```bash
node tools/debug/hw-trace.mjs 700_arkanoid A500_release --frames 6 --delay-ms 300 \
  --disable bpl --poke-reg BPL6PTH 0x1234 --expect-change BPL6PTH \
  --out out/tmp/hw-trace/700-gate.ndjson --json
```

Watchpoint con origen (primer impacto en `INTREQ` escrito por CPU):

```bash
node tools/debug/hw-trace.mjs 700_arkanoid A500_release --frames 2 --delay-ms 300 \
  --watch 0xdff09c w cpu --watch-timeout-ms 2500
```

La evidencia de F5 y el hallazgo de la cache de `save_custom()` están en [docs/debugging/hw-trace.md](../debugging/hw-trace.md).
