// The WebSocket connection: connecting to a slot, the packets the client sends, and decoding
// what the server sends back (JSON messages in onJson, binary snapshots in onUpdate).
'use strict';

const PROTO = 14;  // must equal PROTOCOL_VERSION in src/room.hpp

const decoder = new TextDecoder();

// ------------------------------------------------------------------ keep the tank
// Every tab has a secret token: 16 random bytes, made once and kept in sessionStorage, which
// belongs to the tab and survives a reload. It is sent (packet 11) the moment a connection opens.
// When a tab closes, reloads or loses its connection, the server keeps its tank for a minute;
// the same tab coming back to the same slot gets it back. The slot is kept next to the token, so a
// reload returns to the same arena. (sessionStorage is copied when a tab is duplicated: the copy
// asks the other tabs first and makes a token of its own if one of them has it. See claimToken.)
const TOKEN_KEY = 'polyrift-token', SLOT_KEY = 'polyrift-slot';
let tabToken = '';         // 32 hex digits
let tokenChannel = null;   // BroadcastChannel to the game's other tabs in this browser
let tokenClaimed = false;  // this tab has made sure no other open tab uses its token
function mintToken() {
  const b = new Uint8Array(16);
  crypto.getRandomValues(b);
  tabToken = Array.from(b, x => x.toString(16).padStart(2, '0')).join('');
  try { sessionStorage.setItem(TOKEN_KEY, tabToken); } catch (e) { /* storage unavailable: the token lasts as long as the page */ }
}
function readToken() {
  let t = '';
  try { t = sessionStorage.getItem(TOKEN_KEY) || ''; } catch (e) { /* storage unavailable */ }
  if (/^[0-9a-f]{32}$/.test(t)) tabToken = t;
  else mintToken();
}
// A duplicated tab starts with the same token as the tab it was copied from. Before the first
// connection, ask the other open tabs; one that answers "mine" means this tab needs its own.
// (The server makes sure of it as well: one token, one connection, one tank.)
function claimToken(then) {
  readToken();
  try { tokenChannel = new BroadcastChannel('polyrift-tabs'); } catch (e) { tokenChannel = null; }
  if (!tokenChannel) { tokenClaimed = true; then(); return; }
  tokenChannel.onmessage = ev => {
    const d = ev.data || {};
    if (tokenClaimed && d.ask === tabToken) tokenChannel.postMessage({ mine: tabToken });
    else if (!tokenClaimed && d.mine === tabToken) mintToken();
  };
  tokenChannel.postMessage({ ask: tabToken });
  setTimeout(() => { tokenClaimed = true; then(); }, 150);
}
function sendToken() {
  if (!isOpen() || !tabToken) return;
  const b = new Uint8Array(17);
  b[0] = 11;
  for (let i = 0; i < 16; i++) b[1 + i] = parseInt(tabToken.substr(i * 2, 2), 16);
  ws.send(b);
}
// The slot this tab is in. An invite link (#3) names a slot too: while the address names one, it
// follows the slot the tab is in, so the address bar is always a link to where the tab is.
function rememberSlot(m) {
  try { sessionStorage.setItem(SLOT_KEY, m); } catch (e) { /* storage unavailable */ }
  if (/^#\d+$/.test(location.hash) && location.hash !== '#' + m) {
    try { history.replaceState(null, '', '#' + m); } catch (e) { /* not allowed here */ }
  }
}

