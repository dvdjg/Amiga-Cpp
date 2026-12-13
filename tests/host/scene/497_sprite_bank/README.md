# HOST-497: SpriteBank y `set_position`

Valida la capa de presentación de sprites:

- `SpriteBank<4>` liga una DATA Chip prestada, devuelve la rebanada de cada slot y publica los `SpriteConfig` en `SpriteManager`.
- `SpriteDirector::set_position` mueve un actor simple en coordenadas de pantalla y actualiza el HSTART interno sin exponer `ActorDesc`; un id inválido se rechaza y `clear` vacía el director.
- `SpritePatchTable`/`emit_placements_patchable` captura los `MoveSlot` de POS/CTL/PTH/PTL, parchea la lista simulada y **acepta cambios de puntero DATA** (frame animado) sin reemitir la copperlist.
- Un canal reutilizado por multiplexado vertical (dos placements en el mismo canal) también se captura y parchea: la tabla es por *placement*, no por canal.

```bash
bash tools/run-host-tests.sh tests/host/scene/497_sprite_bank
```

Ejecuta además un fake scene sin hardware: el banco no toca registros, solo configura el `SpriteManager`.
