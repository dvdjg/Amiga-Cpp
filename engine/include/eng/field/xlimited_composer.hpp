#pragma once

/// \file xlimited_composer.hpp
/// Compositores de display de XLimited/corkscrew: `RasterColorZone`,
/// `XlimitedDisplayComposer` (single) y `XlimitedDualComposer` (DPF). Definido aparte de
/// `xlimited_base.hpp`; `xlimited.hpp` es la cabecera de familia.

#include <eng/core/types/ptr.hpp>
#include <eng/field/field_display.hpp>
#include <eng/field/xlimited_playfield.hpp>
#include <eng/graphics/composition/limits.hpp>
#include <eng/setup/coherence.hpp>

namespace eng::playfield {

/// Compositor mínimo para XLimited/corkscrew (single playfield interleaved).
///
/// Es la única capa que toca BPLCON0/BPLCON1/BPLxPT/BPLMOD/DIW/DDF. A
/// diferencia de `DpfDisplayComposer` no gestiona dos playfields; sí emite el
/// **split vertical** del corkscrew (segundo juego de BPLxPT a la fila 0 del
/// bucle de display cuando `view.split_active`). Paleta al inicio del frame y
/// doble buffer de copperlist. Úsalo así:
///
///   XlimitedDisplayComposer comp;
///   comp.init(memory, {palette, 1536, planes});
///   comp.compose(field.hardware_view());
///   comp.install(backend);
///
/// El compositor emite la lista completa en **dos bloques** (`copper::DoubleBuffer`)
/// y alterna el activo: `compose()` vuelve a emitir la lista entera en el bloque
/// inactivo (DMACON/BPLCON/DIW/DDF/paleta/punteros) y `install()` publica
/// `COP1LC`. NO parchea words sueltos: el parcheo de 13 words existe solo en
/// `TileScrollScene::patch_copper` (`drivers/tile_scroll.hpp`). Re-emitir cuesta mas
/// que parchear, pero deja la lista final auditable; unificarlo es F1 de
/// `docs/guides/roadmap/NORMALIZACION_REPO.md`.
/// Zona de color por raster (raster colors): en la línea `line` el registro `reg`
/// pasa a `color`. Las zonas deben venir en orden ASCENDENTE de línea. Requieren
/// un display SIN split de Copper (`linear_display`) para no desordenar el raster.
/// Compartida por los compositores single y dual.
struct RasterColorZone {
    u16 line = 0;
    /// Destino del MOVE de la zona (el modelo tipado del Copper: `color_register`).
    copper::RegisterOffset reg = copper::color_register(0u);
    u16 color = 0;
};

/// Construye una zona de color por raster para el registro COLOR`index`.
constexpr RasterColorZone raster_color(u16 line, u8 color_index, u16 color) {
    return { line, copper::color_register(color_index), color };
}

class XlimitedDisplayComposer {
public:
    using ColorZone = RasterColorZone;

    struct Config {
        eng::PaletteWords palette {}; // 2^planes colores (8/16/32/64 segun planes 3..6)
        u32 copper_bytes = 1536;
        u8 planes = 4; // rango 3..6 (3=8c, 4=16c, 5=32c, 6=EHB/DPF 3+3)
        u16 diwstrt = xlimited_detail::kDiwStrt;
        u16 diwstop = xlimited_detail::kDiwStop;
        u16 ddfstrt = xlimited_detail::kDdfStrt;
        u16 ddfstop = xlimited_detail::kDdfStop;
        eng::Ref<const graphics::SpriteManager> sprites {}; // opcional
        // Si true, arma los sprites una vez en una línea temprana (objetos); si false,
        // usa `emit_into` (un WAIT por vstart, para multiplexado/rearme por línea).
        bool sprites_armed = false;
        // Raster colors opcionales (gradiente del color del patrón de fondo).
        eng::Span<const ColorZone> color_zones {};
    };

    /// \param memory  gestor de memoria (doble buffer de copperlist en Chip).
    /// \param cfg     config del display (paleta, registros, sprites opcionales).
    /// \return `false` si no cabe el doble buffer o la paleta esta vacia.
    bool init(MemoryManager& memory, const Config& cfg) {
        m_cfg = cfg;
        if (!m_copper.begin(memory, cfg.copper_bytes) || cfg.palette.empty()) return false;
        m_initialized = true;
        return true;
    }

    /// Compone el frame sin overlay (wrapper de `compose(view, nullptr)`).
    /// \param view  vista de hardware del playfield principal.
    /// \return `false` si la vista no es válida o la emisión falla.
    bool compose(const PlayfieldHardwareView& view) {
        return compose(view, nullptr);
    }

    /// **Placements de sprite hardware del frame** (multiplexado vertical). Si la lista no
    /// esta vacia sustituye al `SpriteManager` como fuente de los sprites: el compositor
    /// emite la primera config de cada canal en la linea temprana y los rearmes por
    /// `vstart`, y desactiva los canales sin placement (evita fantasmas del frame previo).
    /// La lista debe venir ordenada por `vstart` no decreciente.
    void set_sprite_placements(eng::Span<const graphics::HwSpritePlacement> placements) noexcept {
        m_placements = placements;
    }

    /// Fuerza una re-emision completa en el proximo `compose()` (p. ej. tras configurar sprites).
    void invalidate() noexcept { m_copper_initialized = false; }



