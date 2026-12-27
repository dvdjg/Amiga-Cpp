#pragma once

/// \file game_api_types.hpp
/// **Tipos del contrato D de juego v0.1** (`game_api.hpp`): vocabulario de dominio que consume
/// el juego (escena, sprites, animación, actores, tilemap, mundo, cámara, colisión, entrada,
/// assets tipados por nombre y utilidades mínimas) sin exponer los tipos internos del engine.
/// Se mantiene separado de `game_api.hpp` para que el paraguas sea corto y para que los
/// adaptadores puedan reutilizarse desde el runtime de contrato.
///
/// Las firmas y la semántica exactas están congeladas en
/// `docs/engine/architecture/GAME_API_V1_SPEC.md` (v0.1). Cualquier símbolo nuevo entra por
/// `out/coordination/api_v1/GAPS.md` y se refleja antes en esa especificación.
///
/// ```cpp
/// struct Play : eng::Scene {
///     void update(auto& app) { if (app.input().pad0.fire) app.play_sfx("bounce"); }
///     void render(auto& app) { auto s = app.screen(); (void)s.text(8, 8, "HOLA", 1u); app.present(); }
/// };
/// ```

#include <eng/core/math/random.hpp>
#include <eng/core/types/box.hpp>
#include <eng/core/types/ptr.hpp>
#include <eng/core/types/span.hpp>
#include <eng/core/types/types.hpp>
#include <eng/core/types/typed.hpp>
#include <eng/core/util/string_view.hpp>
#include <eng/core/util/type_traits.hpp>
#include <eng/core/util/util.hpp>
#include <eng/field/tilemap_view.hpp>
#include <eng/graphics/anim.hpp>
#include <eng/graphics/bitmap_view.hpp>
#include <eng/graphics/palette.hpp>
#include <eng/graphics/sprite_asset.hpp>
#include <eng/input/input.hpp>
#include <eng/scene/virtual_scene.hpp>
#include <eng/api/screen.hpp>

namespace eng {

/// **Protocolo de escena de juego**: cuatro ganchos opcionales que el `App` invoca por
/// *duck typing* (sin tabla virtual ni heap). Una escena puede heredar de `Scene` para obtener
/// los ganchos vacíos por defecto y sobrescribir solo los que necesite, o declararlos
/// directamente; el despacho es estático en ambos casos.
///
/// Semántica: `enter` se llama una vez al empujar la escena (`push_scene`/`set_scene`), `exit`
/// una vez al sacarla (`pop_scene`/`set_scene`), `update` una vez por frame antes de `render` y
/// `render` una vez por frame justo antes de que el juego publique (`present`). Mientras la
/// escena está en la cima de la pila, sustituye al `update`/`render` del `Game`.
struct Scene {
	/// Se llama al entrar en la escena (setup de la escena, música inicial, estado).
	/// \param app fachada del juego (se usa como `auto&`; no se nombra el tipo concreto).
	void enter(auto& app) { (void)app; }
	/// Se llama al salir de la escena (silenciar música, liberar estado lógico).
	/// \param app fachada del juego.
	void exit(auto& app) { (void)app; }
	/// Lógica del frame (entrada, física, animación). No dibuja.
	/// \param app fachada del juego.
	void update(auto& app) { (void)app; }
	/// Dibujo del frame sobre `app.screen()`; el juego llama `app.present()` al terminar.
	/// \param app fachada del juego.
	void render(auto& app) { (void)app; }
};

/// **Sprite de juego**: asset cocinado (geometría + hoja de frames + política) que se pide por
/// nombre con `app.assets().sprite("...")` y se dibuja con `app.screen().sprite(...)` o dentro
/// de un `SpriteLayer`. El tipo es el `graphics::Sprite` existente; el juego lo usa como valor
/// opaco (no construye ni interpreta su hoja).
using Sprite = graphics::Sprite;

/// **Animación de juego**: secuencia de índices de frame con duración en frames de juego por
/// frame. El juego la avanza con `update()` y dibuja con `screen.sprite(sprite, x, y, anim.frame())`.
/// No reserva memoria: `frames` y `durations` son vistas no propietarias del juego.
using Anim = graphics::Anim;

/// **Actor de juego** de un `SpriteLayer`: un sprite, su posición de pantalla (píxeles, esquina
/// superior izquierda del frame), el frame visible y su visibilidad. La memoria del sprite la
/// posee el asset del manifiesto; este valor solo guarda la vista de dibujo.
struct Actor {
	Sprite sprite {};      ///< sprite a dibujar; inválido = se omite en `SpriteLayer::draw`.
	s16 x = 0;             ///< coordenada X de pantalla del ancla superior izquierda (px).
	s16 y = 0;             ///< coordenada Y de pantalla del ancla superior izquierda (px).
	u8 frame = 0u;         ///< índice de frame de la hoja (0 = primero).
	bool visible = true;   ///< `false` = no se dibuja (el actor conserva su slot).
};

/// **Capa de sprites de juego**: lista fija (sin heap) de `Actor` con orden de dibujo por
/// inserción; `draw` emite cada actor visible sobre un `Screen`. Se usa como valor miembro de la
/// escena; el juego añade/mueve actores y la dibuja con `screen.bobs(layer)`.
class SpriteLayer {
public:
	/// Capacidad fija de actores de una capa (sin heap); `add` devuelve `false` al superarla.
	static constexpr u16 kCapacity = 32u;

	/// Añade un actor al final de la lista (se dibuja después de los anteriores).
	/// \param actor sprite, posición y frame iniciales.
	/// \return `true` si quedó registrado; `false` si la capa está llena.
	[[nodiscard]] bool add(const Actor& actor) noexcept {
		if (m_count >= kCapacity) {
			return false;
		}
		m_actors[m_count] = actor;
		++m_count;
		return true;
	}
	/// Vacía la capa (los slots se reutilizan en el siguiente `add`).
	void clear() noexcept { m_count = 0u; }
	/// Mueve el actor `index` a la posición de pantalla `(x, y)` en píxeles.
	/// \return `false` si `index >= count()`.
	[[nodiscard]] bool move(u16 index, s16 x, s16 y) noexcept {
		if (index >= m_count) {
			return false;
		}
		m_actors[index].x = x;
		m_actors[index].y = y;
		return true;
	}
	/// Fija el frame visible del actor `index` (índice de la hoja del sprite).
	/// \return `false` si `index >= count()`.
	[[nodiscard]] bool set_frame(u16 index, u8 frame) noexcept {
		if (index >= m_count) {
			return false;
		}
		m_actors[index].frame = frame;
		return true;
	}
	/// Muestra u oculta el actor `index` sin liberar su slot.
	/// \return `false` si `index >= count()`.
	[[nodiscard]] bool set_visible(u16 index, bool visible) noexcept {
		if (index >= m_count) {
			return false;
		}
		m_actors[index].visible = visible;
		return true;
	}
	/// \return número de actores registrados (0..`kCapacity`).
	[[nodiscard]] u16 count() const noexcept { return m_count; }
	/// Observador anulable al actor `index`; inválido si `index >= count()`.
	/// \param index posición en la lista de actores.
	[[nodiscard]] Ref<Actor> at(u16 index) noexcept {
		return index < m_count ? Ref<Actor> {m_actors[index]} : Ref<Actor> {};
	}
	/// Dibuja todos los actores visibles en orden de inserción sobre `screen`, usando
	/// `Screen::sprite` (el motor elige cómo se materializa cada sprite).
	/// \param screen contexto de dibujo del frame; debe estar ligado a la escena.
	/// \return número de actores dibujados (el sprite puede ser rechazado por el destino).
	[[nodiscard]] u16 draw(Screen& screen) const noexcept {
		u16 drawn = 0u;
		for (u16 i = 0u; i < m_count; ++i) {
			const Actor& actor = m_actors[i];
			if (!actor.visible || !actor.sprite.valid()) {
				continue;
			}
			if (screen.sprite(actor.sprite, actor.x, actor.y, actor.frame)) {
				++drawn;
			}
		}
		return drawn;
	}

private:
	Actor m_actors[kCapacity] {}; ///< actores registrados en orden de dibujo.
	u16 m_count = 0u;              ///< cuántos slots de `m_actors` están ocupados (0..`kCapacity`).
};

/// **Tilemap de juego**: mapa de ids de tile + banco de tiles + paleta, consultable por celda
/// con `tile_at` (con ajuste toroidal) y ligable a un `World`. Es un valor no propietario: la
/// memoria del banco y de las celdas la posee el manifiesto de assets.
class Tilemap {
public:
	/// Construye la vista D a partir del adaptador interno de tilemap (uso del engine).
	/// \param view vista de tilemap ya validada por el backend de assets.
	explicit constexpr Tilemap(const playfield::TilemapView& view) noexcept : m_view(view) {}
	/// Tilemap vacío (`valid() == false`, `cols() == rows() == 0`).
	constexpr Tilemap() = default;

