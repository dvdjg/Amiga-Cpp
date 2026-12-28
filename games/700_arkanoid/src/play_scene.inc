// PlayScene de 700_arkanoid: escena jugable (3 niveles, fisica, power-up, HUD y render).
// Se incluye desde main.cpp dentro del namespace anonimo para mantener main.cpp por debajo
// de 500 lineas sin duplicar constantes ni el contrato D (solo <eng/api/game_api.hpp>).

/// Escena de juego: los 3 niveles, física de la bola, ladrillos, power-up y HUD.
struct PlayScene : eng::Scene {
	OverScene* over = nullptr;
	GameState* state = nullptr;

	eng::Tilemap levels {};
	eng::Sprite bricks_sprite {};
	eng::Sprite paddle_sprite {};
	eng::Sprite wide_sprite {};
	eng::Sprite ball_sprite {};
	eng::Sprite powerup_sprite {};
	eng::Sprite digits {};
	eng::Sprite hud_labels {};

	eng::u8 cells[kCols * kRows] {};
	eng::u8 phase = 0u; // 0 fondo, 1+2 ladrillos y sprites iniciales, 3 HUD, 4 dinámico
	eng::u8 level = 0u;
	eng::u16 ticks = 0u;

	eng::s16 paddle_x = 144;
	eng::s16 prev_paddle_x = 144;
	eng::s16 prev_paddle_w = kPaddleW;

	eng::s32 ball_x = 0; // centro en 1/16 px
	eng::s32 ball_y = 0;
	eng::s32 ball_vx = 0;
	eng::s32 ball_vy = 0;
	eng::s16 prev_ball_x = 0; // posición de dibujo (esquina del sprite 16x16)
	eng::s16 prev_ball_y = 0;
	eng::u8 prev_ball_frame = 0u;
	bool ball_drawn = false;
	bool attached = true;
	eng::s8 launch_dir = 1;
	eng::s16 pause = 0;

	eng::u16 power_timer = 0u;
	bool powerup_active = false;
	eng::s32 pu_y = 0; // centro en 1/16 px
	eng::s16 pu_x = 0; // centro en px
	eng::s16 prev_pu_x = 0;
	eng::s16 prev_pu_y = 0;
	eng::u8 prev_pu_frame = 0u;
	bool pu_drawn = false;

	eng::u8 bricks_left = 0u;
	eng::u16 destroyed = 0u;
	eng::u8 dirty_count = 0u;
	eng::u8 dirty_col[8] {};
	eng::u8 dirty_row[8] {};
	bool hud_dirty = true;
	eng::u32 hud_score = ~0u;
	eng::u8 hud_lives = 255u;
	eng::u8 hud_level = 255u;
	eng::u16 idle = 0u;
	eng::s32 auto_aim_off = 0; // desplazamiento de impacto elegido por el auto (px)
	bool auto_aim_ready = false; // el ángulo simulado se recalcula una vez por caída
	bool auto_mode = false;

	[[nodiscard]] eng::s16 paddle_width() const noexcept {
		return power_timer > 0u ? kPaddleWideW : kPaddleW;
	}

	[[nodiscard]] eng::s32 ball_speed() const noexcept {
		eng::s32 sp = 48 + static_cast<eng::s32>(level) * 5 + static_cast<eng::s32>(destroyed / 8u);
		if (sp > 72) sp = 72;
		return sp;
	}

	void enter(auto& app) {
		eng::FrameEffects static_fx {};
		(void)app.set_frame_effects(static_fx);
		bricks_sprite = app.assets().sprite("bricks");
		paddle_sprite = app.assets().sprite("paddle");
		wide_sprite = app.assets().sprite("paddle_wide");
		ball_sprite = app.assets().sprite("ball");
		powerup_sprite = app.assets().sprite("powerup");
		digits = app.assets().sprite("digits");
		hud_labels = app.assets().sprite("hud_labels");
		levels = app.assets().tileset("levels");
		(void)app.play_music("theme");
		if (state != nullptr && state->level > 2u) {
			state->level = 0u;
		}
		start_level(state != nullptr ? state->level : 0u);
	}

	void start_level(eng::u8 lv) {
		level = lv;
		if (state != nullptr) {
			state->level = lv;
		}
		bricks_left = 0u;
		destroyed = 0u;
		for (eng::u8 r = 0u; r < kRows; ++r) {
			for (eng::u8 c = 0u; c < kCols; ++c) {
				eng::u8 id = 0u;
				if (levels.valid()) {
					id = static_cast<eng::u8>(levels.tile_at(c, static_cast<eng::u16>(lv) * kRows + r));
				}
				cells[r * kCols + c] = id;
				if (id != 0u) {
					++bricks_left;
				}
			}
		}
		paddle_x = 144;
		prev_paddle_x = 144;
		prev_paddle_w = kPaddleW;
		power_timer = 0u;
		powerup_active = false;
		pu_drawn = false;
		attached = true;
		auto_aim_ready = false;
		ball_vx = 0;
		ball_vy = 0;
		pause = 30;
		sync_ball_to_paddle();
		dirty_count = 0u;
		hud_dirty = true;
		hud_score = ~0u;
		hud_lives = 255u;
		hud_level = 255u;
		phase = 0u;
		ticks = 0u;
		idle = 0u;
		auto_mode = false;
	}