    /// Zona OVERLAY genérica: un playfield SEPARADO mostrado en la franja inferior
    /// de la ventana (raster `DIWSTRT_y + view.viewport_h` en adelante). Es un
    /// MECANISMO del display (cambiar BPLCON1/BPL1/2MOD/BPLxPT + paleta en un
    /// raster fijo); no es específico de HUD. El HUD como patrón (texto/marcas)
    /// se compone a NIVEL DE ESCENA como un `CanvasPlayfield` + `Surface`, y se
    /// pasa aquí como la zona overlay. La escena mantiene la ventana DIW abierta
    /// a su tamaño total y la zona solo programa la franja en el raster de corte.
    struct OverlayZone {
        PlayfieldHardwareView view;    // playfield del overlay (canvas)
        eng::PaletteWords palette {};  // paleta del overlay (0..2^planes-1), opcional
        u8 palette_colors = 0;         // nº de colores a emitir (0 = ninguno)
        // Si el overlay NO comparte geometría con el campo (distinto nº de planos),
        // esta zona conmuta BPLCON0/BPLCON4/BPLMOD + punteros en un WAIT (MI09). Si
        // comparte geometría se usa el split de punteros conservador (BitplaneSplit),
        // que no reprograma BPLCON0/DDF/BPLMOD a mitad de frame.
        bool use_mode_switch = false;
        graphics::ModeSwitchZone mode_switch {};
    };

    /// Compone el frame, con la zona overlay opcional (HUD/lienzo) en la franja inferior.
    /// \param view  vista de hardware del playfield principal.
    /// \param hud   zona overlay (o `nullptr`); si trae `palette`, se emite en el raster de corte.
    /// \return `false` si la vista no es válida o la emisión falla.
    bool compose(const PlayfieldHardwareView& view, eng::Ref<const OverlayZone> hud) {
        if (!m_initialized || !view.bitplanes.valid()) return false;
        if (!valid_view(view)) return false;
        if (!m_copper_initialized) {
            // Primer frame: emitir la lista completa en AMBOS bloques y dejar activo
            // el ultimo (patron de `copper::DoubleBuffer`).
            if (!emit_full(view, hud)) return false;
            m_copper.flip();
            if (!emit_full(view, hud)) return false;
            m_copper.flip();
            m_copper_initialized = true;
            return true;
        }
        if (!patch(view)) {
            // **Cambio de estructura** (p. ej. altas/bajas de placements o paso de lista vacía a
            // con sprites): reemitir los DOS bloques. Si solo se reescribiera el inactivo, el
            // activo conservaría los handles de slot viejos y el `patch()` del frame siguiente
            // parchearía palabras que no son las del MOVE esperado (misma lección que
            // `XlimitedDualComposer::compose`). El coste extra solo ocurre al cambiar la
            // estructura, no en el camino por frame.
            if (!emit_full(view, hud)) return false;
            m_copper.flip();
            if (!emit_full(view, hud)) return false;
            m_copper.flip();
            return true;
        }
        m_copper.flip();
        return true;
    }

    /// **Camino caliente** de un campo simple: reescribe BPLCON1, punteros de
    /// planos y POS/CTL de sprites en la lista inactiva. Solo se usa si la última
    /// emisión registró una estructura simple (sin split/HUD/zonas de color y con
    /// placements externos); si no, el llamador reemite.
    [[nodiscard]] bool patch(const PlayfieldHardwareView& view) noexcept {
        if (!m_ok || !m_patch_view || view.split_active) {
            return false;
        }
        const eng::Span<u16> w = m_copper.inactive_span();
        copper::patch_data(w, m_patch_bplcon1, view.bplcon1);
        for (u8 p = 0u; p < view.planes; ++p) {
            const Address<MemoryKind::Chip> base =
                (view.bg_plane_base.valid() && p == view.parallax_plane)
                    ? view.bg_plane_base
                    : view.real_base;
            const Address<MemoryKind::Chip> addr =
                base + view.planeaddx +
                p * view.bitmap_bytes_per_row;
            copper::patch_data(w, m_patch_planes[p][0],
                               (addr.value >> 16u));
            copper::patch_data(w, m_patch_planes[p][1],
                               (addr.value & 0xffffu));
        }
        if (!m_sprite_patch.patch(w, m_placements)) {
            return false;
        }
        ++m_patch_hits;
        // **No** se hace `flip()` aquí: `compose()` es el único punto que avanza el doble
        // buffer tras parchear (un flip extra dejaría activo el bloque viejo y la imagen
        // quedaría congelada salvo el HUD/bitmap leído por punteros estáticos).
        return true;
    }

    /// Toma el control del display e instala la primera copperlist (una vez).
    /// \param backend  el backend.
    template <typename Backend>
    void takeover(Backend& backend) const {
        if (m_initialized && m_copper_initialized) {
            m_copper.takeover(backend);
        }
    }

    /// Publica (`COP1LC`) el bloque inactivo ya compuesto.
    /// \param backend  el backend.
    template <typename Backend>
    void install(Backend& backend) const {
        if (m_initialized && m_copper_initialized) {
            m_copper.install(backend);
        }
    }

    constexpr bool ok() const { return m_ok; }
    [[nodiscard]] constexpr eng::u32 debug_full_emits() const noexcept { return m_full_emits; }
    [[nodiscard]] constexpr eng::u32 debug_patch_hits() const noexcept { return m_patch_hits; }
    constexpr u16 copper_words() const { return m_copper_words; }
    /// Depuración: puntero al bloque de copper activo.
    const u16* debug_active_copper() const {
        return m_copper_initialized ? m_copper.active_words() : nullptr;
    }

    /// **Cabecera de composición** reutilizable: geometría estática del campo (DMACON/BPLCONx/
    /// BPLxMOD/DIW/DDF + paleta). La posee quien compone; p. ej. `scene::RasterLayout` puede emitir
    /// su banda y dejar que el driver aporte solo los punteros que cambian por frame
    /// (`emit_scroll_pointers`). Es el corte §4/§5 de `PLAYFIELD_SCROLL_ARCHITECTURE.md`.
    template <class Sched>
    void emit_header(Sched& sched, const PlayfieldHardwareView& view) const {
        emit_display_header(sched, view);
    }

