#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Gate de calidad para juegos D nuevos (701, 702, ...):
#   - documentacion: README, VALIDATION con "## Presupuesto", INTENT, VISION,
#     vision-dynamics.json, quality.json;
#   - build release fresco;
#   - api-contract del juego;
#   - analyze-fps 60 s: PASS y TODAS las ventanas del nucleo >= umbral (6/6);
#   - captura LIVE por canal lateral (sin fallback de monitor GDB), frames no vacios;
#   - motion-audit --ollama --require-vlm PASS;
#   - vision-final canonico (VISION.md) PASS;
#   - scene-regions si el juego declara vision-regions.json.
#
# Uso: bash tools/check/game-quality-gate.sh <games/NNN_nombre> [--config A500_release]
#          [--no-build] [--duration-ms N] [--skip-vlm]
# ---------------------------------------------------------------------------
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

TARGET="${1:-}"
if [ -z "$TARGET" ] || [[ "$TARGET" == --* ]]; then
	echo "Uso: bash tools/check/game-quality-gate.sh <juego> [--config A500_release] [--no-build] [--duration-ms N] [--skip-vlm]" >&2
	exit 2
fi
shift
CONFIG="A500_release"
BUILD=1
DURATION_MS=""
SKIP_VLM=0
while [ "$#" -gt 0 ]; do
	case "$1" in
		--config) CONFIG="${2:-A500_release}"; shift 2 ;;
		--no-build) BUILD=0; shift ;;
		--duration-ms) DURATION_MS="${2:-}"; shift 2 ;;
		--skip-vlm) SKIP_VLM=1; shift ;;
		*) echo "[quality] argumento desconocido: $1" >&2; exit 2 ;;
	esac
done

TARGET="${TARGET%/}"
if [ ! -d "$ROOT/$TARGET/src" ]; then echo "[quality] no existe $TARGET/src" >&2; exit 2; fi
DEMO_ID="$(basename "$TARGET")"
QJSON="$TARGET/quality.json"
MISSING=()
for f in README.md VALIDATION.md src/INTENT.md vision-dynamics.json quality.json; do
	[ -f "$ROOT/$TARGET/$f" ] || MISSING+=("$TARGET/$f")
done
if [ "${#MISSING[@]}" -gt 0 ]; then
	echo "[quality] faltan ficheros: ${MISSING[*]}" >&2
	exit 1
fi
grep -q '^## Presupuesto' "$ROOT/$TARGET/VALIDATION.md" || {
	echo "[quality] VALIDATION.md sin seccion '## Presupuesto'" >&2; exit 1;
}
for word in Chip DMA jobs ciclos; do
	grep -qi "$word" "$ROOT/$TARGET/VALIDATION.md" || {
		echo "[quality] VALIDATION.md no documenta '$word' en el presupuesto" >&2; exit 1;
	}
done
if [ -z "$DURATION_MS" ]; then
	DURATION_MS="$(node -e "const q=JSON.parse(require('fs').readFileSync(process.argv[1],'utf8')); process.stdout.write(String(q.fps?.duration_ms ?? 60000));" "$ROOT/$QJSON")"
fi
SETTLE_MS="$(node -e "const q=JSON.parse(require('fs').readFileSync(process.argv[1],'utf8')); process.stdout.write(String(q.capture?.settle_ms ?? 3000));" "$ROOT/$QJSON")"
INTERVAL_MS="$(node -e "const q=JSON.parse(require('fs').readFileSync(process.argv[1],'utf8')); process.stdout.write(String(q.capture?.interval_ms ?? 120));" "$ROOT/$QJSON")"
FRAMES="$(node -e "const q=JSON.parse(require('fs').readFileSync(process.argv[1],'utf8')); process.stdout.write(String(q.capture?.frames ?? 6));" "$ROOT/$QJSON")"

echo "[quality] $TARGET config=$CONFIG fps=${DURATION_MS}ms capture=${FRAMES}x${INTERVAL_MS}ms"
if [ "$BUILD" -eq 1 ]; then
	bash "$ROOT/tools/build/build-demo.sh" "$TARGET" --release >/dev/null
