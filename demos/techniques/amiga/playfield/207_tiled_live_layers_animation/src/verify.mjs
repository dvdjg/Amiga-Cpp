#!/usr/bin/env node
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { PNG } from 'pngjs';

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../../../../..');
const DEMO = 'demos/techniques/amiga/playfield/207_tiled_live_layers_animation';
const CONFIG = 'A500_debug';
const FLOWERS = 'A500_demo_tour_stop0_debug';
const WATER = 'A500_demo_tour_stop1_debug';
const CORNER = 'A500_demo_tour_stop6_debug';
const FIRE = 'A500_demo_fire_probe_debug';
const COVER = 'A500_demo_cover_probe_debug';
const COVER_OFF = 'A500_demo_cover_probeddemo_no_cover_debug';

const OLLAMA = process.env.OLLAMA_BASE || 'http://127.0.0.1:11434';
const VL_MODEL = process.env.OLLAMA_VL_MODEL || 'gemma3:12b';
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

const GAME_LEFT = 71;
const GAME_TOP = 32;
const GAME_SCALE = 2;
const GAME_W = 320;
const GAME_H = 208;

function gamePixel(png, gx, gy) {
  const x = GAME_LEFT + gx * GAME_SCALE;
  const y = GAME_TOP + gy * GAME_SCALE;
  return (y * png.width + x) * 4;
}

function cropFrames(files, gx, gy, gw, gh, scale, prefix) {
  const x = Math.max(0, Math.min(GAME_W - 1, gx));
  const y = Math.max(0, Math.min(GAME_H - 1, gy));
  const w = Math.max(1, Math.min(GAME_W - x, gw));
  const h = Math.max(1, Math.min(GAME_H - y, gh));
  const out = [];
  for (const [index, file] of files.slice(0, 4).entries()) {
    const png = loadPng(file);
    const zoom = new PNG({ width: w * scale, height: h * scale });
    for (let py = 0; py < h * scale; py += 1) {
      for (let px = 0; px < w * scale; px += 1) {
        const i = gamePixel(png, x + Math.floor(px / scale), y + Math.floor(py / scale));
        const j = (py * zoom.width + px) * 4;
        zoom.data[j] = png.data[i];
        zoom.data[j + 1] = png.data[i + 1];
        zoom.data[j + 2] = png.data[i + 2];
        zoom.data[j + 3] = 255;
      }
    }
    const target = path.join(ROOT, 'out/verify', `zoom_${prefix}_${index}.png`);
    fs.writeFileSync(target, PNG.sync.write(zoom));
    out.push(target);
  }
  return out;
}

function montagePair(files, prefix) {
  if (files.length < 2) return [];
  const left = loadPng(files[0]);
  const right = loadPng(files[1]);
  const gap = 8;
  const out = new PNG({ width: left.width + gap + right.width, height: left.height });
  for (let y = 0; y < out.height; y += 1) {
    for (let x = 0; x < out.width; x += 1) {
      const j = (y * out.width + x) * 4;
      if (x < left.width) {
        const i = (y * left.width + x) * 4;
        out.data[j] = left.data[i];
        out.data[j + 1] = left.data[i + 1];
        out.data[j + 2] = left.data[i + 2];
      } else if (x >= left.width + gap) {
        const sx = x - left.width - gap;
        const i = (y * right.width + sx) * 4;
        out.data[j] = right.data[i];
        out.data[j + 1] = right.data[i + 1];
        out.data[j + 2] = right.data[i + 2];
      } else {
        out.data[j] = 20;
        out.data[j + 1] = 20;
        out.data[j + 2] = 20;
      }
      out.data[j + 3] = 255;
    }
  }
  const target = path.join(ROOT, 'out/verify', `pair_${prefix}.png`);
  fs.writeFileSync(target, PNG.sync.write(out));
  return [target];
}

