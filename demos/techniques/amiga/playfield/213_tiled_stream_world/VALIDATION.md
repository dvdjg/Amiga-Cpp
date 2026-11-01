# Validación 213

- `A500_release`: READY, sin fallo de memoria ni de escena.
- Config: 104 KB de Chip para el engine, 16 KB Fast, 8 KB Slow; 5 slots/páginas en Chip (307.200 B).
- El banco fuente se sirve desde `dh1:pages.bin`; no está incrustado en Chip.
- Secuencia de 16 frames: scroll horizontal sin ruido, huecos ni placeholders. Se precargan las 5 páginas antes de arrancar; no hay eviction en esta versión.
- Secuencia de 16 frames revisada localmente: sin ruido, huecos ni placeholders.
- Pendiente: eviction real con 4 slots, medición de fps y validación con visión.
- La salida de Ollama no se considera prueba concluyente: describió la escena como isométrica.