// ------------------------------------------------------------------ networking
// The server this page plays on: its own (empty) or one picked in the server list (host:port, and the
// join token of a private server). The start screen's server picker sets these (input.js).
let serverHost = '', serverSecure = location.protocol === 'https:', joinToken = '';
let kickedWhy = '';  // a moderator removed us: say why, and do not reconnect by ourselves
let failedTries = 0;  // connections in a row that closed without ever opening
let letIn = null;  // the server that last let this tab in (its serverHost), until it has refused one try since
let lastArena = '';  // the server and slot connect() was last called for
function serverOrigin() { return serverHost ? `${serverSecure ? 'https' : 'http'}://${serverHost}` : ''; }
function connect(m) {
  kickedWhy = '';
  mode = m;
  rememberSlot(m);
  if (ws) { ws.onclose = null; ws.onmessage = null; ws.close(); }
  ents.clear();
  world = null;
  me.alive = false;
  me.id = 0;
  sand.grow = 100;
  sand.tool = '';  // (an operator tool armed in the last arena would swallow every click in this one)
  sand.list = false;
  banner = null;  // what was announced and said there does not belong to this arena either
  bubbles.clear();
  if (lastArena !== `${serverHost}/${m}`) messages.length = chatLog.length = 0;  // (the same arena again, after a lost connection: they stay)
  lastArena = `${serverHost}/${m}`;
  isDev = devAsked = devTree = false;
  setDevStatus('', '');
  cam.snap = true;
  board = { lb: [], mm: [], doms: [], n: 0 };
  if (typeof askJoinToken === 'function') askJoinToken();  // a private server that refused the last token: ask for it again (input.js)
  const proto = (serverHost ? serverSecure : location.protocol === 'https:') ? 'wss' : 'ws';
  let sock;
  try {
    sock = new WebSocket(`${proto}://${serverHost || location.host}/ws/${m}${joinToken ? '?join=' + encodeURIComponent(joinToken) : ''}`);
  } catch (e) {  // a page on https:// may not open a connection to an http:// server
    ws = null;
    showMenu();
    setStatus('This page is on https://, so it cannot play on a server whose address is http://. Pick another server.');
    return;
  }
  sock.binaryType = 'arraybuffer';
  let opened = false;
  sock.onopen = () => { opened = true; failedTries = 0; letIn = serverHost; setStatus(''); if (ws === sock) sendToken(); };
  sock.onmessage = ev => {
    if (typeof ev.data === 'string') onJson(JSON.parse(ev.data));
    else { onUpdate(ev.data); keepAlive(); }
  };
  sock.onclose = () => {
    if (ws !== sock) return;
    ws = null;
    world = null;
    showMenu();
    if (kickedWhy) { setStatus(kickedWhy.replace(/[^.!?]$/, '$&.') + ' Pick an arena to connect again.'); return; }
    if (opened) {
      setStatus('Connection lost. Reconnecting…');
      setTimeout(() => { if (!ws && !kickedWhy) connect(mode); }, 1500);
      return;
    }
    // It never opened. A browser is not told why, so ask whether the server is there at all: if it
    // answers, it refused this tab (a ban, a wrong join token, too many connections from this address),
    // and trying again by itself every second and a half would never get in. If it does not answer, it is
    // down or restarting: keep trying, less and less often.
    failedTries++;
    fetch(serverOrigin() + '/status', { cache: 'no-store' }).then(r => (r.ok ? r.json() : Promise.reject(r.status))).then(st => {
      if (ws) return;  // (an arena was picked meanwhile)
      if (letIn === serverHost) {  // it let this tab in before: more likely it was restarting and has just come back, so try once more
        letIn = null;
        setTimeout(() => { if (!ws && !kickedWhy) connect(mode); }, 1500);
        return;
      }
      if (st && st.private) {
        const again = typeof forgetJoinToken === 'function' && forgetJoinToken();
        setStatus('This server is private and did not accept the join token' +
          (again ? ': pick an arena to type it again.' : '.') + ' After ten wrong tokens an address has to wait ten minutes.');
      } else {
        setStatus('The server did not let this tab in: this address may be banned, or has too many connections open. Pick an arena to try again.');
      }
    }).catch(() => {
      if (ws) return;
      setStatus('Cannot reach the server. Trying again…');
      setTimeout(() => { if (!ws && !kickedWhy) connect(mode); }, Math.min(30000, 1500 * 2 ** Math.min(failedTries - 1, 5)));
    });
  };
  ws = sock;
}

function isOpen() { return ws && ws.readyState === 1; }