	/// `true` si hay banco, celdas y dimensiones válidas.
	[[nodiscard]] constexpr bool valid() const noexcept { return m_view.valid(); }
	/// \return número de columnas del mapa (0 si vacío).
	[[nodiscard]] constexpr u16 cols() const noexcept { return m_view.cols; }
	/// \return número de filas del mapa (0 si vacío).
	[[nodiscard]] constexpr u16 rows() const noexcept { return m_view.rows; }
	/// Id de tile del banco en la celda `(col, row)`; ajusta de forma toroidal si el mapa tiene
	/// dimensiones válidas. `col`/`row` son índices de celda (no píxeles).
	/// \return id de tile (0 si el tilemap está vacío).
	[[nodiscard]] constexpr u16 tile_at(u16 col, u16 row) const noexcept {
		return m_view.tile_at(col, row);
	}

private:
	playfield::TilemapView m_view {}; ///< vista no propietaria del banco, celdas y paleta.
};

/// **Cámara 2D de juego**: ventana al mundo en píxeles; `scroll_x`/`scroll_y` son la esquina
/// superior izquierda visible. En modo acotado recorta al mundo (`reset`); en modo toroidal
/// envuelve en los ejes con período (`reset_ring`). El motor consume esta posición al
/// materializar el mundo/capas; el juego solo la mueve en `update`.
class Camera {
public:
	/// Cámara acotada al rectángulo de mundo `world` con un viewport `viewport_w`×`viewport_h`.
	/// \param world rectángulo del mundo en píxeles (x/y ≥ 0; w/h tamaño del mundo).
	/// \param viewport_w ancho visible en píxeles (> 0).
	/// \param viewport_h alto visible en píxeles (> 0).
	void reset(Box world, u16 viewport_w, u16 viewport_h) noexcept {
		const u16 x = world.x < 0 ? 0u : static_cast<u16>(world.x);
		const u16 y = world.y < 0 ? 0u : static_cast<u16>(world.y);
		m_cam.reset(scene::WorldRect {x, y, world.w, world.h}, Size2u {viewport_w, viewport_h});
	}
	/// Cámara toroidal: la posición se mantiene en `[0, period)` por envoltura en los ejes con
	/// período distinto de 0; un período 0 deja ese eje acotado al viewport.
	/// \param period_x período X en píxeles (0 = sin envoltura X).
	/// \param period_y período Y en píxeles (0 = sin envoltura Y).
	/// \param viewport_w ancho visible en píxeles.
	/// \param viewport_h alto visible en píxeles.
	void reset_ring(u16 period_x, u16 period_y, u16 viewport_w, u16 viewport_h) noexcept {
		m_cam.reset_ring(period_x, period_y, Size2u {viewport_w, viewport_h});
	}
	/// Desplaza la cámara por un delta en píxeles (recorta o envuelve según el modo).
	/// \param dx delta horizontal en píxeles (puede ser negativo).
	/// \param dy delta vertical en píxeles (puede ser negativo).
	void move_by(s16 dx, s16 dy) noexcept { m_cam.move_by(dx, dy); }
	/// Fija la esquina superior izquierda visible en píxeles de mundo (recorta/envuelve).
	/// \param x coordenada X de mundo en píxeles.
	/// \param y coordenada Y de mundo en píxeles.
	void set_position(u16 x, u16 y) noexcept { m_cam.set_position(x, y); }
	/// Centra la cámara en el punto `(x, y)` de mundo (recorta al mundo).
	/// \param x coordenada X de mundo en píxeles.
	/// \param y coordenada Y de mundo en píxeles.
	void center_on(u16 x, u16 y) noexcept { m_cam.center_on(x, y); }
	/// \return posición X de la vista en píxeles de mundo.
	[[nodiscard]] u16 scroll_x() const noexcept { return m_cam.scroll_x(); }
	/// \return posición Y de la vista en píxeles de mundo.
	[[nodiscard]] u16 scroll_y() const noexcept { return m_cam.scroll_y(); }
	/// Fija solo el scroll horizontal (equivalente a `set_position(x, scroll_y())`).
	/// \param x coordenada X de mundo en píxeles.
	void set_scroll_x(u16 x) noexcept { m_cam.set_scroll_x(x); }
	/// Fija solo el scroll vertical (equivalente a `set_position(scroll_x(), y)`).
	/// \param y coordenada Y de mundo en píxeles.
	void set_scroll_y(u16 y) noexcept { m_cam.set_scroll_y(y); }

private:
	scene::Camera2D m_cam {}; ///< adaptador interno de cámara 2D del engine.
};

/// **Mundo de juego**: agrupa el tilemap y la cámara de una escena de mapa. En v0.1 el motor
/// usa el tilemap y la cámara para materializar el campo; el juego declara el contenido con
/// `set_tilemap` y mueve la vista con `camera().move_by(...)` en su `update`.
class World {
public:
	/// Liga el tilemap del mundo (no lo copia: la memoria vive en el asset del manifiesto).
	/// \param map tilemap de juego obtenido de `app.assets().tileset("...")`.
	/// \return `true` si `map.valid()`.
	[[nodiscard]] bool set_tilemap(const Tilemap& map) noexcept {
		m_tilemap = map;
		return map.valid();
	}
	/// \return tilemap ligado (vacío si no se llamó a `set_tilemap`).
	[[nodiscard]] const Tilemap& tilemap() const noexcept { return m_tilemap; }
	/// \return cámara del mundo (mutable para moverla en `update`).
	[[nodiscard]] Camera& camera() noexcept { return m_camera; }
	/// \return cámara del mundo en solo lectura.
	[[nodiscard]] const Camera& camera() const noexcept { return m_camera; }

private:
	Tilemap m_tilemap {}; ///< tilemap ligado (vista no propietaria).
	Camera m_camera {};   ///< ventana visible al mundo en píxeles.
};

/// **Reglas de colisión de caja de juego** sobre `eng::Box`: coordenadas de pantalla/mundo en
/// píxeles, bordes inclusivos (`x + w - 1`, `y + h - 1`). Funciones puras, sin estado.
struct Collision {
	/// `true` si las dos cajas comparten al menos un píxel (cajas vacías no solapan).
	/// \param a primera caja en píxeles.
	/// \param b segunda caja en píxeles.
	[[nodiscard]] static constexpr bool overlaps(Box a, Box b) noexcept {
		return eng::overlaps(a, b);
	}
	/// Intersección de dos cajas (vacía si no se tocan).
	/// \param a primera caja en píxeles.
	/// \param b segunda caja en píxeles.
	[[nodiscard]] static constexpr Box intersect(Box a, Box b) noexcept {
		return eng::intersect(a, b);
	}
	/// `true` si el punto `(x, y)` cae dentro de la caja (bordes inclusivos).
	/// \param box caja en píxeles.
	/// \param x coordenada X del punto (px de pantalla/mundo).
	/// \param y coordenada Y del punto (px de pantalla/mundo).
	[[nodiscard]] static constexpr bool contains(Box box, s16 x, s16 y) noexcept {
		return box.contains(x, y);
	}

	/// Eje de separación de una colisión (`Collision::Resolution`).
	enum class Axis : u8 {
		None = 0u, ///< No hay colisión.
		X = 1u,    ///< Separar en horizontal (mover `dx`).
		Y = 2u,    ///< Separar en vertical (mover `dy`).
	};
	/// **Vector mínimo de separación** de `moving` respecto a `solid`: eje elegido y desplazamiento
	/// `(dx, dy)` que saca `moving` del solape (en píxeles; `moving.x += dx; moving.y += dy`).
	struct Resolution {
		Axis axis = Axis::None; ///< Eje de separación (`None` si no había solape).
		s32 dx = 0;             ///< Desplazamiento horizontal a aplicar a `moving` (px).
		s32 dy = 0;             ///< Desplazamiento vertical a aplicar a `moving` (px).
		/// `true` si hubo solape y hay separación que aplicar.
		[[nodiscard]] constexpr bool hit() const noexcept { return axis != Axis::None; }
	};

