// 700 Arkanoid — juego de referencia de la API de juego 2D v1 (nivel D).
// Único include del engine: <eng/api/game_api.hpp>. Título -> juego (3 niveles) -> game over ->
// título, con paddle (ratón/pad), bola con ángulo por punto de impacto, ladrillos destructibles
// (mapa de tiles + sprites cookie-cut), power-up de paddle ancho, HUD, música + SFX por nombre y
// modo demo (auto-juego tras unos segundos sin input para automatizar los gates).
// Todo el texto se pinta con sprites pre-renderizados (1 blit por pieza; el rasterizado CPU de
// texto cuesta ~60k ciclos/3 palabras y rompería el presupuesto de 50 Hz).

#include <eng/api/game_api.hpp>

namespace {

constexpr eng::u16 kWidth = 320u;
constexpr eng::u16 kHeight = 256u;
constexpr eng::u8 kPlanes = 5u;

// Campo de juego: muros laterales 0..11 y 308..319; área útil x [12,308), y [24,256).
constexpr eng::s16 kLeftWall = 12;
constexpr eng::s16 kRightWall = 308;
constexpr eng::s16 kTopWall = 24;
constexpr eng::s16 kLostY = 248;

// Rejilla de ladrillos 18x10 de celdas 16x16 en (16,40).
constexpr eng::s16 kFieldX = 16;
constexpr eng::s16 kFieldY = 40;
constexpr eng::s16 kCell = 16;
constexpr eng::u8 kCols = 18u;
constexpr eng::u8 kRows = 10u;

constexpr eng::s16 kPaddleY = 224;
constexpr eng::s16 kPaddleH = 8;
constexpr eng::s16 kPaddleW = 32;
constexpr eng::s16 kPaddleWideW = 48;
constexpr eng::u32 kPowerFrames = 600u;
constexpr eng::s16 kBallHalf = 4; // caja lógica de la bola (8x8), en px
constexpr eng::s16 kBallDraw = 8; // sprite 16x16 con la bola centrada

// Paleta de 32 colores OCS (0x0RGB), idéntica a la del generador de assets.
constexpr eng::u16 kPalette[32] = {
	0x012, 0x013, 0x024, 0x035, 0x126, 0x327, 0x567, 0xacf,
	0x421, 0x953, 0xfb6, 0xb21, 0xf64, 0x710, 0xd82, 0xfc5,
	0x940, 0x2a2, 0x6e4, 0x161, 0x068, 0x4cf, 0x034, 0x60d,
	0xb4f, 0x406, 0xa84, 0xfda, 0x730, 0xdc3, 0xf4b, 0xdef,
};

// Velocidad angular de salida al golpear el paddle: 13 entradas para -60..+60 grados en pasos de
// 10 grados, en Q8 (sen/cos * 256). El sentido sale de rel y la magnitud de una curva redondeada
// (centro casi vertical, extremos hasta +-60 grados).
constexpr eng::s32 kSinQ8[13] = {-222, -196, -165, -128, -88, -44, 0, 44, 88, 128, 165, 196, 222};
constexpr eng::s32 kCosQ8[13] = {128, 165, 196, 222, 241, 252, 256, 252, 241, 222, 196, 165, 128};

// Fondo con degradado vertical **portable**: el juego solo declara las paradas (32 bandas de 8
// líneas para el índice de paleta 0, el fondo) y el core decide la técnica de cada máquina (en
// Amiga, cambios de paleta por línea en la lista de display, sin coste de CPU/Blitter por
// frame). Los sprites/ladrillos usan índices de paleta distintos de 0 y no se ven afectados.
constexpr eng::u32 kBgBandCount = 32u;
constexpr eng::u16 kBgBands[kBgBandCount] = {
	0x112u, 0x113u, 0x114u, 0x114u, 0x124u, 0x125u, 0x125u, 0x135u,
	0x135u, 0x136u, 0x236u, 0x236u, 0x246u, 0x246u, 0x247u, 0x247u,
	0x347u, 0x246u, 0x246u, 0x236u, 0x235u, 0x235u, 0x225u, 0x225u,
	0x224u, 0x214u, 0x214u, 0x124u, 0x123u, 0x123u, 0x113u, 0x013u,
};
constexpr eng::BackgroundGradient kBackgroundGradients[] = {
	{0u, kHeight, eng::PaletteWords {&kBgBands[0], kBgBandCount}},
};

// Frames de la hoja `texts` (ver gen-assets.mjs): título, press-fire on/off, game over, victoria.
constexpr eng::u8 kTxtTitle1 = 0u;
constexpr eng::u8 kTxtTitle2 = 1u;
constexpr eng::u8 kTxtStartOn = 2u;
constexpr eng::u8 kTxtStartOff = 3u;
constexpr eng::u8 kTxtGameOver = 4u;
constexpr eng::u8 kTxtBallLost = 5u;
constexpr eng::u8 kTxtReturnOn = 6u;
constexpr eng::u8 kTxtReturnOff = 7u;
constexpr eng::u8 kTxtYouWin = 8u;
constexpr eng::u8 kTxtAllClear = 9u;
constexpr eng::u8 kTxtScoreLabel = 10u;
constexpr eng::u8 kTxtHi = 11u;

struct GameState {
	eng::u32 score = 0u;
	eng::u32 record = 0u;
	eng::u8 lives = 3u;
	eng::u8 level = 0u;
};

// Un dígito (sprite `digits`, frame 0..9) en (x, y); avance 8 px por dígito.
void draw_digit(eng::Screen& s, const eng::Sprite& digits, eng::s16 x, eng::s16 y, eng::u8 d) {
	if (digits.valid()) {
		(void)s.sprite(digits, x, y, d <= 9u ? d : 9u);
	}
}

void draw_number6(eng::Screen& s, const eng::Sprite& digits, eng::s16 x, eng::s16 y,
		  eng::u32 value) {
	eng::u32 v = value > 999999u ? 999999u : value;
	eng::u8 d[6] {};
	for (eng::u8 i = 0u; i < 6u; ++i) {
		d[5u - i] = static_cast<eng::u8>(v % 10u);
		v /= 10u;
	}
	for (eng::u8 i = 0u; i < 6u; ++i) {
		draw_digit(s, digits, static_cast<eng::s16>(x + static_cast<eng::s16>(i) * 8), y, d[i]);
	}
}

struct TitleScene;
struct OverScene;

/// Escena de fin: game over o victoria; vuelve al título tras unos frames o con fuego.
struct OverScene : eng::Scene {
	TitleScene* title = nullptr;
	GameState* state = nullptr;
	bool victory = false;
	eng::u8 phase = 0u;
	eng::u8 blink_state = 0xffu;
	eng::u32 tick = 0u;
	eng::Sprite texts {};
	eng::Sprite digits {};

