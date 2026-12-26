// Drawing: colour helpers, drawing primitives, tanks, polygons and everything else in the world,
// and frame(), which draws one frame of the arena (or the class gallery).
'use strict';

// Colour indices match enum Color in src/defs.hpp.
const COLORS = ['#4aa3df', '#5fc66a', '#e5534b', '#b678dd', '#f2c94c', '#f28f5c', '#7b8cf0', '#8d949e', '#f4f1e8', '#d9a441',
  '#e86fb0', '#f5d33c', '#3fbfae',  // 10 = elite bosses and crashers, 11 = arena closers, 12 = Kronos
  '#4bb5c4', '#8ee66b', '#6fe8ee', '#3d4149',  // 13 = hexagons, 14 = shiny, 15 = legendary, 16 = shadow
  '#ff6b6b', '#f5a9b8', '#b9c4ea', '#5b616b',  // 17 = rainbow, 18 = trans, 19 = polyhedra (all drawn specially), 20 = rogue bosses
  '#8e5bd6', '#ff7a2f', '#5fd4f0', '#f7d23a', '#a8ff3e', '#c0233a'];  // 21-26 = the elements: poison, fire, frost, volt, acid, blood
// Status effects, by their number (StatusId in src/defs.hpp): the colour each is drawn in.
const EL = ['', '#8e5bd6', '#ff7a2f', '#5fd4f0', '#f7d23a', '#a8ff3e', '#c0233a'];
const EL2 = ['', '#6ab04c', '#ffb347', '#d6f6ff', '#fff6b0', '#e6ffb0', '#ff6b81'];  // the second colour of each (Poison's green bubbles...)
const EL_NAMES = ['', 'Poison', 'Burn', 'Frost', 'Shock', 'Acid', 'Leech'];
const C_SHINY = 14, C_LEGENDARY = 15, C_SHADOW = 16, C_RAINBOW = 17, C_TRANS = 18, C_POLY = 19;
const SKILL_COLORS = ['#b678dd', '#e5749b', '#f2c94c', '#f28f5c', '#e5534b', '#e0764e', '#5fc66a', '#4fc3c0', '#4aa3df', '#7b8cf0'];
// The theme's colours (applyTheme changes them; Normal is these).
let GUN = '#a7adb8', FLOOR = '#dde1e6', GRID = '#c9ced6', VOID = '#b4bac3', DARK = '#4a4f57', INK = '#2f343b';
const OUT = 3.4;  // outline width in world units
let JOIN = 'round';  // how outlines turn their corners (Settings: sharp corners)

// ------------------------------------------------------------------ colour themes (Settings)
// Each sets the floor, its grid, the ground off the map, the dark parts, the outline ink, the guns and
// the walls, and may change some of the COLORS above by their number (teams 0-3, polygons 4-6, 8, 13).
const BASE_COLORS = COLORS.slice();
const THEMES = [
  { id: 'normal', name: 'Normal', floor: '#dde1e6', grid: '#c9ced6', void: '#b4bac3', dark: '#4a4f57', ink: '#2f343b', gun: '#a7adb8', wall: '#8d949e' },
  { id: 'dark', name: 'Dark', floor: '#2b2f36', grid: '#353a42', void: '#1c1f24', dark: '#0f1114', ink: '#0b0c0e', gun: '#6b717c', wall: '#4a5059' },
  { id: 'night', name: 'Night', floor: '#1d2433', grid: '#263047', void: '#121722', dark: '#0a0d14', ink: '#06080c', gun: '#5d6b85', wall: '#3a4660' },
  { id: 'midnight', name: 'Midnight', floor: '#0e0e10', grid: '#18181c', void: '#000000', dark: '#000000', ink: '#000000', gun: '#7a7f88', wall: '#2a2a30' },
  { id: 'pastel', name: 'Pastel', floor: '#f5efe6', grid: '#e6dccd', void: '#d9cfc0', dark: '#7a6e62', ink: '#4a4038', gun: '#c2b8ac', wall: '#b0a597',
    colors: { 0: '#8ec5e8', 1: '#a8dcab', 2: '#f2a3a0', 3: '#cdb2e8', 4: '#f7dc8b', 5: '#f7b89a', 6: '#aeb8f2' } },
  { id: 'neon', name: 'Neon', floor: '#0b0b14', grid: '#1a1a2e', void: '#05050a', dark: '#000000', ink: '#000000', gun: '#8a8aa8', wall: '#24243b',
    colors: { 0: '#00b7ff', 1: '#00ff88', 2: '#ff2e63', 3: '#c86bff', 4: '#ffe600', 5: '#ff8c00', 6: '#6e7dff', 8: '#ffffff', 13: '#00fff0' } },
  { id: 'contrast', name: 'High contrast', floor: '#ffffff', grid: '#d0d0d0', void: '#9a9a9a', dark: '#000000', ink: '#000000', gun: '#808080', wall: '#404040',
    colors: { 0: '#0066ff', 1: '#00a020', 2: '#ff0000', 3: '#9900cc', 4: '#ffcc00', 5: '#ff6600', 6: '#3333ff' } },
  { id: 'sunset', name: 'Sunset', floor: '#f6d7c3', grid: '#eec3a8', void: '#d99a7e', dark: '#5b3a3a', ink: '#3d2426', gun: '#c99a8a', wall: '#a8706a' },
  { id: 'forest', name: 'Forest', floor: '#cfe0c3', grid: '#bcd1ae', void: '#8fa882', dark: '#2f4a2c', ink: '#1f301d', gun: '#93a58a', wall: '#6a8462' },
  { id: 'ocean', name: 'Ocean', floor: '#cde6ef', grid: '#b5d6e2', void: '#86b3c4', dark: '#24485a', ink: '#142e3b', gun: '#8fb0bd', wall: '#5f8a9c' },
  { id: 'desert', name: 'Desert', floor: '#efe3c4', grid: '#e2d2a9', void: '#c8b483', dark: '#5e4b2b', ink: '#3c2f1a', gun: '#c2b088', wall: '#a28d60' },
  { id: 'mono', name: 'Greyscale', floor: '#e6e6e6', grid: '#d0d0d0', void: '#b0b0b0', dark: '#444444', ink: '#222222', gun: '#a0a0a0', wall: '#888888',
    colors: { 4: '#cfcfcf', 5: '#a9a9a9', 6: '#8c8c8c', 8: '#f5f5f5', 13: '#777777' } },
  { id: 'candy', name: 'Candy', floor: '#fde7f3', grid: '#f8d0e6', void: '#eab3d1', dark: '#7a3d63', ink: '#4f2340', gun: '#e0b0cc', wall: '#c98bb0',
    colors: { 4: '#ffd166', 5: '#ff9ec7', 6: '#a29bfe' } },
  { id: 'retro', name: 'Retro', floor: '#cdcdcd', grid: '#c0c0c0', void: '#b9b9b9', dark: '#555555', ink: '#444444', gun: '#999999', wall: '#999999',
    colors: { 0: '#00b2e1', 1: '#00e16e', 2: '#f14e54', 3: '#bf7ff5', 4: '#ffe869', 5: '#fc7677', 6: '#768dfc', 8: '#ffffff' } },
];
function applyTheme() {
  const th = THEMES.find(t => t.id === settings.theme) || THEMES[0];
  for (let i = 0; i < BASE_COLORS.length; i++) COLORS[i] = (th.colors && th.colors[i]) || BASE_COLORS[i];
  COLORS[7] = th.wall;
  ({ floor: FLOOR, grid: GRID, void: VOID, dark: DARK, ink: INK, gun: GUN } = th);
  JOIN = settings.sharp ? 'miter' : 'round';
  document.body.style.background = VOID;
  if (world && typeof buildMinimap === 'function') buildMinimap();
}

let cw = 0, ch = 0, dpr = 1, viewScale = 1;
let fps = 60, lastFrame = 0;

// ------------------------------------------------------------------ colour helpers
const shadeCache = new Map();
// (also what shade and lighten themselves return, "rgb(1,2,3)": a colour may be lightened first and shaded after)
function hexToRgb(h) { return h[0] === 'r' ? h.match(/\d+/g).map(Number) : [parseInt(h.slice(1, 3), 16), parseInt(h.slice(3, 5), 16), parseInt(h.slice(5, 7), 16)]; }
function shade(hex, f = 0.72) {
  const key = hex + f;
  let v = shadeCache.get(key);
  if (!v) {
    const [r, g, b] = hexToRgb(hex);
    v = `rgb(${Math.round(r * f)},${Math.round(g * f)},${Math.round(b * f)})`;
    shadeCache.set(key, v);
  }
  return v;
}
function lighten(hex, t) {
  const key = hex + 'L' + t;
  let v = shadeCache.get(key);
  if (!v) {
    const [r, g, b] = hexToRgb(hex);
    v = `rgb(${Math.round(r + (255 - r) * t)},${Math.round(g + (255 - g) * t)},${Math.round(b + (255 - b) * t)})`;
    shadeCache.set(key, v);
  }
  return v;
}
function hueHex(h) {
  h = ((Math.round(h / 10) * 10) % 360 + 360) % 360;
  const f = n => {
    const k = (n + h / 30) % 12, c = 0.62 - 0.36 * Math.max(-1, Math.min(k - 3, 9 - k, 1));
    return Math.round(c * 255).toString(16).padStart(2, '0');
  };
  return `#${f(0)}${f(8)}${f(4)}`;
}

