// The HUD drawn over the arena: minimap, leaderboard, score and upgrade bars, the class picker,
// the skill panel, messages, chat, banners and the Sandbox panel.
'use strict';

const freePick = () => isDev || (world && world.mode === 'sandbox');  // may click any class in the tree

// Split text into lines no wider than maxW, in the current ctx.font (a word longer than that is cut).
function wrapLines(text, maxW) {
  const lines = [];
  let line = '';
  for (let word of String(text).split(' ')) {
    while (word.length > 1 && ctx.measureText(word).width > maxW) {  // (a long name on a phone)
      if (line) { lines.push(line); line = ''; }
      let n = word.length - 1;
      while (n > 1 && ctx.measureText(word.slice(0, n)).width > maxW) n--;
      if (n > 1 && /[\uD800-\uDBFF]/.test(word[n - 1])) n--;  // (not through the middle of an emoji)
      lines.push(word.slice(0, n));
      word = word.slice(n);
    }
    const next = line ? `${line} ${word}` : word;
    if (line && ctx.measureText(next).width > maxW) { lines.push(line); line = word; } else line = next;
  }
  if (line || !lines.length) lines.push(line);
  return lines;
}

function pushMessage(text) {
  messages.push({ text, t: performance.now() });
  if (messages.length > 5) messages.shift();
}

function buildMinimap() {
  const S = 150;
  miniCanvas = document.createElement('canvas');
  miniCanvas.width = miniCanvas.height = S * 2;
  const m = miniCanvas.getContext('2d');
  m.scale(2, 2);
  m.fillStyle = FLOOR;
  m.fillRect(0, 0, S, S);
  const k = S / world.w;
  m.globalAlpha = 0.45;
  for (const b of world.bases) {
    m.fillStyle = COLORS[b[4]];
    m.fillRect(b[0] * k, b[1] * k, b[2] * k, b[3] * k);
  }
  m.globalAlpha = 1;
  if (world.ground) {  // Assault: the fortress, a little green
    const c = world.cell * k;
    for (let y = 0; y < world.rows; y++)
      for (let x = 0; x < world.cols; x++) {
        const v = world.ground[y * world.cols + x];
        if (v === '1' || v === '3' || v === '2') { m.fillStyle = v === '1' ? 'rgba(95, 198, 106, 0.18)' : 'rgba(95, 198, 106, 0.45)'; m.fillRect(x * c, y * c, c + 0.3, c + 0.3); }
      }
  }
  if (world.cols) {
    m.fillStyle = COLORS[7];
    const c = world.cell * k;
    for (let y = 0; y < world.rows; y++)
      for (let x = 0; x < world.cols; x++)
        if (world.walls[y * world.cols + x] === '1') m.fillRect(x * c, y * c, c + 0.3, c + 0.3);
  }
}

// Sandbox: every boss at once, opened by a click on the boss's name in the panel. A click chooses one for the
// panel (and closes this); a click beside them, or Esc, closes it.
function drawBossList(now) {
  const list = world.sandbox.bosses, top = 34;
  uiHits = [];
  ctx.fillStyle = 'rgba(47,52,59,0.94)';
  ctx.fillRect(0, 0, cw, ch);
  let cell = 96, cols = 1;
  for (; cell > 24; cell -= 2) {
    cols = Math.max(1, Math.floor((cw - 40) / cell));
    if (Math.ceil(list.length / cols) * cell + top + 6 <= ch) break;
  }
  heading(touch.used ? 'Tap a boss to choose it, or beside them to close this' : 'Click a boss to choose it (Esc closes this)', cw - 8);
  const left = (cw - Math.min(cols, list.length) * cell) / 2;
  list.forEach((di, k) => {
    const d = defs[di], x = left + (k % cols + 0.5) * cell, y = top + Math.floor(k / cols) * cell + cell * 0.42;
    const over = Math.abs(mouse.x - x) < cell / 2 && Math.abs(mouse.y - y - cell * 0.08) < cell / 2;
    uiHits.push({ x: x - cell / 2, y: y - cell * 0.42, w: cell, h: cell, fn: () => { sand.boss = k; sand.list = false; } });
    if (k === sand.boss || over) {
      ctx.fillStyle = k === sand.boss ? '#f2c94c' : '#6b737d';
      rrect(x - cell / 2 + 2, y - cell * 0.42 + 2, cell - 4, cell - 4, 8);
      ctx.fill();
    }
    ctx.save();
    ctx.translate(x, y);
    drawTank(d, cell * 0.19, -Math.PI / 4, COLORS[10], now, cell * 0.02);
    ctx.restore();
    label(d.n, x, y + cell * 0.45, Math.max(5.5, Math.min(cell * 0.125, (cell * 1.7) / d.n.length)));
  });
  uiHits.push({ x: 0, y: 0, w: cw, h: ch, fn: () => { sand.list = false; } });
}

// Hold T while playing: every class by level, with the ones you can still reach lit up.
function drawTree(now) {
  const tiers = [[], [], [], []];
  const names = ['Level 1', 'Level 15', 'Level 30', 'Level 45'];
  defs.forEach((d, i) => { if (!d.hid && tiers[d.tier]) tiers[d.tier].push(i); });
  const pick = freePick();  // a developer, or anyone in the Sandbox: every class can be clicked
  if (isDev) {  // developers also get every computer-controlled class
    tiers.push(defs.map((d, i) => (d.hid ? i : -1)).filter(i => i >= 0));
    names.push('Developer only');
  }
  uiHits = [];  // (the tree covers the HUD: a click on it must not take an upgrade that lies under it)
  const reach = new Set([me.def]), todo = [me.def];
  while (todo.length) {
    const d = defs[todo.pop()];
    for (const u of (d ? d.up : [])) if (!reach.has(u)) { reach.add(u); todo.push(u); }
  }
  ctx.fillStyle = 'rgba(47,52,59,0.94)';
  ctx.fillRect(0, 0, cw, ch);
  let cell = 86, cols = 1;
  for (; cell > 14; cell -= 2) {  // (small on a phone held sideways, but every class is there to tap)
    cols = Math.max(1, Math.floor((cw - 40) / cell));
    const rows = tiers.reduce((a, t) => a + Math.ceil(t.length / cols), 0);
    if (rows * cell + tiers.length * 22 + 44 <= ch) break;
  }
  const who = isDev ? 'Developer' : 'Sandbox';
  heading(!pick ? 'Class tree: the classes you can still reach are lit' : touch.used ? 'Tap any class to become it'
    : `${who}: click any class to become it (${keyLabel(binds.tree)} closes this)`, pick && touch.used ? cw - 80 : cw - 8);
  if (pick && touch.used) {
    bar(cw - 74, 7, 60, 24, 1, '#8f98a3', 'Close', 12);
    uiHits.push({ x: cw - 74, y: 7, w: 60, h: 24, fn: () => { devTree = false; } });
  }
  let y = 34;
  tiers.forEach((t, ti) => {
    label(names[ti], 20, y + 10, 12, 'left', '#f2c94c');
    y += 22;
    t.forEach((di, k) => {
      const d = defs[di], x = 20 + (k % cols + 0.5) * cell, yy = y + Math.floor(k / cols) * cell + cell * 0.4;
      ctx.globalAlpha = pick || reach.has(di) ? 1 : 0.28;
      if (pick) uiHits.push({ x: x - cell / 2, y: yy - cell * 0.4, w: cell, h: cell, fn: () => { sendUpgrade(di); devTree = false; } });
      if (di === me.def) {
        ctx.fillStyle = '#f2c94c';
        rrect(x - cell / 2 + 2, yy - cell * 0.4 + 2, cell - 4, cell - 4, 8);
        ctx.fill();
      }
      ctx.save();
      ctx.translate(x, yy);
      drawTank(d, cell * (d.shape === 20 || d.shape === 21 ? 0.19 : 0.16), -Math.PI / 4, COLORS[myColor] || COLORS[0], now, cell * 0.025);
      ctx.restore();
      label(d.n, x, yy + cell * 0.43, Math.max(5.5, Math.min(cell * 0.112, (cell * 1.7) / d.n.length)));
      ctx.globalAlpha = 1;
    });
    y += Math.ceil(t.length / cols) * cell;
  });
}

// The line at the top of the class picker and the boss list: in the middle, or as near to it as it fits between the
// left edge and `right` (the Close button), and smaller where even that is too narrow.
function heading(text, right) {
  ctx.font = '800 14px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif';
  const w = ctx.measureText(text).width, k = Math.min(1, (right - 8) / w);
  label(text, Math.min(cw / 2, right - w * k / 2), 18, 14 * k);
}

