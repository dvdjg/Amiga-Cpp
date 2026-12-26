#!/usr/bin/env node
// Trazador de hardware WinUAE-DBG por frame (F5 del ROADMAP_DISPLAY_PORTABLE):
// arranca la demo con el runner (o usa su `runner.uae` y la build `out/demos/...`),
// espera READY y captura por frame los registros custom ($DFF000-$DFF1FE) y el CRC32
// del framebuffer activo (BPL1PT/BPLxPT segun layout), en NDJSON.
//
// Uso:
//   node tools/debug/hw-trace.mjs <demo> [CONFIG] [opciones]
// Opciones:
//   --frames N           muestras a capturar (def. 8)
//   --baseline N         muestras antes de --disable/--poke (def. 2)
//   --out <ruta>         NDJSON de salida (def. out/tmp/hw-trace/<demo>-<config>.ndjson)
//   --port N             puerto del canal lateral (def. WINUAE_SIDE_CHANNEL_PORT o libre)
//   --gdb-port N         puerto GDB (def. WINUAE_GDB_PORT o libre)
//   --delay-ms N         espera tras READY antes de la primera muestra (def. 250)
//   --interval-ms N      pausa extra tras cambiar de frame (def. 0)
//   --disable <chans>    apaga canales de render tras `--baseline` muestras y los
//                        restaura tras `--disabled-frames` (def. 2): bpl,spr,blt,cop
//   --disabled-frames N  muestras con los canales apagados (def. 2)
//   --poke-reg <reg|offset> <valor> [--poke-at N]   escribe un registro custom (16 bits)
//                        antes de la muestra N (0-based; def. 1) y lo revierte
//                        (`rollback`) antes de N+2 para detectar el cambio en la traza
//   --expect-change REG  sale con 3 si REG no toma >= 2 valores distintos en la traza
//   --watch <addr> <r|w|rw> <src> [--watch-timeout-ms N]  fija un watchpoint con origen
//                        (cpu/copper/blitter/dma...) y registra el primer impacto (`watch last`)
//   --compare <ndjson>   compara la traza con otra previa (registros y CRC por muestra)
//   --no-crc             omite el CRC del framebuffer (solo registros; muestreo rapido)
//   --raw                incluye los 512 bytes de registros custom en hex por muestra
//   --json               imprime el resumen JSON completo como ultima linea
//   --help
//
// La salida NDJSON tiene una cabecera `{"kind":"header",...}` y una linea
// `{"kind":"sample",...}` por muestra (seq, frame, regs con nombres, fbCrc).
// Los cambios a canales/registros usan el lock `takeover` del canal lateral y se
// revierten al terminar; si el emulador lo lanzo este tool, se cierra al final.
import { WinUAEConnection } from '../../../mcp-winuae-emu/dist/winuae-connection.js';
import { sideChannelCommand } from '../../../mcp-winuae-emu/dist/side-channel.js';
import * as fs from 'node:fs';
import * as net from 'node:net';
import * as path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, '../..');
const ARGV = process.argv.slice(2);
const argValue = (name, fallback = '') => {
  const i = ARGV.indexOf(name);
  return i >= 0 && i + 1 < ARGV.length ? ARGV[i + 1] : fallback;
};
const hasArg = (name) => ARGV.includes(name);
if (hasArg('--help') || ARGV.length === 0 || ARGV[0].startsWith('--')) {
  console.error(
    'Uso: node tools/debug/hw-trace.mjs <demo> [CONFIG] [--frames N] [--out file.ndjson] ' +
      '[--port N] [--gdb-port N] [--disable bpl,spr,blt,cop] [--poke-reg REG VALUE] ' +
      '[--expect-change REG] [--watch ADDR R|W|RW SRC] [--compare prev.ndjson] [--json]',
  );
  process.exit(2);
}
const DEMO = ARGV[0];
const CONFIG_NAME = ARGV[1] && !ARGV[1].startsWith('--') ? ARGV[1] : 'A500_debug';
const FRAMES = Math.max(1, parseInt(argValue('--frames', '8'), 10));
const BASELINE = Math.max(0, parseInt(argValue('--baseline', '2'), 10));
const DISABLED_FRAMES = Math.max(1, parseInt(argValue('--disabled-frames', '2'), 10));
const DELAY_MS = Math.max(0, parseInt(argValue('--delay-ms', '250'), 10));
const INTERVAL_MS = Math.max(0, parseInt(argValue('--interval-ms', '0'), 10));
const DO_CRC = !hasArg('--no-crc');
const RAW_REGS = hasArg('--raw');
const JSON_OUT = hasArg('--json');
const EXPECT_CHANGE = argValue('--expect-change', '');
const WATCH_TIMEOUT_MS = Math.max(100, parseInt(argValue('--watch-timeout-ms', '3000'), 10));
const OUT_PATH = path.resolve(
  argValue('--out', path.join(ROOT, 'out/tmp/hw-trace', `${DEMO}-${CONFIG_NAME}.ndjson`)),
);
const COMPARE_PATH = argValue('--compare', '');
const POKE_SPEC = (() => {
  const reg = argValue('--poke-reg', '');
  if (!reg) return null;
  const i = ARGV.indexOf('--poke-reg');
  const valueText = ARGV[i + 2];
  if (valueText === undefined) throw new Error('--poke-reg <reg|offset> <valor>');
  const value = parseInt(valueText, 0);
  if (!Number.isFinite(value)) throw new Error(`--poke-reg valor invalido: ${valueText}`);
  return { reg, value: value & 0xffff, at: Math.max(1, parseInt(argValue('--poke-at', '1'), 10)) };
})();
const WATCH_SPEC = (() => {
  const i = ARGV.indexOf('--watch');
  if (i < 0) return null;
  const [addrText, access, source] = [ARGV[i + 1], ARGV[i + 2], ARGV[i + 3]];
  if (!addrText || !access || !source) {
    throw new Error('--watch <addr> <r|w|rw> <src>');
  }
  const addr = parseInt(String(addrText).replace(/^0x/i, ''), 16);
  if (!Number.isFinite(addr)) throw new Error(`--watch direccion invalida: ${addrText}`);
  if (!['r', 'w', 'rw'].includes(access)) throw new Error('--watch acceso debe ser r|w|rw');
  return { addr, access, source };
})();
const DISABLE_CHANS = (() => {
  const text = argValue('--disable', '');
  if (!text) return null;
  const chans = text.split(',').map((v) => v.trim()).filter(Boolean);
  const valid = new Set(['bpl', 'spr', 'blt', 'cop']);
  for (const c of chans) {
    if (!valid.has(c)) throw new Error(`--disable canal desconocido '${c}' (bpl,spr,blt,cop)`);
  }
  return chans;
})();