    /// **Intenciones por frame** del driver de scroll: reapunta los planos a la base actual de la
    /// superficie, SIN tocar BPLCON0/DDF/módulos (los posee la composición). Un driver de scroll es
    /// esto: la geometría es de la composición; el driver aporta los punteros que van cambiando.
    template <class Sched>
    void emit_scroll_pointers(Sched& sched, const PlayfieldHardwareView& view) const {
        // Fuente única de los punteros de una superficie: la misma que usa `scene::RasterLayout`.
        emit_view_pointers(sched, view);
    }

private:
    static constexpr u16 pointer_high_word(u8 plane) {
        return static_cast<u16>(21u + plane * 4u);
    }
    static constexpr u16 pointer_low_word(u8 plane) {
        return static_cast<u16>(23u + plane * 4u);
    }

    bool valid_view(const PlayfieldHardwareView& v) const {
        if (!v.bitplanes.valid() || v.planes == 0 || v.planes > 6) return false;
        if (v.bitmap_bytes_per_row == 0) return false;
        if (v.bitmap_height == 0) return false;
        if (v.display_height == 0 || v.display_offset >= v.display_height) return false;
        if (v.viewport_w == 0 || v.viewport_h == 0) return false;
        // Validación genérica BPLMOD: debe ser bitmap_bytes_per_row*planes - viewport_w/8 - modulo_offset
        // No se valida con literal 320; se comprueba que bpl1mod no excede el total.
        if (v.plane_bytes < static_cast<u32>(v.bitmap_bytes_per_row * v.bitmap_height * v.planes)) return false;
        // Split: la fila del wrap cae dentro de la ventana y no sobrepasa el buffer.
        if (v.split_active && v.split_line >= v.viewport_h) return false;
        // LÍMITE OCS (fallo RÁPIDO): el WAIT del Copper compara solo 8 bits de línea
        // (0..255). Con split MÓVIL, la línea de corte máxima es
        // DIWSTRT_y + viewport_h - 1 = viewport_h + 40; debe quedar <= 255, luego el
        // campo visible debe ser <= 215. NO usar 256 (produce el wrap adelantado).
        // Canónico: 208 (13 filas de tile) + HUD si se quieren ocupar 256.
        if (v.split_active && static_cast<u16>(v.viewport_h + 40u) > 255u) return false;
        return true;
    }

    /// **Cabecera de composición** (geometría estática del campo): DMACON/BPLCONx/BPLxMOD/DIW/DDF
    /// + paleta. Es el corte §4/§5 de `PLAYFIELD_SCROLL_ARCHITECTURE.md`: la composición posee la
    /// geometría del tramo; el driver de scroll aporta solo los cambios por frame (los punteros de
    /// `emit_full`). Extraída para que una composición por bandas (`scene::RasterLayout`) pueda
    /// reutilizarla en vez de reescribir el display.
    template <class Sched>
    void emit_display_header(Sched& sched, const PlayfieldHardwareView& view) const {
        // Fuente única de la cabecera (la misma que usa `scene::RasterLayout`).
        FieldHeaderConfig h {};
        u16 sprite_dma = m_cfg.sprites.valid() ? m_cfg.sprites->dma_bits() : 0u;
        if (!m_placements.empty()) sprite_dma |= 0x0020u; // SPREN para placements externos
        h.dmacon = static_cast<u16>(copper::DmaSetClear | copper::DmaMaster |
                                    copper::DmaCopper | copper::DmaBitplane | sprite_dma);
        // BPLCON0 por el constructor único (`bplcon0_for`): BPU = planos del view; con 6
        // planos y HAM=DPF=0 el chipset entra en **EHB** (AHRM 3.ª cap. 3 "Color selection
        // in Extra Half Brite mode"; WinUAE `drawing.cpp:2741`), sin bit propio en BPLCON0.
        h.bplcon0 = graphics::composition::bplcon0_for(graphics::composition::SceneMode::Standard,
                                                       view.planes);
        h.bplcon1 = view.bplcon1;
        // PF1P/PF2P = 100: los sprites van delante del playfield. Con `$000` el
        // playfield tapa todos los sprites (AHRM 3.ª, tabla 7-2; el `$24` es el
        // ejemplo canónico de `MOVE.W #$0024,BPLCON2`); sin sprites se deja `$000`
        // para no alterar la prioridad relativa de playfields. La ruta dual ya
        // aplica la misma regla al componer BPLCON2.
        const bool sprites_visible =
            !m_placements.empty() ||
            (m_cfg.sprites.valid() && m_cfg.sprites->any_enabled());
        h.bplcon2 = sprites_visible ? 0x0024u : 0x0000u;
        // BPLCON3 (0x106, ECS): bit 0 `ENBPLCN3` = habilita las funciones ECS extendidas
        // (AHRM Appendix C; `drawing.cpp:2999`). **No** selecciona EHB: el half-brite sale
        // de BPLCON0 (6 planos) y el bit que lo anula es `KILLEHB` (bit 9). Se escribe para
        // fijar el estado ECS de forma determinista en el tilebank de la 201.
        h.set_bplcon3 = (view.planes == 6u);
        h.bplcon3 = 0x0001u;
        h.bpl1mod = view.bpl1mod;
        h.bpl2mod = view.bpl2mod;
        h.diwstrt = m_cfg.diwstrt;
        h.diwstop = m_cfg.diwstop;
        h.ddfstrt = m_cfg.ddfstrt;
        h.ddfstop = m_cfg.ddfstop;
        // Paleta primero: si el split está en una línea alta, los MOVEs de color
        // deben aplicar al inicio del frame y no tras el WAIT del split.
        h.palette = m_cfg.palette;
        emit_field_display_header(sched, h);
    }

