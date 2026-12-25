// ============================================================================
// Test HOST-540: gates de contrato API v1 (H2, R0).
// ============================================================================
//
// Envoltorio host mínimo: localiza la raíz del repo y ejecuta el runner Node
// `tests/host/contract/run-contract-gates.mjs`, que prueba el clasificador fps
// estable compartido (fixtures PASS/FAIL), el autotest del runner de contrato
// con fixtures y, cuando H0/H1 los han creado, `tools/check/api-contract.*`
// sobre `games/700_arkanoid/src` y la compilación de `tests/contract/api_v1`.
//
//   bash tools/run-host-tests.sh tests/host/contract/540_api_v1_contract_gates
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace {

std::filesystem::path find_root() {
	namespace fs = std::filesystem;
	fs::path p = fs::path(__FILE__).parent_path();
	for (int i = 0; i < 12 && !p.empty(); ++i) {
		if (fs::exists(p / "tools/run-host-tests.sh")) return p;
		const fs::path parent = p.parent_path();
		if (parent == p) break;
		p = parent;
	}
	fs::path c = fs::current_path();
	for (int i = 0; i < 12 && !c.empty(); ++i) {
		if (fs::exists(c / "tools/run-host-tests.sh")) return c;
		const fs::path parent = c.parent_path();
		if (parent == c) break;
		c = parent;
	}
	return {};
}

} // namespace

int main() {
	const std::filesystem::path root = find_root();
	if (root.empty()) {
		std::printf("HOST-540: no se encontró la raíz del repo (tools/run-host-tests.sh)\n");
		return 2;
	}
	const std::filesystem::path runner = root / "tests/host/contract/run-contract-gates.mjs";
	if (!std::filesystem::exists(runner)) {
		std::printf("HOST-540: falta %s\n", runner.string().c_str());
		return 2;
	}
	const std::string cmd = "node \"" + runner.string() + "\"";
	const int raw = std::system(cmd.c_str());
	if (raw == -1) {
		std::printf("HOST-540: no se pudo lanzar node (%s)\n", cmd.c_str());
		return 2;
	}
#ifdef _WIN32
	const int code = raw;
#else
	const int code = (raw >> 8) & 0xff;
#endif
	if (code != 0) {
		std::printf("HOST-540: falló el runner de contract gates (exit %d)\n", code);
		return code == 0 ? 1 : code;
	}
	std::printf("HOST-540: contract gates OK\n");
	return 0;
}
