// Test HOST-368: eng::graphics::IntentQueue — cola de intencion **no bloqueante** con
// **completacion**. Declarar una intencion solo ENCOLA (no ejecuta, no bloquea); `flush()` avanza
// sin esperar; `wait(ticket)` es el UNICO bloqueo; y al ejecutarse cada peticion se AVISA por la
// politica `Done` (en el engine real, un `Msg` IntentDone). Ver INTENT_PLANNER.md.
//
//   CXX=<g++> bash tools/run-host-tests.sh tests/host/graphics/368_intent_queue

#include <eng/graphics/intent_queue.hpp>
#include <eng/field/contiguous_playfield.hpp>
#include <eng/scene/layer.hpp>

#include <cstdio>

using eng::graphics::DrawIntent;
using eng::graphics::DrawKind;
using eng::graphics::DrawQueue;
using eng::Ticket;

namespace {
int g_fail = 0;
void check(bool ok, const char* m) {
	if (!ok) {
		std::printf("[FAIL] %s\n", m);
		++g_fail;
	}
}

/// Via de doble: siempre lista; cuenta ejecuciones y recuerda el ultimo tipo.
struct FakeExec {
	int ran = 0;
	DrawKind last = DrawKind::Rect;
	bool ready() { return true; }
	void run(const DrawIntent& it) {
		++ran;
		last = it.kind;
	}
};

/// Aviso de completacion: **handle** al estado compartido (como un posteador que apunta al puerto).
/// No es un valor con estado propio porque el `Done` se copia en la cola: debe compartir el destino.
struct FakeDone {
	int* n = nullptr;
	Ticket* last = nullptr;
	void operator()(Ticket t) {
		*last = t;
		++*n;
	}
};

/// Via que **pide reintento** (devuelve `false`) hasta que se le habilita: valida que el frente
/// se queda pendiente sin marcar `Done` y sin bloquear `flush`.
struct RetryExec {
	int attempts = 0;
	bool allow = false;
	bool ready() { return true; }
	bool run(const DrawIntent&) {
		++attempts;
		return allow;
	}
};
} // namespace