function angDiff(a, b) {
  let d = (b - a) % TAU;
  if (d > Math.PI) d -= TAU;
  if (d < -Math.PI) d += TAU;
  return d;
}

// ------------------------------------------------------------------ drawing primitives
function poly(x, y, r, sides, a) {
  ctx.beginPath();
  for (let i = 0; i < sides; i++) {
    const t = a + (i * TAU) / sides;
    const px = x + Math.cos(t) * r, py = y + Math.sin(t) * r;
    if (i) ctx.lineTo(px, py); else ctx.moveTo(px, py);
  }
  ctx.closePath();
}
function star(x, y, r1, r2, points, a) {
  ctx.beginPath();
  for (let i = 0; i < points * 2; i++) {
    const t = a + (i * Math.PI) / points, r = i % 2 ? r2 : r1;
    const px = x + Math.cos(t) * r, py = y + Math.sin(t) * r;
    if (i) ctx.lineTo(px, py); else ctx.moveTo(px, py);
  }
  ctx.closePath();
}
// A trap drawn with curved sides between its three points (Settings: curvy traps).
function curvyTrap(x, y, r, a) {
  ctx.beginPath();
  for (let i = 0; i < 3; i++) {
    const t = a + (i * TAU) / 3, t2 = a + ((i + 1) * TAU) / 3, mid = (t + t2) / 2;
    const px = x + Math.cos(t) * r, py = y + Math.sin(t) * r;
    if (!i) ctx.moveTo(px, py);
    ctx.quadraticCurveTo(x + Math.cos(mid) * r * 0.15, y + Math.sin(mid) * r * 0.15, x + Math.cos(t2) * r, y + Math.sin(t2) * r);
  }
  ctx.closePath();
}
function rrect(x, y, w, h, r) {
  ctx.beginPath();
  if (ctx.roundRect) ctx.roundRect(x, y, w, h, r);
  else ctx.rect(x, y, w, h);
}
function fillStroke(fill, lw = OUT) {
  ctx.fillStyle = fill;
  ctx.fill();
  if (!settings.borders) return;  // (Settings: no outlines)
  ctx.lineWidth = lw;
  ctx.strokeStyle = shade(fill);
  ctx.stroke();
}
function label(text, x, y, size, align = 'center', color = '#fff') {
  ctx.font = `800 ${size}px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif`;
  ctx.textAlign = align;
  ctx.textBaseline = 'middle';
  ctx.lineJoin = 'round';
  ctx.lineWidth = Math.max(2, size / 4.5);
  ctx.strokeStyle = INK;
  ctx.strokeText(text, x, y);
  ctx.fillStyle = color;
  ctx.fillText(text, x, y);
}

function drawGun(g, r, lw) {
  const L = g[1] * r, h0 = (g[2] * r) / 2, h1 = h0 * g[3], oy = g[4] * r, type = g[5];
  if (type === 7) return;  // satellites come out of the body: no barrel
  ctx.save();
  ctx.rotate(g[0]);
  ctx.beginPath();
  if (type === 1 || type === 3 || type === 6) {  // trap / block / minion launcher: straight barrel with a flared mouth
    const m = L * 0.74, f = h0 * 1.7;
    ctx.moveTo(0, oy - h0); ctx.lineTo(m, oy - h0); ctx.lineTo(L, oy - f);
    ctx.lineTo(L, oy + f); ctx.lineTo(m, oy + h0); ctx.lineTo(0, oy + h0);
  } else {
    ctx.moveTo(0, oy - h0); ctx.lineTo(L, oy - h1); ctx.lineTo(L, oy + h1); ctx.lineTo(0, oy + h0);
  }
  ctx.closePath();
  fillStroke(g[7] ? lighten(EL[g[7]], 0.35) : GUN, lw);  // an elemental barrel wears its element's colour
  ctx.restore();
}

// Draws a tank of class `def` centred on the current origin. Used for the world and the upgrade icons.
// turA holds the world angle of each auto-turret; without it they point straight out from their mounts.
// Polygon bodies: class shape code -> [sides, radius factor]. 26-28 are the bosses' hexagon, heptagon and octagon. 21: round (no sides); its base and turrets reach that far.
const BODY = { 3: [3, 1.5], 4: [4, 1.24], 5: [5, 1.14], 9: [9, 1.05], 11: [11, 1.035], 21: [0, 1.48], 26: [6, 1.1], 27: [7, 1.075], 28: [8, 1.06] };
function drawCross(x, y, s, lw) {  // the mark of anything that heals
  ctx.beginPath();
  ctx.rect(x - s, y - s * 0.3, s * 2, s * 0.6);
  ctx.rect(x - s * 0.3, y - s, s * 0.6, s * 2);
  ctx.fillStyle = '#e5534b';
  ctx.fill();
  ctx.lineWidth = lw * 0.5;
  ctx.strokeStyle = '#8f2f2a';
  ctx.stroke();
}
const heals = guns => guns.some(g => g[6]);
function drawTank(def, r, angle, fill, now, lw = OUT, turA = null) {
  ctx.lineJoin = JOIN;
  const spin = now * 0.0012;
  if (def.shape === 20) { poly(0, 0, r * 1.3, 6, 0); fillStroke(DARK, lw); } else if (def.shape === 21) { poly(0, 0, r * 1.48, 8, angle + Math.PI / 8); fillStroke(DARK, lw); }  // (21: the base turns with the tank)
  else if (def.shape === 6) { poly(0, 0, r * 1.22, 6, spin); fillStroke(DARK, lw); }
  else if (def.shape === 7) { poly(0, 0, r * 1.4, 6, spin); fillStroke(DARK, lw); }
  else if (def.shape === 8) { poly(0, 0, r * 1.26, 6, spin); fillStroke(DARK, lw); poly(0, 0, r * 1.26, 6, -spin * 1.6); fillStroke(DARK, lw); }
  else if (def.shape === 12) { star(0, 0, r * 1.36, r * 1.02, 12, spin * 2); fillStroke(DARK, lw); }
  ctx.save();
  ctx.rotate(angle);
  for (const g of def.guns) drawGun(g, r, lw);
  ctx.restore();
  const body = BODY[def.shape];
  if (def.lk) drawLook(def.lk, { rx: 0, ry: 0, ra: angle }, r, now, fill, lw);  // the king of a gem, a jewel, a cube... looks like one
  else if (body && body[0]) poly(0, 0, r * body[1], body[0], angle + (body[0] === 4 ? Math.PI / 4 : 0));
  else { ctx.beginPath(); ctx.arc(0, 0, r, 0, TAU); }
  if (!def.lk) fillStroke(fill, lw);
  if (heals(def.guns)) drawCross(0, 0, r * 0.5, lw);
  if (!turA && def.guns.some(g => g[5] === 7)) {  // an icon (no turret angles: the upgrade boxes, the tree, the gallery): its satellites
    const n = def.guns.filter(g => g[5] === 7).length > 1 ? 6 : 4;
    for (let i = 0; i < n; i++) {
      const a = angle + spin * 1.5 + (i * TAU) / n, d = r * (n === 6 && i % 2 ? 2.6 : 1.9);
      ctx.beginPath();
      ctx.arc(Math.cos(a) * d, Math.sin(a) * d, r * 0.28, 0, TAU);
      fillStroke(fill, lw * 0.7);
    }
  }
  for (let k = 0; k < def.tur.length; k++) {
    const tu = def.tur[k], ma = angle + tu[0];
    const tx = Math.cos(ma) * tu[1] * r, ty = Math.sin(ma) * tu[1] * r, tr = r * tu[2];
    ctx.save();
    ctx.translate(tx, ty);
    ctx.rotate(turA && turA[k] !== undefined ? turA[k] : ma);
    for (const g of tu[3]) drawGun(g, tr, lw * 0.8);
    ctx.restore();
    ctx.beginPath();
    ctx.arc(tx, ty, tr, 0, TAU);
    fillStroke(GUN, lw * 0.8);
    if (heals(tu[3])) drawCross(tx, ty, tr * 0.55, lw);
  }
}

const LAYER = [4, 2, 1, 3, 0];  // tank, bullet, trap, drone, food -> draw order
const FOOD_R = { 0: 1, 3: 1.42, 4: 1.28, 5: 1.14, 6: 1.1, 7: 1.08, 8: 1.06, 9: 1.05 };