    bool emit_full(const PlayfieldHardwareView& view, eng::Ref<const OverlayZone> hud = {}) {
        ++m_full_emits;
        copper::SchedulerT<false> sched { m_copper.inactive_block() };
        emit_display_header(sched, view);
        emit_scroll_pointers(sched, view);
        m_sprite_patch.reset();
        // La zona HUD es estatica (mismo lienzo/paleta cada frame): sus MOVEs de split
        // quedan en ambos bloques y `patch()` solo reescribe scroll y sprites del campo.
        m_patch_view = !view.split_active && m_cfg.color_zones.empty() &&
                       !m_placements.empty() &&
                       !(m_cfg.sprites.valid() && m_cfg.sprites->any_enabled());
        if (m_patch_view) {
            m_patch_bplcon1 = sched.move_at(copper::Register::BPLCON1, view.bplcon1);
            for (u8 p = 0u; p < view.planes; ++p) {
                const Address<MemoryKind::Chip> base =
                    (view.bg_plane_base.valid() && p == view.parallax_plane)
                        ? view.bg_plane_base
                        : view.real_base;
                const Address<MemoryKind::Chip> addr =
                    base + view.planeaddx +
                    p * view.bitmap_bytes_per_row;
                m_patch_planes[p][0] = sched.move_at(
                    copper::bitplane_pointer_high_register(p),
                    (addr.value >> 16u));
                m_patch_planes[p][1] = sched.move_at(
                    copper::bitplane_pointer_low_register(p),
                    (addr.value & 0xffffu));
            }
        }
        // Sprites hardware (delante de los playfields): SPRxCTL/POS/PT + paleta 16-31.
        // Van ANTES de los WAITs de raster (color zones/split/HUD) para no retroceder
        // la línea de espera; el armado de objetos usa un único WAIT temprano.
        if (!m_placements.empty()) {
            sched.emit_palette(m_cfg.palette, 16, 16); // paleta de sprites (COLOR16-31)
            if (!graphics::SpriteManager::emit_placements_patchable(
                    sched, m_placements, 32u, m_sprite_patch)) {
                graphics::SpriteManager::emit_placements_into(sched, m_placements, 32u, {},
                                                              {}, true);
            }
        } else if (m_cfg.sprites.valid() && m_cfg.sprites->any_enabled()) {
            sched.emit_palette(m_cfg.palette, 16, 16); // paleta de sprites (COLOR16-31)
            if (m_cfg.sprites_armed) {
                // Objetos: un solo WAIT temprano evita WAITs >255 y la fragilidad de
                // rearmar por línea (DK: sprites en la mitad inferior del playfield).
                m_cfg.sprites->emit_armed_into(sched, 32u);
            } else {
                m_cfg.sprites->emit_into(sched);
            }
        }
        // Raster colors: WAIT en cada línea + MOVE del color (orden ASCENDENTE).
        // Requieren un display lineal (sin split de Copper) para no desordenar el raster.
        for (eng::usize z = 0; z < m_cfg.color_zones.size(); ++z) {
            const ColorZone& zone = m_cfg.color_zones[z];
            sched.wait_line(zone.line);
            sched.move(zone.reg, zone.color);
        }
        // Split vertical del corkscrew: al llegar a `split_line` filas dentro de
        // la ventana, los punteros vuelven a la fila 0 del bucle de display.
        // Limitación OCS: el comparador de WAIT del Copper usa 8 bits con
        // semántica ">=" (vpos&0xFF >= vcmp, SIN bit V8; verificado en
        // WinUAE-DBG/custom.cpp coppercomp), por lo que una línea raster>255 no se
        // puede esperar con precisión: el WAIT dispara en la primera coincidencia
        // del byte bajo (línea raster-256) y el original (XYLimited) también
        // degrada a 255. Se recorta a 255: la banda de 1..41 filas al pie muestra
        // el wrap adelantado (inherente al chipset; ver AMIGA_8WAY_SCROLLING.md §12).
        // NOTA: NO usar wait_line_safe aquí (port de CopWaitSafe, par 0xffdf/0xfffe):
        // ese doble-WAIT tampoco compara V8 en este emulador y produce recortes
        // incorrectos. La limitación es del comparador, no del overflow.
        u16 raster = 0;
        if (view.split_active) {
            raster = static_cast<u16>((m_cfg.diwstrt >> 8u) + view.split_line);
            const u8 wait = raster > 0xffu ? 0xffu : static_cast<u8>(raster);
            sched.wait_line(wait);
            for (u8 p = 0; p < view.planes; ++p) {
                const Address<MemoryKind::Chip> base =
                    (view.bg_plane_base.valid() && p == view.parallax_plane) ? view.bg_plane_base
                                                                             : view.real_base;
                const Address<MemoryKind::Chip> addr =
                    base + view.planeaddx + view.split_planeaddy +
                    p * view.bitmap_bytes_per_row;
                sched.move_bitplane_pointer(p, addr);
            }
        }
        // El blanking de abajo solo si no estorba con un split en línea alta.
        if (hud.valid()) {
            if (hud->use_mode_switch) {
                // Geometría DISTINTA (p. ej. HUD con menos planos que el campo):
                // `ModeSwitchZone` reprograma BPLCON0/BPLCON4/BPLCON1/DDF/BPLMOD y
                // los punteros en un WAIT, en el orden canónico (MI09).
                sched.emit_mode_switch_zone(hud->mode_switch);
            } else {
            // Zona HUD como SPLIT DE PUNTEROS con geometría IDÉNTICA al campo
            // corkscrew: en el raster `DIWSTRT_y + view.viewport_h` solo se
            // cambian BPLxPT (+ BPLCON1=0 para anular el fine scroll y, si hay
            // paleta propia, sus colores). El lienzo del HUD COMPARTE el layout
            // del campo (planos, filas de viewport_w + guarda, DDFSTRT y BPLMOD
            // del campo), por lo que NO se reprograman BPLCON0/DDF/BPLMOD a mitad
            // de frame. El split vertical del corkscrew ya conmuta punteros a mitad
            // de frame con la MISMA geometría y funciona; esta zona replica ese
            // patrón conmutando al lienzo del HUD.
            const u16 hud_raster = static_cast<u16>((m_cfg.diwstrt >> 8u) + view.viewport_h);
            sched.wait_line(hud_raster > 0xffu ? 0xffu : static_cast<u8>(hud_raster));
            sched.move(copper::Register::BPLCON1, 0x0000);
            for (u8 p = 0; p < hud->view.planes; ++p) {
                const Address<MemoryKind::Chip> addr =
                    hud->view.real_base + static_cast<u32>(p) * hud->view.bitmap_bytes_per_row;
                sched.move_bitplane_pointer(p, addr);
            }
            if (!hud->palette.empty()) {
                sched.emit_palette(hud->palette, 0, hud->palette_colors);
            }
            }
        } else if (!view.split_active || raster < 0xf8u) {
            sched.wait_line(0xf8);
            sched.move(copper::Register::COLOR00, 0x0000);
        }
        sched.end();
        m_copper_words = sched.words_used();
        // Validación de setup (capa 2 de `COHERENCIA_DE_SETUP.md`): la cabecera del
        // compositor puede escribir `BPLCON3` (ECS), así que se comprueba contra ECS;
        // END, registros escribibles y orden de WAITs. Si no es ejecutable, no se publica.
        //
        // **Se valida UNA vez**: la estructura de la lista la fija el setup y `compose()`
        // puede correr cada frame (scroll) re-emitiéndola idéntica; recorrerla entera por
        // frame era coste puro (el pico medido en la 120/201: ~200 k ciclos/frame). El flag
        // `sched.ok()` (barato) sí se reevalúa siempre.
        m_ok = sched.ok();
        if (m_ok && !m_setup_checked) {
            m_ok = eng::setup::check_copper_list(sched.data(), sched.words_used(),
                                                 eng::hw::Chipset::ECS).ok();
            m_setup_checked = true;
        }
        return m_ok;
    }