	void sync_ball_to_paddle() {
		ball_x = static_cast<eng::s32>(paddle_x + paddle_width() / 2) * 16;
		ball_y = static_cast<eng::s32>(kPaddleY - kBallHalf) * 16;
	}

	void launch() {
		const eng::s32 sp = ball_speed();
		const eng::s32 idx = 3 * static_cast<eng::s32>(launch_dir);
		ball_vx = (sp * kSinQ8[idx + 6]) >> 8;
		ball_vy = -((sp * kCosQ8[idx + 6]) >> 8);
		if (ball_vy > -1) {
			ball_vy = -1;
		}
		attached = false;
		launch_dir = static_cast<eng::s8>(-launch_dir);
	}

	// Cajas de colisión en 1/16 px: la bola (8x8 px lógicos) y la pala se separan con
	// `eng::Collision::resolve`, que elige el eje de menor penetración y el lado más cercano.
	[[nodiscard]] eng::Box ball_box() const noexcept {
		const eng::s16 half = static_cast<eng::s16>(kBallHalf * 16);
		return eng::Box {static_cast<eng::s16>(ball_x - half),
				 static_cast<eng::s16>(ball_y - half),
				 static_cast<eng::u16>(half * 2), static_cast<eng::u16>(half * 2)};
	}
	[[nodiscard]] eng::Box paddle_box() const noexcept {
		return eng::Box {static_cast<eng::s16>(paddle_x * 16),
				 static_cast<eng::s16>(kPaddleY * 16),
				 static_cast<eng::u16>(paddle_width() * 16),
				 static_cast<eng::u16>(kPaddleH * 16)};
	}
	[[nodiscard]] eng::Box brick_box(eng::s32 c, eng::s32 r) const noexcept {
		return eng::Box {static_cast<eng::s16>((kFieldX + c * kCell) * 16),
				 static_cast<eng::s16>((kFieldY + r * kCell) * 16),
				 static_cast<eng::u16>(kCell * 16), static_cast<eng::u16>(kCell * 16)};
	}
	[[nodiscard]] eng::Box wall_box(eng::s16 x, eng::s16 y, eng::s16 w, eng::s16 h) const noexcept {
		return eng::Box {x, y, static_cast<eng::u16>(w), static_cast<eng::u16>(h)};
	}
	/// Separa la bola de `solid` con `Collision::resolve` y devuelve la resolución aplicada.
	[[nodiscard]] eng::Collision::Resolution separate_ball(eng::Box solid,
							       eng::Collision::Axis prefer) noexcept {
		const auto r = eng::Collision::resolve(ball_box(), solid, prefer);
		if (r.hit()) {
			ball_x += r.dx;
			ball_y += r.dy;
		}
		return r;
	}

	// Curva de pala redondeada: el centro devuelve casi vertical y la pendiente crece hacia
	// los extremos (0,1,1,2,3,4,5,6,6 para |r| = 0..8), como el paddle redondo original.
	static constexpr eng::s8 kPaddleCurve[9] = {0, 1, 1, 2, 3, 4, 5, 6, 6};

	void bounce_from_paddle() {
		const eng::s32 pw = static_cast<eng::s32>(paddle_width());
		const eng::s32 center = static_cast<eng::s32>(paddle_x) * 16 + (pw * 16) / 2;
		const eng::s32 half = (pw * 16) / 2;
		const eng::s32 rel = ball_x - center;
		eng::s32 r = (rel * 8) / half; // -8..8 (1/8 de la semianchura)
		if (r < -8) r = -8;
		if (r > 8) r = 8;
		const eng::s32 mag = kPaddleCurve[r < 0 ? -r : r];
		const eng::s32 idx = rel < 0 ? -mag : mag; // -6..6 (pasos de 10 grados)
		const eng::s32 sp = ball_speed();
		ball_vx = (sp * kSinQ8[idx + 6]) >> 8;
		ball_vy = -((sp * kCosQ8[idx + 6]) >> 8);
		if (ball_vy > -1) {
			ball_vy = -1;
		}
	}

	void update_record(auto& app) {
		if (state == nullptr || state->score <= state->record) return;
		state->record = state->score;
		const eng::u8 bytes[4] = {
			static_cast<eng::u8>(state->record & 0xffu),
			static_cast<eng::u8>((state->record >> 8u) & 0xffu),
			static_cast<eng::u8>((state->record >> 16u) & 0xffu),
			static_cast<eng::u8>((state->record >> 24u) & 0xffu),
		};
		(void)app.save().write("record", eng::Span<const eng::u8> {bytes, sizeof(bytes)});
	}