// Registros custom relevantes para display/scroll/Copper/Sprites (offset en $DFF000).
const REGISTERS = [
  ['VPOSR', 0x004], ['VHPOSR', 0x006], ['INTREQR', 0x01e],
  ['COP1LCH', 0x080], ['COP1LCL', 0x082], ['COPCON', 0x02e], ['DIWSTRT', 0x08e], ['DIWSTOP', 0x090],
  ['DDFSTRT', 0x092], ['DDFSTOP', 0x094], ['DMACON', 0x096], ['CLXCON', 0x098], ['INTENA', 0x09a],
  ['ADKCON', 0x09e],
  ['BPL1PTH', 0x0e0], ['BPL1PTL', 0x0e2], ['BPL2PTH', 0x0e4], ['BPL2PTL', 0x0e6],
  ['BPL3PTH', 0x0e8], ['BPL3PTL', 0x0ea], ['BPL4PTH', 0x0ec], ['BPL4PTL', 0x0ee],
  ['BPL5PTH', 0x0f0], ['BPL5PTL', 0x0f2], ['BPL6PTH', 0x0f4], ['BPL6PTL', 0x0f6],
  ['BPLCON0', 0x100], ['BPLCON1', 0x102], ['BPLCON2', 0x104], ['BPLCON3', 0x106],
  ['BPL1MOD', 0x108], ['BPL2MOD', 0x10a], ['SPR0PTH', 0x120], ['SPR0PTL', 0x122],
  ['COLOR00', 0x180], ['COLOR31', 0x1be],
];
const REG_BY_NAME = new Map(REGISTERS);
const REG_BY_OFFSET = new Map(REGISTERS.map(([n, o]) => [o, n]));
const POKE_OFFSET = (() => {
  if (!POKE_SPEC) return null;
  const name = POKE_SPEC.reg.toUpperCase();
  if (REG_BY_NAME.has(name)) return { name, offset: REG_BY_NAME.get(name) };
  const raw = parseInt(POKE_SPEC.reg, 0);
  if (!Number.isFinite(raw)) throw new Error(`--poke-reg desconocido: ${POKE_SPEC.reg}`);
  const offset = raw <= 0x1fe ? raw & ~1 : (raw - 0xdff000) & ~1;
  return { name: REG_BY_OFFSET.get(offset) ?? `REG_${offset.toString(16)}`, offset };
})();

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const hex = (v, width = 2) => v.toString(16).padStart(width, '0');
const hex32 = (v) => `0x${(v >>> 0).toString(16).padStart(8, '0')}`;

