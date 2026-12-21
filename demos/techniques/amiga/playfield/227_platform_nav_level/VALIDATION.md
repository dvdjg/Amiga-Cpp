# Validación — 227 nivel G1.1 con colisión, interacción y flujo

## Build y ejecución

```bash
bash tools/build/build-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release
bash tools/run/run-demo.sh demos/techniques/amiga/playfield/227_platform_nav_level --release --settle-ms 1500 --sequence-frames 4 --sequence-interval-ms 500 --screenshot out/check227.png
node tools/debug/measure-fps.mjs 227_platform_nav_level A500_release
```

Build OK; `run-demo` termina en `ok` con READY (`detail=0x22700`).

## Rendimiento

```text
[fps] 227_platform_nav_level/A500_release | emulado=49.57 fps | host=49.53 fps | 143094 ciclos/frame (1.009 campos/frame) | por ventana=49.5/49.9/49.9/49.1/49.5/49.5/49.5/49.5 | detail=0x22700
```

`HostHud` usa `tick` cada frame y `draw` cada 16 frames. Sin trabajos de Blitter; DMA de 2 planos + 4 entidades HW (7 placements) y Copper.

## Cobertura funcional

- Colisión del jugador con suelo/bloque sólido, one-way, plataforma móvil y límites `320x208`; `HOST-524` cubre `move_kinematic_axes`, `OneWayTileQuery`, `MovingPlatform` y jinete.
- Interacción: bloques rompibles (`TileFlag::Breakable`) golpeados desde abajo desaparecen de flags, colisión y bitmap; monedas recogibles limpian su tile y actualizan el contador. Captura tardía (`F361`) confirma `BRK 1` y bloques/estado coherentes.
- Navegación: dos enemigos comparten el campo de flujo de `build_flow` hacia `(17,11)` y avanzan con `index_at_pixel`/`flow_target`/`flow_next`; `HOST-535` cubre `build_flow`, `flow_next`, `TileNavGrid::find_path`, margen de agente y flags.
- Arte con `HwSpriteWriter<4>` (jugador y enemigos) y `<2>` (plataforma).

## Revisión visual

- Captura y secuencia de 4 frames: cielo estrellado, suelo/bloque sólido, dos one-way cian, escaleras, pinchos, monedas, dos bloques rompibles amarillos, barra móvil y dos enemigos visibles; jugador sobre el nivel y HUD `227 PLATFORM NAV LEVEL V1.0.xxxx | F... fps | COINS x/4 BRK y FLOW 2E HAZ=...`.
- Captura tardía a 7 s confirma progreso (`BRK 1`, enemigos desplazados hacia la meta, jugador saltando).
- `vision-final` (Ollama) revisa la secuencia de 4 frames; se revisa además zoom 2x.

## Control manual y modo automático

- `poll_input` sobre joystick puerto 0: izquierda/derecha y fuego/arriba (flanco) toman control 150 frames; se neutralizan left+right y up+down simultáneos (lectura idle del puerto). HUD muestra `MAN` o `AUTO`.
- Política automática: salto -10 con gravedad 1, cadencia 28 frames apoyado y al chocar. Captura a 7 s: `AUTO COINS 2/4 BRK 0`; captura a 12 s: `COINS 2/4`; el jugador automático no garantiza romper ambos bloques ni recoger las 4 monedas (con joystick sí es controlable).
- Medida tras control: **49,38 fps / 143660 ciclos/frame**.

## SFX y presupuesto de voces

- `SfxMixer::init()` tras `takeover_copper`; muestras cuadradas en Chip (256 B moneda, 512 B rotura); `set_master_volume(48)`.
- `trigger_sfx()` limita a 2 voces de juego activas; si ambas están ocupadas roba por turnos la más antigua; cuenta disparos (`m_sfx_played`).
- Captura tardía a 9 s: `AUTO C2/4 B0 SFX0/2 N2` — HUD completo sin truncar, dos monedas y dos SFX disparados (`SfxMixer::play` devolvió canal).
- **Contador de mezcla verificable (`MX`):** `SfxMixer::reset_counter()` tras `init`; el HUD muestra `m_sfx.counter()`. Capturas: a F129 `C2/4 B0 SFX0/2 N2 MX130`; a F401 `C2/4 B0 SFX0/2 N2 MX403`. El contador de interrupciones del mixer avanza con el tiempo y `N2` confirma que las dos recogidas dispararon SFX (`play()` devolvió canal).
- Medida con audio: **49,13 fps / 144389 ciclos/frame**. No hay captura WAV/audio en el harness; la prueba es el contador `MX` + canales devueltos, no una verificación auditiva.

## Pendiente conocido

Nivel fijo sin scroll; HUD de juego con `eng::hud` aún no integrado (solo HUD de host); sin bloques power-up; el jugador automático no siempre rompe ambos bloques ni recoge todas las monedas. SFX integrado con presupuesto de 2 voces; salida audible no verificada aquí. Ollama/VLM no respondió en esta pasada (timeout); `VISION.md` es de una pasada anterior.
