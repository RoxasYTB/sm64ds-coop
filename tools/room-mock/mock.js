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
  const visibleRooms = () => ROOMS.slice(0, S.n);
  function sprite(ctx, k, x, y) { const i = IMG[k]; ctx.drawImage(i, x, y); return i; }

  /* --- PictoChat's "Choose a Chat Room to join." layout, measured on its screen:
     header 0..22 (line at 23), rooms x 31..222, 4 rows of 32 from y 32, the room's
     icon square at the left (32 px), its name, a players box (x 147..194), the
     antenna (x 201..216); the choice: 4 corner brackets 4 px outside the row;
     footer 169..191 with Go back (B, x 31..110) and Join (A, x 144..223). --- */
  const L = { x: 31, y: 32, w: 192, h: 32, rows: 4 };
  const DARK = '#4a1c08', PAPER = '#d3cb9a', BROWN = A.font8.brown;
  function engraved(ctx, s, x, y, light) { text8(ctx, s, x, y + 1, light); return text8(ctx, s, x, y, DARK); }
  function inset(ctx, x, y, w, h, fill) {       // a box let into the wood: dark top/left, lit bottom/right
    ctx.fillStyle = fill; ctx.fillRect(x, y, w, h);
    ctx.fillStyle = DARK; ctx.fillRect(x, y, w, 1); ctx.fillRect(x, y, 1, h);
    ctx.fillStyle = '#fff0c8'; ctx.fillRect(x, y + h - 1, w, 1); ctx.fillRect(x + w - 1, y, 1, h);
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
  const plank = (color, w, h) => wood({ text: '', color, height: h, minWidth: w, maxWidth: w });
  const light = hex => { const n = parseInt(hex.slice(1), 16), c = [n >> 16, n >> 8 & 255, n & 255].map(v => Math.round(v + (255 - v) * .55)); return '#' + c.map(v => v.toString(16).padStart(2, '0')).join(''); };

  function drawRow(ctx, r, x, y) {
    const skinB = S.v === 'b';
    if (skinB) {                                  // B: the lobby's names box, a row of paper
      inset(ctx, x, y, L.w, L.h, PAPER); ctx.fillStyle = BROWN; ctx.fillRect(x, y + L.h - 1, L.w, 1);
      ctx.fillStyle = r.color; ctx.fillRect(x + 1, y + 1, 4, L.h - 2);   // the room's colour, a strip
    } else ctx.drawImage(plank(r.color, L.w, L.h), x, y);
    // the room's icon: the host's head in a square (PictoChat: the room's letter)
    const ix = x + (skinB ? 6 : 4), iy = y + 3;
    inset(ctx, ix, iy, 26, 26, skinB ? '#e8dfb0' : PAPER);
    const host = IMG['head_' + r.players[0]]; ctx.drawImage(host, ix + Math.round((26 - host.width) / 2), iy + 1);
    // the name, small: the lobby names' font
    const name = r.name.slice(0, 10);
    if (skinB) text8(ctx, name, x + 38, y + 7, BROWN); else engraved(ctx, name, x + 37, y + 7, light(r.color));
    // the players box: who is in (the VS minimap's caps), n/4
    const bx = x + 106, bw = 60;
    inset(ctx, bx, y + 7, bw, 18, skinB ? '#e8dfb0' : PAPER);
    r.players.forEach((p, j) => { const im = IMG['cap_' + p]; ctx.drawImage(im, bx + 3 + j * 7, y + 16 - Math.round(im.height / 2)); });
    const c = r.players.length + '/4'; text8(ctx, c, bx + bw - 3 - width8(c), y + 6, BROWN);
    sprite(ctx, 'signal' + r.sig, x + 170, y + 8);
  }
  function drawList(ctx, t) {
    const rooms = visibleRooms();
    S.off = Math.max(0, Math.min(S.sel - 1, rooms.length - L.rows));
    const hits = [];
    rooms.slice(S.off, S.off + L.rows).forEach((r, k) => {
      const i = S.off + k, y = L.y + k * L.h;
      drawRow(ctx, r, L.x, y); hits.push({ i, x: L.x, y, w: L.w, h: L.h });
    });
    const k = S.sel - S.off;
    if (k >= 0 && k < L.rows) brackets(ctx, L.x, L.y + k * L.h, L.w, L.h, t);
    if (rooms.length > L.rows) {                  // more rooms: the bottom screen's arrow, the position
      const im = IMG.arrows_ud_red; ctx.drawImage(im, 232, 80);
      const pos = (S.sel + 1) + '/' + rooms.length; text8(ctx, pos, 240 - Math.round(width8(pos) / 2), 102, BROWN);
    }
    return hits;
  }

  function drawBottom(ctx, t) {
    for (let y = 0; y < H; y += 32) for (let x = 0; x < W; x += 32) ctx.drawImage(IMG.parch, x, y);
    const bar = plank('#B07840', 264, 28);
    ctx.drawImage(bar, 4, 4, 256, 24, 0, 0, 256, 24);            // header: the plank's bottom edge
    ctx.drawImage(bar, 4, 0, 256, 23, 0, 169, 256, 23);          // footer: its top edge
    text16(ctx, S.title, W / 2, 4, t);
    const rooms = visibleRooms();
    let hits = [];
    if (!rooms.length) { const s = 'SEARCHING'; engraved(ctx, s, 128 - Math.round(width8(s) / 2), 88, '#fff0c8'); }
    else hits = drawList(ctx, t);
    const full = rooms[S.sel] && rooms[S.sel].players.length >= 4;
    const btn = (x, col, which, label) => {
      ctx.drawImage(plank(col, 80, 21), x, 170);
      const tw = 14 + 3 + width8(label), x0 = x + Math.round((80 - tw) / 2);
      glyphBtn(ctx, which, x0, 172, DARK); engraved(ctx, label, x0 + 17, 172, light(col));
    };
    btn(31, '#E8B060', 'btnB', 'BACK');
    btn(144, !rooms.length || full ? '#9AA0A8' : '#A4D539', 'btnA', 'JOIN');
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
      ? 'La mise en page de PictoChat, salles en bois (button-gen), noms gravés.'
      : 'La même, salles en papier comme la boîte des noms du lobby.';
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
    const d = { ArrowUp: -1, ArrowDown: 1, ArrowLeft: -1, ArrowRight: 1 }[e.key];
    if (d === undefined || !S.n) return;
    S.sel += (e.key === 'ArrowLeft' || e.key === 'ArrowRight') ? d * 4 : d;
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
