#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Prueba de compilacion C++23 ESTRICTA del subconjunto header-only del engine
# declarado en `header_only.json` (eng/core, eng/rpg, eng/ai, eng/sim, eng/adv
# y sus dependencias header-only). No usa el toolchain Amiga ni WinUAE.
#
# Comprueba:
#   1. El TU estricto `tests/host/core/544_cpp23_portability/src/main.cpp`
#      (incluye todas las cabeceras del subconjunto y ejercita runtime).
#   2. Un TU combinado con todas las cabeceras del manifiesto.
#   3. (Por defecto) Cada cabecera por separado, para detectar includes que no
#      son autocontenidos.
#
# Dialecto: `-std=c++23 -pedantic-errors` (no `gnu++23`) para detectar
# extensiones GNU/Clang sin guardar. Si `clang++` esta en PATH lo ejecuta tambien.
# El engine requiere C++23 (`if consteval`, `consteval`...): `-std=c++20` no es
# un objetivo soportado.
#
# Uso:
#   bash tools/check/cpp23-portability.sh            # GCC + Clang, por cabecera
#   bash tools/check/cpp23-portability.sh --quick    # sin barrido por cabecera
#   CXX=g++ bash tools/check/cpp23-portability.sh
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

QUICK=0
for arg in "$@"; do
	case "$arg" in
		--quick) QUICK=1 ;;
		*) echo "ERROR: argumento desconocido '$arg'" >&2; exit 2 ;;
	esac
done

if ! command -v node >/dev/null 2>&1; then
	echo "ERROR: se necesita node para leer header_only.json." >&2
	exit 1
fi

TMP="$ROOT/out/tmp/cpp23-portability"
rm -rf "$TMP"
mkdir -p "$TMP"

# Modulos + cabeceras sueltas del manifiesto.
mapfile -t MODULES < <(node -e "const m=require('./header_only.json'); for (const x of [...(m.modules||[]), ...(m.extra_headers||[])]) console.log(x);")
TU_SRC="$(node -e "const m=require('./header_only.json'); console.log(m.strict_tu || '')")"

: >"$TMP/headers.txt"
for mod in "${MODULES[@]}"; do
	if [ -d "$ROOT/engine/include/$mod" ]; then
		find "$ROOT/engine/include/$mod" -name '*.hpp' | sort >>"$TMP/headers.txt"
	elif [ -f "$ROOT/engine/include/$mod" ]; then
		echo "$ROOT/engine/include/$mod" >>"$TMP/headers.txt"
	else
		echo "ERROR: el manifiesto cita '$mod' y no existe." >&2
		exit 1
	fi
done
if [ ! -s "$TMP/headers.txt" ]; then
	echo "ERROR: el manifiesto no produce cabeceras." >&2
	exit 1
fi

# TU combinado con todas las cabeceras.
{
	while IFS= read -r h; do
		rel="${h#"$ROOT/engine/include/"}"
		echo "#include <$rel>"
	done <"$TMP/headers.txt"
	echo "int main(){return 0;}"
} >"$TMP/all_headers.cpp"

COMPILERS=()
CXX="${CXX:-g++}"
if command -v "$CXX" >/dev/null 2>&1; then
	COMPILERS+=("$CXX")
else
	echo "ERROR: no se encontro el compilador '$CXX'." >&2
	exit 1
fi
CLANG_CXX="${CLANGXX:-clang++}"
if [ "$CXX" != "$CLANG_CXX" ] && command -v "$CLANG_CXX" >/dev/null 2>&1; then
	COMPILERS+=("$CLANG_CXX")
fi

FLAGS=(-std=c++23 -pedantic-errors -I"$ROOT/engine/include" -Wall -Wextra -fsyntax-only)

for cxx in "${COMPILERS[@]}"; do
	echo "==> $cxx TU estricto: $TU_SRC"
	if [ -n "$TU_SRC" ]; then
		"$cxx" "${FLAGS[@]}" "$TU_SRC"
	fi
	echo "==> $cxx TU combinado: $(wc -l <"$TMP/headers.txt") cabeceras"
	"$cxx" "${FLAGS[@]}" "$TMP/all_headers.cpp"
done

if [ "$QUICK" -eq 0 ]; then
	cat >"$TMP/one.sh" <<'ONE_EOF'
#!/usr/bin/env bash
h="$1"
cc="$2"
out="$3"
rel="${h#*/engine/include/}"
src="$out/$(printf '%s' "$rel" | tr '/' '_').cpp"
printf '#include <%s>\nint main(){return 0;}\n' "$rel" >"$src"
if ! "$cc" -std=c++23 -pedantic-errors -Iengine/include -Wall -Wextra -fsyntax-only "$src" >"$src.log" 2>&1; then
	echo "FAIL [$cc] $rel"
	cat "$src.log"
	exit 1
fi
rm -f "$src" "$src.log"
ONE_EOF
	chmod +x "$TMP/one.sh"
	JOBS="$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)"
	for cxx in "${COMPILERS[@]}"; do
		echo "==> $cxx barrido por cabecera ($(wc -l <"$TMP/headers.txt") ficheros)"
		if ! xargs -P "$JOBS" -I{} "$TMP/one.sh" {} "$cxx" "$TMP" <"$TMP/headers.txt"; then
			echo "ERROR: alguna cabecera no compila por separado con $cxx." >&2
			exit 1
		fi
	done
fi

echo "[cpp23-portability] OK: subconjunto header-only compila en C++23 estricto (${COMPILERS[*]})."
