# HOST-537: estrés de ciclo de vida dinámico de actores (J0)

Estrés determinista del alta/baja canónica de actores en `eng::scene::SpriteDirector` (`add`/`remove` + `emit`, el camino que conduce `SpriteDirectorPass`): 2 actores *attached* persistentes (4 canales) y un anillo de 3 proyectiles simples que se dan de alta y baja 200 veces, con reemisión de estructura al cambiar la lista y `refresh_positions` entre medias.

## Qué comprueba

1. El id borrado queda inválido (handle generacional) y una segunda baja devuelve `false`.
2. Cada `emit` es `ok`, sin truncar, con el número exacto de placements (4 de los pares + uno por proyectil activo).
3. Todos los placements apuntan a canales físicos válidos (0..7); el allocator puede multiplexar verticalmente un mismo canal en franjas disjuntas, así que se cuenta el máximo de canales únicos usados (≤ 8).
4. `set_position` + `refresh_positions` con la estructura estable devuelve `true` sin DATA diferida (el par *attached* puede recocinar su DATA por el cambio de fuente).
5. Tras dar de baja todo, `emit` queda vacío y `ok`; 200 ciclos con 197 reutilizaciones del anillo.

## Salida de referencia

```
HOST-537 sprite_dynamic_stress: OK
```

## Ejecutar

```bash
bash tools/run-host-tests.sh tests/host/scene/537_sprite_dynamic_stress
```
