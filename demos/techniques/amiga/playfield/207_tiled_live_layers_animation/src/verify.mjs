#!/usr/bin/env node
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { PNG } from 'pngjs';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../../../../..');
const DEMO = 'demos/techniques/amiga/playfield/207_tiled_live_layers_animation';
const CONFIG = 'A500_debug';
const STOP2 = 'A500_demo_tour_stop0_debug';
const OLLAMA = process.env.OLLAMA_BASE || 'http://127.0.0.1:11434';
const VL_MODEL = process.env.OLLAMA_VL_MODEL || 'qwen3-vl:8b-instruct-q8_0';
const JSON_OUT = path.join(ROOT, 'out/verify/207_tiled_live_layers_animation.json');
const MD_OUT = path.join(ROOT, 'out/verify/207_tiled_live_layers_animation.md');
const results = [];
let failed = 0;

function log(msg) {
  console.log(`[verify-207] ${msg}`);
}

function run(cmd, args, extraEnv = {}, timeout = 240000) {
  const r = spawnSync(cmd, args, {
    cwd: ROOT,
    env: { ...process.env, ...extraEnv },
    encoding: 'utf8',
    timeout,
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  if (r.error) log(`spawn error: ${r.error.message}`);
  if (r.status !== 0) {
    log(`command failed (${r.status}): ${cmd} ${args.join(' ')}`);
    if (r.stdout) log(r.stdout.slice(-1600));
    if (r.stderr) log(r.stderr.slice(-1600));
  }
  return r;
}

function check(id, ok, detail = '') {
  results.push({ id, ok: !!ok, detail });
  if (!ok) failed += 1;
  log(`${ok ? 'PASS' : 'FAIL'} ${id}${detail ? `: ${detail}` : ''}`);
  return ok;
}

function readReport(config) {
  const p = path.join(ROOT, 'out/run/207_tiled_live_layers_animation', config, 'run-report.json');
  if (!fs.existsSync(p)) return null;
  return JSON.parse(fs.readFileSync(p, 'utf8'));
}

function sequenceDir(config) {
  return path.join(ROOT, 'out/run/207_tiled_live_layers_animation', config, 'sequence');
}

function pngFiles(dir) {
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir)
    .filter((name) => name.endsWith('.png'))
    .sort()
    .map((name) => path.join(dir, name));
}

function loadPng(file) {
  return PNG.sync.read(fs.readFileSync(file));
}

function gameDiff(a, b) {
  const w = Math.min(a.width, b.width);
  const h = Math.min(a.height, b.height);
  let changed = 0;
  for (let y = 32; y < h; y += 1) {
    for (let x = 0; x < w; x += 1) {
      const i = (y * a.width + x) * 4;
      const j = (y * b.width + x) * 4;
      if (a.data[i] !== b.data[j] || a.data[i + 1] !== b.data[j + 1] ||
          a.data[i + 2] !== b.data[j + 2]) {
        changed += 1;
      }
    }
  }
  return changed;
}

function runDemo(config, extraArgs, screenshotName) {
  const a = [
    'tools/run/run-demo.sh', DEMO,
    '--config', config,
    '--wait-ms', '2500',
    '--sequence-frames', '12',
    '--sequence-interval-ms', '250',
    '--screenshot', `out/verify/${screenshotName}`,
    ...extraArgs,
  ];
  const r = run('C:\\Program Files\\Git\\bin\\bash.exe', a, {
    WINUAE_QUICKSTART: 'a500,1',
    WINUAE_KICKSTART: 'C:/Amiga/KICK13.rom',
    WINUAE_CHIPMEM: '2',
    WINUAE_BOGOMEM: '1',
  }, 240000);
  return r.status === 0 ? readReport(config) : null;
}

function reportLive(report) {
  const start = report?.sideChannel?.value?.frame;
  const end = report?.finalSideChannel?.frame;
  if (!check('live.ready', report?.status === 'ok' && report?.sideChannel?.status === 'ready')) return;
  check('live.frame_progress', Number.isInteger(start) && Number.isInteger(end) && end > start + 4,
        `frame ${start} -> ${end}`);
  check('live.state_ready', report?.finalSideChannel?.state === 3,
        `state ${report?.finalSideChannel?.state}`);
}

function checkSequence(config, id, minDiff = 300) {
  const files = pngFiles(sequenceDir(config));
  if (!check(`${id}.frames_present`, files.length >= 4, `${files.length} frames`)) return files;
  const a = loadPng(files[0]);
  const b = loadPng(files[files.length - 1]);
  const diff = gameDiff(a, b);
  check(`${id}.frames_change`, diff >= minDiff, `${diff} px (>= ${minDiff})`);
  return files;
}

async function ollama(files, prompt) {
  if (files.length === 0) return '';
  const images = files.slice(0, 4).map((f) => fs.readFileSync(f).toString('base64'));
  try {
    const res = await fetch(`${OLLAMA}/api/generate`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ model: VL_MODEL, prompt, images, stream: false }),
    });
    if (!res.ok) return `OLLAMA HTTP ${res.status}`;
    const body = await res.json();
    return body.response || '';
  } catch (e) {
    return `OLLAMA unavailable: ${e.message}`;
  }
}

