#pragma once

/// \file xlimited_scene.hpp
/// Abstracción reutilizable sobre `XlimitedField` + compositores (single/dual).
///
/// RESPONSABILIDAD: es una ESCENA de composición para la familia x-limited
/// (corkscrew/XYLimited): posee UNO O DOS playfields de scroll (`XLimitedPlayfield`),
/// un lienzo HUD opcional (`CanvasPlayfield`), sprites y los compositores que
/// emiten el Copper. NO es el algoritmo: ese vive en `ScrollEngine`/playfield.
/// Ver `docs/engine/architecture/XYLIMITED_ALGORITMO_GENERICO.md` (crítica: el HUD y el
/// par fg/bg son conceptos de composición; el algoritmo debería poder aplicarse
/// a cualquier `Playfield`, incluido el HUD si se quisiera un panel con scroll).
///
/// Esta capa es la que un programa (o una librería de programación) usa para
/// montar una escena corkscrew sin re-implementar el orquestado: configuración
/// declarativa, banco de bloques generado, relleno inicial, pre-scroll, camino
/// de direcciones para validación y composición single o DPF. El `main.cpp` de
/// la demo queda como un consumidor fino de esta escena.
///
/// Incluye además:
///   - `xlimited_build_blocks_bitmap`: construye el BlocksBitmap de Steger
///     (banco interleaved 320px) a partir de un generador de words por fila,
///     independiente del juego.
///   - `XlimitedSceneConfig`: configuración declarativa (geometría, mapa,
///     dual/parallax y camino de scroll).
///   - `XlimitedScene`: orquesta `update`/`fill`/`pre_scroll`/`compose`/`install`
///     para uno o dos playfields.
///
/// Reglas del engine: sin heap dinámico, sin RTTI, gnu++23. Los mapas y paletas
/// los aporta la aplicación (arrays estáticos o `MemoryBlock`).
///
/// ```text
///   XlimitedScene = ESCENA (composición, NO algoritmo)
///   ┌────────────────────────────────────────────────────────────────────┐
///   │ XLimitedPlayfield fg ─┐                                             │
///   │ XLimitedPlayfield bg ─┼──► compositores (single / dual) ──────► Copper (listas)
///   │ CanvasPlayfield HUD ──┤            ▲                                │
///   │ sprites (SpriteManager)┘            │                                │
///   └────────────────────────────────────────────────────────────────────┘
///   ciclo por frame: update → fill / pre_scroll → compose → install
///   El ALGORITMO (corkscrew/XYLimited) vive en ScrollEngine/XlimitedField, no aquí.
/// ```

#include <eng/core/math/sinetable.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/util/expected.hpp>
#include <eng/core/util/noncopyable.hpp>
#include <eng/field/actor_target.hpp>
#include <eng/field/playfield.hpp>
#include <eng/field/scroll_layer.hpp>
#include <eng/field/scroll_plan.hpp>
#include <eng/field/surface.hpp>
#include <eng/field/xlimited.hpp>
#include <eng/graphics/frame_plan.hpp>
#include <eng/graphics/sprite_manager.hpp>
#include <eng/scene/actor_types.hpp>
#include <eng/memory/arena.hpp>
#include <eng/memory/memory_manager.hpp>

namespace eng::playfield {


/// Generador de la word de una fila de un tile simbólico (glyph, variant, row,
/// plane). El caller incrusta su paleta/base/transparencia en el callback.
using BlocksRowFn = eng::u16 (*)(eng::u8 glyph, eng::u8 variant, eng::u8 row, eng::u8 plane);

/// Construye el banco de bloques interleaved (BlocksBitmap de Steger, 320 px de
/// ancho, 40 bytes por planelínea) con `tile_count` tiles de
/// `tile_width`×`tile_height` dispuestos en `(tile % (320/tile_width), tile/...)`.
/// Devuelve un `MemoryBlock` en Chip RAM (inválido si no hay memoria).
inline eng::Block<eng::TileBankTag> xlimited_build_blocks_bitmap(
    MemoryManager& memory,
    eng::u8 planes,
    eng::u16 tile_width,
    eng::u16 tile_height,
    eng::u16 tile_count,
    BlocksRowFn row_fn) {
    const eng::u32 src_bytes_per_row = 320u / 8u; // 40
    const eng::u32 blocks_per_row = 320u / tile_width;
    // El banco crece con `tile_count`, NO con el 256 fijo del original de Steger
    // (que solo reservaba un area de 320x256 = ~320 tiles a 16px). Con maps reales
    // de cientos de tiles hay que reservar las planelineas necesarias:
    //    filas_bloque = ceil(tile_count / blocks_per_row)
    //    planelineas   = filas_bloque * (tile_height*planes)
    // `draw_block_job` direcciona `(block/20, block%20)` sin wrap en Y, así que no
    // hay que tocar el blit: solo el tamaño del buffer fisico.
    const eng::u32 block_rows = (tile_count + blocks_per_row - 1u) / blocks_per_row;
    const eng::u32 height =
        block_rows * (static_cast<eng::u32>(tile_height) * planes); // planelineas totales
    const eng::u32 bytes = src_bytes_per_row * height;
    eng::Block<eng::TileBankTag> block = memory.chip().reserve<eng::TileBankTag>(bytes, 16);
    if (!block.valid() || row_fn == nullptr) return block;
    eng::u8* data = block.view.data();
    for (eng::u32 i = 0u; i < bytes; ++i) data[i] = 0u;
    for (eng::u16 tile = 0; tile < tile_count; ++tile) {
        const eng::u8 glyph = static_cast<eng::u8>(tile & 15u);
        const eng::u8 variant = static_cast<eng::u8>((tile >> 4u) & 3u);
        const eng::u16 bx = tile % blocks_per_row;
        const eng::u16 by = tile / blocks_per_row;
        const eng::u32 base_pl = static_cast<eng::u32>(by) *
                                 (static_cast<eng::u32>(tile_height) * planes) * src_bytes_per_row;
        for (eng::u16 row = 0; row < tile_height; ++row) {
            for (eng::u8 plane = 0; plane < planes; ++plane) {
                const eng::u16 word = row_fn(glyph, variant, static_cast<eng::u8>(row), plane);
                for (eng::u16 w = 0; w < tile_width / 16u; ++w) {
                    const eng::u16 out_word = (w == 0) ? word
                        : static_cast<eng::u16>(word ^ 0x0ff0u);
                    const eng::u32 planeline = static_cast<eng::u32>(row) * planes + plane;
                    const eng::u32 off = (base_pl + planeline * src_bytes_per_row) +
                        bx * (tile_width / 8u) + w * 2u;
                    data[off] = static_cast<eng::u8>(out_word >> 8);
                    data[off + 1] = static_cast<eng::u8>(out_word & 0xff);
                }
            }
        }
    }
    return block;
}

/// **Convierte un banco planar de tilemap** (`TilemapView`: `[tile][row][plane]` en words)
/// al **BlocksBitmap interleaved** que consume `XLimitedPlayfield` (40 B por planelínea).
/// `bank_stride_words` es el stride del tile en el asset; `tile_width` 16. Permite que un
/// tilemap registrado en `Assets` alimente el camino X-Limited sin una segunda fuente de tiles.
/// \param memory gestor con el que reservar el banco Chip.
/// \param planes planos por tile (1..6).
/// \param tile_width ancho del tile en px (16).
/// \param tile_height alto del tile en px.
/// \param tile_count número de tiles del banco.
/// \param bank banco planar de origen.
/// \param bank_stride_words palabras por tile en `bank`.
/// \return bloque Chip listo para `blocks_prebuilt` (vacío si no cabe).
inline eng::Block<eng::TileBankTag> xlimited_build_blocks_bitmap_from_planar(
    MemoryManager& memory,
    eng::u8 planes,
    eng::u16 tile_width,
    eng::u16 tile_height,
    eng::u16 tile_count,
    const eng::u16* bank,
    eng::u16 bank_stride_words) {
    const eng::u32 src_bytes_per_row = 320u / 8u;
    const eng::u32 blocks_per_row = 320u / tile_width;
    const eng::u32 block_rows = (tile_count + blocks_per_row - 1u) / blocks_per_row;
    const eng::u32 height = block_rows * tile_height * planes;
    const eng::u32 bytes = src_bytes_per_row * height;
    eng::Block<eng::TileBankTag> block = memory.chip().reserve<eng::TileBankTag>(bytes, 16);
    if (!block.valid() || bank == nullptr || tile_width != 16u || bank_stride_words == 0u) {
        return block;
    }
    eng::u8* data = block.view.data();
    for (eng::u32 i = 0u; i < bytes; ++i) data[i] = 0u;
    for (eng::u16 tile = 0u; tile < tile_count; ++tile) {
        const eng::u16 bx = tile % 20u;
        const eng::u16 by = tile / 20u;
        const eng::u32 base_pl = by * tile_height * planes * src_bytes_per_row;
        for (eng::u16 row = 0u; row < tile_height; ++row) {
            for (eng::u8 plane = 0u; plane < planes; ++plane) {
                const eng::u16 word = bank[tile * bank_stride_words + row * planes + plane];
                const eng::u32 planeline = row * planes + plane;
                const eng::u32 off = base_pl + planeline * src_bytes_per_row + bx * 2u;
                data[off] = word >> 8;
                data[off + 1u] = word & 0xffu;
            }
        }
    }
    return block;
}
/// Banco a partir de un tilebank INDEXADO REAL (pipeline EHB de 201).
///
/// Diferencia clave con `xlimited_build_blocks_bitmap`: la `row_fn` del método
/// generativo solo admite 64 glyph × 4 variant = 256 tiles, insuficiente para
/// maps reales de cientos de tiles (201 tiene 1149). Aquí el banco se construye
/// desde el tilebank crudo `tile_{t}[r*16+c]` (1 byte por píxel, stride fijo
/// `stride`, índice EHB 0..63 en convención BASES-PRIMERO) leyendo por índice de
/// tile completo, sin descomponer en glyph/variant.
///
/// Conversión EHB -> planos interleaved (mismo mapeo que fill_planes de 201):
/// el índice `v` ya es el número de color EHB absoluto, así que el bit p (0..5)
/// del índice es el bit del plano p (bit 5 = half). No hay ningún base-offset
/// extra que incrustar (a diferencia de pf_plane_row de 107).
inline eng::Block<eng::TileBankTag> xlimited_build_blocks_bitmap_from_indexed(
    MemoryManager& memory,
    eng::u8 planes,
    eng::u16 tile_width,
    eng::u16 tile_height,
    eng::u16 tile_count,
    eng::TileBankBytes indexed,
    eng::u32 stride) {
    const eng::u32 src_bytes_per_row = 320u / 8u; // 40 (BLOCKSWIDTH/8)
    const eng::u32 blocks_per_row = 320u / tile_width;
    const eng::u32 block_rows = (tile_count + blocks_per_row - 1u) / blocks_per_row;
    const eng::u32 height =
        block_rows * (static_cast<eng::u32>(tile_height) * planes); // planelineas totales
    const eng::u32 bytes = src_bytes_per_row * height;
    eng::Block<eng::TileBankTag> block = memory.chip().reserve<eng::TileBankTag>(bytes, 16);
    if (!block.valid() || indexed.empty()) return block;
    eng::u8* data = block.view.data();
    for (eng::u32 i = 0u; i < bytes; ++i) data[i] = 0u;
    const eng::u32 tw8 = tile_width / 8u; // bytes por planelínea de tile (2 a 16px)
    for (eng::u16 tile = 0; tile < tile_count; ++tile) {
        const eng::u16 bx = tile % blocks_per_row;
        const eng::u16 by = tile / blocks_per_row;
        const eng::u32 base_pl = static_cast<eng::u32>(by) *
                                 (static_cast<eng::u32>(tile_height) * planes) * src_bytes_per_row;
        const eng::u8* src = indexed.data() + static_cast<eng::u32>(tile) * stride;
        for (eng::u16 row = 0; row < tile_height; ++row) {
            // 16 píxeles = 1 word por plano (bit 15..0, MSB primero como en Amiga).
            for (eng::u8 plane = 0; plane < planes; ++plane) {
                const eng::u16 bit = static_cast<eng::u16>(1u << plane);
                eng::u16 word = 0;
                for (eng::u16 c = 0; c < tile_width && c < 16u; ++c) {
                    const eng::u8 v = src[static_cast<eng::u32>(row) * tile_width + c];
                    if ((v & bit) != 0) word = static_cast<eng::u16>(word | (0x8000u >> c));
                }
                const eng::u32 planeline = static_cast<eng::u32>(row) * planes + plane;
                const eng::u32 off = (base_pl + planeline * src_bytes_per_row) + bx * tw8;
                data[off] = static_cast<eng::u8>(word >> 8);
                data[off + 1] = static_cast<eng::u8>(word & 0xff);
            }
        }
    }
    return block;
}

/// Referencia a un banco de bloques X-Limited: puede ser **propio** (reservado en
/// Chip RAM por los builders) o **aliaseado** a un `incbin` de solo lectura
/// (`blocks_prebuilt`). Transporta la vista del dominio y el `MemoryKind`, de modo
/// que el campo nunca guarda un `MemoryBlock` crudo. Solo lectura: el banco, una
/// vez construido o incrustado, no se escribe.
struct XlimitedTileBank {
    eng::TileBankBytes view {};
    eng::MemoryKind kind = eng::MemoryKind::Any;