function sendSpawn() {
  if (!isOpen() || !world) { pendingSpawn = true; return; }
  pendingSpawn = false;
  sendDevCode();  // ask for developer mode first, so the spawn that follows already uses it
  const bytes = new TextEncoder().encode(me.name);
  const b = new Uint8Array(1 + bytes.length);
  b[0] = 0;
  b.set(bytes, 1);
  ws.send(b);
}
// Send the developer code or staff token typed on the start screen (once per connection, again after it was edited, and on every click on Unlock).
function sendDevCode() {
  const code = $('code').value;
  if (!code || devAsked || !isOpen()) return false;
  devAsked = true;
  const cb = new TextEncoder().encode(code);
  const c = new Uint8Array(1 + cb.length);
  c[0] = 5;
  c.set(cb, 1);
  ws.send(c);
  return true;
}

function sendSkill(i) { if (isOpen() && me.alive && me.pts > 0) ws.send(new Uint8Array([2, i])); }
// Sandbox command (message 10): cmd, two small arguments and a point relative to our tank.
// at: true for where the mouse points, or a point on the screen (a tap); otherwise somewhere just beside the tank.
function sendSand(cmd, a = 0, b = 0, at = false) {
  if (!isOpen() || !me.alive || !world || (world.mode !== 'sandbox' && !isDev)) return;  // (a developer has the operator tools anywhere)
  let dx, dy;
  const p = at === true ? (touch.used ? null : mouse) : at;
  if (p) {
    const own = ents.get(me.id);
    dx = (p.x - cw / 2) / viewScale + (own ? cam.rx - own.rx : 0);
    dy = (p.y - ch / 2) / viewScale + (own ? cam.ry - own.ry : 0);
  } else {
    const ang = Math.random() * TAU;
    dx = Math.cos(ang) * 280;
    dy = Math.sin(ang) * 280;
  }
  const dv = new DataView(new ArrayBuffer(12));
  dv.setUint8(0, 10);
  dv.setUint8(1, cmd);
  dv.setUint8(2, a);
  dv.setUint8(3, b);
  dv.setFloat32(4, dx, true);
  dv.setFloat32(8, dy, true);
  ws.send(dv.buffer);
}
// The polygon the Sandbox panel is set to: size in bits 0-1, crasher in bit 2, mutation in bits 3-5.
// (The last entry of the "kind" row is the crasher; the others are the mutations.)
function sandShape(atCursor) {
  const muts = (world.sandbox && world.sandbox.muts) || ['Plain'];
  const crasher = sand.mut >= muts.length;
  sendSand(1, sand.shape, crasher ? 4 | (sand.size & 1) : sand.size | (sand.mut << 3), atCursor);
}
function sandBoss(atCursor) { sendSand(2, sand.boss, 0, atCursor); }
// An operator tool that waits for its point got it (a click or a tap). A wall tool stays ready for the next.
function useTool(at) {
  sendSand(TOOL_CMDS[sand.tool], 0, 0, at);
  if (sand.tool !== 'wall') sand.tool = '';
}

function sendUpgrade(def) { if (isOpen() && me.alive) ws.send(new Uint8Array([3, def & 255, def >> 8])); }