	/// Solape horizontal en píxeles (0 si no se solapan o solo se tocan por el borde).
	/// \param a primera caja en píxeles.
	/// \param b segunda caja en píxeles.
	[[nodiscard]] static constexpr u16 overlap_x(Box a, Box b) noexcept {
		if (!overlaps(a, b)) return 0u;
		const s32 l = a.x > b.x ? static_cast<s32>(a.x) : static_cast<s32>(b.x);
		const s32 ar = static_cast<s32>(a.x) + static_cast<s32>(a.w);
		const s32 br = static_cast<s32>(b.x) + static_cast<s32>(b.w);
		const s32 r = ar < br ? ar : br;
		return r > l ? static_cast<u16>(r - l) : 0u;
	}
	/// Solape vertical en píxeles (0 si no se solapan o solo se tocan por el borde).
	/// \param a primera caja en píxeles.
	/// \param b segunda caja en píxeles.
	[[nodiscard]] static constexpr u16 overlap_y(Box a, Box b) noexcept {
		if (!overlaps(a, b)) return 0u;
		const s32 t = a.y > b.y ? static_cast<s32>(a.y) : static_cast<s32>(b.y);
		const s32 ab = static_cast<s32>(a.y) + static_cast<s32>(a.h);
		const s32 bb = static_cast<s32>(b.y) + static_cast<s32>(b.h);
		const s32 bot = ab < bb ? ab : bb;
		return bot > t ? static_cast<u16>(bot - t) : 0u;
	}
	/// Calcula cómo sacar `moving` de `solid` con el menor desplazamiento. `prefer` fuerza un eje
	/// cuando ambos solapan (`Axis::X`/`Axis::Y`), útil para plataformas (preferir `Y`) o
	/// desplazamientos horizontales; con `Axis::None` elige el solape menor y, en empate, `Y`.
	/// El signo del desplazamiento saca `moving` por el lado más cercano: si su centro está a la
	/// izquierda/arriba del de `solid`, `dx`/`dy` es negativo; si está a la derecha/abajo,
	/// positivo; con centros iguales usa negativo. No modifica las cajas.
	/// \param moving caja que se quiere separar (jugador, bola, actor).
	/// \param solid caja estática o de referencia.
	/// \param prefer eje preferido o `Axis::None` para mínimo desplazamiento de salida.
	/// \return eje, desplazamiento y `hit()`; `hit()==false` si no solapan.
	[[nodiscard]] static constexpr Resolution resolve(Box moving, Box solid,
							  Axis prefer = Axis::None) noexcept {
		if (!overlaps(moving, solid)) return {};
		const s32 mx = static_cast<s32>(moving.x);
		const s32 my = static_cast<s32>(moving.y);
		const s32 mw = static_cast<s32>(moving.w);
		const s32 mh = static_cast<s32>(moving.h);
		const s32 sx = static_cast<s32>(solid.x);
		const s32 sy = static_cast<s32>(solid.y);
		const s32 sw = static_cast<s32>(solid.w);
		const s32 sh = static_cast<s32>(solid.h);
		const s32 mcx = 2 * mx + mw;
		const s32 scx = 2 * sx + sw;
		const s32 mcy = 2 * my + mh;
		const s32 scy = 2 * sy + sh;
		// Distancia al borde exterior más cercano según el centro (sirve también si una caja
		// está completamente contenida en la otra, donde el solape de intersección engaña).
		const s32 dx = mcx <= scx ? (sx - (mx + mw)) : ((sx + sw) - mx);
		const s32 dy = mcy <= scy ? (sy - (my + mh)) : ((sy + sh) - my);
		const s32 ax = dx < 0 ? -dx : dx;
		const s32 ay = dy < 0 ? -dy : dy;
		Axis axis = Axis::Y;
		if (prefer == Axis::X) {
			axis = Axis::X;
		} else if (prefer == Axis::Y) {
			axis = Axis::Y;
		} else {
			axis = ay <= ax ? Axis::Y : Axis::X;
		}
		if (axis == Axis::X) return {Axis::X, dx, 0};
		return {Axis::Y, 0, dy};
	}
};

/// **Teclas comunes de Amiga** (scancodes crudos del AHRM, tabla de códigos 0x40–0x5F). Son
/// posicionales (no ASCII): la leyenda impresa cambia por país. `Input::key(Key)` acepta estos
/// valores sin que el juego escriba números mágicos; para teclas no listadas se usa el
/// scancode Amiga directo de `keys.pending`. Tabla: AHRM 3.ª ed. «RAW Keycodes 40-5F hex».
enum class Key : u8 {
	// Fila numérica y letras (posición física QWERTY US; la leyenda cambia por país; tabla
	// posicional AHRM / `eng::ui::keymap.hpp`).
	Digit1 = 0x01u, Digit2 = 0x02u, Digit3 = 0x03u, Digit4 = 0x04u, Digit5 = 0x05u,
	Digit6 = 0x06u, Digit7 = 0x07u, Digit8 = 0x08u, Digit9 = 0x09u, Digit0 = 0x0au,
	Q = 0x10u, W = 0x11u, E = 0x12u, R = 0x13u, T = 0x14u, Y = 0x15u, U = 0x16u,
	I = 0x17u, O = 0x18u, P = 0x19u,
	A = 0x20u, S = 0x21u, D = 0x22u, F = 0x23u, G = 0x24u, H = 0x25u, J = 0x26u,
	K = 0x27u, L = 0x28u,
	Z = 0x31u, X = 0x32u, C = 0x33u, V = 0x34u, B = 0x35u, N = 0x36u, M = 0x37u,
	Space = 0x40u,        ///< Barra espaciadora.
	Backspace = 0x41u,    ///< Borrar hacia atrás.
	Tab = 0x42u,          ///< Tabulador.
	NumpadEnter = 0x43u,  ///< Enter del teclado numérico.
	Return = 0x44u,       ///< Return/Enter principal.
	Escape = 0x45u,       ///< Escape.
	Delete = 0x46u,       ///< Suprimir.
	NumpadMinus = 0x4au,  ///< Menos del teclado numérico.
	Up = 0x4cu,           ///< Cursor arriba.
	Down = 0x4du,         ///< Cursor abajo.
	Right = 0x4eu,        ///< Cursor derecha.
	Left = 0x4fu,         ///< Cursor izquierda.
	F1 = 0x50u,           ///< Tecla de función F1.
	F2 = 0x51u,
	F3 = 0x52u,
	F4 = 0x53u,
	F5 = 0x54u,
	F6 = 0x55u,
	F7 = 0x56u,
	F8 = 0x57u,
	F9 = 0x58u,
	F10 = 0x59u,          ///< Tecla de función F10.
	Help = 0x5fu,         ///< Ayuda.
};

/// **Flancos de un pad en el frame** (`true` = botón/dirección pulsado ahora y no en el frame
/// anterior). Lo devuelve `Input::pad0_pressed()`/`pad0_released()` (y `pad1_*`); el juego no
/// mantiene su propia copia del estado anterior. Un botón mantenido solo genera flanco una vez.
struct PadEdges {
	bool up = false;      ///< Flanco de arriba.
	bool down = false;    ///< Flanco de abajo.
	bool left = false;    ///< Flanco de izquierda.
	bool right = false;   ///< Flanco de derecha.
	bool fire = false;    ///< Flanco de fuego (botón rojo).
	bool fire2 = false;   ///< Flanco de fuego 2 (azul).
	bool play = false;    ///< Flanco de Play/Pausa.
	bool yellow = false;  ///< Flanco de botón amarillo.
	bool green = false;   ///< Flanco de botón verde.
	bool reverse = false; ///< Flanco de hombro izquierdo.
	bool forward = false; ///< Flanco de hombro derecho.

	/// `true` si algún campo del pad tuvo flanco en este frame.
	[[nodiscard]] constexpr bool any() const noexcept {
		return up || down || left || right || fire || fire2 || play || yellow || green ||
		       reverse || forward;
	}
};

/// **Entrada del frame** del juego (`eng::Input`): estado lógico por frame que el backend
/// rellena antes de `update`; el juego solo lo lee. Incluye dos pads (joystick o CD32), ratón
/// con delta por frame y botones, y teclado por scancode. No expone registros de hardware ni
/// requiere que el juego sondee.
///
/// Campos heredados del agregador del engine: `pad0`/`pad1` (`PadState`: `up/down/left/right`,
/// `fire`, `fire2`, `play`, `yellow`, `green`, `reverse`, `forward`), `mouse` (`dx`/`dy` en
/// píxeles lógicos desde el frame anterior, `left_button`/`right_button`), `keys.pending`
/// (último scancode Amiga 0..0x7f pulsado, 0 = ninguno).
///
/// **Flancos:** `App` llama a `begin_frame()` antes de sondear la entrada de cada frame; después
/// `pad0_pressed()`/`pad0_released()` (y `pad1_*`), `mouse_left_pressed()`/`released()`,
/// `mouse_right_pressed()`/`released()`, `key_pressed(scancode)` y `any_pressed()` indican qué
/// cambió respecto al frame anterior. Son constexpr y sin asignación: no añaden estado dinámico.
struct Input : input::InputAggregator {
	/// Snapshot del estado actual como «frame anterior». Lo llama el motor una vez por frame
	/// antes del sondeo de entrada; los hosts/tests que rellenen `Input` a mano pueden llamarlo
	/// entre frames para activar los flancos.
	constexpr void begin_frame() noexcept {
		prev_pad0_ = pad0;
		prev_pad1_ = pad1;
		prev_mouse_ = mouse;
		prev_key_ = keys.pending;
	}

