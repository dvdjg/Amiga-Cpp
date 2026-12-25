# Audio de juego — guía completa

Este documento reúne cómo se maneja el audio en el engine para un videojuego:
la arquitectura por capas, la API orientada a juego (`GameAudio`), cómo funciona
el mixing y la música, y —lo más práctico— cómo generar músicas y sonidos desde
herramientas externas para que sean eficientes en este sistema.

Los detalles del mixer de Photon están en [AUDIO_MIXER.md](AUDIO_MIXER.md) y los
reproductores de música en [MUSIC_PLAYER.md](MUSIC_PLAYER.md); aquí se integra
todo desde el punto de vista del juego.

## 1. Arquitectura en tres capas

```
┌──────────────────────────────────────────────────────────────┐
│  Juego                                                        │
│   audio.play(kSfxDisparo, frame);  audio.play_music(mod, ...);│
├──────────────────────────────────────────────────────────────┤
│  Capa de juego (eng/audio/game_audio.hpp)                     │
│   SampleBank  ·  política de voces  ·  ducking                │
│   (sfx_bank.hpp: puro, host-testable)                         │
├──────────────────────────────────────────────────────────────┤
│  Backend (eng/audio/audio_system.hpp + platform)              │
│   SfxMixer (Audio Mixer 3.7) · PtPlayer / P61Player           │
│   → escribe Paula (AUDx/DMACON) y gestiona interrupciones     │
└──────────────────────────────────────────────────────────────┘
```

- **Capa de juego**: `GameAudio` + `SampleBank` (registras sonidos por `id` y
  los disparas con `play(id)`). No hay punteros crudos ni canales a la vista.
- **Capa de backend**: `SfxMixer` (mezcla software de efectos) y los reproductores
  de música (ptplayer/P61). Viven sobre el hardware Amiga.
- **Reparto de canales**: el mixer de SFX usa `AUD0`; la música usa `AUD1..AUD3`
  (configurable). Así pueden sonar a la vez sin pisarse. El reparto exacto lo fija el
  **modo de audio** (`AudioMode`, §7), no el juego.

## 2. API de juego (`GameAudio`)

```cpp
eng::audio::GameAudio audio;

// El audio lo posee el backend; el GameAudio (capa de juego) se enlaza a él.
audio.attach(backend.audio());

// 1) Registrar sonidos en el banco (id + metadato de política).
audio.bank().add(kSfxDisparo, { disparo_data, /*prio*/2, /*max_inst*/3, /*cooldown*/4, /*duck*/false });
audio.bank().add(kSfxExplosion, { explosion_data, 3, 2, 10, true }); // ducking
audio.set_group_budget(kGrupoArmas, 4); // las armas comparten 4 voces

// 2) Arrancar.
backend.audio_init();                       // o audio.init(backend.memory())
audio.play_music(modulo, eng::audio::MusicFormat::Protracker);
audio.set_music_volume(40);      // volumen de música en reposo
audio.set_duck_volume(12);       // volumen de música cuando hay ducking
audio.set_music_channel_mask(0x0E); // silencia AUD0 (mixer) y deja AUD1..AUD3 (Protracker)

// 3) Por frame.
audio.play(kSfxDisparo, frame);  // aplica cooldown + límite + grupo + prioridad
audio.update(frame);             // poda voces acabadas + aplica ducking
audio.update_music();            // avanza música (solo P61; Protracker es por CIA)
```

**Política por sonido** (`SfxDef`):

| Campo | Significado |
|---|---|
| `priority` | Mayor gana una voz ocupada (el mixer roba la voz de menor prioridad). |
| `max_instances` | Instancias simultáneas máximas de ese sonido (0 = sin límite). |
| `cooldown_frames` | Frames mínimos entre dos disparos del mismo sonido (evita spam). |
| `group` | Grupo (0 = ninguno); los sonidos del mismo grupo comparten un presupuesto de voces (`set_group_budget`). |
| `duck_music` | Si `true`, baja la música (`duck_volume`) mientras suena. |

`play()` devuelve el canal (>=0) o -1 si se rechazó (cooldown/límite/sin voz libre).

## Estado vigente (2026-12-23): audio de juego en la fachada `App`

