#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
DEMO="tests/amiga/l1_backend/009_shape_grid_cost"
REPORT="$ROOT/out/run/009_shape_grid_cost/A500_release/run-report.json"

if [[ "${1:-}" != "--skip-build" ]]; then
	bash "$ROOT/tools/build/build-demo.sh" "$DEMO" --release
fi
bash "$ROOT/tools/run/run-demo.sh" "$DEMO" --config A500_release --wait-ms 800 >/dev/null

node - "$REPORT" <<'NODE'
const fs = require('node:fs');
const report = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const detail = report.finalSideChannel?.detail ?? 0;
const grid = detail & 0xffff;
const linear = (detail >>> 16) & 0xffff;
if (report.status !== 'ok' || report.finalSideChannel?.state !== 3) {
  console.error('[L1-009] FAIL: la sonda no alcanzo READY.');
  process.exit(1);
}
if (grid === 0 || linear === 0 || grid >= linear) {
  console.error(`[L1-009] FAIL: grid=${grid} linear=${linear}`);
  process.exit(1);
}
console.log(`[L1-009] OK: ShapeGrid=${grid} ciclos/consulta, lineal=${linear} (${(linear / grid).toFixed(2)}x).`);
NODE