	/// `true` si el scancode `scancode` (0x00..0x7F, tabla Amiga) es la tecla pendiente del frame.
	/// \param scancode código de tecla física Amiga (p. ej. 0x45 = Escape).
	[[nodiscard]] constexpr bool key(u8 scancode) const noexcept {
		return keys.pending == scancode;
	}
	/// Variante tipada de `key` para las teclas comunes (`eng::Key::Return`, `Escape`, cursores…).
	/// \param k tecla común de `eng::Key`.
	[[nodiscard]] constexpr bool key(Key k) const noexcept {
		return keys.pending == static_cast<u8>(k);
	}
	/// `true` si la tecla `scancode` está mantenida este frame (si el backend publica `keys.held`;
	/// el teclado sintético Amiga lo hace). Complementa `key()`/`key_pressed()` para repetición.
	/// \param scancode scancode Amiga 0..0x7F.
	[[nodiscard]] constexpr bool key_held(u8 scancode) const noexcept {
		return scancode != 0u && keys.held == scancode;
	}
	/// `true` si la tecla común `k` está mantenida este frame.
	/// \param k tecla de `eng::Key`.
	[[nodiscard]] constexpr bool key_held(Key k) const noexcept {
		return key_held(static_cast<u8>(k));
	}
	/// `true` si el scancode se acaba de pulsar en este frame (flanco de make; no se repite al
	/// mantener la tecla). \param scancode scancode Amiga 0..0x7F.
	[[nodiscard]] constexpr bool key_pressed(u8 scancode) const noexcept {
		return scancode != 0u && keys.pending == scancode && prev_key_ != scancode;
	}
	/// `true` si la tecla común se acaba de pulsar en este frame. \param k tecla de `eng::Key`.
	[[nodiscard]] constexpr bool key_pressed(Key k) const noexcept {
		return key_pressed(static_cast<u8>(k));
	}
	/// Estado compacto de los botones del ratón: bit 0 = izquierdo, bit 1 = derecho.
	[[nodiscard]] constexpr u8 buttons() const noexcept {
		return static_cast<u8>((mouse.left_button ? 1u : 0u) |
				       (mouse.right_button ? 2u : 0u));
	}
	/// Flancos de pulsación del pad 0 (joystick/CD32 del puerto 1).
	[[nodiscard]] constexpr PadEdges pad0_pressed() const noexcept { return pressed_edges(pad0, prev_pad0_); }
	/// Flancos de liberación del pad 0.
	[[nodiscard]] constexpr PadEdges pad0_released() const noexcept { return released_edges(pad0, prev_pad0_); }
	/// Flancos de pulsación del pad 1 (puerto 2).
	[[nodiscard]] constexpr PadEdges pad1_pressed() const noexcept { return pressed_edges(pad1, prev_pad1_); }
	/// Flancos de liberación del pad 1.
	[[nodiscard]] constexpr PadEdges pad1_released() const noexcept { return released_edges(pad1, prev_pad1_); }
	/// `true` si el botón izquierdo del ratón se acaba de pulsar.
	[[nodiscard]] constexpr bool mouse_left_pressed() const noexcept {
		return mouse.left_button && !prev_mouse_.left_button;
	}
	/// `true` si el botón izquierdo del ratón se acaba de soltar.
	[[nodiscard]] constexpr bool mouse_left_released() const noexcept {
		return !mouse.left_button && prev_mouse_.left_button;
	}
	/// `true` si el botón derecho del ratón se acaba de pulsar.
	[[nodiscard]] constexpr bool mouse_right_pressed() const noexcept {
		return mouse.right_button && !prev_mouse_.right_button;
	}
	/// `true` si el botón derecho del ratón se acaba de soltar.
	[[nodiscard]] constexpr bool mouse_right_released() const noexcept {
		return !mouse.right_button && prev_mouse_.right_button;
	}
	/// `true` si hubo alguna pulsación nueva en este frame (pads, ratón o teclado). Es la vía
	/// típica para «pulsa fuego/tecla para continuar» en títulos y pausas.
	[[nodiscard]] constexpr bool any_pressed() const noexcept {
		return pad0_pressed().any() || pad1_pressed().any() || mouse_left_pressed() ||
		       mouse_right_pressed() || (keys.pending != 0u && prev_key_ != keys.pending);
	}

private:
	[[nodiscard]] static constexpr PadEdges pressed_edges(const input::PadState& cur,
							      const input::PadState& prev) noexcept {
		return PadEdges {cur.up && !prev.up, cur.down && !prev.down,
				 cur.left && !prev.left, cur.right && !prev.right,
				 cur.fire && !prev.fire, cur.fire2 && !prev.fire2,
				 cur.play && !prev.play, cur.yellow && !prev.yellow,
				 cur.green && !prev.green, cur.reverse && !prev.reverse,
				 cur.forward && !prev.forward};
	}
	[[nodiscard]] static constexpr PadEdges released_edges(const input::PadState& cur,
							       const input::PadState& prev) noexcept {
		return PadEdges {!cur.up && prev.up, !cur.down && prev.down,
				 !cur.left && prev.left, !cur.right && prev.right,
				 !cur.fire && prev.fire, !cur.fire2 && prev.fire2,
				 !cur.play && prev.play, !cur.yellow && prev.yellow,
				 !cur.green && prev.green, !cur.reverse && prev.reverse,
				 !cur.forward && prev.forward};
	}

	input::PadState prev_pad0_ {};     ///< Pad 0 en el frame anterior (para flancos).
	input::PadState prev_pad1_ {};     ///< Pad 1 en el frame anterior.
	input::MouseState prev_mouse_ {};  ///< Botones del ratón en el frame anterior.
	u8 prev_key_ = 0u;                 ///< Scancode pendiente del frame anterior.
};

/// **Repetición de tecla para menús** (`eng::KeyRepeat`): máquina de estados pequeña y opcional
/// para navegar listas/campos manteniendo una tecla. Se actualiza una vez por frame con
/// `update(app.input())`; devuelve `true` en la pulsación inicial y, si la tecla sigue mantenida
/// (`Input::keys.held`), tras `delay_frames` cada `period_frames`. Cambiar de tecla reinicia la
/// espera; sin tecla se resetea. Si el backend no publica `keys.held`, solo hay pulsación
/// inicial (no repite). No asigna memoria ni conoce el layout nacional.
struct KeyRepeat {
	u16 delay_frames = 16u;  ///< Frames que se mantiene la tecla antes de la primera repetición.
	u16 period_frames = 4u;  ///< Frames entre repeticiones una vez iniciada (0 se trata como 1).

	/// Reinicia el estado (sin tecla activa).
	constexpr void reset() noexcept {
		key_ = 0u;
		wait_ = 0u;
	}

	/// Avanza un frame y dice si hay evento (pulsación inicial o repetición).
	/// \param in entrada del frame (`app.input()`).
	/// \return `true` en el frame de pulsación inicial y en cada tick de repetición.
	[[nodiscard]] constexpr bool update(const Input& in) noexcept {
		const u8 k = in.keys.held != 0u ? in.keys.held : in.keys.pending;
		if (k == 0u) {
			reset();
			return false;
		}
		if (k != key_) {
			key_ = k;
			wait_ = delay_frames;
			return true;
		}
		if (wait_ > 0u) {
			--wait_;
			if (wait_ != 0u) return false;
		}
		wait_ = period_frames != 0u ? period_frames : 1u;
		return true;
	}

private:
	u8 key_ = 0u;  ///< Tecla mantenida cuyo temporizador avanza.
	u16 wait_ = 0u; ///< Frames restantes para el próximo evento.
};

/// **Política de un SFX de juego** (`eng::SfxOptions`): vocabulario D para `define_sfx` sin
/// nombrar tipos internos de audio. `priority` mayor gana una voz ocupada; `max_instances`
/// limita instancias simultáneas del mismo sonido (0 = sin límite); `cooldown_frames` son los
/// frames mínimos entre disparos (0 = sin cooldown); `duck_music` baja la música mientras el
/// SFX suena.
struct SfxOptions {
	u8 priority = 1u;          ///< Prioridad frente a otras voces (0..255; mayor gana).
	u8 max_instances = 2u;     ///< Instancias simultáneas máximas (0 = ilimitadas).
	u16 cooldown_frames = 0u;  ///< Frames mínimos entre disparos del mismo sonido.
	bool duck_music = false;   ///< `true` = bajar la música mientras suena este SFX.
};

/// **Estado de una operación de guardado** (`eng::SaveStore`).
enum class SaveStatus : u8 {
	Ok = 0u,        ///< Lectura/escritura completada.
	Missing = 1u,   ///< El slot no existe.
	IoError = 2u,   ///< Fallo de E/S o backend sin almacenamiento.
	Corrupt = 3u,   ///< Cabecera/versión/CRC inválidos (contenido dañado o formato ajeno).
	TooLarge = 4u,  ///< El payload no cabe en `kMaxBytes` o en el buffer de lectura.
	Invalid = 5u,   ///< Nombre o argumentos inválidos.
};

/// Resultado de `SaveStore::read/write`: estado y bytes de payload (sin cabecera).
struct SaveResult {
	SaveStatus status = SaveStatus::IoError; ///< Estado de la operación.
	u32 bytes = 0u;                          ///< Bytes de payload leídos/escritos (0 si no Ok).
	/// `true` si la operación terminó correctamente.
	[[nodiscard]] constexpr bool ok() const noexcept { return status == SaveStatus::Ok; }
};

/// **Almacén de guardado del juego** (`app.save()`): slots pequeños con nombre lógico para
/// récords, ajustes y progreso. El juego no nombra ficheros, DOS ni bancos: escribe/lee un
/// payload de hasta `kMaxBytes` y el backend decide dónde persiste (host: memoria simulada;
/// Amiga: fichero `dh1:save_<nombre>.sav` diferido al fin de la sesión para no llamar a
/// AmigaDOS con el sistema tomado). Cada slot se guarda con cabecera `ESV1` + longitud +
/// checksum; una lectura con cabecera o checksum incorrectos devuelve `SaveStatus::Corrupt`
/// sin entregar datos y un `write` sustituye el slot completo (nunca deja medio slot nuevo).
/// El nombre admite `[A-Za-z0-9_-]`, 1..`kMaxName` caracteres.
class SaveStore {
public:
	static constexpr usize kMaxName = 20u; ///< Longitud máxima del nombre lógico del slot.
	static constexpr u32 kMaxBytes = 512u; ///< Payload máximo por slot (bytes).
	static constexpr u32 kHeaderBytes = 10u; ///< Cabecera `ESV1` + longitud u16 + CRC32 u32.