function drawEntity(e, now) {
  let alpha = 1, grow = 1;
  if (e.dying) {
    const k = (now - e.dying) / 140;
    alpha = 1 - k;
    grow = 1 + k * 0.35;
  } else if (now - e.born < 90) {
    alpha = (now - e.born) / 90;
  }
  if (e.flags & 1) alpha *= 0.55 + 0.3 * Math.sin(now * 0.02);
  if (e.kind === 0) alpha *= shownAlpha(e);
  if (alpha <= 0.01) return;
  ctx.globalAlpha = alpha;
  const r = e.rs * grow;
  let fill = COLORS[e.color] || '#999';
  if (e.flags & 4) fill = lighten(fill, 0.45);
  ctx.lineJoin = JOIN;
  if (e.kind === 0) {
    const def = defs[e.def];
    if (def) {
      ctx.save();
      ctx.translate(e.rx, e.ry);
      drawTank(def, r, e.ra, fill, now, OUT, e.tur);
      ctx.restore();
      if (e.flags & 16) {  // Siege: a dominator that cannot be hurt wears a ring
        ctx.beginPath();
        ctx.arc(e.rx, e.ry, r * 1.62, 0, TAU);
        ctx.setLineDash([14, 10]);
        ctx.lineDashOffset = -now * 0.02;
        ctx.lineWidth = OUT * 1.4;
        ctx.strokeStyle = lighten(COLORS[e.color] || '#999', 0.55);
        ctx.stroke();
        ctx.setLineDash([]);
      }
      if (def.ar && (e.flags & 8)) {  // a Bastion Dominator's ring: what is fired from outside it barely scratches it
        ctx.save();
        ctx.globalAlpha = 0.55;
        ctx.beginPath();
        ctx.arc(e.rx, e.ry, def.ar, 0, TAU);
        ctx.setLineDash([22, 16]);
        ctx.lineWidth = OUT * 1.2;
        ctx.strokeStyle = shade(COLORS[e.color] || '#999', 0.75);
        ctx.stroke();
        ctx.restore();
      }
    }
  } else if (e.kind === 1) {
    const sub = e.shape && e.shape < 200 ? world.subs[e.shape - 1] : null;
    if (sub) {  // a missile: draw the guns it carries
      ctx.save();
      ctx.translate(e.rx, e.ry);
      ctx.rotate(e.ra);
      for (const g of sub) drawGun(g, r, OUT * 0.8);
      ctx.restore();
    }
    ctx.beginPath();
    ctx.arc(e.rx, e.ry, r, 0, TAU);
    fillStroke(fill);
    if (e.shape > 200 && e.shape < 207) {  // an elemental shot: a core of its element's colour
      ctx.beginPath();
      ctx.arc(e.rx, e.ry, r * 0.5, 0, TAU);
      ctx.fillStyle = EL[e.shape - 200];
      ctx.fill();
    }
    if (e.shape === 255) {  // healing bullet: white cross
      ctx.beginPath();
      ctx.rect(e.rx - r * 0.6, e.ry - r * 0.2, r * 1.2, r * 0.4);
      ctx.rect(e.rx - r * 0.2, e.ry - r * 0.6, r * 0.4, r * 1.2);
      ctx.fillStyle = '#fff';
      ctx.fill();
    }
  } else if (e.kind === 2) {
    const toxic = (e.shape >> 4) === 15;  // a trap with a toxic cloud (Miasma, Toxin-Guard)
    const sides = e.shape & 15, sub = e.shape >> 4 && !toxic ? world.subs[(e.shape >> 4) - 1] : null;
    if (toxic) {
      const a = ctx.globalAlpha;
      ctx.globalAlpha = a * (0.16 + 0.06 * Math.sin(now * 0.004 + e.id));
      ctx.beginPath();
      ctx.arc(e.rx, e.ry, r + 105, 0, TAU);
      ctx.fillStyle = EL[1];
      ctx.fill();
      ctx.globalAlpha = a;
    }
    if (sides === 4) poly(e.rx, e.ry, r * 1.25, 4, (sub ? 0 : e.ra) + Math.PI / 4);
    else if (settings.traps === 'pointy') star(e.rx, e.ry, r * 1.5, r * 0.42, 3, e.ra);
    else if (settings.traps === 'curvy') curvyTrap(e.rx, e.ry, r * 1.35, e.ra);
    else star(e.rx, e.ry, r * 1.35, r * 0.6, 3, e.ra);
    fillStroke(fill);
    if (sub) {  // a pillbox: a block with a little turret on top
      ctx.save();
      ctx.translate(e.rx, e.ry);
      ctx.rotate(e.ra);
      for (const g of sub) drawGun(g, r * 0.55, OUT * 0.7);
      ctx.restore();
      ctx.beginPath();
      ctx.arc(e.rx, e.ry, r * 0.55, 0, TAU);
      fillStroke(GUN, OUT * 0.7);
    }
  } else if (e.kind === 3) {
    const base = e.shape & 15, el = e.shape >> 4;  // an elemental drone carries its effect in the top bits
    if (base === 1) {  // minion: a small tank
      ctx.save();
      ctx.translate(e.rx, e.ry);
      ctx.rotate(e.ra);
      drawGun(MINION_GUN, r, OUT * 0.8);
      ctx.restore();
      ctx.beginPath();
      ctx.arc(e.rx, e.ry, r, 0, TAU);
      fillStroke(fill);
    } else {
      if (base === 4) poly(e.rx, e.ry, r * 1.25, 4, e.ra + Math.PI / 4);
      else if (base === 5) poly(e.rx, e.ry, r * 1.18, 5, e.ra);
      else if (base === 6) { ctx.beginPath(); ctx.arc(e.rx, e.ry, r, 0, TAU); }
      else poly(e.rx, e.ry, r * 1.4, 3, e.ra);
      fillStroke(fill);
      if (el > 0 && el < 7) {
        ctx.beginPath();
        ctx.arc(e.rx, e.ry, r * 0.42, 0, TAU);
        ctx.fillStyle = EL[el];
        ctx.fill();
      }
      if (base === 2) {  // armed drone
        ctx.beginPath();
        ctx.arc(e.rx, e.ry, r * 0.42, 0, TAU);
        fillStroke(GUN, OUT * 0.7);
      }
    }
  } else {
    drawPolygon(e, r, now, fill, alpha);
  }
  ctx.globalAlpha = 1;
}

// A polygon. The shape byte carries its kind (bits 0-2), its size (bits 3-4; the server already
// sent the matching radius) and whether it is a crasher (bit 5); a mutation arrives as its colour.
// The kind of polygon: bits 0-2 of the shape byte, and bits 6-7 above them (protocol 12).
const foodType = shape => (shape & 7) | ((shape >> 6) << 3);
function drawPolygon(e, r, now, fill, alpha) {
  const type = foodType(e.shape), crasher = (e.shape & 32) !== 0, mut = e.color;
  const sides = crasher ? 3 : world.foods[type] ? world.foods[type].s : 4;
  const look = crasher || !world.foods[type] ? 0 : world.foods[type].d || 0;  // gems, jewels, cubes, tesseracts, presents
  if (mut === C_SHADOW && e.hp > 0.995 && !(e.flags & 4)) {  // shadow polygons drift in and out of sight until something hits them
    const k = Math.sin(now * 0.0011 + e.id * 1.7);
    ctx.globalAlpha = alpha * Math.max(0.04, Math.min(1, 0.5 + k * 0.9));
  }
  if (mut === C_RAINBOW) {
    fill = hueHex(now * 0.09 + e.id * 47);
    if (e.flags & 4) fill = lighten(fill, 0.45);
  }
  if (settings.effects && (mut === C_SHINY || mut === C_LEGENDARY || mut === C_RAINBOW || mut === C_TRANS || mut === C_POLY || look === 1 || look === 2)) {  // a soft glow marks a rare find
    const a = ctx.globalAlpha;
    ctx.globalAlpha = a * (0.22 + 0.1 * Math.sin(now * 0.005 + e.id));
    ctx.beginPath();
    ctx.arc(e.rx, e.ry, r * 1.75 + 5, 0, TAU);
    ctx.fillStyle = mut === C_TRANS ? '#ffffff' : lighten(fill, 0.35);
    ctx.fill();
    ctx.globalAlpha = a;
  }
  if (mut === C_POLY) { drawSolid(SOLIDS[SOLID_OF[type] || 'cube'], e.rx, e.ry, r * 1.3, now * 0.0007 + e.id, e.flags & 4); return; }
  if (look) { drawLook(look, e, r, now, fill); return; }
  const path = () => {
    if (sides === 0) { ctx.beginPath(); ctx.arc(e.rx, e.ry, r, 0, TAU); }
    else poly(e.rx, e.ry, r * (FOOD_R[sides] || 1.15), sides, e.ra);
  };
  path();
  if (mut === C_TRANS) {  // five stripes clipped to the polygon
    const stripes = ['#5bcefa', '#f5a9b8', '#ffffff', '#f5a9b8', '#5bcefa'], R = r * (sides === 3 ? 1.1 : FOOD_R[sides] || 1);
    ctx.save();
    ctx.clip();
    for (let i = 0; i < 5; i++) {
      ctx.fillStyle = e.flags & 4 ? lighten(stripes[i], 0.45) : stripes[i];
      ctx.fillRect(e.rx - R, e.ry - R + (i * 2 * R) / 5, 2 * R, (2 * R) / 5 + 1);
    }
    ctx.restore();
    path();
    ctx.lineWidth = OUT;
    ctx.strokeStyle = shade('#f5a9b8');
    ctx.stroke();
  } else {
    fillStroke(fill);
  }
}

