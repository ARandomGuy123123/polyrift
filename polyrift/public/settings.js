// Settings: what the player can change about how the game looks and feels, kept in the browser
// (localStorage), and the Settings panel on the start screen that changes them. None of it is a
// game rule: the server never hears of it. The themes are drawn in render.js (THEMES, applyTheme).
'use strict';

const SETTINGS_KEY = 'polyrift-settings';
const DEFAULT_SETTINGS = {
  theme: 'normal',
  // appearance
  borders: true, sharp: false, grid: true, hexGrid: false, nestColor: true, sepBars: false, colorBars: false, traps: 'normal',
  // what the HUD shows
  showLeaderboard: true, showNames: true, showHealth: true, showScores: true, showMinimap: true, showUpgrades: true, uiScale: 1, crosshair: false,
  // performance
  resolution: 'normal', effects: true,
  // network feel
  predict: true, smooth: true, smoothCam: false,
  // chat
  censor: false,
  // the leaderboard's view: all, players, bosses, global
  board: 'all',
};
const settings = Object.assign({}, DEFAULT_SETTINGS);
try {
  const saved = JSON.parse(localStorage.getItem(SETTINGS_KEY) || '{}');
  for (const k in DEFAULT_SETTINGS) if (typeof saved[k] === typeof DEFAULT_SETTINGS[k]) settings[k] = saved[k];
} catch (e) { /* storage unavailable or damaged: defaults */ }
if (!(settings.uiScale >= 0.75 && settings.uiScale <= 1.3)) settings.uiScale = DEFAULT_SETTINGS.uiScale;  // a damaged size would put the HUD off the screen
function saveSettings() {
  try { localStorage.setItem(SETTINGS_KEY, JSON.stringify(settings)); } catch (e) { /* storage unavailable */ }
}

// The client's own word filter for other players' chat (the server filters too, unless its owner
// switched that off). Words are matched where a word starts, capitals, stand-in digits and letters held
// down seen through (g_words, FINE_WORDS and startsWord in moderation.cpp are the server's).
const CENSOR_WORDS = ['fuck', 'shit', 'cunt', 'bitch', 'bastard', 'asshole', 'whore', 'slut', 'pussy', 'faggot', 'nigger', 'nigga', 'retard', 'rapist', 'motherf',
  'bullshit', 'horseshit', 'batshit', 'dipshit', 'clusterfuck', 'dumbfuck'];
const CENSOR_FINE = new Set(['pussycat', 'pussycats', 'pussyfoot', 'pussyfooting', 'retardant', 'retardants', 'shitake', 'shitakes', 'shitzu', 'shitzus', 'niggard', 'niggardly']);
// Three or more of a letter in a row count as the word's one or two ("fuuuck"); two are left as they are ("shiitake").
const CENSOR_RES = CENSOR_WORDS.map(w => new RegExp('^' + w.replace(/(.)\1*/g, (run, ch) => `(?:${run}(?!${ch})|${ch}{3,})`)));
const CENSOR_FOLD = { 0: 'o', 1: 'i', '!': 'i', '|': 'i', 3: 'e', 4: 'a', '@': 'a', 5: 's', $: 's', 7: 't', '+': 't' };
function censor(text) {
  if (!settings.censor) return text;
  const folded = Array.from(text, ch => CENSOR_FOLD[ch] || ch.toLowerCase());
  const out = Array.from(text), word = ch => /[\p{L}\p{N}]/u.test(ch);
  for (let i = 0; i < out.length; i++) {
    if (i > 0 && word(out[i - 1])) continue;
    let end = i;
    while (end < out.length && word(out[end])) end++;
    const run = folded.slice(i, Math.max(end, i + 11)).join('');
    if (CENSOR_FINE.has(folded.slice(i, end).join(''))) continue;
    for (const [n, w] of CENSOR_WORDS.entries()) {
      const hit = run.startsWith(w) ? w : (CENSOR_RES[n].exec(run) || [])[0];
      if (!hit) continue;
      end = Math.max(end, i + hit.length);
      for (let k = i; k < end; k++) out[k] = '*';
      break;
    }
  }
  return out.join('');
}

