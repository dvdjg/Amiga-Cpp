// Lógica compartida de clasificación de la medida estable de fps (H2, R0).
// La usan `analyze-fps.mjs`/`analyze-fps.sh` (juego 700 y consumidores) y el test host
// `tests/host/contract/540_api_v1_contract_gates`, de modo que el criterio no se duplica.
//
// Criterio "49 fps PASS estable" (mediana + ventanas + dispersión), alineado con
// `tools/debug/measure-fps.mjs`:
//   - Se descartan las dos primeras sub-ventanas como arranque (measure-fps usa `samples.slice(2)`
//     para la mediana y la cuantización); la mediana es `sorted[len >> 1]` sobre ese núcleo.
//   - Mediana >= 49,0 fps (umbral configurable).
//   - Al menos el 60 % de las sub-ventanas del núcleo debe alcanzar el umbral (ventanas):
//     con las 8 ventanas de measure-fps (núcleo de 6) exige >= 4/6; así una medida real
//     con mediana 49,9 y dos ventanas en 48,6 sigue siendo PASS, como en measure-fps.
//   - Dispersión: `maxFps - minFps <= max(2,0, 0,10 * mediana)` sobre todas las ventanas
//     (misma fórmula que `stable` en measure-fps, evaluada aquí con la mediana).
//   - `stable === false` en la entrada es motivo de fallo aunque la dispersión calculada pase.
//   - `quantizedFields > 1` (caída determinista a 1/N campos) es motivo de fallo.
//   - Se exigen al menos 4 ventanas con fps finito (measure-fps emite 8 por defecto).

export const FPS_THRESHOLD = 49.0;
export const FPS_MIN_WINDOW_FRACTION = 0.60;
export const FPS_DISPERSION_FLOOR = 2.0;
export const FPS_DISPERSION_REL = 0.10;
export const FPS_WARMUP_WINDOWS = 2;
export const FPS_MIN_SAMPLES = 4;

/// Clasifica un resultado de `measure-fps --json` (o un fixture con el mismo esquema).
/// `result` es el objeto JSON; `options.threshold` permite otro umbral de mediana.
/// Devuelve `{ pass, reasons, ...valores }` sin lanzar por entradas mal formadas.
export function classifyFps(result, options = {}) {
	const threshold = Number.isFinite(options.threshold) ? options.threshold : FPS_THRESHOLD;
	const reasons = [];
	const base = {
		pass: false,
		threshold,
		medianFps: NaN,
		coreMedianFps: NaN,
		windowCount: 0,
		windowPassCount: 0,
		windowPassFraction: 0,
		minFps: NaN,
		maxFps: NaN,
		spread: NaN,
		dispersionLimit: NaN,
		stable: null,
		quantizedFields: null,
		sampleCount: 0,
		reasons,
	};
	if (!result || typeof result !== 'object' || Array.isArray(result)) {
		reasons.push('entrada inválida (se esperaba un objeto JSON)');
		return base;
	}
	const rawSamples = Array.isArray(result.samples) ? result.samples : [];
	const samples = rawSamples
		.filter((s) => s && typeof s === 'object' && Number.isFinite(s.fps))
		.map((s) => ({ fps: Number(s.fps) }));
	base.sampleCount = samples.length;
	base.stable = typeof result.stable === 'boolean' ? result.stable : null;
	base.quantizedFields = Number.isFinite(result.quantizedFields) ? result.quantizedFields : null;
	if (samples.length < FPS_MIN_SAMPLES) {
		reasons.push(`muestras insuficientes (${samples.length} < ${FPS_MIN_SAMPLES})`);
		return base;
	}

	const core = samples.length > FPS_WARMUP_WINDOWS ? samples.slice(FPS_WARMUP_WINDOWS) : samples;
	const coreFps = core.map((s) => s.fps);
	const sortedCore = [...coreFps].sort((a, b) => a - b);
	const coreMedian = sortedCore[Math.floor(sortedCore.length / 2)];
	// La mediana publicada por measure-fps coincide con la del núcleo; si falta, se usa la calculada.
	const median = Number.isFinite(result.medianFps) ? Number(result.medianFps) : coreMedian;
	const allFps = samples.map((s) => s.fps);
	const minFps = Math.min(...allFps);
	const maxFps = Math.max(...allFps);
	const spread = maxFps - minFps;
	const dispersionLimit = Math.max(FPS_DISPERSION_FLOOR, FPS_DISPERSION_REL * median);
	const windowPassCount = coreFps.filter((fps) => fps >= threshold).length;
	const windowPassFraction = coreFps.length > 0 ? windowPassCount / coreFps.length : 0;

	base.medianFps = median;
	base.coreMedianFps = coreMedian;
	base.windowCount = coreFps.length;
	base.windowPassCount = windowPassCount;
	base.windowPassFraction = windowPassFraction;
	base.minFps = minFps;
	base.maxFps = maxFps;
	base.spread = spread;
	base.dispersionLimit = dispersionLimit;

	if (median < threshold) {
		reasons.push(`mediana ${median.toFixed(2)} < ${threshold.toFixed(2)}`);
	}
	if (windowPassFraction < FPS_MIN_WINDOW_FRACTION) {
		reasons.push(
			`ventanas ${windowPassCount}/${coreFps.length} (${(windowPassFraction * 100).toFixed(0)} %) < ${(FPS_MIN_WINDOW_FRACTION * 100).toFixed(0)} %`,
		);
	}
	if (spread > dispersionLimit) {
		reasons.push(`dispersión ${spread.toFixed(2)} > ${dispersionLimit.toFixed(2)}`);
	}
	if (result.stable === false) {
		reasons.push('stable=false en measure-fps');
	}
	if (base.quantizedFields !== null && base.quantizedFields > 1) {
		reasons.push(`cuantización ${base.quantizedFields} campos/frame`);
	}
	base.pass = reasons.length === 0;
	return base;
}

/// Resumen reproducible en una línea para consola/informes.
export function formatFpsReport(result, cls, prefix = '[analyze-fps]') {
	const demo = result && typeof result === 'object' && result.demo ? result.demo : '?';
	const config = result && typeof result === 'object' && result.config ? result.config : '?';
	const samples = Array.isArray(result?.samples)
		? result.samples.map((s) => (Number.isFinite(s?.fps) ? Number(s.fps).toFixed(1) : '?')).join('/')
		: '';
	const parts = [
		`${prefix} ${demo}/${config}: ${cls.pass ? 'PASS' : 'FAIL'}`,
		`mediana=${Number.isFinite(cls.medianFps) ? cls.medianFps.toFixed(2) : '?'} fps (umbral ${cls.threshold.toFixed(2)})`,
		`ventanas=${cls.windowPassCount}/${cls.windowCount} >= ${cls.threshold.toFixed(2)}`,
		`dispersión=${Number.isFinite(cls.spread) ? cls.spread.toFixed(2) : '?'} (límite ${Number.isFinite(cls.dispersionLimit) ? cls.dispersionLimit.toFixed(2) : '?'})`,
		`stable=${cls.stable === null ? '?' : cls.stable}`,
		`cuantización=${cls.quantizedFields === null ? '?' : cls.quantizedFields}`,
	];
	if (samples) parts.push(`por ventana=${samples}`);
	if (!cls.pass) parts.push(`motivos=${cls.reasons.join('; ')}`);
	return parts.join(' | ');
}