	void hit_brick(auto& app, eng::u8 c, eng::u8 r, eng::u8 id) {
		eng::u8 next = 0u;
		eng::u32 points = 10u;
		if (id == 5u) {
			points = 50u;
		} else if (id == 6u) {
			next = 7u;
			points = 20u;
		} else if (id == 7u) {
			points = 20u;
		} else if (id == 8u) {
			next = 9u;
			points = 30u;
		} else if (id == 9u) {
			next = 10u;
			points = 30u;
		} else if (id >= 10u) {
			points = 30u;
		}
		cells[r * kCols + c] = next;
		if (dirty_count < 8u) {
			dirty_col[dirty_count] = c;
			dirty_row[dirty_count] = r;
			++dirty_count;
		}
		if (next == 0u) {
			if (bricks_left > 0u) {
				--bricks_left;
			}
			++destroyed;
		}
		if (state != nullptr) {
			state->score += points;
			update_record(app);
		}
		hud_dirty = true;
		(void)app.play_sfx("brick");
		// Flash de paleta portable sobre los índices de color del ladrillo roto (el core elige
		// cómo aplicarlo; en Amiga escribe COLORxx en VBlank). Los fragmentos por Blitter
		// (2 BOBs + 2 clears por impacto) se retiraron tras medir caídas a 47,5 fps: la
		// animación de la bola/pala debe mantenerse continua a 50 Hz sin picos al romper.
		const eng::u8 flash_first = id >= 1u && id <= 4u ? static_cast<eng::u8>(11u + (id - 1u) * 3u)
					       : (id >= 5u && id <= 7u ? 23u : 26u);
		(void)app.pulse_palette(flash_first, 3u, 0x0fffu, 2u);
		if (id == 5u && !powerup_active) {
			powerup_active = true;
			pu_x = static_cast<eng::s16>(kFieldX + static_cast<eng::s16>(c) * kCell + kCell / 2);
			pu_y = static_cast<eng::s32>(kFieldY + static_cast<eng::s16>(r) * kCell + kCell / 2) * 16;
		}
	}

	void ball_lost(auto& app) {
		attached = true;
		ball_vx = 0;
		ball_vy = 0;
		powerup_active = false;
		if (state != nullptr) {
			if (state->lives > 0u) {
				--state->lives;
			}
			hud_dirty = true;
			if (state->lives == 0u) {
				if (over != nullptr) {
					over->victory = false;
					(void)app.set_scene(*over);
				}
				return;
			}
		}
		pause = 40;
		sync_ball_to_paddle();
	}

	bool step_ball(auto& app, eng::s32 dx, eng::s32 dy) {
		using Axis = eng::Collision::Axis;
		ball_x += dx;
		ball_y += dy;
		const eng::s32 half = kBallHalf * 16;
		const eng::s32 paddle_top = static_cast<eng::s32>(kPaddleY) * 16;
		if (ball_x - half < static_cast<eng::s32>(kLeftWall) * 16) {
			const eng::Box left_wall = wall_box(0, 0, kLeftWall * 16, kHeight * 16);
			if (separate_ball(left_wall, Axis::X).hit()) {
				ball_vx = -ball_vx;
				(void)app.play_sfx("bounce");
			}
		}
		if (ball_x + half > static_cast<eng::s32>(kRightWall) * 16) {
			const eng::Box right_wall = wall_box(kRightWall * 16, 0,
							     (kWidth - kRightWall) * 16, kHeight * 16);
			if (separate_ball(right_wall, Axis::X).hit()) {
				ball_vx = -ball_vx;
				(void)app.play_sfx("bounce");
			}
		}
		if (ball_y - half < static_cast<eng::s32>(kTopWall) * 16) {
			const eng::Box top_wall = wall_box(0, 0, kWidth * 16, kTopWall * 16);
			if (separate_ball(top_wall, Axis::Y).hit()) {
				ball_vy = -ball_vy;
				(void)app.play_sfx("bounce");
			}
		}
		if (ball_vy > 0 && ball_y + half >= paddle_top) {
			const auto pr = eng::Collision::resolve(ball_box(), paddle_box(), Axis::Y);
			if (pr.hit() && pr.axis == Axis::Y && pr.dy < 0) {
				ball_x += pr.dx;
				ball_y += pr.dy;
				bounce_from_paddle();
				(void)app.play_sfx("bounce");
				return false;
			}
		}
		const eng::s32 left = (ball_x - half) >> 4;
		const eng::s32 right = (ball_x + half - 1) >> 4;
		const eng::s32 top = (ball_y - half) >> 4;
		const eng::s32 bottom = (ball_y + half - 1) >> 4;
		if (right >= kFieldX && left < kFieldX + kCols * kCell && bottom >= kFieldY &&
		    top < kFieldY + kRows * kCell) {
			eng::s32 c0 = (left - kFieldX) >> 4;
			eng::s32 c1 = (right - kFieldX) >> 4;
			eng::s32 r0 = (top - kFieldY) >> 4;
			eng::s32 r1 = (bottom - kFieldY) >> 4;
			if (c0 < 0) c0 = 0;
			if (r0 < 0) r0 = 0;
			if (c1 > static_cast<eng::s32>(kCols) - 1) c1 = kCols - 1;
			if (r1 > static_cast<eng::s32>(kRows) - 1) r1 = kRows - 1;
			bool hit = false;
			for (eng::s32 r = r0; r <= r1 && !hit; ++r) {
				for (eng::s32 c = c0; c <= c1 && !hit; ++c) {
					const eng::u8 id = cells[r * kCols + c];
					if (id == 0u) {
						continue;
					}
					const auto res = separate_ball(brick_box(c, r), Axis::None);
					if (!res.hit()) {
						continue;
					}
					if (res.axis == Axis::X) {
						ball_vx = -ball_vx;
					} else {
						ball_vy = -ball_vy;
					}
					hit_brick(app, static_cast<eng::u8>(c), static_cast<eng::u8>(r), id);
					hit = true;
				}
			}
		}
		if (ball_y - half > static_cast<eng::s32>(kLostY) * 16) {
			ball_lost(app);
			return true;
		}
		return false;
	}

