# Compositor procedural de música (`tools/audio/compose-mod.mjs`)

Genera módulos ProTracker `.mod` originales para el engine a partir de parámetros musicales, sin samples externos, y exporta una partitura `.score.json` que puede verificarse con `tools/audio/analyze-waveform.py --score`.

## Uso

```bash
node tools/audio/compose-mod.mjs --style nintendo --key Am --bpm 132 --meter 4/4 \
  --complexity 0.65 --mood lively --rhythm auto --seed 1 --out out/assets/compose/tema.mod

node tools/audio/compose-mod.mjs --list-styles
node tools/audio/compose-mod.mjs --selftest
```

Salida: `<nombre>.mod` (10–12 KB, 3 canales musicales + canal 0 reservado para efectos/F), `<nombre>.score.json` con tempo, `rowMs`, notas esperadas (`bass`, `lead`) y percusión, y `<nombre>.ir.json` con la **Representación Intermedia** (secciones, compases, acordes y eventos por voz/articulación; `--ir` cambia la ruta y `--no-ir` la omite). El `.mod` se puede usar en el manifiesto de un juego o escuchar con cualquier reproductor ProTracker/OpenMPT; para validarlo en el emulador con el gate real de forma de onda:

```bash
python tools/audio/capture-winuae-loopback.py --out out/tmp/tema.wav --seconds 30 -- \
  node tools/debug/measure-fps.mjs <demo> A500_release --duration-ms 12000
python tools/audio/analyze-waveform.py out/tmp/tema.wav \
  --score out/assets/compose/nintendo-C-44-132-s1.score.json
```

## Parámetros

| Parámetro | Valores | Efecto |
|---|---|---|
| `--style` | `nintendo`, `reggae`, `rock50`, `baroque`, `classical`, `andalusian`, `chinese`, `german_folk`, `american_folk` (alias: `nes`/`8bit`/`chiptune`, `barroco`, `clasica`/`vals`, `rock`/`rockandroll`, `reggae`/`ska`, `andaluz`/`flamenco`, `china`, `aleman`, `americano`/`folk`) | perfil declarativo en `tools/audio/compose/profiles.json` (progresión, ritmo, instrumentación, escala opcional) |
| `--key` | `C`, `Am`, `F#m`, `Bb`, `Dm`, … | tónica + modo (`m`/`min` = menor natural; barroco/clásica en menor usan menor armónica para el V; los perfiles con `scale` propia —frigio dominante, pentatónica, mixolidio— la usan) |
| `--bpm` | 32..255 | tempo; se escribe un efecto `Fxx` en la fila 0 del patrón 0 y se refleja en `rowMs = 15000 / bpm` (speed 6) |
| `--meter` | `4/4`, `3/4` | filas por compás: 16 (4/4) o 12 (3/4); en 3/4 cada patrón rompe en su fila 47 con `D00` |
| `--complexity` | 0..1 | densidad melódica (4º/8º/16º), saltos máximos, ornamentos, fills de percusión y variación de arpegio/bajo; si se omite se combina el valor del estilo con la densidad del `--mood` |
| `--mood` | `neutral`, `happy`, `lively`, `calm`, `sad`, `epic` | perfil de ánimo en `profiles.json`: multiplicador de tempo (`sad` ×0,82, `lively` ×1,22…), desplazamiento de registro (octava abajo en `calm`/`sad`) y densidad base |
| `--rhythm` | `auto`, `straight`, `swing`, `shuffle`, `syncopated`, `offbeat`, `march` | groove: `swing`/`shuffle` retrasan las corcheas a contratiempo una fila (4 px de 16avo); `syncopated` anticipa tiempos; `offbeat`/skank y `march` cambian la rejilla de melodía/bajo |
| `--seed` | entero | semilla determinista de la melodía (mismo seed + parámetros = mismo `.mod` byte a byte) |
| `--title` | texto (20 chars) | título de la cabecera del módulo |
| `--ir` / `--no-ir` | ruta / — | escribe o omite la Representación Intermedia JSON (`secciones`, `bars`, eventos por voz) |

## Estilos incluidos