// The curiosities among the polygons (FoodDef::look): 1 gem, 2 jewel, 3 cube, 4 tesseract, 5 present.
function drawLook(look, e, r, now, fill, lw = OUT) {
  const x = e.rx, y = e.ry, a = e.ra;
  if (look === 1) {  // a gem: a diamond with a lighter facet
    poly(x, y, r * 1.35, 4, a);
    fillStroke(fill, lw);
    poly(x, y, r * 0.62, 4, a);
    ctx.fillStyle = lighten(fill, 0.45);
    ctx.fill();
  } else if (look === 2) {  // a jewel: a cut hexagon, its table and its facets
    poly(x, y, r * 1.2, 6, a);
    fillStroke(fill, lw);
    poly(x, y, r * 0.6, 6, a);
    ctx.fillStyle = lighten(fill, 0.4);
    ctx.fill();
    if (settings.borders) {
      ctx.beginPath();
      for (let i = 0; i < 6; i++) {
        const t = a + (i * TAU) / 6;
        ctx.moveTo(x + Math.cos(t) * r * 0.6, y + Math.sin(t) * r * 0.6);
        ctx.lineTo(x + Math.cos(t) * r * 1.2, y + Math.sin(t) * r * 1.2);
      }
      ctx.lineWidth = lw * 0.5;
      ctx.strokeStyle = shade(fill);
      ctx.stroke();
    }
  } else if (look === 3) {  // a cube seen from a corner: three faces, lit from above
    const k = r * 1.25;
    const pts = [0, 1, 2, 3, 4, 5].map(i => [x + Math.cos(a + (i * TAU) / 6) * k, y + Math.sin(a + (i * TAU) / 6) * k]);
    const face = (i, j, f) => {
      ctx.beginPath();
      ctx.moveTo(x, y); ctx.lineTo(...pts[i]); ctx.lineTo(...pts[(i + 1) % 6]); ctx.lineTo(...pts[j]);
      ctx.closePath();
      fillStroke(f, lw);
    };
    face(0, 2, fill);
    face(2, 4, shade(fill, 0.82));
    face(4, 0, lighten(fill, 0.25));
  } else if (look === 4) {  // a tesseract: two squares turning opposite ways, their corners joined
    const outer = [], inner = [];
    for (let i = 0; i < 4; i++) {
      const t = a + (i * TAU) / 4 + Math.PI / 4, t2 = -a * 1.6 + (i * TAU) / 4 + Math.PI / 4;
      outer.push([x + Math.cos(t) * r * 1.3, y + Math.sin(t) * r * 1.3]);
      inner.push([x + Math.cos(t2) * r * 0.62, y + Math.sin(t2) * r * 0.62]);
    }
    poly(x, y, r * 1.3, 4, a + Math.PI / 4);
    fillStroke(fill, lw);
    ctx.beginPath();
    for (let i = 0; i < 4; i++) { ctx.moveTo(...outer[i]); ctx.lineTo(...inner[i]); }
    inner.forEach((q, i) => (i ? ctx.lineTo(q[0], q[1]) : ctx.moveTo(q[0], q[1])));
    ctx.closePath();
    ctx.lineWidth = lw * 0.7;
    ctx.strokeStyle = lighten(fill, 0.55);
    ctx.stroke();
  } else {  // a present: a box with a ribbon round it
    poly(x, y, r * 1.28, 4, a + Math.PI / 4);
    fillStroke(fill, lw);
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(a);
    ctx.fillStyle = '#f2c94c';
    ctx.fillRect(-r * 0.9, -r * 0.16, r * 1.8, r * 0.32);
    ctx.fillRect(-r * 0.16, -r * 0.9, r * 0.32, r * 1.8);
    ctx.beginPath();
    ctx.arc(-r * 0.22, -r * 0.22, r * 0.2, 0, TAU);
    ctx.arc(r * 0.22, -r * 0.22, r * 0.2, 0, TAU);
    ctx.fill();
    ctx.restore();
  }
}

// Platonic solids, the rarest mutation: a real 3D wireframe, turning slowly. Vertices are scaled
// to a unit sphere and the edges are found by joining each vertex to its nearest neighbours.
function makeSolid(verts) {
  const n = Math.hypot(...verts[0]);
  verts = verts.map(v => v.map(c => c / n));
  let min = Infinity;
  const d = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
  for (let i = 0; i < verts.length; i++) for (let j = i + 1; j < verts.length; j++) min = Math.min(min, d(verts[i], verts[j]));
  const edges = [];
  for (let i = 0; i < verts.length; i++) for (let j = i + 1; j < verts.length; j++) if (d(verts[i], verts[j]) < min * 1.01) edges.push([i, j]);
  return { verts, edges };
}
const signs3 = f => { const o = []; for (const a of [-1, 1]) for (const b of [-1, 1]) for (const c of [-1, 1]) o.push(f(a, b, c)); return o; };
const cyc = (a, b, c) => [[a, b, c], [c, a, b], [b, c, a]];
const PHI = (1 + Math.sqrt(5)) / 2;
const uniq = list => [...new Map(list.map(v => [v.map(c => c.toFixed(4)).join(), v])).values()];
const SOLIDS = {
  tetra: makeSolid([[1, 1, 1], [1, -1, -1], [-1, 1, -1], [-1, -1, 1]]),
  cube: makeSolid(signs3((a, b, c) => [a, b, c])),
  octa: makeSolid(uniq(signs3((a) => cyc(a, 0, 0)).flat())),
  dodeca: makeSolid(uniq([...signs3((a, b, c) => [a, b, c]), ...signs3((a, b) => cyc(0, a / PHI, b * PHI)).flat()])),
  icosa: makeSolid(uniq(signs3((a, b) => cyc(0, a, b * PHI)).flat())),
};
const SOLID_OF = ['octa', 'cube', 'tetra', 'dodeca', 'icosa', 'dodeca', 'icosa', 'icosa', 'octa', 'icosa', 'cube', 'cube', 'cube'];  // by polygon kind (egg, square ... present)
function drawSolid(solid, x, y, r, t, flash) {
  const ca = Math.cos(t), sa = Math.sin(t), cb = Math.cos(t * 0.71 + 1), sb = Math.sin(t * 0.71 + 1);
  const pts = solid.verts.map(([vx, vy, vz]) => {
    const x1 = vx * ca + vz * sa, z1 = vz * ca - vx * sa;  // turn about the vertical axis...
    const y2 = vy * cb - z1 * sb, z2 = z1 * cb + vy * sb;  // ...then tilt
    return [x + x1 * r, y + y2 * r, z2];
  });
  // silhouette: the convex hull of the projected corners
  const sorted = pts.map(q => q).sort((p, q) => p[0] - q[0] || p[1] - q[1]);
  const cross = (o, a, b) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const hull = [];
  for (const pass of [sorted, sorted.slice().reverse()]) {
    const start = hull.length;
    for (const q of pass) {
      while (hull.length - start >= 2 && cross(hull[hull.length - 2], hull[hull.length - 1], q) <= 0) hull.pop();
      hull.push(q);
    }
    hull.pop();
  }
  ctx.beginPath();
  hull.forEach((q, i) => (i ? ctx.lineTo(q[0], q[1]) : ctx.moveTo(q[0], q[1])));
  ctx.closePath();
  ctx.lineJoin = JOIN;
  fillStroke(flash ? '#ffffff' : COLORS[C_POLY]);
  const base = ctx.globalAlpha;
  for (const [i, j] of solid.edges) {  // edges at the back are fainter than those facing us
    const front = pts[i][2] + pts[j][2] > 0;
    ctx.globalAlpha = base * (front ? 0.95 : 0.3);
    ctx.beginPath();
    ctx.moveTo(pts[i][0], pts[i][1]);
    ctx.lineTo(pts[j][0], pts[j][1]);
    ctx.lineWidth = front ? OUT * 0.75 : OUT * 0.5;
    ctx.strokeStyle = shade(COLORS[C_POLY], 0.55);
    ctx.stroke();
  }
  ctx.globalAlpha = base;
}

