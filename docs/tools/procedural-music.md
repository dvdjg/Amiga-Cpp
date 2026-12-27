# Compositor procedural de música (`tools/audio/compose-mod.mjs`)

Genera módulos ProTracker `.mod` originales para el engine a partir de parámetros musicales, sin samples externos, y exporta una partitura `.score.json` que puede verificarse con `tools/audio/analyze-waveform.py --score`.

## Uso

```bash
node tools/audio/compose-mod.mjs --style nintendo --key Am --bpm 132 --meter 4/4 \
  --complexity 0.65 --rhythm auto --seed 1 --out out/assets/compose/tema.mod

node tools/audio/compose-mod.mjs --list-styles
node tools/audio/compose-mod.mjs --selftest
```

Salida: `<nombre>.mod` (10–12 KB, 3 canales musicales + canal 0 reservado para efectos/F) y, salvo `--no-score`, `<nombre>.score.json` con tempo, `rowMs`, notas esperadas (`bass`, `lead`) y percusión. El `.mod` se puede usar en el manifiesto de un juego o escuchar con cualquier reproductor ProTracker/OpenMPT; para validarlo en el emulador con el gate real de forma de onda:

```bash
python tools/audio/capture-winuae-loopback.py --out out/tmp/tema.wav --seconds 30 -- \
  node tools/debug/measure-fps.mjs <demo> A500_release --duration-ms 12000
python tools/audio/analyze-waveform.py out/tmp/tema.wav \
  --score out/assets/compose/nintendo-C-44-132-s1.score.json
```

## Parámetros

| Parámetro | Valores | Efecto |
|---|---|---|
| `--style` | `nintendo`, `reggae`, `rock50`, `baroque`, `classical` (alias: `nes`/`8bit`/`chiptune`, `barroco`, `clasica`/`vals`, `rock`/`rockandroll`, `reggae`/`ska`) | plantilla de progresión, ritmo, instrumentación y forma |
| `--key` | `C`, `Am`, `F#m`, `Bb`, `Dm`, … | tónica + modo (`m`/`min` = menor natural; barroco/clásica en menor usan menor armónica para el V) |
| `--bpm` | 32..255 | tempo; se escribe un efecto `Fxx` en la fila 0 del patrón 0 y se refleja en `rowMs = 15000 / bpm` (speed 6) |
| `--meter` | `4/4`, `3/4` | filas por compás: 16 (4/4) o 12 (3/4); en 3/4 cada patrón rompe en su fila 47 con `D00` |
| `--complexity` | 0..1 | densidad melódica (4º/8º/16º), saltos máximos, ornamentos, fills de percusión y variación de arpegio/bajo |
| `--rhythm` | `auto`, `straight`, `swing`, `shuffle`, `syncopated`, `offbeat`, `march` | groove: `swing`/`shuffle` retrasan las corcheas a contratiempo una fila (4 px de 16avo); `syncopated` anticipa tiempos; `offbeat`/skank y `march` cambian la rejilla de melodía/bajo |
| `--seed` | entero | semilla determinista de la melodía (mismo seed + parámetros = mismo `.mod` byte a byte) |
| `--title` | texto (20 chars) | título de la cabecera del módulo |

## Estilos incluidos

| Estilo | BPM/compás por defecto | Progresión | Canales |
|---|---|---|---|
| `nintendo` | 132, 4/4, `syncopated` | Mayor I–V–vi–IV–I–IV–V–I; menor i–VI–III–VII–i–VI–iv–v | bajo triángulo 8º, melodía pulso 25%, percusión |
| `reggae` | 96, 4/4, `offbeat` | I–IV–I–V–I–vi–IV–V (i–iv–i–v–i–VI–iv–v en menor) | bajo sincopado con huecos, skank a contratiempo (arpegio de acorde), one-drop |
| `rock50` | 150, 4/4, `shuffle` | 12 compases I–I–I–I–IV–IV–I–I–V–IV–I–V | boogie-walking en corcheas, riff pentatónico, backbeat con shuffle y fill final |
| `baroque` | 104, 4/4 | i–VI–iv–V–i–iv–V–i (mayor I–vi–IV–V–I–IV–V–I) | bajo continuo, melodía-arpegio con saltos de acorde, tercera voz en contrapunto arpegiado; sin batería |
| `classical` | 108, 3/4 | I–IV–V–I–I–vi–IV–V | bajo Alberti (root-fifth-third-fifth en 8º), melodía lírica en triángulo suave, acordes/arpegios suaves; sin batería |

## Cómo compone