// ------------------------------------------------------------------ HUD
function bar(x, y, w, h, frac, color, text, size) {
  ctx.fillStyle = INK;
  ctx.globalAlpha = 0.82;
  rrect(x, y, w, h, h / 2);
  ctx.fill();
  ctx.globalAlpha = 1;
  if (frac > 0.005) {
    ctx.fillStyle = color;
    rrect(x + 2, y + 2, Math.max(h - 4, (w - 4) * Math.min(1, frac)), h - 4, (h - 4) / 2);
    ctx.fill();
  }
  if (text) label(text, x + w / 2, y + h / 2 + 0.5, size || h * 0.62);
}

// The fold-out row of touch buttons: "More" opens it, and it unfolds to the left of the button,
// row above row when it runs out of room. Autofire, autospin, override and reverse flip the same
// switches as their keys; the seat button is the dominator key (F) and shows only beside something
// to control; self-destruct asks for a second tap; full screen shows where the browser has it.
function seatButton(def) {
  const own = ents.get(me.id);
  if (!own) return '';
  if (def.n === 'Mothership' || (def.hid && me.level === 1 && (def.n.endsWith('Dominator') || def.n === 'Citadel' || def.n === 'Assault Sanctuary'))) return 'Leave';
  const near = (x, y) => Math.hypot(x - own.rx, y - own.ry) < 760;  // (the server allows 700, centre to centre; positions here lag a little)
  const fallen = board.assault && board.assault.fallen || [];  // (Assault: nor has anybody a fallen sanctuary; they are the last of the dominators)
  if (world.doms.length && !(board.siege && myColor === 0))  // (in Siege the attackers have nothing to control)
    for (let i = 0; i < world.doms.length; i++)
      if (board.doms[i] === myColor && !fallen[i - world.doms.length + fallen.length] && near(world.doms[i][0], world.doms[i][1])) return 'Control';
  for (const m of board.ms || []) if (m[2] === myColor && near(m[0], m[1])) return 'Drive';
  return '';
}
// What runs along the bottom middle of the screen while playing: the bars, the Level up button and
// the line that names the switches that are on (see the end of drawHud). On a narrow phone they stand
// a little left of the middle, clear of the minimap (which starts at cw - 110; 59 is half the button).
function touchBand(compact) {
  const half = Math.min(340, cw * 0.4) / 2;
  const mid = compact ? Math.min(cw / 2, cw - 116 - Math.max(half, 59)) : cw / 2;
  return { mid, left: mid - half - 4, right: mid + half + 4, top: compact ? ch - 66 : ch - 140 };
}
// How wide the skill panel is: less on the narrowest phones, where the lines above the minimap need the room beside it.
function skillWidth(compact) { return compact ? Math.max(116, Math.min(176, cw - 164)) : 214; }
function touchRow(right, y, def, now, band, infoTop) {
  const tw = 50, h = 30, gap = 6, bw = 68, step = bw + gap;
  const x = right - tw;
  bar(x, y, tw, h, 1, touchMenu ? '#f2c94c' : '#8f98a3', touchMenu ? 'Less' : 'More', 12);
  uiHits.push({ x, y, w: tw, h, fn: () => { touchMenu = !touchMenu; destructTap = 0; if (touchMenu && cw < ch) sand.open = false; } });  // (upright, its buttons would lie on the tools' panel)
  if (!touchMenu) return;
  const items = [  // label, on, action, colour, act when the finger lifts
    ['Autofire', autofire, toggleAutofire],
    ['Autospin', autospin, toggleAutospin],
    ['Override', override, toggleOverride],
    ['Reverse', reverseTank, toggleReverseTank],
  ];
  if (freePick()) items.push(['Classes', devTree, () => { devTree = !devTree; }, '#5fc66a']);  // the class picker (the tree key)
  const seat = seatButton(def);
  if (seat) items.push([seat, false, seatKey, '#4aa3df']);
  const mine = ents.get(me.id);
  if (mine && (mine.flags & 1)) {  // self-destruct only works while spawn-protected
    const armed = destructTap && now - destructTap < 3000;
    items.push([armed ? 'Sure?' : 'Destruct', false, tapDestruct, armed ? COLORS[2] : '#b8746d']);
  } else {
    destructTap = 0;
  }
  if (fullscreenOk()) items.push([fullscreenOn() ? 'Exit full' : 'Full screen', false, toggleFullscreen, '#8f98a3', true]);
  // The row runs left from "More", on a wide screen no further than the middle (the left half is the
  // left thumb's), and further rows stack upwards. The lowest moves up above the bars at the bottom if
  // it would lie across them. Where fewer than three fit beside "More", and on every phone held upright, the
  // rows stand above the map and the lines over it on the right instead, three to a row, out of the
  // left thumb's way. While there are points to spend, every row ends where the skill panel's + buttons do (220).
  const free = me.pts > 0 ? 220 : 14;
  let anchor = x, by = y;
  let perRow = Math.floor((x - Math.max(14, Math.min(cw / 2, x - 3 * step))) / step);
  if (perRow < 3 || cw < Math.min(ch, 720)) {
    anchor = cw - 14 + gap;
    perRow = Math.max(1, Math.min(3, Math.floor((anchor - free) / step)));
    by = Math.min(y - h - gap, infoTop - h - gap);
  } else if (x - 2 * step < free) {  // (the smallest phones held sideways: two to a row, above "More")
    anchor = right + gap;
    perRow = 2;
    by = Math.min(y, band.top - h - 4) - h - gap;
  } else {
    perRow = Math.min(perRow, Math.floor((x - free) / step));
    if (y + h > band.top && x - step * Math.min(perRow, items.length) < band.right && x > band.left) by = Math.min(y, band.top - h - 4);
  }
  items.forEach(([text, on, fn, color, onEnd], i) => {
    const bx = anchor - step * (i % perRow + 1), rowY = by - Math.floor(i / perRow) * (h + gap);
    bar(bx, rowY, bw, h, 1, color || (on ? '#f2c94c' : '#8f98a3'), text, 11);
    uiHits.push({ x: bx, y: rowY, w: bw, h, fn, onEnd: !!onEnd });
  });
}

// The leaderboard's views (the lb message carries each list: lb, lp, bl, glb).
// The crown goes on the leader's row: the tank with the bounty, which is the one that earned the most,
// not always the top score (free levels do not count), so it is found by its id (lead[2]; an older server's
// rows have none: by name, lead[5]).
function leaderRow(r) { return !!board.lead && (r[5] !== undefined ? r[5] === board.lead[2] : r[0] === board.lead[5]); }
// (text: the name, which is shortened when the row is too narrow, and what must stay whole after it)
const LB_VIEWS = [
  { id: 'all', name: 'Leaderboard', none: '', rows: () => board.lb || [],
    text: r => [`${leaderRow(r) ? '♛ ' : ''}${r[0]}`, ` · ${fmt(r[1])}`] },
  { id: 'players', name: 'Players', none: 'No players yet, only bots', rows: () => board.lp || [],
    text: r => [`${leaderRow(r) ? '♛ ' : ''}${r[0]}`, ` · ${fmt(r[1])}`] },
  { id: 'bosses', name: 'Bosses', none: 'No bosses in the arena', rows: () => board.bl || [],
    text: r => [r[0], ` · ${r[1]}%`] },
  { id: 'global', name: 'Whole server', none: '', rows: () => board.glb || [],
    text: r => [r[0], `${r[4] ? ' (bot)' : ''} · ${fmt(r[1])}${new Set((board.glb || []).map(g => g[3])).size > 1 ? ' · ' + r[3] : ''}`] },  // (the arena, when the list spans several)
];

// Does the second action move what this class has out there? Its satellites are drawn in, its drones and minions
// pushed away. (Gun types 2 and 4 are drones, 6 minions, 7 satellites.)
function steers(def) {
  const guns = def.guns || [];
  return guns.some(g => g[5] === 7) ? 'satellites' : guns.some(g => g[5] === 2 || g[5] === 4) ? 'drones' : guns.some(g => g[5] === 6) ? 'minions' : '';
}

