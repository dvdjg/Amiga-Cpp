#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Prueba de extremo a extremo (opt-in, emulador) del compositor procedural:
# sustituye temporalmente el tema de 700_arkanoid por composiciones de
# `tools/audio/compose-mod.mjs`, compila, captura el audio real de WinUAE y lo
# contrasta con la partitura (analyze-audio.sh). Restaura el tema original al
# terminar, incluso si algo falla.
#
# Uso:
#   bash tools/audio/test-compose-emu.sh [--styles "nintendo reggae rock50 baroque classical"]
# Requisitos: WinUAE-DBG, Python con numpy+soundcard, puertos 2395/2455 o
# WINUAE_GDB_PORT/WINUAE_SIDE_CHANNEL_PORT.
# ---------------------------------------------------------------------------
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

STYLES="nintendo reggae rock50 baroque classical"
while [ "$#" -gt 0 ]; do
	case "$1" in
		--styles) STYLES="${2:-}"; shift 2 ;;
		-h|--help) sed -n '2,12p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
		*) echo "[compose-e2e] argumento desconocido: $1" >&2; exit 2 ;;
	esac
done

export WINUAE_GDB_PORT="${WINUAE_GDB_PORT:-2395}"
export WINUAE_SIDE_CHANNEL_PORT="${WINUAE_SIDE_CHANNEL_PORT:-2455}"

GEN="games/700_arkanoid/assets/gen-music.mjs"
BACKUP="out/tmp/compose-e2e-gen-music.mjs.bak"
mkdir -p out/tmp
cp "$GEN" "$BACKUP"

restore() {
	if [ -f "$BACKUP" ]; then
		cp "$BACKUP" "$GEN"
		rm -f "$BACKUP"
	fi
	bash tools/build/build-demo.sh games/700_arkanoid --config A500_release >/dev/null 2>&1 || true
}
trap restore EXIT INT TERM

cat >"$GEN" <<'EOF'
import * as fs from 'node:fs';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';
import { composeTrack } from '../../../tools/audio/compose/composer.mjs';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const num = (v) => (v === undefined || v === '' ? undefined : Number(v));
const r = composeTrack({
	style: process.env.COMPOSE_STYLE || 'nintendo',
	key: process.env.COMPOSE_KEY || 'Am',
	bpm: num(process.env.COMPOSE_BPM),
	meter: process.env.COMPOSE_METER || undefined,
	rhythm: process.env.COMPOSE_RHYTHM || 'auto',
	complexity: num(process.env.COMPOSE_COMPLEXITY),
	seed: num(process.env.COMPOSE_SEED) || 7,
});
const outMod = path.join(ROOT, 'out/assets/700_arkanoid/theme.mod');
const outScore = path.join(ROOT, 'out/assets/700_arkanoid/theme.score.json');
fs.mkdirSync(path.dirname(outMod), { recursive: true });
fs.writeFileSync(outMod, r.mod);
fs.writeFileSync(outScore, JSON.stringify(r.score, null, 2) + '\n');
console.log(`[700_arkanoid] tema de prueba compose-e2e (${process.env.COMPOSE_STYLE || 'nintendo'})`);
EOF

FAILED=0
for style in $STYLES; do
	case "$style" in
		nintendo) key="Am"; meter="4/4"; rhythm="syncopated" ;;
		reggae) key="C"; meter="4/4"; rhythm="offbeat" ;;
		rock50) key="E"; meter="4/4"; rhythm="shuffle" ;;
		baroque) key="Dm"; meter="4/4"; rhythm="straight" ;;
		classical) key="C"; meter="3/4"; rhythm="straight" ;;
		andalusian) key="Am"; meter="4/4"; rhythm="syncopated" ;;
		chinese) key="D"; meter="4/4"; rhythm="straight" ;;
		german_folk) key="C"; meter="3/4"; rhythm="straight" ;;
		american_folk) key="G"; meter="4/4"; rhythm="straight" ;;
		*) echo "[compose-e2e] estilo no soportado: $style" >&2; FAILED=$((FAILED + 1)); continue ;;
	esac
	export COMPOSE_STYLE="$style" COMPOSE_KEY="$key" COMPOSE_METER="$meter" COMPOSE_RHYTHM="$rhythm" COMPOSE_SEED=7
	LOG="out/tmp/compose-e2e-${style}.log"
	echo "[compose-e2e] $style ($key, $meter, $rhythm): build + captura..."
	if ! bash tools/build/build-demo.sh games/700_arkanoid --config A500_release >"out/tmp/compose-e2e-${style}.build.log" 2>&1; then
		echo "[compose-e2e] $style FAIL (build; ver out/tmp/compose-e2e-${style}.build.log)" >&2
		FAILED=$((FAILED + 1))
		continue
	fi
	bash games/700_arkanoid/analyze-audio.sh --no-build --seconds 32 >"$LOG" 2>&1
	rc=$?
	summary="$(python -c "
import json,sys
j=json.load(open('out/tmp/700_arkanoid/audio-gate.json',encoding='utf-8'))
s=j.get('score') or {}; b=j.get('basic') or {}; t=j.get('tonal') or {}
print(f\"ok={s.get('ok')} pitch={s.get('pitchRate')} drums={s.get('drumGridRate')} key={t.get('key')} diatonic={t.get('diatonicFit')} tuning={t.get('tuningCents')} peak={b.get('peak')} dropouts={b.get('interiorDropoutsS')}\")
" 2>/dev/null || echo "sin informe")"
	if [ "$rc" -eq 0 ] && echo "$summary" | grep -q "ok=True"; then
		echo "[compose-e2e] $style PASS: $summary"
	else
		echo "[compose-e2e] $style FAIL (rc=$rc): $summary (ver $LOG)" >&2
		FAILED=$((FAILED + 1))
	fi
done

if [ "$FAILED" -ne 0 ]; then
	echo "[compose-e2e] $FAILED estilo(s) fallan" >&2
	exit 1
fi
echo "[compose-e2e] OK ($STYLES)"