function mapSymbol(symbolName) {
  const mapPath = path.join(ROOT, `out/demos/${DEMO}/${CONFIG_NAME}/${DEMO}.${CONFIG_NAME}.map`);
  if (!fs.existsSync(mapPath)) return null;
  const re = new RegExp(`^\\s*0x([0-9a-fA-F]+)\\s+${symbolName}\\b`);
  for (const line of fs.readFileSync(mapPath, 'utf8').split(/\r?\n/)) {
    const m = line.match(re);
    if (m) return parseInt(m[1], 16);
  }
  return null;
}
function mapSections() {
  const mapPath = path.join(ROOT, `out/demos/${DEMO}/${CONFIG_NAME}/${DEMO}.${CONFIG_NAME}.map`);
  const wanted = new Set(['.text', '.rodata', '.eh_frame', '.data', '.bss']);
  const out = [];
  if (!fs.existsSync(mapPath)) return out;
  for (const line of fs.readFileSync(mapPath, 'utf8').split(/\r?\n/)) {
    const m = line.match(/^(\.[A-Za-z0-9_.]+)\s+0x([0-9a-fA-F]+)\s+0x([0-9a-fA-F]+)/);
    if (!m || !wanted.has(m[1])) continue;
    const start = parseInt(m[2], 16);
    const size = parseInt(m[3], 16);
    if (size > 0) out.push({ start, size, end: start + size });
  }
  return out;
}

function portFree(port) {
  return new Promise((resolve) => {
    const srv = net.createServer();
    srv.once('error', () => resolve(false));
    srv.once('listening', () => srv.close(() => resolve(true)));
    srv.listen(port, '127.0.0.1');
  });
}

async function pickPorts() {
  const explicitSide = parseInt(argValue('--port', ''), 10);
  const explicitGdb = parseInt(argValue('--gdb-port', ''), 10);
  const envSide = parseInt(process.env.WINUAE_SIDE_CHANNEL_PORT || '2346', 10);
  const envGdb = parseInt(process.env.WINUAE_GDB_PORT || '2345', 10);
  let gdb = Number.isFinite(explicitGdb) ? explicitGdb : envGdb;
  let side = Number.isFinite(explicitSide) ? explicitSide : envSide;
  const free = async (g, s) => (await portFree(g)) && (await portFree(s));
  if (await free(gdb, side)) return { gdb, side };
  if (Number.isFinite(explicitGdb) || Number.isFinite(explicitSide)) {
    throw new Error(`puertos ocupados (gdb=${gdb}, side=${side}); elige otro par con --gdb-port/--port`);
  }
  for (let base = 2350; base < 2700; base += 2) {
    if (base === gdb || base + 1 === side) continue;
    if (await free(base, base + 1)) return { gdb: base, side: base + 1 };
  }
  throw new Error('sin par de puertos libre para WinUAE');
}

function crc32(buf) {
  let crc = 0xffffffff;
  for (let i = 0; i < buf.length; i++) {
    crc = CRC_TABLE[(crc ^ buf[i]) & 0xff] ^ (crc >>> 8);
  }
  return (crc ^ 0xffffffff) >>> 0;
}
const CRC_TABLE = (() => {
  const table = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) {
      c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    }
    table[n] = c >>> 0;
  }
  return table;
})();

class SideClient {
  constructor(port) {
    this.port = port;
    this.cmdCount = 0;
  }
  async cmd(command, timeoutMs = 4000) {
    this.cmdCount++;
    const r = await sideChannelCommand(command, this.port, timeoutMs);
    if (!r || r.ok === false || !r.reply) {
      throw new Error(`canal lateral '${command}' fallo: ${r?.error ?? r?.raw ?? 'sin respuesta'}`);
    }
    return r.reply;
  }
  async mem(addr, len) {
    const chunks = [];
    let remaining = len;
    let at = addr;
    while (remaining > 0) {
      const n = Math.min(4096, remaining);
      const reply = await this.cmd(`mem 0x${at.toString(16)} ${n}`, 5000);
      if (typeof reply.data !== 'string' || reply.data.length !== n * 2) {
        throw new Error(`lectura invalida en 0x${at.toString(16)} (${n} B)`);
      }
      chunks.push(Buffer.from(reply.data, 'hex'));
      remaining -= n;
      at += n;
    }
    return Buffer.concat(chunks);
  }
  async action(command) {
    const queued = await this.cmd(command, 4000);
    if (!queued.id) return queued;
    const deadline = Date.now() + 4000;
    while (Date.now() < deadline) {
      const status = await this.cmd(`action status ${queued.id}`, 3000);
      if (status.done === true && status.result) return status.result;
      await sleep(10);
    }
    throw new Error(`accion '${command}' no termino`);
  }
}

const HOST = {
  client: null,
  lockOwner: `hw-trace-${process.pid}`,
  pokeState: null,
};