function sendInput() {
  if (!isOpen() || state !== 'play' || !me.alive) return;
  const typing = document.activeElement === $('name');
  let flags = 0;
  if (!typing) {
    if (keys.KeyW || keys.ArrowUp) flags |= 1;
    if (keys.KeyS || keys.ArrowDown) flags |= 2;
    if (keys.KeyA || keys.ArrowLeft) flags |= 4;
    if (keys.KeyD || keys.ArrowRight) flags |= 8;
    if (mouse.down || keys.Space || autofire) flags |= 16;
    if (mouse.alt || keys.ShiftLeft || keys.ShiftRight || touchAlt) flags |= 32;
    if (held('levelup')) flags |= 64;
  }
  if (override) flags |= 128;
  if (autoLevel) {
    if (world && me.level < world.freeLevel) flags |= 64;
    else autoLevel = false;
  }
  // Aim is measured from our own tank, which is not always the middle of the screen (zoom moves the view).
  const own = ents.get(me.id);
  const ox = own ? cam.rx - own.rx : 0, oy = own ? cam.ry - own.ry : 0;
  let dx = (mouse.x - cw / 2) / viewScale + ox, dy = (mouse.y - ch / 2) / viewScale + oy;
  if (touch.used) {
    const m = touch.move;
    if (m) {  // left stick: eight-way movement
      const mx = m.x - m.sx, my = m.y - m.sy, len = Math.hypot(mx, my);
      if (len > 12) {
        if (my < -0.38 * len) flags |= 1;
        if (my > 0.38 * len) flags |= 2;
        if (mx < -0.38 * len) flags |= 4;
        if (mx > 0.38 * len) flags |= 8;
      }
    }
    const a = touch.aim;
    if (a && Math.hypot(a.x - a.sx, a.y - a.sy) > 8) {  // right stick: aim, and fire while held
      touch.angle = Math.atan2(a.y - a.sy, a.x - a.sx);
      flags |= 16;
    }
    dx = Math.cos(touch.angle) * 300;
    dy = Math.sin(touch.angle) * 300;
  }
  if (autospin) {
    spinAngle += 0.11;
    dx = Math.cos(spinAngle) * 300;
    dy = Math.sin(spinAngle) * 300;
  }
  const dv = new DataView(new ArrayBuffer(11));
  dv.setUint8(0, 1);
  dv.setUint8(1, flags);
  dv.setFloat32(2, dx, true);
  dv.setFloat32(6, dy, true);
  dv.setUint8(10, reverseTank ? 1 : 0);  // second flag byte
  ws.send(dv.buffer);
}

