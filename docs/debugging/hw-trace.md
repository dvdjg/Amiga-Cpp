# Traza de hardware por frame (`hw-trace.mjs`): hallazgos y evidencia F5

Complemento de depuración de [`tools/debug/hw-trace.mjs`](../../tools/debug/hw-trace.mjs); el uso y el esquema de salida están en [`docs/tools/hw-trace.md`](../tools/hw-trace.md).

## Hallazgo del emulador: lectura de registros custom cacheada y `poke` byte a byte

- **Síntoma observado en el fork WinUAE-DBG**: `mem 0xdff000` por el canal lateral y el paquete `m` de GDB devolvían siempre el mismo snapshot de registros custom aunque la escena cambiara (paleta, punteros de doble buffer, `DMACON` tras `render bpl off`). Además `poke` sobre un registro custom no llegaba como palabra: `custom_bput` replica el byte recibido (`WinUAE-DBG/custom.cpp:7678-7706`).
- **Causa**: `gdb_try_read_byte` inicializaba `save_custom()` una sola vez en una variable estática y servía siempre esa copia; el canal lateral (`side_channel_hex_memory`) y el paquete `m` pasaban por ahí. El canal lateral escribía con `bput` (`side_channel_write_bytes`).
- **Corrección aplicada en `WinUAE-DBG` (`../WinUAE-DBG/bin/winuae-gdb.exe` recompilado con MSBuild `Release|Win32`)**:
  - Instantánea refrescable de registros custom al empezar cada lectura: `barto_gdbserver.cpp:875-877` (estado), `:908-926` (`gdb_refresh_custom_regs()`), invalidada al inicio de `side_channel_hex_memory` (`:1663`) y del paquete `m` (`:4910`).
  - Escritura por palabra (`wput`) para direcciones custom en `side_channel_write_bytes` (`barto_gdbserver.cpp:1673-1692`), con invalidación de la instantánea.
- **Verificación**: lecturas sucesivas de `COLOR00` (`mem dff180 2`) en 700 devuelven valores distintos (`0012`, `0246`, `0012`, ...); `hw-trace --poke-reg BPL6PTH 0x1234` muestra `[0x0000, 0x1234, 0x1234, 0x0000, ...]` y restaura exactamente el valor original (también con valores asimétricos como `0x1234`). Un binario sin la corrección deja la traza con registros congelados y solo escribiría valores con bytes iguales.

## Evidencia F5 (traza reproducible y cambio provocado)

Configuración: WinUAE-DBG (`../WinUAE-DBG/bin/winuae-gdb.exe` con la corrección), `WINUAE_GDB_PORT=2395`, `WINUAE_SIDE_CHANNEL_PORT=2455`, `A500_release`.

- **227 `platform_nav_level`** (`BitmapStage`, 2 planos): `node tools/debug/hw-trace.mjs 227_platform_nav_level A500_release --frames 4 --delay-ms 500 --out out/tmp/hw-trace/227-trace.ndjson` → 4 muestras, frames 34..50, `BPLCON0=0x2200`, `DMACON=0x3a1`, `BPL1PTL` = base del campo (`0x1fb80`), `fbPlanes=2`, `fbLayout=interleaved`, `fbBytes=21504` (42 B/fila × 2 × 256), **CRC estable** (`0x9e9f0565` en las 4 muestras: mismo contenido y misma fase de doble buffer en esos frames); el registro que cambia entre muestras es `COP1LCL` (intercambio de lista Copper). Es la traza reproducible de una demo existente con CRC estable.
- **700 `arkanoid`, cambio de registro provocado + apagado de bitplanes**: `node tools/debug/hw-trace.mjs 700_arkanoid A500_release --frames 6 --delay-ms 300 --disable bpl --poke-reg BPL6PTH 0x1234 --expect-change BPL6PTH --out out/tmp/hw-trace/700-gate.ndjson --json` →
  - `DMACON`: `[963, 963, 707, 707, 963, 963]` (`0x3c3 → 0x2c3 → 0x3c3`) con `render status` `bpl:true → false → true` (`disable.atSeq=2`, `atSeqEnd=4`).
  - `BPL6PTH`: `[0, 0x1234, 0, 0, 0, 0]` (poke en `seq=1`, restauración antes de `seq=2`), `rollback=ok`, `expect-change BPL6PTH: PASS`.
  - `fbCrc.unique=3` (CRC de framebuffer por muestra: `0x5702a7f6`, `0xfd7e3ea2`, `0x264bf00e`).
  - También cambian en la traza viva `VPOSR`, `VHPOSR`, `INTREQR`, `BPL1..5PT` (doble buffer) y `COLOR00` (gradiente por FrameEffects).
- **Watchpoint con origen**: `node tools/debug/hw-trace.mjs 700_arkanoid A500_release --frames 2 --delay-ms 300 --watch 0xdff09c w cpu --watch-timeout-ms 2500` → impacto `addr=0x00dff09c rwi=w size=2 src=cpu val=0x00002000 pc=0x00c3f62e`, con `src=cpu` (quién escribe) y `pc`.
- **Comparador**: `--compare out/tmp/hw-trace/700-poke.ndjson` sobre otra ejecución de 6 muestras informa `regDiffs` (p. ej. `COP1LCH`, `BPLxPT` por fase de doble buffer) y `crcDiffs`; dos trazas del mismo commit en la misma fase son `identical: true`.

## Límites declarados

- El CRC asume 256 líneas visibles y el ancho de fila de `DDFSTRT`/`DDFSTOP`; una demo con geometría distinta de la ventana estándar (overscan, 6 planos con modo especial) queda fuera del alcance probado.
- El `fbLayout=planar` (bloques por plano con `BPL1MOD=BPL2MOD=0`) está implementado pero no ejercitado por 227/700 (ambos interleaved); queda SIN VERIFICAR en target.
- Los registros que el Copper o el juego reescriben en cada VBlank (paleta con `FrameEffects`, `BPLCON1`/`BPLCON2`, `ADKCON` con música) no conservan un poke hasta la siguiente captura; `BPL6PTH` y `COPCON` sí.