    Config m_cfg {};
    eng::Span<const graphics::HwSpritePlacement> m_placements {};
    copper::DoubleBuffer m_copper {};
    u16 m_copper_words = 0;
    bool m_initialized = false;
    bool m_copper_initialized = false;
    bool m_setup_checked = false; ///< la validación de setup corre una vez (estructura fija)
    bool m_ok = false;
    graphics::SpritePatchTable m_sprite_patch {};
    eng::u32 m_full_emits = 0u;
    eng::u32 m_patch_hits = 0u;
    copper::MoveSlot m_patch_bplcon1 {};
    copper::MoveSlot m_patch_planes[6][2] {};
    bool m_patch_view = false;
};

/// Compositor dual playfield (DPF 3+3) para dos `XLimitedPlayfield` (corkscrew).
///
/// PF1 usa los planos de hardware 1,3,5 y PF2 los 2,4,6 (cada playfield es un
/// bitmap interleaved independiente de profundidad `planes_per_field`). Ambos
/// comparten `BPLCON1` (dos nibbles de fine scroll), `BPLCON2` (prioridad) y el
/// split vertical (misma `display_height` y, si scrollean juntos en Y, misma
/// `split_line`). Cada playfield conserva su `planeaddx` (parallax en X posible).
class XlimitedDualComposer {
public:
    using ColorZone = RasterColorZone;

    struct Config {
        eng::PaletteWords palette {};      // 16 colores: PF1 0..7, PF2 8..15
        u32 copper_bytes = 1536;
        u8 planes_per_field = 3;           // 3+3 → 6 planos de hardware
        bool foreground_is_pf2 = false;    // BPLCON2 PF2PRI
        u16 diwstrt = xlimited_detail::kDiwStrt;
        u16 diwstop = xlimited_detail::kDiwStop;
        u16 ddfstrt = xlimited_detail::kDdfStrt;
        u16 ddfstop = xlimited_detail::kDdfStop;
        // Raster colors opcionales (gradiente del color del patron de fondo).
        eng::Span<const ColorZone> color_zones {};
        eng::Ref<const graphics::SpriteManager> sprites {}; // opcional
        bool sprites_armed = false;
    };

    /// \param memory  gestor de memoria (doble buffer de copperlist en Chip).
    /// \param cfg     config del display (paleta, registros, sprites opcionales).
    /// \return `false` si no cabe el doble buffer o la paleta esta vacia.
    bool init(MemoryManager& memory, const Config& cfg) {

        m_cfg = cfg;
        if (!m_copper.begin(memory, cfg.copper_bytes) || cfg.palette.empty()) return false;
        m_initialized = true;
        return true;
    }

    /// Fuerza una re-emision completa en el proximo `compose()` (p. ej. tras configurar sprites).
    void invalidate() noexcept { m_copper_initialized = false; }

    /// Placements de sprite HW del frame (multiplexado vertical). Sustituyen al
    /// `SpriteManager` como fuente si la lista no esta vacia.
    void set_sprite_placements(eng::Span<const graphics::HwSpritePlacement> placements) noexcept {
        m_placements = placements;
    }

    bool compose(const PlayfieldHardwareView& pf1, const PlayfieldHardwareView& pf2) {
        if (!m_initialized) return false;
        if (!valid(pf1, pf2)) return false;
        if (!m_copper_initialized) {
            // Primer frame: emitir en AMBOS bloques (patron de `copper::DoubleBuffer`).
            if (!emit_full(pf1, pf2)) return false;
            m_copper.flip();
            if (!emit_full(pf1, pf2)) return false;
            m_copper.flip();
            m_copper_initialized = true;
            return true;
        }
        // Camino caliente: parchear SOLO los punteros (sin re-emitir la lista). Si el
        // conjunto de punteros cambió (split por campo), re-emitir una vez. Ver `patch`.
        if (patch(pf1, pf2)) return true;
        // La ESTRUCTURA cambió (presencia del WAIT del split): re-emitir AMBOS bloques.
        // Si solo se re-emitiera el inactivo, el otro conservaría la estructura vieja y
        // `patch` reescribiría con él handles de otro esquema → banda/flicker alterno
        // (una de cada dos listas visible corrupta). Los handles de parcheo (índices de
        // word) solo son válidos si ambos bloques comparten la misma estructura.
        if (!emit_full(pf1, pf2)) return false;
        m_copper.flip();
        if (!emit_full(pf1, pf2)) return false;
        m_copper.flip();
        return true;
    }

