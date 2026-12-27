# Tutorial 04 — Escenario de scroll y parallax

Cuando el juego necesita un mundo de tiles o un fondo con scroll/parallax, el contrato D usa **`run_stage_game`** en lugar de `run_game`. El juego sigue recibiendo `init/update/render(auto& app)`, pero el `app` es un `StageApp`: expone `surface()` y `add_background_layer()`, y **no** expone `screen()` ni `present()`. El motor y el host conducen la composición y la publicación.

## 1. Dos caminos de escenario

```
run_stage_game(game, display)
        |
        v
ScrollStageHost<Game> (game_stage_runtime.hpp:116)
        |
        +-- el juego NO define stage_begin_dpf
        |       -> materializa la capa principal sobre BitmapStage / FlatScrollLayer
        |          (Single / HardwareFineScroll / CpuBlit)
        |
        +-- el juego SÍ define stage_begin_dpf(auto& app)
                -> el juego aporta su motor: TilemapWorld / DpfWorld / XlimitedScene
                   (DPF con capas Background + Foreground)
```

| Camino | Cuándo | Código de referencia |
|---|---|---|
| Capa declarada simple | Fondo bitmap con scroll, sin mapa de tiles ni actores propios del motor. | `StageApp` + `BackgroundLayer` en [228_parallax_stage/src/main.cpp](../../../../demos/techniques/amiga/playfield/228_parallax_stage/src/main.cpp) `:65` (declaración de capas). |
| Motor DPF propio | El juego necesita tiles, mapa, actores y cámara DPF. | `stage_begin_dpf` de [228_parallax_stage/src/main.cpp](../../../../demos/techniques/amiga/playfield/228_parallax_stage/src/main.cpp) `:94` y `TilemapWorld` (`engine/include/eng/scene/tilemap_world.hpp:40`). |

## 2. Contrato de `BackgroundLayer`

```cpp
struct Fondo {
    eng::BackgroundLayer far {};
    eng::BackgroundLayer near {};
    eng::s32 cam_x = 0;

    void init(auto& app) {
        far.bitmap = app.assets().bitmap("far");
        far.view_w = 320u;
        far.view_h = 224u;
        far.y = 0;
        far.depth = 0u;
        far.parallax_shift = 1u;   // la mitad de velocidad que la cámara
        far.scroll_x = 0;

        near.bitmap = app.assets().bitmap("near");
        near.view_w = 320u;
        near.view_h = 224u;
        near.y = 0;
        near.depth = 1u;
        near.parallax_shift = 0u;  // 1:1
        near.scroll_x = 0;

        if (!app.add_background_layer(far) || !app.add_background_layer(near)) {
            // La capa no es válida o la estrategia resuelta es None.
        }
        (void)app.surface();
    }

    void update(auto& app) {
        ++cam_x;
        far.scroll_x = cam_x;
        near.scroll_x = cam_x;
        (void)app.surface();
    }
};

int main() {
    eng::GameDisplay display {};
    display.width = 320u;
    display.height = 256u;
    display.color_depth = 1u;   // el motor de la capa compone la escena real
    display.name = "MI PARALLAX";
    display.number = 901u;
    display.version_major = 1u;
    display.version_minor = 0u;
    Fondo game {};
    return eng::run_stage_game(game, display);
}
```

El fragmento es el esqueleto mínimo; los assets `far` y `near` deben ser bitmaps de mundo en el manifiesto. La demo funcional completa es [228_parallax_stage](../../../../demos/techniques/amiga/playfield/228_parallax_stage/src/main.cpp): sus bitmaps se generan en `src/prebuild.sh` y el reparto de capas (`far` lenta, `near` rápida) se ve en `:65-66` y `:84-88`.

Reglas de validez de `BackgroundLayer` (`game_api_types.hpp:370`):

- `bitmap.valid()` debe ser cierto.
- `view_w` debe ser múltiplo de 16 y al menos 16; `view_h` positivo y no mayor que el alto del bitmap.
- El bitmap debe tener al menos `view_w + 16` píxeles de ancho: una palabra de guarda para el desplazamiento fino.
- `parallax_shift = 0` es 1:1; `parallax_shift = 1` desplaza a la mitad (`effective_scroll_x`, `game_api_types.hpp:385`).

## 3. `StageApp`: lo que se puede pedir

| Llamada | Devuelve / hace | Referencia |
|---|---|---|
| `app.add_background_layer(capa)` | Registra hasta 4 capas; falla si la tabla está llena, la capa no es válida o el resolvedor elige `None`. | `game_stage_runtime.hpp:64` |
| `app.surface()` | `StageSurface` de la capa principal: `width`, `height`, `camera_x`, `camera_y`, `planes`. | `game_stage_runtime.hpp:59` |
| `app.input()` | Entrada lógica del frame. | `game_stage_runtime.hpp:71` |
| `app.assets()` | Assets tipados por nombre. | `game_stage_runtime.hpp:74` |
| `app.effect_caps()` | Capacidades del frontend (`EffectCaps`). | `game_stage_runtime.hpp:78` |
| `app.frame()` | Índice de frame. | `game_stage_runtime.hpp:82` |
| `app.define_sfx`, `play_sfx`, `play_music`, `stop_music` | Audio por nombre, igual que en `run_game`. | `game_stage_runtime.hpp:86-101` |

