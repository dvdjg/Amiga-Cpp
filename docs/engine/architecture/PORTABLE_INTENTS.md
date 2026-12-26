# Intenciones portables y resolución por máquina

Modelo para que un juego pida **efectos y capacidades de alto nivel** sin conocer el chipset y para que cada backend los materialice con su técnica (o con una aproximación equivalente). El objetivo es que el código de juego sea el mismo en Amiga, Atari ST, Mega Drive, Neo Geo o un backend de test, salvo módulos opcionales de plataforma; nunca que el juego nombre Copper, Blitter, DPF, VDP, CRAM o registros.

## 1. Principios

- **El juego declara intención, no mecanismo.** Pide «degradado de fondo», «pulso de paleta», «capa de fondo con scroll X», «flash al golpear»; el core decide si usa cambios de paleta por línea, un plano de fondo con scroll fino, sprites, tiles o CPU.
- **La ausencia de una capacidad no rompe la compilación ni el juego.** El core consulta las capacidades del frontend y aplica la mejor implementación disponible; si no existe, usa un fallback declarado (más simple o visualmente distinto) y lo reporta.
- **El contrato D no contiene tipos de chipset.** `eng::BackgroundGradient`, `pulse_palette`, futuras intenciones de capa/parallax y `FrameEffects` viven en dominio (`eng/graphics`, `eng/api`); `CopperIntent`, `BlitterJob`, `PatchHandle` o registros son vocabulario interno de la capa de composición/backend.
- **El modelo de juego no presupone framebuffer.** Los juegos 2D de este engine se expresan como escena retenida + lista de display (tiles, sprites, paleta, bandas raster); un backend con framebuffer lineal (Amiga, ST, host) la rasteriza en bitmaps y otro sin framebuffer (Neo Geo: fix layer, sprites, CRAM) la traduce a tiles/sprites/paleta por línea. Las primitivas D (`fill_box`, `sprite`, `background_gradient`, ...) se mapean a esa escena, no a píxeles de un buffer obligatorio.
- **Las particularidades de plataforma son opt-in y visibles.** Un juego puede tener un módulo `platform_<maquina>` que use una capacidad extendida (p. ej. Copper/DPF en Amiga, scanline IRQ en ST, HBlank/CRAM en Mega Drive, sprites por línea en Neo Geo), pero la escena y la lógica compartidas no cambian; se aísla tras una capacidad consultable o un `namespace` específico, nunca con `#ifdef` disperso por la lógica.

## 2. Capas

```text
  Juego (escena/lógica D, compartida)
        │  pide efectos portables: gradientes, pulsos, capas con scroll, flashes...
        ▼
  Contrato D (game_api.hpp: GameDisplay, App, Screen, efectos de dominio)
        │  datos puros, sin heap, sin nombres de chipset
        ▼
  Core de efectos / composición (resuelve intención → plan de display portable)
        │  capacidades del target + presupuesto + prioridades + fallback
        ├── Amiga (OCS/AGA): paleta por línea/raster, scroll fino, DPF, BOB/Blitter, sprites HW
        ├── Atari ST: paleta por raster/CPU, scroll Shifter, blitter STE o CPU
        ├── Mega Drive: VDP planos A/B, sprites, CRAM por línea, DMA
        ├── Neo Geo: LSPC fix layer/sprites, paleta por línea/IRQ, sin framebuffer
        └── Host/test: backend simulado (valida tipos/ciclo de vida; no píxeles)
```

## 3. Contrato de una intención

Cada intención portable es un valor pequeño, sin ownership ni heap, con semántica de dominio:

| Intención | Campos de dominio | Semántica | Fallback si el frontend no puede |
|---|---|---|---|
| `BackgroundGradient` | `top`, `bottom` (líneas de pantalla), `colors` (paradas RGB444) | Degradado vertical del índice de paleta 0 (fondo); el core decide bandas vs por línea | Bandas de color por CPU/Blitter o un color plano del promedio |
| `pulse_palette(first,count,peak,frames)` | rango de índices, color pico, duración | Flash/fade temporal de un rango de paleta y vuelta al color base | Redibujar con color alternativo o ignorar el pulso (sin error) |
| `BackgroundLayer` / `Parallax` (diseño) | vista de tiles/bitmap, `scroll_x/y`, velocidad, prioridad, clip | Capa de fondo que puede desplazarse por hardware o por copia de columnas | Redibujar la capa por CPU o recortar/desplazar en la composición |
| `FrameEffects` (diseño) | lista de efectos por frame: fase de gradiente, barras, tinte, scroll de banda | Efectos que cambian cada frame; el core los aplica con parcheo/registro o los recalcula | Recalcular paleta/posiciones por CPU en cada frame |

