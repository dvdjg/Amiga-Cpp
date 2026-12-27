function i8(v) {
  const x = Math.max(-127, Math.min(127, Math.round(v)));
  return x < 0 ? x + 256 : x;
}

function triangleWave(len, amp) {
  const out = [];
  for (let i = 0; i < len; i++) {
    const t = i / len;
    out.push(i8((t < 0.5 ? 4 * t - 1 : 3 - 4 * t) * amp));
  }
  return out;
}

function pulseWave(len, duty, amp) {
  const out = [];
  for (let i = 0; i < len; i++) out.push(i8((i < Math.floor(len * duty) ? 1 : -1) * amp));
  return out;
}

function pluckWave(length, cycleLen, duty, amp) {
  const out = [];
  for (let i = 0; i < length; i++) {
    const phase = (i % cycleLen) / cycleLen;
    const decay = Math.exp(-i / 1300);
    out.push(i8((phase < duty ? 1 : -1) * amp * decay));
  }
  return out;
}

function kickWave(n) {
  const out = [];
  let phase = 0;
  for (let i = 0; i < n; i++) {
    const t = i / 8000;
    const f = 45 + 110 * Math.exp(-t * 22);
    phase += f / 8000;
    const env = Math.exp(-t * 16);
    out.push(i8(Math.sin(2 * Math.PI * phase) * env * 100));
  }
  return out;
}

function noiseWave(n, rate, amp, toneHz = 0) {
  const out = [];
  let seed = 0x1234567;
  for (let i = 0; i < n; i++) {
    seed = (seed * 1103515245 + 12345) & 0x7fffffff;
    const noise = ((seed >> 8) & 0xff) / 128 - 1;
    const t = i / 8000;
    const env = Math.exp(-t * rate);
    const tone = toneHz ? Math.sin(2 * Math.PI * toneHz * t) * 0.35 : 0;
    out.push(i8((noise + tone) * env * amp));
  }
  return out;
}

// Números de instrumento fijos 1..7: bajo, lead, pluck, soft, bombo, caja, hi-hat.
export const SAMPLE = {
  BASS: 1, LEAD: 2, PLUCK: 3, SOFT: 4, KICK: 5, SNARE: 6, HAT: 7,
};

// Ciclo en bytes de cada instrumento afinado (base del cálculo de periodo): el bajo usa
// 128 B, el pluck 64 B y lead/soft 32 B. El pluck es one-shot (`loopBytes=0` en cabecera):
// su ciclo de 64 B sirve para calcular la altura, pero la muestra decae y no se repite.
export const CYCLE_BYTES = {
  [SAMPLE.BASS]: 128,
  [SAMPLE.LEAD]: 32,
  [SAMPLE.PLUCK]: 64,
  [SAMPLE.SOFT]: 32,
};

export function makeSamples(styleCfg) {
  const duty = styleCfg.pulseDuty ?? 0.5;
  return [
    { name: 'bass', data: triangleWave(128, 82), vol: 44, loopBytes: 128 },
    { name: 'lead', data: pulseWave(32, duty, 48), vol: 38, loopBytes: 32 },
    { name: 'pluck', data: pluckWave(4096, 64, 0.35, 54), vol: 52, loopBytes: 0 },
    { name: 'soft', data: triangleWave(32, 64), vol: 40, loopBytes: 32 },
    { name: 'kick', data: kickWave(1600), vol: 46, loopBytes: 0 },
    { name: 'snare', data: noiseWave(1000, 28, 66, 190), vol: 34, loopBytes: 0 },
    { name: 'hat', data: noiseWave(300, 85, 40), vol: 18, loopBytes: 0 },
  ];
}