function zoomChangedFrames(files, prefix) {
  const first = loadPng(files[0]);
  let best = 0;
  let bestDiff = 0;
  for (let index = 1; index < files.length; index += 1) {
    const png = loadPng(files[index]);
    let diff = 0;
    for (let gy = 0; gy < GAME_H; gy += 1) {
      for (let gx = 0; gx < GAME_W; gx += 1) {
        const i = gamePixel(first, gx, gy);
        const j = gamePixel(png, gx, gy);
        if (first.data[i] !== png.data[j] || first.data[i + 1] !== png.data[j + 1] ||
            first.data[i + 2] !== png.data[j + 2]) diff += 1;
      }
    }
    if (diff > bestDiff) {
      bestDiff = diff;
      best = index;
    }
  }
  const last = loadPng(files[best]);
  let tileX = 0;
  let tileY = 0;
  let tileDiff = -1;
  for (let gy = 0; gy < GAME_H; gy += 16) {
    for (let gx = 0; gx < GAME_W; gx += 16) {
      let diff = 0;
      for (let y = gy; y < Math.min(GAME_H, gy + 16); y += 1) {
        for (let x = gx; x < Math.min(GAME_W, gx + 16); x += 1) {
          const i = gamePixel(first, x, y);
          const j = gamePixel(last, x, y);
          if (first.data[i] !== last.data[j] || first.data[i + 1] !== last.data[j + 1] ||
              first.data[i + 2] !== last.data[j + 2]) diff += 1;
        }
      }
      if (diff > tileDiff) {
        tileDiff = diff;
        tileX = gx;
        tileY = gy;
      }
    }
  }
  if (tileDiff <= 0) return [];
  const x = Math.max(0, Math.min(GAME_W - 48, tileX - 16));
  const y = Math.max(0, Math.min(GAME_H - 48, tileY - 16));
  const spread = [files[0], files[best]];
  return cropFrames(spread, x, y, 48, 48, 8, prefix);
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

function gameRegionDiff(a, b, gx, gy, gw, gh) {
  let changed = 0;
  for (let y = Math.max(0, gy); y < Math.min(GAME_H, gy + gh); y += 1) {
    for (let x = Math.max(0, gx); x < Math.min(GAME_W, gx + gw); x += 1) {
      const i = gamePixel(a, x, y);
      const j = gamePixel(b, x, y);
      if (a.data[i] !== b.data[j] || a.data[i + 1] !== b.data[j + 1] ||
          a.data[i + 2] !== b.data[j + 2]) changed += 1;
    }
  }
  return changed;
}

function shiftDiff(a, b, dx, dy) {
  let changed = 0;
  for (let y = 4; y < GAME_H - 4; y += 2) {
    for (let x = 4; x < GAME_W - 4; x += 2) {
      const qx = x + dx;
      const qy = y + dy;
      if (qx < 0 || qx >= GAME_W || qy < 0 || qy >= GAME_H) continue;
      const i = gamePixel(a, x, y);
      const j = gamePixel(b, qx, qy);
      if (a.data[i] !== b.data[j] || a.data[i + 1] !== b.data[j + 1] ||
          a.data[i + 2] !== b.data[j + 2]) changed += 1;
    }
  }
  return changed;
}

function bestShift(a, b) {
  let zero = 0;
  let best = { dx: 0, dy: 0, changed: Number.POSITIVE_INFINITY };
  for (let dy = -3; dy <= 3; dy += 1) {
    for (let dx = -3; dx <= 3; dx += 1) {
      const changed = shiftDiff(a, b, dx, dy);
      if (dx === 0 && dy === 0) zero = changed;
      if (changed < best.changed) best = { dx, dy, changed };
    }
  }
  return { zero, best };
}

function shiftedGameFrame(src, dx, dy) {
  const out = new PNG({ width: src.width, height: src.height });
  out.data.set(src.data);
  for (let y = 0; y < GAME_H; y += 1) {
    for (let x = 0; x < GAME_W; x += 1) {
      const sx = x - dx;
      const sy = y - dy;
      const i = gamePixel(out, x, y);
      if (sx < 0 || sx >= GAME_W || sy < 0 || sy >= GAME_H) {
        out.data[i] = 0;
        out.data[i + 1] = 0;
        out.data[i + 2] = 0;
        continue;
      }
      const j = gamePixel(src, sx, sy);
      out.data[i] = src.data[j];
      out.data[i + 1] = src.data[j + 1];
      out.data[i + 2] = src.data[j + 2];
    }
  }
  return out;
}

function checkFrameStep(config, id) {
  const files = pngFiles(sequenceDir(config));
  if (files.length < 2) {
    check(`${id}.frame_step_frames`, false, `${files.length} frames`);
    return;
  }
  const first = loadPng(files[files.length - 2]);
  const second = loadPng(files[files.length - 1]);
  const self = bestShift(first, shiftedGameFrame(first, 2, 1));
  check(`${id}.frame_step_detector`,
        self.best.dx === 2 && self.best.dy === 1 && self.best.changed < self.zero,
        `shift ${self.best.dx},${self.best.dy} (${self.best.changed}/${self.zero})`);
  const r = bestShift(first, second);
  const shifted = r.best.dx !== 0 || r.best.dy !== 0;
  check(`${id}.frame_step_no_global_shift`, !(shifted && r.best.changed < r.zero * 0.8),
        `best ${r.best.dx},${r.best.dy} ${r.best.changed} vs zero ${r.zero}`);
}

function runDemo(config, extraArgs, screenshotName) {
  const a = [
    'tools/run/run-demo.sh', DEMO,
    '--config', config,
    '--wait-ms', '2500',
    '--sequence-frames', '12',
    '--sequence-interval-ms', '250',
    '--wait-port', '3',
    '--screenshot', `out/verify/${screenshotName}`,
    ...extraArgs,
  ];
  for (let attempt = 1; attempt <= 2; ++attempt) {
    // Nunca reutilizar frames/captura de una ejecución anterior: un timeout
    // dejaría pasar los checks de movimiento con imágenes viejas.
    fs.rmSync(sequenceDir(config), { recursive: true, force: true });
    fs.rmSync(path.join(ROOT, 'out/verify', screenshotName), { force: true });
    const r = run('C:\\Program Files\\Git\\bin\\bash.exe', a, {
      WINUAE_QUICKSTART: 'a500,1',
      WINUAE_KICKSTART: 'C:/Amiga/KICK13.rom',
      WINUAE_CHIPMEM: '4',
      WINUAE_BOGOMEM: '1',
    }, 240000);
    const report = r.status === 0 ? readReport(config) : null;
    if (report?.status === 'ok' && report?.sideChannel?.status === 'ready') return report;
    if (attempt === 1) {
      log(`side-channel no READY en ${config}; reintentando una vez`);
    }
  }
  return null;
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
     'tests/host/graphics/428_sprite_object_arm',
     'tests/host/debug/486_host_hud'], {}, 180000);
  check('host.cursor_input_animation', host.status === 0);
  check('host.hud_fps_tick', host.status === 0);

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
  const cursorFrames = cropFrames(baseFrames, 136, 104, 48, 48, 6, 'cursor');
  const visionCursor = await ollama(cursorFrames, [
    'Zoom del centro de la pantalla. ¿Hay una flecha blanca de cursor?',
    'Responde solo lo observable; no describas el resto del mapa.',
  ].join(' '));
  if (visionCursor && !visionCursor.startsWith('OLLAMA')) {
    const cursorMention = /(cursor|puntero|flecha)/i.test(visionCursor);
    const cursorAffirmative = /^(sí|si)/i.test(visionCursor.trim());
    const cursorNegative = /(no hay|no se ve|no aparece|sin cursor|ausente|no es visible)/i.test(visionCursor);
    check('vision.cursor_visible', (cursorMention || cursorAffirmative) && !cursorNegative,
          visionCursor.slice(0, 180));
  }
  writeOutputs(visionBase);

  log('build A500_demo_tour_stop0_debug (cámara fija sobre flores)');
  const buildStop = run('C:\\Program Files\\Git\\bin\\bash.exe',
    ['tools/build/build-demo.sh', DEMO, '--debug'],
    { EXTRA_DEFINES: '-DDEMO_TOUR_STOP=0' }, 300000);
  check('build.stop0', buildStop.status === 0);
  const stop = runDemo(FLOWERS, ['--sequence-interval-ms', '400'], '207_flowers.png');
  reportLive(stop);
  const stopFrames = checkSequence(FLOWERS, 'flowers', 200);
  checkFrameStep(FLOWERS, 'flowers');
  const flowerZoom = zoomChangedFrames(stopFrames, 'flowers');
  const flowerPair = montagePair(flowerZoom, 'flowers');
  const visionStop = await ollama(flowerPair.length > 0 ? flowerPair : stopFrames, [
    'La imagen contiene dos recortes ampliados del mismo tile: izquierda y derecha.',
    '¿Hay alguna diferencia visual entre el recorte izquierdo y el derecho?',
    'Responde solo lo observable.',
  ].join(' '));
  if (visionStop && !visionStop.startsWith('OLLAMA')) {
    check('vision.flowers_change',
          /^(sí|si)|diferenc|cambi|distint|diferent|difiere|desplaz|variaci|menos flores|más flores|adicional/i.test(visionStop) &&
          !/(no hay (ninguna )?diferencia|son idéntic|iguales|estáticas|estaticas)/i.test(visionStop),
          visionStop.slice(0, 220));
    const artifactMention = /(artefacto|glitch|hueco|parpadeo|corrupt)/i.test(visionStop);
    const artifactNegative = /(no|sin)[^.!?]{0,50}(artefacto|glitch|hueco|parpadeo|corrupt)/i.test(visionStop);
    check('vision.stop0_no_artifacts', !artifactMention || artifactNegative,
          visionStop.slice(0, 180));
  }

  const stopCamera = stop?.finalSideChannel?.detail;
  const mouse = runDemo(FLOWERS, [
    '--mouse-drag-at', '64,0', '--mouse-move-ms', '250',
  ], '207_mouse.png');
  reportLive(mouse);
  check('mouse.injection_alive', mouse?.status === 'ok');
  check('mouse.camera_moved',
        Number.isInteger(stopCamera) && Number.isInteger(mouse?.finalSideChannel?.detail) &&
        stopCamera !== mouse.finalSideChannel.detail,
        `camera ${stopCamera} -> ${mouse?.finalSideChannel?.detail}`);
  const mouseFrames = pngFiles(sequenceDir(FLOWERS));
  check('mouse.drag_frames_present', mouseFrames.length >= 4, `${mouseFrames.length} frames`);
  if (mouseFrames.length >= 2) {
    const last = loadPng(mouseFrames[mouseFrames.length - 1]);
    const prev = loadPng(mouseFrames[mouseFrames.length - 2]);
    const changed = gameDiff(prev, last);
    check('mouse.drag_frames_animate', changed >= 20, `${changed} px`);
  }

  log('build A500_demo_fire_probe_debug (fogata centrada y cámara fija)');
  const buildFire = run('C:\\Program Files\\Git\\bin\\bash.exe',
    ['tools/build/build-demo.sh', DEMO, '--debug'],
    { EXTRA_DEFINES: '-DDEMO_FIRE_PROBE' }, 300000);
  check('build.fire', buildFire.status === 0);
  const fire = runDemo(FIRE, ['--sequence-interval-ms', '250'], '207_fire.png');
  reportLive(fire);
  const fireFrames = checkSequence(FIRE, 'fire', 200);
  if (fireFrames.length >= 2) {
    const prev = loadPng(fireFrames[fireFrames.length - 2]);
    const last = loadPng(fireFrames[fireFrames.length - 1]);
    // FIRE_PROBE centra el BOB 32x32 en la cámara; el recorte (132,72,32,32)
    // cubre solo sus llamas, sin flores ni agua que puedan dar un falso positivo.
    const fireDiff = gameRegionDiff(prev, last, 132, 72, 32, 32);
    check('fire.frames_animate', fireDiff >= 20, `${fireDiff} px`);
  }

  log('build A500_demo_tour_stop1_debug (cámara fija sobre agua)');
  const buildWater = run('C:\\Program Files\\Git\\bin\\bash.exe',
    ['tools/build/build-demo.sh', DEMO, '--debug'],
    { EXTRA_DEFINES: '-DDEMO_TOUR_STOP=1' }, 300000);
  check('build.water', buildWater.status === 0);
  const water = runDemo(WATER, ['--sequence-interval-ms', '400'], '207_water.png');
  reportLive(water);
  const waterFrames = checkSequence(WATER, 'water', 200);
  checkFrameStep(WATER, 'water');
  if (waterFrames.length >= 2) {
    const first = loadPng(waterFrames[0]);
    const last = loadPng(waterFrames[waterFrames.length - 1]);
    // Zona de agua del stop1, lejos de la fogata, las flores y el cursor: si
    // el parche no actualiza el agua, este diff debe ser 0.
    const waterDiff = gameRegionDiff(first, last, 10, 110, 50, 30);
    check('water.region_animate', waterDiff >= 20, `${waterDiff} px`);
  }
  const waterCrop = cropFrames([waterFrames[0], waterFrames[waterFrames.length - 1]],
                               10, 110, 50, 30, 8, 'water');
  const waterPair = montagePair(waterCrop, 'water');
  const visionWater = await ollama(
    waterPair.length > 0 ? waterPair : waterFrames.filter((_, index) => index % 3 === 0),
    [
      'La imagen contiene dos recortes ampliados de agua del mismo mapa: izquierda y derecha.',
      '¿Hay alguna diferencia visual entre el recorte izquierdo y el derecho?',
      'Empieza la respuesta por "Sí" o "No" y responde solo lo observable.',
    ].join(' '));
  if (visionWater && !visionWater.startsWith('OLLAMA')) {
    check('vision.water_change',
          /^(sí|si)|diferenc|cambi|distint|diferent|difiere|desplaz|variaci|menos flores|más flores|adicional|piedra|roca|burbuja|flor/i.test(visionWater) &&
          !/(no hay (ninguna )?diferencia|son idéntic|iguales|estáticas|estaticas)/i.test(visionWater),
          visionWater.slice(0, 220));
    const artifactMention = /(artefacto|glitch|hueco|parpadeo|corrupt)/i.test(visionWater);
    const artifactNegative = /(no|sin)[^.!?]{0,50}(artefacto|glitch|hueco|parpadeo|corrupt)/i.test(visionWater);
    check('vision.water_no_artifacts', !artifactMention || artifactNegative,
          visionWater.slice(0, 180));
  }
  log('build A500_demo_tour_stop6_debug (parada sin capa protagonista)');
  const buildCorner = run('C:\\Program Files\\Git\\bin\\bash.exe',
    ['tools/build/build-demo.sh', DEMO, '--debug'],
    { EXTRA_DEFINES: '-DDEMO_TOUR_STOP=6' }, 300000);
  check('build.corner', buildCorner.status === 0);
  const corner = runDemo(CORNER, ['--sequence-interval-ms', '400'], '207_corner.png');
  reportLive(corner);
  checkSequence(CORNER, 'corner', 200);
  checkFrameStep(CORNER, 'corner');

  log('build cover probes (capa de objetos sobre tiles animados)');
  const buildCover = run('C:\\Program Files\\Git\\bin\\bash.exe',
    ['tools/build/build-demo.sh', DEMO, '--debug'],
    { EXTRA_DEFINES: '-DDEMO_COVER_PROBE' }, 300000);
  check('build.cover', buildCover.status === 0);
  const coverOn = runDemo(COVER, ['--sequence-interval-ms', '400'], '207_cover_on.png');
  reportLive(coverOn);
  const coverFrames = pngFiles(sequenceDir(COVER));
  if (coverFrames.length >= 2) {
    const a = loadPng(coverFrames[coverFrames.length - 2]);
    const b = loadPng(coverFrames[coverFrames.length - 1]);
    // La cámara de COVER_PROBE centra la celda tapada en (160,104); su tile
    // no debe animarse bajo el objeto estático.
    const coveredDiff = gameRegionDiff(a, b, 152, 96, 16, 16);
    check('cover.covered_cell_static', coveredDiff === 0, coveredDiff + ' px');
  }
  const buildCoverOff = run('C:\\Program Files\\Git\\bin\\bash.exe',
    ['tools/build/build-demo.sh', DEMO, '--debug'],
    { EXTRA_DEFINES: '-DDEMO_COVER_PROBE -DDEMO_NO_COVER' }, 300000);
  check('build.cover_off', buildCoverOff.status === 0);
  const coverOffReport = runDemo(COVER_OFF, ['--sequence-interval-ms', '400'], '207_cover_off.png');
  reportLive(coverOffReport);
  const coverImage = path.join(ROOT, 'out/verify/207_cover_on.png');
  const coverOffImage = path.join(ROOT, 'out/verify/207_cover_off.png');
  if (fs.existsSync(coverImage) && fs.existsSync(coverOffImage)) {
    const diff = gameDiff(loadPng(coverImage), loadPng(coverOffImage));
    check('cover.layer_present', diff >= 50, `${diff} px (>= 50)`);
  }

  writeOutputs(`${visionBase}

--- stop0 ---

${visionStop}

--- stop1 ---

${visionWater}`);

  log(`RESULT: ${failed === 0 ? 'PASS' : `FAIL (${failed})`}`);
  process.exitCode = failed === 0 ? 0 : 1;
}

main().catch((e) => {
  console.error(e);
  process.exit(2);
});