- **`App::audio_init()`** arranca el `AudioSystem` del backend (mixer + reproductores) tras el takeover; el juego no llama a `AudioSystem::init`. **`App::play_music(nombre)`/`stop_music()`** resuelven el asset (`kind:"music"`) y detectan formato (P61/Protracker); el `App` avanza la música frame-driven en `on_vblank`. **`App::define_sfx(nombre, SfxSpec)`** registra por nombre la muestra del manifiesto (`kind:"sample"`) con su política (prioridad, máximo de instancias, cooldown, ducking) en el `SampleBank` del `GameAudio` del backend; **`App::play_sfx(nombre, priority)`** aplica esa política (y cae a reproducción directa si el nombre no se declaró). El `App` llama a `GameAudio::update()` una vez por frame (poda voces acabadas + ducking). `GameAudio` se enlaza por pereza al `AudioSystem` al primer uso.
- **Consumidor de referencia**: `games/500_caverna` usa música P61 (`theme`) y tres SFX (`jump`, `shot`, `hit`) por nombre; `src/audio-gate.sh` compila con auto-fire y exige READY con detalle `0xca000002` (música sonando + `mixer counter > 0` + ≥2 SFX aceptados por `play_sfx`). El build por defecto lleva audio; `-DCAVERNA_NO_AUDIO=1` lo desactiva.
- **Buffers de plugins del mixer**: son estáticos BSS (960 B, no DMA) para que el audio no exija Fast/Slow en máquinas sin expansión; solo el buffer de salida (Chip, ~672 B) se reserva con `MemoryManager`. Ver `AUDIO_MIXER.md`.
- **OctaMED/AHX**: fuera del cierre A500; el camino de juego soporta P61 y Protracker (detección por cabecera). `OctaMEDPlayer` sigue siendo opt-in `ENG_AUDIO_OCTAMED` (+ `MusicFormat::OctaMED`); sin ese define `play_music` lo rechaza (no hay fallback silencioso).
- **Medición**: el coste del mixer en WinUAE debe leerse con la advertencia de `AUDIO_MIXER.md` §Rendimiento (el emulador infla el handler de IRQ; la referencia de Photon es ~3,7 % en A500). En la medición 2026-12-23 de `500_caverna` con audio activo por defecto el emulado da **49,65 fps / 143 810 ciclos/frame / 1,014 campos/frame** (PASS; `audio-gate.sh` PASS) tras espaciar el `draw` del HUD de host (DT-052). La **sonda CIA-B `CAVERNA_CIA_PROBE`** (`os::ticks_now()`, CIA-B Timer A) mide en ticks de invitado: trabajo update+render **2 992/10 691 ticks** (medio/máx) con audio frente a **2 717/10 033** sin audio (audio = ~275 ticks ≈ 2,75 k ciclos ≈ 1,9 % del campo de media) y bloque HUD **4 666** ticks máximo (`HostHud::draw` cada 128 frames; el overlay de host es latencia UaeLib del emulador, no coste del Amiga). El emulador es de confianza para el cierre y no se exige un A500 físico.

**Registro por nombre.** El banco también indexa por nombre: `audio.bank().add("boom", {muestra, ...})` (el nombre es una vista no propietaria: literal o tabla del manifiesto) y `audio.play("boom", frame)`. `Assets::sample(name)` entrega la muestra tipada (`AudioSample`) del manifiesto, y `Assets::add_sample` exige longitud múltiplo de 4 B (contrato del mixer). El id numérico sigue disponible para telemetría y para código que prefiera índices.

La parte pura (`SampleBank` + `allow_trigger`) está validada por el test host
HOST-008; la orquestación con hardware, por la demo `062_game_audio`.

## 3. Cómo funciona el mixing (resumen)

El `SfxMixer` envuelve el **Audio Mixer 3.7 de Photon**: un *software mixer* que
mezcla hasta 4 muestras en **un solo canal de Paula** (hasta 16 con `MIXER_MULTI`).

- Mezcla en la **interrupción de audio** (nivel 4), no en VBLK: el ritmo lo marca
  el reloj de Paula, así no hay deriva con el vídeo.
- **Muestras preprocesadas**: amplitud reducida a ±128/nº de voces (p. ej. ±32
  para 4 voces) para poder **sumar sin comprobar overflow** → rápido (~3,7 % de
  CPU en A500 a 11 kHz).