    [[nodiscard]] constexpr bool valid() const { return !view.empty(); }
    /// Las words interleaved del banco (lo que consume el blit `draw_block`).
    [[nodiscard]] constexpr const eng::u16* words() const { return view.as_words().data(); }
};

/// Configuración declarativa de una escena corkscrew.
///
/// Overlay compuesto encima del campo de scroll (p. ej. un HUD o un panel).
/// Es una capa INDEPENDIENTE (`CanvasPlayfield`) recortada por el Copper en una
/// zona; NO forma parte del algoritmo de scroll. Por eso vive en la config de la
/// ESCENA (composición), no en la del playfield.
struct XlimitedOverlayConfig {
    eng::u16 height = 0;              // 0 = sin overlay. Resta filas al área VISIBLE
    eng::u8 planes = 0;               //   del campo, pero NO al anillo del scroll.
                                      // 0 = hereda `cfg.planes` (misma geometría ->
                                      // split de punteros conservador). Si != campo, la
                                      // zona conmuta la geometría (ModeSwitchZone/MI09).
    eng::PaletteWords palette {};     // paleta del overlay (0..2^planes-1)
};

/// Composición de DOS playfields (dual playfield / DPF) o de un scroll + un
/// lienzo plano (`fg_canvas`). Son ROLES de composición (profundidad/parallax),
/// no del algoritmo: el scroll XYLimited se aplica a cada playfield por separado.
struct XlimitedDualConfig {
    bool enabled = false;             // DPF: dos playfields (3+3 o con lienzo)
    bool fg_canvas = false;           // DPF heterogéneo: el "fg" es un CanvasPlayfield
    bool foreground_is_pf2 = false;   // true = PF2 (2º campo / lienzo fg) DELANTE
    // Ancho de la banda de guardia del lienzo FG (16 ó 32 px): la fila del lienzo
    // debe cubrir el fetch real del DDF del corkscrew (viewport_w/8 + 2 B) más la
    // guarda izquierda de 16 px que el fetch $30 desplaza fuera de la ventana.
    u16 fg_guard_px = 16;
                                      // (BPLCON2.PF2PRI). Para objetos sobre el BG.
    bool parallax_x = false;          // el segundo playfield a velocidad reducida en X
    eng::u8 parallax_x_div = 2;
    eng::u8 parallax_y_div = 1;       // 1 = comparte el split vertical
    // Raster colors opcionales (gradiente del color del patron de fondo). Orden
    // ASCENDENTE de linea. Requieren linear_display (sin split de Copper).
    eng::Span<const eng::playfield::XlimitedDualComposer::ColorZone> color_zones {};
};

/// Conductor de VALIDACIÓN (recorrido de las 8 direcciones del harness). Es un
/// andamiaje de demo/test, no un servicio del scroll; vive separado para que la
/// escena reutilizable no dependa de un "camino" concreto.
struct XlimitedPathConfig {
    eng::u8 effect = 0;               // 0=ciclo, 1..8=dirección única
    eng::u8 start_phase = 0;          // fase inicial del ciclo (0..7)
    eng::u32 phase_frames = 1000;     // frames por fase
    eng::s32 pre_scroll = 1024;       // px de pre-scroll para fases reversas/diagonales
};

/// Un solo campo (single) o dos (DPF). Para DPF, `planes` es la profundidad POR
/// playfield (3) y `dual.enabled=true`. Las tres sub-configs separan conceptos:
/// `hud` (overlay de composición), `dpf` (composición de capas), `path`
/// (validación). El scroll (geometría+algoritmo) es lo que queda plano.
template <class MapT = TileLayerMap>
struct XlimitedSceneConfigT {
    static_assert(TileMap<MapT>, "MapT debe cumplir TileMap");
    // --- Geometría del campo de scroll (intrínseca del playfield) -----------
    eng::u16 viewport_w = 320;
    eng::u16 viewport_h = 256;       // alto visible del playfield principal. CON split
                                     // de Copper (corkscrew, !linear_display) debe
                                     // ser <= 214: la línea de corte = DIWSTRT_y +
                                     // viewport_h - 1 = viewport_h + 40 y el WAIT
                                     // compara solo 8 bits. Canónico 208 (+ HUD para
                                     // ocupar 256). El compositor falla rápido si no.
    eng::u16 tile_width = 16;
    eng::u16 tile_height = 16;
    eng::u8 planes = 4;              // profundidad por playfield (4 single, 3 DPF)
    eng::u8 fetch_mode = 0;          // 0=normal, 1/2=BPL32, 3=BPL32+BPAGEM
    eng::u16 bitmap_width = 0;       // 0 = auto: viewport + EXTRAWIDTH
    eng::u16 visible_tile_bias_x = 0; // 1 = offset visible (0,0) empieza en map[0][0]
    eng::u16 visible_tile_bias_y = 0; // 1 = la guarda superior usa la última fila

    // --- Overlay (HUD/panel) compuesto encima ------------------------------
    XlimitedOverlayConfig hud {};

