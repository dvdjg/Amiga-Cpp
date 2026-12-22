# EVALUACIÓN DE VISIÓN — 227_platform_nav_level

<!-- generado por tools/analyze/vision-final.mjs; no editar a mano -->

- Fecha: 2026-12-22T13:52:01.734Z
- Modelo: `qwen3-vl:8b-instruct-q8_0`
- Frames: frame_000.png, frame_001.png, frame_002.png, frame_003.png (4)
- Secuencia: `out/run/227_platform_nav_level/A500_release/sequence`

## Prompt (canónico, tools/analyze/vision-prompt.txt)

```text
Las imágenes adjuntas van EN ORDEN TEMPORAL (si hay más de una). Describe con precisión qué ves: todos los elementos gráficos que aparecen, dónde están situados y qué hacen. Indica cualquier elemento que cambie entre imágenes y cualquier cosa que parezca extraña, defectuosa o incoherente (posiciones raras, parpadeos, recortes, artefactos, elementos superpuestos o incompletos). Presta especial atención a los objetos que se mueven: examina su CONTORNO en cada imagen (¿está limpio el perfil del objeto, sin banda o halo rectangular alrededor, sin restos de su posición anterior, sin píxeles cortados o colgando en los bordes?) y el FONDO inmediatamente alrededor (¿queda igual que cuando el objeto no estaba encima, o el objeto lo tapa con un rectángulo de color uniforme?). No adivines el propósito del programa: describe solo lo observable. Responde de forma concisa y ordenada.
```

## Respuesta (cruda)

**Imagen 1:**

*   **Escena general:** Un nivel de plataforma espacial con fondo negro y estrellas. El jugador controla un pequeño cohete azul y blanco que se mueve hacia la derecha.
*   **Elementos fijos:**
    *   **Plataformas:** Hay varias plataformas azules horizontales. Una está en la parte superior, otra en el centro y una tercera en la base. La plataforma superior tiene un bloque rojo en su centro.
    *   **Escaleras:** Dos escaleras amarillas verticales, una a la izquierda y otra a la derecha del nivel.
    *   **Bloques:** Dos bloques amarillos cuadrados, uno a la izquierda y otro a la derecha del centro. Un bloque negro de 3x3 píxeles está en el centro, sobre la plataforma inferior.
    *   **Objetos:** Dos estrellas amarillas brillantes flotan en el fondo.
*   **Elementos móviles:**
    *   **Cohete:** El cohete está en el centro de la imagen, sobre la plataforma superior, y se mueve hacia la derecha.
    *   **Enemigo:** Un enemigo de forma de "X" azul y blanco está debajo del cohete, también moviéndose hacia la derecha.
*   **Interfaz de usuario (UI):**
    *   **Score:** 000100
    *   **Coins:** 01
    *   **BRK:** 0
*   **Información de estado en la parte superior:**
    *   `227 PLATFORM NAV LEVEL v1.0.15455 | F05 30.2FPS | AUTO C1/B B0 SFX0/2 N1 MX98`

**Imagen 2:**

*   **Escena general:** La misma escena, pero con el cohete y el enemigo más a la derecha.
*   **Cambios observables:**
    *   **Cohete y enemigo:** Ambos se han desplazado hacia la derecha. El cohete está ahora sobre la plataforma superior, y el enemigo está justo debajo de él.
    *   **Plataformas:** Se ha añadido una nueva plataforma azul horizontal en el centro, a la altura de la plataforma superior. Esta plataforma tiene un bloque rojo en su centro.
    *   **Escaleras:** Se ha añadido una nueva escalera amarilla vertical en el centro, a la altura de la nueva plataforma.
    *   **Bloques:** Se ha añadido un nuevo bloque azul cuadrado a la izquierda del nivel, debajo de la nueva plataforma.
*   **Interfaz de usuario (UI):**
    *   **Score:** 000200
    *   **Coins:** 02
    *   **BRK:** 0
*   **Información de estado en la parte superior:**
    *   `227 PLATFORM NAV LEVEL v1.0.15455 | F145 39.3FPS | AUTO C2/8 B0 SFX0/2 N2 MX165`

**Observaciones:**

*   **Contornos de los objetos:** Los contornos de los objetos (cohete, enemigo, plataformas, escaleras) son limpios y no presentan bandas, halos ni píxeles cortados.
*   **Fondo:** El fondo negro con estrellas permanece igual en ambos cuadros. No hay artefactos visibles.
*   **Elementos superpuestos:** No hay elementos superpuestos ni incompletos.
*   **Posiciones raras:** La aparición de una nueva plataforma y escalera en la segunda imagen es inusual, pero es lo que se observa. La posición del cohete y el enemigo también cambia, lo cual es esperado en un juego de plataformas.