	void update(auto& app) {
		const auto& in = app.input();
		if (in.key_pressed(eng::Key::Escape)) {
			app.request_stop();
			return;
		}
		const bool fire = in.pad0.fire || in.pad1.fire || in.mouse.left_button ||
				  in.key_pressed(eng::Key::Return);
		const bool human = fire || in.pad0.left || in.pad0.right || in.pad1.left ||
				   in.pad1.right || in.mouse.dx != 0 || in.mouse.dy != 0;
		if (human) {
			idle = 0u;
			auto_mode = false;
		} else if (idle < 4000u) {
			++idle;
			if (idle >= 200u) {
				auto_mode = true;
			}
		}
		if (power_timer > 0u) {
			--power_timer;
		}
		const eng::s16 pw = paddle_width();
		const eng::s16 max_x = static_cast<eng::s16>(kRightWall - pw);
		if (auto_mode) {
			// Modo demo: mueve la pala mientras la bola baja hacia el punto de caída previsto
			// (con rebote en muros) y apunta al ladrillo vivo más bajo cercano con ±11 px de
			// impacto. Cuando quedan ≤24 ladrillos (fase final), simula una vez por caída los
			// 13 ángulos discretos sobre la rejilla real y elige el que alcanza el ladrillo
			// más bajo (empate: menos pasos); así remata esquinas sin encarecer el frame medio.
			if (!attached && ball_vy > 0) {
				const eng::s32 dy = static_cast<eng::s32>(kPaddleY - kBallHalf) * 16 - ball_y;
				eng::s32 target_fp = ball_x;
				if (dy > 0) {
					target_fp = ball_x + (ball_vx * dy) / ball_vy;
					const eng::s32 lo = static_cast<eng::s32>(kLeftWall + kBallHalf) * 16;
					const eng::s32 hi = static_cast<eng::s32>(kRightWall - kBallHalf) * 16;
					const eng::s32 span = hi - lo;
					if (span > 0) {
						eng::s32 x = (target_fp - lo) % (span * 2);
						if (x < 0) x += span * 2;
						if (x > span) x = span - (x - span);
						target_fp = lo + x;
					}
				}
				const eng::s32 landing = target_fp >> 4;
				eng::s32 target_x = landing;
				eng::s32 best_d = 0x7fffffff;
				bool found = false;
				for (eng::s32 r = static_cast<eng::s32>(kRows) - 1; r >= 0 && !found; --r) {
					for (eng::s32 c = 0; c < static_cast<eng::s32>(kCols); ++c) {
						if (cells[r * kCols + c] == 0u) continue;
						const eng::s32 cx = kFieldX + c * kCell + kCell / 2;
						const eng::s32 d = cx > landing ? cx - landing : landing - cx;
						if (d < best_d) {
							best_d = d;
							target_x = cx;
							found = true;
						}
					}
				}
				eng::s32 aim = found ? (target_x >= landing ? 11 : -11)
						     : ((destroyed & 1u) != 0u ? 11 : -11);
				if (found && bricks_left <= 24u) {
					if (!auto_aim_ready) {
						static constexpr eng::u8 kAimR[7] = {0u, 2u, 3u, 4u, 5u, 6u, 7u};
						const eng::s32 half = kBallHalf * 16;
						const eng::s32 field_l = static_cast<eng::s32>(kLeftWall) * 16;
						const eng::s32 field_r = static_cast<eng::s32>(kRightWall) * 16;
						const eng::s32 top_y = static_cast<eng::s32>(kTopWall) * 16;
						const eng::s32 pad_y = static_cast<eng::s32>(kPaddleY) * 16;
						const eng::s32 start_x = landing * 16;
						const eng::s32 start_y = static_cast<eng::s32>(kPaddleY - kBallHalf) * 16;
						eng::s32 best_idx = 0;
						eng::s32 best_row = -1;
						eng::s32 best_steps = 0x7fffffff;
						for (eng::s32 idx = -6; idx <= 6; ++idx) {
							eng::s32 x = start_x;
							eng::s32 y = start_y;
							eng::s32 vx = (48 * kSinQ8[idx + 6]) >> 8;
							eng::s32 vy = -((48 * kCosQ8[idx + 6]) >> 8);
							if (vy > -1) vy = -1;
							for (eng::s32 step = 0; step < 140; ++step) {
								x += vx * 2;
								y += vy * 2;
								if (x - half < field_l) {
									x = field_l + half;
									vx = -vx;
								}
								if (x + half > field_r) {
									x = field_r - half;
									vx = -vx;
								}
								if (y - half < top_y) {
									y = top_y + half;
									vy = -vy;
								}
								if (y + half > pad_y) {
									break;
								}
								const eng::s32 left = (x - half) >> 4;
								const eng::s32 right = (x + half - 1) >> 4;
								const eng::s32 top = (y - half) >> 4;
								const eng::s32 bottom = (y + half - 1) >> 4;
								if (right < kFieldX || left >= kFieldX + kCols * kCell ||
								    bottom < kFieldY || top >= kFieldY + kRows * kCell) {
									continue;
								}
								eng::s32 c0 = (left - kFieldX) >> 4;
								eng::s32 c1 = (right - kFieldX) >> 4;
								eng::s32 r0 = (top - kFieldY) >> 4;
								eng::s32 r1 = (bottom - kFieldY) >> 4;
								if (c0 < 0) c0 = 0;
								if (r0 < 0) r0 = 0;
								if (c1 > static_cast<eng::s32>(kCols) - 1) c1 = kCols - 1;
								if (r1 > static_cast<eng::s32>(kRows) - 1) r1 = kRows - 1;
								eng::s32 hit_row = -1;
								for (eng::s32 r = r0; r <= r1 && hit_row < 0; ++r) {
									for (eng::s32 c = c0; c <= c1; ++c) {
										if (cells[r * kCols + c] != 0u) {
											hit_row = r;
											break;
										}
									}
								}
								if (hit_row >= 0) {
									if (hit_row > best_row ||
									    (hit_row == best_row && step < best_steps)) {
										best_row = hit_row;
										best_steps = step;
										best_idx = idx;
									}
									break;
								}
							}
						}
						const eng::u8 mag = static_cast<eng::u8>(best_idx < 0 ? -best_idx : best_idx);
						auto_aim_off = static_cast<eng::s32>(kAimR[mag]) *
							       static_cast<eng::s32>(pw) / 16;
						if (best_idx < 0) {
							auto_aim_off = -auto_aim_off;
						}
						auto_aim_ready = true;
					}
					aim = auto_aim_off;
				}
				eng::s16 target = static_cast<eng::s16>(landing - aim - (pw / 2));
				target = eng::util::clamp<eng::s16>(target, kLeftWall, max_x);
				if (paddle_x < target) {
					const eng::s16 d = static_cast<eng::s16>(target - paddle_x);
					paddle_x = static_cast<eng::s16>(paddle_x + (d > 8 ? 8 : d));
				} else if (paddle_x > target) {
					const eng::s16 d = static_cast<eng::s16>(paddle_x - target);
					paddle_x = static_cast<eng::s16>(paddle_x - (d > 8 ? 8 : d));
				}
			} else {
				auto_aim_ready = false;
			}
		} else {
			auto_aim_ready = false;
			if (in.pad0.left || in.pad1.left) {
				paddle_x = static_cast<eng::s16>(paddle_x - 4);
			}
			if (in.pad0.right || in.pad1.right) {
				paddle_x = static_cast<eng::s16>(paddle_x + 4);
			}
			paddle_x = static_cast<eng::s16>(paddle_x + in.mouse.dx);
		}
		paddle_x = eng::util::clamp<eng::s16>(paddle_x, kLeftWall, max_x);

		if (pause > 0) {
			--pause;
		}
		if (powerup_active) {
			pu_y += 24; // 1,5 px/frame en 1/16 px
			const eng::s16 py = static_cast<eng::s16>(pu_y >> 4);
			const eng::s32 pw_now = static_cast<eng::s32>(paddle_width());
			if (py + 4 >= kPaddleY && py - 4 <= kPaddleY + kPaddleH &&
			    pu_x + 6 >= paddle_x && pu_x - 6 <= static_cast<eng::s32>(paddle_x) + pw_now) {
				powerup_active = false;
				power_timer = kPowerFrames;
				if (state != nullptr) {
					state->score += 100u;
					update_record(app);
				}
				hud_dirty = true;
				const eng::s16 new_max = static_cast<eng::s16>(kRightWall - paddle_width());
				if (paddle_x > new_max) {
					paddle_x = new_max;
				}
				(void)app.play_sfx("powerup_sfx");
			} else if (py > 252) {
				powerup_active = false;
			}
		}

		if (attached) {
			sync_ball_to_paddle();
			if (pause == 0 && (fire || (auto_mode && (ticks % 20u) == 0u))) {
				launch();
			}
		} else {
			// Cuatro subpasos por frame, recalculando el delta con la velocidad viva: tras un
			// rebote en muro/ladrillo los subpasos restantes deben viajar en el sentido nuevo.
			// Si se precalculan `sx/lx` una vez, los subpasos posteriores al rebote vuelven a
			// empujar la bola contra el muro y la dejan pegada o con el signo invertido.
			for (eng::u8 i = 0u; i < 4u; ++i) {
				const eng::s32 qx = ball_vx / 4;
				const eng::s32 qy = ball_vy / 4;
				const eng::s32 dx = i == 3u ? ball_vx - 3 * qx : qx;
				const eng::s32 dy = i == 3u ? ball_vy - 3 * qy : qy;
				if (step_ball(app, dx, dy)) {
					break;
				}
			}
			if (attached) {
				return;
			}
			if (bricks_left == 0u) {
				if (level < 2u) {
					start_level(static_cast<eng::u8>(level + 1u));
					return;
				}
				if (over != nullptr) {
					over->victory = true;
					(void)app.set_scene(*over);
				}
				return;
			}
		}
		++ticks;
	}