	/// Almacén vacío (sin backend): todas las operaciones devuelven `IoError`.
	SaveStore() = default;

	/// `true` si el backend expone almacenamiento de guardado.
	[[nodiscard]] bool valid() const noexcept { return fn_read != nullptr && fn_write != nullptr; }

	/// Lee el slot `name` en `dst`. Si el payload no cabe en `dst`, devuelve `TooLarge` sin
	/// copiar. Si la cabecera o el checksum no cuadran, `Corrupt`. No modifica `dst` en error.
	/// \param name nombre lógico del slot (`[A-Za-z0-9_-]`, 1..kMaxName).
	/// \param dst buffer de destino (debe tener al menos el tamaño del payload).
	/// \return estado + bytes de payload.
	[[nodiscard]] SaveResult read(util::StringView name, Span<u8> dst) const noexcept {
		if (!valid()) return {SaveStatus::IoError, 0u};
		if (!valid_name(name)) return {SaveStatus::Invalid, 0u};
		const s32 got = fn_read(ctx, name, Span<u8> {m_frame, sizeof(m_frame)});
		if (got < 0) return {map_error(got), 0u};
		const u32 n = static_cast<u32>(got);
		if (n < kHeaderBytes) return {SaveStatus::Corrupt, 0u};
		if (m_frame[0] != 'E' || m_frame[1] != 'S' || m_frame[2] != 'V' || m_frame[3] != '1') {
			return {SaveStatus::Corrupt, 0u};
		}
		const u32 len = static_cast<u32>(m_frame[4]) | (static_cast<u32>(m_frame[5]) << 8u);
		if (len > kMaxBytes || kHeaderBytes + len != n) return {SaveStatus::Corrupt, 0u};
		const u32 crc = static_cast<u32>(m_frame[6]) | (static_cast<u32>(m_frame[7]) << 8u) |
				(static_cast<u32>(m_frame[8]) << 16u) | (static_cast<u32>(m_frame[9]) << 24u);
		u32 actual = 2166136261u;
		for (u32 i = 0u; i < len; ++i) {
			actual = (actual ^ m_frame[kHeaderBytes + i]) * 16777619u;
		}
		if (actual != crc) return {SaveStatus::Corrupt, 0u};
		if (len > dst.size()) return {SaveStatus::TooLarge, 0u};
		for (u32 i = 0u; i < len; ++i) dst[i] = m_frame[kHeaderBytes + i];
		return {SaveStatus::Ok, len};
	}

	/// Escribe `src` en el slot `name` con cabecera y checksum. El payload máximo es
	/// `kMaxBytes`. El backend debe sustituir el slot completo (en Amiga se difiere al cierre
	/// de sesión: escribe un temporal completo y luego sustituye el original por rename).
	/// \param name nombre lógico del slot (`[A-Za-z0-9_-]`, 1..kMaxName).
	/// \param src payload a persistir.
	/// \return estado + bytes de payload escritos.
	SaveResult write(util::StringView name, Span<const u8> src) noexcept {
		if (!valid()) return {SaveStatus::IoError, 0u};
		if (!valid_name(name)) return {SaveStatus::Invalid, 0u};
		if (src.size() > kMaxBytes) return {SaveStatus::TooLarge, 0u};
		const u32 len = static_cast<u32>(src.size());
		m_frame[0] = 'E'; m_frame[1] = 'S'; m_frame[2] = 'V'; m_frame[3] = '1';
		m_frame[4] = static_cast<u8>(len & 0xffu);
		m_frame[5] = static_cast<u8>((len >> 8u) & 0xffu);
		u32 crc = 2166136261u;
		for (u32 i = 0u; i < len; ++i) {
			m_frame[kHeaderBytes + i] = src[i];
			crc = (crc ^ src[i]) * 16777619u;
		}
		m_frame[6] = static_cast<u8>(crc & 0xffu);
		m_frame[7] = static_cast<u8>((crc >> 8u) & 0xffu);
		m_frame[8] = static_cast<u8>((crc >> 16u) & 0xffu);
		m_frame[9] = static_cast<u8>((crc >> 24u) & 0xffu);
		const s32 put = fn_write(ctx, name, Span<const u8> {m_frame, kHeaderBytes + len});
		if (put < 0) return {map_error(put), 0u};
		return {SaveStatus::Ok, len};
	}

	/// Borra el slot `name`. Devuelve `true` si el backend aceptó el borrado (un slot ya
	/// inexistente puede devolver `true` o `false` según backend; en host es idempotente).
	/// \param name nombre lógico del slot (`[A-Za-z0-9_-]`, 1..kMaxName).
	bool erase(util::StringView name) noexcept {
		if (!valid() || fn_erase == nullptr || !valid_name(name)) return false;
		return fn_erase(ctx, name);
	}

private:
	/// Un nombre de slot es no vacío, <= kMaxName y solo `[A-Za-z0-9_-]`.
	[[nodiscard]] static constexpr bool valid_name(util::StringView name) noexcept {
		if (name.empty() || name.size() > kMaxName) return false;
		for (usize i = 0u; i < name.size(); ++i) {
			const char c = name[i];
			const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
					(c >= '0' && c <= '9') || c == '_' || c == '-';
			if (!ok) return false;
		}
		return true;
	}
	[[nodiscard]] static constexpr SaveStatus map_error(s32 code) noexcept {
		if (code == -1) return SaveStatus::Missing;
		if (code == -3) return SaveStatus::TooLarge;
		return SaveStatus::IoError;
	}

	template <class Backend>
	friend SaveStore make_save_store(Backend& backend) noexcept;

