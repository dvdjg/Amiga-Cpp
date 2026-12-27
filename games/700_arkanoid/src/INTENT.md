# INTENT — 700 Arkanoid (juego de referencia API de juego v1)

Documento de intención del juego de referencia de la API de juego 2D v1 (gate `tools/check/demo-docs.mjs`): qué hace, qué pretende demostrar, qué elementos hay en pantalla y cómo evoluciona en el tiempo. La evaluación del modelo de visión vivirá en `src/VISION.md` (prompt canónico, sin pistas) a partir de R1.

## Qué hace

Arkanoid completo para Amiga 500/OCS a 320×256 PAL y 50 Hz, con 5 planos (32 colores de paleta de época, sin fondos negros planos): escena de título con logo, efecto de Copper/raster y texto «PRESS FIRE» + música; partida con paddle controlado por ratón o pad, bola con ángulo dependiente del punto de impacto en la pala, 3 niveles de ladrillos destructibles (tiles de 16×16 en 5 planos con borrado/cambio de celda por Blitter), power-up de paddle ancho, 3 vidas, puntuación y HUD; al perder la última vida, pantalla de game over que vuelve al título. El juego incluye solo `#include <eng/api/game_api.hpp>` (estado R1: partida automática tras 200 frames sin input para los gates; audio v0.1 `MusicOnly` con música P61 audible y SFX definidos/disparados por nombre pero silenciosos hasta H4/R2, DEC-009; HUD y textos con sprites pre-renderizados), no usa `INCBIN`, `__asm__`, Copper/Blitter/registros, geometrías especializadas ni prototipos de rectángulos por CPU: pide intención al engine (escenas, `Screen`, `Input`, audio por nombre, assets por manifiesto, efectos de Copper/Blitter y HUD) y el engine la materializa.

## Qué pretende demostrar

1. **Contrato de nivel D cerrado**: el juego entero se escribe con `eng::App`, `eng::Scene`, `eng::GameDisplay`, `eng::Screen`, `eng::Input`, `eng::Sprite`, audio por nombre (`play_music`/`define_sfx`/`play_sfx`) y assets tipados por manifiesto, sin nombrar el backend, `FramePlan`, planos, Copper, Blitter, memoria ni presenters; un refactor interno del engine no obliga a editar el juego.
2. **Juego que se ve como demo Amiga**: gradiente y zonas de color por Copper detrás del campo y en el título, barras raster animadas, ladrillos y paddle/bola/power-up dibujados con tiles y BOBs (Blitter con cookie-cut y save-under, sin halos ni rectángulos), flashes de impacto en paleta, HUD limpio y paleta de época saturada.
3. **Jugabilidad clásica completa**: física determinista con tabla de ángulos por punto de impacto, 3 niveles con patrones y durezas distintas, power-up de paddle ancho con duración y aviso visual, 3 vidas, puntuación, transición de nivel, game over y reinicio desde título.
4. **Audio y assets por nombre**: música P61 durante título y partida y SFX de rebote, rotura, power-up y game over definidos en `assets.manifest.json` y reproducidos por nombre; geometría y datos de assets fuera del código de juego.
5. **Automatización y rendimiento sostenido**: `READY` tras init y partida automatizable por input inyectado (ratón/pad y modo de gate determinista), **49 fps PASS estable** según `measure-fps` (mediana, ventanas y dispersión, sin frames de 2 campos), secuencia de 6+ frames con dinámica y `VISION.md` revisado, sin glitches de borde ni fila inferior, build release sin error 103 de AmigaDOS y dentro del presupuesto de tamaño del perfil.

## Elementos en pantalla

