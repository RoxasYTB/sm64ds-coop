/* Room choice mock-up (1.3.8): the lobby's bottom screen, 256x192, drawn at 1x on
   an offscreen canvas, then scaled by whole pixels (nearest). PictoChat's layout
   ("Choose a Chat Room to join."), the lobby's look.
   Graphics: assets.js (extract_assets.py: ROM + a lab capture); wood: tools/button-gen
   (SMButton.render). Hash for captures:
   #view=btm|ds&z=4&sel=0&off=0&n=6&ph=0.25&cap=1&wave=0&title=CHOOSE%20A%20GAME */
{
  const A = window.ROOM_ASSETS;
  const $ = id => document.getElementById(id);
  const W = 256, H = 192, GAP = 10;               // DS screens; GAP: the hinge in the DS view
  const CHARS = ['mario', 'luigi', 'wario', 'yoshi'];
  const YOSHI = ['green', 'red', 'blue', 'yellow']; // the co-op's Yoshi by player slot: host green, then red, blue, yellow

  /* sample rooms: the host's DS profile name (first player), a colour, who plays whom (seat
     order), capless (Mario, Luigi and Wario's lost caps, file_flags 24..26), the antenna.
     The host plays at once (no screen on its side); a guest hovering a room sees on the top
     screen the room its beacon gives: the lobby's figures, taken in the lab (A.tops). */
  const ROOMS = [
    { name: 'SAM', color: '#FF7320', players: ['mario', 'luigi', 'wario', 'yoshi'], nocap: false, sig: 3 },
    { name: 'LEA', color: '#A4D539', players: ['yoshi', 'yoshi', 'yoshi', 'yoshi'], nocap: false, sig: 3 },
    { name: 'MAXIME', color: '#5A8CFF', players: ['luigi'], nocap: false, sig: 2 },
    { name: 'CHLOE', color: '#C060E0', players: ['mario', 'luigi', 'wario'], nocap: true, sig: 1 },
    { name: 'ALEXANDRE', color: '#E04848', players: ['mario', 'luigi'], nocap: false, sig: 2 },
    { name: 'NICO', color: '#F6A439', players: ['wario', 'luigi', 'yoshi'], nocap: true, sig: 0 },
    { name: 'EMMA', color: '#9AA0A8', players: ['yoshi', 'yoshi'], nocap: false, sig: 3 },
    { name: 'TOM', color: '#E8B060', players: ['luigi', 'wario', 'yoshi', 'mario'], nocap: false, sig: 2 },
  ];
  /* a room's top screen: its capture's name (M L W Y by seat, lower case capless) */
  const topKey = r => r.players.map(p => p === 'yoshi' ? 'Y' : r.nocap ? p[0] : p[0].toUpperCase()).join('-');

  const S = { view: 'btm', z: 3, sel: 0, off: 0, n: 4, ph: null, cap: false, wave: false, pulse: true, title: 'LOOKING FOR A GROUP...' };
  {
    const h = new URLSearchParams(location.hash.slice(1));
    if (h.has('view')) S.view = h.get('view') === 'ds' ? 'ds' : 'btm';
    if (h.has('z')) S.z = Math.max(1, Math.min(8, +h.get('z') | 0));
    if (h.has('sel')) { S.sel = +h.get('sel') | 0; S.had = true; }
    if (h.has('off')) S.off = +h.get('off') | 0;
    if (h.has('n')) S.n = Math.max(0, Math.min(ROOMS.length, +h.get('n') | 0));
    if (h.has('ph')) S.ph = +h.get('ph');
    if (h.has('wave')) S.wave = h.get('wave') === '1';
    if (h.has('pulse')) S.pulse = h.get('pulse') !== '0';
    if (h.has('title')) S.title = h.get('title');
    S.cap = h.get('cap') === '1';
  }
  if (S.cap) document.body.classList.add('capture');

  /* --- images --- */
  const IMG = {};
  const load = (k, src) => new Promise(ok => { const i = new Image(); i.onload = () => { IMG[k] = i; ok(); }; i.src = src; });
  const jobs = [load('top', A.top), load('parch', A.parch), load('f16', A.font16.img), load('f8', A.font8.img)];
  for (const [k, v] of Object.entries(A.tops || {})) jobs.push(load('top:' + k, v));
  for (const [k, v] of Object.entries(A.sprites)) jobs.push(load(k, v));

  const tinted = new Map();                       // the 1-bit message font in a colour
  function f8In(col) {
    if (tinted.has(col)) return tinted.get(col);
    const c = document.createElement('canvas'); c.width = IMG.f8.width; c.height = IMG.f8.height;
    const x = c.getContext('2d'); x.drawImage(IMG.f8, 0, 0); x.globalCompositeOperation = 'source-in'; x.fillStyle = col; x.fillRect(0, 0, c.width, c.height);
    tinted.set(col, c); return c;
  }
  function text8(ctx, s, x, y, col) {             // the lobby names' font: advance = width + 1
    const sheet = f8In(col), G = A.font8.glyphs;
    for (const ch of s.toUpperCase()) {
      if (ch === ' ') { x += A.font8.space; continue; }
      const g = G[ch]; if (!g) continue;
      ctx.drawImage(sheet, g[0], g[1], g[2], 16, x, y, g[2], 16); x += g[2] + 1;
    }
    return x;
  }
  const width8 = s => [...s.toUpperCase()].reduce((t, ch) => t + (ch === ' ' ? A.font8.space : A.font8.glyphs[ch] ? A.font8.glyphs[ch][2] + 1 : 0), 0) - 1;
  function text16(ctx, s, cx, y, t) {              // WAITING FOR FRIENDS...'s font: no gap, space 6
    const G = A.font16.glyphs, chars = [...s.toUpperCase()];
    const wd = chars.reduce((a, ch) => a + (ch === ' ' ? A.font16.space : G[ch] ? G[ch][1] : 0), 0);
    let x = Math.round(cx - wd / 2);
    chars.forEach((ch, k) => {
      if (ch === ' ') { x += A.font16.space; return; }
      const g = G[ch]; if (!g) return;
      const dy = S.wave ? Math.round(2 * Math.sin(t * 5 - k * .7)) : 0;
      ctx.drawImage(IMG.f16, (g[0] % 16) * 16, Math.floor(g[0] / 16) * 16, g[1], 16, x, y + dy, g[1], 16); x += g[1];
    });
  }
  function glyphBtn(ctx, which, x, y, col) {      // the message font's A / B button
    const [sx, sy, w, h] = A.font8[which];
    ctx.drawImage(f8In(col), sx, sy, w, h, x, y, w, h);
  }

  /* --- wood (button-gen), cached --- */
  const cache = new Map();
  function wood(opts) {
    const key = JSON.stringify(opts);
    if (cache.has(key)) return cache.get(key);
    const o = SMButton.render(opts);
    const c = document.createElement('canvas'); c.width = o.w; c.height = o.h;
    c.getContext('2d').putImageData(new ImageData(o.data, o.w, o.h), 0, 0);
    cache.set(key, c); return c;
  }
  const plank = (color, w, h, seed) => wood({ text: '', color, height: h, minWidth: w, maxWidth: w, variant: seed | 0 });
  // a vertical strip of veined wood w x h: a plank's middle rows, turned (the veins run along it)
  function strip(color, w, h, seed) {
    const key = 'strip' + color + w + 'x' + h + '/' + seed;
    if (cache.has(key)) return cache.get(key);
    const p = plank(color, h + 10, 40, seed), c = document.createElement('canvas'); c.width = w; c.height = h;
    const x = c.getContext('2d'); x.translate(w, 0); x.rotate(Math.PI / 2);
    x.drawImage(p, 5, 14, h, w, 0, 0, h, w);
    cache.set(key, c); return c;
  }

  /* --- PictoChat's layout, measured on its screen: title band 0..23, rooms in 4 rows
     of 32 from y 32, the room's letter in a square at the left, the name, a players box,
     the antenna; the choice: 4 corner brackets 4 px outside the row; Go back (B) at x 31,
     Join (A) at x 144, y 170. Wider rows here (x 4..239): the life icons; a scroll bar
     at the right when there are more than 4 rooms. --- */
  const L = { x: 4, y: 32, w: 240, h: 32, rows: 4, barX: 250 };   // 4 px inside past the antenna; the brackets end at 247, the bar 248..254
  const DARK = '#4a1c08', PAPER = '#d3cb9a', PAPER2 = '#e8dfb0', BROWN = A.font8.brown;
  const VS_RED = '#F66220';                       // the retail VS button's wood (title_menu_E, median)
  function engraved(ctx, s, x, y, light) { text8(ctx, s, x, y + 1, light); return text8(ctx, s, x, y, DARK); }
  function inset(ctx, x, y, w, h, fill) {         // a box let in: dark top/left, lit bottom/right
    ctx.fillStyle = fill; ctx.fillRect(x, y, w, h);
    ctx.fillStyle = BROWN; ctx.fillRect(x, y, w, 1); ctx.fillRect(x, y, 1, h);
    ctx.fillStyle = '#fff8dc'; ctx.fillRect(x, y + h - 1, w, 1); ctx.fillRect(x + w - 1, y, 1, h);
  }
  function brackets(ctx, x, y, w, h, t) {         // PictoChat's corner marks, in gold that pulses
    const s = S.ph !== null ? S.ph : t, k = .5 + .5 * Math.sin(s * Math.PI * 2);
    const gold = '#' + [255, 255 - 41 * k, 255 - 255 * k].map(v => Math.round(v).toString(16).padStart(2, '0')).join('');
    const P = new Set(), key = (a, b) => a + ',' + b;
    const corner = (cx, cy, sx, sy) => { for (let i = 0; i < 8; i++) for (let j = 0; j < 2; j++) { P.add(key(cx + sx * i, cy + sy * j)); P.add(key(cx + sx * j, cy + sy * i)); } };
    corner(x - 4, y - 4, 1, 1); corner(x + w + 3, y - 4, -1, 1); corner(x - 4, y + h + 3, 1, -1); corner(x + w + 3, y + h + 3, -1, -1);
    ctx.fillStyle = DARK;
    for (const p of P) { const [a, b] = p.split(',').map(Number); for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) if (!P.has(key(a + dx, b + dy))) ctx.fillRect(a + dx, b + dy, 1, 1); }
    ctx.fillStyle = gold;
    for (const p of P) { const [a, b] = p.split(',').map(Number); ctx.fillRect(a, b, 1, 1); }
  }
  const light = hex => { const n = parseInt(hex.slice(1), 16), c = [n >> 16, n >> 8 & 255, n & 255].map(v => Math.round(v + (255 - v) * .55)); return '#' + c.map(v => v.toString(16).padStart(2, '0')).join(''); };
  const lifeIcon = (p, slot) => IMG[p === 'yoshi' ? 'life_yoshi_' + YOSHI[slot & 3] : 'life_' + p];
  const LETTERS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ';

  // the 16x16 font in a room's colour: its five blue shades (light to dark) become the
  // colour's, the same steps (towards white, then black), on the DS's RGB555 grid
  const BLUES = ['e3e3fb', 'aaaafb', '8a8afb', '6169fb', '4149fb'], STEPS = [.72, .42, .18, -.08, -.34];
  const f16c = new Map();
  function f16In(hex) {
    if (f16c.has(hex)) return f16c.get(hex);
    const n = parseInt(hex.slice(1), 16), base = [n >> 16, n >> 8 & 255, n & 255];
    const q5 = v => Math.floor(Math.round(Math.max(0, Math.min(255, v)) * 31 / 255) * 255 / 31);
    const to = STEPS.map(t => base.map(v => q5(t > 0 ? v + (255 - v) * t : v * (1 + t))));
    const c = document.createElement('canvas'); c.width = IMG.f16.width; c.height = IMG.f16.height;
    const x = c.getContext('2d'); x.drawImage(IMG.f16, 0, 0);
    const im = x.getImageData(0, 0, c.width, c.height), d = im.data;
    for (let k = 0; k < d.length; k += 4) {
      if (!d[k + 3]) continue;
      const j = BLUES.indexOf([d[k], d[k + 1], d[k + 2]].map(v => v.toString(16).padStart(2, '0')).join(''));
      if (j >= 0) [d[k], d[k + 1], d[k + 2]] = to[j];
    }
    x.putImageData(im, 0, 0); f16c.set(hex, c); return c;
  }

  function drawRow(ctx, r, i, x, y) {
    // a row of the lobby names box's paper, the room's colour as a strip at its left
    inset(ctx, x, y, L.w, L.h, PAPER); ctx.fillStyle = BROWN; ctx.fillRect(x, y + L.h - 1, L.w, 1);
    ctx.fillStyle = r.color; ctx.fillRect(x + 1, y + 1, 4, L.h - 2);
    // the room's letter, as PictoChat's: A B C D (the title's font)
    inset(ctx, x + 8, y + 4, 24, 24, PAPER2);      // (3 px clear of the strip)
    const ch = LETTERS[i % 26], g = A.font16.glyphs[ch];
    ctx.drawImage(f16In(r.color), (g[0] % 16) * 16, Math.floor(g[0] / 16) * 16, g[1], 16, x + 8 + Math.round((24 - g[1]) / 2), y + 8, g[1], 16);
    // the host's name, small: the lobby names' font
    // (cut to what fits before the players box, 1 px clear: 56 px, 9 letters; 10 with I or L)
    let nm = r.name.slice(0, 10);
    while (nm && width8(nm) > 56) nm = nm.slice(0, -1);
    text8(ctx, nm, x + 35, y + 7, BROWN);
    // who plays whom: the HUD's life icons (a Yoshi in its player's colour), n/4
    const bx = x + 92, bw = 100;
    inset(ctx, bx, y + 3, bw, 26, PAPER2);
    // four slots of 24 px (a Yoshi's width), one per player, each icon centred in its own: the same
    // columns in every room, the same room around each head whoever plays
    const ims = r.players.map((p, j) => lifeIcon(p, j));
    const xs = ims.map((im, j) => bx + 2 + j * 24 + Math.floor((24 - im.width) / 2));
    for (let j = ims.length - 1; j >= 0; j--)     // the host at the left, in front
      ctx.drawImage(ims[j], xs[j], y + 4 + Math.round((24 - ims[j].height) / 2));
    const c = r.players.length + '/4';
    text8(ctx, c, x + 195, y + 6, BROWN);
    ctx.drawImage(IMG['signal' + r.sig], x + 219, y + 8);   // 5 px clear of the count, 4 px clear of the row's edge
  }
  function scrollBar(ctx, n) {                    // a dark veined groove, a thin wooden thumb
    const top = L.y, len = L.rows * L.h, x = L.barX;
    const track = strip('#6a3418', 3, len, 7);
    ctx.fillStyle = DARK; ctx.fillRect(x - 1, top - 1, 5, len + 2);
    ctx.drawImage(track, x, top);
    const th = Math.max(12, Math.round(len * L.rows / n)), ty = top + Math.round((len - th) * S.off / Math.max(1, n - L.rows));
    const thumb = strip('#E8B060', 5, th - 2, 3);
    ctx.fillStyle = DARK; ctx.fillRect(x - 2, ty, 7, th);
    ctx.drawImage(thumb, x - 1, ty + 1);
    ctx.fillStyle = 'rgba(255,248,220,.55)'; ctx.fillRect(x - 1, ty + 1, 1, th - 2);   // its lit edge
    S.bar = { x: x - 3, y: top, w: 9, h: len, th, ty };
  }
  function drawBottom(ctx, t) {
    for (let y = 0; y < H; y += 32) for (let x = 0; x < W; x += 32) ctx.drawImage(IMG.parch, x, y);
    text16(ctx, S.title, W / 2, 4, t);
    const rooms = ROOMS.slice(0, S.n), hits = [];
    // the choice is always on a room, A first: the first room found is chosen before any press,
    // so A pressed straight away joins A
    if (rooms.length && !S.had) { S.sel = 0; S.off = 0; }
    S.had = rooms.length > 0;
    S.off = Math.max(0, Math.min(S.off, rooms.length - L.rows));
    if (!rooms.length) { const s = 'SEARCHING'; text8(ctx, s, 128 - Math.round(width8(s) / 2), 88, BROWN); S.bar = null; }
    rooms.slice(S.off, S.off + L.rows).forEach((r, k) => {
      const i = S.off + k, y = L.y + k * L.h;
      drawRow(ctx, r, i, L.x, y); hits.push({ i, x: L.x, y, w: L.w, h: L.h });
    });
    const k = S.sel - S.off;
    if (rooms.length && k >= 0 && k < L.rows) brackets(ctx, L.x, L.y + k * L.h, L.w, L.h, t);
    if (rooms.length > L.rows) scrollBar(ctx, rooms.length); else S.bar = null;
    // BACK (B) in the VS button's red, JOIN (A) green; grey only while no room is found
    const btn = (x, col, which, label) => {
      ctx.drawImage(plank(col, 80, 21), x, 170);
      const tw = 14 + 3 + width8(label), x0 = x + Math.round((80 - tw) / 2);
      glyphBtn(ctx, which, x0, 171, DARK); engraved(ctx, label, x0 + 17, 170, light(col));   // centred on the plank's face, its shadow included
    };
    btn(31, VS_RED, 'btnB', 'BACK');
    btn(144, !rooms.length ? '#9AA0A8' : '#A4D539', 'btnA', 'JOIN');
    return hits;
  }

  /* --- frame --- */
  /* the top screen: the hovered room as the lab shows it; no capture of that line-up: the
     default lobby capture, dimmed, its line-up written over it */
  function drawTop(o) {
    const r = ROOMS.slice(0, S.n)[S.sel];
    const img = r && IMG['top:' + topKey(r)];
    o.drawImage(img || IMG.top, 0, 0);
    if (r && !img) {
      o.fillStyle = 'rgba(0,0,0,.6)'; o.fillRect(0, 0, W, H);
      const s = topKey(r), w = width8(s);
      text8(o, s, Math.round((W - w) / 2), 80, '#ffffff');
    }
  }
  const off = document.createElement('canvas');
  const cv = $('cv'), cx = cv.getContext('2d');
  let hits = [];
  function frame(now) {
    const t = (now || 0) / 1000;
    const ds = S.view === 'ds', h = ds ? H * 2 + GAP : H;
    if (off.width !== W || off.height !== h) { off.width = W; off.height = h; }
    const o = off.getContext('2d');
    o.fillStyle = '#101010'; o.fillRect(0, 0, W, h);
    if (ds) drawTop(o);
    o.save(); o.translate(0, ds ? H + GAP : 0);
    o.beginPath(); o.rect(0, 0, W, H); o.clip();
    hits = drawBottom(o, t);
    o.restore();
    if (cv.width !== W * S.z || cv.height !== h * S.z) { cv.width = W * S.z; cv.height = h * S.z; }
    cx.imageSmoothingEnabled = false;
    cx.drawImage(off, 0, 0, W * S.z, h * S.z);
  }
  let looping = false;
  function loop(now) { frame(now); if ((S.pulse && S.ph === null) || S.wave) requestAnimationFrame(loop); else looping = false; }
  function redraw() { if (!looping) { looping = true; requestAnimationFrame(loop); } }

  /* --- moving: the pad (up / down), the wheel, the bar (drag or click), a tap on a room --- */
  const follow = () => { S.off = Math.max(Math.min(S.off, S.sel), S.sel - L.rows + 1); };
  function select(i) { S.sel = Math.max(0, Math.min(S.n - 1, i)); follow(); mark(); redraw(); }
  function scrollTo(o) { S.off = Math.max(0, Math.min(S.n - L.rows, o)); redraw(); }
  const toScreen = e => {
    const r = cv.getBoundingClientRect();
    return [(e.clientX - r.left) / r.width * W, (e.clientY - r.top) / r.height * off.height - (S.view === 'ds' ? H + GAP : 0)];
  };
  let drag = null;
  cv.addEventListener('pointerdown', e => {
    const [x, y] = toScreen(e), b = S.bar;
    if (b && x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
      if (y < b.ty || y >= b.ty + b.th) scrollTo(S.off + (y < b.ty ? -L.rows : L.rows));
      drag = { y, off: S.off }; cv.setPointerCapture(e.pointerId); return;
    }
    const h = hits.find(q => x >= q.x && x < q.x + q.w && y >= q.y && y < q.y + q.h);
    if (h) select(h.i);
  });
  cv.addEventListener('pointermove', e => {
    if (!drag || !S.bar) return;
    const [, y] = toScreen(e), per = (S.bar.h - S.bar.th) / Math.max(1, S.n - L.rows);
    scrollTo(Math.round(drag.off + (y - drag.y) / per));
  });
  cv.addEventListener('pointerup', () => { drag = null; });
  cv.addEventListener('wheel', e => { if (S.n > L.rows) { scrollTo(S.off + Math.sign(e.deltaY)); e.preventDefault(); } }, { passive: false });
  addEventListener('keydown', e => {
    if (e.target.tagName === 'INPUT' || e.target.tagName === 'SELECT' || !S.n) return;
    const d = { ArrowUp: -1, ArrowDown: 1 }[e.key];
    if (d === undefined) return;
    select(S.sel + d); e.preventDefault();
  });

  /* --- controls --- */
  function seg(id, key) {
    $(id).querySelectorAll('button').forEach(b => {
      b.classList.toggle('on', b.dataset.v === S[key]);
      b.onclick = () => { S[key] = b.dataset.v; seg(id, key); ui(); };
    });
  }
  function ui() {
    $('zoomV').textContent = S.z + 'x'; $('countV').textContent = S.n;
    S.sel = Math.max(0, Math.min(S.sel, S.n - 1)); follow();
    const box = $('rooms'); box.innerHTML = '';
    ROOMS.slice(0, S.n).forEach((r, i) => {
      const d = document.createElement('div'); d.className = 'room' + (i === S.sel ? ' sel' : '');
      const opt = (v, t) => `<option value="${v}">${t}</option>`;
      d.innerHTML = `<input type="color"><input maxlength="10"><select class="sig">${[0, 1, 2, 3].map(k => opt(k, k + ' b.')).join('')}</select><label class="nc"><input type="checkbox" class="cap"> sans casquette</label><div class="pl">${[0, 1, 2, 3].map(j =>
        `<select data-j="${j}">${(j ? opt('', '—') : '') + CHARS.map(c => opt(c, c === 'yoshi' ? 'Yoshi ' + YOSHI[j] : c[0].toUpperCase() + c.slice(1))).join('')}</select>`).join('')}</div>`;
      const [c, n] = d.querySelectorAll('input'), sg = d.querySelector('.sig');
      c.value = r.color; n.value = r.name; sg.value = r.sig;
      const nc = d.querySelector('.cap'); nc.checked = r.nocap;
      nc.onchange = () => { r.nocap = nc.checked; redraw(); };
      c.oninput = () => { r.color = c.value; redraw(); };
      n.oninput = () => { r.name = n.value.toUpperCase(); redraw(); };
      sg.onchange = () => { r.sig = +sg.value; redraw(); };
      n.onfocus = () => select(i);
      d.querySelectorAll('.pl select').forEach(s => {
        const j = +s.dataset.j; s.value = r.players[j] || '';
        s.onchange = () => { const p = r.players.slice(); p[j] = s.value; r.players = p.filter(Boolean); ui(); };
      });
      box.appendChild(d);
    });
    redraw();
  }
  const mark = () => document.querySelectorAll('.room').forEach((d, i) => d.classList.toggle('sel', i === S.sel));
  $('zoom').value = S.z; $('zoom').oninput = e => { S.z = +e.target.value; ui(); };
  $('count').value = S.n; $('count').oninput = e => { S.n = +e.target.value; ui(); };
  $('pulse').checked = S.pulse; $('pulse').onchange = e => { S.pulse = e.target.checked; redraw(); };
  $('wave').checked = S.wave; $('wave').onchange = e => { S.wave = e.target.checked; redraw(); };
  $('title').value = S.title; $('title').oninput = e => { S.title = e.target.value.toUpperCase(); redraw(); };

  Promise.all(jobs).then(() => {
    seg('view', 'view'); ui();
    if (new URLSearchParams(location.hash.slice(1)).has('off')) S.off = +new URLSearchParams(location.hash.slice(1)).get('off');
    frame(S.ph !== null ? 0 : performance.now());
    document.body.dataset.ready = '1';
  });
}