    // --- Mundo ---------------------------------------------------------------
    MapT map {};                     // mapa de PF1 (cells/wrap/edge)
    MapT map2 {};                    // mapa de PF2 (si dual y no vacío; si no, reusa map)
    eng::u16 tileset_count = 64;
    eng::Ref<const TileAnimator> animator {}; // overlays animados cocinados (T5; no propietario)
    /// Capa del animador con las **coberturas** (objetos estáticos sobre celdas
    /// vivas), o `0xff` si no hay. El parche la dibuja después de cada celda que
    /// tapa, no como capa normal, para respetar el orden del arte.
    eng::u8 cover_layer = 0xffu;
    BlocksRowFn fg_row_fn = nullptr; // generador de filas de PF1 (incrusta base/transparencia)
    BlocksRowFn bg_row_fn = nullptr; // generador de filas de PF2 (DPF)
    // Tilebank INDEXADO REAL (pipeline EHB): si se suministra, el banco se
    // construye con `xlimited_build_blocks_bitmap_from_indexed` leyendo tile por
    // tile completo (soporta cientos de tiles), en lugar de `*_row_fn` (que solo
    // admite 256 tiles por glyph×variant). Requiere planes=6 (EHB).
    eng::TileBankBytes indexed_tiles {}; // tilebank crudo (stride fijo, 1 B/píxel)
    eng::u32 indexed_stride = 0;            // bytes POR TILE (201: 16*16 = 256)
    // Banco de bloques YA interleaved X-Limited, producido en el host
    // (tools/amiga-tiles/amiga-tiles.mjs --xlimited) e incbinado en .MEMF_CHIP.
    // Evita la doble copia raw+interleaved en la Chip RAM del A500. Si se
    // suministra, `m_tiles[0]` (PF1) lo ALIA sin reservar arena (no cuenta como
    // copia en Chip RAM). El banco debe estar generado para `planes` (p. ej. 3
    // en DPF 8+8); ya no se exige planes==6 (EHB). En DPF homogéneo, PF2 usa su
    // propio `blocks_prebuilt2` si se da; si no, reutiliza `blocks_prebuilt`.
    const eng::u8* blocks_prebuilt = nullptr;
    eng::u32 blocks_prebuilt_size = 0;
    const eng::u8* blocks_prebuilt2 = nullptr;   // PF2 (DPF) si difiere del PF1
    eng::u32 blocks_prebuilt2_size = 0;

    // --- Composición (dual playfield / capas) -------------------------------
    XlimitedDualConfig dpf {};
    // --- Algoritmo (parámetros del scroll del playfield) --------------------
    eng::u8 max_step = 1;            // salto máx. px/frame por eje (ambos playfields).
                                     // El scroll se ejecuta como sub-pasos atómicos de
                                     // 1 px (paint-then-advance): nunca a medio pintar.
                                     // (por-playfield se ajusta con
                                     //  XLimitedPlayfield::set_scroll_step)
    eng::playfield::AxisPolicy y_mode = eng::playfield::AxisPolicy::Ring; // eje Y: Ring = corkscrew
                                     // (display_height = viewport_h + 2*tile_height); Off = X-only.
    eng::u16 display_height = 0;     // 0 = auto: viewport_h + 2*tile_height. Override del
                                     // ANILLO vertical (invariante §7 201): puede ser mayor
                                     // que el visible (p. ej. anillo 288 con visible 208) para
                                     // evitar la colisión de mapy y mantener el split en raster
                                     // esperable (≤ 255). Debe coincidir con ScrollConsts.
    bool linear_display = false;     // display LINEAL sin split (espejo del bucle): elimina la
                                     // limitación del comparador de 8 bits a costa de 2x blits.
                                     // Aplica a AMBOS playfields salvo que `dual_linear_field` los
                                     // seleccione por separado (DPF MIXTO: un campo corkscrew/split
                                     // + el otro lineal con Y independiente).
    eng::u8 dual_linear_field = 0;   // DPF: 0 = `linear_display` para ambos · 1 = lineal solo
                                     // field0 (PF1/map) · 2 = lineal solo field1 (PF2/map2).
                                     // El campo lineal (mirror) NO tiene split → su Y es libre;
                                     // el otro conserva el corkscrew (ring + split de Copper).
    eng::playfield::DirectionPolicy direction = eng::playfield::DirectionPolicy::Bidirectional; // política de dirección
    eng::playfield::AxisPolicy x_mode = eng::playfield::AxisPolicy::Ring; // eje X: Ring (XLimited) o
                                       // Finite (lineal acotado, sin guardas). Para un
                                       // juego de scroll Y largo con X corto (shooter).
    /// **Doble buffer opcional**: reserva un segundo ring por playfield y muestra el
    /// buffer copiado. El llamador debe ejecutar `replicate_to_display()` y `flip()`
    /// antes de `compose()`/`install()` en cada frame. El coste es un bitmap extra
    /// (p. ej. 76.032 B en 352×288×6) más la copia de las bandas tocadas; no reduce
    /// el trabajo de scroll/parche, así que se mide antes de activarlo por defecto.
    bool double_buffer = false;
    eng::u8 parallax_plane = 0xff;    // plano con parallax (RoboCod); 0xff = off
    eng::u8 parallax_div = 2;         // divisor de velocidad de ese plano

    // --- Conductor de validación (harness de las 8 direcciones) -------------
    XlimitedPathConfig path {};

    // --- Paleta --------------------------------------------------------------
    eng::PaletteWords palette {}; // 2^planes colores (single) o 16 (DPF: PF1 0..7, PF2 8..15)
    eng::u32 copper_bytes = 1536;
    // Raster colors del display single (en DPF se usan `dpf.color_zones`).
    eng::Span<const eng::playfield::RasterColorZone> color_zones {};

    // --- Sprites hardware (a nivel de escena) ------------------------------
    eng::u32 sprite_data_bytes = 0;   // 0 = sin sprites; si > 0, reserva DATA Chip
    bool sprites_armed = false;        // true = armar objetos una vez (WAIT temprano)
};

/// Alias del caso denso/disperso (`TileLayerMap`), retrocompatible.
using XlimitedSceneConfig = XlimitedSceneConfigT<TileLayerMap>;


/// Escena corkscrew reutilizable: uno o dos `XlimitedField` + compositor.
///
/// Uso típico:
///   XlimitedScene<ScrollConsts{16,16,kDh,kDph,4}> scene;  // geometría NTTP
///   scene.begin(memory, cfg);
///   scene.fill(backend, plan);          // relleno inicial (lotes)
///   scene.pre_scroll(backend, px_x, px_y);
///   // por frame:
///   scene.update_auto(plan, frame_index);   // o scene.update(plan, dx, dy)
///   backend.execute_frame_plan(plan);
///   scene.compose();
///   scene.install(backend);
///
/// `SC` (constantes a priori) se reenvían a los `XLimitedPlayfield<>` y de ahí
/// al `ScrollEngine`: hacen que las divisiones calientes del scroll usen
/// `fast_div` (sin `__udivsi3`). `ScrollConsts{}` (default) = geometría runtime.
/// Construye la `ModeSwitchZone` para un HUD cuya profundidad difiere del campo.
///
/// Mantiene el mismo `DDF` (la ventana de fetch no depende del nº de planos) y el
/// mismo ancho de fila, y recalcula `BPL1/2MOD` para `hud.planes`: como
/// `field.bpl1mod = row*field_planes - viewport/8 - modulo_offset`, el del HUD es
/// `field.bpl1mod - row*(field_planes - hud.planes)`. Si el campo es EHB (6 planos)
/// y el HUD no, el HUD baja a `hud.planes` en `BPLCON0`: **EHB lo selecciona BPLCON0**
/// (6 planos, HAM=0; AHRM 3.ª cap. 3 y `drawing.cpp:2741`), y la zona además fija
/// `BPLCON3=0` (bit 0 `ENBPLCN3`, ECS) para que el tramo no herede funciones ECS del campo.
inline graphics::ModeSwitchZone make_hud_mode_switch_zone(
    const PlayfieldHardwareView& field, const PlayfieldHardwareView& hud,
    eng::PaletteWords palette) {
    graphics::ModeSwitchZone z {};
    z.top = static_cast<eng::u16>((xlimited_detail::kDiwStrt >> 8u) + field.viewport_h);
    z.bplcon0 = graphics::composition::bplcon0_for(graphics::composition::SceneMode::Standard,
                                                   hud.planes);
    if (field.planes == 6u) { z.set_bplcon3 = true; z.bplcon3 = 0u; } // ENBPLCN3 off en el HUD
    z.set_bplcon1 = true; z.bplcon1 = 0u;
    z.ddfstrt = xlimited_detail::kDdfStrt;
    z.ddfstop = xlimited_detail::kDdfStop;
    const eng::s32 row = static_cast<eng::s32>(field.bitmap_bytes_per_row);
    const eng::s32 mod = static_cast<eng::s32>(field.bpl1mod) -
                         row * static_cast<eng::s32>(field.planes) +
                         row * static_cast<eng::s32>(hud.planes);
    z.bpl1mod = static_cast<eng::u16>(mod);
    z.bpl2mod = z.bpl1mod;
    z.planes = hud.planes;
    z.plane_bytes = field.bitmap_bytes_per_row; // interleaved: plano p a base + p*row
    z.bitplanes = eng::ChipPlaneView { hud.real_base, hud.plane_bytes };
    z.palette = palette;
    z.palette_colors = static_cast<eng::u8>(1u << hud.planes);
    return z;
}

template <ScrollConsts SC = ScrollConsts{}, class MapT = TileLayerMap, class Profile = ScrollProgressive>
class XlimitedScene : public eng::util::Noncopyable {
public:
    XlimitedScene() = default;