// Status effects on an entity: Poison purple-green bubbles with the stack count, Burn orange
// embers, Frost a cyan ring, Shock yellow sparks, Acid a lime haze, Leech a crimson tether back to
// the tank that holds it. On a hidden tank they still show, faintly.
function drawStatus(e, now) {
  const st = e.st, r = e.rs, x = e.rx, y = e.ry;
  ctx.save();
  ctx.globalAlpha = e.kind === 0 ? Math.max(0.35, shownAlpha(e)) : 0.9;
  const t = now * 0.001, seed = e.id * 1.37;
  if (st & 16) {  // Acid: a haze
    ctx.globalAlpha *= 0.32 + 0.08 * Math.sin(t * 5 + seed);
    ctx.beginPath();
    ctx.arc(x, y, r * 1.45, 0, TAU);
    ctx.fillStyle = EL[5];
    ctx.fill();
    ctx.globalAlpha = e.kind === 0 ? Math.max(0.35, shownAlpha(e)) : 0.9;
  }
  if (st & 4) {  // Frost: a ring with frost marks
    ctx.beginPath();
    ctx.arc(x, y, r * 1.3, 0, TAU);
    ctx.lineWidth = OUT * 1.1;
    ctx.strokeStyle = EL[3];
    ctx.stroke();
    for (let k = 0; k < 6; k++) {
      const a = k * TAU / 6 + t * 0.4;
      ctx.beginPath();
      ctx.moveTo(x + Math.cos(a) * r * 1.18, y + Math.sin(a) * r * 1.18);
      ctx.lineTo(x + Math.cos(a) * r * 1.45, y + Math.sin(a) * r * 1.45);
      ctx.strokeStyle = EL2[3];
      ctx.lineWidth = OUT * 0.7;
      ctx.stroke();
    }
  }
  if (st & 1) {  // Poison: bubbles rising
    for (let k = 0; k < 5; k++) {
      const p = (t * 0.6 + k / 5 + seed) % 1, a = seed + k * 2.1;
      ctx.beginPath();
      ctx.arc(x + Math.cos(a) * r * 0.8, y + r * 0.6 - p * r * 1.8, r * (0.1 + 0.06 * (k % 2)) * (1 - p * 0.5), 0, TAU);
      ctx.fillStyle = k % 2 ? EL[1] : EL2[1];
      ctx.fill();
    }
  }
  if (st & 2) {  // Burn: embers
    for (let k = 0; k < 6; k++) {
      const p = (t * 1.1 + k / 6 + seed) % 1, a = seed * 3 + k * 1.05 + Math.sin(t * 3 + k);
      ctx.globalAlpha = (e.kind === 0 ? Math.max(0.35, shownAlpha(e)) : 0.9) * (1 - p);
      ctx.beginPath();
      ctx.arc(x + Math.cos(a) * r * 0.9, y - p * r * 1.4 + Math.sin(a) * r * 0.4, r * 0.09 + 1.5, 0, TAU);
      ctx.fillStyle = k % 2 ? EL[2] : EL2[2];
      ctx.fill();
    }
    ctx.globalAlpha = e.kind === 0 ? Math.max(0.35, shownAlpha(e)) : 0.9;
  }
  if (st & 8) {  // Shock: sparks
    ctx.strokeStyle = EL[4];
    ctx.lineWidth = OUT * 0.8;
    for (let k = 0; k < 3; k++) {
      const a = Math.floor(now / 70) * 1.7 + k * 2.1 + seed;
      ctx.beginPath();
      let px = x + Math.cos(a) * r * 0.7, py = y + Math.sin(a) * r * 0.7;
      ctx.moveTo(px, py);
      for (let j = 1; j <= 3; j++) {
        const rr = r * (0.7 + j * 0.25), aa = a + (j % 2 ? 0.25 : -0.25);
        px = x + Math.cos(aa) * rr; py = y + Math.sin(aa) * rr;
        ctx.lineTo(px, py);
      }
      ctx.stroke();
    }
  }
  if ((st & 32) && e.tether) {  // Leech: the tether
    const h = ents.get(e.tether);
    if (h && !h.dying) {
      ctx.beginPath();
      ctx.moveTo(h.rx, h.ry);
      ctx.lineTo(x, y);
      ctx.setLineDash([10, 8]);
      ctx.lineDashOffset = now * 0.04;
      ctx.lineWidth = OUT * 1.2;
      ctx.strokeStyle = EL[6];
      ctx.stroke();
      ctx.setLineDash([]);
      ctx.beginPath();
      ctx.arc(x, y, r * 0.35, 0, TAU);
      ctx.fillStyle = EL2[6];
      ctx.fill();
    }
  }
  if ((st & 1) && e.kind === 0) {  // Poison's stacks
    const n = ((st >> 6) & 3) + 1;
    ctx.globalAlpha = 1;
    ctx.beginPath();
    ctx.arc(x + r * 0.95, y - r * 0.95, 9, 0, TAU);
    ctx.fillStyle = EL[1];
    ctx.fill();
    label(String(n), x + r * 0.95, y - r * 0.95 + 0.5, 11);
  }
  ctx.restore();
}

const MINION_GUN = [0, 1.7, 0.8, 1, 0, 0];
// Invisible classes stay faintly visible to themselves and their team.
function shownAlpha(e) {
  const a = e.alpha === undefined ? 1 : e.alpha;
  return e.id === me.id || (world.teams && e.color === myColor) ? Math.max(a, 0.35) : a;
}

function drawOverhead(e) {
  if (e.dying) return;
  const isTank = e.kind === 0;
  if (isTank && shownAlpha(e) < 0.5) return;
  if (settings.showHealth && (e.hp < 0.995 || (isTank && e.sh < 0.995 && !(e.flags & 2)))) {
    const w = Math.max(e.rs * 1.9, 26), h = 5.5, x = e.rx - w / 2, y = e.ry + e.rs + 10;
    const shield = isTank && !(e.flags & 2), apart = settings.sepBars && shield;  // (Settings: the shield in a bar of its own)
    ctx.fillStyle = DARK;
    rrect(x - 2, y - 2, w + 4, h + 4, 4);
    ctx.fill();
    ctx.fillStyle = settings.colorBars ? lighten(COLORS[e.color] || '#7fd97a', 0.15) : '#7fd97a';  // (Settings: the tank's own colour)
    ctx.fillRect(x, y, w * e.hp, h);
    if (apart) {
      ctx.fillStyle = DARK;
      rrect(x - 2, y + h + 3, w + 4, 7, 3.5);
      ctx.fill();
      ctx.fillStyle = '#9ad8ff';
      ctx.fillRect(x, y + h + 5, w * e.sh, 3);
    } else if (shield && e.sh > 0) {
      ctx.fillStyle = '#9ad8ff';
      ctx.fillRect(x, y, w * e.sh, 2.2);
    }
  }
  if (isTank && e.id !== me.id && !(e.flags & 8) && (settings.showNames || settings.showScores)) {
    const fs = Math.max(11 / viewScale, e.rs * 0.62);
    const cls = defs[e.def] ? defs[e.def].n : '';
    const reach = e.rs * ((BODY[defs[e.def] && defs[e.def].shape] || [0, 1])[1]);  // polygon bodies stick out past their radius
    const crown = board.lead && board.lead[2] === e.id ? '♛ ' : '';  // the leader: there is a bounty on this tank
    if (settings.showNames) label(crown + e.name, e.rx, e.ry - reach - fs * 1.55, fs, 'center', crown ? '#f2c94c' : '#fff');
    if (!settings.showScores) { /* (Settings: no scores over tanks) */ }
    else if (e.score > 0) label(fmt(e.score), e.rx, e.ry - reach - fs * 0.6, fs * 0.6);
    else if ((e.flags & 2) && cls && cls !== e.name) label(cls, e.rx, e.ry - reach - fs * 0.6, fs * 0.6, 'center', '#f2c94c');  // "Vexa" / "Elite Gunner"
  }
  const say = isTank && chatOn ? bubbles.get(e.id) : null;
  if (say) {  // what the player has just said, in a bubble above the name
    const age = performance.now() - say.t;
    if (age > BUBBLE_MS) { bubbles.delete(e.id); return; }
    const fs = 12.5 / viewScale, pad = fs * 0.7;
    const reach = e.rs * ((BODY[defs[e.def] && defs[e.def].shape] || [0, 1])[1]);
    const nameFs = Math.max(11 / viewScale, e.rs * 0.62);
    ctx.font = `800 ${fs}px Nunito, Ubuntu, "Segoe UI", system-ui, sans-serif`;
    const text = fitText(say.text, 330 / viewScale);
    const w = ctx.measureText(text).width + pad * 2, h = fs * 1.9;
    const x = e.rx - w / 2, y = e.ry - reach - (e.id === me.id ? fs * 0.9 : nameFs * 2.3) - h;
    ctx.globalAlpha = Math.min(1, (BUBBLE_MS - age) / 500) * Math.min(1, shownAlpha(e));
    ctx.fillStyle = '#fff';
    ctx.strokeStyle = INK;
    ctx.lineWidth = 2.2 / viewScale;
    rrect(x, y, w, h, h / 2);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = INK;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(text, e.rx, y + h / 2 + fs * 0.05);
    ctx.globalAlpha = 1;
  }
}
const BUBBLE_MS = 6000, CHAT_MS = 16000;
// Shorten a line with an ellipsis until it fits (the font must already be set on ctx).
function fitText(text, maxW) {
  if (ctx.measureText(text).width <= maxW) return text;
  let lo = 0, hi = text.length;
  while (lo < hi) {
    const mid = (lo + hi + 1) >> 1;
    if (ctx.measureText(text.slice(0, mid) + '…').width <= maxW) lo = mid;
    else hi = mid - 1;
  }
  if (lo > 0 && /[\uD800-\uDBFF]/.test(text[lo - 1])) lo--;  // (not through the middle of an emoji)
  return text.slice(0, lo) + '…';
}

