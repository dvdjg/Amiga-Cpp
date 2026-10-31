# HOST-506 — secuencias de paleta por índice

Test host de `eng/graphics/effects/palette_cycle.hpp`: valida el modo histórico de **tramo circular** y el modo de **secuencias por índice**, donde cada registro destino elige su propio índice fuente en cada paso y tiene velocidad y longitud independientes. El efecto es puro (no escribe hardware): se comparan colores resultantes y el parche de paleta que recibe el `FramePlan`.

## Qué comprueba

1. **Tramo circular**: la fase 0 conserva el orden y la fase 1 rota solo `first..first+count-1`; el parche base declara ese rango.
2. **Secuencias independientes**: `set_sequence` acepta destino, secuencia y velocidad; cada índice avanza con su propio ritmo y el tramo circular queda desactivado.
3. **Parche**: en modo secuencias el parche cubre el rango mínimo/máximo de los destinos activos (6..7 en el caso de fuego/flores) y lleva la paleta runtime.
4. **Validación**: se rechazan destino 32, secuencia vacía, más de 8 pasos e índices fuente fuera de `0..31`; `speed_frames = 0` se corrige a 1 sin dividir por cero.
5. **Sustitución y retorno**: repetir `set_sequence` para un destino lo sustituye sin duplicarlo; `clear_sequences()` vuelve al tramo configurado.
6. **Sin fuente**: `apply_into` sin `bind_source` no registra parche ni toca memoria.

## Ejecutar

```bash
CXX="/c/.../mingw64/bin/g++.exe" bash tools/run-host-tests.sh tests/host/graphics/506_palette_cycle_sequences
```
