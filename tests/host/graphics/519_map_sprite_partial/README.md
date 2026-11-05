# HOST-519 - MapSprite con solape parcial

Comprueba que `place_map_sprite` declara visible un sprite que solapa parcialmente la ventana del campo, tanto por el borde derecho como por el inferior. Esto evita que un BOB de mapa (por ejemplo, la fogata de 207) aparezca de golpe al entrar en cámara: la parte visible se dibuja desde el primer borde y el Blitter recibe el rectángulo completo dentro del bitmap destino.

También verifica que un sprite completamente fuera de la ventana sigue oculto y que `target_fits` continúa exigiendo que la caja quepa en el destino.

Ejecución:

```bash
bash tools/run-host-tests.sh tests/host/graphics/519_map_sprite_partial
```