function onJson(m) {
  if (m.t === 'init') {
    if (m.proto !== PROTO) {  // the server was updated while this tab was open: fetch the matching client
      let last = 0;
      try { last = Number(sessionStorage.getItem('polyrift-reload')) || 0; } catch (e) { /* ignore */ }
      if (Date.now() - last > 15000) {
        try { sessionStorage.setItem('polyrift-reload', String(Date.now())); } catch (e) { /* ignore */ }
        location.reload();
        return;
      }
      setStatus('This page is out of date. Please refresh.');
    }
    for (const d of m.defs) {  // the classes name their guns by number (GunLists in proto.cpp)
      d.guns = m.lists[d.guns];
      for (const t of d.tur) t[3] = m.lists[t[3]];
    }
    world = m;
    defs = m.defs;
    board = { lb: [], mm: [], doms: [], n: 0 };
    zoneR = -1;
    sand.shapes = true;
    buildMinimap();
    refreshSlots();  // the slot may have switched mode
    if (state !== 'play' && m.proto === PROTO) setStatus('');  // (what was said above to a page that is out of date stays)
    $('modeInfo').textContent = modeInfo(m);
    holes.clear();
    if (pendingSpawn) sendSpawn();
  } else if (m.t === 'ground') {  // Assault: a door has opened
    if (world) { world.ground = m.ground; buildMinimap(); }
  } else if (m.t === 'lb') {
    board = m;
    updateHoles(m.wh);
    if (m.sand) { sand.host = !!m.sand.host; sand.shapes = !!m.sand.shapes; }
  } else if (m.t === 'msg') {
    pushMessage(m.text);
  } else if (m.t === 'walls') {  // the wall tool changed the map (a map with no walls gets a grid with the first)
    if (world) { world.cell = m.cell; world.cols = m.cols; world.rows = m.rows; world.walls = m.walls; buildMinimap(); }
  } else if (m.t === 'kicked') {  // a moderator removed us, or our address is banned: the connection closes next
    kickedWhy = String(m.why || 'You were removed from the game.');
  } else if (m.t === 'role') {  // a staff token was accepted
    pushMessage(`Signed in as ${m.role}. Type $help in chat for the commands.`);
    setDevStatus(`Signed in as ${m.role}: press Play, then type $help in chat.`, 'ok');
  } else if (m.t === 'chat') {
    if (!chatOn) return;
    const raw = String(m.text).slice(0, 200), now = performance.now();
    const text = typeof censor === 'function' ? censor(raw) : raw;  // (the optional client-side filter: settings.js)
    chatLog.push({ name: String(m.name), text, color: m.color, t: now, team: !!m.team });
    if (chatLog.length > 6) chatLog.shift();
    for (const [id, b] of bubbles) if (now - b.t > 10000) bubbles.delete(id);  // (render.js only drops those of tanks on screen)
    bubbles.set(m.id, { text, t: now });
  } else if (m.t === 'banner') {
    banner = { text: m.text, sub: m.sub, color: m.color, t: performance.now() };
  } else if (m.t === 'pong') {
    if (m.v === pingSeq) ping = Math.round(performance.now() - pingSent);
  } else if (m.t === 'dev') {
    isDev = !!m.ok;
    // Why not: the server has no code at all, this address is locked out after five wrong codes
    // (m.wait = seconds left), the code came less than a second after the last one, or it is wrong.
    const mins = Math.ceil((m.wait || 0) / 60);
    const why = m.foreign ? 'Codes are only accepted on this server\'s own page, not on a page of another site.'
      : m.off ? 'This server has no developer code.'
      : m.wait > 2 ? 'Too many wrong codes from your address. Try again in ' + (mins >= 120 ? Math.ceil(mins / 60) + ' hours' : mins + (mins === 1 ? ' minute' : ' minutes')) + '.'
      : m.wait ? 'Too fast. Wait a second, then click Unlock again.'
      : 'Code not accepted. (Five wrong codes lock your address out for a while.)';
    if (isDev && m.bad) { pushMessage(m.wait ? why : 'Token not accepted.'); setDevStatus(m.wait ? why : 'Token not accepted. You are still in developer mode.', 'bad'); return; }  // (a developer's wrong staff token)
    pushMessage(isDev ? `Developer mode on. ${pickerHint(true)} and choose any class.` : m.off || m.wait || m.foreign ? why + ' Playing normally.' : 'Developer code not accepted. Playing normally.');
    setDevStatus(isDev ? `Unlocked. Press Play, then ${pickerHint()} in the game and choose any class.` : why, isDev ? 'ok' : 'bad');
  } else if (m.t === 'resume') {  // keep the tank: this tab's tank waited for it, and play goes on
    me.name = m.name || me.name;
    if (m.dev) isDev = true;
    sand.grow = m.grow || 100;  // (the size tool goes on from the size the tank has)
    pendingSpawn = false;
    cam.snap = true;  // straight to the tank, not a slide across the map from the start screen's view
    state = 'play';
    $('menu').hidden = true;
    $('death').hidden = true;
    setStatus('');
  } else if (m.t === 'away') {  // its tank did not wait: what happened, and the score it carries over
    const keep = m.keep > 0 ? `You start again with ${fmt(m.keep)} points.` : '';
    setStatus([m.fate, keep].filter(Boolean).join(' '));
  } else if (m.t === 'taken') {  // another tab (a copy of this one) has the same token and took the tank
    showMenu();
    setStatus('Your tank is now played in another tab or window. Press Play to start a new one here.');
    mintToken();  // a token of this tab's own from now on
    sendToken();
  } else if (m.t === 'closed') {
    showMenu();
    setStatus('The arena is closed. A new game starts in a few seconds.');
  } else if (m.t === 'nospawn') {
    showMenu();
    setStatus(m.why || 'Your team has no sanctuary to spawn at. You can join again when one is restored.');
  } else if (m.t === 'full') {
    showMenu();
    setStatus('This arena is full. Pick another mode or try again in a moment.');
  } else if (m.t === 'dead') {
    state = 'dead';
    mouse.down = mouse.alt = touchAlt = false;
    closeChat();
    let by = m.killer ? `Destroyed by ${m.killer}${m.killerTank ? ' (' + m.killerTank + ')' : ''}` : 'Destroyed';
    if (m.helpers && m.helpers.length) by += `, with help from ${m.helpers.join(', ')}`;
    $('deathBy').textContent = by;
    $('deathNote').textContent = m.note || '';
    $('deathStats').innerHTML = '';
    destructAt = 0;
    const mins = Math.floor(m.time / 60), secs = String(m.time % 60).padStart(2, '0');
    // The run in numbers: three wide tiles, then what was destroyed along the way.
    const tiles = [['Score', fmt(m.score), 'wide'], ['Level', m.level, 'wide'], ['Alive', `${mins}:${secs}`, 'wide'],
      ['Kills', m.kills || 0], ['Assists', m.assists || 0], ['Bosses', m.bosses || 0], ['Polygons', fmt(m.polys || 0)]];
    for (const [label, value, cls] of tiles) {
      const d = document.createElement('div');
      if (cls) d.className = cls;
      d.textContent = value;
      const s = document.createElement('span');
      s.textContent = label;
      d.appendChild(s);
      $('deathStats').appendChild(d);
    }
    $('deathTitle').textContent = `Your ${m.tank} was destroyed`;
    setTimeout(() => { if (state === 'dead') $('death').hidden = false; }, 700);
  }
}

