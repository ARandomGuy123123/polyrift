// Input: keyboard, mouse and touch handlers, key bindings and the Controls panel, the start
// screen (mode buttons, slots, developer code), the death screen and the chat box.
'use strict';

const MODE_INFO = {
  ffa: 'Every tank for itself on an open map.',
  maze: 'Free-for-all inside a random maze. Walls stop bullets.',
  '2tdm': 'Blue against Green. Your base burns intruders.',
  '4tdm': 'Four teams, one base in each corner.',
  dom: 'Two teams fight over four dominators. Hold all four to win the game.',
  rush: 'Everyone on one team. Defend the sanctuaries through 20 waves of bosses. They arrive in the corners: the shaded ground there is under their guns.',
  mazedom: 'Domination inside a maze: two teams, four dominators, walls everywhere.',
  endless: 'Boss Rush without a last wave. The bosses grow stronger every 20 waves: how far can you get?',
  mother: 'Two teams, one Mothership each. Protect yours (F beside it lets one player drive it) and destroy theirs.',
  siege: 'Blue attacks, Green defends a walled route. Break through the gates in order, then take the Citadel, before the clock runs out. ' +
    'Every gate taken adds time. At zero the game goes on for as long as Blue keeps hitting the objective.',
  ctf: 'Two teams. Take the enemy flag and carry it to your own stand. First to 3 captures wins.',
  tag: 'Four teams. A tank that is destroyed joins the team that destroyed it. Tag everyone to win.',
  br: 'No respawns. The safe circle keeps shrinking. The last tank alive wins.',
  koth: 'Two teams. Hold the hill in the middle alone to score. First to 150 points wins.',
  sandbox: 'Free levels, any class (T), and a panel to spawn shapes and bosses. Nothing is at stake.',
  assault: 'D-Day: Blue comes from the top, Green holds a fortress in the bottom half. Take every dominator to open the door to the sanctuary, then destroy it. Green wins when its ten-minute clock runs out; the clock stops while Blue holds half the dominators.',
  // (portal versions whose rules the four parts change)
  portalkoth: 'Two teams. Hold the hill alone to score; it moves to another part of the map every 45 seconds. First to 150 points wins.',
  portalassault: 'Blue comes from the top, Green holds a fortress in each of the two bottom parts. Take a fortress\'s dominators to open the door to its sanctuary: both sanctuaries have to be destroyed. Green wins when its ten-minute clock runs out; the clock stops while Blue holds half the dominators.',
};
// A version's description: its rules, then what the maze and the wormholes add.
function modeInfo(m) {
  const base = m.base || m.mode;
  let text = (m.portal && MODE_INFO['portal' + base]) || (m.maze && MODE_INFO['maze' + (base === 'ffa' ? '' : base)]) || MODE_INFO[base] || MODE_INFO[m.mode] || '';
  if (m.maze && !MODE_INFO['maze' + (base === 'ffa' ? '' : base)]) text += ' In a maze: walls stop tanks and bullets.';
  if (m.portal) text += ' The map is four parts with walls between them: the only way across is a wormhole, and they open and close at random places.';
  return text;
}

// ------------------------------------------------------------------ key bindings
// Every action key can be changed on the start screen ("Controls"); the choice is kept in the browser.
// The dominator key is F: it shares that key with "Sandbox: spawn shape", which never clashes, because the
// Sandbox has no dominators and no Mothership. (It used to be H, which is also "upgrade 4": with four or
// more upgrade boxes showing, a player who pressed H to take a seat picked a class instead.)
const DEFAULT_BINDS = {
  autofire: 'KeyE', autospin: 'KeyC', override: 'KeyR', levelup: 'KeyN', tree: 'KeyT', dominator: 'KeyF',
  reverseTank: 'KeyV', reverseMouse: 'KeyB', selfDestruct: 'KeyO', maxStat: 'KeyM', latency: 'KeyL', killBar: 'KeyP',
  screenshot: 'KeyQ', record: 'KeyZ', chatToggle: 'KeyX', sandShape: 'KeyF', sandBoss: 'KeyG', up1: 'KeyY', up2: 'KeyU', up3: 'KeyI', up4: 'KeyH', up5: 'KeyJ', up6: 'KeyK',
};
const BIND_NAMES = {
  autofire: 'Autofire', autospin: 'Autospin', override: 'Override', levelup: 'Level up (hold)', tree: 'Class tree (hold)',
  dominator: 'Dominator / Mothership', reverseTank: 'Reverse tank', reverseMouse: 'Reverse mouse', selfDestruct: 'Self-destruct (hold, at spawn)',
  maxStat: 'Max a stat (hold + number)', latency: 'Show latency', killBar: 'Kill bar', screenshot: 'Screenshot', record: 'Record video', chatToggle: 'Chat on / off',
  sandShape: 'Sandbox: spawn shape', sandBoss: 'Sandbox: spawn boss',
  up1: 'Upgrade 1', up2: 'Upgrade 2', up3: 'Upgrade 3', up4: 'Upgrade 4', up5: 'Upgrade 5', up6: 'Upgrade 6',
};
const UP_ACTIONS = ['up1', 'up2', 'up3', 'up4', 'up5', 'up6'];
const binds = Object.assign({}, DEFAULT_BINDS);
try {
  const saved = JSON.parse(localStorage.getItem('polyrift-keys') || '{}');
  for (const k in DEFAULT_BINDS) if (typeof saved[k] === 'string') binds[k] = saved[k];
  if (saved.dominator === 'KeyH' && saved.up4 === 'KeyH') binds.dominator = DEFAULT_BINDS.dominator;  // keys saved while H was the default for both
  killBar = localStorage.getItem('polyrift-killbar') !== '0';
  chatOn = localStorage.getItem('polyrift-chat') !== '0';
} catch (e) { /* storage unavailable or damaged: defaults */ }
const held = action => !!keys[binds[action]];
const KEY_LABELS = { ShiftLeft: 'L Shift', ShiftRight: 'R Shift', ControlLeft: 'L Ctrl', ControlRight: 'R Ctrl', AltLeft: 'L Alt',
  AltRight: 'R Alt', Backquote: '`', Minus: '-', Equal: '=', BracketLeft: '[', BracketRight: ']', Semicolon: ';', Quote: "'",
  Comma: ',', Period: '.', Slash: '/', Backslash: '\\' };
