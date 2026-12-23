#!/usr/bin/env node
import * as fs from 'fs';
import * as net from 'net';
import * as path from 'path';
import { spawnSync } from 'node:child_process';
import { pathToFileURL } from 'url';
import { repoRoot } from '../lib/paths.js';
import { isStrictReadyEnabled, readHunkCount, resolveStrictDataHunkAddress } from './run-status-resolver.js';
const root = repoRoot(import.meta.url);
// El conector de WinUAE (repo hermano mcp-winuae-emu) vive junto al repositorio.
// Se importa dinamicamente desde la raiz para que la ruta valga tanto en el
// fuente como en dist/ (compilar anade un nivel de directorio).
const mcpWinuae = await import(pathToFileURL(path.join(path.dirname(root), 'mcp-winuae-emu', 'dist', 'winuae-connection.js')).href);
const { WinUAEConnection } = mcpWinuae;
function argValue(name, fallback = undefined) {
    const index = process.argv.indexOf(name);
    if (index < 0 || index + 1 >= process.argv.length) {
        return fallback;
    }
    const value = process.argv[index + 1];
    // Guardarrail: si el "valor" es otro flag (`--algo`) es un error de orden (p. ej.
    // `--screenshot --allow-timeout-fallback`); no lo consumimos como ruta y avisamos.
    if (value.startsWith('--')) {
        console.error(`[run-demo] aviso: '${name}' va seguido de '${value}' (revisa el orden de argumentos); se usa el valor por defecto.`);
        return fallback;
    }
    return value;
}
function hasArg(name) {
    return process.argv.includes(name);
}
// --protect <target>,<block|set:VALUE>[,size]  (repetible)
// target: simbolo del .map o direccion hex 0x... . El simbolo se resuelve a
// direccion runtime tras READY (relocacion por canal lateral). size: 8|16|32.
// Tambien lee ENG_PROTECT_SPECS (espacios entre specs) para propagarse desde
// tools/test-regression.sh a los analyze-sequence.sh sin tocar sus args.
function parseProtectSpecs() {
    const specs = [];
    const envSpecs = (process.env.ENG_PROTECT_SPECS || '').trim();
    if (envSpecs) {
        for (const part of envSpecs.split(/\s+/))
            specs.push(part);
    }
    process.argv.forEach((value, index) => {
        if (value !== '--protect')
            return;
        const spec = process.argv[index + 1];
        if (spec)
            specs.push(spec);
    });
    const parsed = [];
    for (const spec of specs) {
        const parts = spec.split(',').map((part) => part.trim());
        const target = parts[0];
        const mode = parts[1] || 'block';
        const size = parts.length > 2 ? parseInt(parts[2], 10) : 16;
        if (!target)
            throw new Error(`--protect target vacio: ${spec}`);
        if (mode !== 'block' && !/^set:0x[0-9a-fA-F]+$/.test(mode)) {
            throw new Error(`--protect mode debe ser 'block' o 'set:0xVALUE': ${spec}`);
        }
        if (![8, 16, 32].includes(size))
            throw new Error(`--protect size debe ser 8|16|32: ${spec}`);
        parsed.push({ target, mode, size });
    }
    return parsed;
}
function sleep(ms) {
    return new Promise((resolve) => setTimeout(resolve, ms));
}
function parsePoint(text, name) {
    const match = String(text ?? '').match(/^\s*(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)\s*$/);
    if (!match) {
        throw new Error(`${name} debe tener formato x,y. Ejemplo: ${name} 32,32`);
    }
    return { x: Number(match[1]), y: Number(match[2]) };
}
function clampInt(value, min, max) {
    return Math.max(min, Math.min(max, Math.round(value)));
}
function lerp(a, b, t) {
    return a + (b - a) * t;
}
function curvePoint(from, control, to, t) {
    if (!control) {
        return { x: lerp(from.x, to.x, t), y: lerp(from.y, to.y, t) };
    }
    const ab = { x: lerp(from.x, control.x, t), y: lerp(from.y, control.y, t) };
    const bc = { x: lerp(control.x, to.x, t), y: lerp(control.y, to.y, t) };
    return { x: lerp(ab.x, bc.x, t), y: lerp(ab.y, bc.y, t) };
}
function buildMousePathFromArgs() {
    const fromText = argValue('--mouse-from');
    const toText = argValue('--mouse-to');
    if (!fromText && !toText) {
        return [];
    }
    if (!fromText || !toText) {
        throw new Error('Para automatizar raton hacen falta --mouse-from y --mouse-to.');
    }
    const from = parsePoint(fromText, '--mouse-from');
    const to = parsePoint(toText, '--mouse-to');
    const control = argValue('--mouse-control') ? parsePoint(argValue('--mouse-control'), '--mouse-control') : null;
    const steps = Math.max(1, parseInt(argValue('--mouse-steps', '48'), 10));
    const maxX = parseInt(argValue('--mouse-max-x', '319'), 10);
    const maxY = parseInt(argValue('--mouse-max-y', '255'), 10);
    const points = [];
    // These are Amiga display coordinates consumed by WinUAE monitor commands.
    // The Windows cursor is never moved: the emulated mouse receives synthetic
    // absolute positions through the debugger channel while the host pointer is
    // free to remain wherever the user left it.
    for (let i = 0; i <= steps; i++) {
        const p = curvePoint(from, control, to, i / steps);
        points.push({
            x: clampInt(p.x, 0, maxX),
            y: clampInt(p.y, 0, maxY),
        });
    }
    return points;
}
function easeInOut(t) {
    return t < 0.5 ? 2 * t * t : 1 - Math.pow(-2 * t + 2, 2) / 2;
}
function buildMouseRouteFromArgs() {
    const text = argValue('--mouse-route', '');
    if (text === '') {
        return [];
    }
    const maxX = parseInt(argValue('--mouse-max-x', '319'), 10);
    const maxY = parseInt(argValue('--mouse-max-y', '255'), 10);
    const stepsPerSegment = Math.max(3, parseInt(argValue('--mouse-steps-per-segment', '24'), 10));
    const arc = Math.max(0, Math.min(0.45, parseFloat(argValue('--mouse-arc', '0.18'))));
    const ease = argValue('--mouse-ease', 'inout') === 'linear' ? (t) => t : easeInOut;
    const dwellMs = Math.max(0, parseInt(argValue('--mouse-dwell-ms', '120'), 10));
    const clickEach = hasArg('--mouse-click-waypoints');
    const fromText = argValue('--mouse-from', '');
    const start = fromText ? parsePoint(fromText, '--mouse-from') : { x: 160, y: 128 };
    const waypoints = text
        .split(';')
        .map((chunk) => chunk.trim())
        .filter((chunk) => chunk !== '')
        .map((chunk) => {
        const [xs, ys] = chunk.split(',');
        const x = parseInt(xs, 10);
        const y = parseInt(ys, 10);
        if (!Number.isInteger(x) || !Number.isInteger(y)) {
            throw new Error(`--mouse-route: waypoint invalido '${chunk}' (formato "X,Y;X,Y;...")`);
        }
        return { x: clampInt(x, 0, maxX), y: clampInt(y, 0, maxY) };
    });
    if (waypoints.length === 0) {
        throw new Error('--mouse-route necesita al menos un waypoint X,Y.');
    }
    const points = [];
    let prev = { x: clampInt(start.x, 0, maxX), y: clampInt(start.y, 0, maxY) };
    let arcSign = 1;
    for (const wp of waypoints) {
        const dx = wp.x - prev.x;
        const dy = wp.y - prev.y;
        const dist = Math.hypot(dx, dy);
        // Muestreo proporcional a la distancia (un punto cada ~6 px) y arco perpendicular
        // alterno: cada tramo se curva como un gesto, no como una recta.
        const steps = Math.max(3, Math.min(stepsPerSegment, Math.round(dist / 6)));
        const nx = dist > 0 ? (-dy / dist) * arcSign * arc * dist : 0;
        const ny = dist > 0 ? (dx / dist) * arcSign * arc * dist : 0;
        const ctrl = { x: (prev.x + wp.x) / 2 + nx, y: (prev.y + wp.y) / 2 + ny };
        for (let i = 1; i <= steps; i++) {
            const t = ease(i / steps);
            const p = curvePoint(prev, ctrl, wp, t);
            points.push({ x: clampInt(p.x, 0, maxX), y: clampInt(p.y, 0, maxY) });
        }
        const landing = points[points.length - 1];
        if (landing) {
            if (dwellMs > 0) {
                landing.dwellAfterMs = dwellMs;
            }
            if (clickEach) {
                landing.clickAfter = true;
            }
        }
        prev = wp;
        arcSign = -arcSign;
    }
    return points;
}
function escapeRegExp(value) {
    return value.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}
