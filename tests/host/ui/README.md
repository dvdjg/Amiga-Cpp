# Tests HOST — ui

Categoría `ui` de la batería host (L1). El índice de categorías está en [../README.md](../README.md) y la taxonomía en [docs/testing/TAXONOMY.md](../../../docs/testing/TAXONOMY.md).

## Catálogo

| ID | Test | Qué cubre |
|----|------|-----------|
| HOST-223 | [ui_painter](223_ui_painter/README.md) | GUI G0: `eng::ui::UiPainter`/`UiTheme` (chrome: `fill`/`frame`/`bevel_out`/`bevel_in`/`panel`/`button_face`/glifo), medida y recorte de texto (`text_width`/`draw_text_clipped`) y `eng::ui::Rect` = `eng::Box`. |
| HOST-224 | [ui_widgets](224_ui_widgets/README.md) | GUI G1: árbol de widgets (`eng/ui/widget.hpp`), `DirtyList<Max>` (fusión/desborde) y `Panel`/`Label` con `draw_widget` (`switch` exhaustivo) y `measure`. |
| HOST-225 | [ui_context](225_ui_context/README.md) | GUI G2: `eng::ui::UiContext` (hit-test de delante hacia atrás, foco, despacho) y `Button` (`on_click` al soltar dentro, una vez); G9: `PointerCancel` y acciones semánticas (`UiAction`: foco, `Activate`, `Cancel`). |
| HOST-226 | [ui_toggle](226_ui_toggle/README.md) | GUI G3: `CheckBox` (alterna `*value` al soltar dentro) y `RadioButton` (activa uno y desactiva el grupo por `group_id`). |
| HOST-227 | [ui_edit](227_ui_edit/README.md) | GUI G4: foco de teclado (`Tab`/`Shift+Tab`) y `EditBox` (buffer externo, insertar/borrar, caret y vista horizontal). |
| HOST-228 | [ui_layout](228_ui_layout/README.md) | GUI G5: `layout_stack_v`/`layout_stack_h`, `anchor`, `measure` de botón y cambio de tema (recolorea). |
| HOST-229 | [ui_windows](229_ui_windows/README.md) | GUI G6: ventanas (`Window`/`Popup`/`Toast`/`Dialog`), Z/`raise`, modalidad, `Esc`, TTL y popup que cierra al pulsar fuera. |
| HOST-230 | [ui_compositor](230_ui_compositor/README.md) | GUI G7: compositor con `WindowBacking` (componer de atrás hacia delante, mover/redimensionar sin repintar vecinas, pool con cota). |
| HOST-234 | [app_screen](234_app_screen/README.md) | Fachada de juego `eng::App` + `eng::Screen` (`eng/api/game.hpp`): bucle + contexto de dibujo sin exponer backend/`FramePlan`. |
| HOST-240 | [app_scenes](240_app_scenes/README.md) | Pila de escenas de la fachada (`App::push_scene/pop_scene/set_scene`): dispatch `update`/`render`, `enter`/`exit`, hooks opcionales (`requires`) y capacidad fija sin heap. |
| HOST-261 | [ui_msg_input](261_ui_msg_input/README.md) | GUI: entrada por **mensajes** (`os::Msg` → `ui_bridge` → `UiContext`) con `keymap` rawkey Amiga → tecla lógica. |
| HOST-262 | [ui_slider](262_ui_slider/README.md) | GUI: `Slider` (click/arrastre → valor, flechas con foco, pista + pomo). |
| HOST-263 | [ui_keymap_layouts](263_ui_keymap_layouts/README.md) | GUI: keymaps nacionales (ES/FR/IT/DE/RU) — `rawkey_to_key(raw, shift, layout)`. |
| HOST-264 | [font_cyrillic](264_font_cyrillic/README.md) | Fuente: glifos cirílicos (U+0410–U+044F, Ё/ё) en `Font8` + UTF-8. |
| HOST-265 | [ui_deadkeys](265_ui_deadkeys/README.md) | GUI: teclas muertas (Alt+acento compone con la letra siguiente). |
| HOST-268 | [ui_compositor_blit](268_ui_compositor_blit/README.md) | Compositor GUI por `Surface::blit` (`Compositor::present_blit`): copia backings con el `Rasterizer` (CPU/Blitter) y cae a CPU si el rect no está alineado a palabra; equivalencia píxel a píxel con `present()`. |
| HOST-301 | [ui_hardware_cursor](301_ui_hardware_cursor/README.md) | Cursor por sprite de hardware (`HardwareCursor`): estructura DMA + emisión SPR0PT/SPREN. |
| HOST-302 | [ui_keymap_specials](302_ui_keymap_specials/README.md) | Teclas comunes del keymap (0x40–0x5F) validadas contra la AHRM 3.ª. |
| HOST-303 | [ui_editbox_utf8](303_ui_editbox_utf8/README.md) | `EditBox` UTF-8: inserción/borrado/movimiento por code point (incluye cirílico). |
| HOST-310 | [ui_double_buffer](310_ui_double_buffer/README.md) | Pantalla de doble buffer (`DoubleBufferScreen`): componer en el trasero sin cambiar el delantero; `flip` publica (flicker-free). |
| HOST-311 | [ui_scrollbar](311_ui_scrollbar/README.md) | `ScrollBar` (vertical/horizontal): pomo proporcional a la página, click→valor y teclado (flechas/página/`Home`/`End`). |
| HOST-312 | [ui_listview](312_ui_listview/README.md) | `ListView`: selección + desplazamiento lógico (solo filas visibles), click/flechas/`Home`/`End` y `ensure_visible`. |
| HOST-313 | [ui_text_blit](313_ui_text_blit/README.md) | Texto por Blitter con caché de glifos (`GlyphMask`/`GlyphCache`/`draw_text_blit`): cookie-cut, 2 glifos/palabra, equivalencia píxel a píxel con la CPU. |
| HOST-314 | [ui_layout_adaptive](314_ui_layout_adaptive/README.md) | Layout adaptable: `grid`, `flow`+wrap, `column_fill`, `fit al contenido`, `center`; texto ajustado (`text_wrap_lines`/`draw_text_wrapped`, `Label.wrap`). |
| HOST-315 | [font_variants](315_font_variants/README.md) | Variantes de fuente: cursiva (*shear*) de `Font8`/`Font5x7` y micro-fuente `Font3x5` derivada. |
| HOST-467 | [hud_model](467_hud_model/README.md) | HUD H0 (`eng/hud/model.hpp`, `region.hpp`, `theme.hpp`): handles tipados de capacidad fija (regiones/widgets/slots/ops/hits), `set()` marca *dirty* solo al cambiar el valor visible, `Counter` base 10/16/2 con ceros a la izquierda y negativos (sin división), rejilla con selección/foco, transiciones de `DragSession` y `HudRegionSpec` inválida rechazada. |
| HOST-468 | [hud_strip](468_hud_strip/README.md) | HUD H1 (`eng/hud/strip.hpp`): `HudStrip` ligado a bloque Chip (validación de configuración y tamaño), limpieza con el fondo del tema y `apply_hud_ops` (`Fill`/`Frame`/`Text`/`Digits`) con recorte; `Blit`/`Sprite`/`Palette` reservadas a H4/H6. |
| HOST-469 | [hud_input](469_hud_input/README.md) | HUD H2 (`eng/hud/input.hpp`): hit-test por capa/rejilla, click, selección/foco, navegación y `capture_input`; prioridad por región (HOST-469). |
| HOST-472 | [hud_crpg](472_hud_crpg/README.md) | HUD H5 (`eng/hud` + `eng/rpg/hud_bridge.hpp`): `VerbBar`, `Tooltip`/`Toast`, `Panel` y puente inventario/equipo → `HudSlotView`. |
| HOST-484 | [hud_budget](484_hud_budget/README.md) | HUD H4 (`eng/hud/budget.hpp`): coste de backing, conflicto de canales, escalera de degradación, telemetría y `hud_budget_check`. |
| HOST-494 | [minimal_game_api](494_minimal_game_api/README.md) | Contrato de compilación del juego mínimo: `App` + `Screen` + `input` + `present`, sin planos/FramePlan/memoria. |
| HOST-496 | [host_hud_bounds](496_host_hud_bounds/README.md) | `HostHud` con nombre/telemetría largos: truncado seguro de `TextLine`, canarios intactos y texto acotado por `kTextCapacity`. |
| HOST-536 | [hud_delta](536_hud_delta/README.md) | HUD incremental (`HudTextRow` sobre `DiffText` + `HudStrip::clear` directo): solo se repintan las celdas de 16 px cuyo par de glifos cambia y el borrado es O(bytes) en 4 planos. |
| HOST-542 | [scroll_stage_host](542_scroll_stage_host/README.md) | Host D de escenario (`ScrollStageHost` + `run_stage_game`, F1): `StageApp` sin Screen/present, registro de `BackgroundLayer`, resolución `CpuBlit` simulada, copia CPU de la ventana desplazada por `scroll_x`, orden por `depth` y juego solo-`init`. |
| HOST-557 | [bitmap_regions](557_bitmap_regions/README.md) | Screen::bitmap con source_y y subrectangulo (dst.h <= source.height): un blit interleaved plano (itplane_count=1, height=h*planes, modulos por fila), pixeles correctos, rechazo de geometrias invalidas y camino multi-plano para altura completa. |