// Binary world update. Layout mirrors Room::writeSnapshot in src/proto.cpp.
// An object we were sent in the last update comes in short form (where it is, which way it faces,
// its health; for a tank also shield, flags, transparency and turrets). What it is (shape, colour,
// size; a tank's class, level and name) comes in a full record: the first time we see the object,
// whenever one of those changes, and every few seconds anyway.
const POS_BIAS = 512, POS_SCALE = 8;  // SNAP_POS_BIAS and SNAP_POS_SCALE in src/room.hpp
function onUpdate(buf) {
  const dv = new DataView(buf);
  let o = 0;
  const u8 = () => dv.getUint8(o++);
  const u16 = () => { const v = dv.getUint16(o, true); o += 2; return v; };
  const u32 = () => { const v = dv.getUint32(o, true); o += 4; return v; };
  const f32 = () => { const v = dv.getFloat32(o, true); o += 4; return v; };
  const uvar = () => {  // seven bits a byte, the top bit says "more follows"
    let v = 0, mul = 1, b;
    do { b = u8(); v += (b & 127) * mul; mul *= 128; } while (b & 128);
    return v;
  };
  if (u8() !== 1) return;
  u32();  // server tick
  const alive = u8() === 1;
  const cx = f32(), cy = f32(), fov = f32();
  const wasMe = me.id;
  me.id = u32();
  if (me.id !== wasMe && wasMe) sand.grow = 100;  // a new tank: normal size again
  me.score = u32();
  me.level = u8();
  me.prog = f32();
  me.pts = u8();
  for (let i = 0; i < 10; i++) me.skills[i] = u8();
  me.def = u16();
  const nUp = u8();
  me.ups.length = 0;
  for (let i = 0; i < nUp; i++) me.ups.push(u16());
  me.kills = u16(); me.assists = u16(); me.bossKills = u16(); me.polys = u16();
  me.cover = u8() / 255;  // (protocol 13) the part of its speed the tank covers (Frost) and how hard it accelerates (a flag): for predictOwn
  me.push = u8() / 255;

  const now = performance.now();
  updSeq++;
  const n = u16();
  let id = 0;
  for (let i = 0; i < n; i++) {
    id = (id + uvar()) % 4294967296;  // ids travel as the difference from the one before
    const tag = u8(), kind = tag & 7, full = (tag & 0x80) !== 0;
    let shape = 0, color = 0, size = 0;
    if (full) { shape = u8(); color = u8(); size = f32(); }
    const x = u16() / POS_SCALE - POS_BIAS, y = u16() / POS_SCALE - POS_BIAS, a = (u16() / 65536) * TAU;
    const hp = u8() / 255;
    let e = ents.get(id);
    if (e && kind === 4) {  // a polygon: how fast it turns, from the angle it was last sent with (for while it is left out)
      let d = (a - (e.lastA === undefined ? a : e.lastA)) % TAU;
      if (d > Math.PI) d -= TAU;
      if (d < -Math.PI) d += TAU;
      e.spin = d / Math.max(1, updSeq - (e.lastSeq || updSeq - 1));
    }
    if (e) {
      e.px = e.rx; e.py = e.ry; e.pa = e.ra; e.ps = e.rs;
      // A long jump (through a wormhole) is a jump: drawn there at once, not slid across the map.
      if (Math.abs(x - e.px) > 700 || Math.abs(y - e.py) > 700) { e.px = x; e.py = y; }
      e.x = x; e.y = y; e.a = a;
      if (full) e.size = size;
      e.dying = 0;
    } else if (full) {
      e = { id, kind, x, y, a, size, px: x, py: y, pa: a, ps: size, rx: x, ry: y, ra: a, rs: size, born: now, dying: 0 };
      ents.set(id, e);
    }
    // (No `e` here means a short record for an object we do not have. The server never sends one;
    // if it ever did, the record is read past and the object appears with its next full record.)
    let flags = tag & 0x40 ? 4 : 0, sh = 0;
    if (kind === 0) {
      sh = u8() / 255;
      flags |= u8();
      const alpha = u8() / 255, nt = u8();
      if (e) {
        e.alpha = alpha;
        if (!e.tur || e.tur.length !== nt) e.tur = new Array(nt);
        for (let k = 0; k < nt; k++) e.tur[k] = (u8() / 256) * TAU;
      } else {
        o += nt;
      }
      if (full) {
        const def = u16(), level = u8(), len = u8();
        e.def = def;
        e.level = level;
        e.name = decoder.decode(new Uint8Array(buf, o, len));
        o += len;
      }
      if (tag & 0x20) { const score = u32(); if (e) e.score = score; }
    }
    // Status effects (bit 0 Poison, 1 Burn, 2 Frost, 3 Shock, 4 Acid, 5 Leech; bits 6-7 Poison's stacks
    // less one; with Leech, the tank holding the tether). Sent when they change; a full record without them means none.
    if (tag & 0x10) {
      const st = u8(), tether = st & 32 ? uvar() : 0;
      if (e) { e.st = st; e.tether = tether; }
    } else if (full && e) {
      e.st = 0; e.tether = 0;
    }
    if (!e) continue;
    e.t0 = now;
    if (full) { e.shape = shape; e.color = color; }
    e.flags = flags; e.hp = hp; e.sh = sh; e.seq = updSeq;
    e.quiet = (tag & 8) !== 0;  // a polygon that sits still: it may be left out of the next few snapshots
    e.lastA = a; e.lastSeq = updSeq;
  }
  // The quiet polygons that are gone (protocol 12): forget them now.
  const gone = new Set();
  for (let k = uvar(), gid = 0; k > 0; k--) { gid += uvar(); gone.add(gid); }
  const hidden = document.hidden;
  for (const e of ents.values()) {
    if (e.seq === updSeq) continue;
    if (e.quiet && !e.dying && !gone.has(e.id)) {  // left out of this one: it stays where it was, still turning
      e.px = e.rx === undefined ? e.x : e.rx; e.py = e.ry === undefined ? e.y : e.ry; e.pa = e.ra === undefined ? e.a : e.ra; e.ps = e.size;
      e.a += e.spin || 0;
      e.t0 = now;
      continue;
    }
    if (hidden) ents.delete(e.id);
    else if (!e.dying) e.dying = now;
  }

  if (cam.snap) { cam.rx = cam.px = cx; cam.ry = cam.py = cy; cam.rfov = fov; cam.snap = false; }
  cam.px = cam.rx; cam.py = cam.ry;
  if (Math.abs(cx - cam.px) > 700 || Math.abs(cy - cam.py) > 700) { cam.px = cx; cam.py = cy; }  // (the view jumps with it, and after a respawn)
  cam.x = cx; cam.y = cy; cam.fov = fov; cam.t0 = now;
  if (lastUpd) updGap += (Math.min(100, Math.max(10, now - lastUpd)) - updGap) * 0.1;
  lastUpd = now;

  if (alive && !me.alive) {  // (re)spawned
    updGap = 34;  // on the menu updates come three times less often: do not carry that pace into play
    state = 'play';
    $('menu').hidden = true;
    $('death').hidden = true;
    setStatus('');  // whatever the start screen last said ("You were away...") is over now
  }
  me.alive = alive;
}

// The server drops a connection that says nothing for 45 seconds. Browsers slow the timers of a hidden tab
// down to one a minute, but not what arrives: so each snapshot asks for this too, not only the timer (game.js).
let aliveSent = -Infinity;
function keepAlive() {
  if (!isOpen() || performance.now() - aliveSent < 9000) return;
  aliveSent = performance.now();
  ws.send(new Uint8Array([4]));
}
