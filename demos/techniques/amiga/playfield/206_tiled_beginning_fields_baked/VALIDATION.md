# VALIDATION — 206_tiled_beginning_fields_baked

## Alcance

- Mapa `Beginning Fields` (40×40, 16×16) compuesto en host con `tools/tiled/compose-map.mjs` y cocido a EHB con `tools/tiled/cook-map.mjs` (perfil `ehb`, 1241 tiles, banco interleaved de 236 KB; `MapBundle` v2 abierto por `eng::Level`).
- Scroll **solo horizontal** (`AxisPolicy::Off` en Y), mapa toroidal en X, cámara 2 px/frame con inversión cada 400 frames.
- Verificado en `A500_debug` con WinUAE. **No** cubre overlays, animación de tiles en runtime, objetos como actores ni mapa vertical; eso queda para 207/208.

## Medidas

`node tools/debug/measure-fps.mjs 206_tiled_beginning_fields_baked A500_debug --json`:

```json
{"demo":"206_tiled_beginning_fields_baked","config":"A500_debug","date":"2026-10-25","commit":"b9692b26","emulatedFps":49.97,"hostFps":49.9,"cyclesPerFrame":141974,"fieldsPerFrame":1.00069,"frames":1009,"cycles":143251612,"measurementMs":20222,"detail":"0x20600000","watchdog":null,"stable":true,"quantizedFields":1,"minFps":49.54,"maxFps":50.32}
```

Regresión con flicker:

```text
== 206_tiled_beginning_fields_baked: flicker ==
Regression OK.
```

El banco Chip medido es 241 920 B (236 KB) y el display EHB 320×256×6 = 61 440 B; la arena configurada es 176 KB. El render entra en 1 campo/frame y no se observaron frames de 2 campos en la ventana medida.

## Visión (prompt canónico)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

La respuesta cruda completa está en [`src/VISION.md`](src/VISION.md). Resumen: el modelo describe una escena pixel-art rural con casa, entorno, árboles, carro y objetos; detecta movimiento gradual del carro/escena entre frames, contornos limpios, fondo intacto y HUD con FPS que pasa de 0.0 a 49.9. No reporta parpadeos, recortes ni rectángulos de color alrededor de objetos. Etiqueta la perspectiva como isométrica, pero la demo es ortogonal top-down; es una imprecisión descriptiva del modelo, no un defecto del render.

## Conclusión

En el alcance probado, el bake Tiled v2 abierto por `eng::Level` se ve coherente, el scroll horizontal es continuo y el coste release es 49,95 fps con 1,001 campos/frame. Sin verificar: overlays/animación runtime, Y, oclusión de actores e isométrico. La selección EHB está justificada por la capa de sombras y el informe `proposal.md`; el usuario puede imponer otra paleta/profundidad con `cook-map --palette/--planes`.

## Apertura `EPOL` v3 y HUD por DT-052 (2026-12-23)

- **Causa**: el `MapBundle` v3 seleccionado trae `EGMP` con **408 polígonos `EPOL`**; `eng::Level::open` rechazaba con `PolygonCapacity` porque la demo no aportaba arenas de polígonos/vértices. Arenas del llamador: `g_polygons[512]` y `g_polygon_vertices[8192]` (cubre 408 polígonos y sus vértices con holgura); sin EOBJ no hacen falta arenas de objetos.
- **HUD**: `HostHud::draw` cruzaba a UaeLib cada frame y dejaba la cadencia en 25 fps (2 campos/frame, `cuantizacion=2`). Ahora `tick` cada frame y `draw` cada 128 frames (DT-052).
- **Medida** (`measure-fps`, `A500_release`): **49,52 fps PASS**, `143 378 ciclos/frame (1,011 campos/frame)`, ventanas 49,5/49,5/49,5/49,5/49,5/49,5/49,4/49,2; `detail=0x20600000`. Repetida tras la corrección: 49,52 fps PASS. **Secuencia y visión**: `run-demo --config A500_release --sequence-frames 4 ...` READY y captura OK; `vision-final` regeneró `src/VISION.md` sobre 4 frames. El fallo de apertura anterior en `run-demo --release` era del CLI: `--release` no es opción de `run-demo` (seleccionaba la build debug/BSS antigua); con `--config A500_release` usa el binario corregido.

## Migración a `App::add_level` (2026-12-23)

- **Fachada**: 206 ya no instancia `AmigaBackend`/`Engine` ni llama `presenter.begin/frame`: declara `init/update/render(auto& app)`, registra el nivel con `app.add_level(*presenter)` y `run_demo` conduce la capa. El `LevelPresenter` (**64 392 B** tras sacar `TileAnimator`/`FramePlan` de la clase) lo posee el `App` con `app.own<Presenter>()` en RAM CPU (banco Slow, `Ref<Presenter>` en el juego); el `App` del bucle queda local (sin BSS condicional). Memoria: `112 KB` Chip + `64 KB` Slow + `8 KB` frame. Modo `VblankWait::Active`; sin `DemoPass` (el presenter conduce directamente).
- **Medida final** (`A500_release`): **49,81 fps PASS**, `144 198` ciclos/frame, `1,016` campos; ventanas 49,8/50,0/49,9/50,1/48,9/46,4/48,7/49,8 (`detail=0x20600000`). `run-demo --config A500_release` con 4 frames y `vision-final` OK. Regresión: 213 sigue con presenter local (65 224 B, no cabe en el Slow libre junto a su banco de 307 KB Chip; 42,63 fps base documentado).
