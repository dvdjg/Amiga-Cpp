# HOST-512: `PaletteStripScroll`

Valida `engine/include/eng/field/palette_strip_scroll.hpp`, el módulo que extrae el fondo DPF de tiras de la demo 212.

## Qué comprueba

1. `begin` reserva **dos** bloques de copperlist (doble buffer) y deja una lista válida en cada uno.
2. `frame(scroll)` parchea la lista **inactiva** (`COP2LC`, los 6 punteros `BPLxPT` y las WAIT de la ventana visible) y la publica con `install_copper_list`.
3. Invariante de doble buffer: el bloque que deja de estar activo conserva los valores del frame anterior; el nuevo activo usa las líneas del scroll nuevo.
4. Los MOVEs base/tira de cada línea se emiten en el orden del asset (base antes del WAIT1, tiras después).
5. Rechazo de scroll fuera de `[0, Lines - window_height]`.
6. `Config::window_height` es runtime: el mismo tipo sirve para 2 y 3 líneas sobre 4; una ventana de 0 se rechaza.

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/field/512_palette_strip_scroll
```
