# 002_snake — serpiente de rejilla

Mecánica de rejilla y crecimiento clásica (Snake/Nibbles):

- Tablero de 20×15 celdas de 16 px (320×240) más franja HUD de 16 px.
- Cuerpo en anillo de hasta 300 celdas; la cabeza avanza cada 7/6/5/4 frames según
  longitud, come la comida roja y crece sin vaciar la cola.
- Choque contra pared o contra el propio cuerpo → estado muerto (barra roja) y
  reinicio automático a los 50 frames o con fuego.
- Comida determinista con LCG y evitación de celdas ocupadas; marcador de longitud
  en la barra verde del HUD.
- Render: solo se borran la cola (10×10) y se repintan cabeza vieja/nueva y comida;
  `clear_box` de pantalla completa al reiniciar y siguiente frame con el cuerpo.

Controles: cruceta para girar (sin reversión), `fuego` reinicia. Medida release:
**49,92 fps PASS** (`002_snake`). Build:
`bash tools/build/build-demo.sh demos/mechanics/002_snake --release`.