	void enter(auto& app) {
		phase = 0u;
		blink_state = 0xffu;
		tick = 0u;
		texts = app.assets().sprite("texts");
		digits = app.assets().sprite("digits");
		app.stop_music();
		if (!victory) {
			(void)app.play_sfx("gameover");
		}
	}

	void update(auto& app) {
		++tick;
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		// Flancos: mantener fuego pulsado desde la partida no encadena game over->título en el
		// mismo botón; solo una pulsación nueva (pad/mouse/Return) confirma.
		const bool confirm = in.pad0_pressed().fire || in.pad1_pressed().fire ||
				     in.mouse_left_pressed() || in.key_pressed(eng::Key::Return);
		if ((tick > 60u && confirm) || tick >= 600u) {
			if (title != nullptr) {
				(void)app.set_scene(*title);
			}
		}
	}

	void render(auto& app) {
		auto s = app.screen();
		if (phase < 4u) {
			if (phase == 0u) {
				(void)s.clear_box(eng::Box {0, 0, kWidth, kHeight});
				(void)s.fill_box(eng::Box {0, 88, kWidth, 2u}, 9u);
				(void)s.fill_box(eng::Box {0, 136, kWidth, 2u}, 10u);
				(void)s.fill_box(eng::Box {0, 168, kWidth, 2u}, 9u);
			} else if (phase == 1u) {
				if (texts.valid()) {
					(void)s.sprite(texts, victory ? 128 : 120, 104, victory ? kTxtYouWin : kTxtGameOver);
				}
			} else if (phase == 2u) {
				if (texts.valid()) {
					(void)s.sprite(texts, victory ? 96 : 68, 120, victory ? kTxtAllClear : kTxtBallLost);
				}
			} else {
				if (texts.valid()) {
					(void)s.sprite(texts, 112, 148, kTxtScoreLabel);
				}
				draw_number6(s, digits, 160, 148, state != nullptr ? state->score : 0u);
			}
			++phase;
		} else {
			const eng::u8 on = ((tick / 25u) % 2u) == 0u ? 1u : 0u;
			if (on != blink_state) {
				if (texts.valid()) {
					(void)s.sprite(texts, 80, 192, on != 0u ? kTxtReturnOn : kTxtReturnOff);
				}
				blink_state = on;
			}
		}
		app.present();
	}
};

#include "play_scene.inc"

/// Escena de título: fondo a bandas, logo sprite, panel con textos y "PRESS FIRE" parpadeante.
struct TitleScene : eng::Scene {
	PlayScene* play = nullptr;
	OverScene* over = nullptr;
	GameState* state = nullptr;
	eng::Sprite logo {};
	eng::Sprite texts {};
	eng::Sprite digits {};
	eng::u8 phase = 0u;
	eng::u8 blink_state = 0xffu;
	eng::u32 tick = 0u;