	void* ctx = nullptr; ///< backend no propietario (contexto opaco).
	s32 (*fn_read)(void*, util::StringView, Span<u8>) = nullptr; ///< lectura cruda de slot.
	s32 (*fn_write)(void*, util::StringView, Span<const u8>) = nullptr; ///< escritura cruda.
	bool (*fn_erase)(void*, util::StringView) = nullptr; ///< borrado crudo (opcional).
	mutable u8 m_frame[kHeaderBytes + kMaxBytes] {}; ///< marco de trabajo (cabecera + payload).
};

/// Construye el adaptador `SaveStore` del contrato D sobre un backend que exponga
/// `save_read`/`save_write` (y opcionalmente `save_erase`). Si no los expone, el almacén
/// devuelve `IoError` sin fallar. Lo usa `App::save()`.
/// \tparam Backend tipo del backend del `App`.
/// \param backend backend del `App` (debe sobrevivir al adaptador; el `App` lo posee).
/// \return almacén de guardado ligado al backend.
template <class Backend>
[[nodiscard]] inline SaveStore make_save_store(Backend& backend) noexcept {
	SaveStore out {};
	out.ctx = static_cast<void*>(&backend);
	if constexpr (requires(Backend& b, util::StringView n, Span<u8> d) { b.save_read(n, d); }) {
		out.fn_read = [](void* c, util::StringView n, Span<u8> d) -> s32 {
			return static_cast<Backend*>(c)->save_read(n, d);
		};
	}
	if constexpr (requires(Backend& b, util::StringView n, Span<const u8> s) { b.save_write(n, s); }) {
		out.fn_write = [](void* c, util::StringView n, Span<const u8> s) -> s32 {
			return static_cast<Backend*>(c)->save_write(n, s);
		};
	}
	if constexpr (requires(Backend& b, util::StringView n) { b.save_erase(n); }) {
		out.fn_erase = [](void* c, util::StringView n) -> bool {
			return static_cast<Backend*>(c)->save_erase(n);
		};
	}
	return out;
}

/// **Música de juego** por nombre: handle de validez del asset del manifiesto. El juego no
/// reproduce el contenido directamente: llama `app.play_music("nombre")` (el engine elige
/// formato y perfil de audio).
struct Music {
	bool present = false; ///< `true` si el nombre existe en el manifiesto de assets.
	/// \return `true` si el asset de música existe.
	[[nodiscard]] constexpr bool valid() const noexcept { return present; }
};

/// **Muestra de sonido (SFX)** por nombre: handle de validez del asset del manifiesto. El juego
/// la registra/dispara por nombre con `app.define_sfx("nombre")` y `app.play_sfx("nombre")`.
struct Sample {
	bool present = false; ///< `true` si el nombre existe en el manifiesto de assets.
	u32 byte_count = 0u;  ///< tamaño de la muestra en bytes (0 si se desconoce o no existe).
	/// \return `true` si el asset de muestra existe.
	[[nodiscard]] constexpr bool valid() const noexcept { return present; }
	/// \return tamaño de la muestra en bytes (0 si no existe o se desconoce).
	[[nodiscard]] constexpr u32 size() const noexcept { return byte_count; }
};

/// **Bitmap de juego** por nombre: vista tipada del bitmap indexado registrado en el manifiesto
/// (geometría + planos). Se consulta su validez/geometría; el juego normal dibuja con sprites y
/// tiles, este handle sirve para composiciones declarativas del engine.
class Bitmap {
public:
	/// Bitmap vacío (`valid() == false`).
	constexpr Bitmap() = default;
	/// Construye el handle desde la vista de bitmap del engine (uso del adaptador de assets).
	/// \param view vista no propietaria del bitmap indexado.
	explicit constexpr Bitmap(graphics::ChipBitmapView<PlaneTag> view) noexcept : m_view(view) {}
	/// `true` si la vista tiene memoria y geometría válidas.
	[[nodiscard]] constexpr bool valid() const noexcept { return m_view.valid(); }
	/// \return ancho del bitmap en píxeles.
	[[nodiscard]] constexpr u16 width() const noexcept { return m_view.width; }
	/// \return alto del bitmap en píxeles.
	[[nodiscard]] constexpr u16 height() const noexcept { return m_view.height; }
	/// \return número de planos del bitmap (profundidad de color).
	[[nodiscard]] constexpr u8 planes() const noexcept { return m_view.plane_count; }
	/// Vista del engine para los adaptadores que dibujan bitmaps; el juego no la necesita.
	[[nodiscard]] constexpr graphics::ChipBitmapView<PlaneTag> view() const noexcept {
		return m_view;
	}
	/// Conversión implícita a la vista del engine (compatibilidad con adaptadores existentes).
	constexpr operator graphics::ChipBitmapView<PlaneTag>() const noexcept { return m_view; }

private:
	graphics::ChipBitmapView<PlaneTag> m_view {}; ///< vista no propietaria de la memoria del bitmap.
};

/// **Capa de fondo portable**: un bitmap de mundo (`bitmap`) con `scroll_x` y parallax opcional
/// (`parallax_shift`: 0 = 1:1, 1 = mitad de velocidad...). El juego solo declara la capa y
/// avanza `scroll_x`; el core decide cómo desplazarla (en Amiga, plano con scroll HW o copia
/// por Blitter/CPU; en otros backends su técnica) y degrada a copia CPU si no hay scroll HW.
/// `view_w`/`view_h` son el tamaño de la ventana visible y `bitmap.width()` debe incluir al
/// menos una palabra de guarda (`view_w + 16`) para el desplazamiento fino.
struct BackgroundLayer {
	Bitmap bitmap {};      ///< Bitmap de mundo que aporta el asset de fondo.
	s32 scroll_x = 0;      ///< Desplazamiento horizontal en píxeles de mundo (>= 0).
	s16 y = 0;             ///< Línea de pantalla donde se ancla la capa.
	u8 depth = 0u;         ///< Orden entre capas (mayor = delante).
	u8 parallax_shift = 0u;///< Divisor de parallax por desplazamiento (0 = 1:1).
	u16 view_w = 0u;       ///< Ancho visible en píxeles (múltiplo de 16 para copia alineada).
	u16 view_h = 0u;       ///< Alto visible en píxeles.

	/// `true` si el bitmap y la ventana son válidos para desplazar.
	[[nodiscard]] constexpr bool valid() const noexcept {
		return bitmap.valid() && view_w >= 16u && (view_w & 15u) == 0u && view_h > 0u &&
		       view_h <= bitmap.height() && bitmap.width() >= static_cast<u32>(view_w) + 16u;
	}
	/// Desplazamiento efectivo tras aplicar el divisor de parallax.
	[[nodiscard]] constexpr s32 effective_scroll_x() const noexcept {
		if (parallax_shift == 0u) {
			return scroll_x;
		}
		return scroll_x >= 0 ? (scroll_x >> parallax_shift)
				     : -((-scroll_x) >> parallax_shift);
	}
	/// Palabra de origen (múltiplo de 16 px) para copiar la ventana visible.
	[[nodiscard]] constexpr u16 source_x() const noexcept {
		const s32 s = effective_scroll_x();
		return static_cast<u16>((s > 0 ? s : 0) & ~15);
	}
	/// Desplazamiento fino (0..15) dentro de la palabra de origen.
	[[nodiscard]] constexpr u8 source_shift() const noexcept {
		const s32 s = effective_scroll_x();
		return static_cast<u8>((s > 0 ? s : 0) & 15);
	}
	/// Soporte del frontend para esta intención (exacto con scroll HW; aproximado con CPU).
	[[nodiscard]] constexpr EffectSupport support(EffectCaps caps) const noexcept {
		return resolve_effect_support(caps, EffectKind::BackgroundScroll);
	}
};

/// **Estrategia de resolución** elegida por el core para una `BackgroundLayer` (vocabulario
/// portable; cada backend la materializa con sus motores: en Amiga `SplitPlayfield` → DPF/
/// Xlimited, `HardwareFineScroll` → fine scroll/BitmapStage, `CpuBlit` → copia CPU/Blitter).
enum class BackgroundStrategy : u8 {
	None = 0u,          ///< No hay forma de dibujar la capa (se omite).
	CpuBlit = 1u,       ///< Fallback aproximado: copia/ventana por CPU (o Blitter) cada frame.
	HardwareFineScroll = 2u, ///< Scroll fino HW sobre un único playfield (BPLCON1/equivalente).
	SplitPlayfield = 3u,     ///< Capa de fondo en playfield/plano propio con scroll HW (DPF).
};

/// **Plan de resolución** de una capa de fondo: estrategia elegida y si es una aproximación.
struct BackgroundPlan {
	BackgroundStrategy strategy = BackgroundStrategy::None;
	bool approximated = false; ///< `true` si se degrada respecto a la intención ideal.
};

/// **Resolvedor portable de `BackgroundLayer`**: elige estrategia según capacidades del frontend
/// y planos libres. Orden: capa en playfield propio (split/DPF) si hay scroll HW y ≥1 plano
/// libre; si no, scroll fino HW si la capa es 1:1; si no, copia CPU si hay framebuffer; si no,
/// omisión segura. No conoce Copper/Blitter/VDP: eso lo materializa cada backend.
[[nodiscard]] constexpr BackgroundPlan resolve_background_layer(const BackgroundLayer& layer,
								EffectCaps caps,
								u8 free_planes) noexcept {
	if (!layer.valid()) {
		return BackgroundPlan {BackgroundStrategy::None, false};
	}
	if (caps.hardware_scroll) {
		if (free_planes >= 1u) {
			return BackgroundPlan {BackgroundStrategy::SplitPlayfield, false};
		}
		if (layer.parallax_shift == 0u) {
			return BackgroundPlan {BackgroundStrategy::HardwareFineScroll, false};
		}
	}
	if (caps.framebuffer) {
		return BackgroundPlan {BackgroundStrategy::CpuBlit, true};
	}
	return BackgroundPlan {BackgroundStrategy::None, true};
}

/// **Superficie de escenario de scroll** (`StageSurface`): ventana visible y cámara actual de
/// un escenario de scroll/DPF (`BitmapStage`, `TilemapWorld`, `DpfWorld`, `XlimitedScene`),
/// expuesta al juego D de escenario. Es un tipo de valor y **no** reutiliza `Screen` (planar):
/// un juego elige `run_game` (escena planar con `Screen`) o `run_stage_game` (escenario con
/// `StageSurface` + `BackgroundLayer`) y nunca mezcla ambos sustratos en la misma escena.
/// La intención de capa se declara con `BackgroundLayer`; el host de escenario (`F1
/// ScrollStageHost`) materializa la ventana y la estrategia resuelta.
struct StageSurface {
	u16 width = 0u;   ///< ancho visible en píxeles (múltiplo de 16; 0 = sin ventana).
	u16 height = 0u;  ///< alto visible en píxeles del campo de juego (sin franja HUD).
	s32 camera_x = 0; ///< borde izquierdo de la ventana en píxeles de mundo (>= 0).
	s32 camera_y = 0; ///< borde superior de la ventana en píxeles de mundo (>= 0).
	u8 planes = 0u;   ///< planos de bitplane del campo visible (0 = superficie inválida).

