/* Room choice mock-up (1.3.8): the lobby's bottom screen, 256x192, drawn at 1x on
   an offscreen canvas, then scaled by whole pixels (nearest).
   Graphics: assets.js (extract_assets.py: ROM + a lab capture); wooden buttons:
   tools/button-gen (SMButton.render). Hash for captures:
   #v=a|b&view=btm|ds&z=4&sel=0&n=6&ph=0.25&cap=1&wave=0&title=CHOOSE%20A%20GAME */
{
  const A = window.ROOM_ASSETS;
  const $ = id => document.getElementById(id);
  const W = 256, H = 192, GAP = 10;               // DS screens; GAP: the hinge in the DS view
  const CHARS = ['mario', 'luigi', 'wario', 'yoshi'];

  /* sample rooms: the host's DS profile name, a colour, who is in, the antenna */
  const ROOMS = [
    { name: 'SAM', color: '#FF7320', players: ['mario', 'luigi', 'wario'], sig: 3 },
    { name: 'LEA', color: '#A4D539', players: ['yoshi', 'mario'], sig: 3 },
    { name: 'MAXIME', color: '#5A8CFF', players: ['luigi'], sig: 2 },
    { name: 'CHLOE', color: '#C060E0', players: ['wario', 'yoshi', 'luigi', 'mario'], sig: 1 },
    { name: 'ALEXANDRE', color: '#E04848', players: ['mario', 'yoshi'], sig: 2 },
    { name: 'NICO', color: '#F6A439', players: ['luigi', 'wario'], sig: 0 },
    { name: 'EMMA', color: '#9AA0A8', players: ['yoshi'], sig: 3 },
    { name: 'TOM', color: '#E8B060', players: ['mario', 'luigi'], sig: 2 },
  ];

  const S = { v: 'a', view: 'btm', z: 3, sel: 0, n: 6, ph: null, cap: false, wave: false, pulse: true, title: 'CHOOSE A GAME' };
  {
    const h = new URLSearchParams(location.hash.slice(1));
    if (h.has('v')) S.v = h.get('v') === 'b' ? 'b' : 'a';
    if (h.has('view')) S.view = h.get('view') === 'ds' ? 'ds' : 'btm';
    if (h.has('z')) S.z = Math.max(1, Math.min(8, +h.get('z') | 0));
    if (h.has('sel')) S.sel = +h.get('sel') | 0;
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

  /* --- wooden buttons (button-gen), cached --- */
  const cache = new Map();
  function wood(opts) {
    const key = JSON.stringify(opts);
    if (cache.has(key)) return cache.get(key);
    const o = SMButton.render(opts);
    const c = document.createElement('canvas'); c.width = o.w; c.height = o.h;
    c.getContext('2d').putImageData(new ImageData(o.data, o.w, o.h), 0, 0);
    cache.set(key, c); return c;
  }
  // the selection (ph 0..1 fixes the pulse for captures): two rings round the button's outline (its corners cut in 3 steps)
  function ring(ctx, x, y, w, h, t) {
    const s = S.ph !== null ? S.ph : t;
    const k = .5 + .5 * Math.sin(s * Math.PI * 2);
    const mix = (a, b) => '#' + a.map((v, i) => Math.round(v + (b[i] - v) * k).toString(16).padStart(2, '0')).join('');
    const c1 = mix([255, 255, 255], [255, 214, 0]), c2 = '#4a1c08';   // a light ring that pulses, a dark one to part it from the parchment
    const inside = (px, py) => px >= 0 && py >= 0 && px < w && py < h && Math.min(px, w - 1 - px) + Math.min(py, h - 1 - py) >= 3;
    const near = (px, py, d) => { for (let j = -d; j <= d; j++) for (let i = -d; i <= d; i++) if (Math.abs(i) + Math.abs(j) <= d && inside(px + i, py + j)) return true; return false; };
    for (let py = -2; py < h + 2; py++) for (let px = -2; px < w + 2; px++) {
      if (inside(px, py)) continue;
      const c = near(px, py, 1) ? c1 : near(px, py, 2) ? c2 : null;
      if (c) { ctx.fillStyle = c; ctx.fillRect(x + px, y + py, 1, 1); }
    }
  }
  const visibleRooms = () => ROOMS.slice(0, S.n);
  function sprite(ctx, k, x, y) { const i = IMG[k]; ctx.drawImage(i, x, y); return i; }

  /* --- layout A: a list, 4 rooms, scrolled --- */
  const LA = { x: 4, y: 21, w: 228, h: 32, step: 34, rows: 4 };
  function drawA(ctx, t) {
    const rooms = visibleRooms();
    const off = Math.max(0, Math.min(S.sel - 1, rooms.length - LA.rows));   // keeps one room above the choice in view
    S.offA = Math.max(0, Math.min(off, Math.max(0, rooms.length - LA.rows)));
    const hits = [];
    rooms.slice(S.offA, S.offA + LA.rows).forEach((r, k) => {
      const i = S.offA + k, x = LA.x, y = LA.y + k * LA.step;
      const b = wood({ text: r.name, color: r.color, height: LA.h, minWidth: LA.w, maxWidth: LA.w, side: 100, align: 'left' });
      ctx.drawImage(b, x, y);
      r.players.forEach((p, j) => { const im = IMG['cap_' + p]; ctx.drawImage(im, x + 130 + j * 14, y + Math.round((LA.h - im.height) / 2)); });
      text8(ctx, r.players.length + '/4', x + 188, y + 6, A.font8.brown);
      sprite(ctx, 'signal' + r.sig, x + 207, y + 8);
      if (i === S.sel) ring(ctx, x, y, b.width, b.height, t);
      hits.push({ i, x, y, w: b.width, h: b.height });
    });
    if (rooms.length > LA.rows) {                 // the bottom screen's arrows: white = more this way
      const im = IMG.arrows_ud_red; ctx.drawImage(im, 236, LA.y + Math.round((LA.rows * LA.step - 2 - im.height) / 2));
      const pos = (S.sel + 1) + '/' + rooms.length;
      text8(ctx, pos, 244 - Math.round(width8(pos) / 2), LA.y + 2 * LA.step + 16, A.font8.brown);
    }
    return hits;
  }

  /* --- layout B: 2x2 cards, the 24 px heads, pages --- */
  const LB = { w: 122, h: 62, xs: [4, 130], ys: [21, 87] };
  function drawB(ctx, t) {
    const rooms = visibleRooms(), page = Math.floor(S.sel / 4), hits = [];
    rooms.slice(page * 4, page * 4 + 4).forEach((r, k) => {
      const i = page * 4 + k, x = LB.xs[k % 2], y = LB.ys[k >> 1];
      const b = wood({ text: r.name, color: r.color, height: LB.h, minWidth: LB.w, maxWidth: LB.w, textY: -5 });
      ctx.drawImage(b, x, y);
      r.players.forEach((p, j) => { const im = IMG['head_' + p]; ctx.drawImage(im, x + 7 + j * 19 + Math.round((22 - im.width) / 2), y + 31); });
      const c = r.players.length + '/4';
      text8(ctx, c, x + 110 - Math.round(width8(c) / 2), y + 25, A.font8.brown);
      sprite(ctx, 'signal' + r.sig, x + 102, y + 41);
      if (i === S.sel) ring(ctx, x, y, b.width, b.height, t);
      hits.push({ i, x, y, w: b.width, h: b.height });
    });
    const pages = Math.ceil(rooms.length / 4);
    if (pages > 1) { const s = (page + 1) + '/' + pages; text8(ctx, s, 128 - Math.round(width8(s) / 2), 167, A.font8.brown); }
    return hits;
  }

  function drawBottom(ctx, t) {
    for (let y = 0; y < H; y += 32) for (let x = 0; x < W; x += 32) ctx.drawImage(IMG.parch, x, y);
    text16(ctx, S.title, W / 2, 3, t);
    const rooms = visibleRooms();
    let hits = [];
    if (!rooms.length) {
      const s = 'SEARCHING';
      text8(ctx, s, 128 - Math.round(width8(s) / 2), 80, A.font8.brown);
    } else hits = S.v === 'b' ? drawB(ctx, t) : drawA(ctx, t);
    // BACK (B) and JOIN (A): the HOST/JOIN look, the pad's button where the DS icon goes
    const full = rooms[S.sel] && rooms[S.sel].players.length >= 4;
    const bw = S.v === 'b' ? 100 : 118;
    const back = wood({ text: 'BACK', color: '#E8B060', height: 30, minWidth: bw, maxWidth: bw, side: 22 });
    const join = wood({ text: 'JOIN', color: !rooms.length || full ? '#9AA0A8' : '#A4D539', height: 30, minWidth: bw, maxWidth: bw, side: 22 });
    ctx.drawImage(back, 4, 160); glyphBtn(ctx, 'btnB', 4 + bw - 21, 167, '#6c3124');
    ctx.drawImage(join, W - 4 - bw, 160); glyphBtn(ctx, 'btnA', W - 4 - 21, 167, '#6c3124');
    return hits;
  }

  /* --- frame --- */
  const off = document.createElement('canvas');
  const cv = $('cv'), cx = cv.getContext('2d');
  let hits = [];
  function frame(now) {
    const t = (now || 0) / 1000;
    const ds = S.view === 'ds', h = ds ? H * 2 + GAP : H;
    if (off.width !== W || off.height !== h) { off.width = W; off.height = h; }
    const o = off.getContext('2d');
    o.fillStyle = '#101010'; o.fillRect(0, 0, W, h);
    if (ds) o.drawImage(IMG.top, 0, 0);
    o.save(); o.translate(0, ds ? H + GAP : 0);
    o.beginPath(); o.rect(0, 0, W, H); o.clip();
    hits = drawBottom(o, t);
    o.restore();
    if (cv.width !== W * S.z || cv.height !== h * S.z) { cv.width = W * S.z; cv.height = h * S.z; }
    cx.imageSmoothingEnabled = false;
    cx.drawImage(off, 0, 0, W * S.z, h * S.z);
  }
  function loop(now) { frame(now); if ((S.pulse && S.ph === null) || S.wave) requestAnimationFrame(loop); else looping = false; }
  let looping = false;
  function redraw() { if (!looping) { looping = true; requestAnimationFrame(loop); } }

  /* --- controls --- */
  function seg(id, key) {
    $(id).querySelectorAll('button').forEach(b => {
      b.classList.toggle('on', b.dataset.v === S[key]);
      b.onclick = () => { S[key] = b.dataset.v; seg(id, key); ui(); };
    });
  }
  function ui() {
    $('variantNote').textContent = S.v === 'a'
      ? 'Comme PictoChat : 4 salles en liste, défilement. Casquettes de la minimap VS, joueurs /4, antenne.'
      : 'Cartes 2 × 2, têtes en grand (24 px), pages de 4.';
    $('zoomV').textContent = S.z + 'x'; $('countV').textContent = S.n;
    S.sel = Math.max(0, Math.min(S.sel, S.n - 1));
    const box = $('rooms'); box.innerHTML = '';
    visibleRooms().forEach((r, i) => {
      const d = document.createElement('div'); d.className = 'room' + (i === S.sel ? ' sel' : '');
      d.innerHTML = `<input type="color"><input maxlength="10"><select>${[0, 1, 2, 3].map(k => `<option value="${k}">${k} barre${k > 1 ? 's' : ''}</option>`).join('')}</select><div class="pl"></div>`;
      const [c, n, s] = d.querySelectorAll('input,select');
      c.value = r.color; n.value = r.name; s.value = r.sig;
      c.oninput = () => { r.color = c.value; redraw(); };
      n.oninput = () => { r.name = n.value.toUpperCase(); redraw(); };
      s.onchange = () => { r.sig = +s.value; redraw(); };
      n.onfocus = () => { S.sel = i; mark(); redraw(); };
      const pl = d.querySelector('.pl');
      CHARS.forEach(p => {
        const b = document.createElement('button'); b.textContent = p[0].toUpperCase() + p.slice(1); b.className = r.players.includes(p) ? 'on' : '';
        b.onclick = () => { r.players = r.players.includes(p) ? r.players.filter(q => q !== p) : r.players.length < 4 ? r.players.concat(p) : r.players; ui(); };
        pl.appendChild(b);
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
  addEventListener('keydown', e => {
    if (e.target.tagName === 'INPUT') return;
    const d = { ArrowUp: S.v === 'b' ? -2 : -1, ArrowDown: S.v === 'b' ? 2 : 1, ArrowLeft: -1, ArrowRight: 1 }[e.key];
    if (d === undefined || !S.n) return;
    if (S.v === 'a' && (e.key === 'ArrowLeft' || e.key === 'ArrowRight')) S.sel += d * 4; else S.sel += d;
    S.sel = Math.max(0, Math.min(S.n - 1, S.sel)); mark(); redraw(); e.preventDefault();
  });
  cv.addEventListener('click', e => {
    const r = cv.getBoundingClientRect();
    const x = (e.clientX - r.left) / r.width * W, y = (e.clientY - r.top) / r.height * off.height - (S.view === 'ds' ? H + GAP : 0);
    const h = hits.find(q => x >= q.x && x < q.x + q.w && y >= q.y && y < q.y + q.h);
    if (h) { S.sel = h.i; mark(); redraw(); }
  });

  Promise.all(jobs).then(() => {
    seg('variant', 'v'); seg('view', 'view'); ui();
    frame(S.ph !== null ? 0 : performance.now());
    document.body.dataset.ready = '1';
  });
}