fi
node "$ROOT/tools/check/api-contract.mjs" "$ROOT/$TARGET/src" >/dev/null

# Preparar runner.uae/run-report.json con el exe fresco (necesario para live-capture y fps).
bash "$ROOT/tools/run/run-demo.sh" "$TARGET" --config "$CONFIG" --wait-ms 1200 \
	--settle-ms 200 --screenshot out/tmp/quality_prepare.png >/dev/null

FPS_LOG="out/tmp/quality-fps-$DEMO_ID.log"
set +e
bash "$ROOT/games/700_arkanoid/analyze-fps.sh" "$TARGET" "$CONFIG" --no-build \
	--duration-ms "$DURATION_MS" --json >"$FPS_LOG" 2>&1
FPS_RC=$?
set -e
tail -1 "$FPS_LOG" > "out/tmp/quality-fps-$DEMO_ID.json"
node - "$ROOT/out/tmp/quality-fps-$DEMO_ID.json" "$FPS_RC" <<'NODE'
const fs = require('fs');
const cls = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const rc = parseInt(process.argv[3], 10);
const problems = [];
if (!cls.pass) problems.push('analyze-fps FAIL: ' + (cls.reasons || []).join('; '));
if (rc !== 0 && cls.pass) problems.push(`analyze-fps rc=${rc}`);
if (cls.windowCount < 6) problems.push(`ventanas nucleo ${cls.windowCount} < 6`);
if (cls.windowPassCount !== cls.windowCount) problems.push(`ventanas ${cls.windowPassCount}/${cls.windowCount} (se exige 6/6)`);
if (cls.stable !== true) problems.push('stable!=true');
if (problems.length) { console.error('[quality] FPS: ' + problems.join(' | ')); process.exit(1); }
console.log(`[quality] FPS PASS: mediana=${cls.medianFps.toFixed(2)} ventanas=${cls.windowPassCount}/${cls.windowCount} dispersion=${cls.spread.toFixed(2)}`);
NODE

SEQ_DIR="out/run/$DEMO_ID/$CONFIG/live_sequence"
node "$ROOT/tools/run/live-capture.mjs" "$TARGET" --config "$CONFIG" --out "$SEQ_DIR" \
	--wait-ms 1200 --settle-ms "$SETTLE_MS" --frames "$FRAMES" --interval-ms "$INTERVAL_MS" --no-prepare

if [ "$SKIP_VLM" -eq 1 ]; then
	node "$ROOT/tools/analyze/motion-audit.mjs" "$SEQ_DIR" --spec "$ROOT/$TARGET/vision-dynamics.json" \
		--out-dir "$SEQ_DIR"
else
	node "$ROOT/tools/analyze/motion-audit.mjs" "$SEQ_DIR" --spec "$ROOT/$TARGET/vision-dynamics.json" \
		--out-dir "$SEQ_DIR" --ollama --require-vlm
fi
if [ "$SKIP_VLM" -eq 1 ]; then
	echo "[quality] (sin VLM: no se regenera VISION.md)"
else
	node "$ROOT/tools/analyze/vision-final.mjs" "$DEMO_ID" "$SEQ_DIR" \
		--demo-dir "$ROOT/$TARGET" --frames "$FRAMES" >/dev/null
	[ -s "$ROOT/$TARGET/src/VISION.md" ] || { echo "[quality] falta $TARGET/src/VISION.md" >&2; exit 1; }
fi
if [ -f "$ROOT/$TARGET/vision-regions.json" ]; then
	node "$ROOT/tools/analyze/scene-regions.mjs" "$SEQ_DIR" --spec "$ROOT/$TARGET/vision-regions.json" >/dev/null
fi

node - "$ROOT/out/tmp/quality-fps-$DEMO_ID.json" "$ROOT/$TARGET/quality.json" <<'NODE'
const fs = require('fs');
const cls = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const q = JSON.parse(fs.readFileSync(process.argv[3], 'utf8'));
console.log(JSON.stringify({ target: q.name || null, fps: cls, capture: q.capture, ok: true }, null, 2));
NODE
echo "[quality] PASS $TARGET (fps 60s 6/6, live capture, motion/VLM, VISION)"