	void draw_background(eng::Screen& s) {
		(void)s.clear_box(eng::Box {0, 0, kWidth, kHeight});
		(void)s.fill_box(eng::Box {0, 16, kWidth, 8u}, 1u);
		(void)s.fill_box(eng::Box {0, 15, kWidth, 1u}, 10u);
		(void)s.fill_box(eng::Box {0, 17, 12u, 239u}, 8u);
		(void)s.fill_box(eng::Box {308, 17, 12u, 239u}, 8u);
		(void)s.fill_box(eng::Box {11, 17, 1u, 239u}, 9u);
		(void)s.fill_box(eng::Box {308, 17, 1u, 239u}, 9u);
	}

	void draw_brick_rows(eng::Screen& s, eng::u8 r0, eng::u8 r1) {
		if (!bricks_sprite.valid()) {
			return;
		}
		for (eng::u8 r = r0; r < r1; ++r) {
			for (eng::u8 c = 0u; c < kCols; ++c) {
				const eng::u8 id = cells[r * kCols + c];
				if (id == 0u) {
					continue;
				}
				(void)s.sprite(bricks_sprite,
					       static_cast<eng::s16>(kFieldX + static_cast<eng::s16>(c) * kCell),
					       static_cast<eng::s16>(kFieldY + static_cast<eng::s16>(r) * kCell), id);
			}
		}
	}

