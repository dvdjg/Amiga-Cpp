## Qué hace

Demo 228: **parallax de dos capas DPF 3+3** (320×256, 16 colores por campo + 16 de sprites) para A500/OCS conducida por el **host D de escenario** `eng::run_stage_game` (`ScrollStageHost`). El juego declara dos `BackgroundLayer` (fondo lento con `parallax_shift=1` y primer plano 1:1) y aporta el motor DPF (`eng::TilemapWorld` con `XlimitedScene`) mediante el hook `stage_begin_dpf`; `PF2` (paisaje) avanza 1 px cada 2 frames (`dpf.parallax_x`) y `PF1` (islas, cristales, aves, columnas) avanza 1 px/frame. Los tiles, mapas y la paleta son **assets propios** generados por `assets/gen-art.mjs` en `src/prebuild.sh` (`out/assets/228_parallax_stage/art.h`), sin reutilizar arte de 700.

## Qué pretende demostrar

Que la intención portable de capa con parallax y el contrato D de escenario encajan con un motor DPF real del engine sin que el juego toque Copper, planos ni `FramePlan`: `run_stage_game` conduce audio de juego, entrada, overlay de host y la capa registrada; el motor DPF compone doble campo con scroll fino por `BPLCON1`, doble buffer de Copper y `DPF` activo (`BPLCON0=0x6600`, 6 planos) a 50 Hz. También valida que los perfiles de assets propios (tiles 16×16 en tablas `glyph×variant×row×plane`, mapas toroidales, paleta DPF) son suficientes para una demo atractiva y medible.

## Elementos en pantalla

- **PF2 (fondo lento, colores 8..15 vía índices 1..7)**: cielo en bandas azul profundo/azul/teal con estrellas y nubes, cordillera morada, colinas y bosque verdes, mar con oleaje y playa de arena con motas; el paisaje se repite cada 1024 px (mapa toroidal 64×16 tiles).
- **PF1 (primer plano rápido, color 0 transparente)**: islas flotantes de roca con borde cyan, cristales azules facetados, aves blancas en V, nubes violetas, columnas de piedra con capitel dorado, plantas y antorchas en la línea de suelo.
- **Overlay de host**: nombre `PARALLAX DPF 3+3`, número 228, versión, contador de frames y fps (compuesto por WinUAE/host, no consume DMA).

## Evolución temporal

La cámara avanza 1 px/frame de forma continua (`cam_x++`), con `PF1` a 1:1 y `PF2` a 0.5 px/frame: las columnas y cristales del primer plano pasan el doble de rápido que la cordillera y el mar. El motor repite el ciclo toroidal del mapa de 64 tiles (1024 px) sin salto visible; `BPL1..6PT` alternan entre los dos buffers y `BPLCON1` cambia cada frame con el desplazamiento fino. El juego mantiene sincronizadas sus dos `BackgroundLayer` (`scroll_x = cam_x`) para que `surface()` y el plan portable reflejen la cámara. La secuencia validada muestra el desplazamiento y la desaparición limpia de los objetos por el borde izquierdo.
