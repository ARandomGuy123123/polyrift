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

// ---- the page around net.js (game.js, hud.js and input.js in the browser)
const el = () => ({ value: '', hidden: true, textContent: '', innerHTML: '', className: '', appendChild() {} });
const elements = new Map();
const stats = { snapshots: 0, bytes: 0, records: 0, texts: 0, unknownShort: 0, badReads: 0, reloads: 0, wormholes: 0, effects: 0 };
const page = {
  console, TextDecoder, TextEncoder, WebSocket, performance, setTimeout, clearTimeout, Date, Math, JSON,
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
  const holes0 = stats.wormholes;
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
      slot.upgradedTo = me.ups[me.ups.length - 1];
      page.sendUpgrade(slot.upgradedTo);
      upgraded = true;
    }
    if (me.alive && me.pts > 0 && step % 3 === 0) page.sendSkill(step % 8);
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
  if (key.startsWith('portal') && stats.wormholes === holes0) fail(`${key}: no wormholes were listed`);
  return got;
}

(async () => {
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
  if (stats.reloads) fail('net.js asked to reload the page: the protocol versions differ');
  console.log(`client sync: ${failures ? 'FAILED' : 'ok'} (public/net.js, protocol ${vm.runInContext('PROTO', page)}: ${stats.snapshots} snapshots ` +
    `(${(stats.bytes / 1024).toFixed(0)} KB, ${stats.records} objects checked) and ${stats.texts} JSON messages in ${keys.join(', ')}; ` +
    `${stats.badReads} misread, ${stats.unknownShort} short records for unknown objects; ${stats.wormholes} wormhole records read; ${stats.effects} objects seen with status effects)`);
  process.exit(failures ? 1 : 0);
})().catch((e) => { console.log(`CLIENT SYNC TEST FAILED: ${e.stack || e}`); process.exit(1); });
