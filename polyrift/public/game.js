// Polyrift browser client: connects to the C++ server over a WebSocket, draws what the
// server says is visible, and sends back keyboard/mouse input. No game rules live here.
//
// The client is six plain scripts that share one scope. index.html loads them in this order:
//   game.js    shared state, and starting everything up (the bottom of this file)
//   settings.js  the player's settings (kept in the browser) and the Settings panel
//   net.js     the WebSocket connection, the packets sent, and decoding the packets received
//   render.js  colour helpers, drawing primitives, the world, frame()
//   hud.js     minimap, leaderboard, upgrade bar, class picker, skill panel, banners, Sandbox panel
//   input.js   keyboard, mouse and touch, key bindings, the start screen and the Controls panel
// While a file loads it may only use what it or an earlier file defines. Timers, the
// connection and the first frame wait for DOMContentLoaded, when every file is in.
'use strict';

const $ = id => document.getElementById(id);
const canvas = $('game');
const ctx = canvas.getContext('2d');
const TAU = Math.PI * 2;

// ------------------------------------------------------------------ state
let ws = null, mode = '1', world = null, defs = [], miniCanvas = null;  // mode = the slot we are connected to
let state = 'menu';            // menu | play | dead
let pendingSpawn = false;
const ents = new Map();
let updSeq = 0, lastUpd = 0, updGap = 34;
const cam = { x: 0, y: 0, px: 0, py: 0, rx: 0, ry: 0, t0: 0, fov: 2000, rfov: 2000, snap: true };
const me = { alive: false, id: 0, score: 0, level: 1, prog: 0, pts: 0, skills: new Array(10).fill(0), def: 0, ups: [], name: '',
  kills: 0, assists: 0, bossKills: 0, polys: 0, cover: 1, push: 1 };
let board = { lb: [], mm: [], doms: [], n: 0 };
const messages = [];
const keys = Object.create(null);
const mouse = { x: 0, y: 0, down: false, alt: false };
const touch = { used: false, move: null, aim: null, angle: 0, press: null };  // on-screen thumb sticks (press: a button that acts when the finger lifts)
let myColor = 0;
let autofire = false, autospin = false, spinAngle = 0;
let override = false;          // auto-turrets and drones only act on the player's command
let autoLevel = false;         // touch stand-in for holding the level-up key
let banner = null;             // big centred announcement: { text, sub, color, t }
let isDev = false;             // the server accepted our developer code on this connection
let devAsked = false;          // the code has been sent on this connection
let devTree = false;           // developers toggle the class picker with T instead of holding it
let uiHits = [];               // clickable HUD regions rebuilt every frame
let reverseTank = false;       // the body faces away from the cursor
let reverseMouse = false;      // left and right mouse buttons swap jobs
let killBar = true;            // kills / assists / boss kills beside the score bar
let showLatency = false, ping = -1, pingSent = 0, pingSeq = 0;
let destructAt = 0;            // when the self-destruct key went down (0 = not held)
let chatOn = true;             // show other players' chat lines (and allow sending)
let chatOpen = false;          // the chat box is open: typing goes there, not to the tank
let touchAlt = false;          // touch stand-in for holding right-click / Shift
let touchMenu = false;         // touch: the fold-out row of buttons ("More") is open
let destructTap = 0;           // touch: when the self-destruct button was tapped once (a second tap within 3 s confirms)
const chatLog = [];            // recent lines: { name, text, color, t }
const bubbles = new Map();     // entity id -> { text, t }: the line shown above a tank
let recorder = null;           // video recording in progress
let zoneR = -1;                // Battle Royale: the safe circle as drawn (eased towards what the server last sent)
// Sandbox: what the panel is set to spawn, and whether the panel is open on a small screen
// (`host` and `shapes` come from the server once a second: only the host clears the map or changes the bots' skill)
const sand = { shape: 3, size: 0, mut: 0, boss: 0, shapes: true, open: false, list: false, host: true,
  tool: '', grow: 100, stat: 0 };  // the operator tools: the one waiting for a click on the map, the tank's size, the stat being set
let chatTeam = false;          // the chat box sends to the team only (Tab switches; /t at the start does it for one line)

function fmt(n) {
  if (n >= 999950) return (n / 1e6).toFixed(2) + 'm';
  if (n >= 1e4) return (n / 1e3).toFixed(1) + 'k';
  return Math.round(n).toLocaleString('en-US');
}

// ------------------------------------------------------------------ start
// Every script is in by now (index.html loads them in order), so the timers, the connection
// and the first frame can use whatever any of them defines.
window.addEventListener('DOMContentLoaded', () => {
  setInterval(sendInput, 33);
  setInterval(keepAlive, 10000);  // while idle on the menu
  setInterval(() => {  // latency probe: the server sends the number straight back
    if ((!showLatency && !settings.predict) || !isOpen()) return;  // (prediction uses the round trip too)
    const dv = new DataView(new ArrayBuffer(5));
    dv.setUint8(0, 8);
    dv.setUint32(1, ++pingSeq, true);
    pingSent = performance.now();
    ws.send(dv.buffer);
  }, 2000);
  window.addEventListener('resize', resize);
  resize();
  setInterval(() => { if (state !== 'play') refreshSlots(); }, 4000);
  refreshSlots();
  renderKeys();
  mode = startSlot();
  // (keep the tank: the token is settled before the first connection sends it; the server list says which server)
  const ready = loadServers();
  claimToken(() => ready.then(() => { connect(mode); refreshSlots(); }));
  requestAnimationFrame(frame);
});

// Which slot to open. An invite link ends in the slot's number (#3; #gallery is the class gallery,
// not a slot). A reload goes back to the slot this tab was in, which net.js keeps beside the tab's
// token: that is where its tank is waiting. Otherwise slot 1. A slot can change mode when its game
// ends, so a link names a slot, not a mode. (A slot the server does not have is put right by
// renderSlots once /status answers.)
function startSlot() {
  const linked = /^#(\d{1,2})$/.exec(location.hash);
  let saved = '';
  try { saved = sessionStorage.getItem(SLOT_KEY) || ''; } catch (e) { /* storage unavailable */ }
  const nav = performance.getEntriesByType ? performance.getEntriesByType('navigation')[0] : null;
  const reload = !!nav && nav.type === 'reload';
  if (/^\d{1,2}$/.test(saved) && (reload || !linked)) return saved;
  return linked ? linked[1] : '1';
}
// A new invite link typed into the address bar of an open tab only changes the address: follow it,
// unless the tab is in the middle of playing.
window.addEventListener('hashchange', () => {
  const linked = /^#(\d{1,2})$/.exec(location.hash);
  if (linked && linked[1] !== mode && state !== 'play') connect(linked[1]);
});