function keyLabel(code) {
  if (!code) return '—';
  return KEY_LABELS[code] || code.replace(/^Key/, '').replace(/^Digit/, '').replace(/^Numpad/, 'Num ').replace(/^Arrow/, '');
}

// How to open the class picker (a developer's, or the Sandbox's): the key it is on now, or the touch button.
function pickerHint(start = false) {
  const how = touch.used ? 'tap More, then Classes' : `press ${keyLabel(binds.tree)}`;
  return start ? how[0].toUpperCase() + how.slice(1) : how;
}

function setDevStatus(text, cls) {
  $('devStatus').textContent = text;
  $('devStatus').className = cls;
}

// ------------------------------------------------------------------ menu + input
function setStatus(t) { $('status').textContent = t; }
function showMenu() {
  state = 'menu';
  closeChat();
  $('menu').hidden = false;
  $('death').hidden = true;
}
// Chat: Enter opens a one-line box, Enter again sends it, Esc (or a click on the game) closes it.
function openChat() {
  if (chatOpen || state !== 'play' || !me.alive) return;
  if (!world || !world.chat) { pushMessage('Chat is turned off on this server'); return; }
  if (!chatOn) { pushMessage(`Chat is hidden: press ${keyLabel(binds.chatToggle)} to show it`); return; }
  chatOpen = true;
  chatTeam = chatTeam && !!world.teams;
  setChatChannel();
  for (const k in keys) keys[k] = false;  // the tank stops while you type
  mouse.down = mouse.alt = false;
  touch.move = touch.aim = null;
  $('chatInput').maxLength = world.chatMax || 80;
  $('chatInput').value = '';
  $('chatBox').classList.toggle('top', touch.used);  // clear of a phone's on-screen keyboard
  $('chatBox').hidden = false;
  $('chatInput').focus();
}
function closeChat() {
  if (!chatOpen) return;
  chatOpen = false;
  $('chatBox').hidden = true;
  $('chatInput').blur();
}
// Team chat: Tab in the chat box switches between everyone and the team (team modes only), and a
// line that starts with /t goes to the team whichever is chosen. A line starting with $ is a command.
function setChatChannel() {
  $('chatInput').placeholder = chatTeam ? 'To your team: Enter sends, Tab for everyone, Esc cancels'
    : world && world.teams ? 'Say something: Enter sends, Tab for your team only, Esc cancels' : 'Say something: Enter sends, Esc cancels';
  $('chatBox').classList.toggle('team', chatTeam);
}
$('chatBox').addEventListener('submit', ev => {
  ev.preventDefault();
  let text = $('chatInput').value.trim(), team = chatTeam;
  if (/^\/t\s/i.test(text)) { team = true; text = text.slice(3).trim(); }
  if (text[0] === '$') team = false;  // (commands go the usual way)
  if (text && isOpen() && me.alive) {
    const bytes = new TextEncoder().encode(text.slice(0, world.chatMax || 80));
    const pkt = new Uint8Array(bytes.length + 1);
    pkt[0] = team ? 12 : 9;
    pkt.set(bytes, 1);
    ws.send(pkt);
  }
  closeChat();
});
$('chatInput').addEventListener('keydown', ev => {
  ev.stopPropagation();  // letters typed here are not game keys
  if (ev.isComposing) return;  // (Tab and Escape choose or drop what an input method is still putting together)
  if (ev.key === 'Escape') { ev.preventDefault(); closeChat(); }
  if (ev.key === 'Tab') {
    ev.preventDefault();
    if (world && world.teams) { chatTeam = !chatTeam; setChatChannel(); }
  }
});
$('chatInput').addEventListener('keyup', ev => ev.stopPropagation());
$('chatInput').addEventListener('blur', () => closeChat());

