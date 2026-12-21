#pragma once

/// \file actor_sprite.hpp
/// Composicion de sprites hardware de los actores (`SpriteComposeResult`/`Scratch` y las
/// funciones de compose). Definido aparte de `actor_types.hpp`; `actor.hpp` es la
/// cabecera de familia.

#include <eng/core/types/ptr.hpp>
#include <eng/graphics/sprite_attached.hpp>
#include <eng/graphics/sprite_channel_window.hpp>
#include <eng/graphics/sprite_limits.hpp>
#include <eng/graphics/sprite_palette.hpp>
#include <eng/scene/actor_store.hpp>

namespace eng::scene {

/// Resumen de la composición de sprites de un frame.
struct SpriteComposeResult {
	eng::u16 sprites = 0;  ///< sprites hardware publicados (dos por actor *attached*, una por franja)
	eng::u16 degraded = 0; ///< actores que no caben en hardware (`as_bob`)
	eng::u16 bobs = 0;     ///< actores finalmente dibujados como BOB
	eng::u16 cpu = 0;      ///< actores dibujados por CPU (copia síncrona)
	eng::u16 copper = 0;   ///< intenciones de Copper escritas (ancladas a los actores)
	eng::u16 palette = 0;  ///< eventos de paleta por franja (plantillas + arbitraje F7)
	/// **Telemetría de reparto** (para el planner y la batería de estrés): máscara de canales
	/// HW que el frame usa (bit n = `SPRn`) y máximo de placements publicados en un canal.
	/// Se calcula en la misma pasada final, sin alloc ni contenedores.
	eng::u8 channels = 0;  ///< bitmask de canales ocupados (0 = ninguno)
	eng::u8 max_reuse = 0; ///< reusos verticales del canal más cargado
	bool ok = false;       ///< false = rechazo controlado (ver `OBJECT_SYSTEM.md`)
};

/// Valida las invariantes hardware de un conjunto de placements: canal y altura validos,
/// contador vertical OCS (`display_top + vstart + height <= 256`) y separacion vertical
/// minima entre reusos del mismo canal. No exige que el span venga ordenado.
[[nodiscard]] inline bool sprite_placements_layout_ok(
	eng::Span<const eng::graphics::HwSpritePlacement> ps, eng::u16 display_top) noexcept {
	for (eng::usize i = 0u; i < ps.size(); ++i) {
		const eng::graphics::HwSpritePlacement& p = ps[i];
		if (p.channel >= eng::graphics::kSpriteChannels ||
		    !eng::graphics::sprite_vstart_in_range(p.vstart, p.height, display_top)) {
			return false;
		}
		const eng::u32 a0 = p.vstart;
		const eng::u32 a1 = a0 + p.height + eng::graphics::kSpriteVerticalGapLines;
		for (eng::usize j = 0u; j < i; ++j) {
			const eng::graphics::HwSpritePlacement& q = ps[j];
			if (q.channel != p.channel) continue;
			const eng::u32 b0 = q.vstart;
			const eng::u32 b1 = b0 + q.height + eng::graphics::kSpriteVerticalGapLines;
			if (a0 < b1 && b0 < a1) return false;
		}
	}
	return true;
}

/// Copia cocinada de un actor attached estático. Las vistas apuntan a Chip RAM y no cambian
/// de posición con el actor; `source`/`height` invalidan la caché si cambia el contenido.
/// `true` si los placements estan ordenados por `vstart` (y el lider de un par attached
/// va antes que su companero) para que `present()` emita WAITs de Copper crecientes.
[[nodiscard]] inline bool sprite_placements_sorted(
	eng::Span<const eng::graphics::HwSpritePlacement> ps) noexcept {
	for (eng::usize i = 1u; i < ps.size(); ++i) {
		const eng::graphics::HwSpritePlacement& a = ps[i - 1u];
		const eng::graphics::HwSpritePlacement& b = ps[i];
		if (a.vstart > b.vstart) return false;
		if (a.vstart == b.vstart && a.attach && !b.attach) return false;
	}
	return true;
}

struct AttachedCookedCache {
	eng::ChipView<eng::SpriteTag> even {}; ///< estructura DMA de los planos 0–1
	eng::ChipView<eng::SpriteTag> odd {};  ///< estructura DMA attached de los planos 2–3
	eng::Span<const eng::u16> source {};     ///< frame planar que produjo ambas estructuras (no propietario)
	eng::u16 height = 0u;                   ///< alto en filas incluido en las vistas
	bool valid = false;                     ///< falso hasta completar la primera cocción
};

/// **Frame vigente de la DATA de un sprite**: desplazamiento en words dentro de
/// `Visual::pixels` para el frame actual de la animación. Sin animación o sin
/// `frame_stride` es 0 (la base). Si el stride no cabe en la hoja se cae a la base
/// (rechazo controlado; nunca lee fuera del `Span`).
/// \param a actor con `visual` y estado de animación.
/// \return offset en words desde `visual.pixels.data()`.
[[nodiscard]] inline eng::usize actor_frame_word_offset(const Actor& a) noexcept {
	if (a.desc.visual.frame_stride == 0u || !a.desc.animation.valid()) {
		return 0u;
	}
	// Los sheets de dos frames son el caso dominante: evitar el producto de 32 bits
	// en el bucle de refresh (68000 no tiene mul.l nativo).
	if (a.anim.index == 0u) return 0u;
	const eng::usize stride_words = a.desc.visual.frame_stride >> 1u;
	if (a.anim.index == 1u) {
		return (stride_words < a.desc.visual.pixels.size()) ? stride_words : 0u;
	}
	eng::usize byte_off = a.anim.index;
	byte_off *= a.desc.visual.frame_stride;
	return (byte_off / 2u < a.desc.visual.pixels.size()) ? byte_off / 2u : 0u;
}

/// Resultado de la cocción de un par *attached* para el frame vigente.
struct AttachedPairData {
	eng::ChipView<eng::SpriteTag> even {}; ///< estructura del canal par (planos 0–1)
	eng::ChipView<eng::SpriteTag> odd {};  ///< estructura del canal impar (planos 2–3 + ATTACH)
};

/// **Cocina/reutiliza el par *attached* del frame vigente**. La caché por actor
/// evita recomponer las dos estructuras DMA si la fuente y el alto no cambian; si
/// cambia el frame (`source`) o el alto, se recocina en las mismas vistas. Sin
/// caché o sin sitio en el pool devuelve vistas vacías (rechazo controlado).
/// \param a         actor con `Visual` de 4 planos y 16 px de ancho.
/// \param h         alto del frame vigente en filas.
/// \param word_off  offset del frame dentro de `visual.pixels` (words).
/// \param pool      pool Chip del llamador para estructuras DMA.
/// \param used      cursor del pool (in/out); avanza si reserva estructuras nuevas.
/// \param cache     caché por actor (`Ref` vacío = sin caché).
/// \return las dos vistas cocinadas, o vacías si la hoja/pool no alcanzan.
[[nodiscard]] inline AttachedPairData cook_actor_attached_pair(
	const Actor& a, eng::u16 h, eng::usize word_off, eng::ChipView<eng::SpriteTag> pool,
	eng::usize& used, eng::Ref<AttachedCookedCache> cache) noexcept {
	AttachedPairData out {};
	const eng::usize src_words = static_cast<eng::usize>(h) * 4u;
	if (a.desc.visual.layout != eng::graphics::VisualLayout::PlanarContiguous ||
	    word_off > a.desc.visual.pixels.size() ||
	    a.desc.visual.pixels.size() - word_off < src_words) {
		return out;
	}
	const eng::usize struct_bytes =
		static_cast<eng::usize>(eng::graphics::attached_pair_structure_words(h)) * 2u;
	const eng::Span<const eng::u16> source =
		a.desc.visual.pixels.subspan(word_off, src_words);
	bool cook_needed = true;
	if (cache.valid() && cache->valid && cache->even.size() >= struct_bytes &&
	    cache->odd.size() >= struct_bytes) {
		out.even = cache->even.subview(0u, struct_bytes);
		out.odd = cache->odd.subview(0u, struct_bytes);
		cook_needed = cache->source.data() != source.data() || cache->height != h;
	}
	if (out.even.empty() || out.odd.empty()) {
		if (pool.empty() || used > pool.size() ||
		    pool.size() - used < struct_bytes * 2u) {
			return {};
		}
		out.even = pool.subview(used, struct_bytes);
		out.odd = pool.subview(used + struct_bytes, struct_bytes);
		used += struct_bytes * 2u;
	}
	if (cook_needed && !eng::graphics::cook_attached_pair(
				   a.desc.visual, h, word_off, eng::graphics::kSpriteOffPos,
				   eng::graphics::kSpriteOffCtl, out.even, out.odd)) {
		return {};
	}
	if (cache.valid()) {
		cache->even = out.even;
		cache->odd = out.odd;
		cache->source = source;
		cache->height = h;
		cache->valid = true;
	}
	return out;
}

/// Buffers del llamador para `compose_sprites` (capacidad fija, sin heap).
struct SpriteComposeScratch {
	eng::Span<ActorId> order {};           ///< orden de emisión (tamaño = aforo)
	eng::Span<SpriteIntent> intents {};    ///< una intención por actor (dos si va en par *attached*, una por franja)
	eng::Span<eng::u16> intent_actor {};   ///< slot del actor de `intents[i]`
	eng::Span<SpriteSlot> slots {};        ///< canales asignados por el allocator
	eng::Span<HwSpritePlacement> placements {}; ///< sprites publicados
	eng::Span<CopperIntent> copper {};     ///< intenciones de Copper ancladas
	eng::Span<SpritePaletteEvent> palette {}; ///< paleta por franja de las plantillas
	/// Pool **Chip** del llamador para las estructuras DMA de los pares *attached* (dos
	/// por par; `attached_pair_structure_words(h) * 2` bytes cada una). Vacío o
	/// insuficiente = la composición rechaza el par (nunca cocina fuera de rango).
	eng::ChipView<eng::SpriteTag> cooked {};
	eng::usize cooked_used = 0; ///< cursor del pool; lo avanza `compose_sprites`
	/// **Orden Y del frame anterior** (memoria para el orden incremental): recibe la
	/// secuencia de actores del frame previo (slot por actor, en el orden en que quedaron
	/// sus intents tras el sort por `top`) y devuelve la de este frame. Con una escena
	/// cuyos actores se mueven poco, el sort estable por `top` pasa de O(n²) a O(n) y los
	/// empates conservan su orden entre frames (determinista). Opcional: vacío = sin memoria.
	eng::Span<eng::u16> prev_actors {};
	eng::u16 prev_count = 0u;
	/// Scratch opcional para counting-sort estable por línea; evita mover intents grandes en inserción.
	eng::Span<SpriteIntent> sort_intents {};
	eng::Span<eng::u16> sort_actor {};
	eng::Span<eng::u16> y_offsets {};
	eng::Span<AttachedCookedCache> cooked_pairs {};
};

/// Compone los sprites del frame a partir de los actores:
///
///   1. orden de emisión por superficie y `z` (`plan_actor_order`);
///   2. las intenciones de sprite de cada actor, ordenadas por `top` (`build_sprite_intents`);
///      un actor con **par *attached*** produce dos contiguas (canal par + impar con `attach`)
///      y uno con **plantilla de franjas** una por segmento, encadenadas al mismo canal;
///   3. reparto de canales con multiplexado, tiras y cadenas (`SpriteAllocator`);
///   4. los que caben se publican como `HwSpritePlacement` (para `SpriteManager::apply`); un
///      par *attached* publica DOS —cada una con su estructura DMA cocinada en `s.cooked`
///      (`cook_attached_pair`, cabecera OFF)—, y una cadena publica **una por franja**
///      (mismo canal; el emisor rearma en cada `vstart`), con la DATA del frame vigente;
///   5. los degradados a BOB se dibujan en el `FramePlan`, en orden por superficie y `z`
///      (cada actor degradado se dibuja UNA vez, desde su `Visual` de 4 planos o normal);
///   6. las necesidades de Copper ancladas de cada actor y la **paleta por franja** de su
///      plantilla se escriben en `copper`;
///   7. **arbitraje de paleta de sprites (F7)**: los actores con `ActorDesc::sprite_palette`
///      declaran sus colores; el planificador decide **conmutación** (evento de paleta en su
///      franja) o **degradación a BOB** (conflicto irresoluble en la misma franja/registros,
///      el de menor orden de emisión cae). Los eventos de paleta quedan ordenados por línea.
///
/// `ledger` (opcional) descuenta los canales que ocupan los **fondos por sprites** (ventanas:
/// ver `docs/engine/architecture/SPRITE_CHANNEL_WINDOWS.md`): cada actor solo puede usar los
/// canales libres de su intervalo, y los recupera por encima/por debajo. Ventanas que solapan
/// en líneas con canales distintos conviven (el límite es por canal).
///
/// Es un paso PURO de composición: no escribe registros. Las necesidades de Copper se
/// emiten para todos los actores (son contenido anclado a su Y); las que dependan de un
/// canal de sprite concreto (rearmes) deben declararse solo en actores que vayan a
/// materializarse como sprite. Devuelve el resumen; `ok == false` marca rechazo.
/// \tparam MaxActors capacidad máxima de actores
template <eng::u16 MaxActors>
inline SpriteComposeResult compose_sprites(FramePlan& plan, ActorStore<MaxActors>& store,
					   const ActorEmitContext& ctx, eng::u16 display_top,
					   SpriteComposeScratch& s,
					   eng::Ref<Plan> copper_plan = {},
					   eng::Ref<const eng::graphics::SpriteChannelLedger> ledger = {}) {
	SpriteComposeResult r {};
	if (store.count() == 0u) {
		r.ok = true; // nada que componer
		return r;
	}
	if (s.order.empty() || s.intents.empty() || s.intent_actor.empty() ||
	    s.slots.empty() || s.placements.empty()) {
		return r;
	}
	if (s.cooked_pairs.empty()) s.cooked_used = 0u; // callers sin caché usan un pool temporal por frame
	const eng::u16 ordered = plan_actor_order(store, s.order);
	if (ordered == 0u) {
		return r; // no caben en el buffer del llamador
	}
	// **Orden Y incremental** (memoria del frame anterior): si el scratch trae la
	// secuencia de actores del frame previo (en el orden en que quedaron tras el sort por
	// `top`), se reordena el orden de emisión para llegar **casi ordenado por `top`** al
	// sort estable de `build_sprite_intents` — mismo resultado, menos movimientos (O(n) con
	// actores que se mueven poco). Los actores nuevos (no presentes antes) van al final, en
	// su orden por superficie/`z`.
	if (!s.prev_actors.empty() && s.prev_count != 0u) {
		u16 rank[MaxActors];
		for (eng::u16 k = 0u; k < MaxActors; ++k) {
			rank[k] = 0xffffu; // no estaba en el frame anterior
		}
		const eng::u16 pc = s.prev_count < static_cast<eng::u16>(s.prev_actors.size())
					    ? s.prev_count
					    : static_cast<eng::u16>(s.prev_actors.size());
		for (eng::u16 k = 0u; k < pc; ++k) {
			const eng::u16 slot = s.prev_actors[k];
			if (slot < MaxActors) {
				rank[slot] = k;
			}
		}
		for (eng::u16 i = 1u; i < ordered; ++i) {
			const ActorId cur = s.order[i];
			const eng::u16 cur_rank = rank[cur.index];
			eng::u16 j = i;
			while (j > 0u && rank[s.order[j - 1u].index] > cur_rank) {
				s.order[j] = s.order[j - 1u];
				--j;
			}
			s.order[j] = cur;
		}
	}
	// `n` cuenta INTENTS, no actores: un par *attached* produce dos (líder + impar).
	const eng::u16 n = build_sprite_intents(store, s.order.first(ordered), ctx, s.intents,
						 s.intent_actor, s.sort_intents, s.sort_actor,
						 s.y_offsets);
	if (n == 0u) {
		// Sin intents: puede ser una escena solo-CPU (no es rechazo) o un rechazo
		// controlado (p. ej. grupo + attached). Distinguirlos evita silenciar errores.
		bool cpu_only = true;
		for (eng::u16 i = 0u; i < MaxActors; ++i) {
			if (store.used(i) && !store.at(i).desc.force_cpu) {
				cpu_only = false;
				break;
			}
		}
		r.ok = cpu_only;
		return r;
	}
	// Guarda la secuencia de actores de este frame (su orden Y tras el sort por `top`):
	// memoria para el orden incremental del siguiente.
	if (!s.prev_actors.empty()) {
		eng::util::BitSet<MaxActors> seen_pa {};
		eng::u16 pc = 0u;
		for (eng::u16 i = 0u; i < n; ++i) {
			const eng::u16 slot = s.intent_actor[i];
			if (seen_pa.test(slot)) {
				continue;
			}
			seen_pa.set(slot);
			if (pc < static_cast<eng::u16>(s.prev_actors.size())) {
				s.prev_actors[pc++] = slot;
			}
		}
		s.prev_count = pc;
	}
	SpriteAllocator{}.assign(s.intents.first(n), s.slots, ledger);
	// La fachada por intención puede pedir BOB explícitamente (`force_bob`): se marca
	// después del reparto para que no consuma un canal ni participe en el arbitraje de
	// paleta. `emit_bob_fallbacks` lo dibuja una sola vez por actor.
	for (eng::u16 i = 0u; i < n; ++i) {
		if (store.at(s.intent_actor[i]).desc.force_bob) {
			s.slots[i].as_bob = true;
		}
	}

	// **F7: arbitraje de paleta de los sprites** (opt-in por actor, `sprite_palette`). Con
	// las necesidades derivadas del canal asignado (par `16+4·(c/2)`; *attached* `17..31`),
	// `plan_sprite_palettes` decide por uso: `CopperSwitch` (conmutación al entrar en su
	// franja — se emite como `SpritePaletteEvent` para que el emisor la intercale con los
	// rearmes) o `Degrade` (conflicto en la misma franja/registros: el actor entero pasa a
	// BOB, como el overflow del allocator). Sin declaración, el actor no participa.
	{
		eng::graphics::SpritePaletteUse uses[MaxActors] {};
		eng::graphics::SpritePaletteDecision dec[MaxActors] {};
		u16 use_actor[MaxActors] {};
		eng::u16 use_count = 0u;
		eng::util::BitSet<MaxActors> pal_done {};
		for (eng::u16 i = 0; i < n; ++i) {
			const eng::u16 slot = s.intent_actor[i];
			if (pal_done.test(slot) || s.slots[i].as_bob) {
				continue; // un uso por actor; los BOB tienen paleta de playfield
			}
			pal_done.set(slot);
			auto a = store.get(store.id_at(slot));
			// La paleta viaja como vista de dominio con tamaño (`PaletteWords`); una vista
			// que no cubra COLOR16..31 (32 entradas) se ignora (nunca se lee fuera de rango).
			if (!a.valid() || a->desc.sprite_palette.size() < 32u ||
			    !a->desc.sprite_template.empty()) {
				continue; // sin declaración (o la plantilla ya arbitra su paleta)
			}
			// Franja del actor (min top / max bottom de sus intents) y registros del canal.
			u16 top = s.intents[i].top;
			u16 bottom = s.intents[i].bottom;
			const bool pair = (static_cast<eng::u16>(i + 1u) < n) &&
					  s.intents[i + 1u].attach &&
					  s.intent_actor[i + 1u] == slot;
			for (eng::u16 k = 0; k < n; ++k) {
				if (s.intent_actor[k] != slot) {
					continue;
				}
				if (s.intents[k].top < top) top = s.intents[k].top;
				if (s.intents[k].bottom > bottom) bottom = s.intents[k].bottom;
			}
			eng::graphics::SpritePaletteUse& u = uses[use_count];
			u.channel = s.slots[i].channel;
			u.need.first = pair ? 17u
					    : static_cast<u8>(16u + 4u * (s.slots[i].channel / 2u));
			u.need.count = pair ? 15u : 4u;
			u.need.top = top;
			u.need.bottom = bottom;
			u.colors = a->desc.sprite_palette;
			u.z = static_cast<u8>(i); // orden de emisión (mayor = delante)
			use_actor[use_count] = slot;
			++use_count;
		}
		if (use_count != 0u) {
			(void)eng::graphics::plan_sprite_palettes(
				eng::Span<const eng::graphics::SpritePaletteUse> {uses, use_count},
				eng::Span<eng::graphics::SpritePaletteDecision> {dec, use_count}, {});
			for (eng::u16 k = 0; k < use_count; ++k) {
				if (dec[k] == eng::graphics::SpritePaletteDecision::CopperSwitch) {
					if (r.palette < s.palette.size()) {
						eng::graphics::SpritePaletteEvent& ev = s.palette[r.palette++];
						ev.line = uses[k].need.top;
						// 0-based: `colors[first+i]` -> `COLOR[first+i]` (vista recortada
						// a los registros que el actor usa en su canal).
						ev.colors = uses[k].colors.subspan(uses[k].need.first,
										  uses[k].need.count);
						ev.first = uses[k].need.first;
					}
				} else if (dec[k] == eng::graphics::SpritePaletteDecision::Degrade) {
					for (eng::u16 j = 0; j < n; ++j) {
						if (s.intent_actor[j] == use_actor[k]) {
							s.slots[j].as_bob = true; // el actor entero cae a BOB
						}
					}
				}
			}
		}
	}
	// Un actor puede aportar varios intents (par *attached*, cadena de franjas): el
	// Copper y la paleta se emiten UNA vez (su primer intent); los placements, uno por
	// intent en el orden (ascendente por `top`) que exonera `emit_placements_into`.
	eng::util::BitSet<MaxActors> done {};
	for (eng::u16 i = 0; i < n; ++i) {
		const eng::u16 slot = s.intent_actor[i];
		const bool first = !done.test(slot);
		done.set(slot);
		auto a = store.get(store.id_at(slot));
		if (!a.valid()) {
			return r;
		}
		if (first) {
			const Frame f = actor_current_frame(*a);
			const DirtyRect rect = actor_screen_rect(*a, f, ctx.cam_x, ctx.cam_y);
			if (copper_plan.valid()) {
				// Al Plan, con la prioridad (superficie, z) del actor: activa la fusion de
				// conflictos en la misma linea.
				r.copper = static_cast<eng::u16>(
					r.copper +
					actor_add_copper(*copper_plan, *a, rect.top, display_top));
			} else {
				const eng::usize room = s.copper.size() > r.copper
								? s.copper.size() - r.copper
								: 0u;
				r.copper = static_cast<eng::u16>(
					r.copper + actor_emit_copper(*a, rect.top, display_top,
								     s.copper.subspan(r.copper, room)));
			}
			// **Paleta por franja de la plantilla** (`HwSpritePaletteSwitch`): evento
			// 0-based (como el switch) con la línea ya absoluta en la escala del sprite
			// (la misma que `HwSpritePlacement::vstart`); el emisor lo intercala con los
			// rearmes (`emit_placements_into`).
			const eng::graphics::HwSpriteTemplateView tpl = a->desc.sprite_template;
			eng::u16 span = 0u;
			for (eng::usize k = 0; k < tpl.segments.size(); ++k) {
				span = static_cast<eng::u16>(span + tpl.segments[k].height + 1u);
			}
			if (span != 0u) {
				span = static_cast<eng::u16>(span - 1u); // sin el gap final
			}
			for (eng::usize k = 0; k < tpl.switches.size(); ++k) {
				const eng::graphics::HwSpritePaletteSwitch& sw = tpl.switches[k];
				if (sw.line >= span || sw.colors.empty()) {
					continue; // fuera del tramo o switch vacío
				}
				if (r.palette >= s.palette.size()) {
					continue; // sin sitio: se omite (no invalida el frame)
				}
				SpritePaletteEvent& ev = s.palette[r.palette++];
				ev.line = static_cast<eng::u16>(rect.top + sw.line);
				ev.colors = sw.colors;
				ev.first = sw.first;
			}
		}
		if (s.slots[i].as_bob) {
			if (first) {
				++r.degraded;
			}
			continue;
		}
		// **Animación del bitmap del sprite** (SPRITE_CHANNEL_WINDOWS §7): la DATA publicada es
		// la del **frame vigente** de la animación, igual que un BOB animado: `base + índice *
		// frame_stride` (bytes). Sin stride (0) o sin animación, la base. Si la hoja no cubre
		// ese frame, se cae a la base (rechazo controlado, nunca lectura fuera de rango).
		const eng::usize word_off = actor_frame_word_offset(*a);
		const eng::u16 h = static_cast<eng::u16>(s.intents[i].bottom - s.intents[i].top);
		if (h == 0u) {
			return r;
		}
		if (eng::graphics::visual_is_attached_pair(a->desc.visual)) {
			if (!first) {
				continue; // el líder ya publicó los dos canales del par
			}
			// **Par *attached* end-to-end**: el `Visual` trae los 4 planos del frame; el
			// engine cocina las DOS estructuras DMA (par = planos 0-1, impar = 2-3 +
			// ATTACH) en el pool Chip del llamador y publica un placement por canal, en
			// la misma X/Y (AHRM cap. 4, «Attached Sprites»).
			if (i + 1u >= n || !s.intents[i + 1u].attach ||
			    s.intent_actor[i + 1u] != s.intent_actor[i]) {
				return r; // un `attached` sin su intent impar es un par mal formado
			}
			if (s.slots[i + 1u].as_bob) {
				return r; // el allocator reparte el par entero o ninguno
			}
			if (static_cast<eng::u16>(r.sprites + 2u) > s.placements.size()) {
				return r; // sin sitio para publicar los dos canales del par
			}
			const eng::usize cache_slot =
				s.cooked_pairs.size() > slot ? slot : s.cooked_pairs.size();
			eng::Ref<AttachedCookedCache> cache {};
			if (cache_slot < s.cooked_pairs.size()) cache = s.cooked_pairs[cache_slot];
			const AttachedPairData pair = cook_actor_attached_pair(
				*a, h, word_off, s.cooked, s.cooked_used, cache);
			if (pair.even.empty() || pair.odd.empty()) {
				return r; // hoja/pool insuficiente: rechazo controlado
			}
			// `SPRxPT` apunta a la DATA (tras la cabecera POS/CTL) y el canal termina en
			// el par de ceros: misma vista que consume `SpriteManager::arm_object`.
			const eng::usize data_bytes = static_cast<eng::usize>(h) * 4u + 4u;
			HwSpritePlacement& pe = s.placements[r.sprites];
			pe = HwSpritePlacement {};
			pe.channel = s.slots[i].channel;
			pe.priority = s.intents[i].priority;
			pe.hpos = s.intents[i].hpos;
			pe.vstart = s.intents[i].top;
			pe.height = h;
			pe.width_words = 1u;
			pe.attach = false;
			pe.data = pair.even.subview(4u, data_bytes);
			++r.sprites;
			HwSpritePlacement& po = s.placements[r.sprites];
			po = HwSpritePlacement {};
			po.channel = s.slots[i + 1u].channel;
			po.priority = pe.priority;
			po.hpos = pe.hpos;
			po.vstart = pe.vstart;
			po.height = h;
			po.width_words = 1u;
			po.attach = true; // canal impar del par: une los 4 bits sobre COLOR16-31
			po.data = pair.odd.subview(4u, data_bytes);
			++r.sprites;
			continue;
		}
		const eng::graphics::HwSpriteTemplateView tpl = a->desc.sprite_template;
		if (!tpl.empty()) {
			// **Franja de una plantilla** ("chasing the raster"): una placement por
			// segmento, todas en el canal que el allocator reservó para la cadena; el
			// emisor rearma el canal en el `vstart` de cada franja. `chain_index` indexa
			// el segmento proyectado por `build_sprite_intents`.
			const eng::u16 k = s.intents[i].chain_index;
			if (k >= tpl.segments.size()) {
				return r; // cadena mal formada
			}
			const eng::graphics::HwSpriteSegment& seg = tpl.segments[k];
			const eng::usize seg_words = static_cast<eng::usize>(seg.height) *
						     tpl.width_words * 2u;
			if (tpl.bitmap.size() < static_cast<eng::usize>(seg.data_offset) + seg_words) {
				return r; // el bitmap no cubre la franja
			}
			if (r.sprites >= s.placements.size()) {
				return r;
			}
			HwSpritePlacement& p = s.placements[r.sprites];
			p = HwSpritePlacement {};
			p.channel = s.slots[i].channel;
			p.priority = s.intents[i].priority;
			p.hpos = s.intents[i].hpos;
			p.vstart = s.intents[i].top;
			p.height = static_cast<eng::u16>(s.intents[i].bottom - s.intents[i].top);
			p.width_words = tpl.width_words;
			p.attach = false;
			// Mismo contrato que `emit_template_into`: `SPRxPT` apunta a la DATA de la
			// franja dentro del bitmap cocinado (Chip) de la plantilla.
			p.data = eng::ChipView<eng::SpriteTag> {
				eng::Address<eng::MemoryKind::Chip>::from_storage(
					tpl.bitmap.data() + seg.data_offset),
				seg_words * 2u};
			++r.sprites;
			continue;
		}
		if (r.sprites >= s.placements.size()) {
			return r; // sin sitio para publicar el sprite
		}
		HwSpritePlacement& p = s.placements[r.sprites];
		p = HwSpritePlacement {};
		p.channel = s.slots[i].channel;
		p.priority = a->desc.sprite_priority;
		p.hpos = s.intents[i].hpos;
		p.vstart = s.intents[i].top;
		p.height = h;
		p.width_words = s.intents[i].width_words;
		p.attach = s.intents[i].attach;
		// Puente documentado `Visual` -> contrato DMA: el camino de sprite exige contenido en
		// **Chip** (los `Visual` del camino de sprite se cocinan en Chip; `sprite-layer.md` §9).
		// El tipo `ChipView<SpriteTag>` del placement fuerza que el emisor no lo olvide.
		p.data = eng::ChipView<eng::SpriteTag> {
			eng::Address<eng::MemoryKind::Chip>::from_storage(a->desc.visual.pixels.data() +
									  word_off),
			(a->desc.visual.pixels.size() - word_off) * 2u};
		++r.sprites;
	}

	const eng::u16 emitted = emit_bob_fallbacks(plan, store, s.intent_actor, s.slots, n, ctx);
	if (emitted == 0u && r.degraded != 0u) {
		return r; // un degradado fue rechazado
	}
	// Los eventos de paleta quedan en orden de línea (el emisor los fusiona con los rearmes
	// y el Copper no espera hacia atrás): ordenación por inserción (n pequeño).
	for (eng::u16 i = 1u; i < r.palette; ++i) {
		const eng::graphics::SpritePaletteEvent key = s.palette[i];
		eng::u16 j = i;
		while (j > 0u && s.palette[j - 1u].line > key.line) {
			s.palette[j] = s.palette[j - 1u];
			--j;
		}
		s.palette[j] = key;
	}
	r.bobs = emitted;
	// Telemetría del reparto: una pasada sobre los placements ya publicados (máx. 8 canales).
	eng::u8 reuse[eng::graphics::kSpriteChannels] {};
	for (eng::u16 i = 0u; i < r.sprites; ++i) {
		const eng::u8 c = s.placements[i].channel;
		if (c >= eng::graphics::kSpriteChannels) {
			continue;
		}
		r.channels = static_cast<eng::u8>(r.channels | static_cast<eng::u8>(1u << c));
		const eng::u8 n = static_cast<eng::u8>(reuse[c] + 1u);
		reuse[c] = n;
		if (n > r.max_reuse) {
			r.max_reuse = n;
		}
	}
	r.ok = true;
	return r;
}

} // namespace eng::scene