	/// `true` si la ventana es representable por un motor de escenario: ancho múltiplo de 16,
	/// alto positivo y al menos un plano.
	[[nodiscard]] constexpr bool valid() const noexcept {
		return width >= 16u && (width & 15u) == 0u && height > 0u && planes > 0u;
	}
};

/// **Paleta de juego** de 32 colores RGB444 (tipo de valor del engine): `set`/`get`/`fill`/
/// `fade`/`mix` y vista de palabras. `app.assets().palette("nombre")` devuelve la paleta del
/// manifiesto; una paleta ausente es negra.
using Palette = eng::Palette;

/// Helpers internos del adaptador D→S de assets; no forman parte del contrato D.
namespace detail {
/// Construye una `Palette` de juego desde las palabras devueltas por el backend (Span o vista).
/// \tparam V tipo de vista de palabras de paleta devuelta por el backend.
/// \param words palabras de paleta en formato del display (0x0RGB).
template <class V>
[[nodiscard]] inline Palette palette_from_words(V words) noexcept {
	if constexpr (requires(V v) { v.raw(); }) {
		return Palette {words.raw()};
	} else {
		return Palette {PaletteWords::from(words)};
	}
}

/// Thunk de `GameAssets::bind` sobre el registro legacy de assets del backend.
/// \tparam Backend tipo del backend del `App`.
/// \tparam Mem tipo del gestor de memoria del backend.
/// \param c backend (contexto opaco).
/// \param m gestor de memoria (contexto opaco).
/// \post el registro del backend queda ligado al gestor `m`.
template <class Backend, class Mem>
void bind_assets_memory(void* c, void* m) noexcept {
	static_cast<Backend*>(c)->assets().bind(*static_cast<Mem*>(m));
}

/// Thunk de `GameAssets::bind` sobre el registro de assets de dominio del backend.
/// \tparam Backend tipo del backend del `App`.
/// \tparam Mem tipo del gestor de memoria del backend.
/// \param c backend (contexto opaco).
/// \param m gestor de memoria (contexto opaco).
/// \post el registro del backend queda ligado al gestor `m`.
template <class Backend, class Mem>
void bind_game_assets_memory(void* c, void* m) noexcept {
	static_cast<Backend*>(c)->game_assets().bind(*static_cast<Mem*>(m));
}
} // namespace detail

/// **Assets de juego** (`app.assets()`): acceso **tipado por nombre** a los recursos declarados
/// en el manifiesto generado (`tileset`, `sprite`, `music`, `sample`, `palette`, `bitmap`).
/// El juego no ve datos incrustados, reservas, bloques ni leases; el bootstrap/engine registra el
/// manifiesto y este adaptador resuelve el nombre contra el registro del backend. Una consulta
/// a un nombre inexistente devuelve un valor vacío (`valid() == false` o paleta negra) sin
/// fallar ni lanzar. El objeto es un observador ligero; se obtiene una vez en `init` o se usa
/// directamente en `update`/`render`.
class GameAssets {
public:
	/// Objeto vacío: todas las consultas devuelven valores vacíos (útil en host/contrato).
	GameAssets() = default;

	/// Tilemap/tileset por nombre (`kind: "tilemap"` en el manifiesto).
	/// \param name nombre lógico del asset (literal o tabla estática).
	/// \return vista del tilemap; `valid() == false` si no existe.
	[[nodiscard]] Tilemap tileset(util::StringView name) const noexcept {
		return fn_tileset != nullptr ? fn_tileset(ctx, name) : Tilemap {};
	}
	/// Sprite por nombre (`kind: "sprite"`), ya cocinado con su geometría y frames.
	/// \param name nombre lógico del asset.
	/// \return sprite; `valid() == false` si no existe.
	[[nodiscard]] Sprite sprite(util::StringView name) const noexcept {
		return fn_sprite != nullptr ? fn_sprite(ctx, name) : Sprite {};
	}
	/// Música por nombre (`kind: "music"`): handle de validez; para sonar se usa `app.play_music`.
	/// \param name nombre lógico del asset.
	/// \return handle con `valid()` según exista en el manifiesto.
	[[nodiscard]] Music music(util::StringView name) const noexcept {
		const bool present = fn_has != nullptr && fn_has(ctx, name);
		return Music {present};
	}
	/// Muestra de SFX por nombre (`kind: "sample"`): handle de validez; para sonar se usa
	/// `app.define_sfx` + `app.play_sfx`.
	/// \param name nombre lógico del asset.
	/// \return handle con `valid()` según exista en el manifiesto.
	[[nodiscard]] Sample sample(util::StringView name) const noexcept {
		const bool present = fn_has != nullptr && fn_has(ctx, name);
		return Sample {present, 0u};
	}
	/// Paleta por nombre (`kind: "palette"`), 32 colores RGB444.
	/// \param name nombre lógico del asset.
	/// \return paleta del manifiesto; negra si no existe.
	[[nodiscard]] Palette palette(util::StringView name) const noexcept {
		return fn_palette != nullptr ? fn_palette(ctx, name) : Palette {};
	}
	/// Bitmap indexado por nombre (`kind: "bitmap"`).
	/// \param name nombre lógico del asset.
	/// \return handle del bitmap; `valid() == false` si no existe.
	[[nodiscard]] Bitmap bitmap(util::StringView name) const noexcept {
		return fn_bitmap != nullptr ? fn_bitmap(ctx, name) : Bitmap {};
	}

	/// Enlace del registro legacy de assets al gestor de memoria del backend (uso del engine y
	/// de los tests de contrato históricos; el contrato D no lo requiere).
	/// \tparam M tipo del gestor de memoria (se deduce).
	/// \param memory gestor de memoria del `App`/backend.
	/// \post el registro del backend queda ligado al gestor si el backend lo expone.
	template <class M>
	void bind(M& memory) noexcept {
		if (fn_bind != nullptr) {
			fn_bind(ctx, static_cast<void*>(&memory));
		}
	}
	/// Registro legacy de un bitmap planar (uso del engine/tests históricos; no es contrato D).
	/// \param name nombre del asset.
	/// \param data bytes del bitmap planar.
	/// \param size tamaño en bytes de `data`.
	/// \param width ancho en píxeles.
	/// \param height alto en píxeles.
	/// \param planes número de planos.
	/// \param layout disposición de planos del bitmap.
	/// \return `true` si quedó registrado.
	[[nodiscard]] bool add_bitmap(util::StringView name, const u8* data, usize size,
				      u16 width, u16 height, u8 planes,
				      graphics::PlaneLayout layout) noexcept {
		return fn_add_bitmap != nullptr &&
		       fn_add_bitmap(ctx, name, data, size, width, height, planes, layout);
	}

private:
	/// Declaración amiga del constructor `make_game_assets` del adaptador (usa `Backend`).
	/// \tparam Backend tipo del backend del `App`.
	template <class Backend>
	friend GameAssets make_game_assets(Backend& backend) noexcept;