function play() {
  me.name = $('name').value.trim().slice(0, 18) || 'Unnamed';
  try { localStorage.setItem('polyrift-name', $('name').value); } catch (e) { /* storage unavailable */ }
  $('name').blur();
  $('code').blur();
  if (!ws) connect(mode);  // (closed for good, after a kick or a refusal: nothing else would open it again)
  if (!me.alive) sendSpawn();
  if (!isOpen()) setStatus('Connecting…');
}

try { $('name').value = localStorage.getItem('polyrift-name') || ''; } catch (e) { /* storage unavailable */ }
$('play').addEventListener('click', play);
$('unlock').addEventListener('click', () => {
  if (!$('code').value) setDevStatus('Type the code first.', 'bad');
  else if (!isOpen()) setDevStatus('Still connecting. Try again in a moment.', 'bad');
  else {
    devAsked = false;  // a click on Unlock always asks; Play only sends a code that was not sent yet
    if (sendDevCode()) setDevStatus('Checking…', '');
  }
});
$('code').addEventListener('input', () => { devAsked = false; if (!isDev) setDevStatus('', ''); });  // (a developer may type a staff token too)
$('respawn').addEventListener('click', play);
$('toMenu').addEventListener('click', () => { showMenu(); connect(mode); });
// The mode buttons are the server's slots. Each slot shows the mode it is playing right now;
// a slot can switch to another mode when its game ends.
$('modes').addEventListener('click', ev => {
  const b = ev.target.closest('button');
  if (!b) return;
  for (const o of document.querySelectorAll('#modes button')) o.classList.toggle('on', o === b);
  $('modeInfo').textContent = '';
  $('inviteLink').hidden = true;  // (it showed the slot this was before)
  $('invite').textContent = 'Copy invite link';
  connect(b.dataset.mode);
});
// The slots are a list that scrolls (as in arras): one row per slot, with the mode it plays now
// and how many are playing there.
function slotRow(id) {
  const b = document.createElement('button');
  b.type = 'button';
  b.dataset.mode = id;
  for (const cls of ['sn', 'st', 'sp']) {
    const sp = document.createElement('span');
    sp.className = cls;
    b.appendChild(sp);
  }
  b.firstChild.textContent = id;
  return b;
}
function renderSlots(arenas) {
  const ids = Object.keys(arenas).sort((a, b) => a - b);
  if (!ids.length) return;
  const box = $('modes');
  const have = [...box.querySelectorAll('button')].map(b => b.dataset.mode);
  if (have.join() !== ids.join() || !box.querySelector('.st')) {  // the server runs a different set of slots than the page shows
    box.textContent = '';
    for (const id of ids) box.appendChild(slotRow(id));
  }
  if (ws && state !== 'play' && !ids.includes(mode)) connect(ids[0]);  // a slot this server does not have (an old invite link, #99)
  for (const b of box.querySelectorAll('button')) {
    const a = arenas[b.dataset.mode];
    b.querySelector('.st').textContent = a.title;
    b.querySelector('.sp').textContent = a.players ? `${a.players} playing` : '';
    b.title = a.players ? `${a.title}: ${a.players} playing` : a.title;
    const on = b.dataset.mode === mode;
    if (on && !b.classList.contains('on')) b.scrollIntoView({ block: 'nearest' });  // (the slot this tab is in stays in view)
    b.classList.toggle('on', on);
  }
}
function refreshSlots() {
  const from = serverOrigin();
  fetch(from + '/status').then(r => r.json()).then(j => { if (from === serverOrigin()) renderSlots(j.arenas || {}); })  // (not if another server was picked meanwhile)
    .catch(() => { /* server busy or restarting */ });
}