1. **Forma y armonía**: el estilo fija una progresión de grados de escala (0 = tónica); los acordes son tríadas diatónicas (grados d, d+2, d+4) construidas con la escala de la tonalidad. En menor barroco/clásico se eleva el 7º grado (menor armónica) para que el grado V sea mayor.
2. **Motivos**: se generan cuatro compases de motivo (A A B A por posición) con la rejilla rítmica del estilo y la complejidad. Las notas fuertes caen en notas de acorde; las débiles usan grados de paso con límite de salto (3 grados con complejidad baja, 5 con alta). El motivo se transporta por grado de acorde en cada compás, de modo que la melodía siempre encaja en la armonía.
3. **Bajo y acompañamiento**: cada estilo tiene una figura propia (bounce de 8º, línea sincopada reggae, boogie, continuo, Alberti). Los grados se ajustan a un registro compatible con el instrumento (bajo MIDI 36..59).
4. **Percusión**: un solo canal alterna bombo/caja/hi-hat sin solapes; los fills de fin de frase aparecen con complejidad alta.
5. **Síntesis y empaquetado**: se generan muestras propias (triángulo, pulso, pluck con caída, bombo, caja, hat) y se empaquetan en un `.mod` `M.K.` con layout idéntico al de `games/700_arkanoid/assets/gen-music.mjs`.
6. **Afinación compatible con PtPlayer**: la rutina de Protracker del engine solo tiene la tabla de 36 notas C-1..B-3; cada instrumento usa un ciclo de 128 B (bajo), 64 B (pluck) o 32 B (lead/soft) para que las notas reales entren en esa tabla sin recortarse. `encodeMidi()` y `noteFreq()` garantizan que la partitura exportada coincida con la frecuencia real que sonará.

## Pruebas automáticas

```bash
node tools/audio/compose-mod.mjs --selftest       # 64 casos: estructura y tabla de periodos
python tools/audio/test-compose.py               # 14 casos: música + render + analizador (sin emulador)
python tools/audio/test-compose.py --quick       # 5 estilos base + invariantes
bash tools/audio/test-compose-emu.sh             # opt-in: 5 estilos en WinUAE real
bash tools/audio/test-compose-emu.sh --styles "reggae classical"
```

- **`test-compose.py`** (rápido, sin emulador): genera `.mod` y `.score.json`, los decodifica con un parser independiente (`compose/mod_io.py`), comprueba que las celdas del `.mod` coinciden exactamente con la partitura, renderiza el `.mod` real a WAV con un renderizador de referencia (lazo/one-shot, volumen y periodo de Paula) y pasa el WAV por `analyze-waveform.py --score`. Valida además: cero notas fuera de escala, encaje en acordes (bajo ≥ 70 % por el boogie; melodía en tiempos fuertes ≥ 60 % o skank ≥ 85 %; armonía ≥ 85 %), saltos melódicos máximos, cobertura de todos los compases, percusión/tercera voz según estilo, determinismo byte a byte con el mismo seed, variación al cambiar seed, aumento de notas con la complejidad y desplazamiento de contratiempos con `swing`. Informe en `out/tmp/compose-test/report.json`.
- **`test-compose-emu.sh`** (lento, opt-in): sustituye temporalmente el tema de 700 por una composición de cada estilo (Nintendo/Am, reggae/C, rock50/E, baroque/Dm, clásica/C en 3/4), recompila, captura audio real de WinUAE con `analyze-audio.sh` y exige PASS; restaura el `gen-music.mjs` original y recompila 700 al terminar (también con `trap` si falla). Resultado de la última pasada: **5/5 PASS** — nintendo 100 % de notas (A menor, 98,3 % diatónico), reggae 100 % (C mayor, 98,1 %), rock50 99,4 % (E mayor, 94,8 %), baroque 94,3 % (D menor, 92,8 %), classical 100 % (C mayor, 98,7 %), 0 saturación y 0 huecos.
- **`--selftest`**: valida 64 combinaciones (todos los estilos × tonalidades C/Am/F#m × compases 4/4 y 3/4 × complejidad 0,2/0,9 y ritmos alternativos): cabecera `M.K.`, longitudes/offsets de muestras, patrones de 1024 B, notas solo en canales 1..3, periodos dentro de la tabla de PtPlayer, samples 1..7, efectos solo `Fxx`/`Dxx`, frecuencias y filas en rango.
- Para comprobar el sonido real, usar la captura loopback y `analyze-waveform.py --score` como en el ejemplo anterior; el analizador alinea la fila 0, comprueba cada nota esperada y mide tonalidad, saturación y huecos.

## Límites

- Cada pista musical usa 3 canales (AUD1–AUD3) para convivir con el mixer de SFX en AUD0 en `AudioMode::Game`; no hay acordes simultáneos reales salvo arpegios.
- Las muestras son síntesis propia (triángulo/pulso/ruido); no se cargan bancos orquestales (por tamaño de Chip RAM del A500 y licencias). Se pueden sustituir las muestras del array en `tools/audio/compose/synth.mjs` manteniendo el tamaño de ciclo por instrumento.
- Los estilos son plantillas deterministas con variación por semilla; no sustituyen a un compositor humano para una banda sonora larga, pero dan bucles coherentes y verificables para juegos y demos.