    /// Igual que `begin`, pero devolviendo el **motivo** del fallo.
    ///
    /// `begin()` (bool) es un wrapper de este metodo. Los consumidores que necesiten
    /// diagnostico (o que ya lleven `Result`) usan esta version; el motivo distingue
    /// argumento invalido de memoria agotada o limite de hardware.
    eng::util::Expected<void, eng::Result> begin_checked(MemoryManager& memory, const XlimitedSceneConfigT<MapT>& cfg) {
        m_cfg = cfg;
        if (cfg.planes == 0 || cfg.planes > 6) return eng::util::unexpected(eng::Result::InvalidArgument);
        if (cfg.blocks_prebuilt == nullptr && cfg.blocks_prebuilt2 == nullptr &&
            cfg.fg_row_fn == nullptr && cfg.indexed_tiles.empty()) return eng::util::unexpected(eng::Result::InvalidArgument);
        if (cfg.palette.empty()) return eng::util::unexpected(eng::Result::InvalidArgument);
        if (cfg.map.width == 0 && (cfg.map.wrap_x == 0 && cfg.map.wrap_y == 0)) return eng::util::unexpected(eng::Result::InvalidArgument);
        // Main viewport: el HUD se resta del total. El WAIT de la zona HUD cae en
        // `DIWSTRT_y + main`; el comparador del Copper es de 8 bits, así que debe
        // ser <= 255. Con HUD la ventana DIW queda abierta al total (main + hud).
        const eng::u16 main_h = static_cast<eng::u16>(cfg.viewport_h - cfg.hud.height);
        const bool hud_zone = cfg.hud.height != 0;
        const eng::u8 hud_planes = cfg.hud.planes != 0u ? cfg.hud.planes : cfg.planes;
        if (hud_zone) {
            if (cfg.hud.height > cfg.viewport_h) return eng::util::unexpected(eng::Result::InvalidArgument);
            if (hud_planes == 0u || hud_planes > 6u) return eng::util::unexpected(eng::Result::InvalidArgument);
            if (static_cast<eng::u32>(static_cast<eng::u16>(xlimited_detail::kDiwStrt >> 8u)) + main_h > 255u) {
                return eng::util::unexpected(eng::Result::HardwareLimit);
            }
            // El lienzo del HUD se reserva con el layout de DISPLAY del campo
            // corkscrew (filas de viewport_w + guarda de fetch) pero con SU propia
            // profundidad `hud_planes`. Si coincide con el campo, la zona overlay
            // solo conmuta BPLxPT; si difiere, el compositor emite una
            // `ModeSwitchZone` que reprograma BPLCON0/BPLMOD (ver
            // XlimitedDisplayComposer::emit_full). La guarda izquierda de fetch
            // (16 px con fetch normal) queda fuera de la ventana visible; el HUD
            // dibuja su contenido desplazado esa guarda.
            const eng::u16 hud_w = static_cast<eng::u16>(
                cfg.viewport_w + (cfg.fetch_mode == 0u ? xlimited_detail::kExtraW32
                                                       : xlimited_detail::kExtraW64));
            if (!m_hud.begin(memory, {hud_w, cfg.hud.height, hud_planes})) return eng::util::unexpected(eng::Result::OutOfMemory);
        }
        const eng::u8 n = static_cast<eng::u8>(cfg.dpf.enabled && !cfg.dpf.fg_canvas ? 2 : 1);
        const eng::u16 tw = cfg.tile_width, th = cfg.tile_height;
        for (eng::u8 pf = 0; pf < n; ++pf) {
            // Banco de bloques de este playfield (PF0/PF1 o PF2 según `pf`):
            //   - PRE-CONSTRUIDO real (aliado, sin copia): `blocks_prebuilt` para
            //     PF0 y `blocks_prebuilt2` para PF1 (si falta, PF1 reusa PF0).
            //   - tilebank INDEXADO real (convierte índices a `planes` planos).
            //   - generativo (row_fn simbólico, ≤256 tiles por glyph×variant).
            const bool isPf0 = (pf == 0u);
            const eng::u8* pb = isPf0 ? cfg.blocks_prebuilt
                : (cfg.blocks_prebuilt2 != nullptr ? cfg.blocks_prebuilt2 : cfg.blocks_prebuilt);
            const eng::u32 pbSize = (pb == cfg.blocks_prebuilt2)
                ? cfg.blocks_prebuilt2_size : cfg.blocks_prebuilt_size;
            if (pb != nullptr) {
                // Alia la región incbin (no propietaria): no reserva Chip RAM. El
                // banco se generó en el host para `cfg.planes` planos (DPF: 3) con
                // layout X-Limited de 320 px; el engine solo lo direcciona.
                m_tiles[pf] = { eng::TileBankBytes { pb, pbSize }, eng::MemoryKind::Chip };
            } else if (isPf0 && !cfg.indexed_tiles.empty()) {
                // El builder indexado es **genérico en planos** (bit p del índice = plano p):
                // sirve para el pipeline EHB de 6 planos y para mundos estándar de 4/5
                // (el índice debe caber en `cfg.planes` bits). No se exige 6 planos.
                const eng::Block<eng::TileBankTag> bank = xlimited_build_blocks_bitmap_from_indexed(
                    memory, cfg.planes, tw, th, cfg.tileset_count,
                    cfg.indexed_tiles, cfg.indexed_stride);
                m_tiles[pf] = { bank.view.as_const(), bank.kind };
            } else {
                const BlocksRowFn fn = isPf0 ? cfg.fg_row_fn : cfg.bg_row_fn;
                if (fn == nullptr) return eng::util::unexpected(eng::Result::InvalidArgument); // cada campo necesita una fuente
                const eng::Block<eng::TileBankTag> bank = xlimited_build_blocks_bitmap(
                    memory, cfg.planes, tw, th, cfg.tileset_count, fn);
                m_tiles[pf] = { bank.view.as_const(), bank.kind };
            }
            if (!m_tiles[pf].valid()) return eng::util::unexpected(eng::Result::OutOfMemory);
            // Config del campo.
            XlimitedConfigT<MapT> fc;
            fc.map = (pf == 0) ? cfg.map : (cfg.map2.has_data() ? cfg.map2 : cfg.map);
            fc.tileset = m_tiles[pf].words();
            fc.tileset_count = cfg.tileset_count;
            fc.animator = isPf0 ? cfg.animator : eng::Ref<const TileAnimator>{};
            fc.cover_layer = isPf0 ? cfg.cover_layer : 0xffu;
            fc.planes = cfg.planes;
            fc.tile_width = tw;
            fc.tile_height = th;
            fc.viewport_w = cfg.viewport_w;
            fc.viewport_h = main_h; // el campo principal solo ve el main
            // El ANILLO del corkscrew se dimensiona para el viewport TOTAL (más el
            // staging de 2 bloques), NO para `main_h`: el HUD reduce solo el área
            // VISIBLE, pero el walk plane-shifted del scroll horizontal necesita el
            // anillo completo (18 bloques) para no colisionar `mapy` (hasta 17).
            fc.display_height = cfg.display_height != 0u
                ? cfg.display_height
                : static_cast<eng::u16>(cfg.viewport_h + Profile::y_staging_tiles() * th);
            fc.screens_x = 16;
            fc.screens_y = 16;
            fc.y_mode = cfg.y_mode;
            fc.direction = cfg.direction;
            fc.x_mode = cfg.x_mode;
            fc.parallax_plane = cfg.parallax_plane;
            fc.parallax_div = cfg.parallax_div;
            // DPF MIXTO: `dual_linear_field` selecciona qué playfield usa el
            // mirror (lineal, sin split → Y independiente); el otro conserva el
            // corkscrew (ring + split). Fuera de DPF se aplica `linear_display`.
            fc.linear_display = (cfg.dual_linear_field != 0u)
                ? (pf == (cfg.dual_linear_field - 1u)) : cfg.linear_display;
            fc.max_step = cfg.max_step;
            fc.bitmap_width = cfg.bitmap_width;
            fc.visible_tile_bias_x = cfg.visible_tile_bias_x;
            fc.visible_tile_bias_y = cfg.visible_tile_bias_y;
            fc.fetch_mode = cfg.fetch_mode;
            fc.double_buffer = cfg.double_buffer;
            if (!m_field[pf].begin(memory, fc)) return eng::util::unexpected(eng::Result::OutOfMemory);
        }
        // Compositores. Con franja HUD la ventana DIW queda abierta al TOTAL
        // (main + hud); la zona HUD solo cambia BPLxPT/modulos en su raster.
        const u16 diwstop = hud_zone
            ? xlimited_detail::diwstop_for_viewport(cfg.viewport_h)
            : xlimited_detail::diwstop_for_viewport(main_h);
        // DDFSTOP debe cubrir EXACTAMENTE el ancho visible (+1 palabra de guarda del
        // fetch): el DMA avanza por scanline `fetch_bytes + BPL1MOD`, y `BPL1MOD` se
        // calcula con `viewport_w/8` (ver `xlimited_playfield.hpp`, begin). Si el DDF
        // no coincide con el viewport (p. ej. el fijo de 320 en un viewport de 256),
        // cada línea deriva `fetch - viewport_w/8` bytes → el display lee planelíneas
        // como filas (barras horizontales). Paso de DDF = 8 unidades = 1 palabra de
        // 16 px; `$30 + 8*(viewport_w/16)` deja 1 palabra de guarda tras lo visible
        // (para 320 px da el canónico `$D0`). Misma derivación que
        // `graphics::composition::geometry_for`.
        const u16 ddfstop = static_cast<u16>(xlimited_detail::kDdfStrt +
                                             8u * (cfg.viewport_w / 16u));
        const eng::Ref<const graphics::SpriteManager> sprites =
            (cfg.sprite_data_bytes != 0) ? eng::Ref<const graphics::SpriteManager>(m_sprites)
                                         : eng::Ref<const graphics::SpriteManager>();
        if (cfg.dpf.enabled) {
            if (!m_dual.init(memory, {cfg.palette, cfg.copper_bytes, cfg.planes,
                cfg.dpf.foreground_is_pf2,
                xlimited_detail::kDiwStrt, diwstop,
                xlimited_detail::kDdfStrt, ddfstop,
                cfg.dpf.color_zones, sprites, cfg.sprites_armed})) return eng::util::unexpected(eng::Result::OutOfMemory);
        } else {
            if (!m_single.init(memory, {cfg.palette, cfg.copper_bytes, cfg.planes,
                xlimited_detail::kDiwStrt, diwstop,
                xlimited_detail::kDdfStrt, ddfstop,
                sprites, cfg.sprites_armed, cfg.color_zones})) return eng::util::unexpected(eng::Result::OutOfMemory);
        }
        if (cfg.sprite_data_bytes != 0) {
            if (!m_sprites.init(memory, cfg.sprite_data_bytes)) return eng::util::unexpected(eng::Result::OutOfMemory);
        }
        // FG como lienzo plano (DPF heterogéneo): el BG es el corkscrew, el FG un
        // CanvasPlayfield estático de viewport_w × viewport_h y `planes` bitplanes.
        // Bajo el DDF $30 ambos campos comparten fetch (viewport_w/8 + 2 B) y la
        // ventana visible empieza 16 px dentro de la fila → `row_bytes` cubre el
        // fetch + la guarda (fg_guard_px) y `x_offset_px` compensa la guarda.
        if (cfg.dpf.enabled && cfg.dpf.fg_canvas) {
            const u16 fg_row = (cfg.viewport_w + cfg.dpf.fg_guard_px) / 8u;
            if (!m_fg_canvas.begin(memory, {cfg.viewport_w, cfg.viewport_h, cfg.planes, fg_row, 16u})) return eng::util::unexpected(eng::Result::OutOfMemory);
        }
        m_phase_frame = 0;
        m_phase = cfg.path.start_phase; // fase inicial del ciclo (update_auto)
        if (cfg.hud.height != 0u) m_hud.clear(); // HUD limpio por defecto, sin trabajo del llamador
        // Destino de los actores BOB/CPU sobre el anillo (PF1). La base y el alto no
        // cambian con el scroll; la fila visible se corrige con `bob_y_offset`.
        m_actor_target = make_actor_target(m_field[0].render_view());
        m_initialized = true;
        return {};
    }

