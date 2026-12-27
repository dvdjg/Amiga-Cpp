# tools/audio — muestras para el mixer

Herramientas host (TypeScript; se compilan a `dist/` con `npm run build`) que convierten audio
real o sintético en los `.raw` de **8 bits con signo** que el mixer del engine incrusta por
`incbin` (hunk de Chip RAM).

| herramienta | qué hace |
|---|---|
| `gen-wave.ts` | genera una onda sintética (`sine`/`square`/…) en `.raw` + `.wav` |
| `gen-melody.mjs` | sintetiza una melodía de dominio público (Oda a la Alegría) en `.raw` para el streaming (demo 278) |
| `pack-auzx.mjs` | `.raw` → contenedor **AUZX** con Fibonacci Delta (port Node de `host-tools/pack-pcm`; sin C++/Python) |
| `prep-sample.ts` | WAV PCM (8/16 bit, mono/estéreo) → `.raw` 8-bit con signo: remuestrea, normaliza al pico y divide por `voices` (para sumar sin desbordar) |
| `sample-converter.ts` | convierte un `.raw` entre layouts de voces |
| `raw-to-header.ts` | `.raw` → cabecera C++ con el array de bytes |
| `wave.ts` | utilidades de WAV compartidas |
| `capture-winuae-loopback.py` | captura por loopback WASAPI el audio que reproduce WinUAE (PCM 16 bits, 48 kHz) mientras corre un comando; requiere `pip install soundcard` |
| `analyze-waveform.py` | analiza un WAV: nivel, saturación, silencios/huecos, FFT, tonalidad/encaje diatónico, afinación, tempo y —con `--score`— acierto de las notas esperadas y ataques en rejilla (ver `docs/tools/waveform-analysis.md`) |
| `compose-mod.mjs` | compositor procedural de `.mod` (9 estilos en `compose/profiles.json`: nintendo/reggae/rock50/baroque/classical/andalusian/chinese/german_folk/american_folk; `--key`, `--bpm`, `--meter`, `--rhythm`, `--complexity`, `--mood`, `--seed`) + `.score.json` y `.ir.json` (representación intermedia) compatibles con `analyze-waveform.py`; reglas de cadencia, conducción de voces y variación (ver `docs/tools/procedural-music.md`) |
| `test-compose.py` | pruebas automáticas del compositor sin emulador: validación estructural, contraste partitura↔.mod con parser propio, render de referencia a WAV y análisis de audio + métricas musicales (`--quick` para 5 casos) |
| `test-compose-emu.sh` | prueba opt-in de extremo a extremo en WinUAE: sustituye temporalmente el tema de 700 por cada estilo, mide con `analyze-audio.sh` y restaura el tema original |

## Comandos

```bash
npm run build   # compila tools/ a dist/ (tsc -p tsconfig.json)

node dist/tools/audio/gen-wave.js    <sine|square|...> <freq> <rate> <segundos> <salida> [amplitud] [voces]
node dist/tools/audio/prep-sample.js <in.wav> <out.raw> [rate=11025] [voices=4] [peak=120]
node dist/tools/audio/raw-to-header.js <in.raw> <out.h> <nombre>
```

`gen-wave` aplica el contrato del `SfxMixer`: con `voces` escala el pico a `floor(127/voces)`, rellena la muestra a múltiplo de 4 B y aborta si no se cumple.

La salida de los pipelines del repo va **siempre a `out/`** (gitignored); nunca a `assets/`.

## Assets que consumen las demos

Cada `.raw` debe existir en `out/assets/audio/` **antes** de compilar la demo (si falta,
`tools/build/build-all-demos.sh` la marca `ASSET`):

| `.raw` | demo(s) | parámetros |
|---|---|---|
| `alien.raw` | 072 | tasa ≈44.3 kHz (`kAudPeriod = 80`), 1 voz |
| `alien_11k.raw` | 073 | 11025 Hz (remuestreo 44100→11025), 1 voz |
| `kick_mix.raw` | 074, 076 | 11025 Hz, 4 voces |
| `snare_mix.raw` | 074, 076 | 11025 Hz, 4 voces |
| `hihat_mix.raw` | 074, 076 | 11025 Hz, 4 voces |
| `claps_mix.raw` | 074, 076 | 11025 Hz, 4 voces |

Ejemplo (percusión del mixer):

```bash
node dist/tools/audio/prep-sample.js samples/kick.wav  out/assets/audio/kick_mix.raw  11025 4 120
node dist/tools/audio/prep-sample.js samples/snare.wav out/assets/audio/snare_mix.raw 11025 4 120
node dist/tools/audio/prep-sample.js samples/hihat.wav out/assets/audio/hihat_mix.raw 11025 4 120
node dist/tools/audio/prep-sample.js samples/claps.wav out/assets/audio/claps_mix.raw 11025 4 120
```

Los parámetros por asset están **inferidos de las constantes de cada demo** (`kAudPeriod`/`kSampleRate`);
el repo no guarda el comando exacto con que se generó cada `.raw`.

## Los WAV de entrada NO están en el repositorio

Los ficheros fuente (p. ej. `alien.wav` y las muestras de percusión) **no** están versionados:
la media no entra en git. Para que un checkout limpio pueda compilar y ejercitar el mixer sin
ellos, hay un generador **reproducible de assets sintéticos**:

```bash
tools/audio/gen-demo-assets.sh     # genera los 6 .raw de out/assets/audio/ con gen-wave
```

Basta para compilar y probar el mixer (el sonido exacto no se versiona). Si faltan los `.raw`,
`tools/build/build-all-demos.sh` clasifica esas demos como `ASSET` (no `FAIL`). Con WAVs reales
equivalentes, usar `prep-sample` (ejemplo de percusión arriba).