/// Toma el lock del canal lateral (`assist` o `takeover`) durante `fn` y lo libera siempre.
/// Si el lock esta tomado por otro no se fuerza: se avisa y se aborta.
async function withDebugLock(mode, fn) {
  const status = await HOST.client.cmd('lock status', 2000);
  if (status.locked && status.owner !== HOST.lockOwner) {
    throw new Error(`lock ocupado por '${status.owner}' (${status.mode}); espera o usa otra instancia`);
  }
  const acquired = !status.locked;
  if (acquired) {
    const res = await HOST.client.cmd(`lock acquire ${HOST.lockOwner} ${mode}`, 2000);
    if (res.ok === false) throw new Error(`no se pudo tomar ${mode}: ${JSON.stringify(res)}`);
  }
  try {
    return await fn();
  } finally {
    if (acquired) await HOST.client.cmd(`lock release ${HOST.lockOwner}`, 2000).catch(() => {});
  }
}

async function setRenderChannels(chans, on) {
  await withDebugLock('takeover', async () => {
    const result = await HOST.client.action(`render ${chans.join(',')} ${on ? 'on' : 'off'}`);
    if (result.ok === false) {
      throw new Error(`render ${chans.join(',')} fallo: ${JSON.stringify(result)}`);
    }
  });
  return HOST.client.cmd('render status', 2000);
}

async function resolveRunStatusAddr(side) {
  const linked = mapSymbol('g_eng_run_status');
  if (linked === null) return null;
  const ms = mapSections();
  let state = null;
  for (let attempt = 0; attempt < 20 && !state?.sections; attempt++) {
    try {
      state = await side.cmd('state', 3000);
    } catch {
      state = null;
    }
    if (!state?.sections) await sleep(250);
  }
  const rs = state?.sections;
  if (!Array.isArray(rs) || rs.length === 0) return null;
  const plausible = async (addr) => {
    if (!addr) return false;
    try {
      const st = await side.cmd(`runstatus 0x${addr.toString(16)}`, 2000);
      return st.magic === '0x454e4752' && st.version === 1;
    } catch {
      return false;
    }
  };
  const cand = ms.find((s) => linked >= s.start && linked < s.end);
  const off = cand ? linked - cand.start : linked - 0x400;
  if (cand) {
    const idx = ms.indexOf(cand);
    if (rs.length > idx) {
      const a = parseInt(rs[idx], 16) + off;
      if (await plausible(a)) return a;
    }
  }
  for (const sec of rs) {
    const a = parseInt(sec, 16) + off;
    if (await plausible(a)) return a;
  }
  for (const sec of rs) {
    const a = parseInt(sec, 16);
    if (await plausible(a)) return a;
  }
  if (rs.length) {
    const lo = Math.min(...rs.map((v) => parseInt(v, 16)));
    const hi = Math.max(...rs.map((v) => parseInt(v, 16))) + 0x8000;
    for (let base = lo; base < hi; base += 0x1000) {
      let hexData;
      try {
        hexData = (await side.cmd(`mem 0x${base.toString(16)} 4096`, 2500)).data;
      } catch {
        continue;
      }
      if (typeof hexData !== 'string') continue;
      for (let from = 0; ; from += 2) {
        const j = hexData.indexOf('454e4752', from);
        if (j < 0) break;
        if ((j & 1) === 0 && (await plausible(base + (j >> 1)))) return base + (j >> 1);
      }
    }
  }
  return null;
}

function decodeRegisters(raw) {
  const regs = {};
  for (const [name, offset] of REGISTERS) regs[name] = raw.readUInt16BE(offset);
  return regs;
}

/// Lee los registros custom vivos (`$DFF000-$DFF1FE`, 510 bytes: el ultimo word del bloque no
/// es legible por el stub) con una lectura `mem` del canal lateral. El stub refresca la
/// instantanea al empezar cada lectura (`WinUAE-DBG/od-win32/barto_gdbserver.cpp:908-926`).
async function captureFrameRegs(side) {
  const reply = await side.cmd('mem 0xdff000 510', 4000);
  if (typeof reply.data !== 'string' || reply.data.length < 0x1fe * 2) {
    throw new Error('lectura invalida de registros custom (mem dff000 510)');
  }
  return Buffer.from(reply.data, 'hex');
}

const CRC_HEIGHT = 256;