    /// Wrapper booleano de `begin_checked` (compatibilidad de la API existente).
    /// \param memory  gestor de memoria (reservas Chip de playfields/copper).
    /// \param cfg     config de la escena (mapa, geometría, DPF, ruta…).
    /// \return `false` si alguna reserva falla.
    bool begin(MemoryManager& memory, const XlimitedSceneConfigT<MapT>& cfg) {
        return begin_checked(memory, cfg).has_value();
    }

    /// Rellena la pantalla inicial (y el PF2 si dual) en lotes. Devuelve false
    /// si un plan no se pudo encolar o ejecutar.
    /// \param backend  el backend (ejecuta los planes por lotes).
    /// \param plan     plan de trabajo reutilizable.
    /// \return `false` si un plan no se pudo ejecutar.
    template <typename Backend>
    bool fill(Backend& backend, graphics::FramePlan& plan) {
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            plan.clear();
            plan.set_blit_budget_limits({8192, 16384, 4, 120});
            const eng::u16 cols = m_field[pf].bitmap_blocks_per_row();
            const eng::u16 rows = eng::playfield::AxisPolicy::Ring == m_cfg.y_mode ? m_field[pf].display_blocks_per_col()
                : static_cast<eng::u16>(m_cfg.viewport_h / m_cfg.tile_height);
            for (eng::u16 b = 0; b < rows; ++b) {
                for (eng::u16 a = 0; a < cols; ++a) {
                    if (plan.blit_job_count() >= 64) {
                        if (!backend.execute_frame_plan(plan)) return false;
                        plan.clear();
                        plan.set_blit_budget_limits({8192, 16384, 4, 120});
                    }
                    // add_draw espeja el bloque en modo lineal (2 jobs por bloque).
                    if (!m_field[pf].add_draw(plan, a * m_cfg.tile_width,
                        b * m_field[pf].block_planes_lines(), a, b)) return false;
                }
            }
            if (plan.blit_job_count() > 0) {
                if (!backend.execute_frame_plan(plan)) return false;
                plan.clear();
            }
        }
        return true;
    }

    /// Pre-scrolla los playfields hacia delante (derecha/abajo) para dar
    /// recorrido a las direcciones reversas. Ejecuta los planes en lotes.
    /// \param backend  el backend.
    /// \param plan     plan de trabajo reutilizable.
    /// \param px_x,px_y  píxeles de pre-scroll hacia delante por eje.
    /// \return `false` si un plan no se pudo ejecutar.
    template <typename Backend>
    bool pre_scroll(Backend& backend, graphics::FramePlan& plan, eng::s32 px_x, eng::s32 px_y) {
        plan.clear();
        plan.set_blit_budget_limits({8192, 16384, 4, 120});
        const eng::u8 n = fields();
        // X en **ráfaga** (geometría del cruce una vez por tramo): el pre-scroll es previo
        // al display, no hace falta pintar cada paso intermedio y los blits emitidos son
        // los mismos (`burst_right_px` ≡ pasos de `scroll_right`, HOST-034). En tramos de
        // 24 px por si el plan (máx. 128 jobs) no cupiera para todo el recorrido.
        if (px_x > 0) {
            eng::s32 remaining = px_x;
            while (remaining > 0) {
                const eng::s32 chunk = remaining > 24 ? 24 : remaining; // ∈ [1, 24]
                for (eng::u8 pf = 0; pf < n; ++pf) {
                    if (!m_field[pf].scroll_burst_right_px(plan, chunk)) return false;
                }
                remaining -= chunk;
                if (!backend.execute_frame_plan(plan)) return false;
                plan.clear();
                plan.set_blit_budget_limits({8192, 16384, 4, 120});
            }
        } else if (px_x < 0) {
            for (eng::s32 i = 0; i < -px_x; ++i) {
                for (eng::u8 pf = 0; pf < n; ++pf) {
                    if (!m_field[pf].scroll_left(plan)) return false;
                }
                if (plan.blit_job_count() >= 64) {
                    if (!backend.execute_frame_plan(plan)) return false;
                    plan.clear();
                    plan.set_blit_budget_limits({8192, 16384, 4, 120});
                }
            }
        }
        for (eng::s32 i = 0; i < px_y; ++i) {
            for (eng::u8 pf = 0; pf < n; ++pf) {
                if (!m_field[pf].scroll_down(plan)) return false;
            }
            if (plan.blit_job_count() >= 64) {
                if (!backend.execute_frame_plan(plan)) return false;
                plan.clear();
                plan.set_blit_budget_limits({8192, 16384, 4, 120});
            }
        }
        if (plan.blit_job_count() > 0) {
            if (!backend.execute_frame_plan(plan)) return false;
            plan.clear();
        }
        return true;
    }

    /// Desplazamiento explícito de 1 px (o 0) por eje, para un juego. Aplica el
    /// parallax configurado al PF2. Devuelve false si un borde bloqueó el avance.
    /// \param plan   plan del frame (recibe los blits de tira).
    /// \param dx,dy  desplazamiento por eje (signo = dirección).
    /// \param frame  contador de frame (gobierna el divisor del parallax X).
    /// \return `false` si un borde del mapa bloqueó el avance.
    bool update(graphics::FramePlan& plan, eng::s32 dx, eng::s32 dy, eng::u32 frame) {
        const eng::u8 n = fields();
        // Ambos playfields con el mismo paso (parallax opcional en X).
        // Cada playfield aplica su salto (≤ su max_step) como sub-pasos atómicos
        // de 1 px (paint-then-advance) → nunca muestra columnas/filas a medias.
        const bool pf2_x = !m_cfg.dpf.parallax_x || (frame % m_cfg.dpf.parallax_x_div) == 0u;
        for (int axis = 0; axis < 2; ++axis) {
            const bool isH = (axis == 0);
            const eng::s32 step = isH ? dx : dy;
            if (step == 0) continue;
            for (eng::u8 pf = 0; pf < n; ++pf) {
                if (isH && pf == 1 && !pf2_x) continue; // parallax en X del PF2
                const eng::s32 ddx = isH ? step : 0;
                const eng::s32 ddy = isH ? 0 : step;
                if (!m_field[pf].update_scroll(plan, ddx, ddy)) return false;
            }
        }
        return true;
    }