- Las muestras **fuente pueden vivir en cualquier RAM** (FastRAM incluida); solo
  el buffer de salida (~0,5-8 KB) va en Chip RAM. El paralelismo es el inherente
  al Amiga: la CPU mezcla mientras el Blitter/Copper hacen su trabajo por DMA.
- Si una muestra fuente viene de `AssetCache`, el juego conserva una `AssetLease` mientras el SFX
  puede seguir leyéndola: el mixer accede a la fuente desde CPU, por lo que no requiere Chip ni una
  lease DMA; `AudioSystem::play_sfx_asset` mantiene el owner hasta que la voz termina.
- `play_sfx_asset` acepta solo voces finitas (`LoopMode::Once`): `tick_frame` observa la actividad
  una vez por VBlank y libera la lease al terminar. Una voz en bucle necesita un `stop_sfx` explícito
  antes de permitir el reemplazo/desalojo del asset. La demo 281 cubre teardown rechazado mientras
  la voz está activa y liberación tras su fin natural.

Es un mixer **de configuración fija** (voces, frecuencia, canal se fijan en
`support/audio_mixer/mixer_config.i`), no un algoritmo adaptativo. La estrategia
"mixing en interrupción + muestras en FastRAM + buffer pequeño en Chip" ya está
resuelta en esa configuración.

**Contrato de memoria (tipado).** El buffer de salida que Paula lee por DMA **debe** ser
Chip: `SfxMixer` lo reserva con `MemBank<Chip>::reserve<MixerBufferTag>` y **falla en `init`
si no cabe** (sin fallback a otro banco). Los buffers de plugins (desactivados; el mixer espera
punteros no nulos) **no** son DMA y van a **Fast→Slow** (`fast_or_slow`). Las **muestras fuente**
pueden estar en cualquier RAM: van como `Span<const u8>` (la CPU las re-muestrea a registros, no
son DMA). Es el reparto de `MEMORY_OWNERSHIP.md` §"Bancos y contratos": **salida = Chip obligatorio;
fuentes y scratch de CPU = `Any`**. Recuerda: no se puede "mezclar en Fast y copiar el resultado a
Chip" con este mixer — el único buffer es el de DMA.

## 4. Cómo funciona la música (resumen)

- **Protracker (.mod)**: `PtPlayer` (Frank Wille). Se instala una interrupción
  CIA-B para el tempo; no requiere `update()` por frame. `set_music_channel_mask`
  reserva canales para el mixer.
- **P61 (.p61)**: `P61Player` (Photon/Scoopex). Frame-driven: llamar
  `update_music()` una vez por frame.
- **AHX (.ahx)**: pendiente (necesita el blob del replayer + libc).
- **OctaMED (8 canales SW)**: playroutine de KONEY (`octamed_playroutines_amiga`) para pantallas de
  presentación: usa los **4 canales HW** con mezcla software de 8 voces. Modo `TitleOctaMED` (§7).
  Estado y plan en [MUSIC_PLAYER.md](MUSIC_PLAYER.md).

## 5. Generar música desde herramientas externas

La música es un **módulo de tracker** incrustado en la demo/juego (por `incbin`).

### Protracker (.mod) — recomendado

1. Compón en un tracker compatible con Protracker (OpenMPT, MilkyTracker o el
   ProTracker original). **4 canales**, 31 muestras máximo.
2. Exporta como **.mod (ProTracker M.K.)**, no como .xm/.it.
3. **Reserva un canal para el SFX**: deja el canal 0 (el del mixer, `AUD0`) sin
   notas, o usa `set_music_channel_mask(0x0E)` para silenciarlo en el reproductor.
   La música efectiva irá por `AUD1..AUD3`.

> **Semántica de la máscara**: bit a 1 = canal audible, bit a 0 = canal silenciado
> (bit 0 = `AUD0` ... bit 3 = `AUD3`). `0x0E` silencia `AUD0` y mantiene `AUD1..AUD3`;
> `0x02` deja sonar solo `AUD1`.
4. Incrusta el `.mod` (el `incbin` de `support/`) y pásalo como
   `MusicModule { Span(module, len) }`.