	void enter(auto& app) {
		phase = 0u;
		blink_state = 0xffu;
		tick = 0u;
		logo = app.assets().sprite("logo");
		texts = app.assets().sprite("texts");
		digits = app.assets().sprite("digits");
		if (state != nullptr) {
			state->score = 0u;
			state->lives = 3u;
			state->level = 0u;
		}
		(void)app.play_music("theme");
	}

	void update(auto& app) {
		++tick;
		// Color cycling lento del fondo (efecto portable por frame): el core parchea la paleta
		// ya materializada; el juego no conoce la técnica.
		eng::FrameEffects fx {};
		fx.background_phase = static_cast<eng::u16>((tick >> 5u) & 31u);
		// Barra de paleta sobre los azules del panel (índices 1..5): rota despacio.
		fx.bar_count = 1u;
		fx.bars[0].first = 1u;
		fx.bars[0].count = 5u;
		fx.bars[0].phase = static_cast<eng::u16>((tick >> 6u) % 5u);
		(void)app.set_frame_effects(fx);
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		// `any_pressed()` agrupa pads, ratón y teclado: una pulsación nueva confirma el título
		// (no el estado mantenido de un botón que venía de otra escena).
		if ((tick > 30u && in.any_pressed()) || tick >= 300u) {
			if (play != nullptr) {
				(void)app.set_scene(*play);
			}
		}
	}

