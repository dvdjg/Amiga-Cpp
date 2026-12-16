# Tutorial: beat-em-up lateral (Double Dragon, Golden Axe, Vigilante)

Un beat-em-up es un **side-scroller de combate cuerpo a cuerpo con profundidad de suelo**: el jugador y los enemigos se mueven en X y en una banda de Y (el “pasillo”), se golpean con cajas/hitboxes alineadas con la profundidad y el enemigo entra en oleadas mientras la cámara bloquea el avance hasta limpiar la zona. El engine no tiene todavía una plantilla dedicada de beat-em-up; la base actual es el patrón de actores, colisión de caja, animación y presupuesto de `games/500_caverna`, adaptado a una cámara lateral con arena.

> **Estado:** `DpfWorld` + `SpriteDirector` + `Animation` + `eng::Box` + `ActorAnimationBudget` cubren la base de sprites, scroll, animación y colisión; faltan helpers de combate cuerpo a cuerpo, hitboxes por frame, oleadas, cámara de arena y un demo dedicado. Las carencias están en [`ROADMAP_GENEROS_2D.md`](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md) (`G4`).

## 1. Modelo del género

```text
Cámara bloqueada en arena                 Banda de suelo (Y de profundidad)
┌────────────────────────────────┐        y_min ──┬──────────────────
│  fondo parallax / valla        │                │  enemigo  jugador
│      [enemigo]                 │                │  (pie en y)   (pie en y)
│                   [jugador]    │        y_max ──┴──────────────────
│  ═══ suelo con perspectiva ═══ │        El orden de dibujo se decide por el pie (Y),
└────────────────────────────────┘        no por la Y de la pantalla del sprite.
```

- El jugador y los enemigos comparten la misma banda de profundidad; la caja de combate es 2D en X/Y de pantalla, pero **la regla de alcance usa el pie** (`y_pie`) para que un golpe “alto” no conecte con un enemigo del fondo.
- La cámara avanza por scroll lateral hasta un `camera_lock`; mientras haya enemigos vivos no se cruza el límite. Al morir la oleada se libera el siguiente tramo.
- El golpe es una secuencia de estados (`Idle → Windup → Active → Recover`), no un `if (fire)`; el daño solo se aplica en los frames `Active` de la hitbox. El enemigo tiene `Idle/Hit/Stun/Dying`.

## 2. Assets y nivel

- **Hojas de personajes:** `kind:"sprite"` con frames de reposo, andar, ataque (varios frames), daño y muerte; `Visual` + `Animation` (`engine/include/eng/graphics/animation.hpp:23`). El jugador y cada tipo de enemigo usan un `VisualId`; el `SpriteDesc` lleva `animation`.
- **Fondo:** `DpfWorld` con BG con scroll y capa FG (como Caverna, `games/500_caverna/src/main.cpp:110`) o `LevelPresenter` si el escenario viene de Tiled (`208_tiled_occlusion_objects` es la referencia de objetos/occlusión). Para un pasillo con perspectiva, la capa de suelo puede ser un `tilemap` o una imagen bakeada; los props de foreground/occluder se dibujan después de los actores (`Level::objects`/`MapObjectsView`, `LEVEL_API_STATUS.md`).
- **Zonas y oleadas:** en Tiled, un `objectgroup` con rectángulos `camera_lock`, `spawn` y `trigger` es el dato natural; el parser conserva propiedades/objetos y el cooker puede emitirlos como `MapLogicObjectsView` (`EGMP`, `engine/include/eng/level.hpp:406`). Hoy el juego debe consumir los objetos tipados que el plan cueza; si tu oleada lleva más datos (tipo, cuenta, retardo), usa una tabla `constexpr` o un JSON cocido y no un parser nuevo.
- **Audio:** `app.play_sfx("golpe", prioridad)`/`play_music("nivel1")`; los SFX simultáneos comparten el presupuesto del mixer (`GAME_AUDIO.md`, `ROADMAP_AUDIO.md`).

## 3. Combate: estados, hitbox y daño

Un patrón mínimo, sobre el modelo de actor de Caverna, es este **fragmento ilustrativo** (los tipos de estado y el arte del juego se omiten):