function setConfigValue(configText, key, value) {
    const line = `${key}=${value}`;
    const re = new RegExp(`^${escapeRegExp(key)}=.*$`, 'm');
    if (re.test(configText)) {
        return configText.replace(re, line);
    }
    return `${configText.replace(/\s*$/, '')}\r\n${line}\r\n`;
}
function findExtensionRoot() {
    if (process.env.AMIGA_DEBUG_EXT && fs.existsSync(process.env.AMIGA_DEBUG_EXT)) {
        return path.resolve(process.env.AMIGA_DEBUG_EXT);
    }
    // Version-agnostic: pick the highest bartmanabyss.amiga-debug-* installed.
    // Do NOT hardcode a version; it changed between machines (1.7.9, 1.8.1, ...).
    const bases = [
        path.join(process.env.USERPROFILE || '', '.cursor/extensions'),
        path.join(process.env.USERPROFILE || '', '.vscode/extensions'),
    ];
    let best = '';
    let bestDir = null;
    for (const base of bases) {
        if (!fs.existsSync(base))
            continue;
        for (const entry of fs.readdirSync(base)) {
            const m = /^bartmanabyss\.amiga-debug-(.+)$/.exec(entry);
            if (!m)
                continue;
            const candidate = path.join(base, entry);
            if (!fs.existsSync(path.join(candidate, 'bin/win32/winuae-gdb.exe')))
                continue;
            if (m[1] > best) {
                best = m[1];
                bestDir = candidate;
            }
        }
    }
    if (bestDir)
        return bestDir;
    throw new Error('No se encontro la extension bartmanabyss.amiga-debug-*.');
}
/// Directorio del emulador (contiene `winuae-gdb.exe`). Prioridad:
///   1. `WINUAE_GDB_DIR` (override explicito).
///   2. Nuestro fork `../WinUAE-DBG/bin` (side-channel + parches GDB del repo).
///   3. La extension `bartmanabyss.amiga-debug-*` (su WinUAE stock).
/// Asi actualizar la extension NO nos cambia el emulador por el stock de Bartman.
function findWinuaeDir(extensionRoot) {
    const override = process.env.WINUAE_GDB_DIR;
    if (override && fs.existsSync(path.join(override, 'winuae-gdb.exe'))) {
        return path.resolve(override);
    }
    const own = path.resolve(path.join(root, '..', 'WinUAE-DBG', 'bin'));
    if (fs.existsSync(path.join(own, 'winuae-gdb.exe'))) {
        return own;
    }
    return path.join(extensionRoot, 'bin/win32');
}
function patchConfig(configText, extensionRoot, stagedOutDir, warpEnabled, immediateBlits, cd32Pad = false) {
    const dh0 = path.join(extensionRoot, 'bin/dh0');
    const normalizedDh0 = dh0.replace(/\//g, '\\');
    const normalizedOut = stagedOutDir.replace(/\//g, '\\');
    let out = configText;
    out = out.replace(/^filesystem=rw,dh0:.*$/m, `filesystem=rw,dh0:${normalizedDh0}`);
    // Maquina emulada: por defecto la de la config base (A500 512K+512K sin Fast, stock).
    // Se puede cambiar por entorno para probar A1200/A4000 (u otras) sin tocar la config:
    //   WINUAE_QUICKSTART=a1200,0  WINUAE_KICKSTART=c:/Amiga/KICK31.rom
    // (ojo: `TARGET_MACHINE` del build cambia el CODIGO, no la maquina emulada).
    if (process.env.WINUAE_QUICKSTART) {
        out = setConfigValue(out, 'quickstart', process.env.WINUAE_QUICKSTART);
    }
    // Overrides de RAM (unidades de 512 KB para chip/bogo, como el .uae de WinUAE).
    // Sirven para demos que necesitan mas Chip del que deja el quickstart por defecto.
    //   WINUAE_CHIPMEM=2  -> 1 MB Chip
    //   WINUAE_BOGOMEM=1  -> 512 KB Slow
    if (process.env.WINUAE_CHIPMEM) {
        out = setConfigValue(out, 'chipmem_size', process.env.WINUAE_CHIPMEM);
    }
    if (process.env.WINUAE_BOGOMEM) {
        out = setConfigValue(out, 'bogomem_size', process.env.WINUAE_BOGOMEM);
    }
    if (process.env.WINUAE_KICKSTART) {
        out = setConfigValue(out, 'kickstart_rom_file', process.env.WINUAE_KICKSTART);
    }
    // CD32 (y otras placas con ROM extendida) requieren ademas el fichero de ROM extendida.
    //   WINUAE_KICKSTART_EXT=C:/amiga/CD32_EXT.rom
    if (process.env.WINUAE_KICKSTART_EXT) {
        out = setConfigValue(out, 'kickstart_ext_rom_file', process.env.WINUAE_KICKSTART_EXT);
    }
    // Medicion a velocidad plena: `WINUAE_NO_CYCLE_EXACT=1` relaja el modo mas pesado del emulador
    // (cycle_exact + cpu_memory + blitter). Util para separar el coste real del codigo del techo
    // del emulador cycle-exact.
    if (process.env.WINUAE_NO_CYCLE_EXACT) {
        out = setConfigValue(out, 'cycle_exact', 'false');
        out = setConfigValue(out, 'cpu_cycle_exact', 'false');
        out = setConfigValue(out, 'cpu_memory_cycle_exact', 'false');
        out = setConfigValue(out, 'blitter_cycle_exact', 'false');
    }
    // La maquina emulada debe tener la MISMA CPU que espera el codigo compilado:
    // A1200 y CD32 son 68020; A4000 es 68030. Si el quickstart no la fija (p. ej.
    // con KS 1.3), el binario `-m68020`/`-m68030` daria instruccion ilegal. Forzar
    // `cpu_model` segun el modelo (no forzar 68020 en A4000: rompe el arranque).
    const qs = process.env.WINUAE_QUICKSTART || '';
    let forcedCpu = '';
    if (/a1200|cd32/i.test(qs)) {
        forcedCpu = '68020';
    }
    else if (/a4000/i.test(qs)) {
        forcedCpu = '68030';
    }
    if (forcedCpu !== '') {
        out = setConfigValue(out, 'cpu_model', forcedCpu);
        out = setConfigValue(out, 'fpu_model', 'none');
        out = setConfigValue(out, 'cpu_compatible', 'false');
        out = setConfigValue(out, 'cpu_24bit_addressing', 'false');
    }
    if (/^filesystem2=rw,dh1:.*$/m.test(out)) {
        out = out.replace(/^filesystem2=rw,dh1:.*$/m, `filesystem2=rw,dh1:dh1:${normalizedOut},-128`);
    }
    else {
        out += `\r\nfilesystem2=rw,dh1:dh1:${normalizedOut},-128\r\n`;
    }
    // El disquete opcional (`--disk`) se declara en el runner para que `currprefs` tenga la
    // ruta, pero WinUAE libera la imagen de DF0 en `reset_drive` durante el reset inicial
    // (`disk.cpp:853-860`) y `DISK_vsync` no la reinserta si `currprefs` y `changed_prefs`
    // coinciden (`disk.cpp:3463`). Por eso ademas se inserta en caliente con el comando
    // monitor `df0 insert` usando separadores `/` (cadena distinta a la del `.uae`): evita el
    // retorno temprano de `disk_insert_2` (`disk.cpp:3328`) y deja la imagen cargada en DF0
    // (DT-017/214).
    if (diskAdf !== '') {
        const normalizedAdf = diskAdf.replace(/\//g, '\\');
        out = setConfigValue(out, 'floppy0', normalizedAdf);
        out = setConfigValue(out, 'floppy0type', '0'); // 3.5" DD
    }
    if (/^debugging_trigger=.*$/m.test(out)) {
        out = out.replace(/^debugging_trigger=.*$/m, 'debugging_trigger=:a.exe');
    }
    else {
        out += '\r\ndebugging_trigger=:a.exe\r\n';
    }
    // Automated tests must never trap the host pointer.  WinUAE-DBG has a
    // separate target option (`win32.absolute_mouse`) that disables the classic
    // relative mouse capture/warping path, while the Amiga-side tablet/mousehack
    // option (`absolute_mouse=mousehack`) remains disabled because that path is
    // still documented as problematic in WinUAE-DBG/doc/MOUSE-ABSOLUTE-TODO.md.
    out = setConfigValue(out, 'win32.start_not_captured', 'yes');
    out = setConfigValue(out, 'win32.active_capture_automatically', 'no');
    out = setConfigValue(out, 'win32.absolute_mouse', 'yes');
    out = setConfigValue(out, 'absolute_mouse', 'none');
    // The engine demos use `wait_vblank()` as their frame boundary.  Leaving
    // WinUAE in warp mode makes those VBlank waits complete faster than real time,
    // which is useful for bulk throughput but terrible for judging smooth motion.
    // Keep real-time pacing by default; callers can opt into warp explicitly.
    out = setConfigValue(out, 'warp', warpEnabled ? 'true' : 'false');
    // Blitter instantáneo (sin robar ciclos al 68000): mide el COSTE lado-A500 sin
    // el overhead de emular cada blit. Útil para el gate de fps del harness.
    if (immediateBlits) {
        out = setConfigValue(out, 'immediate_blits', 'true');
    }
    // Pad CD32 en el puerto 2: `joyport1mode=cd32joy`. LIMITACION CONOCIDA: WinUAE solo activa
    // `cd32_pad_enabled[1]` si el `eventid[]` de un dispositivo **joystick/raton** incluye un
    // evento `JOY2_CD32_*` (los mapeos de teclado no valen). Sin hardware joystick real en el host
    // no se ha encontrado todavia la forma de inyectar ese evento por config, asi que `--cd32`
    // deja el puerto en modo CD32 pero el pad puede no detectarse (ver ROADMAP_MINI_OS M2).
    if (cd32Pad) {
        out = setConfigValue(out, 'joyport1mode', 'cd32joy');
    }
    return out;
}
function decodeMonitorReply(hexReply) {
    if (!hexReply || !/^[0-9a-fA-F]+$/.test(hexReply)) {
        return '';
    }
    return Buffer.from(hexReply, 'hex').toString('utf8').trim();
}
async function captureScreenshot(protocol, imagePath, timeoutMs = 30000) {
    const winPath = imagePath.replace(/\//g, '\\');
    const reply = await protocol.sendMonitorCommand(`screenshot ${winPath}`, timeoutMs);
    return {
        path: imagePath,
        reply,
        replyText: decodeMonitorReply(reply),
        exists: fs.existsSync(imagePath),
    };
}
async function captureFrameSequence(protocol, sequenceDir, frameCount, intervalMs, sideChannel = null, onSample = null) {
    // Each sequence must be self-contained. Leaving older frame_XXX.png files in
    // place made analyzers and contact sheets mix different runs, which is exactly
    // the kind of false confidence these tools are meant to prevent.
    fs.rmSync(sequenceDir, { recursive: true, force: true });
    fs.mkdirSync(sequenceDir, { recursive: true });
    const frames = [];
    for (let i = 0; i < frameCount; ++i) {
        const framePath = path.join(sequenceDir, `frame_${String(i).padStart(3, '0')}.png`);
        const capturedAt = Date.now();
        let runStatusBefore = null;
        if (sideChannel?.runtimeAddress) {
            try {
                runStatusBefore = await readSideChannelRunStatusOnce(sideChannel.port, sideChannel.runtimeAddress, sideChannel.timeoutMs ?? 1000);
            }
            catch (err) {
                runStatusBefore = { ok: false, error: err.message };
            }
        }
        // **Vía preferente: canal lateral** — la acción `screenshot` corre en el hilo de
        // emulación (frame VIVO). El `screenshot` del monitor GDB de este fork sirve un
        // frame rancio (el primero del arranque): con él las secuencias salían con frames
        // idénticos byte a byte (md5 repetido) aunque la demo avanzara. La vía monitor
        // queda como reserva, con pausa + continue alrededor de la captura.
        let frame;
        if (sideChannel?.port) {
            // El comando lateral responde `queued`; esperar a que el frame quede escrito antes de
            // pedir el siguiente evita mezclar capturas de distintas VBlanks en la secuencia.
            frame = await captureFramePreferred(protocol, sideChannel.port, framePath, sideChannel.timeoutMs ?? 20000);
            frame.pausedForCapture = false;
        }
        else {
            let pausedForCapture = false;
            try {
                await protocol.pause();
                await sleep(120);
                pausedForCapture = true;
            }
            catch (err) {
                pausedForCapture = false; // ya estaba parado (u orden no soportada)
            }
            frame = await captureScreenshot(protocol, framePath);
            frame.pausedForCapture = pausedForCapture;
            try {
                await protocol.continue();
            }
            catch (err) {
                /* la captura ya quedó */
            }
        }
        frame.capturedAtMs = capturedAt;
        frame.runStatusBefore = runStatusBefore;
        if (sideChannel?.runtimeAddress) {
            try {
                frame.runStatusAfter = await readSideChannelRunStatusOnce(sideChannel.port, sideChannel.runtimeAddress, sideChannel.timeoutMs ?? 1000);
            }
            catch (err) {
                frame.runStatusAfter = { ok: false, error: err.message };
            }
            frame.runStatus = runStatusBefore?.ok ? runStatusBefore : frame.runStatusAfter;
        }
        frames.push(frame);
        if (intervalMs > 0 && i + 1 < frameCount) {
            await sleep(intervalMs);
        }
        if (onSample) {
            await onSample(i, frame, frames);
        }
    }
    return {
        directory: sequenceDir,
        frames,
        frameCount,
        intervalMs,
    };
}
/**
 * Ejecuta `fn` bajo un lock explícito del canal lateral. `input` requiere lock
 * `assist` y `poke`/`rollback` requieren `takeover` (replican la forma de uso
 * del CLI: `lock acquire owner MODE` -> acción -> `lock release owner`); sin
 * lock, el stub responde `lock_required` y por qRcmd además congelaba la
 * emulación (nunca se liberaba).
 */
async function withSideChannelLock(port, mode, owner, fn) {
    const acquire = await sendSideChannelCommand(port, `lock acquire ${owner} ${mode}`);
    if (!String(acquire).includes('"ok":true')) {
        throw new Error(`lock acquire ${mode} rechazado: ${acquire}`);
    }
    try {
        await fn();
    }
    finally {
        await sendSideChannelCommand(port, `lock release ${owner}`);
    }
}
/**
 * Envía una orden por el socket TCP del canal lateral (2346). Protocolo:
 * conectar -> saludar -> `<orden>\n` -> una línea de respuesta JSON (3s).
 */
/// Direccion para el canal lateral: **siempre con prefijo `0x`**. Sin el, un hex todo-digitos
/// (p. ej. `53250`) se interpreta como **decimal** y la lectura/escritura va a otra direccion
/// (verificado con el canal: `mem 53250 8` responde `address=0x0000d002`).
function sideAddr(value) {
    return `0x${(value >>> 0).toString(16)}`;
}
/// Apaga canales de render con el comando `render` del canal lateral (WinUAE-DBG con soporte):
/// `render <bpl|spr|blt|cop,...> off` y `render cop-lines <from> <to>` (Copper cegado en ese
/// rango de lineas). Devuelve false si el emulador no reconoce el comando (sin soporte) para
/// que el llamador pueda caer al parcheo de copperlists.
async function applyRenderToggles(port, spec) {
    const channels = [];
    let copRange = null;
    for (const raw of spec.split(',').map((s) => s.trim().toLowerCase()).filter((s) => s !== '')) {
        const rangeMatch = raw.match(/^(bpl|spr|blt|cop):(\d+)-(\d+)$/);
        if (rangeMatch) {
            if (rangeMatch[1] !== 'cop') {
                console.log(`[run-demo] --hide: solo el copper admite rango de lineas (${raw}); se ignora`);
                continue;
            }
            copRange = [parseInt(rangeMatch[2], 10), parseInt(rangeMatch[3], 10)];
            continue;
        }
        if (raw === 'bpl' || raw === 'spr' || raw === 'blt' || raw === 'cop') {
            channels.push(raw);
            continue;
        }
        console.log(`[run-demo] --hide: canal desconocido '${raw}' (usa bpl,spr,blt,cop[,cop:l0-l1])`);
    }
    if (channels.length === 0 && copRange === null) {
        return true;
    }
    let accepted = true;
    await withSideChannelLock(port, 'takeover', 'run-demo', async () => {
        if (channels.length > 0) {
            const reply = await sendSideChannelCommand(port, `render ${channels.join(',')} off`, 4000);
            if (!reply.includes('"ok":true')) {
                console.log(`[run-demo] --hide: render rechazado (${reply}); fallback a parcheo de listas`);
                accepted = false;
            }
        }
        if (copRange !== null) {
            const reply = await sendSideChannelCommand(port, `render cop-lines ${copRange[0]} ${copRange[1]}`, 4000);
            if (!reply.includes('"ok":true')) {
                console.log(`[run-demo] --hide: render cop-lines rechazado (${reply})`);
                accepted = false;
            }
        }
    });
    return accepted;
}
function sendSideChannelCommand(port, command, timeoutMs = 3000) {
    return new Promise((resolve, reject) => {
        const socket = net.createConnection({ host: '127.0.0.1', port });
        socket.setEncoding('utf8');
        let pending = '';
        let consumedGreeting = false;
        let done = false;
        const timer = setTimeout(() => {
            if (!done) {
                socket.destroy();
                reject(new Error(`timeout del canal lateral (${command})`));
            }
        }, timeoutMs);
        socket.on('data', (chunk) => {
            pending += chunk;
            for (;;) {
                const eol = pending.indexOf('\n');
                if (eol < 0)
                    break;
                const line = pending.slice(0, eol).trim();
                pending = pending.slice(eol + 1);
                if (!consumedGreeting) {
                    consumedGreeting = true;
                    socket.write(`${command}\n`);
                    continue;
                }
                done = true;
                clearTimeout(timer);
                socket.end();
                resolve(line);
                return;
            }
        });
        socket.on('error', (err) => {
            clearTimeout(timer);
            done = true;
            socket.destroy();
            reject(err);
        });
    });
}
/// **Apaga canales de render** parcheando los `MOVE DMACON` de las copperlist que viven en Chip
/// RAM: la demo re-escribe DMACON cada frame (p. ej. `#$83e0` con SETCLR), asi que un `poke` al
/// registro `$dff096` no persiste; el parche va al **valor dentro de la lista**. Busca el par
/// `00 96 83 e0` (MOVE DMACON #$83e0) por bloques de 4 KiB en Chip (0x000000-0x07FFFF) y Slow/Bogo
/// (0xC00000-0xC7FFFF) y escribe el valor con los bits de `clearMask` apagados. Es la via para
/// capturar **escenas simplificadas** sin recompilar la demo (p. ej. `--hide bpl` quita el
/// texto/BOBs del playfield y deja solo la capa de sprites), utiles para el analisis con vision.
/// Bits: RASTER (planos) = $0100, SPRITE = $0020, BLITTER = $0040, COPPER = $0080 (apagarlo
/// congela la lista: modo "freeze frame").
async function patchCopperDmacon(port, clearMask) {
    const chunk = 4096;
    const ranges = [
        { start: 0x000000, end: 0x080000 },
        { start: 0xc00000, end: 0xc80000 },
    ];
    const hits = [];
    for (const range of ranges) {
        for (let addr = range.start; addr < range.end; addr += chunk) {
            let data;
            try {
                const reply = JSON.parse(await sendSideChannelCommand(port, `mem ${sideAddr(addr)} ${chunk}`, 4000));
                if (!reply.ok || typeof reply.data !== 'string')
                    continue;
                // Guardarrail: el canal lateral responde con la direccion que realmente leyo; si no
                // coincide, se ha interpretado mal (p. ej. hex todo-digitos como decimal) y el
                // resultado no vale: se descarta el bloque.
                if (typeof reply.address === 'string' && parseInt(reply.address, 16) !== addr)
                    continue;
                data = Buffer.from(reply.data, 'hex');
            }
            catch {
                continue;
            }
            for (let i = 0; i + 4 <= data.length; i += 2) {
                if (data[i] !== 0x00 || data[i + 1] !== 0x96 || data[i + 2] !== 0x83 || data[i + 3] !== 0xe0) {
                    continue;
                }
                hits.push(addr + i);
            }
        }
    }
    // `poke` exige el lock `takeover` del canal lateral (si no, responde `lock_required`): se
    // toman los pokes en una sola seccion critica.
    await withSideChannelLock(port, 'takeover', 'run-demo', async () => {
        for (const at of hits) {
            // La lista solo **SETea** DMACON (SETCLR=1): quitar el bit de su valor no lo apaga (sigue
            // encendido desde el arranque). Sin tocar la app, se reescriben las DOS MOVEs de cabecera:
            //   [ini+0] `01FC 0000` (BPLCON3=0) -> `0096 <mascara>` = **CLEAR** de la mascara en DMACON
            //   [ini+4] `0096 83E0` (SET)       -> `01FC 0000` (se conserva el BPLCON3: lo usan los
            //                                      bancos de color de sprite)
            //   [ini+8] (el valor 83E0)         -> `0096 0000` = MOVE a DMACON de valor 0 (NO-OP: no
            //                                      selecciona ningun bit) para no descarrilar el Copper
            // asi el SET de DMACON desaparece y los canales quedan como los dejo el arranque menos los
            // que apaga el CLEAR.
            const clearBytes = `0096${clearMask.toString(16).padStart(4, '0')}`;
            const reply = await sendSideChannelCommand(port, `poke ${sideAddr(at - 4)} ${clearBytes}`, 4000);
            if (!reply.includes('"ok":true')) {
                console.log(`[run-demo] --hide: poke rechazado en 0x${(at - 4).toString(16)}: ${reply}`);
            }
            const reply2 = await sendSideChannelCommand(port, `poke ${sideAddr(at)} 01fc000000960000`, 4000);
            if (!reply2.includes('"ok":true')) {
                console.log(`[run-demo] --hide: poke rechazado en 0x${at.toString(16)}: ${reply2}`);
            }
        }
    });
    return { count: hits.length, hex: hits.map((a) => `0x${a.toString(16)}`).join(',') };
}
function decodeCameraFineX(runStatus) {
    if (!runStatus?.ok) {
        return null;
    }
    const detail = typeof runStatus.detail === 'number'
        ? runStatus.detail
        : parseHexNumber(String(runStatus.detail ?? '0'));
    const cameraX = (detail >>> 16) & 0xff;
    return cameraX & 15;
}
function decodeCameraX(runStatus) {
    if (!runStatus?.ok) {
        return null;
    }
    const detail = typeof runStatus.detail === 'number'
        ? runStatus.detail
        : parseHexNumber(String(runStatus.detail ?? '0'));
    return (detail >>> 16) & 0xff;
}
async function captureFrameSequenceByRunStatusTarget(protocol, sequenceDir, targets, sideChannel, selector, label) {
    if (!sideChannel?.runtimeAddress) {
        throw new Error(`--sequence-${label} requiere canal lateral run status activo.`);
    }
    fs.rmSync(sequenceDir, { recursive: true, force: true });
    fs.mkdirSync(sequenceDir, { recursive: true });
    const frames = [];
    let targetIndex = 0;
    let lastCapturedFrame = -1;
    const deadline = Date.now() + Math.max(2500, targets.length * 1500);
    while (targetIndex < targets.length && Date.now() <= deadline) {
        const runStatus = await readSideChannelRunStatusOnce(sideChannel.port, sideChannel.runtimeAddress, sideChannel.timeoutMs ?? 1000);
        const value = selector(runStatus);
        const frameNumber = Number(runStatus?.frame ?? -1);
        if (value === targets[targetIndex] && frameNumber !== lastCapturedFrame) {
            const framePath = path.join(sequenceDir, `frame_${String(frames.length).padStart(3, '0')}_${label}${String(value).padStart(2, '0')}.png`);
            const capturedAt = Date.now();
            // Captura frame-exacta: congelar la CPU, leer el run status en ese estado
            // congelado y reanudar. La lectura previa (polling) va 1-2 frames por
            // delante del display; sin congelar, el label de camara no coincide con el
            // frame capturado y la deteccion de saltos de contenido pierde fiabilidad.
            let frozen = runStatus;
            try {
                await protocol.pause();
                await sleep(120);
                frozen = await readSideChannelRunStatusOnce(sideChannel.port, sideChannel.runtimeAddress, sideChannel.timeoutMs ?? 1000);
            }
            catch (err) {
                frozen = { ok: false, error: err.message };
            }
            // CPU congelada: el canal lateral no puede servir el screenshot hasta reanudar;
            // el monitor GDB sirve directamente este frame y evita 3 s de espera por captura.
            const frame = await captureFramePreferred(protocol, sideChannel.port, framePath, 20000, false);
            try {
                await protocol.continue();
            }
            catch (err) { /* la captura ya quedo */ }
            frame.capturedAtMs = capturedAt;
            frame.runStatusBefore = runStatus;
            frame.runStatus = frozen.ok ? frozen : runStatus;
            frame.frozenFrame = Number(frozen?.frame ?? runStatus?.frame ?? -1);
            frame.target = targets[targetIndex];
            frame[`target${label[0].toUpperCase()}${label.slice(1)}`] = targets[targetIndex];
            frames.push(frame);
            lastCapturedFrame = Number(frozen?.frame ?? frameNumber);
            ++targetIndex;
        }
        await sleep(8);
    }
    if (targetIndex < targets.length) {
        throw new Error(`No se pudo capturar la secuencia ${label} completa. Capturados ${targetIndex}/${targets.length}.`);
    }
    return {
        directory: sequenceDir,
        frames,
        frameCount: frames.length,
        targets,
        targetKind: label,
    };
}
/**
 * Captura una secuencia de frames **consecutivos** (1 frame entre capturas) usando el
 * breakpoint del *ready probe* (`eng_debug_ready_probe`), que las demos llaman una vez por
 * frame desde `probe_when_ready`. Al congelar la CPU en cada impacto, el run status y la
 * imagen quedan en el MISMO frame (sin la latencia del polling del canal lateral), lo que
 * permite medir desplazamientos por frame (p. ej. 1 px/frame de scroll fino).
 *
 * Requiere: canal lateral activo y el simbolo `eng_debug_ready_probe` en el `.map`.
 */
async function captureFrameSequenceStep(protocol, sequenceDir, frameCount, sideChannel, probeSymbol, startFine = null) {
    if (!sideChannel?.runtimeAddress) {
        throw new Error('--sequence-step-frames requiere canal lateral run status activo.');
    }
    if (probeSymbol === null || probeSymbol === undefined) {
        throw new Error('--sequence-step-frames requiere el simbolo eng_debug_ready_probe (hook por frame).');
    }
    fs.rmSync(sequenceDir, { recursive: true, force: true });
    fs.mkdirSync(sequenceDir, { recursive: true });
    const frames = [];
    let lastCapturedFrame = -1;
    let aligned = startFine === null || startFine === undefined;
    const perFrameTimeoutMs = 5000;
    try {
        await protocol.pause();
    }
    catch (err) { /* ya estaba parada */ }
    await protocol.setBreakpoint(probeSymbol);
    await protocol.continue();
    let captured = 0;
    let attempts = 0;
    const maxAttempts = frameCount * 4 + 16;
    try {
        while (captured < frameCount && attempts < maxAttempts) {
            ++attempts;
            await protocol.waitForStop(perFrameTimeoutMs);
            const frozen = await readSideChannelRunStatusOnce(sideChannel.port, sideChannel.runtimeAddress, sideChannel.timeoutMs ?? 1000);
            const frameNumber = Number(frozen?.frame ?? -1);
            // Alineacion de fase opcional: esperar a que el fine scroll valga `startFine` antes de
            // capturar (evita el cruce de word / wrap que ensucia los primeros pares).
            if (!aligned) {
                if (decodeCameraFineX(frozen) !== startFine) {
                    await protocol.continue();
                    continue;
                }
                aligned = true;
            }
            // Si el probe se llama mas de una vez por frame, no recapturar el mismo frame.
            if (frameNumber === lastCapturedFrame) {
                await protocol.continue();
                continue;
            }
            const framePath = path.join(sequenceDir, `frame_${String(frames.length).padStart(3, '0')}_f${String(frameNumber).padStart(4, '0')}.png`);
            const capturedAt = Date.now();
            // CPU detenida en el breakpoint del probe: usar el monitor GDB directamente.
            const frame = await captureFramePreferred(protocol, sideChannel.port, framePath, 20000, false);
            frame.capturedAtMs = capturedAt;
            frame.runStatus = frozen;
            frame.frozenFrame = frameNumber;
            frames.push(frame);
            lastCapturedFrame = frameNumber;
            ++captured;
            await protocol.continue();
        }
    }
    finally {
        // Cierre determinista: **parar antes de quitar el breakpoint**. Quitarlo con la CPU ya
        // reanudada (orden anterior) es una carrera de GDB: si el `Z0` se pierde, el probe
        // vuelve a parar el juego (queda clavado en un frame) y el canal lateral deja de
        // servirse (screenshot final `queued` sin escribir; familia DT-023).
        try {
            await protocol.pause();
        }
        catch (err) { /* ya estaba parada */ }
        try {
            await protocol.clearBreakpoint(probeSymbol);
        }
        catch (err) { /* best effort */ }
        try {
            await protocol.continue();
        }
        catch (err) { /* best effort */ }
    }
    if (captured < frameCount) {
        throw new Error(`No se pudo capturar la secuencia step completa. Capturados ${captured}/${frameCount}.`);
    }
    return {
        directory: sequenceDir,
        frames,
        frameCount: frames.length,
        frameStep: true,
    };
}
function findMapSymbol(mapPath, symbolName) {
    if (!fs.existsSync(mapPath)) {
        return null;
    }
    const lines = fs.readFileSync(mapPath, 'utf8').split(/\r?\n/g);
    const re = new RegExp(`^\\s*0x([0-9a-fA-F]+)\\s+${symbolName}\\b`);
    for (const line of lines) {
        const match = line.match(re);
        if (match) {
            return parseInt(match[1], 16);
        }
    }
    return null;
}
function findMapAllocSections(mapPath) {
    if (!fs.existsSync(mapPath)) {
        return [];
    }
    // `.eh_frame` se incluye adrede: el canal lateral enumera TODAS las secciones del
    // hunk en orden (text, rodata, .eh_frame, data, bss), mientras que el `.map` antes
    // filtraba `.eh_frame`. Cuando una rutina asm (`support/*.s`) conserva CFI, su
    // `.eh_frame` deja de medir 0 y aparece en la lista runtime: sin esta seccion, los
    // indices se desplazan y `g_eng_run_status` se resuelve a una direccion erronea
    // (la demo "no alcanza READY" pese a funcionar). Con `.eh_frame` presente, el
    // orden coincide y el mapeo por indice es correcto.
    const wanted = new Set(['.text', '.rodata', '.eh_frame', '.data', '.bss']);
    const sections = [];
    const lines = fs.readFileSync(mapPath, 'utf8').split(/\r?\n/g);
    for (const line of lines) {
        const match = line.match(/^(\.[A-Za-z0-9_.]+)\s+0x([0-9a-fA-F]+)\s+0x([0-9a-fA-F]+)/);
        if (!match || !wanted.has(match[1])) {
            continue;
        }
        const start = parseInt(match[2], 16);
        const size = parseInt(match[3], 16);
        if (size === 0) {
            continue;
        }
        sections.push({ name: match[1], start, size, end: start + size });
    }
    return sections;
}
function resolveRuntimeSymbolAddress(linkedSymbol, mapSections, runtimeSections) {
    if (!Array.isArray(runtimeSections) || runtimeSections.length === 0) {
        return null;
    }
    const candidates = mapSections.filter((section) => linkedSymbol >= section.start && linkedSymbol < section.end);
    if (candidates.length === 0) {
        return runtimeSections.length > 0 ? parseHexNumber(runtimeSections[0]) + (linkedSymbol - 0x400) : null;
    }
    const section = candidates[0];
    const hunkIndex = mapSections.indexOf(section);
    if (runtimeSections.length <= hunkIndex) {
        return null;
    }
    return parseHexNumber(runtimeSections[hunkIndex]) + (linkedSymbol - section.start);
}
/// Valida una lectura de `g_eng_run_status` completa, no solo el magic.
///
/// Una copia del literal `run_status_magic` en `.rodata`/`.bss` puede coincidir
/// con el magic y la versión y dejar pasar una lectura basura (p. ej. state
/// `0xF000`). Solo se aceptan los estados que define `RunState`.
function isPlausibleRunStatus(status) {
    if (!status || status.ok === false)
        return false;
    const magic = typeof status.magic === 'string' ? parseHexNumber(status.magic) : status.magic;
    const version = typeof status.version === 'string' ? Number(status.version) : status.version;
    const state = typeof status.state === 'string' ? Number(status.state) : status.state;
    return magic === 0x454e4752 && version === 1 &&
        (state === 0 || state === 1 || state === 2 || state === 3 || state === 0xffff);
}
/// Resuelve la dirección runtime de `g_eng_run_status` de forma robusta.
///
/// El camino normal valida el mapeo de secciones y conserva el escaneo histórico.
/// `RUN_DEMO_STRICT_READY=1` cambia únicamente el runner A1200: usa HUNK_HEADER
/// para resolver el símbolo dentro del hunk `.data` y evita falsos READY causados
/// por copias del magic que quedan en BSS.
async function resolveRunStatusAddress(client, linkedSymbol, mapSections, runtimeSections) {
    const strictReady = isStrictReadyEnabled(process.env.RUN_DEMO_STRICT_READY);
    const resolved = resolveRuntimeSymbolAddress(linkedSymbol, mapSections, runtimeSections);
    if (strictReady) {
        // La lista `sections` del canal lateral son bases de hunk, no secciones ELF.
        // En estos ejecutables, `.data` es el penúltimo hunk y `.bss` el último.
        const hunkCount = readHunkCount(builtExe);
        const data = resolveStrictDataHunkAddress(linkedSymbol, mapSections, runtimeSections, hunkCount);
        if (data !== null) {
            try {
                const status = await client.command(`runstatus ${data.address.toString(16)}`, 1500);
                console.log(`[run-demo] A1200 .data hunk ${data.dataIndex}/${data.hunkCount} base=0x${data.dataBase.toString(16)} ` +
                    `runstatus=0x${data.address.toString(16)} state=${status?.state ?? '?'} frame=${status?.frame ?? '?'}`);
                if (isPlausibleRunStatus(status)) {
                    return data.address;
                }
            }
            catch { /* noop */ }
        }
        // Sin hunk `.data` verificable no se escanea BSS: es preferible fallar por
        // timeout a aceptar un falso READY.
        return null;
    }
    if (resolved !== null && resolved > 0) {
        try {
            const status = await client.command(`runstatus ${resolved.toString(16)}`, 1500);
            if (isPlausibleRunStatus(status)) {
                return resolved;
            }
        }
        catch { /* noop */ }
    }
    // Fallback: escanear las secciones runtime buscando el magic.
    if (Array.isArray(runtimeSections)) {
        for (const sec of runtimeSections) {
            const addr = parseHexNumber(sec);
            if (!addr)
                continue;
            try {
                const status = await client.command(`runstatus ${addr.toString(16)}`, 1500);
                if (isPlausibleRunStatus(status)) {
                    return addr;
                }
            }
            catch { /* noop */ }
        }
        // Segundo fallback: escanear MEMORIA dentro de cada seccion **por trozos**. El inicio de un
        // hunk no siempre coincide con `g_eng_run_status` y en una seccion grande (p. ej. la 117) el
        // simbolo puede quedar muy por encima de los primeros 4 KiB. Buscamos el magic (big-endian)
        // trozo a trozo y validamos con `runstatus`; un falso positivo no corta el barrido.
        const CHUNK = 4096;
        const MAX_PER_SECTION = 1024 * 1024; // 1 MiB de tope por seccion
        for (const sec of runtimeSections) {
            const base = parseHexNumber(sec);
            if (!base)
                continue;
            for (let off = 0; off < MAX_PER_SECTION; off += CHUNK) {
                try {
                    const mem = await client.command(`mem ${sideAddr(base + off)} ${CHUNK}`, 2500);
                    const hex = typeof mem?.data === 'string' ? mem.data : null;
                    if (hex === null || hex.length === 0)
                        break;
                    let idx = hex.indexOf('454e4752');
                    while (idx >= 0) {
                        if ((idx & 1) === 0) {
                            const candidate = base + off + (idx >> 1);
                            const status = await client.command(`runstatus ${candidate.toString(16)}`, 1500);
                            if (isPlausibleRunStatus(status)) {
                                return candidate;
                            }
                        }
                        idx = hex.indexOf('454e4752', idx + 2);
                    }
                }
                catch {
                    break;
                }
            }
        }
    }
    // Sin candidato plausible: devolver null para que el bucle READY vuelva a
    // resolver cuando la demo publique el run status real.
    return null;
}
function parseTextOffset(reply) {
    const match = String(reply || '').match(/(?:^|;)Text=([0-9a-fA-F]+)/);
    return match ? parseInt(match[1], 16) : 0;
}
function parseHexNumber(value) {
    if (typeof value === 'number') {
        return value;
    }
    if (typeof value !== 'string') {
        return 0;
    }
    const trimmed = value.trim();
    return parseInt(trimmed.startsWith('0x') || trimmed.startsWith('0X') ? trimmed.slice(2) : trimmed, 16);
}
function decodeRunStatus(buffer) {
    if (!buffer || buffer.length < 16) {
        return null;
    }
    return {
        magic: buffer.readUInt32BE(0),
        version: buffer.readUInt16BE(4),
        state: buffer.readUInt16BE(6),
        frame: buffer.readUInt32BE(8),
        detail: buffer.readUInt32BE(12),
    };
}
async function waitForRunStatus(protocol, address, timeoutMs) {
    const deadline = Date.now() + timeoutMs;
    let last = null;
    while (Date.now() <= deadline) {
        const bytes = await protocol.readMemory(address, 16);
        const status = decodeRunStatus(bytes);
        last = status;
        if (isPlausibleRunStatus(status)) {
            if (status.state === 3) {
                return { status: 'ready', value: status };
            }
            if (status.state === 0xffff) {
                return { status: 'failed', value: status };
            }
        }
        await sleep(100);
    }
    return { status: 'timeout', value: last };
}
async function waitForStatusFile(filePath, timeoutMs) {
    const deadline = Date.now() + timeoutMs;
    while (Date.now() <= deadline) {
        if (fs.existsSync(filePath)) {
            const text = fs.readFileSync(filePath, 'utf8').trim();
            if (text.startsWith('READY')) {
                return { status: 'ready', text };
            }
            if (text.startsWith('LAUNCHING')) {
                return { status: 'launching', text };
            }
            if (text.startsWith('FAILED')) {
                return { status: 'failed', text };
            }
            return { status: 'unexpected', text };
        }
        await sleep(100);
    }
    return { status: 'timeout', text: '' };
}
class SideChannelClient {
    constructor(port) {
        this.port = port;
        this.socket = null;
        this.pending = '';
        this.lines = [];
        this.waiters = [];
    }
    async connect(timeoutMs) {
        await new Promise((resolve, reject) => {
            const socket = net.createConnection({ host: '127.0.0.1', port: this.port });
            const timer = setTimeout(() => {
                socket.destroy();
                reject(new Error(`timeout connecting to side channel port ${this.port}`));
            }, timeoutMs);
            socket.once('connect', () => {
                clearTimeout(timer);
                this.socket = socket;
                socket.setEncoding('utf8');
                socket.on('data', (chunk) => this.onData(chunk));
                socket.on('error', () => { });
                resolve(undefined);
            });
            socket.once('error', (err) => {
                clearTimeout(timer);
                reject(err);
            });
        });
        // The server sends one greeting line immediately. Consume it so command
        // replies remain one request -> one JSON object.
        await this.readJsonLine(timeoutMs);
    }
    onData(chunk) {
        this.pending += chunk;
        for (;;) {
            const eol = this.pending.indexOf('\n');
            if (eol < 0) {
                break;
            }
            const line = this.pending.slice(0, eol).trim();
            this.pending = this.pending.slice(eol + 1);
            if (this.waiters.length > 0) {
                this.waiters.shift().resolve(line);
            }
            else {
                this.lines.push(line);
            }
        }
    }
    readLine(timeoutMs) {
        if (this.lines.length > 0) {
            return Promise.resolve(this.lines.shift());
        }
        return new Promise((resolve, reject) => {
            const waiter = { resolve, reject, timer: null };
            waiter.timer = setTimeout(() => {
                const index = this.waiters.indexOf(waiter);
                if (index >= 0) {
                    this.waiters.splice(index, 1);
                }
                reject(new Error('side channel reply timeout'));
            }, timeoutMs);
            waiter.resolve = (line) => {
                clearTimeout(waiter.timer);
                resolve(line);
            };
            this.waiters.push(waiter);
        });
    }
    async readJsonLine(timeoutMs) {
        const line = await this.readLine(timeoutMs);
        return JSON.parse(line);
    }
    async command(command, timeoutMs) {
        if (!this.socket) {
            throw new Error('side channel is not connected');
        }
        this.socket.write(`${command}\n`);
        return this.readJsonLine(timeoutMs);
    }
    close() {
        if (this.socket) {
            this.socket.destroy();
            this.socket = null;
        }
    }
}
async function waitForSideChannelRunStatus({ linkedSymbol, mapSections, timeoutMs, pollMs, port }) {
    const deadline = Date.now() + timeoutMs;
    const client = new SideChannelClient(port);
    // El listener 2346 puede tardar en arrancar (el emulador lo levanta tras el
    // boot): reconectamos en CADA poll (igual que `readSideChannelRunStatusOnce`
    // de la captura), en vez de conectar una sola vez al inicio.
    await client.connect(Math.min(1500, timeoutMs)).catch(() => { });
    try {
        let runtimeAddress = null;
        let last = null;
        while (Date.now() <= deadline) {
            let state = null;
            try {
                state = await client.command('state', 1500);
            }
            catch {
                state = null;
            }
            if (state && state.ok && runtimeAddress === null) {
                runtimeAddress = await resolveRunStatusAddress(client, linkedSymbol, mapSections, state.sections);
            }
            if (runtimeAddress !== null && runtimeAddress > 0) {
                const status = await client.command(`runstatus ${runtimeAddress.toString(16)}`, 1500).catch(() => null);
                last = { state, status, runtimeAddress };
                if (isPlausibleRunStatus(status)) {
                    if (status.state === 3) {
                        return { status: 'ready', value: status, runtimeAddress, state };
                    }
                    if (status.state === 0xffff) {
                        return { status: 'failed', value: status, runtimeAddress, state };
                    }
                }
            }
            else {
                last = { state, status: null, runtimeAddress: null };
            }
            // Reanudar la conexión si se cayó (el emulador reinicia el listener).
            try {
                await client.close();
            }
            catch { /* ignore */ }
            if (Date.now() <= deadline) {
                await client.connect(Math.min(1500, deadline - Date.now())).catch(() => { });
            }
            await sleep(pollMs);
        }
        return { status: 'timeout', value: last?.status ?? null, runtimeAddress, state: last?.state ?? null };
    }
    finally {
        client.close();
    }
}
async function readSideChannelRunStatusOnce(port, runtimeAddress, timeoutMs) {
    const client = new SideChannelClient(port);
    await client.connect(timeoutMs);
    try {
        return await client.command(`runstatus ${runtimeAddress.toString(16)}`, timeoutMs);
    }
    finally {
        client.close();
    }
}
/// Captura por el **canal lateral** (`screenshot <ruta>`): la acción se ejecuta en el
/// HILO DE EMULACIÓN en el siguiente límite de frame, así que el PNG es el frame VIVO
/// (a diferencia del `screenshot` del monitor GDB, que en este fork sirve un frame
/// rancia — secuencias con frames idénticos). Es la vía que valida
/// `tools/vision-review/selftest-screendump.mjs`.
async function captureScreenshotViaSideChannel(port, imagePath, timeoutMs = 20000) {
    const winPath = imagePath.replace(/\//g, '\\');
    const client = new SideChannelClient(port);
    await client.connect(timeoutMs);
    try {
        const reply = await client.command(`screenshot ${winPath}`, timeoutMs);
        const ok = reply?.ok === true || reply?.ok === 'true';
        return { path: imagePath, reply, replyText: JSON.stringify(reply), exists: fs.existsSync(imagePath), ok };
    }
    finally {
        client.close();
    }
}
/// Captura preferente para frames de secuencia/paso: **canal lateral primero** (frame vivo),
/// con borrado previo del destino para detectar capturas que no escriben. El monitor GDB
/// queda solo como último recurso: en este fork congela el vídeo tras la primera captura y
/// sirve un frame rancio (secuencias con PNG idénticos).
///
/// Con la CPU **pausada** (captura por paso o por objetivo congelado), `allowSideChannel`
/// debe ser `false`: la acción `screenshot` del canal lateral se ejecuta en el hilo de
/// emulación y no se sirve hasta reanudar, así que intentarla sólo añade la espera completa
/// (3 s por frame) y deja una petición `queued` huérfana; el monitor GDB sí sirve el frame
/// congelado actual.
async function captureFramePreferred(protocol, sideChannelPort, imagePath, timeoutMs = 20000, allowSideChannel = true) {
    fs.rmSync(imagePath, { force: true });
    let frame = { path: imagePath, ok: false, exists: false };
    if (allowSideChannel) {
        try {
            frame = await captureScreenshotViaSideChannel(sideChannelPort, imagePath, timeoutMs);
        }
        catch (err) {
            frame = { path: imagePath, ok: false, error: err instanceof Error ? err.message : String(err), exists: false };
        }
        // La captura del canal lateral responde `queued`: se escribe en el hilo de emulación en
        // el siguiente límite de frame, así que hay que esperar el PNG antes de decidir.
        const waitDeadline = Date.now() + 3000;
        while (!fs.existsSync(imagePath) && Date.now() < waitDeadline) {
            await sleep(60);
        }
        frame.exists = fs.existsSync(imagePath);
        if (frame.exists) {
            frame.captureSource = 'side-channel';
        }
    }
    if (!frame.exists) {
        frame = await captureScreenshot(protocol, imagePath);
        frame.captureSource = 'monitor-fallback';
    }
    return frame;
}
const demoArg = process.argv[2];
if (!demoArg || demoArg.startsWith('--')) {
    console.error('Uso: node tools/run/run-demo.mjs demos/techniques/amiga/setup/000_toolchain_cpp23 [--wait-ms 12000] [--screenshot file.png]');
    console.error('     raton: --mouse-route "x,y;x,y;..." [--mouse-click-waypoints] [--mouse-ease inout|linear]');
    console.error('            [--mouse-arc 0.18] [--mouse-dwell-ms 120] [--mouse-step-delay-ms 16] [--mouse-button 0|1]');
    console.error('     o:     --mouse-from X,Y --mouse-to X,Y [--mouse-control X,Y] [--mouse-steps N] [--mouse-drag] [--mouse-click]');
    process.exit(2);
}
const demoPath = path.resolve(root, demoArg);
const demoName = path.basename(demoPath);
// Id de build/out (misma regla que build-demo.sh): `features/<feature>/<plataforma>/NNN`
// usa la ruta relativa a `demos/features/` (evita que el mismo nombre de demo en varias
// plataformas se machaque); el resto usa el leaf.
const demoRel = demoArg.replace(/\\/g, '/').replace(/^demos\//, '');
const demoId = demoRel.startsWith('features/')
    ? demoRel.slice('features/'.length).replace(/\//g, '_')
    : demoName;
// El build nombra el ejecutable con un CONFIG_ID (MACHINE_flags_modo) y aísla
// los artefactos por configuración: out/demos/<demo>/<CONFIG_ID>/<demo>.<CONFIG_ID>.exe.
// Aquí seleccionamos la configuración más reciente (por mtime) de las presentes.
const demosRoot = path.join(root, 'out/demos', demoId);
let builtExe = path.join(demosRoot, `${demoId}.exe`);
let builtMap = path.join(demosRoot, `${demoId}.map`);
let configId = '';
// Prioridad de selección (de mejor a peor):
//   0  A500_debug            (default canónico: máquina + modo _debug, sin flags)
//   1  A500_o0               (sin flags pero depuración -O0: nunca sombrea el default)
//   2  A500_<flags>_debug    (debug con EXTRA_DEFINES)
//   3  A500_<flags>_o0
//   4  A500_release          (release sin flags)
//   5  A500_<flags>_release
// El desempate por mtime solo aplica dentro del mismo rango. Así la regresión
// (A500_debug) gana siempre y un `--o0` recién compilado no la sombrea.
function configRank(cfg) {
    const noFlags = cfg.split('_').length <= 2; // sin token de EXTRA_DEFINES
    if (cfg.endsWith('_debug'))
        return noFlags ? 0 : 2;
    if (cfg.endsWith('_o0'))
        return noFlags ? 1 : 3;
    if (cfg.endsWith('_release'))
        return noFlags ? 4 : 5;
    return 6;
}
if (fs.existsSync(demosRoot)) {
    let best = { rank: 99, mtime: 0, exe: '', map: '', cfg: '' };
    for (const entry of fs.readdirSync(demosRoot)) {
        const cfgDir = path.join(demosRoot, entry);
        const st = fs.statSync(cfgDir);
        if (!st.isDirectory())
            continue;
        const exe = path.join(cfgDir, `${demoId}.${entry}.exe`);
        if (!fs.existsSync(exe))
            continue;
        const rank = configRank(entry);
        const mt = fs.statSync(exe).mtimeMs;
        if (rank < best.rank || (rank === best.rank && mt > best.mtime)) {
            best = { rank, mtime: mt, exe, map: path.join(cfgDir, `${demoId}.${entry}.map`), cfg: entry };
        }
    }
    if (best.exe) {
        builtExe = best.exe;
        builtMap = best.map;
        configId = best.cfg;
    }
}
// `--config <id>` fuerza una config concreta (p. ej. A500_release) sin pasar por
// la prioridad, útil para validar un perfil concreto (regresión de release).
const forcedConfig = argValue('--config', '');
if (forcedConfig) {
    const forcedDir = path.join(demosRoot, forcedConfig);
    const forcedExe = path.join(forcedDir, `${demoId}.${forcedConfig}.exe`);
    if (!fs.existsSync(forcedExe)) {
        throw new Error(`--config "${forcedConfig}": no existe ${forcedExe}. Compila esa config antes.`);
    }
    builtExe = forcedExe;
    builtMap = path.join(forcedDir, `${demoId}.${forcedConfig}.map`);
    configId = forcedConfig;
}
const builtMapSections = findMapAllocSections(builtMap);
if (!fs.existsSync(builtExe)) {
    throw new Error(`No existe ${builtExe}. Compila la demo antes de ejecutarla.`);
}
const waitMs = parseInt(argValue('--wait-ms', process.env.ENG_RUN_WAIT_MS || '18000'), 10);
const readyTimeoutMs = parseInt(argValue('--ready-timeout-ms', process.env.ENG_READY_TIMEOUT_MS || '4000'), 10);
const loadTimeoutMs = parseInt(argValue('--load-timeout-ms', process.env.ENG_LOAD_TIMEOUT_MS || '20000'), 10);
const settleMs = parseInt(argValue('--settle-ms', process.env.ENG_SETTLE_MS || '500'), 10);
const sideChannelPort = parseInt(argValue('--side-channel-port', process.env.WINUAE_SIDE_CHANNEL_PORT || '2346'), 10);
const sideChannelTimeoutMs = parseInt(argValue('--side-channel-timeout-ms', process.env.ENG_SIDE_CHANNEL_TIMEOUT_MS || '40000'), 10);
const sideChannelPollMs = parseInt(argValue('--side-channel-poll-ms', process.env.ENG_SIDE_CHANNEL_POLL_MS || '50'), 10);
const expectedReadyDetail = argValue('--expect-detail', '');
const sequenceFrames = Math.max(0, parseInt(argValue('--sequence-frames', '0'), 10));
const sequenceIntervalMs = Math.max(0, parseInt(argValue('--sequence-interval-ms', '100'), 10));
const sequenceStepFrames = Math.max(0, parseInt(argValue('--sequence-step-frames', '0'), 10));
const sequenceStepStartFineArg = argValue('--sequence-step-start-fine', '');
const sequenceStepStartFine = sequenceStepStartFineArg === '' ? null : parseInt(sequenceStepStartFineArg, 10);
const injectCommandsArg = argValue('--inject-commands', '');
const injectCommands = injectCommandsArg === ''
    ? []
    : injectCommandsArg.split('|').map((value) => value.trim()).filter((value) => value !== '');
const injectSample = Math.max(0, parseInt(argValue('--inject-sample', '4'), 10));
const automationKeyArg = argValue('--automation-key', '');
const sequenceFineXArg = argValue('--sequence-fine-x', '');
const sequenceFineX = sequenceFineXArg === ''
    ? []
    : sequenceFineXArg.split(',').map((value) => parseInt(value.trim(), 10)).filter((value) => Number.isInteger(value) && value >= 0 && value <= 15);
const sequenceCameraXArg = argValue('--sequence-camera-x', '');
const sequenceCameraX = sequenceCameraXArg === ''
    ? []
    : sequenceCameraXArg.split(',').map((value) => parseInt(value.trim(), 10)).filter((value) => Number.isInteger(value) && value >= 0 && value <= 255);
const telemetrySamples = Math.max(0, parseInt(argValue('--telemetry-samples', '0'), 10));
const telemetryIntervalMs = Math.max(10, parseInt(argValue('--telemetry-interval-ms', '120'), 10));
const watchdogEnabled = hasArg('--watchdog') || argValue('--watchdog-address', process.env.ENG_RUN_WATCHDOG_ADDRESS || '') !== '' || process.env.ENG_RUN_WATCHDOG === '1';
const watchdogAddressText = argValue('--watchdog-address', process.env.ENG_RUN_WATCHDOG_ADDRESS || '');
const watchdogTimeoutFrames = Math.max(1, parseInt(argValue('--watchdog-timeout-frames', process.env.ENG_RUN_WATCHDOG_TIMEOUT_FRAMES || '600'), 10));
const watchdogMode = argValue('--watchdog-mode', 'latch') === 'pause' ? 'pause' : 'latch';
const hardTimeoutMs = Math.max(0, parseInt(argValue('--hard-timeout-ms', '0'), 10));
const warpEnabled = hasArg('--warp');
const immediateBlits = hasArg('--immediate-blits');
// --cd32: WinUAE presenta un **pad CD32** en el puerto 2 (en vez de joystick), para verificar
// `os::enable_cd32_pad()`. Los botones se inyectan con `--joy 1:<dir|fire>` (`fire` = rojo).
const cd32Pad = hasArg('--cd32');
const diskArg = argValue('--disk', '');
const diskAdf = diskArg !== '' ? path.resolve(diskArg) : '';
const mousePath = buildMousePathFromArgs();
const mouseRoute = buildMouseRouteFromArgs();
if (mouseRoute.length > 0 && mousePath.length > 0) {
    throw new Error('Usa --mouse-route o --mouse-from/--mouse-to, no ambos.');
}
const mouseStepDelayMs = Math.max(0, parseInt(argValue('--mouse-step-delay-ms', '16'), 10));
const mouseDelayMs = Math.max(0, parseInt(argValue('--mouse-duration-ms', '800'), 10)) / Math.max(1, mousePath.length - 1);
const mouseButton = Math.max(0, parseInt(argValue('--mouse-button', '0'), 10));
// --mouse-click-at X,Y: movimiento **relativo** (+X,+Y) seguido de un click. Determinista
// para demos que leen el raton por **deltas** (JOYxDAT): `input mouse move dx dy` no depende
// de la posicion absoluta del emulador (a diferencia de --mouse-from/--mouse-to, que usan
// `input mouse abs` y por tanto son relativos a la posicion previa del raton emulado).
// Admite deltas negativos.
const mouseClickAtText = argValue('--mouse-click-at', '');
const mouseClickAt = (() => {
    if (mouseClickAtText === '')
        return null;
    const parts = mouseClickAtText.split(',').map((value) => parseInt(value.trim(), 10));
    if (parts.length !== 2 || !Number.isInteger(parts[0]) || !Number.isInteger(parts[1])) {
        throw new Error('--mouse-click-at requiere X,Y (enteros; pueden ser negativos).');
    }
    return { x: parts[0], y: parts[1] };
})();
const mouseDragAtText = argValue('--mouse-drag-at', '');
const mouseDragAt = (() => {
    if (mouseDragAtText === '')
        return null;
    const parts = mouseDragAtText.split(',').map((value) => parseInt(value.trim(), 10));
    if (parts.length !== 2 || !Number.isInteger(parts[0]) || !Number.isInteger(parts[1])) {
        throw new Error('--mouse-drag-at requiere dX,dY (enteros; pueden ser negativos).');
    }
    return { x: parts[0], y: parts[1] };
})();
const stopEmulator = !hasArg('--keep-running');
const protectSpecs = parseProtectSpecs();
const outputDir = configId
    ? path.join(root, 'out/run', demoId, configId)
    : path.join(root, 'out/run', demoId);
// Una corrida sin captura de secuencia no debe dejar la carpeta `sequence/` de una corrida
// anterior: los analizadores (p. ej. verify-080) la detectan y validan datos rancios.
const willCaptureSequence = sequenceFrames > 0 || sequenceStepFrames > 0 ||
    sequenceCameraX.length > 0 || sequenceFineX.length > 0;
if (!willCaptureSequence) {
    fs.rmSync(path.join(outputDir, 'sequence'), { recursive: true, force: true });
}
const stagedDir = path.join(outputDir, 'dh1');
fs.mkdirSync(stagedDir, { recursive: true });
fs.copyFileSync(builtExe, path.join(stagedDir, 'a.exe'));
// Monta el contenido compartido (`out/fs/content`, generado por `tools/fs/make-volume.mjs`) en el
// `DH1:` de la demo, para que cualquier demo lea `DH1:data/...` (texto/imagen/audio/512 KB) sin
// depender de que un paso previo lo copie.
const sharedContentDir = path.join(root, 'out/fs/content');
if (fs.existsSync(sharedContentDir)) {
    fs.cpSync(sharedContentDir, stagedDir, { recursive: true });
}
const statusFilePath = path.join(stagedDir, 'eng-run-status.txt');
if (fs.existsSync(statusFilePath)) {
    fs.unlinkSync(statusFilePath);
}
const screenshotPath = path.resolve(argValue('--screenshot', path.join(outputDir, 'screenshot.png')));
fs.mkdirSync(path.dirname(screenshotPath), { recursive: true });
const extensionRoot = findExtensionRoot();
const winuaePath = findWinuaeDir(extensionRoot);
const dh0 = path.join(extensionRoot, 'bin/dh0');
const startupPath = path.join(dh0, 's/startup-sequence');
fs.mkdirSync(path.dirname(startupPath), { recursive: true });
const previousStartup = fs.existsSync(startupPath) ? fs.readFileSync(startupPath, 'utf8') : null;
// Las demos pesadas (p. ej. 201 con 6 planos y cientos de tiles) desbordan el
// stack por defecto del Shell (~8 KB) durante la init y fallan con un fault de
// CPU (pc=0xffffffff) antes de READY. Fijamos un stack generoso de 128 KB.
fs.writeFileSync(startupPath, 'stack 131072\ncd dh1:\n:a.exe\n', 'utf8');
const baseConfigPath = path.join(root, 'config/mcp-amiga-c-debug.uae');
const runnerConfigPath = path.join(outputDir, 'runner.uae');
const configText = fs.readFileSync(baseConfigPath, 'utf8');
fs.writeFileSync(runnerConfigPath, patchConfig(configText, extensionRoot, stagedDir, warpEnabled, immediateBlits, cd32Pad), 'utf8');
const gdbPort = parseInt(process.env.WINUAE_GDB_PORT || '2345', 10);
/// PIDs que están ESCUCHANDO en alguno de `ports` (Windows, vía `netstat -ano`).
/// Se usa `netstat` y no una conexión TCP porque el GDB server de WinUAE-DBG acepta
/// una sola conexión y deja de aceptar (el connect quedaría colgado y no detectaría).
function pidsListeningOn(ports) {
    if (process.platform !== 'win32') {
        return [];
    }
    const ns = spawnSync('netstat', ['-ano'], { encoding: 'utf8' });
    if (ns.status !== 0 || !ns.stdout) {
        return [];
    }
    const pids = new Set();
    for (const line of ns.stdout.split(/\r?\n/)) {
        const m = line.trim().match(/:(\d+)\s+.*LISTENING\s+(\d+)\s*$/i);
        if (m && ports.includes(parseInt(m[1], 10))) {
            pids.add(parseInt(m[2], 10));
        }
    }
    return [...pids];
}
/// Mata SOLO los procesos que escuchan en `ports` (no toca instancias ajenas de
/// WinUAE: la regla de convivencia prohíbe matar procesos que uno no ha lanzado).
function freePorts(ports) {
    for (const pid of pidsListeningOn(ports)) {
        spawnSync('taskkill', ['/PID', String(pid), '/F', '/T'], { encoding: 'utf8' });
    }
}
const config = {
    winuaePath,
    configFile: runnerConfigPath,
    gdbPort,
};
const conn = new WinUAEConnection(config);
let hardTimeout = null;
if (hardTimeoutMs > 0) {
    hardTimeout = setTimeout(() => {
        console.error(`[run-demo] hard timeout (${hardTimeoutMs} ms); abortando emulador`);
        void Promise.resolve()
            .then(() => conn.disconnect(true))
            .catch(() => { })
            .finally(() => process.exit(124));
    }, hardTimeoutMs);
    hardTimeout.unref?.();
}
const report = {
    demo: demoName,
    executable: builtExe,
    map: builtMap,
    stagedExecutable: path.join(stagedDir, 'a.exe'),
    screenshot: screenshotPath,
    statusFile: statusFilePath,
    waitMs,
    readyTimeoutMs,
    sideChannelPort,
    sideChannelTimeoutMs,
    sequenceFrames,
    sequenceIntervalMs,
    warpEnabled,
    diskAdf: diskAdf || null,
    loadTimeoutMs,
    settleMs,
    status: 'started',
};
try {
    // El puerto GDB es configurable: el gdbserver del fork Bartman lee `WINUAE_GDB_PORT`
    // del entorno (`barto_gdbserver.cpp`, default 2345) y el `spawn` del emulador hereda el
    // entorno, asi que el servidor escucha en el mismo puerto al que conecta el cliente. El
    // canal lateral tambien (`WINUAE_SIDE_CHANNEL_PORT`). Dos instancias conviven usando
    // puertos distintos (p. ej. GDB 2355 + side 2421) sin pisarse.
    if (gdbPort !== 2345) {
        console.log(`[run-demo] GDB en puerto ${gdbPort} (WINUAE_GDB_PORT); el emulador escuchara ahi.`);
    }
    // `--wait-port` espera a que se liberen; `--reset-emulator` libera SOLO los PIDs que los escuchan.
    const waitPortSeconds = parseInt(argValue('--wait-port', process.env.WINUAE_WAIT_PORT || '0'), 10);
    let owners = pidsListeningOn([gdbPort, sideChannelPort]);
    if (owners.length > 0 && hasArg('--reset-emulator')) {
        // Limpieza previa: libera SOLO los procesos que escuchan NUESTROS puertos, sin
        // matar instancias de otros hilos (regla de convivencia multi-instancia).
        console.log(`[run-demo] --reset-emulator: liberando PIDs ${owners.join(',')} en ${gdbPort}/${sideChannelPort}`);
        freePorts([gdbPort, sideChannelPort]);
        await new Promise((r) => setTimeout(r, 800));
        owners = pidsListeningOn([gdbPort, sideChannelPort]);
    }
    else if (owners.length > 0 && waitPortSeconds > 0) {
        const deadline = Date.now() + waitPortSeconds * 1000;
        while (owners.length > 0 && Date.now() < deadline) {
            console.log(`[run-demo] puertos ocupados por PID(s) ${owners.join(',')}; esperando (--wait-port ${waitPortSeconds}s)...`);
            await new Promise((r) => setTimeout(r, 1000));
            owners = pidsListeningOn([gdbPort, sideChannelPort]);
        }
    }
    if (owners.length > 0) {
        // No conectar con una instancia ajena: produciria capturas cruzadas.
        console.error(`[run-demo] puerto GDB ${gdbPort} o canal lateral ${sideChannelPort} ocupado por PID(s) ${owners.join(',')}.`);
        console.error('  No me conecto a una instancia ajena (evita capturas cruzadas). Opciones:');
        console.error('  --wait-port <segundos> para esperar a que el otro hilo termine, o');
        console.error('  --reset-emulator para liberar SOLO los PIDs que escuchan esos puertos.');
        process.exit(1);
    }
    console.log(`[run-demo] launching ${demoName}`);
    await conn.connect({ forceBreak: false, initializeStopped: true });
    const protocol = conn.getProtocol();
    const runStatusSymbol = findMapSymbol(builtMap, 'g_eng_run_status');
    if (runStatusSymbol !== null) {
        report.runStatus = {
            symbol: `0x${runStatusSymbol.toString(16)}`,
            readyProbeSymbol: findMapSymbol(builtMap, 'eng_debug_ready_probe') !== null ? `0x${findMapSymbol(builtMap, 'eng_debug_ready_probe').toString(16)}` : null,
            statusFile: statusFilePath,
        };
    }
    const readyProbeSymbol = findMapSymbol(builtMap, 'eng_debug_ready_probe');
    if (hasArg('--require-ready') && readyProbeSymbol !== null) {
        console.log(`[run-demo] ready probe breakpoint at linked 0x${readyProbeSymbol.toString(16)}`);
        await protocol.setBreakpoint(readyProbeSymbol);
    }
    await protocol.continue();
    if (diskAdf !== '') {
        // El reset inicial de WinUAE (`m68k_go`/`custom_reset`) libera DF0; qRcmd exige la CPU
        // detenida. Se deja pasar el reset, se para brevemente la CPU (aun en el arranque de
        // Kickstart, mucho antes de la demo), se inserta el disco y se reanuda (DT-017/214).
        const insertPath = diskAdf.replace(/\\/g, '/');
        await new Promise((resolve) => setTimeout(resolve, 5000));
        await protocol.pause();
        const insertReply = await protocol.sendMonitorCommand(`df0 insert "${insertPath}"`, 5000);
        report.diskInsert = insertReply;
        console.log(`[run-demo] DF0 insert: ${insertPath}`);
        await protocol.continue();
    }
    if (hasArg('--require-launch-marker')) {
        console.log(`[run-demo] waiting for startup launch marker (${loadTimeoutMs} ms)`);
        const launch = await waitForStatusFile(statusFilePath, loadTimeoutMs);
        report.launchMarker = launch;
        if (launch.status === 'timeout') {
            report.status = 'launch_marker_timeout';
            fs.writeFileSync(path.join(outputDir, 'run-report.json'), JSON.stringify(report, null, 2), 'utf8');
            throw new Error('AmigaDOS no llego a lanzar la demo antes del timeout.');
        }
    }
    if (!hasArg('--no-side-channel') && runStatusSymbol !== null && !hasArg('--require-ready')) {
        console.log(`[run-demo] waiting for side-channel run status (${sideChannelTimeoutMs} ms)`);
        try {
            const side = await waitForSideChannelRunStatus({
                linkedSymbol: runStatusSymbol,
                mapSections: builtMapSections,
                timeoutMs: sideChannelTimeoutMs,
                pollMs: sideChannelPollMs,
                port: sideChannelPort,
            });
            report.sideChannel = side;
            if (side.status === 'ready') {
                if (settleMs > 0) {
                    console.log(`[run-demo] side-channel READY; settling ${settleMs} ms`);
                    await sleep(settleMs);
                }
            }
            else if (side.status === 'failed') {
                report.status = 'side_channel_failed';
                // Instrumentacion de diagnostico: volcar el estado del canal lateral y la
                // direccion runtime resuelta ANTES de abortar, para distinguir entre un
                // "la demo fallo en init real" (detail=0x00XXXXXX codigo de mark_failed, con
                // state.sections sanas) y un falso positivo de relocalizacion de simbolo
                // (runtimeAddress sobre seccion equivocada -> detalle basura con magic
                // coincidente).
                report.sideChannelFail = {
                    runtimeAddress: side.runtimeAddress ? `0x${side.runtimeAddress.toString(16)}` : null,
                    linkedSymbol: runStatusSymbol !== null ? `0x${runStatusSymbol.toString(16)}` : null,
                    sections: side.state?.sections ?? null,
                    detailHex: typeof side.value?.detail === 'number'
                        ? `0x${side.value.detail.toString(16)}`
                        : side.value?.detail ?? null,
                };
                fs.writeFileSync(path.join(outputDir, 'run-report.json'), JSON.stringify(report, null, 2), 'utf8');
                throw new Error(`La demo informo FAILED por canal lateral: detail=${side.value?.detail ?? '?'} (hex=0x${(side.value?.detail ?? 0).toString(16)})`);
            }
            else {
                report.status = `side_channel_${side.status}`;
                fs.writeFileSync(path.join(outputDir, 'run-report.json'), JSON.stringify(report, null, 2), 'utf8');
                if (!hasArg('--allow-timeout-fallback')) {
                    const lastState = side.value?.state;
                    const lastDetail = side.value?.detail;
                    throw new Error(`La demo no alcanzo READY por canal lateral en ${sideChannelTimeoutMs} ms: ${side.status}` +
                        ` (ultimo state=${lastState ?? '?'} detail=0x${(lastDetail ?? 0).toString(16)})`);
                }
                console.log(`[run-demo] side-channel ${side.status}; explicit fallback wait ${waitMs} ms`);
                await sleep(waitMs);
            }
        }
        catch (err) {
            report.sideChannel = { status: 'unavailable', error: err.message };
            report.status = 'side_channel_unavailable';
            fs.writeFileSync(path.join(outputDir, 'run-report.json'), JSON.stringify(report, null, 2), 'utf8');
            if (!hasArg('--allow-timeout-fallback')) {
                throw err;
            }
            console.log(`[run-demo] side-channel unavailable (${err.message}); explicit fallback wait ${waitMs} ms`);
            await sleep(waitMs);
        }
    }
    else if (hasArg('--require-ready') && readyProbeSymbol !== null) {
        console.log(`[run-demo] waiting for ready probe breakpoint (${readyTimeoutMs} ms)`);
        const stopReply = await protocol.waitForStop(readyTimeoutMs);
        await protocol.clearBreakpoint(readyProbeSymbol);
        report.runStatus = { ...report.runStatus, result: { status: 'ready', stopReply } };
        await protocol.continue();
        if (settleMs > 0) {
            console.log(`[run-demo] READY; settling ${settleMs} ms`);
            await sleep(settleMs);
        }
    }
    else if (hasArg('--require-ready') && runStatusSymbol !== null) {
        console.log(`[run-demo] waiting for debug status file (${readyTimeoutMs} ms)`);
        const ready = await waitForStatusFile(statusFilePath, readyTimeoutMs);
        report.runStatus = { ...report.runStatus, result: ready };
        if (ready.status !== 'ready') {
            report.status = `run_status_${ready.status}`;
            fs.writeFileSync(path.join(outputDir, 'run-report.json'), JSON.stringify(report, null, 2), 'utf8');
            throw new Error(`La demo no alcanzo READY: ${ready.status}`);
        }
        if (settleMs > 0) {
            console.log(`[run-demo] READY; settling ${settleMs} ms`);
            await sleep(settleMs);
        }
    }
    else {
        console.log(`[run-demo] fallback wait ${waitMs} ms`);
        await sleep(waitMs);
    }
    let watchdogArmed = false;
    let watchdogAddress = null;
    if (watchdogEnabled) {
        const explicit = watchdogAddressText === '' ? null : parseInt(watchdogAddressText, 0);
        watchdogAddress = explicit !== null && Number.isFinite(explicit)
            ? explicit
            : (report.sideChannel?.runtimeAddress ? report.sideChannel.runtimeAddress + 8 : null);
        if (watchdogAddress === null) {
            console.log('[run-demo] aviso: --watchdog sin direccion y sin run-status runtime; se omite');
        }
        else {
            const arm = await sendSideChannelCommand(sideChannelPort, `watchdog arm 0x${watchdogAddress.toString(16)} 4 ${watchdogTimeoutFrames} ${watchdogMode}`);
            report.watchdog = {
                address: `0x${watchdogAddress.toString(16)}`,
                timeoutFrames: watchdogTimeoutFrames,
                mode: watchdogMode,
                arm,
            };
            watchdogArmed = true;
            console.log(`[run-demo] watchdog arm 0x${watchdogAddress.toString(16)} ${watchdogTimeoutFrames} campos (${watchdogMode})`);
        }
    }
    // (La lectura de `--read-debugperiph` va **despues** de inyectar la entrada: los
    // contadores deben reflejar el efecto de los clicks del raton; ver mas abajo.)
    // --hide <bpl,spr,blt,cop[,cop:l0-l1]>: captura con canales de render apagados (escena
    // simplificada para vision). Preferente: comando `render` del canal lateral (WinUAE-DBG con
    // soporte; apaga el canal en el emulador y el Copper puede cegarse en un rango de lineas);
    // fallback: parchear el DMACON de las copperlist en Chip (ver `patchCopperDmacon`). No
    // requiere recompilar la demo.
    const hideArg = String(argValue('--hide', ''));
    if (hideArg !== '') {
        const accepted = await applyRenderToggles(sideChannelPort, hideArg);
        if (!accepted) {
            const bits = { bpl: 0x100, spr: 0x20, blt: 0x40, cop: 0x80 };
            let mask = 0;
            for (const item of hideArg.split(',').map((s) => s.trim().toLowerCase()).filter((s) => s !== '')) {
                if (bits[item] === undefined) {
                    continue;
                }
                mask |= bits[item];
            }
            if (mask !== 0) {
                const patched = await patchCopperDmacon(sideChannelPort, mask);
                console.log(`[run-demo] --hide ${hideArg}: ${patched.count} MOVE DMACON parcheados (mascara 0x${mask.toString(16)}): ${patched.hex}`);
            }
        }
    }
    // WinUAE-DBG v2.1: aplicar reglas protect (block/set) tras READY
    if (protectSpecs.length > 0) {
        report.protects = report.protects || [];
        const runtimeSections = report.sideChannel?.state?.sections ?? null;
        for (const spec of protectSpecs) {
            let addr = null;
            if (/^0x[0-9a-fA-F]+$/.test(spec.target)) {
                addr = parseHexNumber(spec.target);
            }
            else {
                const symbol = findMapSymbol(builtMap, spec.target);
                if (symbol === null) {
                    console.log(`[run-demo] protect: simbolo '${spec.target}' no encontrado en .map; se omite`);
                    continue;
                }
                if (!runtimeSections) {
                    console.log(`[run-demo] protect: sin secciones runtime (canal lateral) para relocar '${spec.target}'; se omite`);
                    continue;
                }
                addr = resolveRuntimeSymbolAddress(symbol, builtMapSections, runtimeSections);
            }
            if (addr === null || addr <= 0) {
                console.log(`[run-demo] protect: no se pudo resolver '${spec.target}'; se omite`);
                continue;
            }
            const modeCmd = spec.mode === 'block' ? 'block' : `set=0x${parseHexNumber(spec.mode.slice(4)).toString(16)}`;
            const cmd = `protect ${addr.toString(16)} ${modeCmd} size=${spec.size} src=cpudw`;
            console.log(`[run-demo] protect ${cmd}`);
            const reply = await protocol.sendMonitorCommand(cmd, 10000);
            report.protects.push({
                target: spec.target,
                runtimeAddr: `0x${addr.toString(16)}`,
                size: spec.size,
                mode: spec.mode,
                reply: Buffer.from(reply, 'hex').toString('utf8').trim(),
            });
        }
    }
    // Conmutación de técnica por `g_tech_new` (1..kTechCount), el hook directo que
    // el update de la demo ya consume (sin lógica de make/break): un único poke con
    // lock `takeover` en la fase pre-secuencia selecciona la técnica concreta. Es la
    // vía robusta y simple de "simular una tecla" en WinUAE (el port serie de CIAA
    // `input key` provocaba una excepción en la demo; ver input_poll.hpp).
    let automationKeyAddr = null;
    let automationKeyValue = 0;
    if (automationKeyArg !== '') {
        const parsed = parseInt(automationKeyArg, 10);
        automationKeyValue = Number.isInteger(parsed) && parsed >= 1 && parsed <= 9 ? parsed : 0;
        // Dirección runtime de `g_tech_new` anclada al símbolo PROBADO
        // `g_eng_run_status` (report.sideChannel.runtimeAddress): ambas viven en el
        // mismo hunk de datos y `resolveRuntimeSymbolAddress` cae en su fallback
        // (incorrecto) para símbolos tempranos, así que se aplica el delta del .map
        // sobre la base ya verificada.
        const mapKey = findMapSymbol(builtMap, 'g_tech_new');
        const kbdRuntimeSections = report.sideChannel?.state?.sections ?? null;
        if (mapKey !== null && kbdRuntimeSections) {
            automationKeyAddr = resolveRuntimeSymbolAddress(mapKey, builtMapSections, kbdRuntimeSections);
        }
        if (automationKeyAddr === null) {
            console.log('[run-demo] aviso: no se pudo resolver g_tech_new; se ignora --automation-key');
        }
        else {
            // Se inyecta ANTES de la secuencia (fase ratón/protect); la secuencia captura
            // el estado POST-conmutación.
            console.log(`[run-demo] automation key (tecnica) ${automationKeyValue} -> 0x${automationKeyAddr.toString(16)} (pre-secuencia)`);
            const valueHex = String(automationKeyValue).padStart(2, '0');
            await withSideChannelLock(sideChannelPort, 'takeover', 'run-demo', async () => {
                await sendSideChannelCommand(sideChannelPort, `poke ${sideAddr(automationKeyAddr)} ${valueHex}`);
            });
            const readback = await sendSideChannelCommand(sideChannelPort, `mem ${sideAddr(automationKeyAddr)} 1`).catch((err) => String(err));
            report.automationKey = {
                sample: 'pre-sequence',
                technique: automationKeyValue,
                address: `0x${automationKeyAddr.toString(16)}`,
                readback,
            };
        }
    }
    if (mouseRoute.length > 0) {
        const clickHoldMs = Math.max(20, parseInt(argValue('--mouse-click-ms', '80'), 10));
        console.log(`[run-demo] injecting natural mouse route (${mouseRoute.length} steps)`);
        for (const step of mouseRoute) {
            await protocol.sendMonitorCommand(`input mouse abs ${step.x} ${step.y}`, 5000);
            if (mouseStepDelayMs > 0) {
                await sleep(mouseStepDelayMs);
            }
            if (step.dwellAfterMs) {
                await sleep(step.dwellAfterMs);
            }
            if (step.clickAfter) {
                await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 1`, 5000);
                await sleep(clickHoldMs);
                await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 0`, 5000);
            }
        }
        report.mouseRoute = {
            steps: mouseRoute.length,
            first: mouseRoute[0],
            last: mouseRoute[mouseRoute.length - 1],
            button: mouseButton,
            clickedWaypoints: hasArg('--mouse-click-waypoints'),
        };
    }
    if (mousePath.length > 0) {
        console.log(`[run-demo] injecting mouse path with ${mousePath.length} points`);
        if (hasArg('--mouse-drag')) {
            await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 1`, 5000);
        }
        for (const [index, point] of mousePath.entries()) {
            await protocol.sendMonitorCommand(`input mouse abs ${point.x} ${point.y}`, 5000);
            if (mouseDelayMs > 0 && index + 1 < mousePath.length) {
                await sleep(mouseDelayMs);
            }
        }
        if (hasArg('--mouse-drag')) {
            await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 0`, 5000);
        }
        if (hasArg('--mouse-click')) {
            await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 1`, 5000);
            await sleep(Math.max(20, parseInt(argValue('--mouse-click-ms', '80'), 10)));
            await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 0`, 5000);
        }
        report.mouse = {
            points: mousePath.length,
            first: mousePath[0],
            last: mousePath[mousePath.length - 1],
            button: mouseButton,
            clicked: hasArg('--mouse-click'),
            dragged: hasArg('--mouse-drag'),
        };
    }
    if (mouseClickAt) {
        console.log(`[run-demo] injecting relative mouse click at (+${mouseClickAt.x},+${mouseClickAt.y})`);
        await protocol.sendMonitorCommand(`input mouse move ${mouseClickAt.x} ${mouseClickAt.y}`, 5000);
        await sleep(Math.max(0, parseInt(argValue('--mouse-move-ms', '150'), 10)));
        await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 1`, 5000);
        await sleep(Math.max(20, parseInt(argValue('--mouse-click-ms', '80'), 10)));
        await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 0`, 5000);
        report.mouse = {
            relative: { dx: mouseClickAt.x, dy: mouseClickAt.y },
            button: mouseButton,
            clicked: true,
        };
    }
    if (mouseDragAt) {
        console.log(`[run-demo] injecting relative mouse drag at (+${mouseDragAt.x},+${mouseDragAt.y})`);
        await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 1`, 5000);
        await protocol.sendMonitorCommand(`input mouse move ${mouseDragAt.x} ${mouseDragAt.y}`, 5000);
        await sleep(Math.max(0, parseInt(argValue('--mouse-move-ms', '150'), 10)));
        await protocol.sendMonitorCommand(`input mouse button ${mouseButton} 0`, 5000);
        report.mouse = {
            relative: { dx: mouseDragAt.x, dy: mouseDragAt.y },
            button: mouseButton,
            dragged: true,
        };
    }
    // WinUAE-DBG v2.1: leer el periférico de depuración **tras inyectar la entrada**
    // (opt-in). `--read-debugperiph [sub]` envía `monitor debugperiph [sub]` y vuelca la
    // respuesta. Útil para leer los contadores del benchmark o el efecto de la entrada
    // inyectada (clicks del ratón) en el estado de la UI.
    const debugPeriphSub = argValue('--read-debugperiph', null);
    if (debugPeriphSub !== null) {
        const cmd = debugPeriphSub ? `debugperiph ${debugPeriphSub}` : 'debugperiph';
        const reply = await protocol.sendMonitorCommand(cmd, 10000);
        console.log(`[run-demo] ${cmd}:\n${Buffer.from(reply, 'hex').toString('utf8').trim()}`);
    }
    // --keys: inyecta teclas Amiga por **rawkey** (hex, separadas por comas; p. ej. --keys 0x45,0x44)
    // vía el monitor `input key <rawkey>` de WinUAE-DBG. Sirve para validar la entrada de teclado por
    // IRQ (mini-SO `os::enable_keyboard`).
    //
    // NO FIABLE en esta build: `input key` mapea a `256+sc`, que cae en eventos `SPC_*` (acciones, no
    // teclas); y el mapeo `rawkey->id` del binario no coincide con el árbol de fuentes NI es estable
    // entre ejecuciones (el MCU del teclado acepta las teclas con latencia/variación). Usa
    // `--key-events <id>` (id crudo; calibrable con `--key-scan`). Ver
    // `docs/reference/emulators/winuae/keyboard-injection.md`.
    const keysToInject = argValue('--keys', '')
        .split(',')
        .map((value) => value.trim())
        .filter((value) => value !== '');
    if (keysToInject.length > 0) {
        console.log('[run-demo] aviso: `--keys` usa el monitor `input key` (mapeo `256+sc`, cae en `SPC_*`) y no ' +
            'es fiable en esta build. Usa `--key-events <id>` (id crudo; calibrable con `--key-scan`).');
        const keyHoldMs = Math.max(10, parseInt(argValue('--key-hold-ms', '60'), 10));
        console.log(`[run-demo] injecting ${keysToInject.length} key(s)`);
        let keyCount = 0;
        for (const raw of keysToInject) {
            const rk = parseInt(raw, 16); // rawkey Amiga (hex)
            if (Number.isNaN(rk))
                continue;
            await protocol.sendMonitorCommand(`input key ${rk} 1`, 5000);
            await sleep(keyHoldMs);
            await protocol.sendMonitorCommand(`input key ${rk} 0`, 5000);
            await sleep(keyHoldMs);
            keyCount++;
        }
        report.keys = { count: keyCount, scancodes: keysToInject };
    }
    // --joy: inyecta direcciones/botones de joystick (`input joy <port> <dir|button> <1|0>`); a
    // diferencia del teclado, el monitor usa nombres de evento (`INPUTEVENT_JOY1_LEFT`...), así que es
    // fiable. Spec: `port:dir` separado por comas, p. ej. `--joy 1:left` (joystick del puerto 2) o
    // `--joy 1:up,1:fire`. port 0 = joystick 1, port 1 = joystick 2.
    // Con `--joy-through-sequence`, la pulsacion se mantiene durante la captura de secuencia y se
    // suelta al terminar: asi el frame capturado muestra el efecto (salto/movimiento) en vez de
    // capturar despues del release, que en juegos con fisica corta ya ha vuelto al reposo.
    const joySpecs = argValue('--joy', '')
        .split(',')
        .map((value) => value.trim())
        .filter((value) => value !== '');
    const joyThroughSequence = hasArg('--joy-through-sequence') && sequenceFrames > 0;
    const heldJoySpecs = [];
    if (joySpecs.length > 0) {
        const keyHoldMs = Math.max(10, parseInt(argValue('--joy-hold-ms', '200'), 10));
        console.log(`[run-demo] injecting ${joySpecs.length} joystick input(s)`);
        let joyCount = 0;
        for (const spec of joySpecs) {
            const [portText, dir] = spec.split(':').map((v) => v.trim());
            const port = parseInt(portText, 10);
            if (Number.isNaN(port) || !dir)
                continue;
            await protocol.sendMonitorCommand(`input joy ${port} ${dir} 1`, 5000);
            if (joyThroughSequence) {
                heldJoySpecs.push(spec);
                joyCount++;
                continue;
            }
            await sleep(keyHoldMs);
            await protocol.sendMonitorCommand(`input joy ${port} ${dir} 0`, 5000);
            await sleep(keyHoldMs);
            joyCount++;
        }
        report.joy = {
            count: joyCount,
            specs: joySpecs,
            heldThroughSequence: joyThroughSequence ? heldJoySpecs : undefined,
        };
    }
    // --key-scan <from>-<to>: calibra el mapeo `event id -> rawkey` **contra el binario en marcha**
    // (los ids de la build pueden diferir de su árbol de fuentes). En cada id inyecta el evento y lee
    // el bitmask `g_key_mask` (128 bits) de la demo por el canal lateral; el delta respecto al id
    // anterior da el/los rawkey(s) de ese id (sin depender del "último"). Imprime los pares.
    // Se usa para generar la tabla que consume `--keys`.
    const keyScanArg = argValue('--key-scan', '');
    if (keyScanArg !== '') {
        const mm = keyScanArg.match(/^(0x[0-9a-fA-F]+|[0-9]+)-(0x[0-9a-fA-F]+|[0-9]+)$/);
        const sym = findMapSymbol(builtMap, 'g_key_mask');
        const sections = report.sideChannel?.state?.sections ?? null;
        let addr = null;
        if (mm && sym !== null && sections) {
            addr = resolveRuntimeSymbolAddress(sym, builtMapSections, sections);
        }
        if (!mm || addr === null) {
            console.log('[run-demo] aviso: --key-scan necesita <from>-<to> y poder resolver g_key_mask');
        }
        else {
            const from = parseInt(mm[1], 0);
            const to = parseInt(mm[2], 0);
            const hold = Math.max(20, parseInt(argValue('--key-hold-ms', '50'), 10));
            const hexAddr = addr.toString(16);
            // Lee los 16 B del bitmask como 4 palabras BE; devuelve la lista de rawkeys con bit a 1.
            const readSet = async () => {
                const reply = await sendSideChannelCommand(sideChannelPort, `mem 0x${hexAddr} 16`).catch(() => '');
                const m2 = reply.match(/"data"\s*:\s*"([0-9a-fA-F]+)"/);
                if (!m2 || m2[1].length < 32)
                    return null;
                const set = new Set();
                for (let w = 0; w < 4; w++) {
                    const word = parseInt(m2[1].slice(w * 8, w * 8 + 8), 16) >>> 0;
                    for (let b = 0; b < 32; b++) {
                        if ((word >>> b) & 1)
                            set.add(w * 32 + b);
                    }
                }
                return set;
            };
            const pairs = [];
            // Reset del bitmask antes de cada id (via `poke`, con lock `takeover`) para no perder
            // rawkeys cuando varios id mapean al mismo (el delta a secas los ocultaria).
            const zeroMask = '0'.repeat(32);
            await withSideChannelLock(sideChannelPort, 'takeover', 'run-demo', async () => {
                for (let id = from; id <= to; ++id) {
                    await sendSideChannelCommand(sideChannelPort, `poke 0x${hexAddr} ${zeroMask}`).catch(() => '');
                    await protocol.sendMonitorCommand(`input event ${id} 1`, 5000);
                    await sleep(hold);
                    await protocol.sendMonitorCommand(`input event ${id} 0`, 5000);
                    await sleep(hold);
                    const cur = await readSet();
                    if (cur) {
                        for (const raw of cur)
                            pairs.push({ id, raw });
                    }
                }
            });
            for (const p of pairs) {
                console.log(`[run-demo] key-scan: id ${p.id} (0x${p.id.toString(16)}) -> rawkey 0x${p.raw
                    .toString(16)
                    .padStart(2, '0')}`);
            }
            report.keyScan = pairs;
            console.log(`[run-demo] key-scan: ${pairs.length} mapeo(s)`);
        }
    }
    // --key-events: inyecta eventos de teclado por **event id de WinUAE** (`input event <id> <1|0>`).
    // Es la vía fiable: `input key <sc>` del monitor mapea a `256+sc`, que en esta build cae en los
    // eventos `SPC_*` (acciones del emulador), no en las teclas. El id correcto por rawkey Amiga se
    // obtiene de `inputevents.def` (campo `AK_*` = rawkey) del repo WinUAE-DBG; ver
    // `docs/reference/emulators/winuae/keyboard-injection.md`.
    const keyEvents = argValue('--key-events', '')
        .split(',')
        .map((value) => value.trim())
        .filter((value) => value !== '');
    if (keyEvents.length > 0) {
        const keyHoldMs = Math.max(10, parseInt(argValue('--key-hold-ms', '60'), 10));
        console.log(`[run-demo] injecting ${keyEvents.length} key event(s)`);
        let eventCount = 0;
        for (const raw of keyEvents) {
            const id = parseInt(raw, 0);
            if (Number.isNaN(id))
                continue;
            await protocol.sendMonitorCommand(`input event ${id} 1`, 5000);
            await sleep(keyHoldMs);
            await protocol.sendMonitorCommand(`input event ${id} 0`, 5000);
            await sleep(keyHoldMs);
            eventCount++;
        }
        report.keyEvents = { count: eventCount, ids: keyEvents };
    }
    if (sequenceCameraX.length > 0) {
        console.log(`[run-demo] capturing sequence by cameraX targets ${sequenceCameraX.join(',')}`);
        report.sequence = await captureFrameSequenceByRunStatusTarget(protocol, path.join(outputDir, 'sequence'), sequenceCameraX, {
            port: sideChannelPort,
            runtimeAddress: report.sideChannel?.runtimeAddress,
            timeoutMs: 1000,
        }, decodeCameraX, 'cameraX');
    }
    else if (sequenceFineX.length > 0) {
        console.log(`[run-demo] capturing sequence by fineX targets ${sequenceFineX.join(',')}`);
        report.sequence = await captureFrameSequenceByRunStatusTarget(protocol, path.join(outputDir, 'sequence'), sequenceFineX, {
            port: sideChannelPort,
            runtimeAddress: report.sideChannel?.runtimeAddress,
            timeoutMs: 1000,
        }, decodeCameraFineX, 'fineX');
    }
    else if (sequenceStepFrames > 0) {
        console.log(`[run-demo] capturing ${sequenceStepFrames} frame-step sequence frames (1 frame apart)`);
        report.sequence = await captureFrameSequenceStep(protocol, path.join(outputDir, 'sequence'), sequenceStepFrames, {
            port: sideChannelPort,
            runtimeAddress: report.sideChannel?.runtimeAddress,
            timeoutMs: 1000,
        }, readyProbeSymbol, sequenceStepStartFine);
    }
    else if (sequenceFrames > 0) {
        console.log(`[run-demo] capturing ${sequenceFrames} sequence frames every ${sequenceIntervalMs} ms`);
        const injectionEvents = [];
        const onSample = (injectCommands.length === 0)
            ? null
            : async (index, frame, frames) => {
                if (index !== injectSample - 1)
                    return;
                console.log(`[run-demo] injecting ${injectCommands.length} monitor commands after sample ${index}`);
                // `input`/`profile` requieren lock `assist`: se mantiene durante el
                // lote (la emulación sigue corriendo bajo assist) y se libera al final.
                await withSideChannelLock(sideChannelPort, 'assist', 'run-demo', async () => {
                    for (const cmd of injectCommands) {
                        const sleepMatch = cmd.match(/^sleep:(\d+)$/);
                        if (sleepMatch) {
                            const ms = parseInt(sleepMatch[1], 10);
                            await sleep(ms);
                            continue;
                        }
                        await sendSideChannelCommand(sideChannelPort, cmd);
                        injectionEvents.push(cmd);
                    }
                });
                frame.injection = { sampleAfter: index, commands: [...injectionEvents] };
            };
        report.sequence = await captureFrameSequence(protocol, path.join(outputDir, 'sequence'), sequenceFrames, sequenceIntervalMs, report.sideChannel?.runtimeAddress ? {
            port: sideChannelPort,
            runtimeAddress: report.sideChannel.runtimeAddress,
            timeoutMs: 1000,
        } : null, onSample);
        report.inputInjection = injectionEvents.length > 0 ? {
            sample: injectSample,
            commands: injectionEvents,
        } : undefined;
    }
    if (heldJoySpecs.length > 0) {
        console.log(`[run-demo] releasing ${heldJoySpecs.length} joystick input(s) held through sequence`);
        for (const spec of heldJoySpecs) {
            const [portText, dir] = spec.split(':').map((v) => v.trim());
            const port = parseInt(portText, 10);
            if (Number.isNaN(port) || !dir)
                continue;
            await protocol.sendMonitorCommand(`input joy ${port} ${dir} 0`, 5000);
        }
    }
    // Telemetría por frame (opcional): lee `g_eng_frame_telemetry` (u32 frame,
    // u16 blit_jobs, u16 blit_words, u16 copper_words, u16 fillup_extra) y el
    // bloque general `g_eng_metrics` (contadores + anillo de eventos) por el
    // canal lateral, no por GDB (readMemory sufre timeouts en este fork).
    const telemetrySymbol = findMapSymbol(builtMap, 'g_eng_frame_telemetry');
    const metricsSymbol = findMapSymbol(builtMap, 'g_eng_metrics');
    const sideSections = report.sideChannel?.state?.sections;
    if (telemetrySamples > 0 && Array.isArray(sideSections) && sideSections.length > 0 &&
        (telemetrySymbol !== null || metricsSymbol !== null)) {
        let telAddr = telemetrySymbol === null
            ? null : resolveRuntimeSymbolAddress(telemetrySymbol, builtMapSections, sideSections);
        let metricsAddr = metricsSymbol === null
            ? null : resolveRuntimeSymbolAddress(metricsSymbol, builtMapSections, sideSections);
        // Ambos símbolos están en `.data`: usar el run status ya verificado evita
        // el desfase de orden de secciones del mapa en este fork.
        if (runStatusSymbol !== null && report.sideChannel?.runtimeAddress) {
            if (telemetrySymbol !== null) {
                telAddr = report.sideChannel.runtimeAddress + (telemetrySymbol - runStatusSymbol);
            }
            if (metricsSymbol !== null) {
                metricsAddr = report.sideChannel.runtimeAddress + (metricsSymbol - runStatusSymbol);
            }
        }
        if (telAddr !== null || metricsAddr !== null) {
            report.telemetry = [];
            report.metrics = [];
            for (let t = 0; t < telemetrySamples; ++t) {
                if (telAddr !== null) {
                    try {
                        const reply = JSON.parse(await sendSideChannelCommand(sideChannelPort, `mem 0x${telAddr.toString(16)} 12`, 4000));
                        if (!reply.ok || typeof reply.data !== 'string' || reply.data.length < 24) {
                            throw new Error(`lectura de telemetría inválida: ${JSON.stringify(reply)}`);
                        }
                        const b = Buffer.from(reply.data, 'hex');
                        // m68k es big-endian: leer los campos del struct en BE.
                        report.telemetry.push({
                            frame: b.readUInt32BE(0),
                            blit_jobs: b.readUInt16BE(4),
                            blit_words: b.readUInt16BE(6),
                            copper_words: b.readUInt16BE(8),
                            fillup_extra: b.readUInt16BE(10),
                        });
                    }
                    catch (err) {
                        report.telemetry.push({ error: err instanceof Error ? err.message : String(err) });
                    }
                }
                if (metricsAddr !== null) {
                    try {
                        // MetricsBlock: offset 0..83 de cabecera + 16 eventos de 12 bytes.
                        const reply = JSON.parse(await sendSideChannelCommand(sideChannelPort, `mem 0x${metricsAddr.toString(16)} 276`, 4000));
                        if (!reply.ok || typeof reply.data !== 'string' || reply.data.length < 552) {
                            throw new Error(`lectura de métricas inválida: ${JSON.stringify(reply)}`);
                        }
                        const b = Buffer.from(reply.data, 'hex');
                        const slots = Math.min(b[6], 16);
                        const values = [];
                        for (let i = 0; i < slots; ++i)
                            values.push(b.readUInt32BE(12 + i * 4));
                        const eventTotal = b.readUInt32BE(76);
                        const eventHead = b[80];
                        const eventCount = Math.min(b[81], 16);
                        const events = [];
                        for (let i = 0; i < eventCount; ++i) {
                            const idx = (eventHead - eventCount + i + 16) % 16;
                            const off = 84 + idx * 12;
                            events.push({
                                frame: b.readUInt32BE(off),
                                metric: b.readUInt16BE(off + 4),
                                value: b.readUInt32BE(off + 8),
                            });
                        }
                        report.metrics.push({
                            frame: b.readUInt32BE(8),
                            magic: b.readUInt32BE(0),
                            values,
                            event_total: eventTotal,
                            event_head: eventHead,
                            event_count: eventCount,
                            events,
                        });
                    }
                    catch (err) {
                        report.metrics.push({ error: err instanceof Error ? err.message : String(err) });
                    }
                }
                await sleep(telemetryIntervalMs);
            }
        }
    }
    // Deja que el demo procese las inyecciones de entrada (raton/teclado/joystick) antes de la
    // captura principal: si no, `screenshot.png` puede salir un frame antes del efecto del click
    // (el frame de secuencia si lo reflejaba). Ajustable con `--screenshot-settle-ms`.
    await sleep(Math.max(0, parseInt(argValue('--screenshot-settle-ms', '300'), 10)));
    // **Vía preferente: canal lateral.** El `screenshot` del monitor GDB de este fork deja
    // el subsistema de vídeo CONGELADO tras la primera captura: `screenshot.png` salía del
    // frame del arranque y la secuencia entera repetía esa imagen (frames idénticos byte a
    // byte aunque la demo avanzara). Con el canal lateral el PNG es el frame vivo y el
    // vídeo sigue refrescando (secuencias con movimiento real).
    //
    // El destino se borra ANTES de capturar y se reporta `missing_screenshot` si no se
    // reescribe: un fallo de captura no puede dejar un PNG viejo indistinguible de uno real
    // (familia DT-023/DT-025); con el canal lateral va un reintento corto por timeouts
    // puntuales.
    fs.rmSync(screenshotPath, { force: true });
    let screenshot;
    if (report.sideChannel?.runtimeAddress) {
        screenshot = await captureScreenshotViaSideChannel(sideChannelPort, screenshotPath);
        if (!fs.existsSync(screenshotPath)) {
            await sleep(300);
            screenshot = await captureScreenshotViaSideChannel(sideChannelPort, screenshotPath);
        }
        // Si el canal no sirvio la cola (tras una sesion reciente de breakpoints puede quedar
        // `queued` sin escribir; familia DT-023), cae al screenshot del monitor GDB, que
        // responde en cualquier estado; aqui la captura es unica y el run termina despues
        // (el congelado de video que motiva preferir el canal solo afecta a secuencias).
        if (!fs.existsSync(screenshotPath)) {
            screenshot = await captureScreenshot(protocol, screenshotPath);
        }
    }
    else {
        screenshot = await captureScreenshot(protocol, screenshotPath);
    }
    report.screenshotReply = screenshot.reply;
    report.screenshotReplyText = screenshot.replyText;
    if (report.sideChannel?.runtimeAddress) {
        try {
            report.finalSideChannel = await readSideChannelRunStatusOnce(sideChannelPort, report.sideChannel.runtimeAddress, 1000);
        }
        catch (err) {
            report.finalSideChannel = { ok: false, error: err.message };
        }
    }
    if (watchdogArmed) {
        try {
            const raw = await sendSideChannelCommand(sideChannelPort, 'watchdog status');
            const status = JSON.parse(raw);
            report.watchdog = { ...(report.watchdog ?? {}), status };
            if (status?.fired) {
                console.log(`[run-demo] watchdog fired: reason=${status.reason ?? '?'} pc=${status.firedPc ?? '?'} frame=${status.firedFrame ?? '?'}`);
                report.status = 'watchdog_timeout';
            }
        }
        catch (err) {
            report.watchdog = { ...(report.watchdog ?? {}), statusError: err.message };
        }
    }
    if (report.status !== 'watchdog_timeout') {
        report.status = fs.existsSync(screenshotPath) ? 'ok' : 'missing_screenshot';
    }
    fs.writeFileSync(path.join(outputDir, 'run-report.json'), JSON.stringify(report, null, 2), 'utf8');
    console.log(`[run-demo] screenshot ${screenshotPath}`);
    console.log(`[run-demo] ${report.status}`);
}
finally {
    if (hardTimeout !== null) {
        clearTimeout(hardTimeout);
        hardTimeout = null;
    }
    try {
        await conn.disconnect(stopEmulator);
        if (!stopEmulator && conn.process && typeof conn.process.unref === 'function') {
            conn.process.unref();
        }
    }
    catch {
        // Best effort cleanup: a failed disconnect should not hide the run result.
    }
    if (previousStartup !== null) {
        fs.writeFileSync(startupPath, previousStartup, 'utf8');
    }
}
if (report.status !== 'ok') {
    process.exit(1);
}
// `--keep-running`: no dejar morir el proceso (si no, el emulador hijo se cierra y la demo
// "desaparece" tras la captura). El usuario sale con Ctrl+C.
if (!stopEmulator) {
    console.log('[run-demo] --keep-running: la demo sigue en marcha (Ctrl+C para salir).');
    setInterval(() => { }, 1 << 30);
}