    /// **Camino caliente**: parchea SOLO los punteros BPLxPT en el bloque inactivo y lo publica,
    /// sin re-emitir la lista (re-emitir costaba ~63K ciclos/frame; parchear ~2-3K). Devuelve
    /// `false` si el conjunto de punteros cambió (split por campo distinto al emitido), en cuyo
    /// caso el llamador debe re-emitir. Los slots los dio `move_at` al emitir (`MoveSlot`/
    /// `WaitSlot`), así que no dependen de offsets cableados y no pueden caer sobre una palabra
    /// que no sea el dato/la línea de la instrucción correcta.
    bool patch(const PlayfieldHardwareView& pf1, const PlayfieldHardwareView& pf2) {
        if (!m_ok) return false;
        if (pf1.split_active != m_split_a || pf2.split_active != m_split_b) return false;
        const eng::Span<u16> w = m_copper.inactive_span();
        // BPLCON1 (fine X de ambos campos) y la LÍNEA del WAIT del split avanzan
        // cada frame de scroll: se reescriben aquí sin re-emitir la lista.
        copper::patch_data(w, m_patch_bplcon1, ((pf2.bplcon1 & 0x0f) << 4) | (pf1.bplcon1 & 0x0f));
        if (m_patch_split_wait.valid()) {
            const u16 sl = pf1.split_active ? pf1.split_line : pf2.split_line;
            const u16 raster = (m_cfg.diwstrt >> 8u) + sl;
            const u8 wait = raster > 0xffu ? 0xffu : static_cast<u8>(raster);
            copper::patch_wait(w, m_patch_split_wait, wait);
        }
        for (u8 i = 0; i < m_cfg.planes_per_field; ++i) {
            const uintptr a1 = field_plane_address(pf1, i, pf1.planeaddy).value;
            const uintptr a2 = field_plane_address(pf2, i, pf2.planeaddy).value;
            copper::patch_data(w, m_patch_pf1[i][0], static_cast<u16>(a1 >> 16));
            copper::patch_data(w, m_patch_pf1[i][1], static_cast<u16>(a1 & 0xffffu));
            copper::patch_data(w, m_patch_pf2[i][0], static_cast<u16>(a2 >> 16));
            copper::patch_data(w, m_patch_pf2[i][1], static_cast<u16>(a2 & 0xffffu));
            if (pf1.split_active) {
                const uintptr s1 = field_plane_address(pf1, i, pf1.split_planeaddy).value;
                copper::patch_data(w, m_patch_split_pf1[i][0], static_cast<u16>(s1 >> 16));
                copper::patch_data(w, m_patch_split_pf1[i][1], static_cast<u16>(s1 & 0xffffu));
            }
            if (pf2.split_active) {
                const uintptr s2 = field_plane_address(pf2, i, pf2.split_planeaddy).value;
                copper::patch_data(w, m_patch_split_pf2[i][0], static_cast<u16>(s2 >> 16));
                copper::patch_data(w, m_patch_split_pf2[i][1], static_cast<u16>(s2 & 0xffffu));
            }
        }
        if (!m_placements.empty()) {
            if (!m_sprite_patch.patch(w, m_placements)) {
                return false;
            }
        } else if (m_sprite_patch.valid) {
            return false;
        }
        ++m_patch_hits;
        m_copper.flip();
        return true;
    }

    /// Toma el control del display e instala la primera copperlist (una vez).
    /// \param backend  el backend.
    template <typename Backend>
    void takeover(Backend& backend) const {
        if (m_initialized && m_copper_initialized) {
            m_copper.takeover(backend);
        }
    }

    /// Publica (`COP1LC`) el bloque inactivo ya compuesto.
    /// \param backend  el backend.
    template <typename Backend>
    void install(Backend& backend) const {
        if (m_initialized && m_copper_initialized) {
            m_copper.install(backend);
        }
    }

    constexpr bool ok() const { return m_ok; }
    [[nodiscard]] constexpr eng::u32 debug_full_emits() const noexcept { return m_full_emits; }
    [[nodiscard]] constexpr eng::u32 debug_patch_hits() const noexcept { return m_patch_hits; }
    constexpr u16 copper_words() const { return m_copper_words; }
    /// Depuración: puntero al bloque de copper activo (lo que ejecuta el Copper). Es
    /// la vía correcta para trazar el display: NO leer `COP1LC` (write-only/PC).
    const u16* debug_active_copper() const {
        return m_copper_initialized ? m_copper.active_words() : nullptr;
    }

private:
    static constexpr u8 hardware_plane(u8 pf1_plane, bool is_pf1) {
        // PF1 → planos 1,3,5 (índices 0,2,4); PF2 → 2,4,6 (índices 1,3,5).
        return static_cast<u8>(pf1_plane * 2u + (is_pf1 ? 0u : 1u));
    }

    static Address<MemoryKind::Chip> field_plane_address(const PlayfieldHardwareView& v, u8 plane,
                                                         u32 y_offset) {
        return v.real_base + v.planeaddx + y_offset +
               static_cast<u32>(plane) * v.bitmap_bytes_per_row;
    }