// ------------------------------------------------------------------ the server picker
// public/servers.json lists the servers this page can play on: name, address (empty = this page's
// own server), region, location, and whether it is featured (listed first), hidden (only reachable
// with ?server=ID in the address) or private (it asks for its join token). Each server's /status
// gives the players there and, timed, the ping. With one server listed, the picker stays hidden.
let serverList = [];
const SERVER_KEY = 'polyrift-server';
function serverAddress(entry) {
  const url = String(entry.url || '').trim();
  if (!url) return { host: '', secure: location.protocol === 'https:' };
  const m = /^(https?):\/\/([^/]+)/i.exec(url);
  return m ? { host: m[2], secure: m[1].toLowerCase() === 'https' } : { host: url.replace(/\/.*$/, ''), secure: location.protocol === 'https:' };
}
function serverLabel(entry) {
  const where = [entry.region, entry.location].filter(Boolean).join(', ');
  const st = entry.status;
  return `${entry.featured ? '★ ' : ''}${entry.private ? '🔒 ' : ''}${entry.name || entry.id}${where ? ' · ' + where : ''}` +
    (st ? st.down ? ' · offline' : ` · ${st.players} playing · ${st.ping} ms` : '');
}
function renderServers() {
  const sel = $('serverPick'), wanted = new URLSearchParams(location.search).get('server');
  const shown = serverList.filter(e => !e.hidden || e.id === wanted || e.id === sel.value);
  $('serverBox').hidden = shown.length < 2;
  const current = sel.value;
  sel.textContent = '';
  for (const e of shown) {
    const o = document.createElement('option');
    o.value = e.id;
    o.textContent = serverLabel(e);
    sel.appendChild(o);
  }
  if (current) sel.value = current;
}
function pingServers() {
  for (const e of serverList) {
    const { host, secure } = serverAddress(e), t0 = performance.now();
    fetch((host ? `${secure ? 'https' : 'http'}://${host}` : '') + '/status', { cache: 'no-store' })
      .then(r => r.json())
      .then(j => { e.status = { players: j.players || 0, ping: Math.round(performance.now() - t0) }; if (j.private) e.private = true; renderServers(); })
      .catch(() => { e.status = { down: true }; renderServers(); });
  }
}
let currentServer = '';     // the id of the server picked in the list ('' = this page's own)
let joinAskAgain = false;   // its join token was refused: ask for it again at the next connection
function promptJoinToken(e) {
  const token = (window.prompt(`${e.name || e.id} is a private server. Its join token:`) || '').trim();
  try { sessionStorage.setItem('polyrift-join-' + e.id, token); } catch (err) { /* storage unavailable */ }
  return token;
}
// The picked server refused the connection and says it is private (net.js): the token kept for it is
// wrong. It is forgotten, and asked for at the next connection. False when there is nothing to ask
// for (the page's own server, unless it was picked in the list or its entry there says that it is private).
function forgetJoinToken() {
  const e = serverList.find(x => x.id === currentServer);
  if (!e) return false;
  e.private = true;
  try { sessionStorage.removeItem('polyrift-join-' + e.id); } catch (err) { /* storage unavailable */ }
  joinToken = '';
  joinAskAgain = true;
  return true;
}
function askJoinToken() {
  if (!joinAskAgain) return;
  joinAskAgain = false;
  const e = serverList.find(x => x.id === currentServer);
  if (e) joinToken = promptJoinToken(e);
}
function useServer(id, reconnect) {
  const e = serverList.find(x => x.id === id);
  if (!e) return;
  const { host, secure } = serverAddress(e);
  let token = '';
  joinAskAgain = false;
  if (e.private) {
    try { token = sessionStorage.getItem('polyrift-join-' + e.id) || ''; } catch (err) { /* storage unavailable */ }
    if (!token) token = promptJoinToken(e);
  }
  currentServer = e.id;
  serverHost = host;
  serverSecure = secure;
  joinToken = token;
  try { localStorage.setItem(SERVER_KEY, e.id); } catch (err) { /* storage unavailable */ }
  // Another server, another list of changes: the one shown is read again when the panel is opened.
  delete $('changesPanel').dataset.loaded;
  if (!$('changesPanel').hidden) { $('changesPanel').hidden = true; $('changesBtn').textContent = 'What\'s new'; }
  if (reconnect) {
    // A developer code or staff token belongs to the server it was typed for: never send it to the next one.
    $('code').value = '';
    devAsked = false;
    setDevStatus('', '');
    $('modes').textContent = '';  // another server, other slots
    connect('1');
    refreshSlots();
  }
}
function loadServers() {
  return fetch('servers.json', { cache: 'no-store' }).then(r => r.json()).then(list => {
    serverList = (Array.isArray(list) ? list : []).filter(e => e && typeof e === 'object').map((e, i) => Object.assign({}, e, { id: String(e.id || i + 1) }));  // (the picker's values are text: an id may be written as a number)
    serverList.sort((a, b) => (b.featured ? 1 : 0) - (a.featured ? 1 : 0));
    let pick = new URLSearchParams(location.search).get('server') || '';
    try { pick = pick || localStorage.getItem(SERVER_KEY) || ''; } catch (err) { /* storage unavailable */ }
    renderServers();
    const entry = serverList.find(x => x.id === pick && (!x.hidden || x.id === new URLSearchParams(location.search).get('server')));
    const own = serverList.find(x => !serverAddress(x).host);
    if (entry && serverAddress(entry).host) { $('serverPick').value = entry.id; useServer(entry.id, false); }
    else if (serverList.length) $('serverPick').value = (own || serverList[0]).id;
    // This page's own server is private (and says so in a list with a picker): it wants its join token too, from the first connection on.
    if (own && own.private && $('serverPick').value === own.id && !$('serverBox').hidden) useServer(own.id, false);
    pingServers();
    setInterval(() => { if (state !== 'play' && !$('serverBox').hidden) pingServers(); }, 15000);
  }).catch(() => { /* no list: this page's own server */ });
}
$('serverPick').addEventListener('change', () => useServer($('serverPick').value, true));