// The minimap: the map itself, then everything on it that this player may know about.
function drawMinimap(mx, mY, S, now) {
  ctx.globalAlpha = 0.9;
  ctx.drawImage(miniCanvas, mx, mY, S, S);
  ctx.globalAlpha = 1;
  const k = S / world.w;
  world.doms.forEach((d, i) => {
    ctx.fillStyle = COLORS[board.doms[i] === undefined ? 9 : board.doms[i]];
    ctx.fillRect(mx + d[0] * k - 5, mY + d[1] * k - 5, 10, 10);
    ctx.lineWidth = 1.5;
    ctx.strokeStyle = INK;
    ctx.strokeRect(mx + d[0] * k - 5, mY + d[1] * k - 5, 10, 10);
  });
  if (board.siege && world.doms[board.siege.taken]) {  // Siege: a ring round the dominator that is next to fall
    const d = world.doms[board.siege.taken];
    ctx.beginPath();
    ctx.arc(mx + d[0] * k, mY + d[1] * k, 9 + 1.5 * Math.sin(now * 0.006), 0, TAU);
    ctx.lineWidth = 2;
    ctx.strokeStyle = board.siege.ot ? COLORS[2] : '#f2c94c';
    ctx.stroke();
  }
  (world.sancts || []).forEach((d, i) => {  // Boss Rush sanctuaries: blue while standing, yellow once fallen
    ctx.fillStyle = board.rush && board.rush.sancts[i] === 0 ? COLORS[9] : COLORS[0];
    ctx.fillRect(mx + d[0] * k - 5, mY + d[1] * k - 5, 10, 10);
    ctx.lineWidth = 1.5;
    ctx.strokeStyle = INK;
    ctx.strokeRect(mx + d[0] * k - 5, mY + d[1] * k - 5, 10, 10);
  });
  for (const bp of board.bosses || []) {  // bosses in the arena
    poly(mx + bp[0] * k, mY + bp[1] * k, 6, 4, 0);
    ctx.fillStyle = COLORS[bp[2] === undefined ? 10 : bp[2]] || COLORS[10];
    ctx.fill();
    ctx.lineWidth = 1.5;
    ctx.strokeStyle = INK;
    ctx.stroke();
  }
  if (theHill()) {  // King of the Hill
    const o = board.koth ? board.koth.owner : 9;
    ctx.beginPath();
    ctx.arc(mx + theHill()[0] * k, mY + theHill()[1] * k, theHill()[2] * k, 0, TAU);
    ctx.globalAlpha = 0.6;
    ctx.fillStyle = o === 255 ? '#ffffff' : COLORS[o] || COLORS[9];
    ctx.fill();
    ctx.globalAlpha = 1;
    ctx.lineWidth = 1.5;
    ctx.strokeStyle = INK;
    ctx.stroke();
  }
  for (const st of world.stands || []) {  // Capture the Flag: the stands...
    ctx.beginPath();
    ctx.arc(mx + st[0] * k, mY + st[1] * k, 4.5, 0, TAU);
    ctx.lineWidth = 2;
    ctx.strokeStyle = COLORS[st[2]];
    ctx.stroke();
  }
  if (board.ctf) for (const f of board.ctf.flags) drawFlag(mx + f[0] * k, mY + f[1] * k + 5, 12, COLORS[f[4]]);  // ...and the flags
  for (const m of board.ms || []) {  // Motherships
    ctx.beginPath();
    ctx.arc(mx + m[0] * k, mY + m[1] * k, 6, 0, TAU);
    ctx.fillStyle = COLORS[m[2]];
    ctx.fill();
    ctx.lineWidth = 2;
    ctx.strokeStyle = INK;
    ctx.stroke();
  }
  if (board.br && board.br.begun && zoneR >= 0) {  // Battle Royale: the safe circle
    ctx.save();
    ctx.beginPath();
    ctx.rect(mx, mY, S, S);
    ctx.clip();
    ctx.lineWidth = 2;
    ctx.strokeStyle = COLORS[2];
    for (const [x, y] of zoneCentres(board.br)) {
      ctx.save();
      if (board.br.mirror) clipToPart(x, y, mx, mY, k);
      ctx.beginPath();
      ctx.arc(mx + x * k, mY + y * k, zoneR * k, 0, TAU);
      ctx.stroke();
      ctx.restore();
    }
    ctx.restore();
  }
  const kk = S / world.w;
  for (const h of holes.values()) {  // wormholes: rings in the colour they share with their twin
    const k = holeOpen(h, now);
    if (k <= 0.05) continue;
    ctx.beginPath();
    ctx.arc(mx + h.x * kk, mY + h.y * kk, 4.5 * k, 0, TAU);
    ctx.lineWidth = 2.5;
    ctx.strokeStyle = HOLE_COLORS[h.hue % 4];
    ctx.stroke();
  }
  if (board.assault) {  // Assault: a ring round each sanctuary whose door is open (they are the last of the dominators)
    const ns = (board.assault.open || []).length, nd = world.doms.length - ns;
    (board.assault.open || []).forEach((o, i) => {
      const d = world.doms[nd + i];
      if (!o || !d || (board.assault.fallen || [])[i]) return;
      ctx.beginPath();
      ctx.arc(mx + d[0] * kk, mY + d[1] * kk, 9 + 1.5 * Math.sin(now * 0.006), 0, TAU);
      ctx.lineWidth = 2;
      ctx.strokeStyle = COLORS[2];
      ctx.stroke();
    });
  }
  if (board.lead && board.lead[0] >= 0) {  // the leader, for everyone to see: there is a bounty on that tank (-1, -1 while it is hidden)
    star(mx + board.lead[0] * k, mY + board.lead[1] * k, 6.5, 2.8, 5, -Math.PI / 2);
    ctx.fillStyle = '#f2c94c';
    ctx.fill();
    ctx.lineWidth = 1.5;
    ctx.strokeStyle = INK;
    ctx.stroke();
  }
  if (me.alive && world.teams) {
    ctx.fillStyle = COLORS[myColor] || INK;
    for (const p of board.mm) {
      ctx.beginPath();
      ctx.arc(mx + p[0] * k, mY + p[1] * k, 2.5, 0, TAU);
      ctx.fill();
    }
  }
  const self = me.alive ? ents.get(me.id) : null;  // our tank, not the view centre (zoom moves the view)
  const dotX = Math.max(0, Math.min(world.w, self ? self.rx : cam.rx)), dotY = Math.max(0, Math.min(world.h, self ? self.ry : cam.ry));
  ctx.fillStyle = INK;
  ctx.beginPath();
  ctx.arc(mx + dotX * k, mY + dotY * k, 3.5, 0, TAU);
  ctx.fill();
  ctx.lineWidth = 3;
  ctx.strokeStyle = DARK;
  ctx.strokeRect(mx, mY, S, S);
  ctx.globalAlpha = 1;
}

// The class upgrade boxes in the top left corner: their size, how they are laid out and the room they take
// (cols 0: none to show).
function upgradeBox(compact, lbW) {
  // (three to a row on the narrowest phones too: smaller there, to stay clear of the leaderboard)
  const B = compact ? Math.max(40, Math.min(62, Math.floor((cw - 44 - lbW) / 3))) : 86, gap = compact ? 6 : 8, y = compact ? 26 : 42;
  // Small screens fit more boxes per row so nine choices don't run down into the skill panel.
  const perRow = compact ? Math.max(3, Math.min(6, Math.floor((cw - 42 - lbW) / (B + gap)))) : 4;
  const n = me.alive && state === 'play' && settings.showUpgrades ? me.ups.length : 0;
  const cols = Math.min(perRow, n), wide = cols * (B + gap) - gap;
  return { B, gap, y, perRow, cols, right: n ? Math.max(14 + wide, 14 + wide / 2 + 80) : 0, bottom: n ? y + Math.ceil(n / perRow) * (B + gap) - gap : 0 };  // (80: half the title above them)
}

// Big announcement (victory, arena closed, new game). A title too long for the screen is made smaller, and the line under it wraps.
function drawBanner(now) {
  const age = now - banner.t;
  if (age > 8000) { banner = null; return; }
  ctx.globalAlpha = Math.max(0, Math.min(1, age / 300, (8000 - age) / 800));
  const size = Math.min(54, cw / 14), subSize = Math.max(12, size * 0.34);
  const font = s => { ctx.font = `800 ${s}px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif`; };
  font(size);
  label(banner.text, cw / 2, ch * 0.27, size * Math.min(1, (cw - 24) / ctx.measureText(banner.text).width), 'center', COLORS[banner.color] || '#fff');
  if (banner.sub) {
    font(subSize);
    wrapLines(banner.sub, cw - 40).forEach((l, i) => label(l, cw / 2, ch * 0.27 + size * 0.85 + i * (subSize + 5), subSize));
  }
  ctx.globalAlpha = 1;
}