    bool valid(const PlayfieldHardwareView& a, const PlayfieldHardwareView& b) const {
        g_dbg_dual_valid = 0;
        if (!a.bitplanes.valid() || !b.bitplanes.valid()) { return false; }
        if (a.planes != m_cfg.planes_per_field || b.planes != m_cfg.planes_per_field) { return false; }
        if (a.planes + b.planes > 6) { return false; }
        // Un campo puede ser ESTÁTICO (CanvasPlayfield, display_height == su
        // viewport) o LINEAL (mirror, sin split). Un campo ESTÁTICO es compatible
        // con cualquier otro (no comparte bucle vertical). Solo cuando AMBOS
        // envuelven hay que exigir un `display_height` compatible.
        const bool a_static = (a.display_height == a.viewport_h);
        const bool b_static = (b.display_height == b.viewport_h);
        if (!a_static && !b_static) {
            if (b.display_height != a.display_height && b.display_height != a.viewport_h) { return false; }
            if (a.display_height != b.display_height && a.display_height != b.viewport_h) { return false; }
        }
        // DPF MIXTO: cada campo puede llevar split O no, de forma INDEPENDIENTE
        // (el campo lineal/mirror no envuelve y su Y es libre). Solo si AMBOS
        // tienen split activo deben compartir la misma línea (mismo Y).
        if (a.split_active && b.split_active && a.split_line != b.split_line) { return false; }
        // LÍMITE OCS (fallo RÁPIDO): split móvil con WAIT de 8 bits (ver composer single).
        if (a.split_active || b.split_active) {
            const u16 vh = a.split_active ? a.viewport_h : b.viewport_h;
            if (static_cast<u16>(vh + 40u) > 255u) return false;
        }
        return true;
    }

