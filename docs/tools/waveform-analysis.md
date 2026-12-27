# Análisis de forma de onda de WinUAE

Para comprobar que una demo/juego **suena de verdad a lo que se ha programado** sin depender de escucharlo a oído, el repo combina dos scripts Python: uno captura la salida real del emulador y otro la analiza y la contrasta contra una partitura esperada.

## Captura (`tools/audio/capture-winuae-loopback.py`)

Graba por loopback WASAPI el altavoz por defecto de Windows mientras corre un comando (por ejemplo `measure-fps.mjs`, que mantiene la demo en marcha). No toca el emulador ni necesita instrumentación: es exactamente la onda que sale a los altavoces.

Requisitos: Windows con el altavoz activo y `pip install soundcard` (y `numpy`).

```bash
python tools/audio/capture-winuae-loopback.py --out out/tmp/700_audio.wav --seconds 30 -- \
  node tools/debug/measure-fps.mjs 700_arkanoid A500_release --duration-ms 12000
```

El WAV resultante es PCM 16 bits estéreo a 48 kHz. Si el comando termina antes de `--seconds`, la grabación se corta 250 ms después.

## Análisis (`tools/audio/analyze-waveform.py`)

Mide siempre:

- **Nivel y silencios**: duración, pico, RMS, muestras saturadas, tramo activo, porcentaje de silencio y huecos internos (para detectar cortes/petardeo).
- **Tono y ritmo**: picos FFT por ventanas, perfil cromático, tonalidad estimada (correlación de Krumhansl), encaje diatónico, desviación media de afinación en cents y tempo estimado por autocorrelación de ataques.
- **Contraste con partitura** (`--score`): alinea el inicio del audio con la fila 0 (autodetección + búsqueda de offset ±120 ms), calcula la presencia de **cada nota esperada** (bajo, lead y pluck) mediante el pico FFT en su ventana temporal y el peso relativo frente al máximo/minoría espectral, y comprueba los ataques de percusión en la rejilla de filas. Veredicto **PASS** si acierta ≥80 % de las notas.

```bash
python tools/audio/analyze-waveform.py out/tmp/700_audio.wav \
  --score out/assets/700_arkanoid/theme.score.json \
  --json out/tmp/700_audio_report.json
```

La partitura es un JSON que genera el propio pipeline de música junto al `.mod` (`out/assets/700_arkanoid/theme.score.json` en 700: BPM, filas de 120 ms, notas con frecuencia sonante real y duración). El análisis **no** afirma que la melodía sea bonita: detecta fallos objetivos —notas que no suenan, recortadas por la tabla de periodos, tempo equivocado, silencios, saturación o afinación desplazada— que antes solo se veían escuchando.

## Caso real (700_arkanoid)

- Captura con el bug de tabla de periodos (melodía recortada a B-3) y reloj del mini-SO pisando CIA-B Timer A: **26,3 % / 32,8 % de acierto de notas → FAIL**.
- Captura tras corregir ambos: **100 %** (bajo 47/47, lead 32/32, pluck 23/23), 0 saturación, 0 huecos, afinación −15,3 cents (propia de la tabla Protracker), ataques en rejilla 93,9 % → **PASS**.

## Límites

- La grabación depende del dispositivo de audio de Windows; en una máquina sin altavoz/loopback activo falla con un error explícito.
- El análisis de tonalidad por croma es orientativo (puede confundir relativos como La menor/Do mayor); la prueba fuerte es el contraste nota a nota con `--score`.
- `soundcard` y `numpy` son dependencias del host para esta verificación, no del build Amiga.
