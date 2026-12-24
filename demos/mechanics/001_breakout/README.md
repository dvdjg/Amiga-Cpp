# 001_breakout — paddle, pelota y ladrillos

Mecánica clásica de rompeladrillos (Breakout/Arkanoid) sobre la fachada de juego:

- Paddle de 48×6 que sigue izquierda/derecha; el rebote cambia `vx` según el punto de
  impacto (efecto) y fija `vy = -2`.
- Pelota de 6×6 con paso de 2 px; choque contra paredes, paddle y 50 ladrillos en
  10×5 (5 filas de color, 24×10 con hueco).
- 3 vidas, saque automático a los 25 frames o con fuego; vida perdida → saque;
  0 vidas → fin y reinicio a los 90 frames (o fuego); nivel limpio → reinicio a los 60.
- Render por `Screen::fill` inmediato solo de lo que cambia; el repintado completo se
  reparte en 9 frames (6 ladrillos/frame) y la física corre cada 2 frames (25 Hz).

Controles: `←/→` paddle, `fuego` lanza/repinta/reinicia. Medida release: **49,74 fps
PASS** (`001_breakout`, 3 planos). Build:
`bash tools/build/build-demo.sh demos/mechanics/001_breakout --release`.
