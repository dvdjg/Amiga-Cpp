#!/usr/bin/env bash
# L1-011: run_stage_game en Amiga con prestart(auto&) y StageApp::save().
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
DEMO="tests/amiga/l1_backend/011_stage_save_prestart"
REPORT="$ROOT/out/run/011_stage_save_prestart/A500_debug/run-report.json"
WANT=0x7f

if [[ "${1:-}" != "--skip-build" ]]; then
	bash "$ROOT/tools/build/build-demo.sh" "$DEMO" --debug
fi
bash "$ROOT/tools/run/run-demo.sh" "$DEMO" --wait-ms 1000 \
	--screenshot "$ROOT/out/tmp/011_stage_save_prestart.png" >/dev/null

node - "$REPORT" "$WANT" <<'NODE'
const fs = require('node:fs');
const report = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const want = Number(process.argv[3]);
const status = report.finalSideChannel;
if (report.status !== 'ok' || status?.state !== 3 || status?.detail !== want) {
  console.error('[L1-011] FAIL: se esperaba READY/detail=0x7f (prestart+save, init, capa y superficie).');
  console.error(JSON.stringify({status: report.status, finalSideChannel: status}, null, 2));
  process.exit(1);
}
console.log('[L1-011] OK: run_stage_game con prestart+StageApp::save, erase y capa materializada (detail=0x7f).');
NODE