> **¡Ojo con el formato de nota del ptplayer!** No es el estándar M.K.: el
> período de 12 bits va en `byte0` (bits 11-8, nibble bajo) + `byte1` (bits 7-0),
> y la muestra en `byte2` (nibble alto) + el efecto en `byte2` (nibble bajo).
> Para una nota de período `P` con la muestra 1:
>   `byte0 = P >> 8`, `byte1 = P & 0xFF`, `byte2 = 0x10`, `byte3 = 0`.
> Si se usa la codificación M.K. estándar (período repartido en 3 nibbles) el
> reproductor lee un período erróneo y suena un **tono fijo**. Las demos 060-063
> generan el `.mod` con esta codificación (`write_note`).

> **Límite de tesitura (3 octavas)**: `mt_PeriodTable` cubre solo `C-1..B-3`
> (períodos `856..113`). Una nota más aguda (período menor que 113, p. ej. C-4=107)
> queda fuera de la tabla y el reproductor la clava en B-3 (113) en vez de sonar.
> Todas las voces deben caber en ese rango; para más tesitura, transpón la pieza
> o usa un sample grabado en la octava deseada. Demo de referencia: `066_polyphony`
> (3 voces independientes en C-1..B-3).

### P61 (.p61)

1. Compón en ProTracker y conviértelo con **P61Converter (P61con)** a `.p61`.
2. Incrusta el `.p61` y reprodúcelo con `MusicFormat::P61` (recuerda
   `update_music()` por frame).

### Samples y utilidades (recursos)

Las voces del mixer se pre-renderizan en muestras 8-bit (ver `AUDIO_MIXER.md`
§"Melodías y polifonía…"). Fuentes de samples/tools:

- **AKWF FREE**: https://github.com/KristofferKarlAxelEkstrand/AKWF-FREE ·
  https://www.adventurekid.se/akrt/waveforms/adventure-kid-waveforms/
- **AmigaPal**: https://github.com/echolevel/AmigaPal
- **Amiga Music Preservation (AMP)**: https://amp.dascene.net
- **The Mod Archive**: https://modarchive.org
- **Amiga Soundtracker Sample Packs (st-xx)**:
  https://archive.org/details/AmigaSoundtrackerSamplePacksst-xx · copia local en
  `C:\Users\dvdjg\Documents\programa\Assets\Sound\Samples\st-xx`.

### Notas de mezcla música+SFX

- Arranca la música **primero** y el mixer **después** (los reproductores
  inicializan todos los canales al arrancar).
- El módulo no debe tocar el canal reservado para el mixer.
- Ajusta el volumen de la pista teniendo en cuenta que las muestras del mixer
  suenan más bajas (preprocesadas): sube el volumen de la música si hace falta.

## 6. Generar sonidos desde herramientas externas

Los SFX son **muestras PCM 8 bits con signo**, preprocesadas.

1. **Edita/genera el sonido** en un editor de audio (Audacity, un sintetizador,
   un generador de efectos). La frecuencia objetivo es **11 kHz** (el mixer usa
   `mixer_period=322`); si el editor te da otra frecuencia, **resamplea a 11 kHz**.
2. **Exporta a 8 bits con signo, PCM crudo (`.raw`)**. En Audacity: *Exportar →
   Other uncompressed files → Header: RAW, Encoding: Signed 8-bit PCM*. Un archivo
   `.wav` 8-bit también sirve si luego lo conviertes.
3. **Preprocesa** con la herramienta del proyecto (escala la amplitud y rellena):

   ```bash
   node dist/tools/audio/sample-converter.js 4 disparo.raw disparo.raw
   ```

   El `4` es el número de voces del mixer (`mixer_sw_channels`). Esto:
   - escala cada byte a **±32** (rango ±128/4) para que la suma no desborde;
   - rellena la longitud a **múltiplo de 4 bytes** (requisito del mixer).
4. Incrusta el `.raw` resultante (por `incbin` o un array) y regístralo:

   ```cpp
   audio.bank().add(kSfxDisparo, { Span(disparo_raw, disparo_len), 2, 3, 4, false });
   ```

### Requisitos exactos de las muestras (mixer estándar, 4 voces)