	void* ctx = nullptr; ///< backend del `App` (observador no propietario, contexto opaco).
	Sprite (*fn_sprite)(void*, util::StringView) = nullptr; ///< consulta de sprite por nombre.
	Tilemap (*fn_tileset)(void*, util::StringView) = nullptr; ///< consulta de tilemap por nombre.
	Palette (*fn_palette)(void*, util::StringView) = nullptr; ///< consulta de paleta por nombre.
	Bitmap (*fn_bitmap)(void*, util::StringView) = nullptr; ///< consulta de bitmap por nombre.
	bool (*fn_has)(void*, util::StringView) = nullptr; ///< comprobación de existencia por nombre.
	void (*fn_bind)(void*, void*) = nullptr; ///< enlace legacy del gestor de memoria.
	bool (*fn_add_bitmap)(void*, util::StringView, const u8*, usize, u16, u16, u8,
			      graphics::PlaneLayout) = nullptr; ///< registro legacy de bitmap.
};

/// Construye el adaptador `GameAssets` del contrato D sobre un backend concreto: enlaza cada
/// consulta tipada con el registro de assets que exponga el backend (prefiere los assets de
/// dominio del juego y cae al registro legacy si existe). Las consultas no soportadas quedan
/// vacías sin coste. Lo usa `App::assets()`; no se llama desde la lógica de juego.
/// \tparam Backend tipo del backend del `App`.
/// \param backend backend del `App` (debe sobrevivir al adaptador; el `App` lo posee).
/// \return adaptador D ligado al backend.
template <class Backend>
[[nodiscard]] inline GameAssets make_game_assets(Backend& backend) noexcept {
	GameAssets out {};
	out.ctx = static_cast<void*>(&backend);

	if constexpr (requires(Backend& b, util::StringView n) { b.game_assets().sprite(n); }) {
		/// Consulta D de sprite contra los assets de dominio del backend.
		out.fn_sprite = [](void* c, util::StringView n) -> Sprite { return static_cast<Backend*>(c)->game_assets().sprite(n); };
	} else if constexpr (requires(Backend& b, util::StringView n) { b.assets().sprite(n); }) {
		/// Consulta D de sprite contra el registro legacy del backend.
		out.fn_sprite = [](void* c, util::StringView n) -> Sprite { return static_cast<Backend*>(c)->assets().sprite(n); };
	}

	if constexpr (requires(Backend& b, util::StringView n) { b.game_assets().tilemap(n); }) {
		/// Consulta D de tilemap contra los assets de dominio del backend.
		out.fn_tileset = [](void* c, util::StringView n) -> Tilemap { return Tilemap {static_cast<Backend*>(c)->game_assets().tilemap(n)}; };
	} else if constexpr (requires(Backend& b, util::StringView n) { b.assets().tilemap(n); }) {
		/// Consulta D de tilemap contra el registro legacy (alias `tilemap`).
		out.fn_tileset = [](void* c, util::StringView n) -> Tilemap { return Tilemap {static_cast<Backend*>(c)->assets().tilemap(n)}; };
	} else if constexpr (requires(Backend& b, util::StringView n) { b.assets().tileset(n); }) {
		/// Consulta D de tilemap contra el registro legacy (alias `tileset`).
		out.fn_tileset = [](void* c, util::StringView n) -> Tilemap { return Tilemap {static_cast<Backend*>(c)->assets().tileset(n)}; };
	}

	if constexpr (requires(Backend& b, util::StringView n) { b.game_assets().palette(n); }) {
		/// Consulta D de paleta contra los assets de dominio del backend.
		out.fn_palette = [](void* c, util::StringView n) -> Palette { return detail::palette_from_words(static_cast<Backend*>(c)->game_assets().palette(n)); };
	} else if constexpr (requires(Backend& b, util::StringView n) { b.assets().palette(n); }) {
		/// Consulta D de paleta contra el registro legacy del backend.
		out.fn_palette = [](void* c, util::StringView n) -> Palette { return detail::palette_from_words(static_cast<Backend*>(c)->assets().palette(n)); };
	}

	if constexpr (requires(Backend& b, util::StringView n) { b.game_assets().bitmap(n); }) {
		/// Consulta D de bitmap contra los assets de dominio del backend.
		out.fn_bitmap = [](void* c, util::StringView n) -> Bitmap { return Bitmap {static_cast<Backend*>(c)->game_assets().bitmap(n)}; };
	} else if constexpr (requires(Backend& b, util::StringView n) { b.assets().bitmap(n); }) {
		/// Consulta D de bitmap contra el registro legacy del backend.
		out.fn_bitmap = [](void* c, util::StringView n) -> Bitmap { return Bitmap {static_cast<Backend*>(c)->assets().bitmap(n)}; };
	}

	if constexpr (requires(Backend& b, util::StringView n) { b.game_assets().has(n); }) {
		/// Comprobación de existencia contra los assets de dominio del backend.
		out.fn_has = [](void* c, util::StringView n) -> bool { return static_cast<Backend*>(c)->game_assets().has(n); };
	} else if constexpr (requires(Backend& b, util::StringView n) { b.assets().has(n); }) {
		/// Comprobación de existencia contra el registro legacy del backend.
		out.fn_has = [](void* c, util::StringView n) -> bool { return static_cast<Backend*>(c)->assets().has(n); };
	}

	if constexpr (requires(Backend& b) { b.memory_manager(); }) {
		using Mem = util::remove_reference_t<decltype(backend.memory_manager())>;
		if constexpr (requires(Backend& b, Mem& m) { b.assets().bind(m); }) {
			out.fn_bind = &detail::bind_assets_memory<Backend, Mem>;
		} else if constexpr (requires(Backend& b, Mem& m) {
					     b.game_assets().bind(m);
				     }) {
			out.fn_bind = &detail::bind_game_assets_memory<Backend, Mem>;
		}
	}

	if constexpr (requires(Backend& b, util::StringView n, const u8* d, usize s, u16 w, u16 h,
			       u8 p, graphics::PlaneLayout l) {
			      b.assets().add_bitmap(n, d, s, w, h, p, l);
		      }) {
		/// Registro legacy de bitmap contra el registro de assets del backend.
		out.fn_add_bitmap = [](void* c, util::StringView n, const u8* d, usize s, u16 w, u16 h, u8 p, graphics::PlaneLayout l) -> bool { return static_cast<Backend*>(c)->assets().add_bitmap(n, d, s, w, h, p, l); };
	}

	return out;
}

/// Dibuja una `SpriteLayer` de nivel D sobre `screen`: recorre los actores visibles en orden y
/// usa `Screen::sprite`. Devuelve cuántos se dibujaron; sin escena ligada devuelve 0.
/// \param layer capa de actores a dibujar.
/// \param fine_scroll reservado (no se usa en v0.1; el ajuste fino lo aplica el motor).
[[nodiscard]] inline u16 Screen::bobs(const SpriteLayer& layer, u8 fine_scroll) {
	(void)fine_scroll;
	return valid() ? layer.draw(*this) : 0u;
}

/// Utilidades mínimas de juego.
namespace util {

/// **Generador pseudoaleatorio determinista** de juego (xoroshiro64++): sin estado global,
/// 2×32 bits de estado, sin división en `next_mod` (rechazo por máscara). Reproducible en host
/// y en 68000. Uso: `eng::util::Random rng {seed}; s16 x = rng.range(0, 300);`.
class Random {
public:
	/// Semilla por defecto (secuencia fija; útil para tests y partidas reproducibles).
	constexpr Random() noexcept : Random(kDefaultSeed) {}
	/// Construye el generador con una semilla de 32 bits (cualquier valor; 0 también vale).
	/// \param seed semilla inicial; dos generadores con la misma semilla dan la misma secuencia.
	explicit constexpr Random(u32 seed) noexcept
		: m_rng(seed != 0u ? seed : kDefaultSeed,
			(seed ^ kDefaultSecondSeed) | 1u) {}
	/// Siguiente valor uniforme de 32 bits.
	[[nodiscard]] constexpr u32 next() noexcept { return m_rng.next(); }
	/// Valor uniforme en `[0, n)`; `n == 0` devuelve 0.
	/// \param n límite superior exclusivo (0 = sin rango).
	[[nodiscard]] constexpr u32 next_mod(u32 n) noexcept { return m_rng.next_mod(n); }
	/// Entero uniforme en `[lo, hi]` (ambos inclusive); si `hi <= lo` devuelve `lo`.
	/// \param lo extremo inferior inclusivo.
	/// \param hi extremo superior inclusivo.
	[[nodiscard]] constexpr s32 range(s32 lo, s32 hi) noexcept {
		if (hi <= lo) {
			return lo;
		}
		const u32 span = static_cast<u32>(hi - lo) + 1u;
		return lo + static_cast<s32>(m_rng.next_mod(span));
	}

private:
	static constexpr u32 kDefaultSeed = 0x12345678u;       ///< semilla por defecto (s0).
	static constexpr u32 kDefaultSecondSeed = 0x9e3779b9u; ///< mezcla de la semilla por defecto (s1).
	Xoroshiro64pp m_rng; ///< generador xoroshiro64++ subyacente (estado de 2×32 bits).
};

/// **Interpolación lineal entera** para posiciones/colores de juego: `a + (b-a)*t/256`, con
/// `t` en `[0, 256]` (0 = `a`, 256 = `b`; valores fuera se saturan). Sin coma flotante ni
/// libcalls: el producto cabe en 32 bits y la división por 256 es un desplazamiento.
/// \tparam T tipo entero (s16/u16/s32/u32) de los extremos y del resultado.
/// \param a valor en `t = 0`.
/// \param b valor en `t = 256`.
/// \param t_256 peso en 1/256 (0..256; se satura).
/// \return valor interpolado, truncado hacia cero.
template <class T>
[[nodiscard]] constexpr T lerp(T a, T b, u16 t_256) noexcept {
	const u16 w = t_256 > 256u ? 256u : t_256;
	const s32 d = static_cast<s32>(b) - static_cast<s32>(a);
	return static_cast<T>(static_cast<s32>(a) + (d * static_cast<s32>(w)) / 256);
}

// `clamp` ya existe en `eng::util` (`core/util/util.hpp`): `const T& clamp(const T&, const T&, const T&)`.
// Se reexporta implícitamente al incluir este contrato; no se duplica.

} // namespace util

} // namespace eng