// ------------------------------------------------------------------ the Settings panel
// One row a setting: a tick box, or a list to pick from. Changes apply at once and are kept.
const SETTING_ROWS = [
  ['Look'],
  ['theme', 'Colour theme', () => THEMES.map(t => [t.id, t.name])],
  ['borders', 'Outlines round everything'],
  ['sharp', 'Sharp corners'],
  ['grid', 'Grid on the floor'],
  ['hexGrid', 'Hexagonal grid'],
  ['nestColor', 'Coloured nest'],
  ['sepBars', 'Shield bar apart from the health bar'],
  ['colorBars', 'Health bars in the tank\'s colour'],
  ['traps', 'Traps', () => [['normal', 'Normal'], ['pointy', 'Pointy'], ['curvy', 'Curvy']]],
  ['Screen'],
  ['showLeaderboard', 'Leaderboard'],
  ['showMinimap', 'Minimap'],
  ['showNames', 'Names over tanks'],
  ['showScores', 'Scores over tanks'],
  ['showHealth', 'Health bars'],
  ['showUpgrades', 'Upgrade choices'],
  ['crosshair', 'Crosshair'],
  ['uiScale', 'Size of the HUD', () => [[0.75, 'Small'], [0.875, 'Smaller'], [1, 'Normal'], [1.15, 'Larger'], [1.3, 'Large']]],
  ['Performance'],
  ['resolution', 'Resolution', () => [['low', 'Low (faster)'], ['normal', 'Normal'], ['full', 'Full HD and up']]],
  ['effects', 'Glows and swirls'],
  ['Network'],
  ['predict', 'Predict my movement (feels quicker on a far server)'],
  ['smooth', 'Smooth movement between updates'],
  ['smoothCam', 'Smooth camera'],
  ['Chat'],
  ['censor', 'Hide swear words in chat'],
];
function applySetting(key) {
  if (key === 'theme' || key === 'sharp') applyTheme();
  if (key === 'resolution') resize();
  if (key === 'grid' || key === 'theme') { if (world) buildMinimap(); }
}
function renderSettings() {
  const box = $('settingsGrid');
  box.textContent = '';
  for (const row of SETTING_ROWS) {
    if (row.length === 1) {
      const h = document.createElement('div');
      h.className = 'setHead';
      h.textContent = row[0];
      box.appendChild(h);
      continue;
    }
    const [key, text, options] = row;
    const label = document.createElement('label');
    label.className = 'setRow';
    const span = document.createElement('span');
    span.textContent = text;
    if (options) {
      const sel = document.createElement('select');
      for (const [v, name] of options()) {
        const o = document.createElement('option');
        o.value = String(v);
        o.textContent = name;
        if (String(settings[key]) === String(v)) o.selected = true;
        sel.appendChild(o);
      }
      sel.addEventListener('change', () => {
        settings[key] = typeof DEFAULT_SETTINGS[key] === 'number' ? Number(sel.value) : sel.value;
        saveSettings();
        applySetting(key);
      });
      label.append(span, sel);
    } else {
      const box2 = document.createElement('input');
      box2.type = 'checkbox';
      box2.checked = !!settings[key];
      box2.addEventListener('change', () => { settings[key] = box2.checked; saveSettings(); applySetting(key); });
      label.append(box2, span);
    }
    box.appendChild(label);
  }
}
window.addEventListener('DOMContentLoaded', () => {
  applyTheme();
  $('settingsBtn').addEventListener('click', () => {
    const open = $('settingsPanel').hidden;
    $('settingsPanel').hidden = !open;
    $('settingsBtn').textContent = open ? 'Hide settings' : 'Settings';
    if (open) { renderSettings(); $('settingsBtn').scrollIntoView({ block: 'start', behavior: 'smooth' }); }
  });
  $('settingsReset').addEventListener('click', () => {
    Object.assign(settings, DEFAULT_SETTINGS);
    saveSettings();
    applyTheme();
    resize();
    if (world) buildMinimap();
    renderSettings();
  });
});
