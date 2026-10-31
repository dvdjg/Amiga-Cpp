# INTENT — 212_dpf_strips_background

## Qué hace

Muestra una imagen de 320x427 (un ser mecánico/cósmico con un cráneo, fuego naranja y niebla azul-blanca) como **fondo PF2 de un dual playfield 3+3**. La imagen completa está en un único framebuffer de 6 planos interleaved; una ventana de 320x212 se desliza en vertical, de la línea 0 a la 215 y vuelta, a 1 línea por frame. Las tiras de paleta por línea y los cambios de color a mitad de barrido del asset se aplican con el Copper y acompañan a la imagen.

## Qué pretende demostrar

- Que una imagen precocinada por `png2amiga --mode lores --dpf --strips` cabe en **un solo framebuffer** (no en tiles ni en un anillo) y se puede presentar como capa de fondo de un DPF sin repintar ni usar Blitter por frame.
- El contrato de **strips**: 9 MOVEs de paleta base + 20 MOVEs de tira por línea, emitidos una vez con `eng::copper::SchedulerT`; por frame solo se parchean las WAIT de la ventana visible, los 6 punteros `BPLxPT` y la entrada de `COP2LC`.
- El contrato de **doble buffer de copperlist**: la lista inactiva se parchea y se publica en VBlank con `install_copper_list`; una sola lista provocaba que el Copper ejecutara una ventana mientras se parcheaba otra y las tiras se aplicaban a líneas equivocadas.
- Que el scroll vertical de una ventana de 212 líneas sobre un framebuffer de 427 revela la imagen completa a 50 fps.

## Elementos en pantalla

| Elemento | Descripción | Papel |
|---|---|---|
| Ser mecánico | Silueta grande, cables/tubos y puntos de luz naranja, azul, verde y púrpura | contenido principal; su cabeza con cráneo aparece al principio del recorrido |
| Fondo cósmico | Nebulosas naranjas/rojas/púrpuras y partículas | estructura de fondo; contrasta con la silueta |
| Fuego/energía | Zona naranja brillante en el centro y el brazo | marcador de color cálido; cambia de posición al desplazar la ventana |
| HUD del host | `212 DPF STRIPS v<major.minor.build> \| F<frame> <fps>FPS \| Y=<línea> up/down` | identidad, frames, fps y posición del scroll |
| Borde | Negro (COLOR00) fuera de la ventana de 212 líneas | delimita la ventana; el framebuffer sigue teniendo 427 líneas |

## Evolución temporal

- El scroll avanza 1 línea por frame: `Y` sube de 0 a 215 y baja de nuevo; el ciclo completo dura ~430 frames (~8,6 s a 50 Hz).
- La ventana empieza mostrando la cabeza/cráneo y la parte superior del ser; al bajar aparecen el brazo, el fuego y la niebla inferior; al subir se repite el recorrido.
- Las tiras de paleta cambian con la línea de imagen: el fondo y la silueta mantienen su estructura, pero los tonos de cada franja siguen el asset original.
- El HUD del host se actualiza cada frame con `Y`, frames y fps.

## Criterio de éxito

1. La ventana muestra una escena coherente (ser mecánico, fuego, niebla) y no bandas de color aleatorias; el cráneo y el brazo son reconocibles en sus fases.
2. El scroll es continuo, de 1 línea por frame, sin saltos ni frames perdidos; el framebuffer no se repinta.
3. 50 fps (1 campo/frame) en `A500_debug` y sin flicker/tearing.
4. El modelo de visión local describe la escena y no detecta artefactos, halos ni recortes; las tiras se confirman con la sonda roja y la sonda estática.
5. El asset completo (427 líneas) está en un solo framebuffer y se revela entero durante el ciclo.