| Estilo | BPM/compás por defecto | Progresión | Canales / rasgos |
|---|---|---|---|
| `nintendo` | 132, 4/4, `syncopated` | Mayor I–V–vi–IV–I–IV–V–I; menor i–VI–III–VII–i–VI–V–i | bajo triángulo 8º, melodía pulso 25%, percusión |
| `reggae` | 96, 4/4, `offbeat` | I–IV–I–V–I–vi–IV–I | bajo sincopado con huecos, skank a contratiempo (arpegio de acorde), one-drop |
| `rock50` | 150, 4/4, `shuffle` | 12 compases I–I–I–I–IV–IV–I–I–V–IV–I–I | boogie-walking en corcheas, riff pentatónico, backbeat con shuffle y fill final |
| `baroque` | 104, 4/4 | i–VI–iv–V–vi–iv–V–i / I–vi–IV–V–I–IV–V–I | bajo continuo, melodía-arpegio, contrapunto arpegiado, variación por retrogradación; sin batería |
| `classical` | 108, 3/4 | I–IV–V–I–I–vi–IV–I | bajo Alberti (root-fifth-third-fifth en 8º), melodía lírica en triángulo suave, acordes/arpegios; sin batería |
| `andalusian` | 112, 4/4, `syncopated` | i–bVII–bVI–V–i–bVII–V–i | escala **frigio dominante** (`0,1,4,5,7,8,10`), bajo sincopado, melodía pluck, percusión rock |
| `chinese` | 84, 4/4 | pentatónica mayor (grados 0..4) | escala **pentatónica** (`0,2,4,7,9`), melodía lírica suave, bajo/armonía Alberti, sin batería |
| `german_folk` | 126, 3/4 | I–IV–I–V–I–IV–V–I | vals con bajo oom-pah-pah y tercera voz de acordes en tiempos 2/3 |
| `american_folk` | 120, 4/4 | I–IV–V–I–I–IV–V–I | **mixolidio**, boom-chuck (raíz–quinta), riff pluck y backbeat |

Los datos de todos los estilos y moods viven en `tools/audio/compose/profiles.json`; el motor (`arranger.mjs`, `composer.mjs`) solo interpreta campos (`leadKind`, `bassStyle`, `drumStyle`, `harmony`, `third`, `cadence`, `variation`, `scale`, `progression`, etc.), de modo que añadir un estilo es declarar un perfil.

## Arquitectura y cómo compone

El compositor separa tres capas (conceptual y en código):

1. **IR musical** (`ir` en `composer.mjs`, exportado a `.ir.json`): metadatos (estilo, tonalidad, mood, compás, BPM, escala), secciones de 4 compases con su cadencia, y por compás el acorde (grados + notas MIDI) y los eventos de bajo/melodía/armonía/percusión con `rowInBar`, nota, muestra, tipo y articulación (`strong`/`passing`/`harmony`).
2. **Motor de reglas y perfiles** (`profiles.json` + `theory.mjs` + `arranger.mjs` + `composer.mjs`): perfiles declarativos de estilo/mood y reglas musicales.
3. **Backend de salida** (`writer.mjs` + `score`): exporta `.mod M.K.` y `.score.json` para el analizador; el IR queda disponible para futuros backends (MIDI/MusicXML/WAV).

Reglas musicales aplicadas:
- **Armonía**: progresión diatónica por grados de escala; tríadas por grados (en pentatónica 0-2-3); en menor barroco/clásico el 7º grado se eleva (menor armónica) para que el V sea mayor. Cada sección de 4 compases lleva cadencia; la última frase resuelve en la tónica y la melodía final cae en la fundamental del acorde.
- **Melodía**: motivos de 4 compases (A A B A por posición) transportados por el grado del acorde; notas de acorde en tiempos fuertes y paso/bordadura en débiles; **compensación de salto** (tras un salto ≥4 semitonos se prefiere paso contrario); límite de salto según complejidad; rango por instrumento; pequeña variación por **retrogradación** del motivo en el último compás de la segunda mitad en estilos marcados (`baroque`, `classical`, `chinese`) cuando la complejidad > 0,55.
- **Conducción de voces**: se detectan quintas/octavas paralelas entre la voz exterior (primera nota fuerte de melodía) y el bajo entre compases consecutivos y se repara la melodía probando otros grados del acorde; el test exige 0 paralelas.
- **Ritmo/métrica**: filas de 16avo (4/4) o 12avo (3/4); el bajo y la percusión usan plantillas por estilo; `swing`/`shuffle` retrasan las corcheas a contratiempo; los fills y ornamentos aparecen con complejidad alta.
- **Mood**: `--mood` ajusta tempo (multiplicador), registro (octava) y densidad/complejidad por defecto; no cambia la tonalidad.
- **Síntesis y empaquetado**: muestras propias (triángulo, pulso, pluck con caída one-shot, bombo, caja, hat) y layout `.mod M.K.` idéntico al de 700.
- **Afinación compatible con PtPlayer**: la rutina de Protracker del engine solo tiene la tabla de 36 notas C-1..B-3; cada instrumento usa un ciclo de 128 B (bajo), 64 B (pluck) o 32 B (lead/soft) para que las notas reales entren en esa tabla sin recortarse. El pluck usa ciclo 64 B para la afinación pero `loopBytes=0` (one-shot con caída). `encodeMidi()` y `noteFreq()` garantizan que la partitura exportada coincida con la frecuencia real que sonará.