| Requisito | Valor |
|---|---|
| Formato | PCM 8 bits con signo |
| Frecuencia | ~11 kHz (coincidir con `mixer_period`) |
| Amplitud | **-32..+31** (para 4 voces; ±64 para 2, ±43 para 3) |
| Longitud | **múltiplo de 4 bytes** (el conversor la rellena) |

> Si no respetas la amplitud, al sumar varias voces se oyen **distorsiones
> graves** (overflow). Si no respetas la longitud, se oyen **clics/pops** al
> final. El modo *High Quality* (`MIXER_HQ_MODE=1`) evita el escalado de amplitud
> a cambio de mucha más CPU (~13 %), y sigue exigiendo el múltiplo de 4.

### Buenas prácticas

- **Normaliza antes de preprocesar**: el conversor divide; si la fuente es muy
  baja, el resultado sonará débil. Maximiza el nivel sin *clipping* primero.
- Los **bucles** deben ser múltiplo del bloque del mixer (4 bytes); para bucles
  perfectos, corta el loop al múltiplo exacto.
- Los **sonidos muy cortos** (< 1/50 s) en bucle cuestan más CPU; alárgalos o
  actívalos como `Once`.

## 7. Modos de audio y reparto de canales

Paula solo tiene **4 canales DMA**. El engine no deja que el juego reparta canales a mano: fija
**perfiles (`AudioMode`)** que reparten los 4 canales entre los backends. El juego llama a
`set_mode` y el reparto queda encapsulado.

| Modo | Canales HW | Uso |
|---|---|---|
| `Game` | 1 → Mixer (SFX), 3 → P61 (música) | jugable |
| `GameSfxOnly` | 1–4 → Mixer | sin música de tracker |
| `TitleOctaMED` | 4 HW + mezcla SW de 8 voces (OctaMED) | pantallas / menú |
| `MusicOnly` | 4 HW → música (P61/PT); **sin** SfxMixer ni IRQ de mixer | demos con música y sin SFX (ahorra ~5 fps de IRQ) |
| `Silent` | DMA de audio off | pausa total |

```cpp
enum class AudioMode : eng::u8 { Silent, Game, GameSfxOnly, TitleOctaMED, MusicOnly };

struct AudioConfig {
	AudioMode mode = AudioMode::Game;
	u16 mixer_period = 322;    ///< ~11 kHz PAL (3546895 / period)
	u8  mixer_hw_mask = 0x1;   ///< AUD0 para SFX
	u8  mixer_sw_voices = 4;
	u8  music_hw_mask = 0xE;   ///< AUD1..AUD3 para música (modo Game)
	u8  master_sfx_vol = 64, master_music_vol = 64;
	bool post_music_end_msg = true;
	bool post_underrun_msg = false;
};

// La fachada existente `AudioSystem` (eng/audio/audio_system.hpp) gana el modo y su config:
bool init(MemoryManager& memory, const AudioConfig& cfg);
void shutdown();
bool set_mode(AudioMode mode);   ///< para y reasigna canales (política: corta música/SFX)
AudioMode mode();
```

`MusicFormat` (`audio_system.hpp`) incorpora `OctaMED` junto a `P61`/`Protracker`.

`set_mode` es el **único** sitio (junto con `init`) que toca `mixer_hw_mask`/`music_hw_mask`: para
la reproducción actual, corta los canales con `vol=0` + `DMACON` y vuelve a enlazar los backends.
En modo `Game`, `GameAudio` (capa de juego, §2) sigue aplicando su política (prioridad, cooldown,
ducking) sobre el mixer; el reparto de canales es responsabilidad del modo.

```cpp
void enter_title_screen() {
	eng::audio::set_mode(eng::audio::AudioMode::TitleOctaMED);
	eng::audio::play_music(g_mus_title, eng::audio::MusicFormat::OctaMED);
}
void enter_gameplay() {
	eng::audio::set_mode(eng::audio::AudioMode::Game);
	eng::audio::play_music(g_mus_level, eng::audio::MusicFormat::P61);
}
```

### Helpers de Paula

La capa de bajo nivel (`eng::audio::paula`) encapsula los registros y las cuentas que el juego
nunca debería repetir: dirección y longitud de cada canal (`AUDnLCH/LCL/LEN/PER/VOL`), `DMACON`
con `set`/`clear`, parada ordenada por máscara y periodo a partir de la frecuencia.

