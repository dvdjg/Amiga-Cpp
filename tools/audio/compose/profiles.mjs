// Perfiles declarativos (JSON) de estilos y estados de ánimo del compositor.
import * as fs from 'node:fs';
import { fileURLToPath } from 'node:url';

const DATA = JSON.parse(fs.readFileSync(fileURLToPath(new URL('./profiles.json', import.meta.url)), 'utf8'));

export const STYLES = {};
for (const [name, cfg] of Object.entries(DATA.styles)) {
  STYLES[name] = {
    ...cfg,
    name,
    progression: (minor) => (cfg.progression[minor ? 'minor' : 'major'] ?? cfg.progression.major),
  };
}
export const MOODS = DATA.moods;
export const STYLE_ALIASES = DATA.styleAliases;
export const RHYTHMS = DATA.rhythms;
export const METERS = DATA.meters;
export const BARS_PER_PATTERN = DATA.barsPerPattern;

export function normalizeStyle(name) {
  const key = String(name || '').trim().toLowerCase();
  const style = STYLE_ALIASES[key] || (key in STYLES ? key : null);
  if (!style) throw new Error(`estilo desconocido: ${name} (usa --list-styles)`);
  return style;
}

export function normalizeRhythm(name) {
  const r = String(name || 'auto').trim().toLowerCase();
  if (!RHYTHMS.includes(r)) throw new Error(`ritmo desconocido: ${name} (${RHYTHMS.join(', ')})`);
  return r;
}

export function normalizeMood(name) {
  const key = String(name || 'neutral').trim().toLowerCase();
  if (!(key in MOODS)) throw new Error(`mood desconocido: ${name} (${Object.keys(MOODS).join(', ')})`);
  return key;
}