Reglas: las líneas y regiones se expresan en píxeles/líneas de pantalla del display declarado; los colores son RGB444 de paleta; las intenciones son idempotentes por frame (declarar dos veces el mismo efecto no duplica trabajo); los efectos con orden se resuelven por prioridad y ámbito (banda/línea/registro) en el core, no en el juego.

## 4. Capacidades, prioridad y degradación

El frontend declara un perfil de capacidades (`display_caps`/`effect_caps`: paleta por línea, scroll de capa, sprites HW, número de colores, sin framebuffer, etc.). El core resuelve cada intención con una política explícita:

1. **Exacta** si la máquina puede hacerla a coste aceptable dentro del presupuesto del frame (Amiga: cambios de paleta por línea con Copper; scroll de fondo con DPF/scroll fino).
2. **Aproximada** si no cabe o no existe: menos bandas de gradiente, scroll por paso de 8/16 px, parpadeo/flash por tick, partículas reducidas.
3. **Omisión segura** si el backend no tiene forma razonable: se registra en telemetría (`effects_degraded`) y el juego sigue siendo válido.

El juego puede consultar el resultado (`app.effect_caps()` o el reporte de presupuesto) solo para decisiones de calidad opcionales (p. ej. más o menos partículas); nunca para saber qué registro usar.

## 5. Frontends sin framebuffer (Neo Geo y similares)

En Neo Geo el display es una lista de tiles (fix layer) y sprites con paletas de 16 colores por línea, no un bitmap de 320×256 que se reescribe por frame. El core no debe exponer «píxel» como sustrato obligatorio:

- La escena del juego se conserva como **lista de display retenida** (celdas de tile, actores sprite, entradas de paleta, bandas de paleta de fondo).
- Las primitivas D (`fill_box`, `sprite`, `background_gradient`) se traducen a esa lista; en Neo Geo un `fill_box` es un rango de celdas de fix layer o sprites de color sólido, y un `BackgroundGradient` es una secuencia de cambios de paleta/CRAM por banda o línea.
- Las intenciones de «scroll de capa» mueven el origen de la capa en la lista (VDP/Shifter/Copper/scroll de tiles), no un offset de un playfield bitmap.
- Los efectos que en Amiga usan parcheo de copperlist se resuelven en Neo Geo con interrupciones/escrituras de paleta por línea o con tiles prerenderizados; el juego declara el mismo efecto.

## 6. Particularidades por plataforma

- **Amiga:** Copper para paletas por línea/barras/splits; Blitter para BOBs/fills; DPF + `BPLCON1`/scroll de tiles para fondos; sprites HW. Todo detrás de la capa de composición; `GameDisplay::intents` sigue siendo escape interno de demos, no D.
- **Atari ST:** Shifter con scroll de pantalla y paleta por raster/CPU; sin Copper/Blitter en ST base: los gradientes se vuelven bandas CPU y las partículas/BOBs se dibujan por CPU o blitter STE si existe.
- **Mega Drive:** VDP con planos de tiles/sprites y CRAM; los efectos de paleta se aplican por línea (HBlank/DMA) y las capas con scroll por plano.
- **Neo Geo:** LSPC con fix layer + sprites + paletas por línea; sin framebuffer, la lista de display es la representación primaria.

## 7. Estado y pasos

- **Implementado:** `BackgroundGradient` en `GameDisplay::gradients` (el core lo traduce a `PaletteLine` en Amiga vía `add_background_gradients`; `BackgroundGradient` definido en `graphics/palette.hpp`), `App::pulse_palette` (aplica en VBlank con `set_color` del backend; el juego no ve registros), y `scene-regions` como gate de invariantes.
- **Siguiente:** `FrameEffects` por frame (fase de gradiente/barras/tinte con parcheo o recálculo), `BackgroundLayer`/`Parallax` con scroll portable, y los backends ST/Mega Drive/Neo Geo traduciendo las mismas intenciones (con tests host de la resolución de capacidades y degradación).
- **Regla de oro:** si una capacidad nueva no se puede expresar como intención portable con fallback, no se añade a D; se queda en el módulo de plataforma correspondiente.
