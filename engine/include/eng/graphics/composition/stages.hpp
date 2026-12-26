#pragma once

/// \file stages.hpp
/// **Etapas y presets de composición** (`composition::display`, `palette`, `palette_zones`,
/// `patchable_zone`, `intents`, `row_repeat`, `compose`…): piden recursos a la `Scene` y
/// emiten al `copper::Scheduler`. Incluye las huellas en palabras de cada etapa
/// (`*_words`) para el presupuesto de Copper. La escena vive en `scene.hpp`.

#include <eng/graphics/composition/scene.hpp>
#include <eng/graphics/palette.hpp>

namespace eng::graphics::composition {

/// **Recursos de una escena planar**, parametrizados (no hay preset por caso de uso: la
/// geometría y el layout los decide el llamador). `SceneResources` tiene valores por
/// defecto razonables para 320x256 y se sobrescriben los campos que hagan falta.
///
/// Escenarios de uso (ilustrativos; no son funciones, solo configuraciones):
///
/// ```cpp
/// // EHB 320x256 (6 planos) + `kBplcon0_Ehb`:
/// SceneResources e = planar(320, 256, 6);
///
/// // HAM6 con cuadruplicado de filas (64 filas lógicas, 4 planos):
/// SceneResources h = planar(320, 256, 4);
/// h.rows = 64;                       // bitmap de 64 filas; `row_repeat(4, ...)` lo cuadruplica
///
/// // Lienzo interleaved con `surface()` para dibujo por primitivas:
/// SceneResources c = planar(320, 256, 4);
/// c.layout = SceneLayout::Interleaved;
///
/// // Doble/triple buffer de display:
/// SceneResources db = planar(320, 256, 4);
/// db.buffers = 2;                    // o 3
/// ```
/// \param width,height  geometría visible (px).
/// \param planes        profundidad (`0` = copper chunky, sin bitplanes).
/// \return los `SceneResources` base (buffers/layout/copper a ajustar por el llamador).
[[nodiscard]] constexpr SceneResources planar(u16 width = 320, u16 height = 256,
					      u8 planes = 4) {
	SceneResources r {};
	r.width = width;
	r.height = height;
	r.planes = planes;
	return r;
}

/// Etapa de **punteros BPLxPT en orden inverso** (`bpl[N-1..0]`, como fire-rgb). Re-emite
/// los punteros tras `display`, de modo que el orden inverso (última escritura) manda.
[[nodiscard]] inline auto reverse_ptrs() {
	return [](Scene& sc) {
		copper::Scheduler& s = sc.scheduler();
		const eng::ChipPlaneView planes = sc.chip_planes();
		const u32 pb = sc.plane_bytes();
		for (eng::u8 p = 0u; p < sc.planes(); ++p) {
			const eng::u32 src = eng::math::mulu16(static_cast<u16>(sc.planes() - 1u - p),
							      static_cast<u16>(pb));
			const eng::Address<eng::MemoryKind::Chip> ip = planes.address(src);
			const copper::MoveSlot hi_slot = s.move_at(copper::bitplane_pointer_high_register(p),
								   static_cast<u16>(ip.value >> 16));
			(void)s.move_at(copper::bitplane_pointer_low_register(p),
					static_cast<u16>(ip.value & 0xffffu));
			// Registra este MOVE como el parche del registro `p`, pero mostrando el plano
			// `planes-1-p` (la permutación inversa). Así `commit` repunta correctamente en
			// doble buffer sin deshacer la inversión.
			sc.set_plane_patch_source(p, static_cast<u8>(sc.planes() - 1u - p),
						  patch32_at(s, hi_slot));
		}
	};
}

/// `BPLCON0` coherente con `mode` y `planes`: `bplcon0_for` + constantes viven en
/// `limits.hpp` (junto a `SceneMode`), que este fichero incluye vía `scene.hpp`. Es el único
/// constructor del registro (ver `COHERENCIA_DE_SETUP.md`).

/// Etapa de **display**: BPLCON0, DIW/DDF y punteros BPLxPT. Con layout `Interleaved` usa
/// los módulos del `CanvasPlayfield` (un plano por fila) y expone `surface()`; con
/// `Contiguous` usa `emit_planes_display` (un plano tras otro).
[[nodiscard]] inline auto display(u16 diwstrt, u16 diwstop, u16 ddfstrt, u16 ddfstop,
				  u16 bplcon0) {
	return [=](Scene& sc) {
		copper::Scheduler& s = sc.scheduler();
		if (sc.layout() == SceneLayout::Interleaved) {
			const playfield::PlayfieldHardwareView hv = sc.playfield().hardware_view();
			s.move(copper::Register::DMACON,
			       static_cast<u16>(copper::DmaSetClear | copper::DmaMaster |
						copper::DmaCopper | copper::DmaBitplane));
			s.move(copper::Register::BPLCON0, bplcon0);
			// `BPLCON1` parcheable: la escena lo reescribe por frame con `set_fine_scroll`
			// (scroll senoidal del fondo, dither…) sin re-emitir la lista.
			sc.set_fine_scroll_patch(s.patchable(copper::Register::BPLCON1, 0x0000));
			s.move(copper::Register::BPLCON2, 0x0000);
			s.move(copper::Register::BPL1MOD, hv.bpl1mod);
			s.move(copper::Register::BPL2MOD, hv.bpl2mod);
			s.move(copper::Register::DIWSTRT, diwstrt);
			s.move(copper::Register::DIWSTOP, diwstop);
			s.move(copper::Register::DDFSTRT, ddfstrt);
			s.move(copper::Register::DDFSTOP, ddfstop);
			const u32 row = hv.bitmap_bytes_per_row;
			for (u8 p = 0u; p < sc.planes(); ++p) {
				s.move_bitplane_pointer(p, hv.bitplanes + p * row);
			}
		} else {
			s.move(copper::Register::DMACON,
			       static_cast<u16>(copper::DmaSetClear | copper::DmaMaster |
						copper::DmaCopper | copper::DmaBitplane));
			s.move(copper::Register::BPLCON0, bplcon0);
			sc.set_fine_scroll_patch(s.patchable(copper::Register::BPLCON1, 0x0000));
			s.move(copper::Register::BPLCON2, 0x0000);
			s.move(copper::Register::BPL1MOD, 0x0000);
			s.move(copper::Register::BPL2MOD, 0x0000);
			s.move(copper::Register::DIWSTRT, diwstrt);
			s.move(copper::Register::DIWSTOP, diwstop);
			s.move(copper::Register::DDFSTRT, ddfstrt);
			s.move(copper::Register::DDFSTOP, ddfstop);
			// Punteros BPLxPT parcheables (uno por plano): habilitan el doble buffer por
			// parcheo (`Scene::commit`). `move_at` devuelve el índice del MOVE (PTH); el
			// PTL va 2 words después.
			const eng::ChipPlaneView planes = sc.chip_planes();
			for (u8 p = 0u; p < sc.planes(); ++p) {
				const eng::Address<eng::MemoryKind::Chip> ip =
					planes.address(p * sc.plane_bytes());
				const copper::MoveSlot hi_slot = s.move_at(copper::bitplane_pointer_high_register(p),
									   static_cast<u16>(ip.value >> 16));
				(void)s.move_at(copper::bitplane_pointer_low_register(p),
						static_cast<u16>(ip.value & 0xffffu));
				sc.set_plane_patch(p, patch32_at(s, hi_slot));
			}
		}
	};
}

/// Etapa de **display** con geometría predefinida (`kPal320x256`).
[[nodiscard]] inline auto display(DisplayGeometry g, u16 bplcon0) {
	return display(g.diwstrt, g.diwstop, g.ddfstrt, g.ddfstop, bplcon0);
}

/// Etapa de **display** desde los recursos de la escena: deriva la geometría
/// (`geometry_for`) y usa `bplcon0_for(mode, planes)` si `bplcon0 == 0`. Es la forma
/// recomendada: la demo describe la escena y el `mode`, no los registros.
[[nodiscard]] inline auto display(const SceneResources& res, u16 bplcon0 = 0u) {
	const DisplayGeometry g = geometry_for(res);
	const u16 con = (bplcon0 != 0u) ? bplcon0 : bplcon0_for(res.mode, res.planes);
	return display(g.diwstrt, g.diwstop, g.ddfstrt, g.ddfstop, con);
}

/// Etapa de **paleta**: carga `count` colores desde `first`.
/// \param colors  palabras COLOR.
/// \param first   primer índice (def. 0).
/// \param count   nº de colores (def. 32).
/// \return una etapa `compose` que emite la paleta.
[[nodiscard]] inline auto palette(eng::PaletteWords colors, u8 first = 0, u8 count = 32) {
	return [=](Scene& sc) { sc.scheduler().emit_palette(colors, first, count); };
}

/// Etapa de **intenciones de Copper** (capas dinámicas: paleta por línea, splits…). En vez
/// de emitir en orden de construcción, se las da al `Plan`, que las **ordena por scanline**
/// (y por prioridad) y las materializa en el punto actual de la lista.
[[nodiscard]] inline auto intents(eng::Span<const graphics::CopperIntent> list) {
	return [=](Scene& sc) {
		sc.plan().add(list.data(), static_cast<eng::u16>(list.size()));
		sc.plan().materialize();
	};
}

/// **Traduce los efectos de fondo portables** (`BackgroundGradient`) a intenciones de paleta por
/// línea del core: una `PaletteLine` sobre `COLOR00` por parada (o una por línea si `colors`
/// cubre todo el tramo) y restauración del color base al final si el degradado no llega al borde
/// inferior. No materializa: el llamador añade también sus intenciones internas y llama una sola
/// vez a `plan.materialize()`. En un backend sin Copper (Atari ST, Mega Drive) esta misma
/// intención portable se resolverá con la técnica de esa máquina (paleta por raster/CPU o CRAM).
/// \param plan          plan de copperlist del frame en construcción.
/// \param gradients     degradados declarados por el juego (`GameDisplay::gradients`).
/// \param height        alto visible del display en líneas.
/// \param base_color0   color base de `COLOR00` (`GameDisplay::palette.color[0]`) para restaurar.
inline void add_background_gradients(copper::Plan& plan,
				     eng::Span<const BackgroundGradient> gradients,
				     u16 height, const u16* base_color0) noexcept {
	for (const BackgroundGradient& g : gradients) {
		if (g.colors.empty() || height == 0u || g.top >= height) continue;
		const u16 bottom = g.bottom == 0u || g.bottom > height ? height : g.bottom;
		if (bottom <= g.top) continue;
		const u16 span = static_cast<u16>(bottom - g.top);
		u16 n = static_cast<u16>(g.colors.size() > 0xffffu ? 0xffffu : g.colors.size());
		if (n > span) n = span;
		if (n == 0u) continue;
		const u16 src_count = static_cast<u16>(g.colors.size() > 0xffffu ? 0xffffu : g.colors.size());
		for (u16 i = 0u; i < n; ++i) {
			const u16 y = static_cast<u16>(g.top + static_cast<u16>((static_cast<u32>(i) * span) / n));
			const u16 src = static_cast<u16>((static_cast<u32>(i) * src_count) / n);
			graphics::CopperIntent it {};
			it.kind = graphics::CopperIntentKind::PaletteLine;
			it.top = static_cast<u16>(copper::kPalVisibleFirstLine + y);
			it.bottom = it.top;
			it.first = 0u;
			it.count = 1u;
			it.colors = eng::PaletteWords {&g.colors[src], 1u};
			plan.add(it);
		}
		if (bottom < height) {
			graphics::CopperIntent restore {};
			restore.kind = graphics::CopperIntentKind::PaletteLine;
			restore.top = static_cast<u16>(copper::kPalVisibleFirstLine + bottom);
			restore.bottom = restore.top;
			restore.first = 0u;
			restore.count = 1u;
			restore.colors = eng::PaletteWords {base_color0, 1u};
			plan.add(restore);
		}
	}
}

/// **Binding de los degradados portables ya materializados**: guarda el `MoveSlot` de cada
/// parada (y sus colores copiados) para poder animarlos por frame sin reemitir la lista.
/// `slot_stop[i]` indexa en `colors[color_offset[group] .. +color_count[group])`; el juego solo
/// ve `FrameEffects::background_phase` y el core hace el resto.
struct GradientBinding {
	static constexpr u8 kMaxStops = 64u;
	static constexpr u8 kMaxGroups = 4u;
	copper::MoveSlot slot[kMaxStops] {};
	u8 slot_group[kMaxStops] {};
	u8 slot_stop[kMaxStops] {};
	u8 count = 0u;
	u16 colors[kMaxStops] {};
	u8 color_offset[kMaxGroups] {};
	u8 color_count[kMaxGroups] {};
	u8 groups = 0u;
};

/// Casa las paradas de `BackgroundGradient` con los slots que `Plan::materialize()` registró
/// (misma fórmula de líneas que `add_background_gradients`; se llama justo después de
/// `materialize`). `false` si no se pudo casar ninguna parada. El llamador debe usar
/// `Plan::active_words()`/`patch_data` (no `PatchHandle`: DT-032 rechaza el bloque activo).
inline bool bind_background_gradients(const copper::Plan& plan,
				      eng::Span<const BackgroundGradient> gradients, u16 height,
				      GradientBinding& out) noexcept {
	out = GradientBinding {};
	const u16 slots = plan.slot_count();
	for (const BackgroundGradient& g : gradients) {
		if (out.groups >= GradientBinding::kMaxGroups || g.colors.empty() || height == 0u ||
		    g.top >= height) {
			continue;
		}
		const u16 bottom = g.bottom == 0u || g.bottom > height ? height : g.bottom;
		if (bottom <= g.top) {
			continue;
		}
		const u16 span = static_cast<u16>(bottom - g.top);
		u16 n = static_cast<u16>(g.colors.size() > 0xffffu ? 0xffffu : g.colors.size());
		if (n > span) {
			n = span;
		}
		if (n == 0u) {
			continue;
		}
		const u16 src_count = static_cast<u16>(g.colors.size() > 0xffffu ? 0xffffu : g.colors.size());
		const u8 group = out.groups;
		const u8 offset = out.count;
		u8 copied = 0u;
		for (u16 i = 0u; i < n; ++i) {
			if (out.count >= GradientBinding::kMaxStops) {
				break;
			}
			const u16 y = static_cast<u16>(g.top + static_cast<u16>((static_cast<u32>(i) * span) / n));
			const u16 line = static_cast<u16>(copper::kPalVisibleFirstLine + y);
			const u16 src = static_cast<u16>((static_cast<u32>(i) * src_count) / n);
			copper::MoveSlot found {};
			for (u16 j = 0u; j < slots; ++j) {
				if (plan.slot_reg(j) != 0u || plan.slot_line(j) != line) {
					continue;
				}
				bool used = false;
				for (u8 k = 0u; k < out.count; ++k) {
					if (out.slot[k].index == plan.slot_word(j).index) {
						used = true;
						break;
					}
				}
				if (!used) {
					found = plan.slot_word(j);
					break;
				}
			}
			if (!found.valid()) {
				continue;
			}
			out.slot[out.count] = found;
			out.slot_group[out.count] = group;
			out.slot_stop[out.count] = copied;
			out.colors[offset + copied] = g.colors[src];
			++copied;
			++out.count;
		}
		if (copied != 0u) {
			out.color_offset[group] = offset;
			out.color_count[group] = copied;
			++out.groups;
		}
	}
	return out.count != 0u;
}

/// Zona de paleta por raster (franja horizontal).
struct PaletteZone {
	u8 line = 0;                 ///< línea de raster donde entra la zona
	eng::PaletteWords colors {}; ///< colores RGB444 de la zona
	u8 first = 0;                ///< primer color de la zona (`COLORfirst`)
	u8 count = 32;               ///< nº de colores de la zona
};

/// **Un MOVE parcheable dentro de una zona**: registro destino + valor inicial. Es la
/// unidad de la base común de toda modificación dinámica del copper (un color, un
/// `BPL1MOD` de scanline, un puntero `BPLxPT`, un `BPLCON1`…).
struct PatchSlot {
	copper::Register reg = copper::Register::COLOR00; ///< registro destino del MOVE
	u16 value = 0; ///< valor inicial escrito (un dato = una palabra)
};

/// **Grupo de MOVEs parcheables emitidos en una línea** (base común). Guarda el slot del
/// primer MOVE; cada slot es una instrucción de 2 words (MOVE + dato), de ahí el `+2*i`.
struct PatchZone {
	u8 line = 0;        ///< línea de raster donde se emite la zona
	copper::MoveSlot first_move {}; ///< MOVE inicial de la zona en la copperlist
	u8 count = 0;       ///< nº de MOVEs (slots) de la zona

