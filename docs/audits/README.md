# Auditorías del engine

Índice de las auditorías de solo lectura sobre el estado del engine y sus consumidores. Cada fila describe el alcance, la fecha de cierre y el estado del entregable; el índice principal de `docs/` y `DOC-MAP-PRINCIPAL.md` los actualiza el coordinador.

| Documento | Descripción | Fecha | Estado |
|---|---|---|---|
| [API_V1_LEAK_AUDIT.md](API_V1_LEAK_AUDIT.md) | Auditoría H3 de la API actual frente al nivel D v1: inventario de símbolos de 213/206/227/500, mapeo a §3.2, huecos de contrato para `700_arkanoid` (`GAP-001` a `GAP-010` de H1 y `GAP-011` a `GAP-017` de H3) y bloqueos de plataforma (error103 de AmigaDOS, memoria Chip y carga). | 2026-12-25 | R0 completado (solo lectura; sin tocar `engine/**`, `tools/**`, `tests/**` ni `games/**`) |