```cpp
[[nodiscard]] constexpr u16 period_for_hz(u32 hz);  ///< 3546895 / hz (PAL), acotado 124..65535
void dmacon_set(u16 bits);   ///< DMACON = SETCLR | bits
void dmacon_clr(u16 bits);   ///< DMACON = bits (bit 15 = 0)
void stop_channels(u8 mask); ///< quita DMA de los canales y pone vol=0 (sin clic)
```

### Garantías del API de audio

1. **Sin solapar DMA**: `init`/`set_mode` son el único punto que reparte los canales.
2. **Samples SFX preprocesados** según `AUDIO_MIXER.md` (amplitud y múltiplo de 4); HQ opcional.
3. **Módulos de música** pensados para los canales que les toca (P61 a 3 canales) o player
   limitado por máscara.
4. **Volumen master separado** SFX/música (se escala antes de llamar al backend).
5. **Prioridad SFX** (`SfxDef::priority`) para no ahogar sonidos importantes.
6. **Silent/pausa** cortan el DMA de forma ordenada (`vol=0` + `DMACON` clear), sin clics.

## 8. Integración con el mini-SO

El audio se integra en el bucle de mensajes ([MINI_OS_MESSAGE_LOOP.md](MINI_OS_MESSAGE_LOOP.md))
sin meter un productor por buffer:

- **Música frame-driven** (P61): `tick_frame()` una vez por VBlank, antes de la lógica de frame.
- **Música por CIA** (Protracker/ptplayer): la IRQ de CIA-B la lleva; **no** se tickea en VBlank.
- **Mixer**: lleva su propia **IRQ de audio** (nivel 4); no se mezcla en VBlank.
- **Mensajes opcionales** (pocos): `MsgType::MusicEnd` (el módulo terminó, si no hay loop) y
  `MsgType::AudioUnderrun` (el mixer o un stream se quedó sin datos). No se postea nada por buffer.

```cpp
void on_vblank(ui::UiContext& ui, u32 seq, u16 missed) {
	eng::audio::tick_frame();   // P61/OctaMED; el mixer va por su IRQ
	game_update();
	ui.paint(&plan);
	render();
}
```

El **streaming de samples/música desde disquete** (carga diferida) reutiliza la E/S asíncrona del
mini-SO (`MsgType::FileDone`): se carga a Chip/Fast y luego se registra o se reproduce. Los módulos
de tracker clásicos **no** se streamean por patrones con facilidad: se carga el módulo completo a
Fast antes de `play_music`. El streaming **digital** de una grabación (con descompresión en vivo)
se detalla en [AUDIO_STREAMING.md](AUDIO_STREAMING.md).

## 9. Resumen de posibilidades y límites

| Necesidad | Cómo | Estado |
|---|---|---|
| Disparar SFX con política (cooldown/límite/prioridad) | `GameAudio::play(id, frame)` | Listo (demo 062) |
| Música + SFX simultáneos | Canales separados (AUD0 mixer, AUD1-3 música) | Listo |
| Ducking (música baja con un efecto) | `SfxDef::duck_music` | Listo |
| Volumen global / por SFX / por música | `set_master_volume`/`set_sfx_volume`/`set_music_volume` | Listo |
| Muestra en FastRAM (fuente) | Automático (solo el buffer va a Chip) | Listo |
| Mixing adaptativo en runtime | No (config fija en `mixer_config.i`) | No aplica |
| AHX | — | Pendiente |

## 10. Referencias

- [AUDIO_MIXER.md](AUDIO_MIXER.md) — requisitos y configuración del mixer de Photon.
- [MUSIC_PLAYER.md](MUSIC_PLAYER.md) — reproductores de música y plan (P61, Protracker, AHX, OctaMED).
- [AUDIO_STREAMING.md](AUDIO_STREAMING.md) — streaming digital desde disquete y descompresión.
- `support/audio_mixer/mixer_config.i` — configuración del mixer.
- `tools/audio/sample-converter.ts` — preprocesado de muestras (escala + relleno).
- Demos: `058_sfx_mixer` (SFX), `060_music_pt` (música), `061_audio_system`
  (coexistencia), `062_game_audio` (capa de juego).