    /// Parchea las celdas animadas visibles que cambiaron de frame. Llamar tras
    /// `update()` y antes de ejecutar el plan (los jobs de scroll van primero).
    /// \param plan plan donde se encolan los parches.
    /// \param restore_background_layers máscara de capas que repintan el bloque
    ///        base antes del frame (evita restos de celdas transparentes).
    bool patch_animations(graphics::FramePlan& plan, eng::u8 restore_background_layers = 0u) {
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            if (!m_field[pf].patch_animations(plan, restore_background_layers)) return false;
        }
        return true;
    }

    /// Variante con **save-under por celda** (cache del surface, propiedad del
    /// llamador). El playfield sólo pide restaurar/capturar antes del overlay.
    /// \param plan plan donde se encolan los parches.
    /// \param restore_background_layers máscara de capas que repintan la base.
    /// \param saver cache de save-under de celdas vivas (referencia no propietaria).
    template <CellSaveUnder Saver>
    bool patch_animations(graphics::FramePlan& plan, eng::u8 restore_background_layers,
                          Saver& saver) {
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            if (!m_field[pf].patch_animations(plan, restore_background_layers, saver)) return false;
        }
        return true;
    }

    /// Variante con estadísticas de parche para telemetría; no se usa en la
    /// build normal.
    /// \param plan plan donde se encolan los parches.
    /// \param restore_background_layers máscara de capas que repintan la base.
    /// \param stats salida con el recuento del parche (`Ref` vacío = sin telemetría).
    bool patch_animations(graphics::FramePlan& plan, eng::u8 restore_background_layers,
                          eng::Ref<eng::playfield::TilePatchStats> stats) {
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            if (!m_field[pf].patch_animations(plan, restore_background_layers, stats)) return false;
        }
        return true;
    }

    /// Variante con estadísticas y save-under por celda.
    /// \param plan plan donde se encolan los parches.
    /// \param restore_background_layers máscara de capas que repintan la base.
    /// \param saver cache de save-under de celdas vivas (referencia no propietaria).
    /// \param stats salida con el recuento del parche (`Ref` vacío = sin telemetría).
    template <CellSaveUnder Saver>
    bool patch_animations(graphics::FramePlan& plan, eng::u8 restore_background_layers,
                          Saver& saver, eng::Ref<eng::playfield::TilePatchStats> stats) {
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            if (!m_field[pf].patch_animations(plan, restore_background_layers, saver, stats)) return false;
        }
        return true;
    }
    template <class Backend>
    bool draw_animation_stack(Backend& backend, graphics::FramePlan& plan,
                              const TileLayerStack& stack,
                              eng::s16 only_map_row = -1, eng::s16 screen_y = -1) {
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            if (!m_field[pf].draw_animation_stack(backend, plan, stack, only_map_row, screen_y)) return false;
        }
        return true;
    }

    /// Pasada inicial de capas vivas con save-under por celda.
    /// \param backend backend que ejecuta los lotes.
    /// \param plan plan reutilizable.
    /// \param stack pila de capas vivas.
    /// \param saver cache de save-under (referencia no propietaria).
    template <class Backend, CellSaveUnder Saver>
    bool draw_animation_stack(Backend& backend, graphics::FramePlan& plan,
                              const TileLayerStack& stack, Saver& saver) {
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            if (!m_field[pf].draw_animation_stack(backend, plan, stack, saver)) return false;
        }
        return true;
    }

    template <class Backend>
    bool draw_animation_occluders(Backend& backend, graphics::FramePlan& plan,
                                  const TileLayerStack& stack,
                                  eng::Span<const graphics::DirtyRect> dirty) {
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            if (!m_field[pf].draw_animation_occluders(backend, plan, stack, dirty)) return false;
        }
        return true;
    }

    /// Avanza el camino configurado (1 px/frame según `effect`/`phase`). En las
    /// fases con componente negativa y diagonales el scroll inverso queda
    /// bloqueado en el borde 0 (no falla). Devuelve el dx/dy aplicados por referencia.
    /// La fase del ciclo se avanza con un contador incremental (sin `frame /
    /// phase_frames` por frame) y la tabla de Lissajous es constexpr: el dedo
    /// principal NO paga divisiones.
    bool update_auto(graphics::FramePlan& plan, eng::u32 frame, eng::s32& dx, eng::s32& dy) {
        dx = 0; dy = 0;
        eng::u32 phase;
        if (m_cfg.path.effect != 0) {
            phase = static_cast<eng::u32>(m_cfg.path.effect - 1);
        } else {
            // Equivalente a floor(frame/phase_frames) módulo 8 (mismo instante de
            // transición), sin división por frame: contador por fase.
            const eng::u32 pff = m_cfg.path.phase_frames ? m_cfg.path.phase_frames : 1u;
            if (m_phase_frame >= pff) { m_phase_frame = 0u; m_phase = static_cast<eng::u8>((m_phase + 1u) & 7u); }
            ++m_phase_frame;
            phase = m_phase;
        }
        switch (phase) {
            case 0: dx = 1; dy = 0; break;
            case 1: dx = -1; dy = 0; break;
            case 2: dx = 0; dy = 1; break;
            case 3: dx = 0; dy = -1; break;
            case 4: dx = (frame & 1u) ? 1 : 0; dy = (frame & 1u) ? 0 : 1; break;
            case 5: dx = (frame & 1u) ? -1 : 0; dy = (frame & 1u) ? 0 : -1; break;
            case 6: case 7: {
                const eng::u8 fx = static_cast<eng::u8>((phase == 7u) ? (frame + 32u) : frame);
                const eng::s32 sx = kSin[fx];
                const eng::s32 sy = kSin[kLissY[fx & 63u]];
                dx = (sx > 20) ? 1 : (sx < -20 ? -1 : 0);
                dy = (sy > 20) ? 1 : (sy < -20 ? -1 : 0);
                if (dx == 0 && dy == 0) dx = 1;
                break;
            }
            default: dx = 1; dy = 0; break;
        }
        return update(plan, dx, dy, frame);
    }

    /// `true` si la escena tiene doble buffer (uno por playfield).
    constexpr bool double_buffered() const noexcept { return m_cfg.double_buffer; }

    /// Replica en los buffers visibles las bandas tocadas por `source`.
    /// Sin doble buffer es un no-op. Llamar antes de `flip()` y antes de limpiar
    /// el plan; si no se conserva el plan, usar `replicate_full_to_display()`.
    template <typename Backend>
    bool replicate_to_display(Backend& backend, const graphics::FramePlan& source) {
        if (!m_cfg.double_buffer) return true;
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            if (!m_field[pf].replicate_to_display(backend, source)) return false;
        }
        return true;
    }

    /// Fallback de réplica completa (ring entero) cuando no se conserva el plan.
    template <typename Backend>
    bool replicate_full_to_display(Backend& backend) {
        if (!m_cfg.double_buffer) return true;
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) {
            if (!m_field[pf].replicate_full_to_display(backend)) return false;
        }
        return true;
    }

    /// Presenta el buffer replicado: invierte display/render en cada playfield.
    /// Debe ejecutarse antes de `compose()`/`install()`; el siguiente frame dibuja
    /// en el buffer que deja de mostrarse.
    void flip() {
        if (!m_cfg.double_buffer) return;
        const eng::u8 n = fields();
        for (eng::u8 pf = 0; pf < n; ++pf) m_field[pf].flip();
        m_actor_target = make_actor_target(m_field[0].render_view());
    }

    /// Fuerza la re-emision de la copperlist en el proximo `compose()`.
    void invalidate_composition() noexcept { m_dual.invalidate(); m_single.invalidate(); }

    /// Genera la copperlist del frame (single o dual) a partir del estado actual
    /// de los campos. Llámala tras ejecutar el plan. Con franja HUD, el
    /// compositor emite la zona inferior (playfield separado) tras el main.
    /// \return `true` si la copperlist se compuso; `false` si la escena no esta inicializada.
    bool compose() {
        if (!m_initialized) return false;
        m_single.set_sprite_placements(m_sprite_placements);
        m_dual.set_sprite_placements(m_sprite_placements);
        if (m_cfg.dpf.enabled) {
            if (m_cfg.dpf.fg_canvas) {
                return m_dual.compose(m_field[0].hardware_view(), m_fg_canvas.hardware_view());
            }
            return m_dual.compose(m_field[0].hardware_view(), m_field[1].hardware_view());
        }
        if (m_cfg.hud.height != 0) {
            const PlayfieldHardwareView field_view = m_field[0].hardware_view();
            const PlayfieldHardwareView hud_view = m_hud.hardware_view();
            XlimitedDisplayComposer::OverlayZone hud {
                hud_view,
                m_cfg.hud.palette,
                static_cast<eng::u8>(1u << hud_view.planes),
            };
            if (hud_view.planes != field_view.planes) {
                hud.use_mode_switch = true;
                hud.mode_switch = make_hud_mode_switch_zone(field_view, hud_view, m_cfg.hud.palette);
            }
            return m_single.compose(field_view, &hud);
        }
        return m_single.compose(m_field[0].hardware_view());
    }

    template <typename Backend>
    void install(Backend& backend) const {
        if (!m_initialized) return;
        if (m_cfg.dpf.enabled) m_dual.install(backend);
        else m_single.install(backend);
    }

    /// Toma el control del display e instala la primera copperlist (una vez). El lienzo
    /// HUD ya nace limpio en `begin`; dibújalo después de esta llamada si lo necesitas.
    template <typename Backend>
    void takeover(Backend& backend) {
        if (!m_initialized) return;
        if (m_cfg.dpf.enabled) m_dual.takeover(backend);
        else m_single.takeover(backend);
    }

    constexpr bool ok() const { return m_initialized; }

    /// Reinicia el auto-ciclo de fases (para el CICLO DE VIDA al conmutar
    /// técnica: la fase vuelve a start_phase y el contador a 0).
    void reset_auto() {
        m_phase_frame = 0;
        m_phase = m_cfg.path.start_phase;
    }
    constexpr eng::u8 fields() const {
        return (m_cfg.dpf.enabled && !m_cfg.dpf.fg_canvas) ? 2u : 1u;
    }
    /// Configuración declarativa de la escena (la lee `handle()` para arrancarla). El juego la fija
    /// con `set_config(...)` **antes** de registrarla en el `App` (si no, `begin` arranca sin ella).
    [[nodiscard]] constexpr const XlimitedSceneConfigT<MapT>& config() const { return m_cfg; }
    constexpr void set_config(const XlimitedSceneConfigT<MapT>& cfg) noexcept { m_cfg = cfg; }

    // -------------------------------------------------------------------------
    // Contrato UNIFORME de capa de scroll (igual que `StripScrollLayer`): un
    // juego declara la configuración (conocida en compilación) y el `App` la
    // arranca y la conduce por frame con `add_scroll_layer`. El juego no llama a
    // `update`/`compose`/`install` ni ve el `FramePlan`.
    // -------------------------------------------------------------------------

    /// **Sigue la cámara del juego** (posición en px de mundo; `y` puede ser `nullptr`): el `App`
    /// lee su delta por frame. Es el vocabulario de juego (una posición, no un registro).
    void track_camera(const eng::s32* x, const eng::s32* y = nullptr) noexcept {
        m_cam_x = x;
        m_cam_y = y;
    }

    /// Fija la posición de referencia de la cámara sin emitir scroll. Se usa
    /// cuando la escena ya está pre-posicionada y el primer `advance_layer` no
    /// debe aplicar el delta desde cero.
    void sync_camera() noexcept {
        m_prev_x = (m_cam_x != nullptr) ? *m_cam_x : 0;
        m_prev_y = (m_cam_y != nullptr) ? *m_cam_y : 0;
    }

    /// **Conduce la escena un frame** siguiendo la cámara registrada: `update` (delta) → blit →
    /// `compose` → `install`. Lo usa `App::add_scroll_layer`; el juego no lo llama.
    /// **Avanza el scroll sin componer ni instalar** (modo compuesto por el `App`): `update` +
    /// blit. Tras él, los campos reflejan la posición nueva y sus vistas son las vivas. `false` si
    /// la escena no está lista.
    template <typename Backend>
    bool advance_layer(Backend& backend) noexcept {
        if (!m_initialized) return false;
        const eng::s32 x = (m_cam_x != nullptr) ? *m_cam_x : 0;
        const eng::s32 y = (m_cam_y != nullptr) ? *m_cam_y : 0;
        const eng::s32 dx = x - m_prev_x;
        const eng::s32 dy = y - m_prev_y;
        m_prev_x = x;
        m_prev_y = y;
        m_layer_plan.clear();
        m_layer_plan.set_blit_budget_limits({8192, 16384, 4, 120});
        if (!update(m_layer_plan, dx, dy, m_layer_frame) ||
            !backend.execute_frame_plan(m_layer_plan)) {
            m_initialized = false; // deja de conducir; el `runstatus` lo refleja en el juego
            return false;
        }
        ++m_layer_frame;
        return true;
    }

    /// **Conduce la escena un frame**: avanza el scroll (`advance_layer`) → **BOB de
    /// actores** → `compose` → `install`. El plan de BOB lo aporta la capa de sprites con
    /// `attach_sprite_plan` (o `emit_sprite_director`); se ejecuta después del scroll y
    /// antes de componer, para que el BOB caiga sobre el campo ya desplazado.
    /// Lo usa `App::add_scroll_layer` (la capa autónoma); el juego no lo llama.
    template <typename Backend>
    void frame_from_source(Backend& backend) noexcept {
        if (!advance_layer(backend)) return;
        if (m_sprite_plan_ext.valid()) {
            if (m_sprite_plan_ext->blit_job_count() != 0u &&
                !backend.execute_frame_plan(*m_sprite_plan_ext)) {
                m_initialized = false;
                return;
            }
            m_sprite_plan_ext->clear();
        }
        if (!compose()) {
            m_initialized = false;
            return;
        }
        install(backend);
    }


    /// Palabras de Copperlist que emite la escena (presupuesto del compositor single/dual).
    constexpr u16 copper_words() const {
        return m_cfg.dpf.enabled ? m_dual.copper_words() : m_single.copper_words();
    }
    /// Telemetría del compositor: emisiones completas y parcheos aceptados.
    [[nodiscard]] constexpr eng::u32 debug_full_emits() const noexcept {
        return m_cfg.dpf.enabled ? m_dual.debug_full_emits() : m_single.debug_full_emits();
    }
    [[nodiscard]] constexpr eng::u32 debug_patch_hits() const noexcept {
        return m_cfg.dpf.enabled ? m_dual.debug_patch_hits() : m_single.debug_patch_hits();
    }
    /// Depuración: puntero al copper activo y palabras usadas. En DPF devuelve el
    /// bloque del composer dual (vía correcta para trazar el display; NO leer COP1LC).
    const u16* debug_active_copper() const {
        return m_cfg.dpf.enabled ? m_dual.debug_active_copper() : m_single.debug_active_copper();
    }
    /// ¿El split es siempre esperable con esta configuración (viewport <= 215)?
    /// Si es true, `linear_display` es innecesario: el modo split canónico usa
    /// 1 blit por operación y no tiene artefacto.
    constexpr bool split_always_waitable() const {
        return m_field[0].split_always_waitable();
    }

    // -------------------------------------------------------------------------
    // Acceso por ROL a los playfields (nunca por índice). Las primitivas de
    // dibujo pertenecen a cada playfield: `bg().set_pixel(...)`,
    // `fg().add_world_bitmap(...)`, etc. `fg` solo existe en modo dual.
    // -------------------------------------------------------------------------
    XLimitedPlayfield<SC, MapT, Profile>& bg() { return m_field[0]; }
    const XLimitedPlayfield<SC, MapT, Profile>& bg() const { return m_field[0]; }
    /// Segundo XLimited (DPF 3+3 homogéneo). En `fg_canvas` usa `canvas_fg()`.
    XLimitedPlayfield<SC, MapT, Profile>& fg() { return m_field[1]; }
    const XLimitedPlayfield<SC, MapT, Profile>& fg() const { return m_field[1]; }
    /// Rasterizador de los lienzos de la escena (FG/HUD): el backend declara sus
    /// capacidades y la app elige la política (patrón de `Scene::set_raster`; ver
    /// demo 215). Con `kBlitterRaster` los rects grandes del FG van por Blitter
    /// D-only (el lienzo con guarda desplaza la x en `fill_rect_hw`).
    void set_raster(eng::Ref<playfield::Rasterizer> r, const playfield::RasterPolicy& policy = {}) {
        m_fg_canvas.set_rasterizer(r);
        m_fg_canvas.set_raster_policy(policy);
    }

    /// Instala el motor de **relleno de rect por hardware** (Blitter D-only) en el
    /// lienzo FG. Lo usa `BlitterRaster`; sin sink cae a CPU (`draw_span`).
    void set_rect_fill_sink(playfield::RectFillSink sink) { m_fg_canvas.set_rect_fill_sink(sink); }

    /// FG como lienzo plano (DPF heterogéneo: `dual && fg_canvas`). Dibuja aquí
    /// (una vez en init) con las primitivas; el contenido es estático.
    CanvasPlayfield& canvas_fg() { return m_fg_canvas; }
    const CanvasPlayfield& canvas_fg() const { return m_fg_canvas; }
    /// Sprites hardware (a nivel de escena): delante de los playfields, paleta
    /// COLOR16-31. Configura con `set(u8, SpriteConfig)`; la DATA en `sprite_data()`.
    graphics::SpriteManager& sprites() { return m_sprites; }
    const graphics::SpriteManager& sprites() const { return m_sprites; }

    /// Bloque DATA de sprites (Chip) reservado por la escena. La copia de los
    /// pixeles sigue siendo responsabilidad del juego; el bloque es la fuente
    /// que consumen los placements.
    [[nodiscard]] eng::ChipView<eng::SpriteTag> sprite_data_view() const noexcept {
        return m_sprites.sprite_data_view();
    }
    /// Words mutables del bloque DATA de sprites (setup del arte).
    [[nodiscard]] auto sprite_words() noexcept { return m_sprites.sprite_words(); }

    /// **Contexto de emisión de sprites/actores de esta escena**: display, anillo y
    /// destino BOB. Los `SpriteDesc` usan coordenadas de pantalla; el BOB necesita la
    /// fila del anillo (`display_offset`) y el bitmap del playfield como destino.
    /// \return contexto con `targets` (PF1), `display_top`, `ring_height`, `bob_y_offset`
    ///         y `clip` del anillo. El `Span` apunta a un miembro de la escena: válido
    ///         mientras la escena viva.
    [[nodiscard]] eng::scene::ActorEmitContext sprite_context() const noexcept {
        eng::scene::ActorEmitContext ctx {};
        ctx.targets = eng::Span<const graphics::BobTarget> {&m_actor_target, 1u};
        ctx.display_top = xlimited_detail::kDiwStrt >> 8u;
        ctx.ring_height = m_cfg.display_height;
        ctx.bob_y_offset = static_cast<eng::s16>(m_field[0].display_offset());
        ctx.clip = graphics::DirtyRect {0, 0, static_cast<eng::s16>(m_field[0].viewport_w()),
                                        static_cast<eng::s16>(m_field[0].display_height())};
        return ctx;
    }

    /// **Liga el plan de BOB del frame**: la capa de sprites emite a él y la escena lo
    /// ejecuta entre el scroll y `compose` (`frame_from_source`). El plan lo posee el
    /// llamador y debe sobrevivir hasta el final del frame; se limpia tras ejecutarlo.
    /// \param plan  plan de blits con los BOB degradados/forzados del frame.
    void attach_sprite_plan(graphics::FramePlan& plan) noexcept { m_sprite_plan_ext = plan; }
    /// Suelta el plan externo (p. ej. al desmontar la capa de sprites).
    void detach_sprite_plan() noexcept { m_sprite_plan_ext.reset(); }

    /// Compone un frame de `SpriteDirector` y publica sus placements en la copperlist.
    /// `SpriteDirector` es la fachada pública; la escena no expone `SpriteManager`.
    /// Los BOB degradados/forzados se añaden al plan interno y se ejecutan en
    /// `frame_from_source` (tras el scroll, antes de componer).
	/// \tparam Director fachada de sprites (`SpriteDirector`); debe ofrecer
	///         `emit(FramePlan&, ActorEmitContext&)` y `placements()`.
	/// \param plan plan del frame aportado por el llamador (debe sobrevivir hasta
	///        `frame_from_source`); evita un `FramePlan` fijo (~17 KB) en la escena.
	template <class Director>
	auto emit_sprite_director(Director& director, graphics::FramePlan& plan) noexcept {
		plan.clear();
		auto report = director.emit(plan, sprite_context());
		set_sprite_placements(director.placements());
		attach_sprite_plan(plan);
		return report;
	}

    /// Actualiza posiciones (y DATA animada) de sprites simples sin reemitir la
    /// composición. Limpia el plan de BOB del frame anterior: si el refresh falla, el
    /// llamador hace `emit_sprite_director` y ese plan lo sustituye.
    /// \tparam Director fachada con `refresh_positions(ctx)` y `placements()`.
    /// \param director fachada con `refresh_positions(ctx)` y `placements()`.
    /// \return `false` si la escena no admite actualización solo-posición; el
    ///         llamador debe usar `emit_sprite_director`.
    template <class Director>
    [[nodiscard]] bool refresh_sprite_director(Director& director,
						   graphics::FramePlan& plan) noexcept {
        plan.clear();
        if (!director.refresh_positions(sprite_context())) {
            return false;
        }
        set_sprite_placements(director.placements());
        attach_sprite_plan(plan);
        return true;
    }

    /// Plan de trabajo reutilizable de la escena (scroll/parches; tambien lo usa el
    /// LevelPresenter como plan de actores tras advance_layer). Un solo uso por frame.
    [[nodiscard]] graphics::FramePlan& scratch_plan() noexcept { return m_layer_plan; }
    [[nodiscard]] const graphics::FramePlan& scratch_plan() const noexcept {
        return m_layer_plan;
    }

    /// **Placements de sprite HW del frame** (multiplexado vertical). Vacio = usa el
    /// `SpriteManager` como hasta ahora. Se reenvia al compositor en `compose()`; la lista
    /// debe seguir viva hasta el final del frame y venir ordenada por `vstart`.
    void set_sprite_placements(eng::Span<const graphics::HwSpritePlacement> placements) noexcept {
        m_sprite_placements = placements;
    }


    /// Superficie de dibujo sobre el playfield de scroll (coordenadas de mundo;
    /// para objetos fijos convierte con `screen_to_world_x/y`). Es el contexto de
    /// dibujo con clip; `Playfield` no dibuja.
    Surface bg_surface() {
        return Surface(m_field[0], {0, 0, m_field[0].width(), m_field[0].display_height()});
    }
    /// Destino BOB del anillo de PF1 (render, no display).
    [[nodiscard]] const graphics::BobTarget& actor_target() const noexcept { return m_actor_target; }

    /// Vista de colocación de un sprite de mapa sobre el ring de PF1.
    ///
    /// Evita que cada demo reconstruya a mano `MapSpriteView` (viewport, ring,
    /// wrap y tamaño del destino): el sprite se posiciona con el contrato de
    /// `place_map_sprite`. `target_w/target_h` son el bitmap destino (p. ej.
    /// `m_bob_target.width/height`).
    /// \param target_w ancho del bitmap destino en píxeles.
    /// \param target_h alto del bitmap destino en píxeles (anillo completo).
    /// \return vista lista para `place_map_sprite`/`draw_map_sprite`.
    [[nodiscard]] graphics::MapSpriteView map_sprite_view(u16 target_w, u16 target_h) const noexcept {
        const XLimitedPlayfield<SC, MapT, Profile>& field = m_field[0];
        return graphics::MapSpriteView {
            field.mapposx(),
            field.display_offset(),
            static_cast<u16>(field.map_width_blocks() * m_cfg.tile_width),
            static_cast<u16>(field.display_height()),
            m_cfg.viewport_w,
            m_cfg.viewport_h,
            target_w,
            target_h,
            static_cast<u16>(field.display_height()),
        };
    }

    /// Superficie de dibujo sobre el lienzo HUD (coordenadas de lienzo = pantalla). El
    /// lienzo nace limpio a negro en `begin`; dibuja el contenido después.
    Surface hud_surface() {
        return Surface(m_hud, {0, 0, m_hud.width(), m_hud.height()});
    }
    /// Superficie de dibujo sobre el FG lienzo (DPF heterogéneo).
    Surface canvas_fg_surface() {
        return Surface(m_fg_canvas, {0, 0, m_fg_canvas.width(), m_fg_canvas.height()});
    }
    /// Playfield del HUD (lienzo plano en la franja inferior). Solo válido si
    /// `cfg.hud.height > 0`. Dibuja aquí (una vez en init) con las primitivas.
    CanvasPlayfield& hud() { return m_hud; }
    const CanvasPlayfield& hud() const { return m_hud; }
    constexpr bool has_hud() const { return m_cfg.hud.height != 0; }

