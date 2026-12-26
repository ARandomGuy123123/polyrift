#!/usr/bin/env node
// Client protocol check: does public/net.js read what the server sends?
//
//   node tests/net_sync.js [path/to/polyrift]        (or: make test-client)
//
// Starts the server on a free local port and loads the real public/net.js into a sandbox with
// stand-ins for the page (no browser needed; Node 22 or newer, for its built-in WebSocket).
// net.js's own connect() opens the WebSocket and its own sendSpawn, sendInput, sendUpgrade and
// sendSkill talk to the server, so both directions of the protocol are exercised. For every
// snapshot it checks that onUpdate read exactly the bytes there were (a reader that is one field
// out of step with Room::writeSnapshot ends early, runs past the end or throws), that no short
// record named an object the client did not have, and that what it built makes sense: ids, kinds,
// classes that exist, positions on the map, and our own tank under the name we gave. Upgrades and
// skill points sent by net.js must come back in the snapshots. Exit code 0 = all well.
'use strict';

const fs = require('fs');
const net = require('net');
const path = require('path');
const vm = require('vm');
const { spawn } = require('child_process');

const ROOT = path.resolve(__dirname, '..');
const BIN = path.resolve(process.argv[2] || path.join(ROOT, process.platform === 'win32' ? 'polyrift.exe' : 'polyrift'));
const SLOTS = 'ffa,dom,sandbox,siege,tag,portalmaze2tdm,assault';
const SECONDS_PER_SLOT = 4;
const NAME = 'SyncTest';

let failures = 0;
const fail = (what) => { failures++; console.log(`CLIENT SYNC TEST FAILED: ${what}`); };

if (typeof WebSocket !== 'function') {
  console.log(`client sync: skipped (Node ${process.version} has no built-in WebSocket; Node 22 or newer has)`);
  process.exit(0);
}
if (!fs.existsSync(BIN)) {
  console.log(`client sync: no server program at ${BIN} (build it first: make)`);
  process.exit(1);
}

// ---- net.js, with two lines added so the check can see inside onUpdate
const src = fs.readFileSync(path.join(ROOT, 'public', 'net.js'), 'utf8');
const hooks = [
  // how far the reader got, against how long the packet was
  ['  const hidden = document.hidden;', '  __consumed(o, buf.byteLength);\n  const hidden = document.hidden;'],
  // a short record for an object we do not have (the server must never send one)
  ['    let flags = tag & 0x40 ? 4 : 0, sh = 0;', '    if (!e) __unknownShort(id);\n    let flags = tag & 0x40 ? 4 : 0, sh = 0;'],
];
let patched = src;
for (const [anchor, replacement] of hooks) {
  if (patched.split(anchor).length !== 2) {
    console.log(`client sync: public/net.js has changed and this line is no longer in onUpdate once:\n  ${anchor.trim()}\nUpdate the hooks in tests/net_sync.js.`);
    process.exit(1);
  }
  patched = patched.replace(anchor, replacement);
}

// The keep-alives net.js sends: there are no timers in this check, like in a hidden tab, where they hardly run.
let keepAlives = 0;
class CountingSocket extends WebSocket {
  send(data) {
    if (data.length === 1 && data[0] === 4) keepAlives++;
    super.send(data);
  }
}

// ---- the page around net.js (game.js, hud.js and input.js in the browser)
const el = () => ({ value: '', hidden: true, textContent: '', innerHTML: '', className: '', appendChild() {} });
const elements = new Map();
const stats = { snapshots: 0, bytes: 0, records: 0, texts: 0, unknownShort: 0, badReads: 0, reloads: 0, wormholes: 0, effects: 0 };
const page = {
  console, TextDecoder, TextEncoder, WebSocket: CountingSocket, performance, setTimeout, clearTimeout, Date, Math, JSON,
  location: { protocol: 'http:', host: '', reload() { stats.reloads++; } },
  sessionStorage: { getItem: () => null, setItem() {} },
  document: { hidden: false, activeElement: null, getElementById: (id) => { if (!elements.has(id)) elements.set(id, el()); return elements.get(id); }, createElement: el },
  TAU: Math.PI * 2,
  ws: null, mode: '1', world: null, defs: [], state: 'menu', pendingSpawn: false,
  ents: new Map(), updSeq: 0, lastUpd: 0, updGap: 34,
  cam: { x: 0, y: 0, px: 0, py: 0, rx: 0, ry: 0, t0: 0, fov: 2000, rfov: 2000, snap: true },
  me: { alive: false, id: 0, score: 0, level: 1, prog: 0, pts: 0, skills: new Array(10).fill(0), def: 0, ups: [], name: NAME, kills: 0, assists: 0, bossKills: 0, polys: 0 },
  board: { lb: [], mm: [], doms: [], n: 0 },
  keys: Object.create(null), mouse: { x: 0, y: 0, down: false, alt: false }, touch: { used: false, move: null, aim: null, angle: 0 },
  autofire: true, autospin: false, spinAngle: 0, override: false, autoLevel: false, reverseTank: false, touchAlt: false,
  isDev: false, devAsked: false, devTree: false, banner: null, ping: -1, pingSent: 0, pingSeq: 0, destructAt: 0,
  chatOn: true, chatLog: [], bubbles: new Map(), zoneR: -1, cw: 1280, ch: 720, viewScale: 1,
  sand: { shape: 3, size: 0, mut: 0, boss: 0, shapes: true, open: false, host: true },
  MODE_INFO: {}, messages: [], modeInfo: () => '', holes: new Map(),
  // Portal versions: every wormhole the leaderboard message lists must be seven numbers.
  updateHoles(list) {
    for (const w of list || []) {
      stats.wormholes++;
      if (!Array.isArray(w) || w.length !== 7 || !w.every(Number.isFinite)) fail(`a wormhole record is not seven numbers: ${JSON.stringify(w)}`);
    }
  },
  held: (action) => action === 'levelup',  // hold the level-up key: free levels, so there are upgrades to take
  $: null, setStatus() {}, setDevStatus() {}, showMenu() { page.state = 'menu'; }, buildMinimap() {}, refreshSlots() {},
  pushMessage(text) { page.messages.push(text); }, closeChat() {}, fmt: String,
  __consumed(o, len) { if (o !== len) { stats.badReads++; if (stats.badReads <= 3) fail(`onUpdate read ${o} of ${len} bytes`); } },
  __unknownShort(id) { stats.unknownShort++; if (stats.unknownShort <= 3) fail(`a short record for object ${id}, which the client does not have`); },
};
page.$ = page.document.getElementById;
vm.createContext(page);
vm.runInContext(patched, page, { filename: 'public/net.js' });