/// CRC32 del framebuffer activo segun los registros custom del frame:
/// - ancho de fila por DDFSTRT/DDFSTOP (20 words = 40 B en 320 lores; x2 en hires);
/// - `mod` de BPL1MOD/BPL2MOD: `> 0` => layout interleaved por filas (el engine Amiga
///   coloca los planos de cada fila contiguos desde BPL1PT y salta con `mod`), asi que
///   el frame completo es `rowBytes * planes * 256` bytes contiguos desde BPL1PT;
/// - `mod == 0` y punteros de plano separados `rowBytes * 256` => planar (un bloque por plano).
/// Se excluyen los 512 bytes de custom regs (no son parte del bitmap).
function framebufferLayout(regs) {
  const bplcon0 = regs.BPLCON0;
  const planes = (bplcon0 >> 12) & 7;
  const hires = (bplcon0 & 0x8000) !== 0;
  const ddStart = regs.DDFSTRT & 0xfe;
  const ddStop = regs.DDFSTOP & 0xfe;
  let rowBytes = (((ddStop - ddStart) >> 2) + 2) & ~1;
  if (!(rowBytes >= 16 && rowBytes <= 200)) rowBytes = 40;
  if (hires) rowBytes *= 2;
  const mod1 = regs.BPL1MOD & 0xfffe;
  const mod2 = regs.BPL2MOD & 0xfffe;
  const ptr = (p) => {
    const hi = regs[`BPL${p}PTH`] ?? 0;
    const lo = regs[`BPL${p}PTL`] ?? 0;
    return ((hi << 16) | lo) & 0x0007fffe;
  };
  const bpl1 = ptr(1);
  const bpl2 = planes > 1 ? ptr(2) : bpl1;
  let layout = 'interleaved';
  if (planes === 1) {
    layout = 'single';
  } else if (mod1 === 0 && mod2 === 0 && bpl2 === ((bpl1 + rowBytes * CRC_HEIGHT) & 0x0007fffe)) {
    layout = 'planar';
  }
  return { planes, hires, rowBytes, layout, ptr, bpl1 };
}

async function framebufferCrc(side, regs) {
  const info = framebufferLayout(regs);
  if (info.planes === 0) return { crc: null, reason: 'sin planos (BPLCON0)' };
  if (info.bpl1 === 0) return { crc: null, reason: 'BPL1PT nulo' };
  try {
    let buf;
    if (info.layout === 'planar') {
      const parts = [];
      for (let p = 1; p <= info.planes; p++) {
        const pPtr = info.ptr(p);
        if (pPtr === 0) return { crc: null, reason: `BPL${p}PT nulo` };
        parts.push(await side.mem(pPtr, info.rowBytes * CRC_HEIGHT));
      }
      buf = Buffer.concat(parts);
    } else {
      buf = await side.mem(info.bpl1, info.rowBytes * info.planes * CRC_HEIGHT);
    }
    return {
      crc: hex32(crc32(buf)),
      bytes: buf.length,
      planes: info.planes,
      hires: info.hires,
      layout: info.layout,
      rowBytes: info.rowBytes,
      base: hex32(info.bpl1),
    };
  } catch (error) {
    return { crc: null, reason: error instanceof Error ? error.message : String(error) };
  }
}

async function readRunStatus(side, addr) {
  const st = await side.cmd(`runstatus 0x${addr.toString(16)}`, 2000);
  if (st.magic !== '0x454e4752' || st.version !== 1) {
    throw new Error(`runstatus invalido en ${hex32(addr)}`);
  }
  return st;
}

async function collectSample(side, runStatusAddr, seq, includeRaw) {
  const before = await readRunStatus(side, runStatusAddr);
  const raw = await captureFrameRegs(side);
  const regs = decodeRegisters(raw);
  const fb = DO_CRC ? await framebufferCrc(side, regs) : { crc: null, reason: '--no-crc' };
  const after = await readRunStatus(side, runStatusAddr);
  const sample = {
    kind: 'sample',
    seq,
    atMs: Date.now(),
    state: before.state,
    frame: before.frame,
    frameAfter: after.frame,
    detail: before.detail,
    regs,
    fbCrc: fb.crc,
  };
  if (includeRaw) {
    sample.customHex = raw.toString('hex');
  }
  if (fb.crc !== null) {
    Object.assign(sample, {
      fbBytes: fb.bytes,
      fbPlanes: fb.planes,
      fbHires: fb.hires,
      fbLayout: fb.layout,
      fbBase: fb.base,
    });
  } else if (fb.reason) {
    sample.fbCrcError = fb.reason;
  }
  return sample;
}

async function applyPoke(side, originalValue) {
  const value = POKE_SPEC ? POKE_SPEC.value : 0;
  const hi = (value >> 8) & 0xff;
  const lo = value & 0xff;
  const addr = 0xdff000 + POKE_OFFSET.offset;
  const result = await withDebugLock('takeover', () =>
    side.action(`poke 0x${addr.toString(16)} ${hex(hi)}${hex(lo)} hw-trace-${POKE_OFFSET.name}`),
  );
  if (result.ok === false) {
    throw new Error(`poke fallo en 0x${addr.toString(16)}: ${JSON.stringify(result)}`);
  }
  HOST.pokeState = {
    name: POKE_OFFSET.name,
    address: hex32(addr),
    originalValue,
  };
  return {
    reg: POKE_OFFSET.name,
    address: hex32(addr),
    value: `0x${hex(value, 4)}`,
    writeId: result.writeId ?? null,
  };
}

async function restorePoke(side) {
  if (HOST.pokeState === null) return null;
  const st = HOST.pokeState;
  HOST.pokeState = null;
  const b = `${hex((st.originalValue >> 8) & 0xff)}${hex(st.originalValue & 0xff)}`;
  const result = await withDebugLock('takeover', () =>
    side.action(`poke ${st.address} ${b} hw-trace-restore-${st.name}`),
  );
  return result.ok === false
    ? { ok: false, error: result.error ?? JSON.stringify(result) }
    : { ok: true, restored: `0x${hex(st.originalValue, 4)}` };
}