	/// Handle al slot `i` para parchearlo por frame (cualquier registro). El `+2*i` es la
	/// distancia en words entre MOVEs **consecutivos** emitidos por `patchable_zone`/
	/// `palette_zones` (invariante de esas etapas).
	[[nodiscard]] copper::PatchHandle handle(copper::Scheduler& s, u8 i) const {
		return s.patch_handle(copper::MoveSlot {
			static_cast<u16>(first_move + 2u * static_cast<u16>(i))});
	}
};

/// Etapa **genérica**: emite `WAIT(line)` + un MOVE por slot (con `move_at`) y escribe el
/// `PatchZone` resultante en `*out`. Sirve para paletas, offsets de scanline o cualquier
/// registro; las modificaciones dinámicas comparten esta base.
[[nodiscard]] inline auto patchable_zone(u8 line, eng::Span<const PatchSlot> slots,
					 PatchZone* out) {
	return [=](Scene& sc) {
		copper::Scheduler& s = sc.scheduler();
		s.wait_line(line);
		PatchZone z {};
		z.line = line;
		z.count = static_cast<u8>(slots.size());
		for (eng::usize i = 0; i < slots.size(); ++i) {
			const copper::MoveSlot slot = s.move_at(slots[i].reg, slots[i].value);
			if (i == 0u) {
				z.first_move = slot;
			}
		}
		if (out != nullptr) {
			*out = z;
		}
	};
}

/// Etapa de **zonas de paleta** (cambios por línea/banda). Si `out` no está vacío, escribe
/// el `PatchZone` de cada zona para parchear sus colores por frame; si está vacío, solo las
/// emite (conserva el informe de zona pesada del `Scheduler`). Unifica la versión estática y
/// la parcheable sobre la base común.
[[nodiscard]] inline auto palette_zones(eng::Span<const PaletteZone> zones,
					eng::Span<PatchZone> out = {}) {
	return [=](Scene& sc) {
		const bool record = !out.empty();
		const eng::usize total = record ? (zones.size() < out.size() ? zones.size() : out.size())
						: zones.size();
		for (eng::usize i = 0; i < total; ++i) {
			const PaletteZone& z = zones[i];
			u8 first = z.first;
			u8 count = z.count;
			if (first >= 32u) {
				continue;
			}
			if (static_cast<eng::u32>(first) + count > 32u) {
				count = static_cast<u8>(32u - first);
			}
			if (static_cast<eng::u32>(first) + count > z.colors.size()) {
				count = static_cast<u8>(z.colors.size() - first);
			}
			const copper::MoveSlot idx = sc.scheduler().emit_palette_zone_at(z.line, z.colors, first, count);
			if (record) {
				out[i] = PatchZone {z.line, idx, count};
			}
		}
	};
}

/// Etapa de **paleta base parcheable**: como `palette` pero escribe su `PatchZone` en `*out`
/// para reescribir los colores por frame (fundidos, ciclos).
[[nodiscard]] inline auto palette_patchable(eng::PaletteWords colors, u8 first, u8 count,
					    PatchZone* out) {
	return [=](Scene& sc) {
		const copper::MoveSlot idx = sc.scheduler().emit_palette_at(colors, first, count);
		if (out != nullptr) {
			*out = PatchZone {0u, idx, count};
		}
	};
}

/// Handle al color `i` de una zona de paleta (azúcar sobre `PatchZone::handle`).
[[nodiscard]] inline copper::PatchHandle zone_color(copper::Scheduler& s,
						    const PatchZone& z, u8 i) {
	return z.handle(s, i);
}

/// **Presupuesto de palabras de Copper** de un `SceneResources` (`copper_bytes` en palabras
/// de 16 bits). Es el límite contra el que un `static_assert` de una etapa de forma conocida
/// compara su huella (`row_repeat_words`), sin ejecutar la escena.
[[nodiscard]] constexpr u16 copper_word_budget(const SceneResources& res) {
	return static_cast<u16>(res.copper_bytes / 2u);
}

/// **Huella en palabras** de la etapa `display(res, ...)`: 10 MOVEs fijos (`DMACON`,
/// `BPLCON0`, `BPLCON1`, `BPLCON2`, `BPL1MOD`, `BPL2MOD`, `DIWSTRT`, `DIWSTOP`, `DDFSTRT`,
/// `DDFSTOP`) más el par `BPLxPTH`+`BPLxPTL` de cada plano. Igual en layout contiguo e
/// interleaved.
[[nodiscard]] constexpr u16 display_words(const SceneResources& res) {
	return static_cast<u16>(20u + 4u * res.planes);
}

/// **Huella en palabras** de la etapa `palette(colors, first, count)`: 2 por color efectivo,
/// con el mismo recorte que `Scheduler::emit_palette` (a `32 - first` y al tamaño de la
/// paleta).
[[nodiscard]] constexpr u16 palette_words(u8 first, u8 count, eng::u32 palette_size) {
	if (first >= 32u || palette_size == 0u || static_cast<eng::u32>(first) >= palette_size) {
		return 0u;
	}
	eng::u32 c = count;
	if (static_cast<eng::u32>(first) + c > 32u) {
		c = 32u - first;
	}
	if (static_cast<eng::u32>(first) + c > palette_size) {
		c = palette_size - static_cast<eng::u32>(first);
	}
	return static_cast<u16>(c * 2u);
}

/// **Huella en palabras** de una zona de `palette_zones`: WAIT de línea (2) más 2 por color
/// efectivo (`Scheduler::emit_palette_zone_at`).
[[nodiscard]] constexpr u16 palette_zone_words(u8 first, u8 count, eng::u32 palette_size) {
	return static_cast<u16>(2u + palette_words(first, count, palette_size));
}

/// **Huella en palabras** de la etapa `reverse_ptrs()`: reemite el par
/// `BPLxPTH`+`BPLxPTL` de cada plano (4 palabras por plano).
[[nodiscard]] constexpr u16 reverse_ptrs_words(const SceneResources& res) {
	return static_cast<u16>(4u * res.planes);
}

/// **Huella en palabras** de la etapa `patchable_zone(line, slots, out)`: WAIT de línea (2)
/// más 2 por slot (un MOVE por slot).
[[nodiscard]] constexpr u16 patchable_zone_words(eng::usize slot_count) {
	return static_cast<u16>(2u + 2u * slot_count);
}

/// **Huella en palabras de UNA intención** de la etapa `intents`, incluido su WAIT, tal como
/// la materializa el `Plan` (que **no** conoce el layout del display): `BitplaneSplit` y
/// `ShiftLines` quedan **sin manejar** (0 palabras) y `SpriteRearm` requiere `sprite_ptr`.
[[nodiscard]] constexpr u16 intent_words(const graphics::CopperIntent& it) {
	switch (it.kind) {
		case graphics::CopperIntentKind::PaletteLine:
		case graphics::CopperIntentKind::PaletteSpan:
			return static_cast<u16>(2u + palette_words(it.first, it.count, it.colors.size()));
		case graphics::CopperIntentKind::SpriteRearm:
			return (it.sprite_ptr == nullptr) ? 0u : 6u; // WAIT + 2 MOVEs
		case graphics::CopperIntentKind::Priority:
			return 4u; // WAIT + 1 MOVE
		case graphics::CopperIntentKind::BitplaneSplit:
		case graphics::CopperIntentKind::ShiftLines:
		default:
			return 0u;
	}
}

/// **Huella en palabras** de la etapa `intents(list)`: suma de `intent_words` más el par de
/// overflow de VPOS (2 palabras) si alguna intención manejada espera una línea > 255
/// (`wait_line_safe` lo emite **una vez**). No depende del orden en que el `Plan` las
/// materialice: el recuento total es el mismo. Asume que la lista es la primera que cruza la
/// 255 (sin un `row_repeat` previo).
[[nodiscard]] constexpr u16 intents_words(const graphics::CopperIntent* list, eng::usize count) {
	u16 words = 0;
	bool overflow = false;
	for (eng::usize i = 0; i < count; ++i) {
		const graphics::CopperIntent& it = list[i];
		const u16 w = intent_words(it);
		words = static_cast<u16>(words + w);
		// Solo `PaletteSpan` usa `wait_position` (sin overflow); el resto, `wait_line_safe`.
		if (w != 0u && it.kind != graphics::CopperIntentKind::PaletteSpan && it.top > 255u) {
			overflow = true;
		}
	}
	if (overflow) {
		words = static_cast<u16>(words + 2u);
	}
	return words;
}

/// **Huella en palabras** de la etapa `row_repeat(rows, repeat, first_line)`: un WAIT de
/// línea (2 palabras, +2 la primera vez que el contador cruza la 255 por el par de overflow)
/// más 3 MOVEs (6 palabras) por cada una de las `rows * repeat` líneas. Etapa de **forma
/// conocida**: permite `static_assert` sobre `copper_word_budget(res)` en compilación, con
/// la misma cuenta que hace la emisión dinámica. Para las dinámicas (intenciones), el
/// presupuesto se comprueba en `materialize`/`end_frame`, nunca por MOVE.
[[nodiscard]] constexpr u16 row_repeat_words(u16 rows, u8 repeat, u16 first_line) {
	const u16 r = (repeat == 0u) ? 1u : repeat;
	const u32 total = static_cast<u32>(rows) * r;
	u16 words = 0;
	bool overflow_sent = false;
	for (u32 i = 0; i < total; ++i) {
		const u16 line = static_cast<u16>(first_line + i);
		words = static_cast<u16>(words + 2u); // WAIT de línea
		if (line > 255u && !overflow_sent) {
			overflow_sent = true;
			words = static_cast<u16>(words + 2u); // par de overflow (0xffdf/0xfffe)
		}
		words = static_cast<u16>(words + 6u); // BPL1MOD + BPL2MOD + BPLCON1
	}
	return words;
}

/// Etapa de **repetición de filas** (cuadruplicado HAM): cada fila lógica ocupa `repeat`
/// líneas; en las `repeat-1` primeras `BPL1MOD/BPL2MOD = -row_bytes` (misma fila) y en la
/// última `0` (avanza). `bplcon1_shift` alterna `BPLCON1` en líneas impares (dither).
/// Huella en palabras: `row_repeat_words(rows, repeat, first_line)`.
/// \param repeat         veces que se repite cada fila lógica (≥1).
/// \param first_line     primera línea raster del efecto.
/// \param bplcon1_shift  (opcional) `BPLCON1` a fijar por fila.
/// \return una etapa `compose` que repite filas por Copper (ahorra fill por frame).
[[nodiscard]] inline auto row_repeat(u8 repeat, u16 first_line, u16 bplcon1_shift = 0u) {
	return [=](Scene& sc) {
		const u16 r = repeat == 0u ? 1u : repeat;
		const u16 back = static_cast<u16>(0u - sc.row_bytes());
		const u32 total = static_cast<u32>(sc.rows()) * r;
		for (u32 i = 0; i < total; ++i) {
			sc.scheduler().wait_line_safe(static_cast<u16>(first_line + i));
			const bool last = ((i % r) == (r - 1u));
			const u16 mod = last ? 0u : back;
			sc.scheduler().move(copper::Register::BPL1MOD, mod);
			sc.scheduler().move(copper::Register::BPL2MOD, mod);
			sc.scheduler().move(copper::Register::BPLCON1,
					    ((i & 1u) != 0u) ? bplcon1_shift : 0u);
		}
	};
}

/// Compone: **valida** `res` contra las capacidades de `limits`, inicializa la escena y
/// ejecuta las etapas en orden, cierra la lista. El perfil es **obligatorio**. El motivo del
/// rechazo queda en `scene.config_error()`. Para configs conocidas en compilación, además,
/// usar `static_assert(valid_scene(res, limits))`.
///
/// El cierre (`Scene::end_build`) valida la lista compuesta con
/// `eng::setup::check_copper_list` (END, registros escribibles para el chipset del perfil y
/// orden de WAITs): una lista que el Copper no podría ejecutar se rechaza en setup.
/// \param scene   escena a construir.
/// \param memory  gestor de memoria (Chip).
/// \param res     recursos (geometría/planos/buffers/layout).
/// \param limits  perfil de display.
/// \param stages  etapas `void(Scene&)` a ejecutar en orden.
/// \return `false` si `res` no es válida, no cabe (ver `config_error()`) o la lista no
///         supera la validación de setup.
/// \tparam Stages número de etapas de la composición
template <class... Stages>
bool compose(Scene& scene, MemoryManager& memory, const SceneResources& res,
	     const DisplayLimits& limits, Stages... stages) {
	if (!scene.init(memory, res, limits)) {
		return false;
	}
	scene.begin_build();
	(stages(scene), ...);
	return scene.end_build();
}

/// **Composición de juego sin config explícita**: perfil OCS/A500 y display derivado de `res`
/// (modo/planos/geometría) + paleta. Es la vía del juego (`ROADMAP_GAME_API.md` §1): el motor elige
/// el perfil y el `BPLCON0`; el `compose` con `DisplayLimits` + etapas queda como escape.
/// \param scene   escena a construir.
/// \param memory  gestor de memoria.
/// \param res     recursos de la escena.
/// \param colors  paleta inicial.
/// \param first   primer color (def. 0).
/// \param count   nº de colores (def. 32).
/// \return `false` si no cabe/config inválida.
inline bool compose(Scene& scene, MemoryManager& memory, const SceneResources& res,
		    eng::PaletteWords colors, u8 first = 0u, u8 count = 32u) {
	return compose(scene, memory, res, ocs_a500, display(res), palette(colors, first, count));
}

} // namespace eng::graphics::composition