function writeOutputs(vision) {
  fs.mkdirSync(path.dirname(JSON_OUT), { recursive: true });
  const data = { demo: DEMO, generatedAt: new Date().toISOString(), failed, results, vision };
  fs.writeFileSync(JSON_OUT, JSON.stringify(data, null, 2));
  const md = [];
  md.push('# Verificación 207 — capas vivas');
  md.push('');
  md.push(`Generado: ${data.generatedAt}`);
  md.push('');
  md.push('| Test | Estado | Detalle |');
  md.push('|---|---|---|');
  for (const r of results) md.push(`| \`${r.id}\` | ${r.ok ? 'PASS' : 'FAIL'} | ${r.detail} |`);
  md.push('');
  md.push('## Ollama (segunda opinión semántica)');
  md.push('');
  md.push(vision || '_Sin respuesta de Ollama._');
  fs.writeFileSync(MD_OUT, md.join('\n'));
  log(`report: ${MD_OUT}`);
}

async function main() {
  fs.mkdirSync(path.join(ROOT, 'out/verify'), { recursive: true });

  log('host cursor/input tests');
  const host = run('C:\\Program Files\\Git\\bin\\bash.exe',
    ['tools/run-host-tests.sh', 'tests/host/os/252_os_input',
     'tests/host/field/500_tile_animation_edge',
     'tests/host/graphics/428_sprite_object_arm'], {}, 180000);
  check('host.cursor_input_animation', host.status === 0);

  log('build A500_debug');
  const build = run('C:\\Program Files\\Git\\bin\\bash.exe',
    ['tools/build/build-demo.sh', DEMO, '--debug'], {}, 300000);
  check('build.A500_debug', build.status === 0);

  const base = runDemo(CONFIG, [], '207_base.png');
  reportLive(base);
  const baseFrames = checkSequence(CONFIG, 'scroll');
  const visionBase = await ollama(baseFrames, [
    'Describe la escena y si ves un cursor de ratón. Indica si el agua o las flores',
    'parecen animadas entre las imágenes. No adivines; responde solo lo observable.',
  ].join(' '));
  check('vision.ollama_available', !visionBase.startsWith('OLLAMA'),
        visionBase.startsWith('OLLAMA') ? visionBase : 'ok');
  if (visionBase && !visionBase.startsWith('OLLAMA')) {
    const cursorMention = /(cursor|puntero|flecha)/i.test(visionBase);
    const cursorPositive = /(se ve|hay|aparece|visible|observo|veo).{0,40}(cursor|puntero|flecha)|(cursor|puntero|flecha).{0,40}(se ve|aparece|visible)/i.test(visionBase);
    const cursorNegative = /(no hay|no se ve|no aparece|sin cursor|ausente|no es visible)/i.test(visionBase);
    check('vision.cursor_visible', cursorMention && cursorPositive && !cursorNegative,
          visionBase.slice(0, 180));
  }
  const mouse = runDemo(CONFIG, [
    '--mouse-from', '160,128', '--mouse-to', '240,128',
    '--mouse-drag', '--mouse-steps', '16', '--mouse-step-delay-ms', '30',
  ], '207_mouse.png');
  reportLive(mouse);
  check('mouse.injection_alive', mouse?.status === 'ok');
  const mouseFrames = pngFiles(sequenceDir(CONFIG));
  const visionMouse = await ollama(mouseFrames, [
    'Compara la secuencia tras arrastrar el ratón. ¿Se ve el cursor hardware?',
    '¿El mapa se ha movido con el arrastre? Responde solo lo observable.',
  ].join(' '));
  if (visionMouse && !visionMouse.startsWith('OLLAMA')) {
    const mouseMention = /(cursor|puntero|flecha)/i.test(visionMouse);
    const mouseMoved = /(sí|si\b).{0,100}(movid|cambiad|desplazad)/i.test(visionMouse) &&
      !/no (se ha|ha|se) movid|no cambia|sin movimiento/i.test(visionMouse);
    check('vision.mouse_drag_visible', mouseMention && mouseMoved,
          visionMouse.slice(0, 180));
  }
  writeOutputs(visionBase);

  log('build A500_demo_tour_stop0_debug (cámara fija para animación)');
  const buildStop = run('C:\\Program Files\\Git\\bin\\bash.exe',
    ['tools/build/build-demo.sh', DEMO, '--debug'],
    { EXTRA_DEFINES: '-DDEMO_TOUR_STOP=0' }, 300000);
  check('build.stop2', buildStop.status === 0);
  const stop = runDemo(STOP2, ['--sequence-interval-ms', '400'], '207_flowers.png');
  reportLive(stop);
  const stopFrames = checkSequence(STOP2, 'flowers_water', 200);
  const visionStop = await ollama(stopFrames, [
    'Cámara fija sobre flores y agua. ¿Cambian las flores o el agua entre frames?',
    '¿Hay un cursor hardware? ¿Hay artefactos, huecos o parpadeos?',
  ].join(' '));
  if (visionStop && !visionStop.startsWith('OLLAMA')) {
    check('vision.flowers_water_change',
          /(cambian|animad|movimiento|distint|difer)/i.test(visionStop) &&
          !/(no cambian|estáticas|estaticas|no hay cambios)/i.test(visionStop),
          visionStop.slice(0, 220));
    const artifactMention = /(artefacto|glitch|hueco|parpadeo|corrupt)/i.test(visionStop);
    const artifactNegative = /(no hay|sin|no se ve|no aparecen|no se observan)/i.test(visionStop);
    check('vision.stop2_no_artifacts', !artifactMention || artifactNegative,
          visionStop.slice(0, 180));
  }
  writeOutputs(`${visionBase}

--- stop2 ---

${visionStop}`);

  log(`RESULT: ${failed === 0 ? 'PASS' : `FAIL (${failed})`}`);
  process.exitCode = failed === 0 ? 0 : 1;
}

main().catch((e) => {
  console.error(e);
  process.exit(2);
});