- **Título**: logo «ARKANOID» (bitmap pre-renderizado o ensamblado por tiles/sprites, 5 planos), fondo con gradiente/zonas Copper en azul-violeta-magenta y barras raster animadas, línea «PRESS FIRE» parpadeante, puntuación máxima si la hay, y HUD de host con nombre, número de juego, versión, contador de frames y fps.
- **HUD de juego** (franja superior de 16 px, sin invadir el borde inferior): `SCORE 000000`, `LV 1`, `LIVES 3` actualizados por delta (sin parpadeo); el overlay de depuración del host sigue mostrando la identidad de la demo.
- **Campo de juego**: marco lateral y techo con degradado Copper; rejilla de ladrillos de 18×10 celdas de 16×16 px como máximo, con 5 colores de ladrillo (según fila), ladrillo fuerte de 2 golpes, ladrillo de oro de 3 golpes y un ladrillo especial con estrella que suelta el power-up.
- **Paddle**: sprite de 32×8 px (48 px con paddle ancho), con borde luminoso y sombra integrada en el arte; se mueve en X por ratón (posición absoluta acotada) o pad (izquierda/derecha a 4 px/frame).
- **Bola**: BOB de 8×8 px dentro de ventana de 32×16 px, estela/brillo de 2 frames; velocidad base 3,0 px/frame (sube por nivel y por ladrillos rotos hasta 4,5 px/frame).
- **Power-up**: cápsula de 16×8 px que cae a 1,5 px/frame al destruir el ladrillo especial; al recogerla el paddle pasa a 48 px durante 600 frames (12 s) con parpadeo en los últimos 120.
- **Efectos**: flash de paleta de 1–2 frames al romper ladrillo, destello de un color en la fila golpeada, flash blanco/cian al perder vida o cambiar de nivel, fundido de paleta al entrar/salir de escena. Los fragmentos por Blitter se retiraron para mantener la animación continua a 50 Hz.
- **Pantallas de estado**: game over con puntuación final y «PRESS FIRE» para volver al título; victoria tras el nivel 3 con puntuación final y retorno al título; mensaje breve «LEVEL 2»/«LEVEL 3» al empezar cada nivel.

## Evolución temporal

- **Título**: logo fijo con brillo/raster Copper desplazándose cada frame en el fondo; «PRESS FIRE» alterna visible/oculto cada 25 frames; música en bucle. Fuego, clic de ratón o 300 frames sin input (modo demo) pasan a juego con fundido de paleta de 8 frames.
- **Inicio de partida**: 3 vidas y puntuación 0; la bola espera sobre el paddle hasta fuego/clic y se lanza con ángulo inicial ±35° hacia arriba. HUD se dibuja una vez y luego solo cambia por delta.
- **Bucle de juego a 50 Hz**: por frame se lee input, se integra la bola en subpíxeles, se resuelven colisiones techo/paredes/paddle/ladrillos, se actualiza power-up y vidas, se dibuja el frame con BOBs y Blitter y se presenta; la lógica y el render se actualizan cada frame (sin gates de 16 frames).
- **Colisiones**: rebote en paredes con espejo de velocidad y subpasos que recalculan el delta con la velocidad viva tras cada rebote (no se queda pegada al muro); en paddle, ángulo según el desplazamiento relativo al centro con curva redondeada (centro 0..10°, extremos hasta ±60° y pendiente creciente hacia los bordes, como el paddle redondo original); en ladrillo, cambio/borrado de celda con Blitter, puntuación, sonido y flash; la bola puede romper varios ladrillos en un frame.
- **Power-up**: cae mientras la partida sigue; al tocar paddle suma 100 puntos, activa paddle ancho 600 frames y suena SFX; al agotarse vuelve a 32 px; recoger otro reinicia el contador.
- **Pérdida de vida**: al caer bajo y=248 la bola desaparece, flash de paleta, suena SFX, queda 1 s de pausa y la bola espera sobre el paddle; con 0 vidas se pasa a game over.
- **Transición de nivel**: al vaciar la rejilla suma bonus (500 × nivel), muestra el nombre del nivel y fundido de 30 frames; el siguiente nivel recarga el mapa y aumenta la velocidad base; tras el nivel 3 pasa a pantalla de victoria.
- **Game over → título**: 300 frames o fuego/clic devuelven al título con música reiniciada; el estado se reinicia limpio para permitir partidas repetidas y automatización determinista.
- **Validación temporal**: secuencia de 6+ frames por paso de frame durante título→juego, rebotes, rotura de ladrillo, power-up, pérdida de vida y game over→título; `VISION.md` con el prompt canónico y revisión de bordes/fila inferior; medición de fps por ventanas con `measure-fps` en release A500.