## Pruebas automáticas

```bash
node tools/audio/compose-mod.mjs --selftest       # 112 casos: estructura, periodos, estilos y compases
python tools/audio/test-compose.py               # 23 casos: música + IR + render + analizador (sin emulador)
python tools/audio/test-compose.py --quick       # 5 estilos base + invariantes
bash tools/audio/test-compose-emu.sh             # opt-in: estilos base en WinUAE real
bash tools/audio/test-compose-emu.sh --styles "reggae classical"
```

- **`test-compose.py`** (rápido, sin emulador): genera `.mod`, `.score.json` y `.ir.json`, los decodifica con un parser independiente (`compose/mod_io.py`), comprueba que las celdas del `.mod` coinciden exactamente con la partitura y que el IR contiene las secciones/compases/eventos declarados, renderiza el `.mod` real a WAV con un renderizador de referencia (lazo/one-shot, volumen y periodo de Paula) y pasa el WAV por `analyze-waveform.py --score`. Valida además: cero notas fuera de escala (incluye frigio dominante, pentatónica y mixolidio), encaje en acordes (bajo ≥ 70 % por el boogie; melodía en tiempos fuertes ≥ 60 % o skank ≥ 85 %; armonía ≥ 85 %), saltos melódicos máximos, **0 quintas/octavas paralelas** entre exterior y bajo, **cadencia final en tónica**, cobertura de todos los compases, percusión/tercera voz según estilo, determinismo byte a byte con el mismo seed, variación al cambiar seed, aumento de notas con la complejidad, desplazamiento de contratiempos con `swing`, y efecto de `--mood` (tempo, densidad y registro). Informe en `out/tmp/compose-test/report.json`.
- **`test-compose-emu.sh`** (lento, opt-in): sustituye temporalmente el tema de 700 por composiciones de los estilos indicados, recompila, captura audio real de WinUAE con `analyze-audio.sh` y exige PASS; restaura el `gen-music.mjs` original y recompila 700 al terminar (también con `trap` si falla). Última pasada sobre los 9 estilos: **9/9 PASS** — pitch 90,6–100 % (nintendo 100, reggae 98,2, rock50 99,4, baroque 95,3, classical 100, andalusian 98,2, chinese 90,6, german_folk 100, american_folk 100), encaje diatónico 96–99,2 %, 0 saturación y 0 huecos.
- **`--selftest`**: valida 112 combinaciones (9 estilos × tonalidades C/Am/F#m × compases 4/4 y 3/4 × complejidad 0,2/0,9 y ritmos alternativos): cabecera `M.K.`, longitudes/offsets de muestras, patrones de 1024 B, notas solo en canales 1..3, periodos dentro de la tabla de PtPlayer, samples 1..7, efectos solo `Fxx`/`Dxx`, frecuencias y filas en rango.
- Para comprobar el sonido real, usar la captura loopback y `analyze-waveform.py --score` como en el ejemplo anterior; el analizador alinea la fila 0, comprueba cada nota esperada y mide tonalidad, saturación y huecos.

## Límites

- Cada pista musical usa 3 canales (AUD1–AUD3) para convivir con el mixer de SFX en AUD0 en `AudioMode::Game`; no hay acordes simultáneos reales salvo arpegios.
- Las muestras son síntesis propia (triángulo/pulso/ruido); no se cargan bancos orquestales (por tamaño de Chip RAM del A500 y licencias). Se pueden sustituir las muestras del array en `tools/audio/compose/synth.mjs` manteniendo el tamaño de ciclo por instrumento.
- Los estilos son plantillas deterministas con variación por semilla; no sustituyen a un compositor humano para una banda sonora larga, pero dan bucles coherentes y verificables para juegos y demos.
