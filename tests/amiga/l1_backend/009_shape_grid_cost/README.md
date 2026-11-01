# L1-009: coste de `ShapeGrid` en 68000

Sonda on-target con 128 shapes. Mide ciclos medios por consulta `solid_at` con
broadphase (16×16 bloques de 128 px) y con recorrido lineal, y publica ambos en
`g_eng_run_status.detail`:

- bits 0-15: ciclos/consulta con `ShapeGrid`.
- bits 16-31: ciclos/consulta lineal.

El checksum evita que el compilador elimine las consultas. `verify.sh` exige
READY, valores no nulos y que la rejilla sea más barata que el recorrido lineal.

Resultado de referencia: **741** ciclos/rejilla vs **6.185** ciclos/lineal.