	void draw_hud(eng::Screen& s) {
		const eng::u32 score = state != nullptr ? state->score : 0u;
		const eng::u8 lives = state != nullptr ? state->lives : 0u;
		if (score != hud_score) {
			if (hud_score == ~0u) {
				draw_number6(s, digits, 64, 4, score);
			} else {
				eng::u32 a = hud_score;
				eng::u32 b = score;
				for (eng::u8 i = 0u; i < 6u; ++i) {
					const eng::u8 da = static_cast<eng::u8>(a % 10u);
					const eng::u8 db = static_cast<eng::u8>(b % 10u);
					if (da != db) {
						draw_digit(s, digits, static_cast<eng::s16>(104 - static_cast<eng::s16>(i) * 8), 4, db);
					}
					a /= 10u;
					b /= 10u;
				}
			}
			hud_score = score;
		}
		if (level != hud_level) {
			draw_digit(s, digits, 184, 4, static_cast<eng::u8>(level + 1u));
			hud_level = level;
		}
		if (lives != hud_lives) {
			draw_digit(s, digits, 288, 4, lives);
			hud_lives = lives;
		}
	}

	// Restaura un rectángulo del área de juego al color de fondo (0) y redibuja los ladrillos
	// que lo solapen (los sprites móviles llevan márgenes transparentes que no deben tocar muros).
	void restore_rect(eng::Screen& s, eng::s16 x, eng::s16 y, eng::s16 w, eng::s16 h) {
		eng::s32 x0 = x;
		eng::s32 y0 = y;
		eng::s32 x1 = static_cast<eng::s32>(x) + w;
		eng::s32 y1 = static_cast<eng::s32>(y) + h;
		if (x0 < kLeftWall) x0 = kLeftWall;
		if (y0 < kTopWall) y0 = kTopWall;
		if (x1 > kRightWall) x1 = kRightWall;
		if (y1 > kHeight) y1 = kHeight;
		if (x1 <= x0 || y1 <= y0) {
			return;
		}
		(void)s.clear_box(eng::Box {static_cast<eng::s16>(x0), static_cast<eng::s16>(y0),
					    static_cast<eng::u16>(x1 - x0), static_cast<eng::u16>(y1 - y0)});
		if (!bricks_sprite.valid() || x1 <= kFieldX || x0 >= kFieldX + kCols * kCell ||
		    y1 <= kFieldY || y0 >= kFieldY + kRows * kCell) {
			return;
		}
		eng::s32 c0 = (x0 - kFieldX) >> 4;
		eng::s32 c1 = (x1 - 1 - kFieldX) >> 4;
		eng::s32 r0 = (y0 - kFieldY) >> 4;
		eng::s32 r1 = (y1 - 1 - kFieldY) >> 4;
		if (c0 < 0) c0 = 0;
		if (r0 < 0) r0 = 0;
		if (c1 > static_cast<eng::s32>(kCols) - 1) c1 = kCols - 1;
		if (r1 > static_cast<eng::s32>(kRows) - 1) r1 = kRows - 1;
		for (eng::s32 r = r0; r <= r1; ++r) {
			for (eng::s32 c = c0; c <= c1; ++c) {
				const eng::u8 id = cells[r * kCols + c];
				if (id != 0u) {
					(void)s.sprite(bricks_sprite, static_cast<eng::s16>(kFieldX + c * kCell),
						       static_cast<eng::s16>(kFieldY + r * kCell), id);
				}
			}
		}
	}