int main() {
	std::printf("== HOST-368 intent_queue ==\n");

	FakeExec ex;
	int done_n = 0;
	Ticket done_last = 0;
	DrawQueue<4u, FakeExec, FakeDone> q;
	q.bind(ex);
	q.bind_done(FakeDone {&done_n, &done_last});

	// 1) Declarar NO ejecuta (no bloquea): solo encola y da un ticket.
	const Ticket t1 =
		q.enqueue(DrawIntent {DrawKind::Rect, 1, 2, 4u, 4u, 0, 0, 0u, 0u});
	const Ticket t2 = q.enqueue(DrawIntent {DrawKind::Line});
	check(!q.empty() && ex.ran == 0 && done_n == 0, "declarar no ejecuta (no bloquea)");
	check(t2 > t1, "los tickets son crecientes");

	// 2) flush avanza sin esperar: ejecuta en orden y avisa por cada peticion.
	q.flush();
	check(q.empty() && ex.ran == 2 && done_n == 2 && done_last == t2,
	      "flush ejecuta y avisa por ticket");

	// 3) wait(ticket) es el unico bloqueo y se cumple cuando su peticion se ejecuto.
	const Ticket t3 = q.enqueue(DrawIntent {DrawKind::Sprite, 0, 0, 0u, 0u, 0, 0, 0u, 3u});
	q.wait(t3);
	check(done_last == t3 && ex.ran == 3, "wait(t) espera a que t se ejecute");

	// 4) Capacidad y reintento: llenar la cola NO bloquea (ticket invalido) y un ejecutor que
	//    pide reintento deja el frente pendiente sin marcar Done.
	{
		RetryExec rex;
		int rdone = 0;
		Ticket rlast = 0;
		DrawQueue<4u, RetryExec, FakeDone> rq;
		rq.bind(rex);
		rq.bind_done(FakeDone {&rdone, &rlast});
		const Ticket a = rq.enqueue(DrawIntent {DrawKind::Rect});
		const Ticket b = rq.enqueue(DrawIntent {DrawKind::Rect});
		const Ticket c = rq.enqueue(DrawIntent {DrawKind::Rect});
		check(a != eng::kInvalidTicket && b != eng::kInvalidTicket && c != eng::kInvalidTicket,
		      "la cola admite N-1 peticiones");
		check(rq.capacity() == 3u && rq.pending() == 3u, "capacidad util y pendientes");
		const Ticket d = rq.enqueue(DrawIntent {DrawKind::Rect});
		check(d == eng::kInvalidTicket, "cola llena: enqueue rechaza sin bloquear");
		check(rq.pending() == 3u, "el rechazo no altera la cola");
		rq.flush();
		check(rex.attempts == 2 && rdone == 0 && rq.pending() == 3u,
		      "ejecutor que pide reintento: no marca Done y deja el frente");
		rex.allow = true;
		rq.flush();
		check(rdone == 3 && rq.pending() == 0u && rex.attempts == 5,
		      "al aceptar, drena en orden y avisa una vez por ticket");
		check(rlast == c, "la completacion conserva el ticket de la ultima peticion");
	}

	// 5) Receta precompilada (setup): el bucle la reproduce con trabajo minimo (encolar + flush).
	{
		eng::graphics::DrawRecipe<4u> recipe;
		recipe.add(DrawIntent {DrawKind::Rect, 0, 0, 8u, 8u, 0, 0, 1u, 0u});
		recipe.add(DrawIntent {DrawKind::Line, 0, 0, 0u, 0u, 9, 9, 2u, 0u});
		check(recipe.count() == 2u, "la receta guarda sus intenciones (setup)");

		FakeExec r2;
		int dn2 = 0;
		Ticket dl2 = 0;
		DrawQueue<4u, FakeExec, FakeDone> q2;
		q2.bind(r2);
		q2.bind_done(FakeDone {&dn2, &dl2});
		check(recipe.emit(q2) == 2u, "la receta encola sus dos intenciones");
		check(!q2.empty() && r2.ran == 0, "emit solo encola (no ejecuta)");
		q2.flush();
		check(r2.ran == 2 && dn2 == 2, "la receta se ejecuta en el frame");

		RetryExec r3;
		eng::graphics::DrawQueue<2u, RetryExec, eng::NoDone> q3;
		q3.bind(r3);
		check(recipe.emit(q3) == 1u && q3.pending() == 1u,
		      "la receta se detiene sin bloquear si la cola se llena");
	}

	// 6) DrawLayer (scene): setup (forma+posicion) + frame (mover) — emit solo toca lo dinamico.
	{
		eng::scene::DrawLayer<4u> layer;
		layer.add(DrawIntent {DrawKind::Sprite, 0, 0, 0u, 0u, 0, 0, 0u, 1u}, 10, 20);
		layer.add(DrawIntent {DrawKind::Sprite, 0, 0, 0u, 0u, 0, 0, 0u, 2u}, 30, 40);
		check(layer.count() == 2u, "la capa guarda sus objetos (setup)");

		layer.move(0u, 11, 21); // solo cambia lo dinamico del objeto 0

		// Una cola que captura las posiciones para comprobar que emit las aplica.
		struct Cap {
			eng::s16 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
			bool ready() { return true; }
			void run(const DrawIntent& it) {
				if (it.frame == 1u) {
					x0 = it.x;
					y0 = it.y;
				} else {
					x1 = it.x;
					y1 = it.y;
				}
			}
		};
		Cap cap;
		eng::graphics::DrawQueue<4u, Cap, eng::NoDone> lq;
		lq.bind(cap);
		check(layer.emit(lq) == 2u, "la capa encola sus dos objetos");
		lq.wait_all();
		check(cap.x0 == 11 && cap.y0 == 21 && cap.x1 == 30 && cap.y1 == 40,
		      "emit aplica el dato dinamico del frame (objeto movido + quieto)");
	}

	// 7) Intencion de dibujo (Sprite) -> plan: la ruta del PLANNER produce el mismo trabajo que el
	//    camino directo (`Sprite::draw`), sin coste anadido del bucle (recorrido + encolar).
	{
		using eng::graphics::BlitJobKind;
		using eng::graphics::Bob;
		using eng::graphics::BobDraw;
		using eng::graphics::BobLayout;
		using eng::graphics::FramePlan;
		using eng::graphics::Sprite;
		using eng::scene::DrawLayer;
		static eng::u16 sheet[64] {};
		Bob bob {};
		bob.sheet = eng::ChipView<eng::BobTag> {
			eng::Address<eng::MemoryKind::Chip>::from_storage(sheet), sizeof(sheet)};
		bob.width = 32u;
		bob.height = 16u;
		bob.planes = 1u;
		bob.frame_count = 1u;
		bob.sheet_row_bytes = 6u;
		bob.layout = BobLayout::Interleaved;
		bob.draw = BobDraw::Or;
		const Sprite sprite {bob};
		// Pantalla propia del BOB (32×16 + shift): 8 B/fila × 32 filas.
		static eng::u16 screen[256] {};
		const eng::graphics::BobTarget target = eng::graphics::make_bob_target(
			eng::ChipView<eng::PlaneTag> {
				eng::Address<eng::MemoryKind::Chip>::from_storage(screen),
				sizeof(screen)},
			8u, 32u, 1u, eng::graphics::PlaneLayout::Interleaved);

		DrawLayer<4u> layer;
		layer.add(DrawIntent {DrawKind::Sprite, 0, 0, 0u, 0u, 0, 0, 0u, 0u,
				      eng::graphics::BobDraw::Or, eng::graphics::BobErase::None, &sprite},
			  5, 2);

		FramePlan plan;
		eng::os::MsgPort<8u> port;
		// Planner vacio + bind: el patron de miembro persistente que usa la demo 086.
		eng::scene::DrawPlanner<4u, 8u> planner {};
		planner.bind(plan, target, port);
		check(planner.pending() == 0u && planner.empty(), "DrawPlanner vacio tras bind");
		check(planner.emit(layer) == 1u, "DrawPlanner encola la capa");
		planner.flush();
		check(planner.empty(), "DrawPlanner drena al plan sin bloquear");
		check(plan.blit_job_count() == 1u && plan.blit_job(0u).kind == BlitJobKind::OrBlob,
		      "la intencion de dibujo -> el mismo job en el plan que el camino directo");
		eng::os::Msg msg;
		check(port.pop(msg) && msg.type == eng::os::MsgType::IntentDone,
		      "DrawPlanner postea IntentDone al ejecutar");
	}

	// 8) Save-under por INTENCION: el ejecutor recuerda el rectangulo previo (por `id`) y emite
	//    restore(prev) + save(nuevo) + draw; el primer frame (sin prev) solo save + draw. Es la
	//    misma secuencia que el camino de actor (`BackgroundPolicy::SaveUnder`, HOST-072).
	{
		using eng::graphics::BlitJobKind;
		using eng::graphics::Bob;
		using eng::graphics::BobDraw;
		using eng::graphics::BobErase;
		using eng::graphics::BobLayout;
		using eng::graphics::FramePlan;
		using eng::graphics::Sprite;
		using eng::scene::DrawLayer;
		using eng::scene::SpritePlanExecutor;
		static eng::u16 sheet2[64] {};
		static eng::u16 save2[64] {};
		static eng::u8 screen2[4096] {};
		Bob bob {};
		bob.sheet = eng::ChipView<eng::BobTag> {
			eng::Address<eng::MemoryKind::Chip>::from_storage(sheet2), sizeof(sheet2)};
		bob.width = 32u;
		bob.height = 16u;
		bob.planes = 1u;
		bob.frame_count = 1u;
		bob.sheet_row_bytes = 6u;
		bob.layout = BobLayout::Planar;
		const Sprite sprite {bob};
		const eng::graphics::BobTarget target = eng::graphics::make_bob_target(
			eng::ChipView<eng::PlaneTag> {
				eng::Address<eng::MemoryKind::Chip>::from_storage(screen2),
				sizeof(screen2)},
			40u, 64u, 1u, BobLayout::Planar);

		DrawLayer<4u> layer;
		layer.add(DrawIntent {DrawKind::Sprite, 0, 0, 0u, 0u, 0, 0, 0u, 0u,
				      eng::graphics::BobDraw::Opaque, eng::graphics::BobErase::RestoreUnder,
				      &sprite},
			  5, 2);

		FramePlan plan;
		SpritePlanExecutor exec {plan, target,
					 eng::ChipView<eng::BobTag> {
						 eng::Address<eng::MemoryKind::Chip>::from_storage(save2),
						 sizeof(save2)},
					 3u, 16u};
		eng::graphics::DrawQueue<4u, SpritePlanExecutor, eng::NoDone> dq;
		dq.bind(exec);

		plan.clear();
		check(layer.emit(dq) == 1u, "la capa encola su sprite en cada frame");
		dq.wait_all();
		check(plan.blit_job_count() == 2u && plan.blit_job(0u).kind == BlitJobKind::CopyRect &&
			      plan.blit_job(1u).kind == BlitJobKind::OrBlob,
		      "save-under frame 1: guarda + dibuja");

		layer.move(0u, 7, 2);
		plan.clear();
		check(layer.emit(dq) == 1u, "la capa encola su sprite en cada frame");
		dq.wait_all();
		check(plan.blit_job_count() == 3u && plan.blit_job(0u).kind == BlitJobKind::RestoreRect &&
			      plan.blit_job(1u).kind == BlitJobKind::CopyRect &&
			      plan.blit_job(2u).kind == BlitJobKind::OrBlob,
		      "save-under frame 2: restaura prev + guarda nuevo + dibuja");
	}

	// 9) Primitivas de la capa A: Rect/Line via DrawPlanner -> DrawTarget (CPU), sin plan de
	//    blits y con completacion por evento. Valida que el vocabulario no solo encola.
	{
		using eng::graphics::BobTarget;
		using eng::graphics::FramePlan;
		using eng::playfield::ContiguousPlayfield;
		using eng::playfield::DrawTarget;
		using eng::playfield::Surface;
		using eng::playfield::SurfaceRect;
		using eng::scene::DrawLayer;
		alignas(2) static eng::u8 pixels[256] {};
		ContiguousPlayfield field;
		check(field.bind_raw(pixels, sizeof(pixels), 64u, 32u, 1u), "playfield CPU ligado");
		FramePlan plan;
		Surface surface {field, SurfaceRect {0, 0, 64, 32}};
		DrawTarget target {surface, {}, plan};
		BobTarget no_bob {};
		eng::os::MsgPort<8u> port;
		eng::scene::DrawPlanner<4u, 8u> planner {plan, no_bob, port};
		planner.bind_draw_target(target);

		DrawLayer<4u> layer;
		layer.add(DrawIntent {DrawKind::Rect, 0, 0, 16u, 8u, 0, 0, 1u, 0u}, 4, 4);
		layer.add(DrawIntent {DrawKind::Line, 0, 0, 0u, 0u, 31, 0, 1u, 0u}, 0, 0);
		DrawIntent text {};
		text.kind = DrawKind::Text;
		text.color = 1u;
		text.text = "A";
		layer.add(text, 0, 16);
		check(planner.emit(layer) == 3u, "DrawPlanner encola Rect+Line+Text");
		planner.flush();
		check(planner.empty(), "las primitivas se consumen en el DrawTarget");
		auto bit = [&](eng::u16 x, eng::u16 y) {
			const eng::u32 i = static_cast<eng::u32>(y) * 4u + (x >> 4u);
			const eng::u16 w = reinterpret_cast<const eng::u16*>(pixels)[i];
			return (w & static_cast<eng::u16>(0x8000u >> (x & 15u))) != 0u;
		};
		check(bit(4, 4) && bit(19, 11) && !bit(3, 4), "Rect relleno en el clip");
		check(bit(0, 0) && bit(31, 0), "Line trazada en el clip");
		eng::os::Msg m1;
		eng::os::Msg m2;
		eng::os::Msg m3;
		check(port.pop(m1) && port.pop(m2) && port.pop(m3) &&
			      m1.type == eng::os::MsgType::IntentDone &&
			      m2.type == eng::os::MsgType::IntentDone &&
			      m3.type == eng::os::MsgType::IntentDone,
		      "cada primitiva completada postea IntentDone");
	}

	if (g_fail != 0) {
		std::printf("%d fallo(s)\n", g_fail);
		return 1;
	}
	std::printf("OK: IntentQueue (no bloqueante + completacion) validado.\n");
	return 0;
}
