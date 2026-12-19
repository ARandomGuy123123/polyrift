// The HUD drawn over the arena: minimap, leaderboard, score and upgrade bars, the class picker,
// the skill panel, messages, chat, banners and the Sandbox panel.
'use strict';

const freePick = () => isDev || (world && world.mode === 'sandbox');  // may click any class in the tree

// Split text into lines no wider than maxW, in the current ctx.font (a word longer than that keeps a line of its own).
function wrapLines(text, maxW) {
  const lines = [];
  let line = '';
  for (const word of String(text).split(' ')) {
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
  if (pick) uiHits = [];
  const reach = new Set([me.def]), todo = [me.def];
  while (todo.length) {
    const d = defs[todo.pop()];
    for (const u of (d ? d.up : [])) if (!reach.has(u)) { reach.add(u); todo.push(u); }
  }
  ctx.fillStyle = 'rgba(47,52,59,0.94)';
  ctx.fillRect(0, 0, cw, ch);
  let cell = 86, cols = 1;
  for (; cell > 30; cell -= 2) {
    cols = Math.max(1, Math.floor((cw - 40) / cell));
    const rows = tiers.reduce((a, t) => a + Math.ceil(t.length / cols), 0);
    if (rows * cell + tiers.length * 22 + 44 <= ch) break;
  }
  label(isDev ? 'Developer: click any class to become it (T closes this)' : pick ? 'Sandbox: click any class to become it (T closes this)'
    : 'Class tree: the classes you can still reach are lit', cw / 2, 18, 14);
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
  if (world.doms.length && !(board.siege && myColor === 0))  // (in Siege the attackers have nothing to control)
    for (let i = 0; i < world.doms.length; i++)
      if (board.doms[i] === myColor && near(world.doms[i][0], world.doms[i][1])) return 'Control';
  for (const m of board.ms || []) if (m[2] === myColor && near(m[0], m[1])) return 'Drive';
  return '';
}
// What runs along the bottom middle of the screen while playing: the bars, the Level up button and
// the line that names the switches that are on (see the end of drawHud).
function touchBand(compact) {
  const half = Math.min(340, cw * 0.4) / 2 + 4;
  return { left: cw / 2 - half, right: cw / 2 + half, top: compact ? ch - 66 : ch - 140 };
}
function touchRow(right, y, def, now, band, infoTop) {
  const tw = 50, h = 30, gap = 6, bw = 68, step = bw + gap;
  const x = right - tw;
  bar(x, y, tw, h, 1, touchMenu ? '#f2c94c' : '#8f98a3', touchMenu ? 'Less' : 'More', 12);
  uiHits.push({ x, y, w: tw, h, fn: () => { touchMenu = !touchMenu; destructTap = 0; } });
  if (!touchMenu) return;
  const items = [  // label, on, action, colour, act when the finger lifts
    ['Autofire', autofire, toggleAutofire],
    ['Autospin', autospin, toggleAutospin],
    ['Override', override, toggleOverride],
    ['Reverse', reverseTank, toggleReverseTank],
  ];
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
  // it would lie across them. Where fewer than three fit beside "More" (a phone held upright), the
  // rows stand above the map and the lines over it on the right instead, three to a row, out of the
  // left thumb's way.
  let anchor = x, by = y;
  let perRow = Math.floor((x - Math.max(14, Math.min(cw / 2, x - 3 * step))) / step);
  if (perRow < 3) {
    perRow = 3;
    anchor = cw - 14 + gap;
    by = Math.min(y - h - gap, infoTop - h - gap);
  } else if (y + h > band.top && x - step * Math.min(perRow, items.length) < band.right && x > band.left) {
    by = Math.min(y, band.top - h - 4);
  }
  items.forEach(([text, on, fn, color, onEnd], i) => {
    const bx = anchor - step * (i % perRow + 1), rowY = by - Math.floor(i / perRow) * (h + gap);
    bar(bx, rowY, bw, h, 1, color || (on ? '#f2c94c' : '#8f98a3'), text, 11);
    uiHits.push({ x: bx, y: rowY, w: bw, h, fn, onEnd: !!onEnd });
  });
}

function drawHud(now) {
  // big announcement (victory, arena closed, new game)
  if (banner) {
    const age = now - banner.t;
    if (age > 8000) banner = null;
    else {
      ctx.globalAlpha = Math.min(1, age / 300, (8000 - age) / 800);
      const size = Math.min(54, cw / 14);
      label(banner.text, cw / 2, ch * 0.27, size, 'center', COLORS[banner.color] || '#fff');
      if (banner.sub) label(banner.sub, cw / 2, ch * 0.27 + size * 0.85, Math.max(12, size * 0.34));
      ctx.globalAlpha = 1;
    }
  }

  // Small screens (phones) get a slimmer HUD.
  const compact = ch < 520 || cw < 720;

  // leaderboard
  const lbW = compact ? 150 : 196, lbX = cw - lbW - 14;
  const sandbox = world.mode === 'sandbox' && !!world.sandbox;
  const lbRows = Math.min(board.lb.length, compact || sandbox ? 5 : 10);  // the Sandbox panel needs the room below
  let lbBottom = compact ? 28 : 38;
  if (board.lb.length && !(sandbox && compact && sand.open)) {
    label('Leaderboard', lbX + lbW / 2, compact ? 16 : 22, compact ? 13 : 17);
    const top = Math.max(1, board.lb[0][1]);
    board.lb.slice(0, lbRows).forEach((row, i) => {
      const crown = i === 0 && board.lead ? '♛ ' : '';  // there is a bounty on the leader
      if (compact) bar(lbX, 28 + i * 17, lbW, 15, row[1] / top, COLORS[row[2]], `${crown}${row[0]} · ${fmt(row[1])}`, 9.5);
      else bar(lbX, 38 + i * 21, lbW, 18, row[1] / top, COLORS[row[2]], `${crown}${row[0]} · ${fmt(row[1])}`, 11);
    });
    lbBottom += lbRows * (compact ? 17 : 21);
  }

  // messages: at the top in the middle, kept clear of the leaderboard. On a small screen (a phone)
  // there is no room beside it, so they go below it and use the width of the screen. A long one wraps.
  let my = compact ? lbBottom + 8 : 16;
  const msgW = compact ? cw - 16 : Math.max(240, Math.min(cw - 16, 2 * (lbX - 10 - cw / 2)));
  ctx.font = '800 14px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif';
  for (let i = messages.length - 1; i >= 0; i--) {
    const m = messages[i], age = now - m.t;
    if (age > 6000) { messages.splice(i, 1); continue; }
    const lines = wrapLines(m.text, msgW - 28);
    const w = Math.min(msgW, Math.max(...lines.map(l => ctx.measureText(l).width)) + 28);
    const h = lines.length === 1 ? 26 : 9 + lines.length * 17;
    ctx.globalAlpha = Math.min(1, (6000 - age) / 600) * 0.85;
    ctx.fillStyle = INK;
    rrect(cw / 2 - w / 2, my, w, h, 13);
    ctx.fill();
    ctx.globalAlpha = Math.min(1, (6000 - age) / 600);
    ctx.fillStyle = '#fff';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    lines.forEach((l, k) => ctx.fillText(l, cw / 2, my + (lines.length === 1 ? 13.5 : 13 + k * 17)));
    ctx.globalAlpha = 1;
    my += h + 5;
  }
  const msgBottom = my;  // (the names of the effects on your tank go just below)

  // minimap
  const S = compact ? 96 : 150, mx = cw - S - 14, mY = ch - S - 14;
  let infoTop = mY - 20;  // the top of the lines of text above the minimap (touchRow keeps above them)
  if (miniCanvas) {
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
      ctx.beginPath();
      for (const [x, y] of zoneCentres(board.br)) { ctx.moveTo(mx + x * k + zoneR * k, mY + y * k); ctx.arc(mx + x * k, mY + y * k, zoneR * k, 0, TAU); }
      ctx.lineWidth = 2;
      ctx.strokeStyle = COLORS[2];
      ctx.stroke();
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
    if (board.lead) {  // the leader, for everyone to see: there is a bounty on that tank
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
    const lat = showLatency ? ` · ${ping < 0 ? '…' : ping} ms` : '';
    label(compact ? world.title + lat : `${world.title} · ${board.n} tanks · ${Math.round(fps)} fps${lat}`, mx + S, mY - 12, 11, 'right');
    let infoY = mY - 28;
    if (board.rush) {  // Boss Rush progress
      const ru = board.rush, alive = ru.sancts.filter(v => v).length;
      const what = ru.wave === 0 ? `First wave in ${ru.next}s` : ru.bosses ? `${ru.bosses} boss${ru.bosses === 1 ? '' : 'es'} left`
        : ru.next ? `next wave in ${ru.next}s` : 'cleared';
      // Endless Boss Rush has no last wave (of = 0): it shows the server's record instead.
      label(`Wave ${Math.max(1, ru.wave)}${ru.of ? '/' + ru.of : ` (best ${ru.best})`} · ${what}`, mx + S, infoY, 13, 'right', '#f2c94c');
      label(`Sanctuaries ${alive}/${ru.sancts.length}`, mx + S, infoY - 17, 12, 'right', alive > 1 ? '#fff' : COLORS[2]);
      infoY -= 34;
      if (ru.lose >= 0) {  // every sanctuary is yellow: the countdown to defeat
        label(`RESTORE A SANCTUARY: ${ru.lose}s`, cw / 2, ch * 0.18, Math.min(30, cw / 22), 'center', COLORS[2]);
      }
    }
    const clock = s => `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
    const line = (text, color = '#fff', size = 12) => { label(text, mx + S, infoY, size, 'right', color); infoY -= size + 5; };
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
      const part = (text, color) => { label(text, x, infoY, 13, 'right', color); x -= ctx.measureText(text).width + 6; };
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
      line(b.begun ? `${b.alive} alive · circle closes in ${clock(b.left)}` : b.start < 0 ? 'The countdown starts when a player joins'
        : `Battle begins in ${b.start}s · no damage yet`, '#f2c94c', 13);
    }
    if (board.tag) {  // Tag: how many tanks each team has
      const names = ['Blue', 'Green', 'Red', 'Purple'];
      let x = mx + S;
      for (let i = board.tag.length - 1; i >= 0; i--) {
        const text = `${names[i]} ${board.tag[i]}`;
        label(text, x, infoY, 12, 'right', board.tag[i] ? lighten(COLORS[i], 0.3) : '#8d949e');
        x -= ctx.measureText(text).width + 12;
      }
      infoY -= 17;
    }
    if (board.lead) {
      const who = board.lead[2] === me.id && me.alive ? 'you' : board.lb[0] ? board.lb[0][0] : 'the leader';
      line(`♛ Bounty on ${who}: ${fmt(board.lead[3])}`, '#f2c94c');
    }
    if (board.closing) label('ARENA CLOSED', mx + S, infoY, 12, 'right', COLORS[11]);
    infoTop = infoY + 8;
  }

  if (!me.alive || state !== 'play') return;
  const def = defs[me.def] || { n: '' };
  const own = ents.get(me.id);

  // The bounty: an arrow at the edge of the view points to the leader while they are off screen
  // (not at a team-mate, and not at ourselves).
  if (board.lead && own && board.lead[2] !== me.id && !(world.teams && board.lead[4] === myColor)) {
    const dx = board.lead[0] - own.rx, dy = board.lead[1] - own.ry;
    const sx = (board.lead[0] - cam.rx) * viewScale, sy = (board.lead[1] - cam.ry) * viewScale;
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
    const sx = (d[0] - cam.rx) * viewScale, sy = (d[1] - cam.ry) * viewScale;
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
    if (sg.ot && !banner) label('OVERTIME', cw / 2, ch * 0.18, Math.min(30, cw / 22), 'center', COLORS[2]);  // (the banner says it first)
  }
  // Battle Royale: say so loudly while our tank is outside the safe circle.
  if (board.br && board.br.begun && own && Math.min(...zoneCentres(board.br).map(([x, y]) => Math.hypot(own.rx - x, own.ry - y))) > Math.max(0, zoneR))
    label('OUTSIDE THE CIRCLE: GET BACK IN', cw / 2, ch * 0.18, Math.min(28, cw / 24), 'center', COLORS[2]);
  if (sandbox) drawSandbox(compact, lbBottom, lbX, lbW);

  // thumb sticks
  for (const st of [touch.move, touch.aim]) {
    if (!st) continue;
    const dx = st.x - st.sx, dy = st.y - st.sy, len = Math.hypot(dx, dy) || 1, k = Math.min(1, 44 / len);
    ctx.globalAlpha = 0.22;
    ctx.fillStyle = INK;
    ctx.beginPath(); ctx.arc(st.sx, st.sy, 50, 0, TAU); ctx.fill();
    ctx.globalAlpha = 0.5;
    ctx.beginPath(); ctx.arc(st.sx + dx * k, st.sy + dy * k, 22, 0, TAU); ctx.fill();
    ctx.globalAlpha = 1;
  }

  // name, score and level bars
  const bw = Math.min(340, cw * 0.4), bx = cw / 2 - bw / 2;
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
  if (isDev && !compact) label('Developer mode: press T to choose any class', cw / 2, ch - 112, 12, 'center', COLORS[10]);
  else if (sandbox && !compact && me.level >= (world.freeLevel || 0)) label(`Sandbox: press ${keyLabel(binds.tree)} to choose any class`, cw / 2, ch - 112, 12, 'center', COLORS[10]);
  // key hints for abilities that are easy to miss
  if (!compact && !touch.used) {
    const hints = [];
    const mine = ents.get(me.id);
    if (mine && (mine.flags & 1)) hints.push(`Spawn-protected while you stay still and hold fire (20 s at most) · hold ${keyLabel(binds.selfDestruct)} to self-destruct and spawn again`);
    if (def.z) hints.push('Hold right-click or Shift to zoom');
    if (def.wv) hints.push('Hold right-click or Shift to mirror the wave');
    if (def.af) hints.push('Hold right-click or Shift to fire your main barrel');
    else if (!def.z && !def.wv && (def.guns || []).some(g => g[5] === 2 || g[5] === 4))
      hints.push('Hold right-click or Shift to push your drones away from the cursor');
    if (def.tur && def.tur.length) hints.push(`R: turrets ${override ? 'manual' : 'automatic'}`);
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
      const w = 118, h = 26, x = cw / 2 - w / 2, y = ly - h / 2 - 4;
      bar(x, y, w, h, 1, autoLevel ? '#f2c94c' : '#5fc66a', autoLevel ? 'Levelling…' : 'Level up', 12);
      uiHits.push({ x, y, w, h, fn: () => { autoLevel = !autoLevel; } });
    } else {
      label(`Hold ${keyLabel(binds.levelup)} to level up (free until level ${world.freeLevel})`, cw / 2, ly, 12, 'center', '#f2c94c');
    }
  }

  // self-destruct: the key has to stay down for two seconds
  if (destructAt) {
    const left = 700 - (now - destructAt);
    const mine = ents.get(me.id);
    if (!held('selfDestruct')) destructAt = 0;
    else if (!mine || !(mine.flags & 1)) { destructAt = 0; pushMessage('Too late: your spawn protection has ended'); }
    else if (left <= 0) { destructAt = 0; if (isOpen()) ws.send(new Uint8Array([7])); }
    else label(`Self-destruct in ${(left / 1000).toFixed(1)}s (let go to cancel)`, cw / 2, ch * 0.36, 18, 'center', COLORS[2]);
  }
  if (recorder) label('● REC', 14, ch * 0.5, 13, 'left', COLORS[2]);

  // Each class has its own stats: the Smasher line shows five rows that take 12 points each,
  // and its Reload row is called Engine Acceleration.
  const maxS = def.cap || world.maxSkill || 9, mask = def.sm === undefined ? 1023 : def.sm;
  const rows = [];
  for (let i = 0; i < 10; i++) if ((mask >> i) & 1) rows.push(i);
  const rowH = compact ? 17 : 20, sw = compact ? 176 : 214, sx = 14, sy = ch - 14 - rowH * rows.length;
  const panelShown = !(compact && me.pts === 0);

  // touch buttons beside the minimap: the second action (what right-click / Shift does for this class),
  // chat, and beside the chat button a row that folds out of "More" for the keys a phone does not have
  if (touch.used) {
    const what = def.af ? 'Barrel' : def.z ? 'Zoom' : def.wv ? 'Mirror' : (def.guns || []).some(g => g[5] === 2 || g[5] === 4) ? 'Repel' : '';
    if (!what) touchAlt = false;
    const w = 64, h = 30, x = mx - w - 10;
    // The score and level bars, the Level up button and the switches line run along the bottom
    // middle (touchBand). Where the screen is too narrow for these buttons to stand beside them
    // (a phone held upright), the buttons stand above them.
    const band = touchBand(compact);
    let y = x < band.right ? Math.min(ch - 14 - h, band.top - h - 4) : ch - 14 - h;
    if (what) {
      bar(x, y, w, h, 1, touchAlt ? '#f2c94c' : '#8f98a3', what, 12);
      uiHits.push({ x, y, w, h, fn: () => { touchAlt = !touchAlt; } });
      y -= h + 8;
    }
    let right = x + w;  // (with chat hidden, "More" takes the chat button's place)
    if (world.chat && chatOn) {
      bar(x, y, w, h, 1, '#4aa3df', 'Chat', 12);
      uiHits.push({ x, y, w, h, fn: openChat });
      right = x - 6;
    }
    touchRow(right, y, def, now, band, infoTop);
  } else {
    touchMenu = false;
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
      const name = fitText(c.name, maxW * 0.4) + ': ', nw = ctx.measureText(name).width;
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
    let x = cw / 2 - (on.length - 1) * 42;
    const y = msgBottom + 10;
    for (const k of on) {
      const text = k === 1 ? `${EL_NAMES[k]} ×${((mineFx.st >> 6) & 3) + 1}` : EL_NAMES[k];
      label(text, x, y, 12, 'center', EL[k]);
      x += 84;
    }
  }
  if (compact && me.pts === 0 && !me.ups.length) return;
  if (me.pts > 0) label(`x${me.pts}`, sx + sw + 22, sy - 14, 20, 'center', '#f2c94c');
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
    label(`[${(i + 1) % 10}]`, sx + sw - 8, y + (rowH - 3) / 2 + 0.5, 9.5, 'right', '#cfd4da');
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
      if (touch.used) uiHits.push({ x: sx + sw, y, w: 30, h: rowH, fn: () => sendSkill(i) });
      else uiHits.push({ x: sx, y, w: sw + 24, h: rowH, fn: () => sendSkill(i) });
    }
  }

  // class upgrades
  if (me.ups.length) {
    const B = compact ? 62 : 86, gap = compact ? 6 : 8;
    // Small screens fit more boxes per row so nine choices don't run down into the skill panel.
    const perRow = compact ? Math.max(3, Math.min(6, Math.floor((cw - 42 - lbW) / (B + gap)))) : 4;
    const cols = Math.min(perRow, me.ups.length);
    const upY = compact ? 26 : 42;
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

  // toggles
  const tags = [];
  if (autofire) tags.push('Autofire');
  if (autospin) tags.push('Autospin');
  if (override) tags.push('Override');
  if (reverseTank) tags.push('Reverse tank');
  if (reverseMouse) tags.push('Reverse mouse');
  if (tags.length) label(tags.join(' · '), cw / 2, compact ? ch - 58 : ch - 130, 12, 'center', '#f2c94c');
}

// The Sandbox panel, under the leaderboard: choose a polygon or a boss and spawn it, clear the
// map, set a level, add bots. Every button sends one command (message 10) to the server. The two
// Spawn buttons place the thing beside the tank; the F and G keys place it under the cursor.
function drawSandbox(compact, lbBottom, lbX, lbW) {
  const sb = world.sandbox, rowH = 22, w = lbW, x = lbX;
  let y = lbBottom + 10;
  const btn = (bx, by, bw, text, fn, color = '#8f98a3') => {
    bar(bx, by, bw, rowH - 4, 1, color, text, 10.5);
    uiHits.push({ x: bx, y: by, w: bw, h: rowH - 4, fn });
  };
  if (compact) {  // small screens: the panel opens and closes with a button
    if (!sand.open) { btn(x, y, w, 'Sandbox panel', () => { sand.open = true; }, '#4aa3df'); return; }
    y = 8;
    btn(x, y, w, 'Close panel', () => { sand.open = false; }, '#4aa3df');
    y += rowH;
  } else {
    label(sand.host ? 'Sandbox · host' : 'Sandbox', x + w / 2, y + 8, 13);
    y += rowH - 2;
  }
  const cycle = (key, n) => d => { sand[key] = (sand[key] + d + n) % n; };
  const chooser = (text, step) => {  // ◀ value ▶
    btn(x, y, 24, '◀', () => step(-1));
    bar(x + 27, y, w - 54, rowH - 4, 1, '#4a4f57', text, 10.5);
    btn(x + w - 24, y, 24, '▶', () => step(1));
    y += rowH;
  };
  const pair = (a, b) => {
    const hw = (w - 4) / 2;
    btn(x, y, hw, a[0], a[1]);
    btn(x + hw + 4, y, hw, b[0], b[1]);
    y += rowH;
  };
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
  chooser(boss ? boss.n : '?', cycle('boss', sb.bosses.length));
  btn(x, y, w, `Spawn boss${key('sandBoss')}`, () => sandBoss(false), '#e86fb0');
  y += rowH;
  // (Clearing the map and the bots' skill are the host's: for anyone else the server answers with a line saying so.)
  pair([sand.shapes ? 'Clear shapes' : 'Shapes back', () => { const on = !sand.shapes; if (sand.host) sand.shapes = on; sendSand(3, on ? 1 : 0); }], ['Bosses away', () => sendSand(4)]);
  pair(['Level 1', () => sendSand(5, 1)], [`Level ${world.maxLevel}`, () => sendSand(5, world.maxLevel)]);
  pair(['Bot +', () => sendSand(6, 1)], ['Bot −', () => sendSand(6, 0)]);
  pair(['Bot skill', () => sendSand(8)], ['No damage', () => sendSand(7)]);
  btn(x, y, w, 'Repair my tank', () => sendSand(9));
}