    bool emit_full(const PlayfieldHardwareView& pf1, const PlayfieldHardwareView& pf2) {
        ++m_full_emits;
        m_sprite_patch.reset();
        copper::SchedulerT<false> sched { m_copper.inactive_block() };
        const u8 total = static_cast<u8>(m_cfg.planes_per_field * 2u);
        // Constructor único de BPLCON0: modo doble playfield (bit DBLPF + COLOR + BPU).
        const u16 bplcon0 = graphics::composition::bplcon0_for(
            graphics::composition::SceneMode::DualPlayfield, total);
        // BPLCON1: nibble bajo = fine de PF1, alto = fine de PF2.
        const u16 bplcon1 = static_cast<u16>(
            ((pf2.bplcon1 & 0x0f) << 4) | (pf1.bplcon1 & 0x0f));
        u16 sprite_dma = m_cfg.sprites.valid() ? m_cfg.sprites->dma_bits() : 0u;
        if (!m_placements.empty()) sprite_dma |= 0x0020u;
        sched.move(copper::Register::DMACON,
            static_cast<u16>(copper::DmaSetClear | copper::DmaMaster |
                             copper::DmaCopper | copper::DmaBitplane | sprite_dma));
        sched.move(copper::Register::BPLCON0, bplcon0);
        // Slot del MOVE de BPLCON1: el fine X cambia con cada pixel de scroll y
        // el camino caliente solo parchea words (no re-emite la lista).
        m_patch_bplcon1 = sched.move_at(copper::Register::BPLCON1, bplcon1);
        u16 bplcon2 = m_cfg.foreground_is_pf2 ? 0x0040u : 0x0000u;
        // Los bits de prioridad PF1P/PF2P solo se tocan con sprites: en DPF sin
        // sprites cambiarian la prioridad relativa de los dos playfields.
        if ((m_cfg.sprites.valid() && m_cfg.sprites->any_enabled()) || !m_placements.empty()) bplcon2 |= 0x0024u;
        sched.move(copper::Register::BPLCON2, bplcon2);
        // Módulos: en DPF AMBOS playfields se muestran con el MISMO DDF/fetch, así
        // que el módulo de cada uno debe usar el fetch real de PF1 (no el suyo
        // propio, que puede diferir: un CanvasPlayfield asume fetch estándar -40
        // mientras el corkscrew usa -42). `fetch = row_bytes*planes - bpl1mod`.
        const u16 fetch1 = static_cast<u16>(
            static_cast<u32>(pf1.bitmap_bytes_per_row) * m_cfg.planes_per_field - pf1.bpl1mod);
        sched.move(copper::Register::BPL1MOD, pf1.bpl1mod); // planos 1,3,5
        sched.move(copper::Register::BPL2MOD, static_cast<u16>(
            static_cast<u32>(pf2.bitmap_bytes_per_row) * m_cfg.planes_per_field - fetch1)); // 2,4,6
        sched.move(copper::Register::DIWSTRT, m_cfg.diwstrt);
        sched.move(copper::Register::DIWSTOP, m_cfg.diwstop);
        sched.move(copper::Register::DDFSTRT, m_cfg.ddfstrt);
        sched.move(copper::Register::DDFSTOP, m_cfg.ddfstop);
        sched.emit_palette(m_cfg.palette, 0, 16); // DPF: 16 colores (PF1 0..7, PF2 8..15)
        for (u8 i = 0; i < m_cfg.planes_per_field; ++i) {
            const u8 hw1 = hardware_plane(i, true);
            const u8 hw2 = hardware_plane(i, false);
            const uintptr a1 = field_plane_address(pf1, i, pf1.planeaddy).value;
            const uintptr a2 = field_plane_address(pf2, i, pf2.planeaddy).value;
            m_patch_pf1[i][0] = sched.move_at(copper::bitplane_pointer_high_register(hw1), static_cast<u16>(a1 >> 16));
            m_patch_pf1[i][1] = sched.move_at(copper::bitplane_pointer_low_register(hw1), static_cast<u16>(a1 & 0xffffu));
            m_patch_pf2[i][0] = sched.move_at(copper::bitplane_pointer_high_register(hw2), static_cast<u16>(a2 >> 16));
            m_patch_pf2[i][1] = sched.move_at(copper::bitplane_pointer_low_register(hw2), static_cast<u16>(a2 & 0xffffu));
        }
        if (!m_placements.empty()) {
            sched.emit_palette(m_cfg.palette, 16, 16); // sprites COLOR16-31
            m_sprite_patch.reset();
            if (!graphics::SpriteManager::emit_placements_patchable(
                    sched, m_placements, 32u, m_sprite_patch)) {
                graphics::SpriteManager::emit_placements_into(sched, m_placements, 32u, {}, {},
                                                              true);
            }
        } else if (m_cfg.sprites.valid() && m_cfg.sprites->any_enabled()) {
            sched.emit_palette(m_cfg.palette, 16, 16); // sprites COLOR16-31
            if (m_cfg.sprites_armed) {
                m_cfg.sprites->emit_armed_into(sched, 32u);
            } else {
                m_cfg.sprites->emit_into(sched);
            }
        }
        m_split_a = pf1.split_active;
        m_split_b = pf2.split_active;
        u16 raster = 0;
        // Raster colors: WAIT en cada linea + MOVE del color (orden ascendente).
        // Se emiten tras los punteros; requieren que el campo NO use split de
        // Copper (linear_display) para no desordenar el raster.
        for (eng::usize z = 0; z < m_cfg.color_zones.size(); ++z) {
            const ColorZone& zone = m_cfg.color_zones[z];
            sched.wait_line(zone.line);
            sched.move(zone.reg, zone.color);
        }
        // Split vertical POR CAMPO: re-apunta al inicio del bucle SOLO el campo
        // que envuelve (split_active). En DPF MIXTO un campo puede ser corkscrew
        // (split) y el otro lineal/mirror (sin split, Y independiente): el lineal
        // nunca se re-apunta, su display lee contiguo su mirror.
        const bool aS = pf1.split_active, bS = pf2.split_active;
        m_patch_split_wait = {};
        if (aS || bS) {
            const u16 split_line = aS ? pf1.split_line : pf2.split_line;
            raster = static_cast<u16>((m_cfg.diwstrt >> 8u) + split_line);
            const u8 wait = raster > 0xffu ? 0xffu : static_cast<u8>(raster);
            // Slot del WAIT: el camino caliente reescribe la LÍNEA (el split avanza
            // cada pixel de scroll; re-emitir costaría ~63K).
            m_patch_split_wait = sched.wait_line(wait);
            for (u8 i = 0; i < m_cfg.planes_per_field; ++i) {
                if (aS) {
                    const uintptr s = field_plane_address(pf1, i, pf1.split_planeaddy).value;
                    const u8 hw1 = hardware_plane(i, true);
                    m_patch_split_pf1[i][0] = sched.move_at(copper::bitplane_pointer_high_register(hw1), static_cast<u16>(s >> 16));
                    m_patch_split_pf1[i][1] = sched.move_at(copper::bitplane_pointer_low_register(hw1), static_cast<u16>(s & 0xffffu));
                }
                if (bS) {
                    const uintptr s = field_plane_address(pf2, i, pf2.split_planeaddy).value;
                    const u8 hw2 = hardware_plane(i, false);
                    m_patch_split_pf2[i][0] = sched.move_at(copper::bitplane_pointer_high_register(hw2), static_cast<u16>(s >> 16));
                    m_patch_split_pf2[i][1] = sched.move_at(copper::bitplane_pointer_low_register(hw2), static_cast<u16>(s & 0xffffu));
                }
            }
        }
        if (!aS || raster < 0xf8u) {
            sched.wait_line(0xf8);
            sched.move(copper::Register::COLOR00, 0x0000);
        }
        sched.end();
        m_copper_words = sched.words_used();
        // Misma validación de setup que el compositor single (la lista dual no usa BPLCON3
        // en la cabecera, pero comparte el chequeo con ECS por coherencia de chipset), y
        // también **una sola vez**: la estructura es estática y `compose()` puede correr
        // por frame (scroll). Ver el compositor single para la medida del pico.
        m_ok = sched.ok();
        if (m_ok && !m_setup_checked) {
            m_ok = eng::setup::check_copper_list(sched.data(), sched.words_used(),
                                                 eng::hw::Chipset::ECS).ok();
            m_setup_checked = true;
        }
        return m_ok;
    }

    Config m_cfg {};
    eng::Span<const graphics::HwSpritePlacement> m_placements {};
    copper::DoubleBuffer m_copper {};
    u16 m_copper_words = 0;
    bool m_initialized = false;
    bool m_copper_initialized = false;
    bool m_setup_checked = false; ///< la validación de setup corre una vez (estructura fija)
    bool m_ok = false;
    eng::u32 m_full_emits = 0u;
    eng::u32 m_patch_hits = 0u;
    // Slots de parcheo (`MoveSlot`/`WaitSlot`) de los punteros BPLxPT y del fine scroll,
    // guardados por `emit_full` con `move_at`/`wait_line` y reescritos por `patch` sin re-emitir.
    graphics::SpritePatchTable m_sprite_patch {};
    copper::MoveSlot m_patch_pf1[6][2] {};
    copper::MoveSlot m_patch_pf2[6][2] {};
    copper::MoveSlot m_patch_split_pf1[6][2] {};
    copper::MoveSlot m_patch_split_pf2[6][2] {};
    /// MOVE de BPLCON1 (`valid()` false si no aplica).
    copper::MoveSlot m_patch_bplcon1 {};
    /// WAIT del split (`valid()` false = la lista no lleva split).
    copper::WaitSlot m_patch_split_wait {};
    bool m_split_a = false;
    bool m_split_b = false;
};

} // namespace eng::playfield

/// Depuración: resultado del `valid()` del compositor dual (0 = OK).
volatile eng::u32 eng::playfield::g_dbg_dual_valid = 0;