// ------------------------------------------------------------------ frame
function resize() {
  // Settings: low resolution draws fewer pixels (phones, Chromebooks); full goes up to the screen's own
  const res = settings.resolution;
  dpr = res === 'low' ? Math.min(window.devicePixelRatio || 1, 2) * 0.55 : Math.min(window.devicePixelRatio || 1, res === 'full' ? 3 : 2);
  cw = window.innerWidth;
  ch = window.innerHeight;
  canvas.width = Math.round(cw * dpr);
  canvas.height = Math.round(ch * dpr);
  canvas.style.width = cw + 'px';  // (100vh is taller than what a phone shows under its address bar: the picture would be stretched, and taps would miss)
  canvas.style.height = ch + 'px';
}

function frame(now) {
  requestAnimationFrame(frame);
  if (lastFrame) fps += (1000 / Math.max(1, now - lastFrame) - fps) * 0.05;
  lastFrame = now;
  uiHits = [];

  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.globalAlpha = 1;
  ctx.fillStyle = VOID;
  ctx.fillRect(0, 0, cw, ch);
  if (!world) {
    label('Connecting…', cw / 2, ch / 2, 22);
    return;
  }

  // Ease everything from its previous drawn position to the latest server position (Settings: smooth
  // movement; without it, things are drawn where the latest update put them).
  const span = updGap * 1.15;
  // Clamp at 0: a frame can carry a timestamp slightly older than the update it follows, and
  // extrapolating backwards from that would make positions and sizes drift.
  const ck = settings.smooth ? Math.max(0, Math.min(1, (now - cam.t0) / span)) : 1;
  cam.rx = cam.px + (cam.x - cam.px) * ck;
  cam.ry = cam.py + (cam.y - cam.py) * ck;
  // Our own tank: where it is about to be, from our own keys (Settings: predict my movement).
  const own = me.alive && state === 'play' ? ents.get(me.id) : null;
  if (own && !own.dying) {
    const ok = Math.max(0, Math.min(1, (now - own.t0) / span)), srvX = own.px + (own.x - own.px) * (settings.smooth ? ok : 1), srvY = own.py + (own.y - own.py) * (settings.smooth ? ok : 1);
    const camOffX = cam.rx - srvX, camOffY = cam.ry - srvY;  // (zoom slides the view away from the tank)
    const p = predictOwn(srvX, srvY, now);
    cam.rx = p.x + camOffX;
    cam.ry = p.y + camOffY;
  } else {
    pred.on = false;
  }
  // Settings: smooth camera, which follows a little behind.
  if (settings.smoothCam && camView.on && Math.hypot(cam.rx - camView.x, cam.ry - camView.y) < 700) {
    const k = 1 - Math.pow(0.82, Math.max(0, Math.min(4, (now - camView.t) / 16.7)));
    camView.x += (cam.rx - camView.x) * k;
    camView.y += (cam.ry - camView.y) * k;
    cam.rx = camView.x;
    cam.ry = camView.y;
  } else {
    camView.x = cam.rx;
    camView.y = cam.ry;
  }
  camView.on = true;
  camView.t = now;
  cam.rfov += (cam.fov - cam.rfov) * 0.06;
  viewScale = Math.max(cw / cam.rfov, ch / (cam.rfov * 0.5625));
  const s = viewScale;
  ctx.setTransform(s * dpr, 0, 0, s * dpr, (cw / 2 - cam.rx * s) * dpr, (ch / 2 - cam.ry * s) * dpr);
  const vx0 = cam.rx - cw / 2 / s, vx1 = cam.rx + cw / 2 / s, vy0 = cam.ry - ch / 2 / s, vy1 = cam.ry + ch / 2 / s;

  ctx.fillStyle = FLOOR;
  ctx.fillRect(0, 0, world.w, world.h);
  ctx.globalAlpha = 0.3;
  for (const b of world.bases) {  // (Boss Rush: a sixth number is how far a corner's guns reach. That ground is shaded too, as far as the map goes)
    ctx.fillStyle = COLORS[b[4]];
    ctx.fillRect(b[0], b[1], b[2], b[3]);
    if (b[5]) { ctx.save(); ctx.beginPath(); ctx.rect(0, 0, world.w, world.h); ctx.clip(); ctx.beginPath(); ctx.arc(b[0] + b[2] / 2, b[1] + b[3] / 2, b[5], 0, TAU); ctx.fill(); ctx.restore(); }
  }
  for (let i = 0; i < world.doms.length; i++) {
    const c = board.doms[i] === undefined ? 9 : board.doms[i];
    ctx.fillStyle = COLORS[c];
    ctx.fillRect(world.doms[i][0] - 170, world.doms[i][1] - 170, 340, 340);
  }
  for (let i = 0; i < (world.sancts || []).length; i++) {  // Boss Rush: the ground around a living sanctuary
    ctx.fillStyle = COLORS[board.rush && board.rush.sancts[i] === 0 ? 9 : 0];  // yellow once it has fallen
    ctx.fillRect(world.sancts[i][0] - 200, world.sancts[i][1] - 200, 400, 400);
  }
  if (theHill()) {  // King of the Hill: the hill takes the colour of the team that holds it
    const o = board.koth ? board.koth.owner : 9;
    ctx.fillStyle = o === 255 ? '#ffffff' : COLORS[o] || COLORS[9];
    ctx.beginPath();
    ctx.arc(theHill()[0], theHill()[1], theHill()[2], 0, TAU);
    ctx.fill();
  }
  for (const st of world.stands || []) {  // Capture the Flag: where each flag stands, and where captures are made
    ctx.fillStyle = COLORS[st[2]];
    ctx.beginPath();
    ctx.arc(st[0], st[1], 70, 0, TAU);
    ctx.fill();
  }
  ctx.globalAlpha = 1;
  if (theHill()) {
    ctx.beginPath();
    ctx.arc(theHill()[0], theHill()[1], theHill()[2], 0, TAU);
    ctx.lineWidth = 5;
    ctx.strokeStyle = shade(COLORS[board.koth && board.koth.owner !== 255 ? board.koth.owner : 7] || COLORS[9]);
    ctx.stroke();
  }
  if (world.nest && settings.nestColor) {  // the pentagon nest (Settings: coloured nest)
    ctx.globalAlpha = 0.16;
    ctx.fillStyle = COLORS[6];
    ctx.beginPath();
    poly(world.nest[0], world.nest[1], world.nest[2], 5, -Math.PI / 2);
    ctx.fill();
    ctx.globalAlpha = 1;
  }
  drawGround(vx0, vy0, vx1, vy1, now);
  if (settings.grid) {  // (Settings: no grid, or a hexagonal one)
    ctx.beginPath();
    if (settings.hexGrid) {
      const R = 28, dx = R * Math.sqrt(3), dy = R * 1.5;
      for (let row = Math.floor(vy0 / dy) - 1, y = row * dy; y <= vy1 + dy; row++, y += dy)
        for (let x = Math.floor(vx0 / dx) * dx - dx + (row & 1 ? dx / 2 : 0); x <= vx1 + dx; x += dx)
          for (let i = 0; i < 3; i++) {  // three edges each, so every edge is drawn once
            const a = Math.PI / 6 + (i * Math.PI) / 3, b = a + Math.PI / 3;
            ctx.moveTo(x + Math.cos(a) * R, y + Math.sin(a) * R);
            ctx.lineTo(x + Math.cos(b) * R, y + Math.sin(b) * R);
          }
    } else {
      for (let x = Math.floor(vx0 / 40) * 40; x <= vx1; x += 40) { ctx.moveTo(x, vy0); ctx.lineTo(x, vy1); }
      for (let y = Math.floor(vy0 / 40) * 40; y <= vy1; y += 40) { ctx.moveTo(vx0, y); ctx.lineTo(vx1, y); }
    }
    ctx.lineWidth = 1.4;
    ctx.strokeStyle = GRID;
    ctx.stroke();
  }

  if (world.cols) {  // maze walls: stroke everything, then fill, so touching cells merge into one block
    const c = world.cell;
    const x0 = Math.max(0, Math.floor(vx0 / c)), x1 = Math.min(world.cols - 1, Math.floor(vx1 / c));
    const y0 = Math.max(0, Math.floor(vy0 / c)), y1 = Math.min(world.rows - 1, Math.floor(vy1 / c));
    ctx.beginPath();
    for (let y = y0; y <= y1; y++)
      for (let x = x0; x <= x1; x++)
        if (world.walls[y * world.cols + x] === '1') ctx.rect(x * c - 0.5, y * c - 0.5, c + 1, c + 1);
    ctx.lineJoin = JOIN;
    ctx.lineWidth = OUT * 2;
    ctx.strokeStyle = shade(COLORS[7]);
    ctx.stroke();
    ctx.fillStyle = COLORS[7];
    ctx.fill();
  }

  if (location.hash === '#gallery') { drawGallery(now); return; }

  // Battle Royale: everything outside the safe circle is tinted red. The server sends the circle
  // once a second, so the radius drawn eases towards it.
  const br = board.br;
  if (br && br.begun && br.r >= 0) {
    zoneR = zoneR < 0 ? br.r : zoneR + (br.r - zoneR) * 0.08;
    const r = Math.max(0, zoneR);
    for (const [x, y] of zoneCentres(br)) {  // (a portal version has one in each part, mirror images: each only counts in its own part)
      ctx.save();
      if (br.mirror) clipToPart(x, y, 0, 0, 1);
      ctx.beginPath();
      ctx.rect(vx0 - 10, vy0 - 10, vx1 - vx0 + 20, vy1 - vy0 + 20);
      ctx.moveTo(x + r, y);
      ctx.arc(x, y, r, 0, TAU, true);
      ctx.fillStyle = 'rgba(229, 83, 75, 0.2)';
      ctx.fill('evenodd');
      ctx.beginPath();
      ctx.arc(x, y, r, 0, TAU);
      ctx.lineWidth = 7;
      ctx.strokeStyle = COLORS[11];
      ctx.stroke();
      ctx.restore();
    }
  } else {
    zoneR = -1;
  }

  drawHoles(now);

  const list = [];
  for (const e of ents.values()) {
    if (e.dying && now - e.dying > 140) { ents.delete(e.id); continue; }
    const k = settings.smooth ? Math.max(0, Math.min(1, (now - e.t0) / span)) : 1;
    e.rx = e.px + (e.x - e.px) * k;
    e.ry = e.py + (e.y - e.py) * k;
    e.rs = e.ps + (e.size - e.ps) * k;
    e.ra = e.pa + angDiff(e.pa, e.a) * k;
    if (e === own && pred.on) { e.rx = pred.x; e.ry = pred.y; }  // (where our keys say it is: predictOwn)
    if (e.id === me.id && me.alive && state === 'play') {  // turn our own barrel instantly, without waiting for the server
      const seat = (e.flags & 2) !== 0;  // (a dominator or the Mothership: "reverse tank" does nothing there, and a Bastion's barrel turns slowly: it is drawn where the server has it)
      if (!(seat && defs[e.def] && defs[e.def].ar)) {
        e.ra = autospin ? spinAngle : touch.used ? touch.angle
          : Math.atan2(mouse.y - ch / 2 - (e.ry - cam.ry) * s, mouse.x - cw / 2 - (e.rx - cam.rx) * s);
        if (reverseTank && !seat) e.ra += Math.PI;
      }
      myColor = e.color;
    }
    list.push(e);
  }
  list.sort((a, b) => LAYER[a.kind] - LAYER[b.kind] || a.id - b.id);
  for (const e of list) drawEntity(e, now);
  for (const e of list) if (e.st && !e.dying) drawStatus(e, now);  // (kept even without Settings' glows: they are part of the game)
  if (board.ctf) {  // Capture the Flag: a flag rides on its carrier, lies where it was dropped or stands at home
    for (const f of board.ctf.flags) {
      const carrier = f[2] === 1 ? ents.get(f[3]) : null;
      if (carrier) drawFlag(carrier.rx + carrier.rs * 0.5, carrier.ry - carrier.rs * 0.6, 34, COLORS[f[4]]);
      else drawFlag(f[0], f[1], 44, COLORS[f[4]], f[2] === 2 ? 0.55 + 0.35 * Math.sin(now * 0.008) : 1);
    }
  }
  for (const e of list) if (e.kind === 0 || e.kind === 4) drawOverhead(e);

  // The HUD at the size chosen in Settings: drawn in a smaller or larger space, with every button
  // it makes, and the mouse it looks at, measured in that space.
  const u = settings.uiScale || 1, realW = cw, realH = ch, mx0 = mouse.x, my0 = mouse.y;
  ctx.setTransform(dpr * u, 0, 0, dpr * u, 0, 0);
  cw = realW / u; ch = realH / u; mouse.x = mx0 / u; mouse.y = my0 / u;
  try {
    if (state !== 'play' || !me.alive) devTree = false;  // (the class picker does not open again by itself on the next tank)
    drawHud(now);
    if ((freePick() ? devTree : held('tree')) && state === 'play' && me.alive) drawTree(now);
    else if (sand.list && state === 'play' && me.alive && world.sandbox) drawBossList(now);
    else sand.list = false;
  } finally {
    cw = realW; ch = realH; mouse.x = mx0; mouse.y = my0;
  }
  if (u !== 1) for (const h of uiHits) { h.x *= u; h.y *= u; h.w *= u; h.h *= u; }
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  if (settings.crosshair && state === 'play' && me.alive && !touch.used) drawCrosshair(mouse.x, mouse.y);
  canvas.style.cursor = settings.crosshair && state === 'play' && me.alive && !touch.used ? 'none' : '';
}