private:
    /// Tabla de seno Q8 generada en COMPILE-TIME (patrón `LissYTable`): cambiar
    /// la amplitud o el número de pasos es solo instanciar otro `SineTable<Amp>`.
    /// Sustituye al array de 64 valores escritos a mano (mismos valores a ±1).
    ///
    /// Definida FUERA de la clase (no `inline constexpr`): el `inline constexpr`
    /// con el `ct_array`+lambda de `SineTable` dispara un ICE de gcc 16.x en
    /// x86_64 (`tsubst_expr`); la definición out-of-class lo evita y es
    /// equivalente (constant-initialized).
    static eng::SineTable<64> kSin;

    /// Tabla constexpr de `(i*7/10)&63` para la fase Lissajous: evita la
    /// división `/10` por frame (se calcula en compile-time con `ct_array`).
    static constexpr eng::ct_array<eng::u8, 64> kLissY {
        [](eng::usize i) { return static_cast<eng::u8>((static_cast<eng::u32>(i) * 7u) / 10u) & 63u; }
    };

    XlimitedSceneConfigT<MapT> m_cfg {};
    XLimitedPlayfield<SC, MapT, Profile> m_field[2] {};
    CanvasPlayfield m_hud {};        // franja HUD (lienzo plano, si hud_height>0)
    CanvasPlayfield m_fg_canvas {};  // FG lienzo plano (DPF heterogéneo)
    graphics::SpriteManager m_sprites {};
    eng::Span<const graphics::HwSpritePlacement> m_sprite_placements {};
    graphics::BobTarget m_actor_target {};      ///< destino BOB/CPU del anillo (PF1)
    eng::Ref<graphics::FramePlan> m_sprite_plan_ext {}; ///< plan de BOB de la capa de sprites (no propietario)
    XlimitedTileBank m_tiles[2] {};
    XlimitedDisplayComposer m_single {};
    XlimitedDualComposer m_dual {};
    bool m_initialized = false;
    eng::u32 m_phase_frame = 0;      // frames transcurridos en la fase actual
    eng::u8 m_phase = 0;             // fase activa del ciclo (0..7)

    // Contrato de capa (`handle`/`track_camera`): plan propio + cámara seguida (posición px).
    graphics::FramePlan m_layer_plan {};
    const eng::s32* m_cam_x = nullptr;
    const eng::s32* m_cam_y = nullptr;
    eng::s32 m_prev_x = 0;
    eng::s32 m_prev_y = 0;
    eng::u32 m_layer_frame = 0;
};

// Definición out-of-class de la tabla de seno (constant-initialized). Ver la
// nota del miembro `kSin`: evita el ICE de gcc 16.x con `inline constexpr` en
// x86_64; es equivalente a la inicialización en la clase.
template <ScrollConsts SC, class MapT, class Profile>
eng::SineTable<64> XlimitedScene<SC, MapT, Profile>::kSin{};

} // namespace eng::playfield
