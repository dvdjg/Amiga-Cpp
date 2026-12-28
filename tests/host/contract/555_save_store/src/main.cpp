// ============================================================================
// Test HOST-555: SaveStore D (cabecera, CRC, límites y App::save en host)
// ============================================================================
//
// Ejecucion:
//   bash tools/run-host-tests.sh tests/host/contract/555_save_store

#include <eng/api/game_api.hpp>

#include <cstdio>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		++failures;
		std::printf("FAIL: %s\n", what);
	}
}

/// Backend simulado mínimo con un único slot "score" para probar SaveStore aislado.
struct FakeBackend {
	eng::u8 raw[600] {};
	eng::u16 len = 0u;
	bool has = false;

	eng::s32 save_read(eng::util::StringView name, eng::Span<eng::u8> dst) noexcept {
		if (name != eng::util::StringView {"score"}) return -1;
		if (!has) return -1;
		if (dst.size() < len) return -3;
		for (eng::u16 i = 0u; i < len; ++i) dst[i] = raw[i];
		return len;
	}
	eng::s32 save_write(eng::util::StringView name, eng::Span<const eng::u8> src) noexcept {
		if (name != eng::util::StringView {"score"}) return -2;
		if (src.size() > sizeof(raw)) return -3;
		for (eng::usize i = 0u; i < src.size(); ++i) raw[i] = src[i];
		len = static_cast<eng::u16>(src.size());
		has = true;
		return static_cast<eng::s32>(src.size());
	}
	bool save_erase(eng::util::StringView name) noexcept {
		if (name != eng::util::StringView {"score"}) return false;
		has = false;
		len = 0u;
		return true;
	}
};

void test_store() {
	FakeBackend backend {};
	eng::SaveStore store = eng::make_save_store(backend);
	check(store.valid(), "SaveStore válido con backend");
	const eng::u8 payload[6] = {10u, 0u, 0u, 0u, 0x34u, 0x12u}; // p.ej. récord + versión
	eng::u8 out[16] {};

	check(store.read("score", eng::Span<eng::u8> {out, sizeof(out)}).status == eng::SaveStatus::Missing,
	      "slot inexistente -> Missing");
	const auto wr = store.write("score", eng::Span<const eng::u8> {payload, sizeof(payload)});
	check(wr.ok() && wr.bytes == sizeof(payload), "write Ok con bytes de payload");
	const auto rd = store.read("score", eng::Span<eng::u8> {out, sizeof(out)});
	check(rd.ok() && rd.bytes == sizeof(payload), "read Ok");
	bool same = true;
	for (eng::u8 i = 0u; i < sizeof(payload); ++i) same = same && out[i] == payload[i];
	check(same, "payload round-trip intacto");

	// Buffer de destino corto -> TooLarge sin entregar datos parciales.
	eng::u8 small[3] {};
	check(store.read("score", eng::Span<eng::u8> {small, sizeof(small)}).status == eng::SaveStatus::TooLarge,
	      "payload mayor que destino -> TooLarge");

	// Payload de escritura maior a kMaxBytes -> TooLarge.
	eng::u8 big[eng::SaveStore::kMaxBytes + 1u] {};
	check(store.write("score", eng::Span<const eng::u8> {big, sizeof(big)}).status == eng::SaveStatus::TooLarge,
	      "payload > kMaxBytes -> TooLarge");
	check(store.write("bad/name", eng::Span<const eng::u8> {payload, sizeof(payload)}).status == eng::SaveStatus::Invalid,
	      "nombre con '/' -> Invalid");
	eng::u8 longname[eng::SaveStore::kMaxName + 2u] {};
	for (auto& c : longname) c = 'a';
	check(store.write(eng::util::StringView {reinterpret_cast<const char*>(longname), eng::SaveStore::kMaxName + 1u},
			  eng::Span<const eng::u8> {payload, sizeof(payload)}).status == eng::SaveStatus::Invalid,
	      "nombre demasiado largo -> Invalid");

	// Corromper un byte del payload almacenado (checksum) -> Corrupt.
	check(backend.has && backend.len > 10u, "slot crudo almacenado");
	backend.raw[10] ^= 0x01u;
	check(store.read("score", eng::Span<eng::u8> {out, sizeof(out)}).status == eng::SaveStatus::Corrupt,
	      "payload alterado -> Corrupt");
	backend.raw[10] ^= 0x01u;
	backend.raw[0] = 'X';
	check(store.read("score", eng::Span<eng::u8> {out, sizeof(out)}).status == eng::SaveStatus::Corrupt,
	      "cabecera alterada -> Corrupt");
	backend.raw[0] = 'E';
	check(store.erase("score") && store.read("score", eng::Span<eng::u8> {out, sizeof(out)}).status == eng::SaveStatus::Missing,
	      "erase deja el slot inexistente");
}

struct SaveGame {
	bool roundtrip_ok = false;
	bool erase_ok = false;
	bool prestart_ok = false;
	bool stop_ok = false;
	int updates = 0;
	void prestart(auto& app) {
		const eng::u8 data[3] = {0x51u, 0x52u, 0x53u};
		auto& save = app.save();
		const bool wrote = save.write("boot", eng::Span<const eng::u8> {data, sizeof(data)}).ok();
		eng::u8 out[4] {};
		const auto r = save.read("boot", eng::Span<eng::u8> {out, sizeof(out)});
		prestart_ok = wrote && r.ok() && r.bytes == sizeof(data) && out[0] == 0x51u &&
			      out[1] == 0x52u && out[2] == 0x53u;
	}
	void init(auto& app) {
		const eng::u8 data[4] = {0x7du, 0x01u, 0x02u, 0x03u};
		auto& save = app.save();
		eng::u8 out[8] {};
		const auto boot = save.read("boot", eng::Span<eng::u8> {out, sizeof(out)});
		prestart_ok = prestart_ok && boot.ok() && boot.bytes == 3u && out[0] == 0x51u;
		roundtrip_ok = save.write("scores", eng::Span<const eng::u8> {data, sizeof(data)}).ok();
		const auto r = save.read("scores", eng::Span<eng::u8> {out, sizeof(out)});
		roundtrip_ok = roundtrip_ok && r.ok() && r.bytes == sizeof(data) && out[0] == 0x7du &&
			       out[3] == 0x03u;
		erase_ok = save.erase("scores") &&
			   save.read("scores", eng::Span<eng::u8> {out, sizeof(out)}).status == eng::SaveStatus::Missing;
	}
	void update(auto& app) {
		++updates;
		if (updates == 2) {
			app.request_stop();
			stop_ok = app.stop_requested();
		}
	}
};

} // namespace

int main() {
	test_store();
	SaveGame game {};
	eng::GameDisplay display {};
	eng::run_game(game, display);
	check(game.roundtrip_ok, "App::save() round-trip en host");
	check(game.erase_ok, "App::save() erase en host");
	check(game.prestart_ok, "run_game planar llama prestart y conserva el slot");
	check(game.updates == 2 && game.stop_ok, "run_game planar se detiene con App::request_stop()");
	if (failures == 0) {
		std::printf("OK: SaveStore round-trip, cabecera/CRC, límites, App::save() y prestart/stop planar en host\n");
	}
	return failures == 0 ? 0 : 1;
}