// Settings: a crosshair in place of the mouse pointer.
function drawCrosshair(x, y) {
  ctx.lineCap = 'round';
  for (const [w, c] of [[4.5, INK], [2, '#ffffff']]) {
    ctx.beginPath();
    ctx.arc(x, y, 9, 0, TAU);
    for (const [ax, ay] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) { ctx.moveTo(x + ax * 13, y + ay * 13); ctx.lineTo(x + ax * 20, y + ay * 20); }
    ctx.lineWidth = w;
    ctx.strokeStyle = c;
    ctx.stroke();
  }
  ctx.lineCap = 'butt';
}

// ------------------------------------------------------------------ movement prediction (Settings)
// The server moves our tank; we see where it was a moment ago (half the round trip, and the easing
// between updates). Prediction moves it on at once from our own keys, the way the server will, and
// leans back towards what the server says, so that a wrong guess (a wall, a shove, a slow) fades in a
// few frames. Shooting and everything else stays the server's: only where our own tank is drawn changes.
const pred = { on: false, x: 0, y: 0, vx: 0, vy: 0, t: 0 };
const camView = { on: false, x: 0, y: 0, t: 0 };
function moveKeys() {
  let mx = 0, my = 0;
  if (chatOpen || document.activeElement === $('name')) return [0, 0];
  if (touch.used && touch.move) {
    const m = touch.move, dx = m.x - m.sx, dy = m.y - m.sy, len = Math.hypot(dx, dy);
    if (len > 12) { mx = Math.abs(dx) > 0.38 * len ? Math.sign(dx) : 0; my = Math.abs(dy) > 0.38 * len ? Math.sign(dy) : 0; }
  } else {
    mx = (keys.KeyD || keys.ArrowRight ? 1 : 0) - (keys.KeyA || keys.ArrowLeft ? 1 : 0);
    my = (keys.KeyS || keys.ArrowDown ? 1 : 0) - (keys.KeyW || keys.ArrowUp ? 1 : 0);
  }
  const len = Math.hypot(mx, my);
  return len > 1 ? [mx / len, my / len] : [mx, my];
}
function predictOwn(srvX, srvY, now) {
  const def = defs[me.def];
  if (!settings.predict || !def || def.hid || !world) { pred.on = false; return { x: srvX, y: srvY }; }
  if (!pred.on || Math.hypot(pred.x - srvX, pred.y - srvY) > 300) {  // (a respawn, a wormhole, a teleport: start from the server's)
    Object.assign(pred, { on: true, x: srvX, y: srvY, vx: 0, vy: 0, t: now });
    return { x: srvX, y: srvY };
  }
  const steps = Math.max(0, Math.min(4, (now - pred.t) / (1000 / (world.tick || 30))));
  pred.t = now;
  // the server's numbers (Room::thinkTank): acceleration from the class, its level and its movement stat
  // (less for a flag carrier: me.push); then Room::integrate moves by the speed (less under Frost:
  // me.cover) and damps it by 0.9. Every tick the speed gains the acceleration before the tank moves,
  // so at full speed it covers ten times its acceleration a tick. Over `steps` ticks (not always a whole
  // number), with v the speed after the last damping and a the acceleration:
  //   distance = cover * (10 a steps + 10 (v - 9 a) (1 - 0.9^steps)),  v' = 0.9^steps v + 9 a (1 - 0.9^steps)
  const drive = def.eng ? 1 + 0.05 * me.skills[6] : 1 + 0.06 * me.skills[7];
  const accel = 0.55 * (def.sp || 1) * drive * (1 - 0.004 * (me.level - 1)) * (me.push > 0 ? me.push : 1);
  const cover = me.cover >= 0 ? me.cover : 1;
  const [mx, my] = moveKeys();
  const keep = Math.pow(0.9, steps), ax = mx * accel, ay = my * accel;
  pred.x += cover * (10 * ax * steps + 10 * (pred.vx - 9 * ax) * (1 - keep));
  pred.y += cover * (10 * ay * steps + 10 * (pred.vy - 9 * ay) * (1 - keep));
  pred.vx = pred.vx * keep + 9 * ax * (1 - keep);
  pred.vy = pred.vy * keep + 9 * ay * (1 - keep);
  // Lean back towards the server: by the time the server's position catches up (half the round trip
  // and the easing) the two should meet.
  const lag = Math.max(1, ((ping > 0 ? ping / 2 : 50) + updGap) / (1000 / (world.tick || 30)));
  const pull = 1 - Math.pow(1 - 1 / lag, steps);
  pred.x += (srvX - pred.x) * pull;
  pred.y += (srvY - pred.y) * pull;
  pred.x = Math.max(0, Math.min(world.w, pred.x));
  pred.y = Math.max(0, Math.min(world.h, pred.y));
  return { x: pred.x, y: pred.y };
}