	void render(auto& app) {
		auto s = app.screen();
		if (phase < 4u) {
			// Fondo repartido en 4 frames de ≤ ~35 jobs (sin picos de 2 campos al entrar).
			if (phase == 0u) {
				// El fondo es el degradado declarado al core (índice de paleta 0): solo se
				// limpia a índice 0 para que se vea; antes eran 6 fills de blitter.
				(void)s.clear_box(eng::Box {0, 0, kWidth, kHeight});
			} else if (phase == 1u) {
				(void)s.fill_box(eng::Box {0, 0, 10u, kHeight}, 8u);
				(void)s.fill_box(eng::Box {310, 0, 10u, kHeight}, 8u);
				(void)s.fill_box(eng::Box {10, 0, 1u, kHeight}, 10u);
				(void)s.fill_box(eng::Box {309, 0, 1u, kHeight}, 10u);
				// Panel sólido oscuro para que los textos del título contrasten sobre el gradiente.
				(void)s.fill_box(eng::Box {24, 112, 272u, 108u}, 1u);
			} else if (phase == 2u) {
				(void)s.fill_box(eng::Box {24, 112, 272u, 1u}, 10u);
				(void)s.fill_box(eng::Box {24, 219, 272u, 1u}, 10u);
				(void)s.fill_box(eng::Box {24, 112, 1u, 108u}, 9u);
				(void)s.fill_box(eng::Box {295, 112, 1u, 108u}, 9u);
				if (logo.valid()) {
					(void)s.sprite(logo, 64, 52, 0u);
				}
			} else if (texts.valid()) {
				(void)s.sprite(texts, 64, 124, kTxtTitle1);
				(void)s.sprite(texts, 80, 148, kTxtTitle2);
				if (state != nullptr && texts.valid() && digits.valid()) {
					// `texts` es una tira de 192 px: se dibuja en x=128 para que quepa entera y
					// la etiqueta HI (primeros 16 px) quede junto al récord de 6 dígitos.
					(void)s.sprite(texts, 128, 24, kTxtHi);
					draw_number6(s, digits, 144, 24, state->record);
				}
			}
			++phase;
		} else {
			const eng::u8 on = ((tick / 25u) % 2u) == 0u ? 1u : 0u;
			if (on != blink_state) {
				if (texts.valid()) {
					(void)s.sprite(texts, 80, 180, on != 0u ? kTxtStartOn : kTxtStartOff);
				}
				blink_state = on;
			}
		}
		app.present();
	}
};

/// Juego completo: *composition root* que enlaza las escenas y empuja el título.
struct ArkanoidGame {
	GameState state {};
	PlayScene play {};
	OverScene over {};
	TitleScene title {};

	void prestart(auto& app) {
		eng::u8 bytes[4] {};
		const auto r = app.save().read("record", eng::Span<eng::u8> {bytes, sizeof(bytes)});
		if (r.ok() && r.bytes == 4u) {
			state.record = static_cast<eng::u32>(bytes[0]) |
				       (static_cast<eng::u32>(bytes[1]) << 8u) |
				       (static_cast<eng::u32>(bytes[2]) << 16u) |
				       (static_cast<eng::u32>(bytes[3]) << 24u);
		}
	}

	void init(auto& app) {
		title.play = &play;
		title.over = &over;
		title.state = &state;
		play.over = &over;
		play.state = &state;
		over.title = &title;
		over.state = &state;
		// Política D de SFX (`eng::SfxOptions`): cooldown/prioridad/instancias sin nombrar
		// `SfxSpec`; el perfil de audio lo sigue eligiendo el engine.
		(void)app.define_sfx("bounce", eng::SfxOptions {
			.priority = 2u, .max_instances = 2u, .cooldown_frames = 1u, .duck_music = false});
		(void)app.define_sfx("brick", eng::SfxOptions {
			.priority = 3u, .max_instances = 2u, .cooldown_frames = 0u, .duck_music = false});
		(void)app.define_sfx("powerup_sfx", eng::SfxOptions {
			.priority = 4u, .max_instances = 1u, .cooldown_frames = 0u, .duck_music = false});
		(void)app.define_sfx("gameover", eng::SfxOptions {
			.priority = 5u, .max_instances = 1u, .cooldown_frames = 0u, .duck_music = false});
		(void)app.push_scene(title);
	}
};

} // namespace

int main() {
	eng::GameDisplay display {};
	display.width = kWidth;
	display.height = kHeight;
	display.color_depth = kPlanes;
	display.name = "ARKANOID";
	display.number = 700u;
	display.version_major = 1u;
	display.version_minor = 0u;
	for (eng::u8 i = 0u; i < 32u; ++i) {
		display.palette.color[i] = kPalette[i];
	}
	// Efecto de fondo portable: el core lo materializa en la técnica de la máquina destino.
	display.gradients = eng::Span<const eng::BackgroundGradient> {kBackgroundGradients, 1u};
	ArkanoidGame game {};
	return eng::run_game(game, display);
}