	void draw_paddle(eng::Screen& s, eng::s16 pw) {
		const eng::Sprite& ps = pw == kPaddleWideW ? wide_sprite : paddle_sprite;
		if (ps.valid()) {
			(void)s.sprite(ps, paddle_x, kPaddleY, 0u);
		}
	}

	void render(auto& app) {
		auto s = app.screen();
		if (phase < 4u) {
			// Arranque/transición de nivel repartido en frames de ≤ ~45 jobs (cada frame
			// entra en el presupuesto de 50 Hz; no hay picos de 2 campos al entrar).
			if (phase == 0u) {
				draw_background(s);
			} else if (phase == 1u) {
				draw_brick_rows(s, 0u, 5u);
			} else if (phase == 2u) {
				draw_brick_rows(s, 5u, kRows);
				const eng::s16 pw = paddle_width();
				draw_paddle(s, pw);
				prev_paddle_x = paddle_x;
				prev_paddle_w = pw;
				if (ball_sprite.valid()) {
					const eng::s16 bx = static_cast<eng::s16>((ball_x >> 4) - kBallDraw);
					const eng::s16 by = static_cast<eng::s16>((ball_y >> 4) - kBallDraw);
					(void)s.sprite(ball_sprite, bx, by, 0u);
					prev_ball_x = bx;
					prev_ball_y = by;
					prev_ball_frame = 0u;
					ball_drawn = true;
				}
				pu_drawn = false;
			} else {
				if (hud_labels.valid()) {
					(void)s.sprite(hud_labels, 0, 4, 0u);
				}
				draw_hud(s);
				hud_dirty = false;
			}
			++phase;
			app.present();
			return;
		}

		// Fase dinámica: (1) celdas de ladrillo cambiadas.
		for (eng::u8 i = 0u; i < dirty_count; ++i) {
			const eng::s16 x = static_cast<eng::s16>(kFieldX + static_cast<eng::s16>(dirty_col[i]) * kCell);
			const eng::s16 y = static_cast<eng::s16>(kFieldY + static_cast<eng::s16>(dirty_row[i]) * kCell);
			(void)s.clear_box(eng::Box {x, y, static_cast<eng::u16>(kCell), static_cast<eng::u16>(kCell)});
			const eng::u8 id = cells[dirty_row[i] * kCols + dirty_col[i]];
			if (id != 0u && bricks_sprite.valid()) {
				(void)s.sprite(bricks_sprite, x, y, id);
			}
		}
		dirty_count = 0u;

		// (2) estado nuevo de los objetos dinámicos y qué cambió.
		const eng::s16 pw = paddle_width();
		const bool paddle_moved = paddle_x != prev_paddle_x || pw != prev_paddle_w;
		const eng::s16 bx = static_cast<eng::s16>((ball_x >> 4) - kBallDraw);
		const eng::s16 by = static_cast<eng::s16>((ball_y >> 4) - kBallDraw);
		const eng::u8 bframe = attached ? 0u : static_cast<eng::u8>((ticks >> 2u) & 1u);
		const bool ball_ok = ball_sprite.valid();
		const bool ball_changed = ball_ok &&
					  (!ball_drawn || bx != prev_ball_x || by != prev_ball_y ||
					   bframe != prev_ball_frame);
		const eng::s16 px = static_cast<eng::s16>(pu_x - kBallDraw);
		const eng::s16 py = static_cast<eng::s16>((pu_y >> 4) - kBallDraw);
		const eng::u8 pframe = static_cast<eng::u8>((ticks >> 3u) & 1u);
		const bool pu_ok = powerup_active && powerup_sprite.valid();
		const bool pu_changed = pu_ok && (!pu_drawn || px != prev_pu_x || py != prev_pu_y ||
						  pframe != prev_pu_frame);

		// (3) restaurar posiciones anteriores de lo que cambia o desaparece. Si una caja de
		// restauración solapa la pala, se vuelve a pintar al final (un rebote/recogida no puede
		// dejar un muesca en la pala).
		bool paddle_dirty = false;
		const auto hits_paddle = [&](eng::s16 rx, eng::s16 ry, eng::s16 rw, eng::s16 rh) {
			return rx < static_cast<eng::s16>(paddle_x + pw) && static_cast<eng::s16>(rx + rw) > paddle_x &&
			       ry < static_cast<eng::s16>(kPaddleY + kPaddleH) && static_cast<eng::s16>(ry + rh) > kPaddleY;
		};
		if (paddle_moved) {
			restore_rect(s, prev_paddle_x, kPaddleY, prev_paddle_w, kPaddleH);
		}
		if (ball_changed && ball_drawn) {
			// Solo el núcleo visible 8x8 de la bola (los márgenes 16x16 del sprite son transparentes).
			const eng::s16 x0 = static_cast<eng::s16>(prev_ball_x + kBallDraw - kBallHalf);
			const eng::s16 y0 = static_cast<eng::s16>(prev_ball_y + kBallDraw - kBallHalf);
			const eng::s16 x1 = static_cast<eng::s16>(x0 + kBallHalf * 2);
			const eng::s16 y1 = static_cast<eng::s16>(y0 + kBallHalf * 2);
			bool covered = bricks_sprite.valid() && x0 >= kFieldX &&
				       x1 <= kFieldX + kCols * kCell && y0 >= kFieldY &&
				       y1 <= kFieldY + kRows * kCell;
			eng::s32 c0 = 0;
			eng::s32 c1 = -1;
			eng::s32 r0 = 0;
			eng::s32 r1 = -1;
			if (covered) {
				c0 = (x0 - kFieldX) >> 4;
				c1 = (x1 - 1 - kFieldX) >> 4;
				r0 = (y0 - kFieldY) >> 4;
				r1 = (y1 - 1 - kFieldY) >> 4;
				for (eng::s32 r = r0; r <= r1 && covered; ++r) {
					for (eng::s32 c = c0; c <= c1 && covered; ++c) {
						if (cells[r * kCols + c] == 0u) {
							covered = false;
						}
					}
				}
			}
			if (covered) {
				// Toda la caja de la bola está sobre ladrillos vivos: redibujar esos ladrillos
				// (su cookie-cut opaco cubre los píxeles de la bola) sin clear por planos.
				for (eng::s32 r = r0; r <= r1; ++r) {
					for (eng::s32 c = c0; c <= c1; ++c) {
						const eng::u8 id = cells[r * kCols + c];
						(void)s.sprite(bricks_sprite, static_cast<eng::s16>(kFieldX + c * kCell),
							       static_cast<eng::s16>(kFieldY + r * kCell), id);
					}
				}
			} else {
				if (hits_paddle(x0, y0, static_cast<eng::s16>(kBallHalf * 2),
						static_cast<eng::s16>(kBallHalf * 2))) {
					paddle_dirty = true;
				}
				restore_rect(s, x0, y0, static_cast<eng::s16>(kBallHalf * 2),
					     static_cast<eng::s16>(kBallHalf * 2));
			}
		}
		if (pu_drawn && !pu_ok) {
			const eng::s16 ux = static_cast<eng::s16>(prev_pu_x + 2);
			const eng::s16 uy = static_cast<eng::s16>(prev_pu_y + 4);
			if (hits_paddle(ux, uy, 12, 8)) {
				paddle_dirty = true;
			}
			restore_rect(s, ux, uy, 12, 8);
			pu_drawn = false;
		} else if (pu_changed && pu_drawn) {
			const eng::s16 ux = static_cast<eng::s16>(prev_pu_x + 2);
			const eng::s16 uy = static_cast<eng::s16>(prev_pu_y + 4);
			if (hits_paddle(ux, uy, 12, 8)) {
				paddle_dirty = true;
			}
			restore_rect(s, ux, uy, 12, 8);
		}

		// (4) dibujar lo que cambió.
		if (pu_changed) {
			(void)s.sprite(powerup_sprite, px, py, pframe);
			prev_pu_x = px;
			prev_pu_y = py;
			prev_pu_frame = pframe;
			pu_drawn = true;
		}
		if (ball_changed) {
			(void)s.sprite(ball_sprite, bx, by, bframe);
			prev_ball_x = bx;
			prev_ball_y = by;
			prev_ball_frame = bframe;
			ball_drawn = true;
		}
		if (paddle_moved || paddle_dirty) {
			draw_paddle(s, pw);
			prev_paddle_x = paddle_x;
			prev_paddle_w = pw;
		}

		if (hud_dirty) {
			draw_hud(s);
			hud_dirty = false;
		}
		app.present();
	}
};

