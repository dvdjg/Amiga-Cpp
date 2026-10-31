# VALIDACIÓN — 209 Beginning Fields 3bpp

## Estado

Demo funcional: Beginning Fields a **3 planos / 8 colores** con scroll flat (solo punteros), cámara Catmull-Rom 16.8, flores por ciclo de paleta y **llama animada por frames**. El fuego localizado cerca de la parada central se dibuja con cuatro siluetas de 16×16 (ventana alineada de 32×16) y color ciclado; el modelo canónico sigue describiendo el scroll como estático (falso negativo), pero la consulta dirigida a la llama da 5/5. El resto de celdas con índice 7 conservan el ciclo de paleta.

## Asset y paleta

- Fuente: `out/assets/tiled/beginning-fields-live-flowers/composed.png` (no hay TMX en el repo; se usa el compuesto existente). El bake base se usa solo para extraer la máscara real de las celdas vivas.
- `png2amiga --mode lores --depth 3 --dither floyd-steinberg --no-scale --chipset ocs` → 8 colores, PSNR 29,45 dB, S2 4,98. Atkinson: 29,29/4,53; `opt-checker`: 26,16/−12,47 (bandas). Elección: Floyd–Steinberg.
- `tools/tiled/make-3bpp-anim-map.mjs` reserva los índices 6/7 para flores/fuego y emite un mundo planar de 153.600 B. El resto de píxeles que usaban 6/7 se remapea al color más cercano de 0..5.

## Rendimiento

`node tools/debug/measure-fps.mjs 209_tiled_beginning_fields_3bpp A500_release --json`:

| Build | fps | ciclos/frame | campos/frame | Estable |
|---|---:|---:|---:|---|
| `A500_release` (6 px/frame por arco) | 49,92 | 142.102 | 1,002 | s? (min 49,64 / max 50,03) |
| `A500_demo_turbo_release` (16 px/frame) | 49,90 | 142.155 | 1,002 | sí (min 49,52 / max 50,30) |

El scroll no ejecuta blits: el coste es la reemisión de la copperlist (`compose`/`install`), el HUD de host y, cada 4 campos, la copia de 96 words de la llama (3 planos × 16 filas × 2 words). La ventana de medida sigue en 1 campo y no hay pico medible frente al baseline de solo paleta.

## Scroll 16.8

La cámara se calcula en Q8 (`catmull_q8`, puntos y retorno px<<8). El compositor convierte a píxel entero (`>> 8`) al fijar `BigBufferScroll::position`; el `BPLCON1`/`BPLxPT` lo deriva `map_flat_scroll`. Paso normal: **6 px/frame constantes** mediante tabla de longitud de arco; build `EXTRA_DEFINES=-DDEMO_TURBO`: 16 px/frame. La secuencia de 80 frames consecutivos (`--sequence-step-frames`) dio 80/80 hashes únicos; el desplazamiento es ~12 px de host por frame (~6 px Amiga) y se detiene en las paradas, donde siguen cambiando paletas y frames de llama.

## Flicker

`node tools/vision-review/flicker-highfreq.mjs --demo ... --frames 12 --config A500_release` → `bands=ok`, `candidates=24`, `max_blocks_low=996`. Las bandas alternas están descartadas; los candidatos deterministas corresponden al desplazamiento global de la cámara y a la llama, no a una alternancia de escena. No se declara `flicker-baseline.json` con 0 candidatos porque la cámara está siempre en movimiento.

## Visión

- `src/VISION.md` (prompt canónico, 5 frames): describe la escena y los datos del HUD, pero afirma que es estática; falso negativo de movimiento global.
- Evidencia objetiva: `tools/vision-review/frame-diff.mjs --sequence ...` muestra cambios de ~145.000 px por par con bbox de casi toda la pantalla y SSIM 0,39; la cámara avanza (HUD `X=100→107` en frames consecutivos).
- Consulta dirigida de paleta/dither (`ollama-desc`, frames 0/4/8): identifica casas, caminos, agua y vegetación con 8 colores y confirma el avance de cámara (`X=160→220`); no reporta bandas ni zonas ilegibles. El modelo confunde la perspectiva («ángulos»), así que se usa como filtro de sospecha, no como prueba.
- **Consulta dirigida a la llama** (`-DDEMO_FREEZE_FIRE=1`, cámara X=96/Y=360, secuencia consecutiva de 12 frames (`--sequence-step-frames 12`), cuatro frames únicos): prompt: «This is a 2x2 contact sheet showing four unique frames of the same animated object... 1) What does the object most resemble? 2) Do the four frames visibly differ and form a plausible flicker animation? 3) Are there black halos, leftover orange fragments, holes, or duplicated/ghost shapes? 4) Rate flame readability 1-5...». Respuesta cruda: `1) flame`, `2) yes`, `3) no`, `4) 5/5 — acceptable for 16x16 Amiga flame`. Confirma que la ventana de 32×16 no deja restos ni halos y que las cuatro siluetas son distintas.

## Deuda / SIN VERIFICAR

- No se ha probado el asset con TMX (no hay TMX en el repo): la procedencia es `composed.png`, documentado.
- **Alcance de los frames:** se anima la llama de la celda cercana a `X=256,Y=464` (32×16); las demás celdas reservadas al índice 7 mantienen silueta fija y ciclan color. Animarlas todas exigiría más ventanas/copias y no se ha medido.
- La consulta dirigida valida la llama en **freeze**; no se ha ejecutado una consulta de visión específica sobre la llama durante el recorrido normal, donde la cámara puede sacarla de plano. El modelo canónico sigue dando falso negativo de movimiento y no se usa como prueba.
- El modo turbo se selecciona en compilación; no hay conmutación en runtime.