async function runWatch(protocol) {
  if (!WATCH_SPEC) return null;
  const spec = `watch ${WATCH_SPEC.addr.toString(16)} ${WATCH_SPEC.access} size=16 src=${WATCH_SPEC.source}`;
  const out = { spec, hit: false };
  try {
    const setReply = Buffer.from(await protocol.sendMonitorCommand(spec, 10000), 'hex').toString('utf8');
    out.setReply = setReply.trim();
    try {
      const stop = await protocol.waitForStop(WATCH_TIMEOUT_MS);
      out.hit = true;
      out.stop = stop;
      const last = Buffer.from(await protocol.sendMonitorCommand('watch last', 10000), 'hex').toString('utf8');
      out.last = last.trim();
    } catch (error) {
      out.hit = false;
      out.timeout = true;
      out.error = error instanceof Error ? error.message : String(error);
    }
    await protocol.sendMonitorCommand('watch clear', 10000).catch(() => {});
    if (out.hit) await protocol.continue().catch(() => {});
  } catch (error) {
    out.error = error instanceof Error ? error.message : String(error);
  }
  return out;
}

function compareTraces(prevPath, samples) {
  if (!fs.existsSync(prevPath)) throw new Error(`--compare: no existe ${prevPath}`);
  const text = fs.readFileSync(prevPath, 'utf8');
  let prev = [];
  try {
    const parsed = JSON.parse(text);
    if (Array.isArray(parsed.samples)) prev = parsed.samples;
  } catch {
    for (const line of text.split(/\r?\n/)) {
      if (!line.trim()) continue;
      const obj = JSON.parse(line);
      if (obj.kind === 'sample') prev.push(obj);
    }
  }
  const regDiffs = [];
  let crcDiffs = 0;
  const n = Math.min(prev.length, samples.length);
  for (let i = 0; i < n; i++) {
    const a = prev[i];
    const b = samples[i];
    if ((a.fbCrc ?? null) !== (b.fbCrc ?? null)) crcDiffs++;
    const names = new Set([...Object.keys(a.regs ?? {}), ...Object.keys(b.regs ?? {})]);
    for (const name of names) {
      if ((a.regs?.[name] ?? null) !== (b.regs?.[name] ?? null)) {
        if (regDiffs.length < 32) {
          regDiffs.push({ seq: i, reg: name, from: a.regs?.[name] ?? null, to: b.regs?.[name] ?? null });
        }
      }
    }
  }
  return {
    prev: prevPath,
    prevSamples: prev.length,
    samplesCompared: n,
    identical: regDiffs.length === 0 && crcDiffs === 0 && prev.length === samples.length,
    regDiffs,
    crcDiffs,
  };
}

function fileShaOrEmpty(p) {
  try {
    return fs.existsSync(p) ? fs.statSync(p).size : 0;
  } catch {
    return 0;
  }
}

