// ============================================================================
// Test HOST-525: FileBuffer (lectura asincrona a buffer fijo con vista tipada).
// ============================================================================
#include <cstdio>
#include <cstring>

#include <eng/core/types/domains.hpp>
#include <eng/res/file_buffer.hpp>

namespace {

const eng::u8* g_data = nullptr;
eng::u32 g_size = 0u;
eng::u32 g_cookie = 0u;
int g_fail = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("[FAIL] %s\n", what);
		++g_fail;
	}
}

} // namespace

namespace eng::os {
FileHandle file_open(const char* path, FileMode) {
	return (path != nullptr && std::strncmp(path, "mem://", 6) == 0) ? 1u : 0u;
}
void file_close(FileHandle) {}
eng::u32 file_size(FileHandle) { return g_size; }
bool file_read_async(FileHandle h, eng::Span<eng::u8> dst, eng::u32, const IoNotify& n) {
	if (h == 0u) return false;
	const eng::u32 count = g_size < dst.size() ? g_size : static_cast<eng::u32>(dst.size());
	for (eng::u32 i = 0u; i < count; ++i) dst[i] = g_data[i];
	g_cookie = n.cookie;
	return true;
}
} // namespace eng::os

int main() {
	std::printf("== HOST-525 file_buffer ==\n");
	eng::u8 bytes[64] {};
	for (eng::u8 i = 0u; i < sizeof(bytes); ++i) bytes[i] = static_cast<eng::u8>(i + 1u);
	g_data = bytes;
	g_size = 50u;

	eng::res::FileBuffer<64u> file;
	check(file.begin("mem://level.bundle"), "begin abre el fichero");
	check(file.pending() && !file.done() && file.bytes().empty(), "pendiente sin bytes");
	check(file.requested() == 50u && file.file_bytes() == 50u, "tamaños solicitados");

	eng::os::Msg foreign {};
	foreign.type = eng::os::MsgType::VBlank;
	check(!file.on_msg(foreign), "mensaje ajeno no completa");

	eng::os::Msg done {};
	done.type = eng::os::MsgType::FileDone;
	done.payload.file.cookie = g_cookie;
	done.payload.file.result = 50;
	check(file.on_msg(done), "FileDone completa el buffer");
	check(file.done() && !file.pending() && file.received() == 50u, "estado Done");
	const auto span = file.bytes();
	check(span.size() == 50u && span.data()[0] == 1u && span.data()[49] == 50u,
	      "bytes cargados correctos");
	const eng::ByteView<eng::PlaneTag> view = file.view<eng::PlaneTag>();
	check(view.size() == 50u && view.data() == span.data(), "vista tipada de dominio");
	file.reset();
	check(!file.done() && file.bytes().empty(), "reset invalida la vista");

	// Dos lectores concurrentes: cada FileBuffer tiene su id/cookie de E/S.
	g_size = 4u;
	eng::res::FileBuffer<8u> first(2u);
	eng::res::FileBuffer<8u> second(3u);
	check(first.begin("mem://a"), "primer lector abre");
	const eng::u32 cookie1 = g_cookie;
	check(second.begin("mem://b"), "segundo lector abre");
	const eng::u32 cookie2 = g_cookie;
	check(cookie1 != cookie2, "cookies distintos por instancia");
	eng::os::Msg m2 {};
	m2.type = eng::os::MsgType::FileDone;
	m2.payload.file.cookie = cookie2;
	m2.payload.file.result = 4;
	check(!first.on_msg(m2) && second.on_msg(m2), "cada lector solo acepta su cookie");
	eng::os::Msg m1 {};
	m1.type = eng::os::MsgType::FileDone;
	m1.payload.file.cookie = cookie1;
	m1.payload.file.result = 4;
	check(first.on_msg(m1) && first.done() && second.done(), "ambos lectores completan");

	// Fichero mayor que la capacidad: se lee lo que cabe y se informa del tamaño real.
	g_size = 200u;
	g_cookie = 0u;
	eng::res::FileBuffer<16u> small;
	check(small.begin("mem://big.bundle"), "begin fichero grande");
	check(small.requested() == 16u && small.file_bytes() == 200u, "petición truncada a capacidad");
	eng::os::Msg big_done {};
	big_done.type = eng::os::MsgType::FileDone;
	big_done.payload.file.cookie = g_cookie;
	big_done.payload.file.result = 16;
	check(small.on_msg(big_done) && small.done() && small.received() == 16u,
	      "lectura truncada válida");

	eng::res::FileBuffer<8u> missing;
	check(!missing.begin("otro"), "ruta inexistente falla");
	check(missing.failed() && !missing.done(), "estado Failed en ruta inexistente");

	if (g_fail != 0) {
		std::printf("%d fallo(s)\n", g_fail);
		return 1;
	}
	std::printf("OK: FileBuffer (async, truncado, reset y vista tipada) validado.\n");
	return 0;
}