// A flag on a pole, the foot of the pole at (x, y).
function drawFlag(x, y, s, color, alpha = 1) {
  ctx.globalAlpha = alpha;
  ctx.lineJoin = JOIN;
  ctx.beginPath();
  ctx.moveTo(x, y - s);
  ctx.lineTo(x + s * 0.75, y - s * 0.72);
  ctx.lineTo(x, y - s * 0.44);
  ctx.closePath();
  fillStroke(color, Math.max(1.5, s * 0.07));
  ctx.beginPath();
  ctx.moveTo(x, y);
  ctx.lineTo(x, y - s);
  ctx.lineWidth = Math.max(2, s * 0.1);
  ctx.lineCap = 'round';
  ctx.strokeStyle = INK;
  ctx.stroke();
  ctx.lineCap = 'butt';
  ctx.globalAlpha = 1;
}

// Developer aid: open /#gallery to preview every tank class (src/defs_tanks.cpp and src/defs_bosses.cpp).
function drawGallery(now) {
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.fillStyle = FLOOR;
  ctx.fillRect(0, 0, cw, ch);
  let cell = 104, cols = 1;
  for (; cell > 36; cell -= 2) {  // shrink the cells until every class fits on screen
    cols = Math.max(1, Math.floor(cw / (cell * 1.2)));
    if (Math.ceil(defs.length / cols) * cell <= ch) break;
  }
  const cellW = cw / cols;
  defs.forEach((d, i) => {
    const x = (i % cols + 0.5) * cellW, y = Math.floor(i / cols) * cell + cell * 0.45;
    ctx.save();
    ctx.translate(x, y);
    drawTank(d, cell * (d.shape === 20 || d.shape === 21 ? 0.2 : 0.155), -Math.PI / 2, COLORS[d.hid ? 10 : d.tier % 4], now, cell * 0.023);
    ctx.restore();
    label(d.n, x, y + cell * 0.43, Math.max(7, cell * 0.105));
  });
}

// Battle Royale: the middle of each safe circle (a portal version mirrors the top left one into every part).
function zoneCentres(br) {
  if (!br.mirror) return [[br.x, br.y]];
  return [[br.x, br.y], [world.w - br.x, br.y], [br.x, world.h - br.y], [world.w - br.x, world.h - br.y]];
}
// Draw only in the quarter of the map a point is in, and in what lies beyond that corner of the map (`k`: scale, from ox, oy).
function clipToPart(x, y, ox, oy, k) {
  const w = world.w / 2, h = world.h / 2, far = 20000;
  ctx.beginPath();
  ctx.rect(ox + (x > w ? w : w - far) * k, oy + (y > h ? h : h - far) * k, far * k, far * k);
  ctx.clip();
}
// King of the Hill: where the hill is (in a portal version it moves between the parts: the board says where).
function theHill() { return (board && board.hill) || world.hill; }

// ------------------------------------------------------------------ Assault's ground
// The fortress floor, Green's spawn round the sanctuary, and the doors (green bars while they are
// shut: Green drives through them, Blue cannot). The server sends the map's ground in init and again
// when a door opens.
const GROUND_TINT = { 1: 'rgba(95, 198, 106, 0.10)', 3: 'rgba(95, 198, 106, 0.22)' };
function drawGround(vx0, vy0, vx1, vy1, now) {
  const g = world.ground;
  if (!g) return;
  const c = world.cell;
  const x0 = Math.max(0, Math.floor(vx0 / c)), x1 = Math.min(world.cols - 1, Math.floor(vx1 / c));
  const y0 = Math.max(0, Math.floor(vy0 / c)), y1 = Math.min(world.rows - 1, Math.floor(vy1 / c));
  for (let y = y0; y <= y1; y++)
    for (let x = x0; x <= x1; x++) {
      const v = g[y * world.cols + x];
      if (GROUND_TINT[v]) { ctx.fillStyle = GROUND_TINT[v]; ctx.fillRect(x * c, y * c, c, c); }
      else if (v === '2') {  // a shut door
        ctx.fillStyle = 'rgba(95, 198, 106, ' + (0.45 + 0.12 * Math.sin(now * 0.004)) + ')';
        ctx.fillRect(x * c, y * c, c, c);
        ctx.strokeStyle = shade(COLORS[1]);
        ctx.lineWidth = 6;
        ctx.beginPath();
        for (let k = 1; k < 4; k++) { ctx.moveTo(x * c + (k * c) / 4, y * c); ctx.lineTo(x * c + (k * c) / 4, y * c + c); }
        ctx.stroke();
      }
    }
}

// ------------------------------------------------------------------ wormholes (Portal versions)
// The server says where each one is, which phase it is in (0 opening, 1 open, 2 closing), its
// colour (twins share one) and how long the phase has left, whenever any of that changes. Between
// messages the opening and closing are animated here.
const HOLE_COLORS = ['#a370ff', '#2fd1c5', '#ff6fb8', '#ffb340'];
const holes = new Map();  // id -> { x, y, phase, hue, twin, end (performance.now() when the phase ends) }
function updateHoles(list) {
  const now = performance.now(), seen = new Set();
  for (const w of list || []) {
    const [id, x, y, phase, hue, ms, twin] = w;
    seen.add(id);
    const h = holes.get(id);
    if (h && h.phase === phase) { h.end = now + ms; continue; }
    holes.set(id, { id, x, y, phase, hue, twin, end: now + ms });
  }
  for (const id of [...holes.keys()]) if (!seen.has(id)) holes.delete(id);
}
// 0..1: how far open a wormhole is right now.
function holeOpen(h, now) {
  const turn = ((world && world.wh && world.wh.turn) || 2) * 1000;
  if (h.phase === 1) return 1;
  const k = Math.max(0, Math.min(1, (h.end - now) / turn));
  return h.phase === 0 ? 1 - k : k;
}
function drawHoles(now) {
  if (!holes.size || !world.wh) return;
  const R = world.wh.r;
  for (const h of holes.values()) {
    const k = holeOpen(h, now);
    if (k <= 0.01) continue;
    const r = R * (0.25 + 0.75 * k), col = HOLE_COLORS[h.hue % 4], spin = now * 0.0025 * (h.hue % 2 ? -1 : 1);
    ctx.save();
    ctx.translate(h.x, h.y);
    // a soft glow (Settings: glows and swirls), the dark throat, then arms that swirl inwards
    if (settings.effects) {
      const glow = ctx.createRadialGradient(0, 0, r * 0.4, 0, 0, r * 1.9);
      glow.addColorStop(0, col);
      glow.addColorStop(1, 'rgba(0,0,0,0)');
      ctx.globalAlpha = 0.35 * k;
      ctx.fillStyle = glow;
      ctx.beginPath();
      ctx.arc(0, 0, r * 1.9, 0, TAU);
      ctx.fill();
    }
    ctx.globalAlpha = 0.92 * k;
    ctx.fillStyle = '#1b1530';
    ctx.beginPath();
    ctx.arc(0, 0, r, 0, TAU);
    ctx.fill();
    ctx.lineCap = 'round';
    for (let i = 0; i < (settings.effects ? 4 : 0); i++) {
      ctx.beginPath();
      for (let t = 0; t <= 1.001; t += 0.1) {
        const a = spin + (i * TAU) / 4 + t * 2.4, rr = r * (1 - 0.82 * t);
        if (t === 0) ctx.moveTo(Math.cos(a) * rr, Math.sin(a) * rr);
        else ctx.lineTo(Math.cos(a) * rr, Math.sin(a) * rr);
      }
      ctx.lineWidth = 5;
      ctx.strokeStyle = col;
      ctx.stroke();
    }
    ctx.globalAlpha = k;
    ctx.beginPath();
    ctx.arc(0, 0, r, 0, TAU);
    ctx.lineWidth = 6;
    ctx.setLineDash(h.phase === 1 ? [] : [14, 10]);  // dashed while it opens or closes: it cannot be used then
    ctx.strokeStyle = col;
    ctx.stroke();
    ctx.setLineDash([]);
    ctx.restore();
  }
  ctx.globalAlpha = 1;
}