async function main() {
  const ports = await pickPorts();
  process.env.WINUAE_GDB_PORT = String(ports.gdb);
  process.env.WINUAE_SIDE_CHANNEL_PORT = String(ports.side);
  const runDir = path.join(ROOT, `out/run/${DEMO}/${CONFIG_NAME}`);
  const runnerUae = path.join(runDir, 'runner.uae');
  const builtExe = path.join(ROOT, `out/demos/${DEMO}/${CONFIG_NAME}/${DEMO}.${CONFIG_NAME}.exe`);
  if (!fs.existsSync(runnerUae)) {
    throw new Error(`falta ${runnerUae}; ejecuta una vez: bash tools/run/run-demo.sh ${DEMO} --config ${CONFIG_NAME} --wait-ms 500`);
  }
  if (!fs.existsSync(builtExe)) {
    throw new Error(`falta ${builtExe}; compila: bash tools/build/build-demo.sh ${DEMO} ${CONFIG_NAME.includes('release') ? '--release' : '--debug'}`);
  }
  const stagedDir = path.join(runDir, 'dh1');
  fs.mkdirSync(stagedDir, { recursive: true });
  fs.copyFileSync(builtExe, path.join(stagedDir, 'a.exe'));

  const extBase = `${process.env.USERPROFILE || process.env.HOME || ''}/.vscode/extensions`;
  let extBin = `${extBase}/bartmanabyss.amiga-debug-1.8.2/bin`;
  try {
    const dirs = fs.readdirSync(extBase).filter((d) => d.startsWith('bartmanabyss.amiga-debug-')).sort();
    if (dirs.length) extBin = `${extBase}/${dirs[dirs.length - 1]}/bin`;
  } catch { /* fallback */ }
  const ownWinUae = path.resolve(ROOT, '../WinUAE-DBG/bin');
  const winuaePath = process.env.AMIGA_WINUAE_PATH
    || (fs.existsSync(path.join(ownWinUae, 'winuae-gdb.exe')) ? ownWinUae : `${extBin}/win32`);
  const conn = new WinUAEConnection({
    winuaePath: winuaePath.replace(/\\/g, '/'),
    configFile: runnerUae.replace(/\\/g, '/'),
    gdbPort: ports.gdb,
  });
  const side = new SideClient(ports.side);
  HOST.client = side;
  let exitCode = 0;
  let samples = [];
  let protocol = null;
  try {
    await conn.connect({ forceBreak: false, initializeStopped: true });
    protocol = conn.getProtocol();
    await protocol.continue();

    let runStatusAddr = null;
    const readyDeadline = Date.now() + 60000;
    let ready = null;
    while (Date.now() < readyDeadline) {
      try {
        if (runStatusAddr === null) runStatusAddr = await resolveRunStatusAddr(side);
        if (runStatusAddr !== null) {
          ready = await readRunStatus(side, runStatusAddr);
          if (ready.state === 3) break;
          if (ready.state === 4) throw new Error(`la demo termino en FAILED (detail=${hex32(ready.detail)})`);
        }
      } catch (error) {
        if (String(error?.message || error).includes('FAILED')) throw error;
      }
      await sleep(250);
    }
    if (ready?.state !== 3) {
      throw new Error(`timeout esperando READY (state=${ready?.state ?? '?'}, frame=${ready?.frame ?? '?'})`);
    }
    if (DELAY_MS > 0) await sleep(DELAY_MS);

    const renderStatus = await side.cmd('render status', 2000);
    let disabledReport = null;
    let disableActive = false;
    const disableAt = DISABLE_CHANS ? BASELINE : Number.POSITIVE_INFINITY;
    const enableAt = DISABLE_CHANS ? BASELINE + DISABLED_FRAMES : Number.POSITIVE_INFINITY;
    const pokeAt = POKE_SPEC ? POKE_SPEC.at : Number.POSITIVE_INFINITY;
    const rollbackAt = POKE_SPEC ? POKE_SPEC.at + 2 : Number.POSITIVE_INFINITY;
    let rollbackReport = null;
    let lastFrame = null;
    let poked = null;

    for (let seq = 0; seq < FRAMES; seq++) {
      if (seq === disableAt && DISABLE_CHANS && !disableActive) {
        if (HOST.pokeState !== null) {
          // El lock takeover es unico: los pokes/restauraciones se completan antes de cambiar canales.
          rollbackReport = await restorePoke(side);
        }
        const status = await setRenderChannels(DISABLE_CHANS, false);
        disableActive = true;
        disabledReport = {
          channels: DISABLE_CHANS,
          statusBefore: renderStatus,
          statusDuring: status,
          atSeq: seq,
        };
      }
      if (seq === enableAt && disableActive) {
        const status = await setRenderChannels(DISABLE_CHANS, true);
        disableActive = false;
        disabledReport.statusAfter = status;
        disabledReport.atSeqEnd = seq;
      }
      if (seq === rollbackAt && POKE_SPEC && HOST.pokeState !== null) {
        rollbackReport = await restorePoke(side);
      }
      if (seq === pokeAt && POKE_SPEC) {
        const before = samples.length > 0 ? samples[samples.length - 1] : null;
        poked = await applyPoke(side, before ? (before.regs[POKE_OFFSET.name] ?? 0) : 0);
      }
      if (lastFrame !== null) {
        const waitDeadline = Date.now() + 1000;
        while (Date.now() < waitDeadline) {
          try {
            const st = await readRunStatus(side, runStatusAddr);
            if (st.frame !== lastFrame) break;
          } catch { /* reintento */ }
          await sleep(5);
        }
      }
      if (INTERVAL_MS > 0) await sleep(INTERVAL_MS);
      const sample = await collectSample(side, runStatusAddr, seq, RAW_REGS);
      samples.push(sample);
      lastFrame = sample.frame;
    }
    if (POKE_SPEC && HOST.pokeState !== null) rollbackReport = await restorePoke(side);
    if (disableActive) {
      const status = await setRenderChannels(DISABLE_CHANS, true);
      disabledReport.statusAfter = status;
    }
    const watchReport = WATCH_SPEC ? await runWatch(protocol) : null;

    // Resumen: cambios por registro y CRCs distintos a lo largo de la traza.
    const changeMap = {};
    for (const [name] of REGISTERS) {
      const values = samples.map((s) => s.regs[name]);
      if (new Set(values).size > 1) changeMap[name] = values;
    }
    const uniqueCrc = [];
    for (const s of samples) {
      if (s.fbCrc && !uniqueCrc.includes(s.fbCrc)) uniqueCrc.push(s.fbCrc);
    }
    const summaryBase = {
      demo: DEMO,
      config: CONFIG_NAME,
      port: ports.side,
      gdbPort: ports.gdb,
      runStatusAddress: hex32(runStatusAddr),
      samples: samples.length,
      frames: {
        first: samples[0]?.frame ?? null,
        last: samples[samples.length - 1]?.frame ?? null,
      },
      registerChanges: changeMap,
      fbCrc: {
        enabled: DO_CRC,
        unique: uniqueCrc.length,
        values: uniqueCrc,
        errors: samples.filter((s) => s.fbCrcError).map((s) => s.fbCrcError),
      },
      disable: disabledReport,
      poke: poked ? { ...poked, rollback: rollbackReport } : null,
      watch: watchReport,
      compare: COMPARE_PATH ? compareTraces(COMPARE_PATH, samples) : null,
    };
    const changes = Object.keys(changeMap).sort();
    summaryBase.changedRegisters = changes;
    if (changes.length > 0) summaryBase.changeDetected = true;

    if (EXPECT_CHANGE) {
      const expected = EXPECT_CHANGE.toUpperCase();
      const observed = changes.includes(expected);
      summaryBase.expectChange = { register: expected, observed };
      if (!observed) exitCode = 3;
    }

    fs.mkdirSync(path.dirname(OUT_PATH), { recursive: true });
    const header = {
      kind: 'header',
      tool: 'hw-trace',
      demo: DEMO,
      config: CONFIG_NAME,
      createdAt: new Date().toISOString(),
      port: ports.side,
      runStatusAddress: hex32(runStatusAddr),
      registers: REGISTERS.map(([name]) => name),
      exeBytes: fileShaOrEmpty(builtExe),
    };
    const lines = [JSON.stringify(header), ...samples.map((s) => JSON.stringify(s))];
    fs.writeFileSync(OUT_PATH, `${lines.join('\n')}\n`, 'utf8');
    summaryBase.out = OUT_PATH;

    if (JSON_OUT) {
      console.log(JSON.stringify(summaryBase));
    } else {
      console.log(`[hw-trace] ${DEMO}/${CONFIG_NAME} READY runStatus=${hex32(runStatusAddr)} puertos gdb=${ports.gdb} side=${ports.side}`);
      console.log(`[hw-trace] ${samples.length} muestras, frames ${summaryBase.frames.first}..${summaryBase.frames.last}, CRC unicos=${uniqueCrc.length}`);
      console.log(`[hw-trace] registros que cambian: ${changes.length ? changes.join(',') : '(ninguno)'}`);
      if (disabledReport) {
        console.log(`[hw-trace] render off ${disabledReport.channels.join(',')} en seq=${disabledReport.atSeq} -> status bpl=${disabledReport.statusDuring.bpl} spr=${disabledReport.statusDuring.spr} blt=${disabledReport.statusDuring.blt} cop=${disabledReport.statusDuring.cop}`);
      }
      if (poked) {
        console.log(`[hw-trace] poke ${poked.reg}=${poked.value} writeId=${poked.writeId} rollback=${rollbackReport?.ok ? 'ok' : 'pendiente/error'}`);
      }
      if (watchReport) {
        console.log(`[hw-trace] watch ${watchReport.spec}: ${watchReport.hit ? `hit (${watchReport.last || watchReport.stop})` : `sin impacto (${watchReport.error || 'timeout'})`}`);
      }
      if (summaryBase.compare) {
        console.log(`[hw-trace] compare ${summaryBase.compare.prev}: ${summaryBase.compare.identical ? 'identica' : `diffs regs=${summaryBase.compare.regDiffs.length} crc=${summaryBase.compare.crcDiffs}`}`);
      }
      if (summaryBase.expectChange) {
        console.log(`[hw-trace] expect-change ${summaryBase.expectChange.register}: ${summaryBase.expectChange.observed ? 'PASS' : 'FAIL'}`);
      }
      console.log(`[hw-trace] NDJSON: ${OUT_PATH}`);
    }
  } catch (error) {
    console.error(`[hw-trace] ${error instanceof Error ? error.message : String(error)}`);
    exitCode = exitCode === 0 ? 1 : exitCode;
  } finally {
    // Restauracion defensiva: canales y poke deben quedar como estaban aunque falle la captura.
    try {
      if (HOST.pokeState !== null) await restorePoke(side);
    } catch { /* noop */ }
    try {
      if (DISABLE_CHANS && HOST.client) {
        const st = await side.cmd('render status', 2000).catch(() => null);
        if (st && DISABLE_CHANS.some((c) => st[c] === false)) {
          await setRenderChannels(DISABLE_CHANS, true);
        }
      }
    } catch { /* noop */ }
    try {
      await conn.disconnect(true);
    } catch { /* noop */ }
  }
  process.exit(exitCode);
}

main().catch((error) => {
  console.error(`[hw-trace] ${error instanceof Error ? error.message : String(error)}`);
  process.exit(1);
});