```cpp
enum class FighterState : eng::u8 { Idle, Walk, Attack, Hit, Down };

struct Fighter {
    eng::scene::SpriteId actor {};
    eng::s16 wx = 0, wy = 0;       // mundo; wy es el pie en la banda de suelo
    eng::s8 vx = 0, vy = 0;
    eng::u16 hp = 20;
    eng::u8 state = static_cast<eng::u8>(FighterState::Idle);
    eng::u8 attack_frame = 0;
    eng::u8 cooldown = 0;
    bool facing_right = true;
};

bool in_band(const Fighter& a, const Fighter& b) {
    const eng::s16 dy = static_cast<eng::s16>(a.wy - b.wy);
    return dy >= -6 && dy <= 6;     // tolerancia de profundidad del pasillo
}

bool hit_active(const Fighter& atk, const Fighter& def) {
    if (atk.state != static_cast<eng::u8>(FighterState::Attack)) return false;
    if (atk.attack_frame < 2u || atk.attack_frame > 3u) return false; // ventana Active
    const eng::Box a {atk.wx + (atk.facing_right ? 8 : -14), atk.wy - 14, 22, 18};
    const eng::Box b {def.wx - 6, def.wy - 18, 14, 22};
    return in_band(atk, def) && eng::overlaps(a, b);
}
```

El código real de cajas y mundo de Caverna está en `games/500_caverna/src/main.cpp:64` (`box_hits_solid`) y `:476` (`init`/`update`); `eng::Box`/`overlaps` están en `engine/include/eng/core/math/linalg.hpp` o `geometry.hpp` (incluidos por la fachada). Reglas prácticas:

- **Un solo golpe por ataque:** marca `attack_id`/`already_hit` o una lista fija de impactados por swing; no apliques daño en cada frame de la ventana Active.
- **Dirección:** `facing_right` decide el desplazamiento de la hitbox y el sprite; el movimiento en Y solo se permite dentro de la banda `[y_min, y_max]` y se cuantiza a pasos de 1–2 px.
- **Reacción:** `Hit`/`Stun` con temporizador (8–12 frames), retroceso en X y, si el golpe es fuerte, `Down` con invulnerabilidad temporal; la muerte retira el actor con `m_world.remove_actor` y suelta un spawn si toca.
- **Cámara de arena:** `camera_x` no supera `lock_x` mientras `alive_enemies > 0`; al limpiar se avanza hasta el siguiente `lock_x`. El jugador no puede salir del borde izquierdo de la cámara (`clamp`).
- **Oleadas:** un `WaveDirector` con tabla `constexpr` de `{trigger_x, enemy_type, count, spacing, delay}` y un contador de vivos; el alta usa `add_actor` (emisión automática) y el pool de enemigos evita `new`.

## 4. Presupuesto y lo que falta en el API

- **Sprites:** Caverna mantiene nueve actores y hasta seis proyectiles a ~49,9 fps con DPF 3+3 y 2 px/frame; un beat-em-up con más enemigos debe limitar `MaxActors`/`MaxPlacements`, reutilizar canales y medir el peor frame con `measure-fps --joy`. Usa `ActorAnimationBudget` (`update_every_frames`, ticks, `max_sprite_data_updates`, `max_bob_jobs`) y el camino `refresh_positions` (parcheo POS/CTL por placement); ver `games/500_caverna/src/main.cpp:555` y `engine/include/eng/scene/dpf_world.hpp:201`.
- **Música y SFX:** varios golpes simultáneos compiten con la música; el mixer es de configuración fija/4 voces software y el coste real está pendiente de medir en hardware (`ROADMAP_AUDIO.md`, `B3` de `analisis-cierre-api-juego.md`). No prometas 4 SFX + música a 50 fps sin medirlo.
- **Huecos de API (`G4`):** no hay (a) hitboxes/hurtboxes ligadas a frames de `Animation`, (b) máquina de estados de combate/input buffer/combo, (c) hitstop o retroceso estándar, (d) `WaveDirector`/arena camera, (e) orden por `foot_y` reutilizable para actores, (f) plantilla/demo de beat-em-up. Hasta que existan, el juego implementa esas piezas con `eng::Box`/`Animation`/`SpriteDirector` y las documenta como deuda local.
- **Tiled:** los `collider`/`occluder`/`foreground` son parciales; los polígonos de colisión de TSX se consultan en `Level`, pero la colisión por hitbox de combate sigue siendo cajas de juego (no la confundas con la colisión del mapa).

## 5. Verificación

Compila, ejecuta y captura una secuencia con un combo completo, dos enemigos y una oleada; pasa `vision-final.mjs` y un gate de frames (cambios en todos los pares, sin artefactos). Mide el peor caso con todos los actores vivos y SFX activos. Sin medida de fps y sin secuencia de visión, el tutorial deja el juego en **NO VERIFICADO**.

Volver a la [base común](00_base_assets_tiled_ficheros.md) · [plataformas](01_plataformas.md) · [índice de géneros](README.md) · [roadmap de géneros](../../../../guides/roadmap/ROADMAP_GENEROS_2D.md).