No existen `app.screen()` ni `app.present()` en `StageApp`; si el código los necesita, está en el camino equivocado (`run_game` o un motor de escenario de la capa 3). Un juego declara **un** arranque y no mezcla ambos sustratos.

## 4. Cómo el host resuelve las capas

`resolve_background_layer` (`game_api_types.hpp:428`) decide la estrategia portable a partir de `EffectCaps` y planos libres:

| Estrategia | Cuándo se elige | Qué hace el host Amiga |
|---|---|---|
| `SplitPlayfield` | Hay scroll hardware y al menos un plano libre. | Deja que el motor DPF/Xlimited use un playfield propio (vía `stage_begin_dpf` o el motor de la capa). |
| `HardwareFineScroll` | Hay scroll hardware, no hay plano libre y la capa es 1:1. | Scroll fino sobre el playfield existente (`BitmapStage`/`FlatScrollLayer`). |
| `CpuBlit` | No hay scroll hardware (o no cabe) pero hay framebuffer. | Copia la ventana visible por Blitter/CPU; queda `approximated = true`. |
| `None` | La capa no es válida o no hay estrategia posible. | `add_background_layer` devuelve `false`. |

En host/contrato, las capacidades simuladas resolviendo a `CpuBlit` dibujan sobre un framebuffer CPU y sirven para probar firmas, orden de capas, cámara y vida de escena sin emulador. En Amiga, `ScrollStageHost` materializa la capa principal en `app.bitmap_stage()` si no hay hook DPF y reutiliza takeover, Copper y doble buffer del motor (`game_stage_runtime.hpp:139`). El detalle de costuras está en [display-hosts.md](../../../engine/architecture/display-hosts.md).

## 5. Motor DPF propio con `stage_begin_dpf`

`228_parallax_stage` va un paso más allá: además de declarar las dos capas portables, aporta un `TilemapWorld` para conseguir DPF 3+3 y parallax real de tiles. El hook es opcional y se detecta por *duck typing*:

```cpp
struct ParallaxDemo {
    eng::BackgroundLayer far {};
    eng::BackgroundLayer near {};
    // ... configuración de capas en init ... //

    bool stage_begin_dpf(auto& app) {
        // Configurar el mundo de tiles (mapas, tileset, plan DPF) y arrancarlo.
        // Ver 228_parallax_stage/src/main.cpp:94-150 para la configuración completa.
        return true;
    }

    void update(auto& app) {
        // Mover cámara y mantener far.scroll_x/near.scroll_x sincronizados.
        (void)app.surface();
    }
};
```

El host comprueba `if constexpr (requires { m_game.stage_begin_dpf(app); })` (`game_stage_runtime.hpp:163`): si existe, lo llama; si devuelve `true`, marca `m_dpf = true` y no materializa capa general. `228_parallax_stage` construye un `eng::scene::ScenePlan<2>` con `LayerRole::Background` y `LayerRole::Foreground`, configura `fetch_mode`, `y_mode`, `direction`, `linear_display`, `max_step`, `parallax_x`, `parallax_x_div` y los mapas/tilesets, y llama a `world.begin(app, plan)`. Ese hook pertenece a la [capa 3](../02_niveles/03_capa_motores_y_planificacion.md): úsalo solo cuando el juego necesite controlar el motor DPF, no para evitar declarar `BackgroundLayer`.

## 6. Validación y errores frecuentes

- **`add_background_layer` devuelve `false`:** normalmente `view_w` no es múltiplo de 16, falta la palabra de guarda o el bitmap no existe (`valid()` falso). Comprueba geometría del asset antes de culpar al motor.
- **No se ve el fondo:** verifica que `stage_begin_dpf` no esté definido si esperabas el camino `BitmapStage`; si está definido, el host te cede el control y ya no materializa la capa automáticamente.
- **La cámara no se mueve en `surface()`:** actualiza `scroll_x` de la capa principal; `surface().camera_x` toma `effective_scroll_x()` de esa capa (`game_stage_runtime.hpp:214`).
- **No uses `screen()` ni `present()`:** no existen en `StageApp` y mezclarían dos dueños de display.
- **Valida en Amiga:** el host/contrato prueba el contrato, no la imagen; captura secuencia y pásala por visión local. El procedimiento y las herramientas están en [DEMO_VISUAL_DEBUG.md](../../../guides/methodology/DEMO_VISUAL_DEBUG.md). La demo 228 tiene su `INTENT.md`, `VISION.md` y `VALIDATION.md` como ejemplo.

## 7. Siguiente

- [Tutorial 05 — Audio, assets, HUD y efectos](05_audio_assets_hud_efectos.md).
- [Capa 3 — Motores y planificación](../02_niveles/03_capa_motores_y_planificacion.md).
- [Cuándo bajar de capa](../02_niveles/05_cuando_bajar.md).
- Código real: [228_parallax_stage](../../../../demos/techniques/amiga/playfield/228_parallax_stage), [500_caverna](../../../../games/500_caverna).

Volver a [Tutoriales](README.md) · [índice del manual](../README.md).