// Every message passes through these first: a throw inside net.js is a failure, not a crash.
const realUpdate = page.onUpdate, realJson = page.onJson;
let current = null;  // the slot being checked: what its snapshots showed
page.onUpdate = (buf) => {
  stats.snapshots++;
  stats.bytes += buf.byteLength;
  try { realUpdate(buf); } catch (e) { fail(`onUpdate threw ${e.name}: ${e.message}`); return; }
  if (current) inspect(current);
};
let serverProto = null;
page.onJson = (m) => {
  stats.texts++;
  if (m && m.t === 'init') serverProto = m.proto;
  try { realJson(m); } catch (e) { fail(`onJson threw on a "${m && m.t}" message: ${e.message}`); }
};

// What one snapshot left behind must make sense.
function inspect(slot) {
  const { world, ents, me } = page;
  if (!world || !Array.isArray(page.defs)) return;
  const nDefs = page.defs.length, margin = 600;
  for (const [id, e] of ents) {
    stats.records++;
    const where = `${world.mode}, object ${id}`;
    if (e.id !== id || !Number.isInteger(id) || id <= 0) { slot.bad(`${where}: its id is wrong`); continue; }
    if (!(e.kind >= 0 && e.kind <= 4)) slot.bad(`${where}: kind ${e.kind} is not one of the five`);
    for (const k of ['x', 'y', 'a', 'size', 'hp']) if (!Number.isFinite(e[k])) slot.bad(`${where}: ${k} is not a finite number`);
    if (e.x < -margin || e.y < -margin || e.x > world.w + margin || e.y > world.h + margin) slot.bad(`${where}: at ${e.x}, ${e.y}, off a ${world.w} x ${world.h} map`);
    if (e.hp < 0 || e.hp > 1 || e.size <= 0 || e.size > 2000) slot.bad(`${where}: health ${e.hp} or size ${e.size} out of range`);
    if (e.st !== undefined && e.st !== 0) {  // status effects: a byte, and a tether's holder with Leech
      stats.effects++;
      if (!Number.isInteger(e.st) || e.st < 0 || e.st > 255) slot.bad(`${where}: status ${e.st} is not a byte`);
      if ((e.st & 32) && !(Number.isInteger(e.tether) && e.tether > 0)) slot.bad(`${where}: a Leech tether without its holder`);
      if (((e.st >> 6) & 3) && !(e.st & 1)) slot.bad(`${where}: Poison stacks without Poison`);
    }
    if (e.kind === 0) {
      if (!Number.isInteger(e.def) || e.def < 0 || e.def >= nDefs) slot.bad(`${where}: class ${e.def} does not exist (${nDefs} classes)`);
      if (!(e.level >= 1 && e.level <= world.maxLevel)) slot.bad(`${where}: level ${e.level}`);
      if (typeof e.name !== 'string' || e.name.includes('�')) slot.bad(`${where}: the name is not clean text`);
      if (!Array.isArray(e.tur) || !(e.alpha >= 0 && e.alpha <= 1)) slot.bad(`${where}: turrets or transparency missing`);
    }
  }
  if ((me.alive ? !(me.level >= 1 && me.level <= world.maxLevel) : !(me.level >= 0 && me.level <= world.maxLevel)) || me.def < 0 || me.def >= nDefs || me.skills.some((s) => s < 0 || s > world.maxSkill + 3) ||
      me.ups.some((u) => u < 0 || u >= nDefs) || !Number.isFinite(me.prog))
    slot.bad(`${world.mode}: our own numbers are out of range (level ${me.level}, class ${me.def})`);
  if (me.alive) {
    slot.aliveSnaps++;
    const own = ents.get(me.id);
    if (own && own.kind === 0 && own.name === NAME && own.def === me.def) slot.ownSeen++;
    slot.maxLevel = Math.max(slot.maxLevel, me.level);
    if (slot.upgradedTo >= 0 && me.def === slot.upgradedTo) slot.upgradeSeen = true;
    slot.skillSum = Math.max(slot.skillSum, me.skills.reduce((a, b) => a + b, 0));
  }
}