// ------------------------------------------------------------------ What's new
// The server's CHANGES.md: the title of each update and the parts it changed.
$('changesBtn').addEventListener('click', () => {
  const open = $('changesPanel').hidden;
  $('changesPanel').hidden = !open;
  $('changesBtn').textContent = open ? 'Hide what\'s new' : 'What\'s new';
  if (!open || $('changesPanel').dataset.loaded) return;
  $('changesPanel').textContent = 'Loading…';
  const from = serverOrigin();
  fetch(from + '/changes.md', { cache: 'no-store' }).then(r => (r.ok ? r.text() : Promise.reject(r.status))).then(md => {
    if (from !== serverOrigin()) return;  // (another server was picked while it loaded)
    const box = $('changesPanel');
    box.textContent = '';
    box.dataset.loaded = '1';
    let updates = 0, list = null;
    for (const line of md.split('\n')) {
      const h1 = /^# (.+)/.exec(line), h2 = /^## (.+)/.exec(line);
      const clean = t => t.replace(/[`*_]/g, '').trim();
      if (h1) {
        if (++updates > 8) break;
        const h = document.createElement('div');
        h.className = 'chHead';
        h.textContent = clean(h1[1]);
        list = document.createElement('ul');
        box.append(h, list);
      } else if (h2 && list) {
        const li = document.createElement('li');
        li.textContent = clean(h2[1]);
        list.appendChild(li);
      }
    }
    if (!updates) box.textContent = 'No changes are listed on this server.';
  }).catch(() => { if (from === serverOrigin()) $('changesPanel').textContent = 'This server has no list of changes.'; });
});

// ------------------------------------------------------------------ switches: a key on a keyboard, a button on a touch screen (hud.js, touchRow)
function toggleAutofire() { autofire = !autofire; pushMessage(`Autofire ${autofire ? 'on' : 'off'}`); }
function toggleAutospin() {
  autospin = !autospin;
  spinAngle = touch.used ? touch.angle : Math.atan2(mouse.y - ch / 2, mouse.x - cw / 2);  // (it starts from where the tank aims)
  pushMessage(`Autospin ${autospin ? 'on' : 'off'}`);
}
function toggleOverride() {
  override = !override;
  pushMessage(override ? 'Override on: turrets and drones wait for your command' : 'Override off: turrets and drones act on their own');
}
function toggleReverseTank() { reverseTank = !reverseTank; pushMessage(`Reverse tank ${reverseTank ? 'on: your tank faces away from the cursor' : 'off'}`); }
// The dominator key: take or leave a dominator or the Mothership (only where there is one).
function seatKey() {
  if (isOpen() && me.alive && world && ((world.doms && world.doms.length) || board.ms)) ws.send(new Uint8Array([6]));
}
// Touch self-destruct: the first tap asks, a second within three seconds does it. (The key is held instead.)
function tapDestruct() {
  if (destructTap && performance.now() - destructTap < 3000) {
    destructTap = 0;
    if (isOpen()) ws.send(new Uint8Array([7]));
  } else {
    destructTap = performance.now();
    pushMessage('Tap again to self-destruct and spawn somewhere else');
  }
}
// Full screen. Phones that cannot do it for a page (Safari on the iPhone) never show the button.
// Browsers only allow it from a tap that has ended, so touchRow marks the button to act on touchend.
const fsDoc = document, fsEl = document.documentElement;
function fullscreenOk() {
  return !!(fsDoc.fullscreenEnabled || fsDoc.webkitFullscreenEnabled) && !!(fsEl.requestFullscreen || fsEl.webkitRequestFullscreen);
}
function fullscreenOn() { return !!(fsDoc.fullscreenElement || fsDoc.webkitFullscreenElement); }
function toggleFullscreen() {
  try {
    const p = fullscreenOn() ? (fsDoc.exitFullscreen || fsDoc.webkitExitFullscreen).call(fsDoc)
      : (fsEl.requestFullscreen || fsEl.webkitRequestFullscreen).call(fsEl);
    if (p && p.catch) p.catch(() => pushMessage('The browser did not allow full screen'));
  } catch (e) { pushMessage('The browser did not allow full screen'); }
}

// ------------------------------------------------------------------ invite link and the developer box
// The link is this page's address and the slot's number (#3). Copying needs a secure page (HTTPS, or
// localhost); elsewhere the link is shown, selected, to copy by hand. A slot can change mode when its
// game ends, so the link brings a friend to the same slot, whatever it is playing by then.
function inviteLink() {  // (on another server from the list: the link names it, ?server=ID)
  const base = location.href.split('#')[0].split('?')[0], picked = serverHost && $('serverPick').value;
  return base + (picked ? '?server=' + encodeURIComponent(picked) : '') + '#' + mode;
}
function showInvite(text) {
  const box = $('inviteLink');
  box.value = inviteLink();
  box.hidden = false;
  box.focus();
  box.select();
  $('invite').textContent = text;
}
$('invite').addEventListener('click', () => {
  if (window.isSecureContext && navigator.clipboard && navigator.clipboard.writeText) {
    navigator.clipboard.writeText(inviteLink()).then(() => {
      $('inviteLink').hidden = true;
      $('invite').textContent = 'Link copied: send it to a friend';
      setTimeout(() => { $('invite').textContent = 'Copy invite link'; }, 2500);
    }, () => showInvite('Copy this link to invite a friend'));
  } else {
    showInvite('Copy this link (copying by itself needs HTTPS)');
  }
});
$('ownerLink').addEventListener('click', () => {
  const open = $('devbox').hidden;
  $('devbox').hidden = !open;
  $('ownerLink').setAttribute('aria-expanded', String(open));
  if (open) $('code').focus();
});

// ------------------------------------------------------------------ extra controls
function maxStat(i) {  // hold the max-stat key and press a stat's number: every point that fits goes into it
  const d = defs[me.def] || {}, cap = d.cap || 9, mask = d.sm === undefined ? 1023 : d.sm;
  if (!((mask >> i) & 1)) return;
  for (let n = Math.min(me.pts, cap - me.skills[i]); n > 0; n--) ws.send(new Uint8Array([2, i]));
}
function saveBlob(blob, name) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = name;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 5000);
}
const stamp = () => new Date().toISOString().slice(0, 19).replace(/[:T]/g, '-');
function screenshot() {
  canvas.toBlob(b => { if (b) saveBlob(b, `polyrift-${stamp()}.png`); });
  pushMessage('Screenshot saved');
}
function toggleRecord() {
  if (recorder) { recorder.stop(); return; }
  if (!canvas.captureStream || !window.MediaRecorder) { pushMessage('This browser cannot record video'); return; }
  const chunks = [];
  let rec;
  try { rec = new MediaRecorder(canvas.captureStream(30)); } catch (e) { pushMessage('This browser cannot record video'); return; }
  rec.ondataavailable = ev => { if (ev.data.size) chunks.push(ev.data); };
  rec.onstop = () => {
    saveBlob(new Blob(chunks, { type: rec.mimeType || 'video/webm' }), `polyrift-${stamp()}.webm`);
    recorder = null;
    pushMessage('Recording saved');
  };
  rec.start();
  recorder = rec;
  pushMessage(`Recording… press ${keyLabel(binds.record)} again to stop`);
}

// ------------------------------------------------------------------ the Controls panel (key bindings)
let rebinding = null;  // the action waiting for its new key
const FIXED_KEYS = /^(Key[WASD]|Arrow.*|Space|Enter|Escape|Shift.*|Digit\d|Numpad\d|Meta.*|Tab)$/;
const esc = t => String(t).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
function renderKeys() {
  const grid = $('keysGrid');
  grid.textContent = '';
  // Two actions on one key are flagged, except the dominator key and the Sandbox keys: they are never live in the same arena.
  const apart = (a, b) => (a === 'dominator' && b.startsWith('sand')) || (b === 'dominator' && a.startsWith('sand'));
  const shared = a => Object.keys(binds).some(b => b !== a && binds[b] === binds[a] && !apart(a, b));
  for (const a in DEFAULT_BINDS) {
    const name = document.createElement('span');
    name.textContent = BIND_NAMES[a];
    const b = document.createElement('button');
    b.type = 'button';
    b.dataset.action = a;
    b.textContent = rebinding === a ? 'press a key' : keyLabel(binds[a]);
    if (rebinding === a) b.className = 'wait';
    else if (shared(a)) { b.className = 'dup'; b.title = 'Shared with another action'; }
    grid.append(name, b);
  }
  const k = a => `<b>${esc(keyLabel(binds[a]))}</b>`;
  $('help').innerHTML =
    `<b>WASD</b> move · <b>Mouse</b> aim · <b>Click / Space</b> shoot · <b>Right-click / Shift</b> second weapon, repel drones, zoom, mirror the wave<br>` +
    `${k('autofire')} autofire · ${k('autospin')} autospin · ${k('override')} override · ${k('reverseTank')} reverse tank · ${k('reverseMouse')} reverse mouse<br>` +
    `<b>1–0</b> spend skill points · hold ${k('maxStat')} + number to max a stat · ${UP_ACTIONS.map(k).join(' ')} pick an upgrade<br>` +
    `Hold ${k('levelup')} level up · hold ${k('tree')} class tree · ${k('dominator')} control a dominator or your Mothership · hold ${k('selfDestruct')} self-destruct (only while spawn-protected)<br>` +
    `<b>Sandbox:</b> ${k('tree')} any class · ${k('sandShape')} spawn the chosen shape · ${k('sandBoss')} spawn the chosen boss<br>` +
    `<b>Enter</b> chat · ${k('chatToggle')} hide or show chat · ${k('killBar')} kill bar · ${k('latency')} latency · ${k('screenshot')} screenshot · ${k('record')} record video<br>` +
    `<b>Touch:</b> left thumb moves, right thumb aims and shoots; buttons beside the map for the second weapon and chat, and <b>More</b> for autofire, autospin, override, reverse, the dominator, self-destruct and full screen`;
}
function saveKeys() {
  try { localStorage.setItem('polyrift-keys', JSON.stringify(binds)); } catch (e) { /* storage unavailable */ }
}
$('keysBtn').addEventListener('click', () => {
  const open = $('keysPanel').hidden;
  $('keysPanel').hidden = !open;
  $('help').hidden = open;  // the panel lists the same keys, so the summary above it makes way
  $('keysBtn').textContent = open ? 'Hide controls' : 'Controls';
  rebinding = null;
  renderKeys();
  // The menu is taller than most screens once the panel is open: bring the panel into view
  // instead of leaving its lower rows below the edge of the screen.
  if (open) $('keysBtn').scrollIntoView({ block: 'start', behavior: 'smooth' });
});
$('keysGrid').addEventListener('click', ev => {
  const b = ev.target.closest('button');
  if (!b) return;
  rebinding = rebinding === b.dataset.action ? null : b.dataset.action;
  renderKeys();
});
$('keysReset').addEventListener('click', () => { Object.assign(binds, DEFAULT_BINDS); rebinding = null; saveKeys(); renderKeys(); });

let tabbed = false;  // the keyboard moved the focus last, not the mouse
window.addEventListener('mousedown', () => { tabbed = false; }, true);
window.addEventListener('keydown', ev => {
  if (ev.isComposing) return;  // a key for an input method (Chinese, Japanese, Korean): the Enter that confirms a name is not Play
  if (rebinding && state === 'play') { rebinding = null; renderKeys(); }  // (Play was pressed instead of a key: keys are for the game now)
  if (rebinding) {  // the Controls panel is waiting for a key
    ev.preventDefault();
    if (ev.code !== 'Escape' && !FIXED_KEYS.test(ev.code)) { binds[rebinding] = ev.code; saveKeys(); }
    rebinding = null;
    renderKeys();
    return;
  }
  if (ev.code === 'Escape' && sand.list) { sand.list = false; return; }  // (the list of every boss)
  if (ev.code === 'Escape' && sand.tool) { sand.tool = ''; return; }  // (a tool waiting for a click on the map)
  const enter = ev.code === 'Enter' || ev.code === 'NumpadEnter';
  // (A button of the start or death screen that was reached with Tab does what it says; after a click on one, Enter plays.)
  if (ev.code === 'Tab') tabbed = true;
  if (enter && state !== 'play' && !(tabbed && document.activeElement && document.activeElement.tagName === 'BUTTON')) { if (!ev.repeat) play(); ev.preventDefault(); return; }  // (not an Enter held down since before the tank was destroyed)
  const typing = document.activeElement && /^(INPUT|SELECT)$/.test(document.activeElement.tagName);
  if (!enter && !chatOpen && !typing) keys[ev.code] = true;  // (on the start and death screens too, and when it repeats: a key that is held as the tank appears moves it)
  if (state !== 'play' || chatOpen || document.activeElement === $('name')) return;
  if (enter) { if (!ev.repeat) openChat(); ev.preventDefault(); return; }
  if (ev.repeat) { if (ev.code === 'Space' || ev.code.startsWith('Arrow')) ev.preventDefault(); return; }
  const is = action => ev.code === binds[action];
  // Upgrade hotkeys come first: while that many choices are on screen, the key picks one. (The dominator
  // key has a key of its own by default, so the two only meet if a player binds them to the same key.)
  const up = UP_ACTIONS.findIndex(is);
  if (up >= 0 && up < me.ups.length && me.alive && !(freePick() && devTree)) { sendUpgrade(me.ups[up]); return; }
  if (is('tree') && freePick()) devTree = !devTree;
  if (world && world.mode === 'sandbox' && me.alive && !devTree) {  // Sandbox: spawn what the panel is set to, under the cursor
    if (is('sandShape')) sandShape(true);
    if (is('sandBoss')) sandBoss(true);
  }
  // control / leave a dominator or the Mothership (only where there is one: in the Sandbox the same key spawns a shape)
  if (is('dominator')) seatKey();
  if (is('override')) toggleOverride();
  if (is('autofire')) toggleAutofire();
  else if (is('autospin')) toggleAutospin();
  else if (/^(Digit|Numpad)\d$/.test(ev.code)) {
    const i = (Number(ev.code.slice(-1)) + 9) % 10;
    if (held('maxStat') && isOpen() && me.alive) maxStat(i);
    else sendSkill(i);
  }
  if (is('reverseTank')) toggleReverseTank();
  if (is('reverseMouse')) {
    reverseMouse = !reverseMouse;
    mouse.down = mouse.alt = false;
    pushMessage(`Reverse mouse ${reverseMouse ? 'on: right button shoots, left button is the second action' : 'off'}`);
  }
  if (is('selfDestruct') && me.alive && !destructAt) {  // only while spawn-protected (the server checks too)
    const mine = ents.get(me.id);
    if (mine && (mine.flags & 1)) destructAt = performance.now();
    else pushMessage('Self-destruct only works while spawn-protected: right after spawning, before you fire');
  }
  if (is('latency')) { showLatency = !showLatency; ping = -1; }
  if (is('killBar')) {
    killBar = !killBar;
    try { localStorage.setItem('polyrift-killbar', killBar ? '1' : '0'); } catch (e) { /* storage unavailable */ }
  }
  if (is('chatToggle')) {
    chatOn = !chatOn;
    if (!chatOn) { chatLog.length = 0; bubbles.clear(); }
    try { localStorage.setItem('polyrift-chat', chatOn ? '1' : '0'); } catch (e) { /* storage unavailable */ }
    pushMessage(chatOn ? 'Chat shown: press Enter to say something' : 'Chat hidden: you no longer see what other players say');
  }
  if (is('screenshot')) screenshot();
  if (is('record')) toggleRecord();
  if (ev.code === 'Space' || ev.code.startsWith('Arrow')) ev.preventDefault();
});
window.addEventListener('keyup', ev => {
  keys[ev.code] = false;
  if (ev.key === 'Meta') for (const k in keys) keys[k] = false;  // (on a Mac no key that is let go while Cmd is down says so: the tank would drive on by itself)
});
window.addEventListener('blur', () => {
  for (const k in keys) keys[k] = false;
  mouse.down = mouse.alt = false;
});
canvas.addEventListener('mousemove', ev => { mouse.x = ev.clientX; mouse.y = ev.clientY; touch.used = false; });
// "Reverse mouse" swaps the jobs of the left and right buttons (the HUD is always clicked with the left one).
const mouseJob = button => (reverseMouse ? (button === 0 ? 2 : button === 2 ? 0 : button) : button);
canvas.addEventListener('mousedown', ev => {
  mouse.x = ev.clientX; mouse.y = ev.clientY;
  if (state !== 'play') return;
  if (ev.button === 0)
    for (const h of uiHits)
      if (mouse.x >= h.x && mouse.x <= h.x + h.w && mouse.y >= h.y && mouse.y <= h.y + h.h) { h.fn(); return; }
  if (ev.button === 0 && sand.tool) { useTool(true); return; }  // an operator tool waiting for its point: this click is it
  const job = mouseJob(ev.button);
  if (job === 0) mouse.down = true;
  else if (job === 2) mouse.alt = true;
});
window.addEventListener('mouseup', ev => {
  const job = mouseJob(ev.button);
  if (job === 0) mouse.down = false;
  else if (job === 2) mouse.alt = false;
});
canvas.addEventListener('contextmenu', ev => ev.preventDefault());

// A touch anywhere (the Play button included) means a touch screen: its buttons are drawn from the
// first frame of play, not only after the first touch on the arena.
window.addEventListener('touchstart', () => { touch.used = true; }, { passive: true, capture: true });
// Touch: the left half of the screen is a movement stick, the right half an aim-and-fire stick.
canvas.addEventListener('touchstart', ev => {
  ev.preventDefault();
  touch.used = true;
  if (state !== 'play') return;
  for (const t of ev.changedTouches) {
    const x = t.clientX, y = t.clientY;
    const hit = uiHits.find(h => x >= h.x && x <= h.x + h.w && y >= h.y && y <= h.y + h.h);
    if (hit && hit.onEnd) { touch.press = { id: t.identifier, fn: hit.fn }; continue; }  // (full screen: only allowed once the tap ends)
    if (hit) { hit.fn(); continue; }
    if (sand.tool && me.alive) { useTool({ x, y }); continue; }  // an operator tool waiting for its point: this tap is it
    const stick = { id: t.identifier, sx: x, sy: y, x, y };
    if (x < cw / 2 && !touch.move) touch.move = stick;
    else if (x >= cw / 2 && !touch.aim) touch.aim = stick;
  }
}, { passive: false });
canvas.addEventListener('touchmove', ev => {
  ev.preventDefault();
  for (const t of ev.changedTouches)
    for (const st of [touch.move, touch.aim])
      if (st && st.id === t.identifier) { st.x = t.clientX; st.y = t.clientY; }
}, { passive: false });
const touchEnd = ev => {
  for (const t of ev.changedTouches) {
    if (touch.press && touch.press.id === t.identifier) {
      const fn = touch.press.fn;
      touch.press = null;
      if (ev.type === 'touchend') fn();
    }
    if (touch.move && touch.move.id === t.identifier) touch.move = null;
    if (touch.aim && touch.aim.id === t.identifier) touch.aim = null;
  }
};
canvas.addEventListener('touchend', touchEnd);
canvas.addEventListener('touchcancel', touchEnd);