function drawHud(now) {
  if (banner) drawBanner(now);

  // Small screens (phones) get a slimmer HUD.
  const compact = ch < 520 || cw < 720;

  // leaderboard: four views, one click on the title to the next (Settings remembers it): every tank,
  // the players only (no bots), the bosses with their health, and the best of the whole server
  const lbW = compact ? 150 : 196, lbX = cw - lbW - 14;
  const sandbox = world.mode === 'sandbox' && !!world.sandbox;
  const tools = sandbox || isDev;  // the operator tools' panel (the Sandbox's, or a developer's anywhere)
  const view = LB_VIEWS.find(v => v.id === settings.board) || LB_VIEWS[0];
  const lbList = view.rows();
  // The panel needs the room below: on a low window the list gives way to it, row by row.
  const lbRows = Math.min(lbList.length, compact ? 5 : tools ? Math.max(0, Math.min(5, Math.floor((ch - 294 - 20 * sandRows(sandbox)) / 21))) : 10);
  let lbBottom = compact ? 28 : 38;
  if (settings.showLeaderboard && (board.lb.length || lbList.length) && !(tools && compact && sand.open)) {
    const ty = compact ? 16 : 22;
    label(`${view.name} ▸`, lbX + lbW / 2, ty, compact ? 13 : 17);
    uiHits.push({ x: lbX, y: ty - 11, w: lbW, h: 22, fn: () => {
      settings.board = LB_VIEWS[(LB_VIEWS.indexOf(view) + 1) % LB_VIEWS.length].id;
      saveSettings();
    } });
    if (!lbList.length) label(view.none, lbX + lbW / 2, ty + (compact ? 18 : 24), compact ? 9.5 : 11, 'center', '#cfd4da');
    const top = Math.max(1, ...lbList.map(r => r[1]));
    lbList.slice(0, lbRows).forEach((row, i) => {
      const [name, rest] = view.text(row), size = compact ? 9.5 : 11;
      ctx.font = `800 ${size}px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif`;
      const text = fitText(name, Math.max(30, lbW - 14 - ctx.measureText(rest).width)) + rest, frac = view.id === 'bosses' ? row[1] / 100 : row[1] / top;
      if (compact) bar(lbX, 28 + i * 17, lbW, 15, frac, COLORS[row[2]] || COLORS[10], text, size);
      else bar(lbX, 38 + i * 21, lbW, 18, frac, COLORS[row[2]] || COLORS[10], text, size);
    });
    lbBottom += (lbList.length ? lbRows : 1) * (compact ? 17 : 21);
  }

  // messages: at the top in the middle, kept clear of the leaderboard (or the operator tools' panel) and of the
  // upgrade boxes. Where the space between those two is not in the middle of the screen, they go where it is;
  // where it is too narrow, below the boxes (and on a low screen beside the skill panel). On a small screen (a phone) with no boxes or panel up they go
  // below the leaderboard and use the width of the screen. A long one wraps.
  const up = upgradeBox(compact, lbW);
  const wide = compact && !tools && !up.cols;
  const folded = tools && compact && !sand.open;  // (a small screen: the panel is only a button, and the width below it is free)
  const beside = !wide && lbX - 10 - (up.right ? up.right + 10 : 8) >= 170;
  const left = beside && up.right ? up.right + 10 : !beside && !wide && ch < 480 ? 228 : 8, right = beside || (tools && !folded) ? lbX - 10 : cw - 8;
  let my = beside ? (compact ? 8 : 16) : Math.max(folded ? lbBottom + 36 : tools ? 8 : lbBottom + 8, up.bottom + 8);
  const even = 2 * Math.min(cw / 2 - left, right - cw / 2);  // the widest that stays in the middle
  const msgX = even >= 240 ? cw / 2 : (left + right) / 2, msgW = even >= 240 ? even : right - left;
  if (sand.tool && touch.used && me.alive && state === 'play') {  // an operator tool waits for a tap: say so above the messages, with a way out (a phone has no Esc)
    const size = compact ? 12 : 15;
    ctx.font = `800 ${size}px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif`;
    for (const l of wrapLines(`Tap the map: ${TOOL_NAMES[sand.tool]}`, msgW)) { label(l, msgX, my + size / 2 + 2, size, 'center', '#f2c94c'); my += size + 4; }
    bar(msgX - 40, my + 2, 80, 28, 1, '#8f98a3', 'Cancel', 12);
    uiHits.push({ x: msgX - 40, y: my + 2, w: 80, h: 28, fn: () => { sand.tool = ''; } });
    my += 38;
  }
  ctx.font = '800 14px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif';
  for (let i = messages.length - 1; i >= 0; i--) {
    const m = messages[i], age = now - m.t;
    if (age > 6000) { messages.splice(i, 1); continue; }
    if (compact && my > ch * 0.6) continue;  // (a phone: the older ones wait for room)
    const lines = wrapLines(m.text, msgW - 28);
    const w = Math.min(msgW, Math.max(...lines.map(l => ctx.measureText(l).width)) + 28);
    const h = lines.length === 1 ? 26 : 9 + lines.length * 17;
    ctx.globalAlpha = Math.min(1, (6000 - age) / 600) * 0.85;
    ctx.fillStyle = INK;
    rrect(msgX - w / 2, my, w, h, 13);
    ctx.fill();
    ctx.globalAlpha = Math.min(1, (6000 - age) / 600);
    ctx.fillStyle = '#fff';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    lines.forEach((l, k) => ctx.fillText(l, msgX, my + (lines.length === 1 ? 13.5 : 13 + k * 17)));
    ctx.globalAlpha = 1;
    my += h + 5;
  }
  const msgBottom = my;  // (the names of the effects on your tank go just below)
  const warnY = Math.max(ch * 0.18, msgBottom + 36);  // the big warnings: lower when there are many messages, not behind them

  // minimap
  const S = compact ? 96 : 150, mx = cw - S - 14, mY = ch - S - 14;
  let infoTop = mY - 20;  // the top of the lines of text above the minimap (touchRow keeps above them)
  if (miniCanvas) {
    if (settings.showMinimap) drawMinimap(mx, mY, S, now);  // (switched off in Settings: the lines above it stay)
    const lat = showLatency ? ` · ${ping < 0 ? '…' : ping} ms` : '';
    let infoY = mY - 12;
    // (a phone held upright: a long line wraps where the skill panel stands beside it, instead of running under it)
    // (a phone held sideways: with "More" open its rows of buttons end beside the map, and the lines keep to the right of them)
    const infoW = compact && me.alive && state === 'play' && cw > ch && touch.used && touchMenu ? S + 124
      : compact && me.alive && state === 'play' && me.pts > 0 ? Math.min(Math.max(110, cw - 14 - 228), cw - 54 - skillWidth(compact)) : cw - 28;
    const line = (text, color = '#fff', size = 12) => {
      ctx.font = `800 ${size}px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif`;
      for (const l of wrapLines(text, infoW).reverse()) { label(l, mx + S, infoY, size, 'right', color); infoY -= size + 5; }  // (from the bottom up)
    };
    line(compact ? world.title + lat : `${world.title} · ${board.n} tank${board.n === 1 ? '' : 's'} · ${Math.round(fps)} fps${lat}`, '#fff', 11);
    if (board.rush) {  // Boss Rush progress
      const ru = board.rush, alive = ru.sancts.filter(v => v).length;
      const what = ru.wave === 0 ? `First wave in ${ru.next}s` : ru.bosses ? `${ru.bosses} boss${ru.bosses === 1 ? '' : 'es'} left`
        : ru.next ? `next wave in ${ru.next}s` : 'cleared';
      // Endless Boss Rush has no last wave (of = 0): it shows the server's record instead.
      line(`Wave ${Math.max(1, ru.wave)}${ru.of ? '/' + ru.of : ` (best ${ru.best})`} · ${what}`, '#f2c94c', 13);
      line(`Sanctuaries ${alive}/${ru.sancts.length}`, alive > 1 ? '#fff' : COLORS[2]);
      if (ru.lose >= 0) {  // every sanctuary is yellow: the countdown to defeat
        label(`RESTORE A SANCTUARY: ${ru.lose}s`, cw / 2, warnY, Math.min(30, cw / 22), 'center', COLORS[2]);
      }
    }
    const clock = s => `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
    if (board.ctf) {
      const c = board.ctf;
      line(c.ot ? 'Overtime: the next capture wins' : `First to ${c.goal} · ${clock(c.left)} left`);
      line(`Flags: Blue ${c.score[0]} · Green ${c.score[1]}`, '#f2c94c', 13);
    }
    if (board.siege) {
      const sg = board.siege, gates = sg.of - 1;
      const what = sg.taken >= gates ? 'the Citadel' : `gate ${sg.taken + 1}`;
      if (me.alive && state === 'play') line(myColor === 0 ? `You attack: break ${what}` : `You defend: hold ${what}`);
      if (sg.ot) line(`OVERTIME · Green wins when the attack stops`, COLORS[2], 13);
      else line(`Siege · ${clock(sg.left)} left`, sg.left <= 60 ? COLORS[2] : '#f2c94c', 13);
      // The stage bar: a box for every gate (filled once Blue has taken it), then the Citadel. The one under attack is gold.
      let x = mx + S;
      const part = (text, color) => {
        ctx.font = '800 13px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif';
        if (x < mx + S && x - ctx.measureText(text).width < mx + S - infoW) { x = mx + S; infoY -= 17; }  // (a second row, as with Tag's teams below)
        label(text, x, infoY, 13, 'right', color);
        x -= ctx.measureText(text).width + 6;
      };
      part('Citadel', sg.taken >= gates ? '#f2c94c' : '#8d949e');
      for (let i = gates - 1; i >= 0; i--) part(i < sg.taken ? '▣' : '▢', i < sg.taken ? lighten(COLORS[0], 0.3) : i === sg.taken ? '#f2c94c' : '#8d949e');
      infoY -= 18;
    }
    if (board.assault) {
      const as = board.assault, open = (as.open || []).some(Boolean);
      const standing = (as.fallen || []).filter(f => !f).length;
      if (me.alive && state === 'play')
        line(myColor === 0 ? (open ? 'You attack: the door is open, destroy the sanctuary!' : 'You attack: take every dominator to open the door')
          : open ? 'You defend: the door is open, protect the sanctuary!' : 'You defend: hold the dominators until the clock runs out');
      line(`Green holds ${as.held} of ${as.of} dominators · ${open ? 'door OPEN' : 'door shut'}${(as.fallen || []).length > 1 ? ` · ${standing} sanctuaries left` : ''}`, open ? COLORS[2] : '#fff');
      line(`Assault · ${clock(as.left)} left${as.paused ? ' · CLOCK STOPPED' : ''}`, as.paused ? COLORS[0] : as.left <= 60 ? COLORS[2] : '#f2c94c', 13);
    }
    if (board.hill && board.hill[3] <= 10) line(`The hill moves in ${board.hill[3]} s`, '#f2c94c');
    if (board.koth) {
      const kh = board.koth;
      line(kh.owner === 255 ? 'The hill is contested' : kh.owner === 9 ? 'Nobody holds the hill' : `${kh.owner === 0 ? 'Blue' : 'Green'} holds the hill`,
        kh.owner === 255 || kh.owner === 9 ? '#fff' : lighten(COLORS[kh.owner], 0.3));
      line(`Hill: Blue ${kh.score[0]} · Green ${kh.score[1]} / ${kh.goal}`, '#f2c94c', 13);
    }
    for (const m of board.ms || [])
      line(`${m[2] === 0 ? 'Blue' : 'Green'} Mothership ${m[3]}%${m[4] ? ' (player)' : ''}`, m[3] <= 30 ? COLORS[2] : lighten(COLORS[m[2]], 0.3), 13);
    if (board.br) {
      const b = board.br;
      line(b.begun ? `${b.alive} alive · circle closes in ${clock(b.left)}` : b.start < 0 ? (me.alive ? 'Waiting for a second tank' : 'The countdown starts when a player joins')
        : `Battle begins in ${b.start}s · no damage yet`, '#f2c94c', 13);
    }
    if (board.tag) {  // Tag: how many tanks each team has
      const names = ['Blue', 'Green', 'Red', 'Purple'];
      let x = mx + S;
      for (let i = board.tag.length - 1; i >= 0; i--) {
        const text = `${names[i]} ${board.tag[i]}`;
        ctx.font = '800 12px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif';
        if (x < mx + S && x - ctx.measureText(text).width < mx + S - infoW) { x = mx + S; infoY -= 17; }  // (no room left beside the skill panel: a second row)
        label(text, x, infoY, 12, 'right', board.tag[i] ? lighten(COLORS[i], 0.3) : '#8d949e');
        x -= ctx.measureText(text).width + 12;
      }
      infoY -= 17;
    }
    if (board.lead) {
      const who = board.lead[2] === me.id && me.alive ? 'you' : board.lead[5] || 'the leader';
      line(`♛ Bounty on ${who}: ${fmt(board.lead[3])}`, '#f2c94c');
    }
    if (board.closing) line('ARENA CLOSED', COLORS[11]);
    infoTop = infoY + 8;
  }

  if (!me.alive || state !== 'play') return;
  const def = defs[me.def] || { n: '' };
  const own = ents.get(me.id);

  const u = settings.uiScale || 1;  // the HUD's own scale (draw, render.js): the arena and the fingers are measured in real pixels
  // The bounty: an arrow at the edge of the view points to the leader while they are off screen
  // (not at a team-mate, and not at ourselves).
  if (board.lead && board.lead[0] >= 0 && own && board.lead[2] !== me.id && !(world.teams && board.lead[4] === myColor)) {
    const dx = board.lead[0] - own.rx, dy = board.lead[1] - own.ry;
    const sx = (board.lead[0] - cam.rx) * viewScale / u, sy = (board.lead[1] - cam.ry) * viewScale / u;
    if (Math.abs(sx) > cw / 2 - 30 || Math.abs(sy) > ch / 2 - 30) {
      const a = Math.atan2(dy, dx), rad = Math.min(cw, ch) * 0.36;
      const ax = cw / 2 + Math.cos(a) * rad, ay = ch / 2 + Math.sin(a) * rad;
      ctx.save();
      ctx.translate(ax, ay);
      ctx.rotate(a);
      ctx.beginPath();
      ctx.moveTo(15, 0); ctx.lineTo(-9, -10); ctx.lineTo(-4, 0); ctx.lineTo(-9, 10);
      ctx.closePath();
      ctx.globalAlpha = 0.9;
      ctx.lineJoin = 'round';
      fillStroke('#f2c94c', 2.5);
      ctx.restore();
      ctx.globalAlpha = 1;
      label(`♛ ${fmt(board.lead[3])}`, ax - Math.cos(a) * 30, ay - Math.sin(a) * 30, 11.5, 'center', '#f2c94c');
    }
  }
  // Siege: an arrow at the edge of the view points to the dominator that is next to fall while it
  // is off screen, and overtime is announced for as long as it lasts.
  if (board.siege && own && world.doms[board.siege.taken]) {
    const sg = board.siege, d = world.doms[sg.taken];
    const sx = (d[0] - cam.rx) * viewScale / u, sy = (d[1] - cam.ry) * viewScale / u;
    if (Math.abs(sx) > cw / 2 - 30 || Math.abs(sy) > ch / 2 - 30) {
      const a = Math.atan2(d[1] - own.ry, d[0] - own.rx), rad = Math.min(cw, ch) * 0.3;  // (inside the bounty arrow's circle)
      const ax = cw / 2 + Math.cos(a) * rad, ay = ch / 2 + Math.sin(a) * rad;
      const color = lighten(COLORS[1], 0.25);  // the objective is Green's until it falls
      ctx.save();
      ctx.translate(ax, ay);
      ctx.rotate(a);
      ctx.beginPath();
      ctx.moveTo(15, 0); ctx.lineTo(-9, -10); ctx.lineTo(-4, 0); ctx.lineTo(-9, 10);
      ctx.closePath();
      ctx.globalAlpha = 0.9;
      ctx.lineJoin = 'round';
      fillStroke(color, 2.5);
      ctx.restore();
      ctx.globalAlpha = 1;
      label(sg.taken >= sg.of - 1 ? 'Citadel' : `Gate ${sg.taken + 1}`, ax - Math.cos(a) * 34, ay - Math.sin(a) * 34, 11.5, 'center', color);
    }
    if (sg.ot && !banner) label('OVERTIME', cw / 2, warnY, Math.min(30, cw / 22), 'center', COLORS[2]);  // (the banner says it first)
  }
  // Battle Royale: say so loudly while our tank is outside the safe circle.
  if (board.br && board.br.begun && own && Math.min(...zoneCentres(board.br).map(([x, y]) => Math.hypot(own.rx - x, own.ry - y))) > Math.max(0, zoneR))
    label('OUTSIDE THE CIRCLE: GET BACK IN', cw / 2, warnY, Math.min(28, cw / 24), 'center', COLORS[2]);
  if (tools) drawSandbox(compact, lbBottom, lbX, lbW, compact ? ch - 8 : infoTop);
  if (sand.tool && !touch.used) {
    label(`Click on the map: ${TOOL_NAMES[sand.tool]} (Esc cancels)`, cw / 2, Math.max(ch * 0.24, msgBottom + 28), 15, 'center', '#f2c94c');
  }

  // thumb sticks
  for (const st of [touch.move, touch.aim]) {
    if (!st) continue;
    const x = st.sx / u, y = st.sy / u, dx = st.x / u - x, dy = st.y / u - y, len = Math.hypot(dx, dy) || 1, k = Math.min(1, 44 / len);
    ctx.globalAlpha = 0.22;
    ctx.fillStyle = INK;
    ctx.beginPath(); ctx.arc(x, y, 50, 0, TAU); ctx.fill();
    ctx.globalAlpha = 0.5;
    ctx.beginPath(); ctx.arc(x + dx * k, y + dy * k, 22, 0, TAU); ctx.fill();
    ctx.globalAlpha = 1;
  }

  // name, score and level bars
  const mid = touchBand(compact).mid, bw = Math.min(340, cw * 0.4), bx = mid - bw / 2;
  if (!compact) {
    label(me.name, cw / 2, ch - 86, 26);
    if (killBar) {  // the kill bar sits beside a shorter score bar: kills, assists and boss kills of this life
      const sw = bw * 0.38;
      bar(bx, ch - 62, sw, 18, 1, '#5fc66a', `Score: ${fmt(me.score)}`, 11.5);
      bar(bx + sw + 6, ch - 62, bw - sw - 6, 18, 1, '#e5534b',
        `${me.kills} kill${me.kills === 1 ? '' : 's'} · ${me.assists} assist${me.assists === 1 ? '' : 's'} · ${me.bossKills} boss${me.bossKills === 1 ? '' : 'es'}`, 10.5);
    } else {
      bar(bx + bw * 0.14, ch - 62, bw * 0.72, 18, 1, '#5fc66a', `Score: ${fmt(me.score)}`, 11.5);
    }
    bar(bx, ch - 40, bw, 24, me.prog, '#f2c94c', `Level ${me.level} ${def.n}`, 13.5);
  } else {
    bar(bx, ch - 26, bw, 20, me.prog, '#f2c94c', `Lv ${me.level} ${def.n} · ${fmt(me.score)}`, 11);
  }
  if (isDev && !compact) label(`Developer mode: ${pickerHint()} to choose any class`, cw / 2, ch - 112, 12, 'center', COLORS[10]);
  else if (sandbox && !compact && me.level >= (world.freeLevel || 0)) label(`Sandbox: ${pickerHint()} to choose any class`, cw / 2, ch - 112, 12, 'center', COLORS[10]);
  // key hints for abilities that are easy to miss
  if (!compact && !touch.used) {
    const hints = [];
    const mine = ents.get(me.id);
    if (mine && (mine.flags & 1)) hints.push(`Spawn-protected while you stay still and hold fire (20 s at most) · hold ${keyLabel(binds.selfDestruct)} to self-destruct and spawn again`);
    if (def.z) hints.push('Hold right-click or Shift to zoom');
    if (def.wv) hints.push('Hold right-click or Shift to mirror the wave');
    if (def.af) hints.push('Hold right-click or Shift to fire your main barrel');
    else if (!def.z && !def.wv && steers(def))
      hints.push(steers(def) === 'satellites' ? 'Hold right-click or Shift to draw your satellites in' : `Hold right-click or Shift to push your ${steers(def)} away from the cursor`);
    if (def.tur && def.tur.length) hints.push(`${keyLabel(binds.override)}: turrets ${override ? 'manual' : 'automatic'}`);
    const hk = keyLabel(binds.dominator);
    if (world.doms.length) {  // Domination, Maze Domination and Siege
      if (def.hid && (def.n.endsWith('Dominator') || def.n === 'Citadel' || def.n === 'Assault Sanctuary') && me.level === 1) hints.push(`Press ${hk} to leave the dominator`);
      else if (board.siege && myColor === 0) { /* Siege: a gate the attackers took cannot be controlled */ }
      else if (board.doms.includes(myColor)) hints.push(`Press ${hk} beside one of your dominators to control it`);
    }
    if (board.ms) {  // Mothership
      const mine = board.ms.find(m => m[2] === myColor);
      if (def.n === 'Mothership') hints.push(`You drive the Mothership: click sends its drones · press ${hk} to leave it`);
      else if (mine) hints.push(mine[4] ? `A team-mate drives your Mothership: ${hk} beside it takes over after a minute` : `Press ${hk} beside your Mothership to drive it`);
    }
    if (board.ctf && board.ctf.flags.some(f => f[2] === 1 && f[3] === me.id)) hints.push('You carry the flag: take it to your own stand');
    else if (own && [...holes.values()].some(h => h.phase === 1 && Math.hypot(h.x - own.rx, h.y - own.ry) < 600))
      hints.push('Drive into the wormhole: you come out of the one of the same colour, in another part of the map');
    if (board.lead && board.lead[2] === me.id) hints.push(`♛ You are the leader: a bounty of ${fmt(board.lead[3])} is on you`);
    if (hints.length) {
      // Wrapped to stay clear of the skill panel and the minimap; extra lines stack upwards.
      ctx.font = '800 12px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif';
      const maxW = Math.max(240, cw - 560), lines = [];
      let line = '';
      for (const word of hints.join(' · ').split(' ')) {
        if (word === '·') { line += ' ·'; continue; }  // a separator ends its line rather than starting the next
        const next = line ? `${line} ${word}` : word;
        if (line && ctx.measureText(next).width > maxW) { lines.push(line); line = word; } else line = next;
      }
      if (line) lines.push(line);
      lines.forEach((l, i) => label(l, cw / 2, ch - 148 - (lines.length - 1 - i) * 17, 12, 'center', '#f4f1e8'));
    }
  }
  // free levels: hold N on a keyboard, tap the button on a touch screen
  if (world.freeLevel && me.level < world.freeLevel && !def.hid) {
    const ly = compact ? ch - 40 : ch - 112;
    if (touch.used) {
      const w = 118, h = 26, x = mid - w / 2, y = ly - h / 2 - 4;
      bar(x, y, w, h, 1, autoLevel ? '#f2c94c' : '#5fc66a', autoLevel ? 'Levelling…' : 'Level up', 12);
      uiHits.push({ x, y, w, h, fn: () => { autoLevel = !autoLevel; } });
    } else {
      label(`Hold ${keyLabel(binds.levelup)} to level up (free until level ${world.freeLevel})`, cw / 2, ly, 12, 'center', '#f2c94c');
    }
  }

  // self-destruct: the key has to stay down for 0.7 seconds
  if (destructAt) {
    const left = 700 - (now - destructAt);
    const mine = ents.get(me.id);
    if (!held('selfDestruct')) destructAt = 0;
    else if (!mine || !(mine.flags & 1)) { destructAt = 0; pushMessage('Too late: your spawn protection has ended'); }
    else if (left <= 0) { destructAt = 0; if (isOpen()) ws.send(new Uint8Array([7])); }
    else label(`Self-destruct in ${(left / 1000).toFixed(1)}s (let go to cancel)`, cw / 2, ch * 0.36, 18, 'center', COLORS[2]);
  }
  if (recorder) label('● REC', 14, ch * 0.5, 13, 'left', COLORS[2]);

  // Each class has its own stats: the Smasher line shows five rows that take 10 points each,
  // and its Reload row is called Engine Acceleration.
  const maxS = def.cap || world.maxSkill || 9, mask = def.sm === undefined ? 1023 : def.sm;
  const rows = [];
  for (let i = 0; i < 10; i++) if ((mask >> i) & 1) rows.push(i);
  const rowH = compact ? 17 : 20, sw = skillWidth(compact), sx = 14;
  let sy = ch - 14 - rowH * rows.length;
  const panelShown = !(compact && me.pts === 0);

  // touch buttons beside the minimap: the second action (what right-click / Shift does for this class),
  // chat, and beside the chat button a row that folds out of "More" for the keys a phone does not have
  if (touch.used) {
    const what = def.af ? 'Barrel' : def.z ? 'Zoom' : def.wv ? 'Mirror' : steers(def) === 'satellites' ? 'Draw in' : steers(def) ? 'Repel' : '';
    if (!what) touchAlt = false;
    // (Beside the Sandbox panel instead where that is open and reaches down to them: a phone held sideways.)
    const w = 64, h = 30, x = (sandbox && compact && sand.open && ch < 420 ? lbX : mx) - w - 10;
    // The score and level bars, the Level up button and the switches line run along the bottom
    // middle (touchBand). Where the screen is too narrow for these buttons to stand beside them
    // (a phone held upright), the buttons stand above them.
    const band = touchBand(compact);
    const more = world.chat && chatOn ? x - 56 : x;  // "More" stands to the left of Chat, and reaches the bars first
    let y = (what ? x : more) < band.right ? Math.min(ch - 14 - h, band.top - h - 4) : ch - 14 - h;
    if (what) {
      bar(x, y, w, h, 1, touchAlt ? '#f2c94c' : '#8f98a3', what, 12);
      uiHits.push({ x, y, w, h, fn: () => { touchAlt = !touchAlt; } });
      y -= h + 8;
      if (more < band.right) y = Math.min(y, band.top - h - 4);
    }
    let right = x + w;  // (with chat hidden, "More" takes the chat button's place)
    if (world.chat && chatOn) {
      bar(x, y, w, h, 1, '#4aa3df', 'Chat', 12);
      uiHits.push({ x, y, w, h, fn: openChat });
      right = x - 6;
    }
    touchRow(right, y, def, now, band, infoTop);
    // Where the screen is too narrow for the skill panel to stand beside the Level up button (a phone held upright),
    // the panel stands above it and the buttons, or its last + buttons would lie under them.
    if (panelShown && sx + sw + 30 > mid - 59) sy = Math.min(y, band.top) - 10 - rowH * rows.length;
  } else {
    touchMenu = false;
    // The same in a narrow window: the panel stands above the bars and the line about levelling up, not on them.
    const band = touchBand(compact);
    if (compact && ch >= 520 && panelShown && sx + sw + 30 > cw / 2 - 112) sy = band.top - 10 - rowH * rows.length;
  }

  // chat: the last few lines, stacked above the skill panel
  if (chatOn && chatLog.length) {
    const fs = compact ? 11 : 13, lh = fs + 9, maxW = Math.min(compact ? 250 : 380, cw * 0.42);
    let y = (panelShown ? sy - (me.pts > 0 ? 34 : 12) : ch - 14) - lh;
    ctx.font = `800 ${fs}px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif`;
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    const from = Math.max(0, chatLog.length - (compact ? 3 : 6));
    for (let i = chatLog.length - 1; i >= from; i--) {
      const c = chatLog[i], age = now - c.t;
      if (age > CHAT_MS) continue;
      const name = (c.team ? '[Team] ' : '') + fitText(c.name, maxW * 0.4) + ': ', nw = ctx.measureText(name).width;
      const text = fitText(c.text, maxW - nw);
      const fade = Math.min(1, (CHAT_MS - age) / 800);
      ctx.globalAlpha = 0.62 * fade;
      ctx.fillStyle = INK;
      rrect(sx, y, nw + ctx.measureText(text).width + 18, lh - 3, 8);
      ctx.fill();
      ctx.globalAlpha = fade;
      ctx.fillStyle = lighten(COLORS[c.color] || '#ffffff', 0.35);
      ctx.fillText(name, sx + 9, y + (lh - 3) / 2 + 0.5);
      ctx.fillStyle = '#fff';
      ctx.fillText(text, sx + 9 + nw, y + (lh - 3) / 2 + 0.5);
      y -= lh;
    }
    ctx.globalAlpha = 1;
    while (chatLog.length && now - chatLog[0].t > CHAT_MS) chatLog.shift();
  }

  // skill panel (on small screens it only appears while there are points to spend)
  // what is on your own tank right now, each in its element's colour: in the middle, just below the
  // messages (the lines above the bars are taken by hints). Before the return below, which a small
  // screen takes whenever there is nothing to spend or choose.
  const mineFx = ents.get(me.id);
  if (mineFx && mineFx.st && me.alive) {
    const on = [];
    for (let k = 1; k <= 6; k++) if (mineFx.st & (1 << (k - 1))) on.push(k);
    let x = msgX - (on.length - 1) * 42;
    const y = msgBottom + 10;
    for (const k of on) {
      const text = k === 1 ? `${EL_NAMES[k]} ×${((mineFx.st >> 6) & 3) + 1}` : EL_NAMES[k];
      label(text, x, y, 12, 'center', EL[k]);
      x += 84;
    }
  }
  // toggles
  const tags = [];
  if (autofire) tags.push('Autofire');
  if (autospin) tags.push('Autospin');
  if (override) tags.push('Override');
  if (reverseTank) tags.push('Reverse tank');
  if (reverseMouse) tags.push('Reverse mouse');
  if (tags.length) label(tags.join(' · '), mid, compact ? ch - 64 : ch - 130, 12, 'center', '#f2c94c');  // (clear of the Level up button of a small touch screen)
  if (compact && me.pts === 0 && !me.ups.length) return;
  // (Above the + buttons, or beside the first one where the upgrade boxes come down that far: a phone held sideways.)
  const underBoxes = up.bottom > sy - 26 && up.right > sx + sw;
  if (me.pts > 0) label(`x${me.pts}`, sx + sw + (underBoxes ? 48 : 22), underBoxes ? up.bottom + 15 : sy - 14, 20, 'center', '#f2c94c');
  for (let row = 0; row < rows.length && !(compact && me.pts === 0); row++) {
    const i = rows[row], y = sy + row * rowH, lv = me.skills[i];
    ctx.globalAlpha = me.pts > 0 ? 0.9 : 0.6;
    ctx.fillStyle = INK;
    rrect(sx, y, sw, rowH - 3, 8);
    ctx.fill();
    ctx.globalAlpha = me.pts > 0 ? 1 : 0.75;
    const segW = (sw - 6) / maxS;
    ctx.fillStyle = SKILL_COLORS[i];
    for (let k = 0; k < lv; k++) {
      rrect(sx + 3 + k * segW + 0.75, y + 3, segW - 1.5, rowH - 9, 3);
      ctx.fill();
    }
    label(def.eng && i === 6 ? 'Engine Acceleration' : world.skills[i], sx + sw / 2, y + (rowH - 3) / 2 + 0.5, 10.5);
    if (sw >= 176) label(`[${(i + 1) % 10}]`, sx + sw - 8, y + (rowH - 3) / 2 + 0.5, 9.5, 'right', '#cfd4da');
    ctx.globalAlpha = 1;
    if (me.pts > 0 && lv < maxS) {
      ctx.fillStyle = SKILL_COLORS[i];
      ctx.beginPath();
      ctx.arc(sx + sw + 13, y + (rowH - 3) / 2, 7.5, 0, TAU);
      ctx.fill();
      ctx.lineWidth = 2;
      ctx.strokeStyle = INK;
      ctx.stroke();
      label('+', sx + sw + 13, y + (rowH - 3) / 2 + 0.5, 12);
      // With a mouse the whole row is clickable; on touch only the + is, so the left thumb can steer over the panel.
      // (First in the list: with "More" open on a narrow screen its rows can reach under the +, which is drawn on top.)
      if (touch.used) uiHits.unshift({ x: sx + sw, y, w: 30, h: rowH, fn: () => sendSkill(i) });
      else uiHits.push({ x: sx, y, w: sw + 24, h: rowH, fn: () => sendSkill(i) });
    }
  }

  // class upgrades (Settings: hidden; the keys still pick them)
  if (up.cols) {
    const { B, gap, perRow, cols, y: upY } = up;
    label('Choose an upgrade', 14 + (cols * (B + gap) - gap) / 2, compact ? 14 : 24, compact ? 12 : 16);
    me.ups.forEach((di, i) => {
      const d = defs[di];
      if (!d) return;
      const x = 14 + (i % perRow) * (B + gap), y = upY + Math.floor(i / perRow) * (B + gap);
      const hover = mouse.x >= x && mouse.x <= x + B && mouse.y >= y && mouse.y <= y + B;
      ctx.globalAlpha = hover ? 1 : 0.88;
      ctx.fillStyle = lighten(SKILL_COLORS[(i * 3) % 10], hover ? 0.5 : 0.3);
      rrect(x, y, B, B, 10);
      ctx.fill();
      ctx.lineWidth = 3;
      ctx.strokeStyle = INK;
      ctx.stroke();
      ctx.globalAlpha = 1;
      ctx.save();
      ctx.translate(x + B / 2, y + B / 2 - 7);
      drawTank(d, compact ? 9 : 13, now * 0.0008 + i, COLORS[myColor] || COLORS[0], now, compact ? 1.8 : 2.2);
      ctx.restore();
      label(d.n, x + B / 2, y + B - (compact ? 9 : 12), compact ? 8 : d.n.length > 11 ? 9.5 : 11);
      if (i < UP_ACTIONS.length && !touch.used) label(keyLabel(binds[UP_ACTIONS[i]]), x + 8, y + 11, compact ? 8 : 10, 'left', '#f2c94c');
      uiHits.push({ x, y, w: B, h: B, fn: () => sendUpgrade(di) });
    });
  }
}

// The Sandbox panel, under the leaderboard: choose a polygon or a boss and spawn it, clear the
// map, set a level, add bots. Every button sends one command (message 10) to the server. The two
// Spawn buttons place the thing beside the tank; the F and G keys place it under the cursor.
const TOOL_NAMES = { tp: 'teleport your tank there', kill: 'remove what is there', wall: 'put up or take down a wall' };
const TOOL_CMDS = { tp: 10, kill: 11, wall: 13 };
const sandRows = inSandbox => (inSandbox ? 14 : 4);  // the rows of buttons the panel has at most
function drawSandbox(compact, lbBottom, lbX, lbW, bottom) {
  const sb = world.sandbox || { muts: [], bosses: [] }, w = lbW, x = lbX;
  const inSandbox = world.mode === 'sandbox' && !!world.sandbox;
  let y = lbBottom + 10;
  // (the rows close up a little where the panel would run into what is below it)
  const space = compact ? bottom - 30 : bottom - y - 20;
  const rowH = Math.max(17, Math.min(22, Math.floor(space / sandRows(inSandbox))));
  const btn = (bx, by, bw, text, fn, color = '#8f98a3') => {
    bar(bx, by, bw, rowH - 4, 1, color, text, 10.5);
    uiHits.push({ x: bx, y: by, w: bw, h: rowH - 4, fn });
  };
  if (compact) {  // small screens: the panel opens and closes with a button
    if (!sand.open) { btn(x, y, w, inSandbox ? 'Sandbox panel' : 'Developer tools', () => { sand.open = true; if (cw < ch) touchMenu = false; }, '#4aa3df'); return; }  // (see touchRow)
    y = 8;
    btn(x, y, w, 'Close panel', () => { sand.open = false; }, '#4aa3df');
    y += rowH;
  } else {
    label(!inSandbox ? 'Developer tools' : sand.host ? 'Sandbox · host' : 'Sandbox', x + w / 2, y + 8, 13);
    y += 20;
  }
  const cycle = (key, n) => d => { sand[key] = (sand[key] + d + n) % n; };
  const chooser = (text, step, all) => {  // ◀ value ▶ (`all`: what a click on the value opens)
    btn(x, y, 24, '◀', () => step(-1));
    if (all) btn(x + 27, y, w - 54, text, all, '#4a4f57');
    else bar(x + 27, y, w - 54, rowH - 4, 1, '#4a4f57', text, 10.5);
    btn(x + w - 24, y, 24, '▶', () => step(1));
    y += rowH;
  };
  const pair = (a, b) => {
    const hw = (w - 4) / 2;
    btn(x, y, hw, a[0], a[1]);
    btn(x + hw + 4, y, hw, b[0], b[1]);
    y += rowH;
  };
  // The operator tools: the Sandbox's for everyone there (removing things and walls are the host's),
  // and a developer's in every arena. The three that act on a point wait for a click on the map.
  const arm = t => () => { sand.tool = sand.tool === t ? '' : t; };
  const operatorTools = () => {
    const toolColor = t => (sand.tool === t ? '#f2c94c' : '#8f98a3');
    const hw = (w - 8) / 3;
    btn(x, y, hw, 'Teleport', arm('tp'), toolColor('tp'));
    btn(x + hw + 4, y, hw, 'Remove', arm('kill'), toolColor('kill'));
    btn(x + 2 * (hw + 4), y, hw, 'Wall', arm('wall'), toolColor('wall'));
    y += rowH;
    btn(x, y, hw, 'Vanish', () => sendSand(14));
    btn(x + hw + 4, y, hw, `Size −`, () => { sand.grow = Math.max(50, sand.grow - 25); sendSand(16, sand.grow & 255, sand.grow >> 8); });
    btn(x + 2 * (hw + 4), y, hw, `Size +`, () => { sand.grow = Math.min(300, sand.grow + 25); sendSand(16, sand.grow & 255, sand.grow >> 8); });
    y += rowH;
    const d = defs[me.def] || {}, mask = d.sm === undefined ? 1023 : d.sm, cap = d.cap || world.maxSkill || 9;
    const stats = [];
    for (let i = 0; i < 10; i++) if ((mask >> i) & 1) stats.push(i);
    if (!stats.includes(sand.stat)) sand.stat = stats[0] || 0;
    const k = sand.stat, name = d.eng && k === 6 ? 'Engine' : (world.skills[k] || '').replace('Bullet ', 'B. ').replace('Movement', 'Move');
    btn(x, y, 24, '−', () => sendSand(17, k, Math.max(0, me.skills[k] - 1)));
    btn(x + 27, y, w - 54, `${name} ${me.skills[k]}/${cap}`, () => { sand.stat = stats[(stats.indexOf(k) + 1) % stats.length]; }, '#4a4f57');
    btn(x + w - 24, y, 24, '+', () => sendSand(17, k, Math.min(cap, me.skills[k] + 1)));
    y += rowH;
  };
  if (!inSandbox) {  // a developer outside the Sandbox: the tools, a repair and no damage
    operatorTools();
    pair(['Repair', () => sendSand(9)], ['No damage', () => sendSand(15)]);
    return;
  }
  const kinds = sb.muts.concat(['Crasher']);
  const crasher = sand.mut === kinds.length - 1;
  const sizes = crasher ? ['Small', 'Large'] : world.tiers.map(t => t.trim() || 'Normal');
  if (sand.size >= sizes.length) sand.size = 0;
  const boss = defs[sb.bosses[sand.boss]];
  const key = a => (touch.used ? '' : ` · ${keyLabel(binds[a])}`);
  if (!crasher) chooser(world.foods[sand.shape] ? world.foods[sand.shape].n : '?', cycle('shape', world.foods.length));
  chooser(sizes[sand.size], cycle('size', sizes.length));
  chooser(kinds[sand.mut], cycle('mut', kinds.length));
  btn(x, y, w, `Spawn shape${key('sandShape')}`, () => sandShape(false), '#5fc66a');
  y += rowH;
  chooser(boss ? `${boss.n} ▾` : '?', cycle('boss', sb.bosses.length), () => { sand.list = true; });
  btn(x, y, w, `Spawn boss${key('sandBoss')}`, () => sandBoss(false), '#e86fb0');
  y += rowH;
  // (Clearing the map and the bots' skill are the host's: for anyone else the server answers with a line saying so.)
  pair([sand.shapes ? 'Clear shapes' : 'Shapes back', () => { const on = !sand.shapes; if (sand.host) sand.shapes = on; sendSand(3, on ? 1 : 0); }], ['Bosses away', () => sendSand(4)]);
  pair(['Level 1', () => sendSand(5, 1)], [`Level ${world.maxLevel}`, () => sendSand(5, world.maxLevel)]);
  pair(['Bot +', () => sendSand(6, 1)], ['Bot −', () => sendSand(6, 0)]);
  pair(['Bot skill', () => sendSand(8)], ['No damage', () => sendSand(7)]);
  btn(x, y, w, 'Repair my tank', () => sendSand(9));
  y += rowH;
  if (!compact || y + 3 * rowH < ch) operatorTools();
}