// Two small pieces of the page that no snapshot shows, run with the few things they need.
function checkPage() {
  const file = (name) => fs.readFileSync(path.join(ROOT, 'public', name), 'utf8');
  const cut = (text, from, to) => {
    const a = text.indexOf(from), b = text.indexOf(to, a + 1);
    if (a < 0 || b < 0) { fail(`the page check no longer finds "${a < 0 ? from : to}" (update checkPage in tests/net_sync.js)`); return ''; }
    return text.slice(a, b);
  };
  // render.js: the outline of a colour that was lightened first (a tank flashing from a hit, an elemental barrel)
  const paint = vm.createContext({});
  vm.runInContext(cut(file('render.js'), 'const shadeCache', 'function hueHex'), paint);
  const outline = vm.runInContext("shade(lighten('#4aa3df', 0.5), 0.5)", paint);
  if (outline !== 'rgb(83,105,120)') fail(`the outline of a lightened colour is ${outline}`);
  // render.js: the canvas is shown as large as it is drawn (a phone's address bar makes 100vh taller than what it shows)
  const canvas = { style: {} };
  const view = vm.createContext({ settings: { resolution: 'full' }, window: { devicePixelRatio: 2, innerWidth: 390, innerHeight: 700 }, canvas, dpr: 1, cw: 0, ch: 0, Math });
  vm.runInContext(cut(file('render.js'), 'function resize', 'function frame') + 'resize();', view);
  if (canvas.width !== 780 || canvas.height !== 1400 || canvas.style.width !== '390px' || canvas.style.height !== '700px') fail('the canvas is not shown at the size it is drawn for');
  // hud.js: on a phone held sideways the Sandbox's class picker still has every class on the screen, a developer's too
  const pen = new Proxy({ measureText: (t) => ({ width: String(t).length * 10 }) }, { get: (o, k) => o[k] || (() => {}), set: () => true });
  const classes = Array.from({ length: 354 }, (_, i) => ({ n: `Class ${i}`, hid: i >= 175, tier: i === 0 ? 0 : i < 11 ? 1 : i < 43 ? 2 : 3, up: [], shape: 0 }));
  for (const [cw, ch, isDev] of [[844, 340, false], [740, 310, false], [568, 320, false], [390, 664, true], [844, 340, true]]) {
    const hud = vm.createContext({ ctx: pen, cw, ch, isDev, defs: classes, me: { def: 0 }, touch: { used: true }, uiHits: [], COLORS: ['#fff'], myColor: 0, devTree: true,
      freePick: () => true, label() {}, bar() {}, rrect() {}, drawTank() {}, sendUpgrade() {}, binds: {}, keyLabel: () => '' });
    vm.runInContext(cut(file('hud.js'), 'function drawTree', 'function bar(') + 'drawTree(0);', hud);
    const outside = hud.uiHits.filter((h) => h.x < 0 || h.y < 0 || h.x + h.w / 2 > cw || h.y + h.h / 2 > ch).length;
    if (hud.uiHits.length !== (isDev ? 354 : 175) + 1 || outside) fail(`the class picker on a ${cw} x ${ch} screen has ${outside} of its ${hud.uiHits.length} buttons outside it`);
  }
  // hud.js: a player who may not pick from the tree (it only shows the way) does not click what the HUD has under it
  const under = vm.createContext({ ctx: pen, cw: 1280, ch: 720, isDev: false, defs: classes, me: { def: 0 }, touch: { used: false }, uiHits: [{ x: 14, y: 42, w: 86, h: 86, fn() {} }], COLORS: ['#fff'], myColor: 0, devTree: false,
    freePick: () => false, label() {}, bar() {}, rrect() {}, drawTank() {}, sendUpgrade() {}, binds: {}, keyLabel: () => '' });
  vm.runInContext(cut(file('hud.js'), 'function drawTree', 'function bar(') + 'drawTree(0);', under);
  if (under.uiHits.length) fail('a click on the class tree takes the upgrade that lies under it');
  // hud.js: on a phone held sideways the "More" button (50 wide, 6 to the left of Chat) stands clear of the level bar, with a second action or without
  const bottom = cut(file('hud.js'), 'function touchBand', 'function touchRow');
  const place = cut(file('hud.js'), "const w = 64, h = 30, x = (sandbox", 'let right = x + w');
  for (const [cw, ch] of [[568, 320], [667, 375], [740, 360], [844, 390], [932, 430]])
    for (const what of ['', 'Repel'])
      for (const open of [false, true]) {
        const hud = vm.createContext({ cw, ch, what, compact: true, sandbox: open, sand: { open }, lbX: cw - 190, mx: cw - 110, world: { chat: 1 }, chatOn: true, touchAlt: false, uiHits: [], bar() {} });
        const at = vm.runInContext(`${bottom}(() => { ${place}; return { left: x - 56, foot: y + h, band }; })()`, hud);
        if (at.left < at.band.right && at.foot > at.band.top) fail(`the More button lies on the level bar on a ${cw} x ${ch} screen${what ? ' with a second action' : ''}${open ? ' and the Sandbox panel open' : ''}`);
      }
  // hud.js: a word that is wider than the line is cut, not drawn past the edge of the message
  const wrap = vm.createContext({ ctx: pen });
  vm.runInContext(cut(file('hud.js'), 'function wrapLines', 'function pushMessage'), wrap);
  const lines = wrap.wrapLines('WWWWWWWWWWWWWWWWWW is the host', 100);
  if (lines.some((l) => l.length > 10) || lines.join('').replace(/ /g, '') !== 'WWWWWWWWWWWWWWWWWWisthehost') fail(`a long word is wrapped as ${JSON.stringify([...lines])}`);
  // hud.js: the big announcements fit the screen, the longest title and the longest line under one too
  const words = ['NEW GAME: Portal Maze Endless Boss Rush', 'Blue attacks, Green defends: take every dominator to open the door, then destroy the sanctuary. Map: D-Day in four parts. ' +
    'Four parts, and wormholes are the only way between them.'];
  for (const [cw, ch] of [[1280, 720], [844, 340], [390, 664]]) {
    const drawn = [], wide = (t, size) => t.length * size * 0.6;
    const brush = { font: '', globalAlpha: 1, measureText(t) { return { width: wide(t, parseFloat(this.font.split(' ')[1])) }; } };
    const big = vm.createContext({ ctx: brush, cw, ch, COLORS: ['#fff'], banner: { text: words[0], sub: words[1], color: 0, t: 0 }, label(text, x, y, size) { drawn.push([text, wide(text, size)]); } });
    vm.runInContext(cut(file('hud.js'), 'function wrapLines', 'function pushMessage') + cut(file('hud.js'), 'function drawBanner', 'function drawHud') + 'drawBanner(1000);', big);
    if (drawn.some((d) => d[1] > cw)) fail(`an announcement is ${Math.round(Math.max(...drawn.map((d) => d[1])))} wide on a ${cw} x ${ch} screen`);
    if (drawn.map((d) => d[0]).join(' ') !== words.join(' ')) fail('an announcement is not shown whole');
  }
  // game.js: a score just below a million is not "1000.0k"
  const score = vm.createContext({});
  vm.runInContext(cut(file('game.js'), 'function fmt', '// ----'), score);
  const shown = [9999, 99949, 999949, 999950, 1e6].map((n) => score.fmt(n)).join(' ');
  if (shown !== '9,999 99.9k 999.9k 1.00m 1.00m') fail(`scores are shown as ${shown}`);
  // settings.js: a damaged HUD size among the saved settings does not put the HUD off the screen, and the sizes on offer are kept
  const loaded = (saved) => {
    const kept = vm.createContext({ localStorage: { getItem: () => saved } });
    return vm.runInContext(cut(file('settings.js'), 'const SETTINGS_KEY', 'function saveSettings') + 'settings;', kept);
  };
  for (const size of ['0', '-1', '0.001', '50', '1e999', '"1"', 'null']) {
    const got = loaded(`{"uiScale":${size},"grid":false}`);
    if (got.uiScale !== 1 || got.grid !== false) fail(`a saved HUD size of ${size} is taken as ${got.uiScale}`);
  }
  for (const [, size] of file('settings.js').match(/\['uiScale'.*/)[0].matchAll(/\[([\d.]+), '/g))
    if (loaded(`{"uiScale":${size}}`).uiScale !== Number(size)) fail(`the HUD size ${size} is not kept`);
  // hud.js: on the narrowest phones held upright, and with a large HUD, the lines above the minimap keep off the skill
  // panel and its + buttons, the bars and buttons at the bottom keep off the minimap, and "More" covers neither
  const layout = (width, height, open, state) => {
    const texts = [], bars = [];
    const wide = (t, size) => String(t).length * size * 0.56;
    const brush = new Proxy({ font: '', measureText(t) { return { width: wide(t, parseFloat(this.font.split(' ')[1])) }; } }, { get: (o, k) => (k in o ? o[k] : () => {}) });
    const names = ['Body Damage', 'Max Health', 'Bullet Speed', 'Bullet Health', 'Bullet Penetration', 'Bullet Damage', 'Reload', 'Movement Speed', 'Shield Regeneration', 'Shield Capacity'];
    const hud = vm.createContext({ ctx: brush, cw: width, ch: height, COLORS: Array(30).fill('#fff'), SKILL_COLORS: [], INK: '#000', TAU: Math.PI * 2, EL: [], EL_NAMES: [], performance: { now: () => 0 }, $: () => null, document: {},
      settings: { board: 'all', showLeaderboard: true, showMinimap: false, showUpgrades: true, uiScale: 1 }, banner: null, messages: [], chatLog: [], chatOn: true, holes: new Map(), miniCanvas: {}, showLatency: false, fps: 60, ping: 0, zoneR: -1,
      world: { mode: 'ffa', title: 'Portal Maze Endless Boss Rush', chat: 1, doms: state.siege ? [[0, 0], [0, 0], [0, 0], [0, 0]] : [], skills: names, maxSkill: 9, freeLevel: 45, w: 5000, h: 5000 },
      board: { lb: [], mm: [], doms: [], n: 1, ...state }, me: { alive: true, id: 1, level: 20, pts: 9, prog: 0.5, score: 99999, def: 0, ups: [], skills: Array(10).fill(0) }, defs: [{ n: 'Annihilator', guns: [] }], ents: new Map(), cam: { rx: 0, ry: 0 }, viewScale: 1,
      state: 'play', isDev: false, myColor: 0, killBar: true, touch: { used: true, move: null, aim: null }, touchMenu: open, touchAlt: false, sand: { open: false }, uiHits: [], autofire: true, autospin: false, override: false, reverseTank: false, reverseMouse: false,
      autoLevel: false, destructTap: 0, destructAt: 0, recorder: null, binds: {}, mouse: { x: 0, y: 0 }, lighten: (c) => c, freePick: () => false, fullscreenOk: () => true, fullscreenOn: () => false, openChat() {}, rrect() {}, poly() {},
      toggleAutofire() {}, toggleAutospin() {}, toggleOverride() {}, toggleReverseTank() {}, toggleFullscreen() {}, tapDestruct() {}, seatKey() {}, theHill: () => null, keyLabel: () => 'N', fmt: String, held: () => false,
      label(t, x, y, size, align = 'center') { const w = wide(t, size); texts.push({ t: String(t), align, x0: align === 'right' ? x - w : align === 'left' ? x : x - w / 2, x1: align === 'right' ? x : align === 'left' ? x + w : x + w / 2, y0: y - size / 2, y1: y + size / 2 }); } });
    vm.runInContext(file('hud.js') + '\nconst paintBar = bar; bar = (x, y, w, h, part, color, text, size) => { __bars.push({ t: text, x0: x, x1: x + w, y0: y, y1: y + h }); };', Object.assign(hud, { __bars: bars }));
    vm.runInContext('drawHud(0);', hud);
    const rows = texts.filter((l) => names.includes(l.t)), pluses = texts.filter((l) => l.t === '+');
    const panel = { x0: 14, x1: Math.max(...pluses.map((l) => (l.x0 + l.x1) / 2)) + 8, y0: Math.min(...rows.map((l) => l.y0)), y1: Math.max(...rows.map((l) => l.y1)) };
    const map = { x0: width - 110, x1: width - 14, y0: height - 110, y1: height - 14 };
    const over = (p, q) => p.x0 < q.x1 && q.x0 < p.x1 && p.y0 < q.y1 && q.y0 < p.y1;
    const info = texts.filter((l) => l.align === 'right' && !/^\[/.test(l.t)), wrong = [];
    if (rows.length !== 10 || pluses.length !== 10 || !info.length || !bars.length) wrong.push('the skill panel, the lines or the bars are missing');
    for (const l of info) if (over(l, panel)) wrong.push(`"${l.t}" on the skill panel`);
    for (const l of rows) for (const k of texts) if (/^\[\d\]$/.test(k.t) && over(l, k)) wrong.push(`"${l.t}" on its key`);
    for (const b of bars) {
      if (over(b, map)) wrong.push(`"${b.t}" on the minimap`);
      if (over(b, panel)) wrong.push(`"${b.t}" on the skill panel`);
      for (const l of info) if (over(l, b)) wrong.push(`"${b.t}" on "${l.t}"`);
    }
    return wrong;
  };
  const boards = {
    rush: { rush: { wave: 12, of: 20, next: 0, bosses: 12, sancts: [1, 1, 1, 0], lose: -1 } }, siege: { siege: { taken: 1, of: 4, ot: 0, left: 233 } },
    ctf: { ctf: { ot: 0, goal: 3, left: 800, score: [1, 2], flags: [] } }, tag: { tag: [12, 11, 10, 12] }, closing: { closing: 1 },
  };
  for (const [width, height] of [[300, 649], [320, 568], [360, 640], [390, 844], [480, 853]])
    for (const open of [false, true])
      for (const [what, state] of Object.entries(boards)) {
        const wrong = layout(width, height, open, state);
        if (wrong.length) fail(`on a ${width} x ${height} screen (${what}${open ? ', "More" open' : ''}): ${wrong.slice(0, 3).join(', ')}${wrong.length > 3 ? ` and ${wrong.length - 3} more` : ''}`);
      }
  // hud.js: the line at the top of the class picker and of the boss list is on the screen, and clear of the Close button
  for (const width of [246, 300, 320, 390, 844])
    for (const list of ['drawTree', 'drawBossList']) {
      const drawn = [], buttons = [];
      const brush = new Proxy({ font: '', measureText(t) { return { width: String(t).length * parseFloat(this.font.split(' ')[1]) * 0.56 }; } }, { get: (o, k) => (k in o ? o[k] : () => {}) });
      const top = vm.createContext({ ctx: brush, cw: width, ch: 640, isDev: false, defs: classes, me: { def: 0 }, touch: { used: true }, mouse: { x: 0, y: 0 }, sand: { boss: 0 }, world: { sandbox: { bosses: [200, 201, 202] } }, uiHits: [], COLORS: ['#fff'], myColor: 0,
        devTree: true, freePick: () => true, rrect() {}, drawTank() {}, sendUpgrade() {}, binds: {}, keyLabel: () => '', bar(x) { buttons.push(x); },
        label(t, x, y, size) { drawn.push([x - String(t).length * size * 0.28, x + String(t).length * size * 0.28]); } });
      vm.runInContext(cut(file('hud.js'), 'function drawBossList', 'function bar(') + `${list}(0);`, top);
      if (drawn[0][0] < 0 || drawn[0][1] > (list === 'drawTree' ? buttons[0] : width)) fail(`the heading of ${list} runs from ${Math.round(drawn[0][0])} to ${Math.round(drawn[0][1])} on a ${width} wide screen`);
    }
  // render.js: the class picker that was open when the tank was destroyed is not open on the next one
  const picker = (state, alive) => {
    const view = vm.createContext({ settings: { uiScale: 1 }, cw: 800, ch: 600, dpr: 1, mouse: { x: 0, y: 0 }, ctx: { setTransform() {} }, state, me: { alive }, world: {}, sand: { list: false }, now: 0, devTree: true, freePick: () => true, held: () => false, drawHud() {}, drawTree() {}, drawBossList() {} });
    return vm.runInContext('{' + cut(file('render.js'), '  const u = settings.uiScale || 1, realW', '  if (u !== 1) for') + '} devTree;', view);
  };
  if (picker('dead', false) || picker('menu', false)) fail('the class picker stays open when the tank is gone, and covers the next one');
  if (!picker('play', true)) fail('the class picker closes by itself while playing');
  // input.js: an invite link to a slot the server does not have is put right, but nobody is taken out of a game
  const joined = (mode, state, ws) => {
    const rows = [1, 2].map((n) => ({ dataset: { mode: String(n) }, classList: { contains: () => false, toggle() {} }, scrollIntoView() {}, querySelector: () => ({}) }));
    const calls = [], box = { querySelectorAll: () => rows, querySelector: () => rows[0] };
    const menu = vm.createContext({ $: () => box, mode, state, ws, connect: (m) => calls.push(m) });
    vm.runInContext(cut(file('input.js'), 'function renderSlots', 'function refreshSlots') + "renderSlots({ 1: { title: 'A' }, 2: { title: 'B' } });", menu);
    return calls.join();
  };
  if (joined('99', 'menu', {}) !== '1') fail('slot 99 of a server with two slots is not put right');
  if (joined('2', 'menu', {}) !== '' || joined('99', 'play', {}) !== '') fail('a slot the server has, or a player in a game, was moved');
  // input.js: the Enter that confirms a name in an input method (Chinese, Japanese, Korean) is not Play; the next one is
  let press = null, plays = 0;
  const typing = vm.createContext({ window: { addEventListener: (type, fn) => { press = fn; } }, document: { activeElement: null }, rebinding: null, sand: {}, state: 'menu', tabbed: false, play() { plays++; } });
  vm.runInContext(cut(file('input.js'), "window.addEventListener('keydown'", "window.addEventListener('keyup'"), typing);
  const enter = (isComposing) => { press({ code: 'Enter', key: 'Enter', isComposing, preventDefault() {} }); return plays; };
  if (enter(true) !== 0) fail('the Enter that confirms a name in an input method starts the game');
  if (enter(false) !== 1) fail('Enter on the start screen starts the game');
  // ...nor is an Enter that is held down (key repeat): on the death screen it would respawn at once, unseen
  typing.state = 'dead';
  let stopped = 0;
  press({ code: 'Enter', key: 'Enter', repeat: true, preventDefault() { stopped++; } });
  press({ code: 'NumpadEnter', key: 'Enter', repeat: true, preventDefault() { stopped++; } });
  if (plays !== 1 || stopped !== 2) fail('Enter held down on the death screen respawns at once');
  if (enter(false) !== 2) fail('a new press of Enter on the death screen respawns');
  // ...and a key that is pressed on the death screen and still held when the next tank appears moves it (not one typed into the name box)
  Object.assign(typing, { state: 'dead', chatOpen: false, keys: {}, $: () => null, document: { activeElement: { tagName: 'BUTTON' } } });
  press({ code: 'KeyD', key: 'd', preventDefault() {} });
  typing.document.activeElement = { tagName: 'INPUT' };
  press({ code: 'KeyA', key: 'a', preventDefault() {} });
  if (!typing.keys.KeyD) fail('a key pressed on the death screen and still held is forgotten when the next tank appears');
  if (typing.keys.KeyA) fail('a letter typed into the name box counts as a held key');
  // input.js: while Cmd is down a Mac does not say that another key was let go: when Cmd comes up, no key is held
  let lift = null;
  const mac = vm.createContext({ window: { addEventListener: (type, fn) => { lift = fn; } }, keys: { KeyD: true, MetaLeft: true } });
  vm.runInContext(cut(file('input.js'), "window.addEventListener('keyup'", "window.addEventListener('blur'"), mac);
  lift({ code: 'KeyA', key: 'a' });
  if (!mac.keys.KeyD) fail('letting go of one key lets go of the others');
  lift({ code: 'MetaLeft', key: 'Meta' });
  if (mac.keys.KeyD) fail('a key let go while Cmd was down stays held');
  // hud.js: on a phone held sideways the number of points to spend is not under the upgrade boxes
  const labels = [], spot = vm.createContext({ me: { pts: 40 }, up: { right: 416, bottom: 156 }, sx: 14, sw: 176, sy: 156, label(text, x, y) { labels.push([text, x, y]); } });
  vm.runInContext('{' + cut(file('hud.js'), '  if (compact && me.pts === 0 && !me.ups.length) return;', '  for (let row = 0; row < rows.length').replace(/^.*\n/, '') + '}', spot);
  if (labels.length !== 1 || labels[0][0] !== 'x40' || labels[0][2] - 12 < 156) fail(`the points to spend are drawn at ${labels.map((l) => l.slice(1))}, under the upgrade boxes`);
  // hud.js: the buttons behind "More" on a phone held upright: none of them lies under the skill panel (it ends at 211)
  const moreButtons = (width, pts) => {
    const at = [], row = vm.createContext({ cw: width, ch: 844, me: { pts, id: 1 }, touchMenu: true, destructTap: 0, autofire: false, autospin: false, override: false, reverseTank: false, devTree: false, COLORS: [], uiHits: [],
      toggleAutofire() {}, toggleAutospin() {}, toggleOverride() {}, toggleReverseTank() {}, tapDestruct() {}, toggleFullscreen() {}, seatKey() {}, freePick: () => true, seatButton: () => 'Control', fullscreenOk: () => true, fullscreenOn: () => false,
      ents: new Map([[1, { flags: 1 }]]), bar(x, y, w, h, part, color, text) { if (text !== 'Less') at.push([x, y]); } });
    vm.runInContext(cut(file('hud.js'), 'function touchRow', '// The leaderboard\'s views') + 'touchRow(cw - 126, 744, {}, 0, { left: 115, right: 275, top: 778 }, 720);', row);
    return at;
  };
  if (moreButtons(390, 5).length !== 8 || moreButtons(390, 5).some(([x, y]) => x < 211 || y > 720 - 30)) fail('the buttons behind "More" lie under the skill panel or over the lines above the map');
  // hud.js: the seat button shows beside a dominator of our own, not beside a sanctuary that has fallen in Assault (the server lets nobody in)
  const seatAt = (x, fallen) => {
    const by = vm.createContext({ me: { id: 1, level: 45 }, ents: new Map([[1, { rx: x, ry: 0 }]]), myColor: 0, world: { doms: [[0, 0], [5000, 0], [9000, 0]] }, board: { doms: [0, 0, 1], assault: { open: [1, 0], fallen } }, Math });
    return vm.runInContext(cut(file('hud.js'), 'function seatButton', '// What runs along') + "seatButton({ n: 'Basic' });", by);
  };
  if (seatAt(100, [1, 0]) !== 'Control') fail('there is no Control button beside a dominator of our own');
  if (seatAt(5100, [1, 0]) !== '') fail('a Control button shows beside a sanctuary that has fallen');
  // hud.js: held upright, a phone shows the buttons behind "More" or the tools' panel, not one on the other
  const either = (cw, ch, open) => {
    const box = vm.createContext({ cw, ch, me: { pts: 5, id: 1 }, touchMenu: false, sand: { open }, destructTap: 0, uiHits: [], bar() {} });
    vm.runInContext(cut(file('hud.js'), 'function touchRow', '// The leaderboard\'s views') + 'touchRow(cw - 126, 744, {}, 0, { left: 115, right: 275, top: 778 }, 720); uiHits[0].fn();', box);
    return `${box.touchMenu} ${box.sand.open}`;
  };
  if (either(375, 667, true) !== 'true false' || either(740, 330, true) !== 'true true') fail('the buttons behind "More" are laid over the tools\' panel of a phone held upright');
  // ...nor on a phone held sideways, down to the smallest and with the HUD on "Large" (the panel's + buttons end at 220)
  const sideways = (width, height, pts) => {
    const at = [], half = Math.min(340, width * 0.4) / 2 + 4, row = vm.createContext({ cw: width, ch: height, me: { pts, id: 1 }, touchMenu: true, destructTap: 0, autofire: false, autospin: false, override: false, reverseTank: false, devTree: false, COLORS: [], uiHits: [],
      toggleAutofire() {}, toggleAutospin() {}, toggleOverride() {}, toggleReverseTank() {}, tapDestruct() {}, toggleFullscreen() {}, seatKey() {}, freePick: () => true, seatButton: () => 'Control', fullscreenOk: () => true, fullscreenOn: () => false,
      ents: new Map([[1, { flags: 1 }]]), bar(x, y, w, h, part, color, text) { if (text !== 'Less') at.push([x, y]); } });
    const chat = width - 184, more = chat - 56, top = height - 66;
    vm.runInContext(cut(file('hud.js'), 'function touchRow', '// The leaderboard\'s views') +
      `touchRow(${chat - 6}, ${more < width / 2 + half ? Math.min(height - 44, top - 34) : height - 44}, {}, 0, { left: ${width / 2 - half}, right: ${width / 2 + half}, top: ${top} }, ${height - 158});`, row);
    return at;
  };
  for (const [w, h] of [[568, 320], [649, 300], [667, 375], [740, 360], [844, 390], [932, 430]])
    for (const pts of [5, 0]) {
      const at = sideways(w, h, pts);
      if (at.length !== 8 || at.some(([x, y]) => x < (pts ? 220 : 14) || y < 0)) fail(`the buttons behind "More" lie under the skill panel or off the screen on a ${w} x ${h} phone`);
    }
  if (new Set(moreButtons(390, 0).map(([x]) => x)).size !== 3) fail('the buttons behind "More" stand three to a row while the skill panel is away');
  // hud.js: with those buttons out on a phone held sideways, the lines above the map keep to the right of them
  const lineWidth = (width, height, menu) => vm.runInNewContext(cut(file('hud.js'), 'function skillWidth', 'function touchRow') + cut(file('hud.js'), 'const infoW =', 'const line =') + 'infoW',
    { cw: width, ch: height, S: 96, compact: true, state: 'play', me: { alive: true, pts: 5 }, touch: { used: true }, touchMenu: menu });
  if (lineWidth(844, 390, true) > 226 || lineWidth(844, 390, false) < 400 || lineWidth(390, 844, true) !== 148) fail(`the lines above the map are ${lineWidth(844, 390, true)} wide beside the buttons of a phone held sideways`);
  // hud.js: on a small touch screen the line that names the switches that are on stands clear of the Level up button
  const heights = [], levelUp = vm.createContext({ compact: true, cw: 390, ch: 664, mid: 195, touch: { used: true }, world: { freeLevel: 45 }, me: { level: 5 }, def: {}, autoLevel: true, autofire: true, autospin: false,
    override: false, reverseTank: false, reverseMouse: false, uiHits: [], bar() {}, label(text, x, y, size) { heights.push([y - size / 2, y + size / 2]); } });
  vm.runInContext('{' + cut(file('hud.js'), '  if (world.freeLevel && me.level < world.freeLevel', '  // self-destruct: the key') + cut(file('hud.js'), '  const tags = [];', '  if (compact && me.pts === 0') + '}', levelUp);
  if (heights.length !== 1 || levelUp.uiHits.length !== 1 || heights[0][1] > levelUp.uiHits[0].y) fail('the line that says Autofire is on lies on the Level up button of a phone');
  // hud.js: on a narrow phone the upgrade boxes stand clear of the leaderboard, three to a row as before
  for (const cw of [320, 344, 360, 375, 390, 412, 700]) {
    const boxes = vm.createContext({ cw, me: { alive: true, ups: new Array(12).fill(0) }, state: 'play', settings: { showUpgrades: true } });
    const box = vm.runInContext(cut(file('hud.js'), 'function upgradeBox', '// Big announcement') + 'upgradeBox(true, 150);', boxes);
    const edge = 14 + box.cols * (box.B + box.gap) - box.gap;
    if (edge > cw - 150 - 14 || box.cols < 3) fail(`the upgrade boxes on a ${cw} wide screen reach to ${edge}, over the leaderboard at ${cw - 164}`);
  }
  // render.js: our own tank points at the cursor at once, but a seat takes no "reverse tank", and a Bastion's slow barrel is drawn where the server has it
  const facing = (flags, def, reverseTank) => {
    const own = vm.createContext({ e: { id: 7, flags, def: 0, rx: 0, ry: 0, ra: 1, color: 0 }, me: { id: 7, alive: true }, state: 'play', defs: [def], reverseTank, autospin: false, touch: { used: false }, mouse: { x: 0, y: 100 },
      cw: 0, ch: 0, s: 1, cam: { rx: 0, ry: 0 }, myColor: 0 });
    vm.runInContext(cut(file('render.js'), '    if (e.id === me.id && me.alive && state', '    list.push(e);'), own);
    return own.e.ra;
  };
  const down = Math.PI / 2;
  if (facing(0, {}, false) !== down || facing(0, {}, true) !== down + Math.PI) fail('our own tank is not drawn facing the cursor (or away from it, in reverse)');
  if (facing(2, {}, true) !== down) fail('a dominator is drawn facing away from where it shoots while "reverse tank" is on');
  if (facing(2, { ar: 450 }, false) !== 1) fail("a Bastion's barrel is drawn at the cursor before it has turned there");
  // render.js: a line that is shortened is not cut through the middle of an emoji
  const short = vm.createContext({ ctx: pen });
  vm.runInContext(cut(file('render.js'), 'function fitText', '// ----'), short);
  for (let w = 10; w <= 60; w += 10) if (/[\uD800-\uDBFF](?![\uDC00-\uDFFF])/.test(short.fitText('\u{1F600}\u{1F600}\u{1F600}\u{1F600}', w))) { fail('a shortened name is cut through the middle of an emoji'); break; }
  // input.js: what the start screen says about the portal versions whose rules the wormholes change
  const about = vm.createContext({});
  vm.runInContext(cut(file('input.js'), 'const MODE_INFO', '// ----'), about);
  if (/middle/.test(about.modeInfo({ base: 'koth', mode: 'portalkoth', portal: true })) || !/middle/.test(about.modeInfo({ base: 'koth', mode: 'koth' }))) fail('Portal King of the Hill is described with its hill in the middle');
  if (!/both sanctuaries/.test(about.modeInfo({ base: 'assault', mode: 'portalassault', portal: true }))) fail('Portal Assault is described with one sanctuary');
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function freePort() {
  return new Promise((resolve, reject) => {
    const s = net.createServer();
    s.once('error', reject);
    s.listen(0, '127.0.0.1', () => { const { port } = s.address(); s.close(() => resolve(port)); });
  });
}

async function checkSlot(n, key) {
  const slot = { key, problems: 0, aliveSnaps: 0, ownSeen: 0, maxLevel: 0, skillSum: 0, upgradedTo: -1, upgradeSeen: false,
    bad(what) { if (++this.problems <= 3) fail(what); } };
  current = slot;
  const snaps0 = stats.snapshots;
  page.state = 'menu';
  page.connect(String(n));
  for (let t = 0; t < 50 && !page.world; t++) await sleep(20);
  const clientProto = vm.runInContext('PROTO', page);
  if (serverProto !== null && serverProto !== clientProto) { fail(`slot ${n}: the server speaks protocol ${serverProto}, public/net.js expects ${clientProto} (it would reload the page)`); return 0; }
  if (!page.world) { fail(`slot ${n}: no init message`); return 0; }
  if (page.world.mode !== key) fail(`slot ${n} runs ${page.world.mode}, not ${key}`);
  page.sendSpawn();
  const holes0 = stats.wormholes, effects0 = stats.effects;
  // (A portal version opens its first wormholes six seconds into the game: stay long enough to see them.)
  const end = Date.now() + (key.startsWith('portal') ? 9 : SECONDS_PER_SLOT) * 1000;
  let upgraded = false, step = 0;
  while (Date.now() < end) {
    await sleep(33);
    step++;
    // wander and fire, the way the page fills these in from the keyboard and mouse
    page.keys.KeyW = step % 40 < 20; page.keys.KeyS = !page.keys.KeyW; page.keys.KeyD = step % 60 < 30; page.keys.KeyA = !page.keys.KeyD;
    page.mouse.x = 640 + Math.cos(step / 7) * 300; page.mouse.y = 360 + Math.sin(step / 7) * 300;
    page.sendInput();
    const me = page.me;
    if (me.alive && !upgraded && me.ups.length) {  // take an offered upgrade: it must come back as our class
      // (In the Sandbox a class whose shots poison, whatever is offered: what is on the shapes it hits must be read too.)
      slot.upgradedTo = key === 'sandbox' ? page.defs.findIndex((d) => d.n === 'Venom') : me.ups[me.ups.length - 1];
      page.sendUpgrade(slot.upgradedTo);
      upgraded = true;
    }
    if (me.alive && me.pts > 0 && step % 3 === 0) page.sendSkill(step % 8);
    if (key === 'sandbox' && step % 5 === 0) page.sendSand(1, 3, 2);  // big pentagons all round it, to shoot at
    if (!me.alive && page.state !== 'play' && step % 30 === 0) page.sendSpawn();
  }
  current = null;
  const got = stats.snapshots - snaps0;
  if (got < SECONDS_PER_SLOT * 10) fail(`${key}: only ${got} snapshots in ${SECONDS_PER_SLOT} s`);
  if (slot.aliveSnaps < 10) fail(`${key}: the tank sent by net.js's sendSpawn never appeared`);
  else if (slot.ownSeen < slot.aliveSnaps * 0.9) fail(`${key}: our own tank, named ${NAME}, was missing from ${slot.aliveSnaps - slot.ownSeen} of ${slot.aliveSnaps} snapshots`);
  if (slot.maxLevel < 15) fail(`${key}: holding the level-up key (input flag 64) did not level the tank up (level ${slot.maxLevel})`);
  if (slot.upgradedTo < 0) fail(`${key}: no upgrade was ever offered`);
  else if (!slot.upgradeSeen) fail(`${key}: the upgrade sent by sendUpgrade (class ${slot.upgradedTo}) never arrived`);
  if (slot.skillSum === 0) fail(`${key}: skill points sent by sendSkill never showed in the snapshots`);
  if (key === 'sandbox' && stats.effects === effects0) fail(`${key}: no object was ever seen with a status effect`);
  if (key.startsWith('portal') && stats.wormholes === holes0) fail(`${key}: no wormholes were listed`);
  return got;
}

// A server the browser refuses to connect to (http:// in the server list of a page on https://) is said on the start screen.
function checkRefused() {
  const real = page.WebSocket;
  page.WebSocket = class { constructor() { throw new Error('An insecure WebSocket connection may not be initiated'); } };
  try {
    page.connect('1');
    if (page.isOpen()) fail('a connection the browser refused counts as open');
  } catch (e) {
    fail(`connect() throws when the browser refuses the connection: ${e.message}`);
  }
  page.WebSocket = real;
}

// What belongs to one arena stays there: a Sandbox tool still armed in the next one would swallow every click.
function checkLeftBehind() {
  const real = page.WebSocket;
  page.WebSocket = class { close() {} };
  const { sand, bubbles } = page;
  Object.assign(sand, { tool: 'wall', list: true });
  page.banner = { text: 'VICTORY!', sub: '', color: 0, t: 0 };
  bubbles.set(7, { text: 'hello', t: 0 });
  page.pushMessage('Ann was tagged by Bob and joins RED');
  page.chatLog.push({ name: 'Bob', text: 'hello', color: 0, t: page.performance.now(), team: true });
  page.connect('2');
  if (sand.tool || sand.list) fail('a Sandbox tool or the boss list is still open after changing the arena');
  if (page.banner || bubbles.size) fail('the banner or the chat bubbles of the last arena are shown in the next one');
  if (page.messages.length || page.chatLog.length) fail('the messages or the chat lines of the last arena are shown in the next one');
  page.chatLog.push({ name: 'Bob', text: 'hello', color: 0, t: page.performance.now(), team: false });
  page.connect('2');
  if (page.chatLog.length !== 1) fail('the chat is lost when the same arena is connected to again');
  page.chatLog.length = 0;
  // Bubbles of tanks that are out of sight are never drawn: a new line drops the old ones.
  bubbles.set(8, { text: 'hello', t: page.performance.now() - 60000 });
  page.onJson({ t: 'chat', id: 9, name: 'A', text: 'hi', color: 0 });
  if (bubbles.has(8) || !bubbles.has(9)) fail('old chat bubbles are kept for ever');
  bubbles.clear();
  page.chatLog.length = 0;
  page.ws = null;
  page.WebSocket = real;
}

// A server that restarts can come back between a tab's failed connection and its question whether the server is there at all:
// that is no refusal, and the tab goes on trying. One that has let the tab in and then keeps refusing it is left alone.
async function checkRestart() {
  const real = { WebSocket: page.WebSocket, setTimeout: page.setTimeout, setStatus: page.setStatus, fetch: page.fetch };
  const socks = [], timers = [];
  let said = '', up = true;
  page.WebSocket = class { constructor() { this.readyState = 0; socks.push(this); } close() {} send() {} };
  page.setTimeout = (fn) => { timers.push(fn); };
  page.setStatus = (t) => { said = t; };
  page.fetch = () => (up ? Promise.resolve({ ok: true, json: () => Promise.resolve({ private: false }) }) : Promise.reject(new Error('no server')));
  const answered = () => new Promise((r) => setImmediate(r));
  const last = () => socks[socks.length - 1];
  const open = () => { last().readyState = 1; last().onopen(); };
  const drop = async () => { last().onclose(); await answered(); };
  const wait = () => { const due = timers.splice(0); for (const fn of due) fn(); return due.length; };  // the time to the next try passes
  page.connect('1');
  open();
  await drop();                                // the server goes down...
  up = false;
  if (!wait()) fail('a tab that has lost its connection tries again');
  await drop();
  if (!wait() || !/Cannot reach/.test(said)) fail('a tab goes on trying while the server is down');
  up = true;                                   // ...and is up again just after this try has failed
  await drop();
  if (!wait() || socks.length !== 4) fail(`a server that comes back as a try fails is taken for one that refuses this tab ("${said}")`);
  else {
    open();
    await drop();
    for (let i = 0; i < 5 && wait(); i++) await drop();  // now it is up, and refuses every try
    if (timers.length || socks.length > 7 || !/did not let this tab in/.test(said)) fail(`a tab the server refuses gives up and says so (${socks.length} tries, "${said}")`);
  }
  page.ws = null;
  Object.assign(page, real);
}

// A page older than the server reloads itself. If that brought back the same old page, it says so, and the words stay there.
function checkOldPage() {
  const real = { setStatus: page.setStatus, sessionStorage: page.sessionStorage };
  let said = '';
  page.setStatus = (t) => { said = t; };
  page.sessionStorage = { getItem: () => String(Date.now()), setItem() {} };  // (it has reloaded a moment ago)
  page.state = 'menu';
  page.onJson({ t: 'init', proto: vm.runInContext('PROTO', page) + 1, defs: [], lists: [] });
  if (!/out of date/.test(said)) fail(`a page that is out of date does not say so ("${said}")`);
  page.world = null;
  serverProto = null;
  Object.assign(page, real);
}

(async () => {
  checkPage();
  checkRefused();
  checkLeftBehind();
  await checkRestart();
  checkOldPage();
  const port = await freePort();
  const server = spawn(BIN, ['--port', String(port), '--bind', '127.0.0.1', '--public', path.join(ROOT, 'public'), '--slots', SLOTS, '--bots', '6'],
    { cwd: ROOT, stdio: ['ignore', 'pipe', 'pipe'] });
  let log = '';
  server.stdout.on('data', (d) => { log += d; });
  server.stderr.on('data', (d) => { log += d; });
  const stop = () => { try { server.kill(); } catch (e) { /* gone already */ } };
  process.on('exit', stop);
  for (let t = 0; t < 100 && !log.includes('server running'); t++) await sleep(50);
  if (!log.includes('server running')) { console.log(`client sync: the server did not start:\n${log}`); process.exit(1); }
  page.location.host = `127.0.0.1:${port}`;

  const keys = SLOTS.split(',');
  for (let i = 0; i < keys.length; i++) await checkSlot(i + 1, keys[i]);
  if (page.ws) { page.ws.onclose = null; page.ws.close(); }
  stop();
  if (keepAlives < 3) fail(`only ${keepAlives} keep-alives in ${keys.length * SECONDS_PER_SLOT} s without timers: the server would drop a hidden tab`);
  if (stats.reloads) fail('net.js asked to reload the page: the protocol versions differ');
  console.log(`client sync: ${failures ? 'FAILED' : 'ok'} (public/net.js, protocol ${vm.runInContext('PROTO', page)}: ${stats.snapshots} snapshots ` +
    `(${(stats.bytes / 1024).toFixed(0)} KB, ${stats.records} objects checked) and ${stats.texts} JSON messages in ${keys.join(', ')}; ` +
    `${stats.badReads} misread, ${stats.unknownShort} short records for unknown objects; ${stats.wormholes} wormhole records read; ${stats.effects} objects seen with status effects)`);
  process.exit(failures ? 1 : 0);
})().catch((e) => { console.log(`CLIENT SYNC TEST FAILED: ${e.stack || e}`); process.exit(1); });
