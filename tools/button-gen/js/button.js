/* Wooden title-menu button renderer (Super Mario 64 DS style).
 *
 * render({ text, color, seed, icon, minWidth, bounce }) → { w, h, data }
 * data: RGBA bytes, 1 px per DS pixel, every colour on the DS's RGB555 grid.
 *
 * Model, measured on the co-op mod's HOST (orange) and JOIN (green) buttons:
 *  - a 40 px slab, corners cut in 3 steps, a 1 px dark outline;
 *  - a bevel: 4 light rows on top, 4 light columns on the left, 3 dark rows
 *    under, 4 dark columns on the right;
 *  - wood: horizontal bands that wave, a knot or two (rings), 10 shades;
 *  - the letters are cut in: a fixed brown (the same on every colour),
 *    2 dark rows under the top wall of the cut, a light lip at its bottom
 *    and right; around it the wood is shaded (dark above and left, lit under).
 * Every wood shade is a colour of the HOST button, moved to the chosen colour
 * in OKLCH (lightness offset, chroma ratio, hue offset turned towards yellow
 * as pixel artists do).
 */
(function (root) {
  const Font = typeof module !== 'undefined' ? require('./font.js') : root.SMFont;

  /* ---------- colour ---------- */
  const hexRgb = h => { h = h.replace('#', ''); if (h.length === 3) h = h.replace(/./g, c => c + c); const v = parseInt(h, 16); return [v >> 16 & 255, v >> 8 & 255, v & 255]; };
  const lin = c => { c /= 255; return c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4); };
  const delin = c => { c = c <= 0.0031308 ? 12.92 * c : 1.055 * Math.pow(c, 1 / 2.4) - 0.055; return c * 255; };
  function rgbOklch([r, g, b]) {
    r = lin(r); g = lin(g); b = lin(b);
    const l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    const L = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s;
    const A = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s;
    const B = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
    return [L, Math.hypot(A, B), Math.atan2(B, A) * 180 / Math.PI];
  }
  function oklchRgbRaw(L, C, h) {
    const A = C * Math.cos(h * Math.PI / 180), B = C * Math.sin(h * Math.PI / 180);
    const l = (L + 0.3963377774 * A + 0.2158037573 * B) ** 3;
    const m = (L - 0.1055613458 * A - 0.0638541728 * B) ** 3;
    const s = (L - 0.0894841775 * A - 1.2914855480 * B) ** 3;
    return [4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
      -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
      -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s];
  }
  function oklchRgb(L, C, h) {  // gamut: lower the chroma until it fits
    L = Math.min(1, Math.max(0, L));
    let lo = 0, hi = C, c = oklchRgbRaw(L, C, h);
    const ok = v => v.every(x => x >= -1e-4 && x <= 1 + 1e-4);
    if (!ok(c)) { for (let i = 0; i < 18; i++) { const mid = (lo + hi) / 2; if (ok(oklchRgbRaw(L, mid, h))) lo = mid; else hi = mid; } c = oklchRgbRaw(L, lo, h); }
    return c.map(v => delin(Math.min(1, Math.max(0, v))));
  }
  /* the DS: 5 bits a channel, read back as v*255/31 (as the game's palette dumps) */
  const q5 = c => c.map(v => { const k = Math.max(0, Math.min(31, Math.round(v * 31 / 255))); return Math.floor(k * 255 / 31); });
  const mix = (a, b, t) => a.map((v, i) => v + (b[i] - v) * t);

  const BASE = 'ff7320';                    // HOST's median wood shade
  const BASE_LCH = rgbOklch(hexRgb(BASE));
  const YELLOW_H = 105;                     // OKLCH hue that highlights lean to
  function makeRecolor(hex, contrast = 1) {   // contrast: the shades' distance to the base, x
    const [Lu, Cu, hu] = rgbOklch(hexRgb(hex));
    let d = ((YELLOW_H - hu + 540) % 360) - 180;          // towards yellow, signed
    const BASE_D = ((YELLOW_H - BASE_LCH[2] + 540) % 360) - 180;
    const turn = Math.max(-1, Math.min(1, d / 12)) / Math.sign(BASE_D);
    const hd = Math.abs((((hu - BASE_LCH[2]) + 540) % 360) - 180);
    const warm = Math.max(0, Math.min(1, 1 - (hd - 10) / 30));
    const cache = new Map();
    return name => {
      let c = cache.get(name);
      if (c) return c;
      const [L, C, h] = rgbOklch(hexRgb(name));
      const dh = (((h - BASE_LCH[2]) + 540) % 360) - 180;
      // highlights lean to yellow on every colour; the shadows' lean to red is a warm-wood thing
      const t = dh * (L >= BASE_LCH[0] ? 1 : 0) + dh * (L < BASE_LCH[0] ? warm : 0);
      c = q5(oklchRgb(Lu + (L - BASE_LCH[0]) * contrast, Cu * Math.pow(C / BASE_LCH[1], contrast), hu + t * turn * contrast));
      cache.set(name, c);
      return c;
    };
  }

  /* ---------- random ---------- */
  function rng(seed) {
    let s = (seed >>> 0) || 1;
    return () => { s ^= s << 13; s >>>= 0; s ^= s >>> 17; s ^= s << 5; s >>>= 0; return s / 4294967296; };
  }
  function noise1(r, n, step) {             // smooth 1D value noise, n samples
    const k = Math.ceil(n / step) + 2, v = Array.from({ length: k }, () => r() * 2 - 1);
    return x => { const t = x / step, i = Math.floor(t), f = t - i, u = f * f * (3 - 2 * f); return v[i] + (v[i + 1] - v[i]) * u; };
  }

  function noise2(r, sx, sy) {               // smooth 2D value noise, scale sx along, sy across
    const N = 64, v = Float32Array.from({ length: N * N }, () => r() * 2 - 1), ox = r() * N, oy = r() * N;
    const at = (i, j) => v[((j % N + N) % N) * N + ((i % N + N) % N)];
    return (x, y) => {
      const tx = x / sx + ox, ty = y / sy + oy, i = Math.floor(tx), j = Math.floor(ty);
      let fx = tx - i, fy = ty - j; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
      const a = at(i, j) + (at(i + 1, j) - at(i, j)) * fx, b = at(i, j + 1) + (at(i + 1, j + 1) - at(i, j + 1)) * fx;
      return a + (b - a) * fy;
    };
  }

  /* ---------- palette of the HOST button (named by colour) ---------- */
  // wood shades, dark → light; the grain uses WOOD[3..12]
  const WOOD = ['a43908', 'ac4110', 'bd4a18', 'd54a10', 'ee5208', 'f65a10', 'ff5a10', 'ff6210', 'ff6a18',
    'ff7320', 'ff7b20', 'ff8320', 'ff8b29', 'ff9429'];
  const W_BASE = 9;
  // proportions of each grain shade (measured inside HOST)
  const GRAIN = [[3, .012], [4, .04], [5, .10], [6, .07], [7, .19], [8, .19], [9, .17], [10, .15], [11, .04], [12, .02]];
  const CUT = {        // the cut letters: same browns on every colour
    fill: ['944a39', '944131', '944139', '944a31', '9c4a39', '8b4131'],
    wall1: ['5a2018', '521818', '5a2018'],
    wall2: ['733120', '622920', '733129'],
    wall3: '8b4131',
    left: '833929',
  };
  const ICON_PAL = ['411000', '391808', '291810', '291818', '626262', 'ffffff', '625a62', '525252', '5a2010', '413939', '392020', '391008', '291010', '201810', '181818'];
  const ICON = ['0123222222222210', '1455555555555560', '1444444644444470', '1444555555554478', '1444444444444470', '1444445555444470', '1777777777777790', '1aaaaaaaaaaaaaa0', 'b555555555555550', 'b555522222255550', 'b555522222255550', 'b555522bb2255550', 'b535555555555350', 'bc3d52ccc225e5d0', '153552cc22255350', '0111bb1bbbbbbb00'];
  const H = 40;

  /* The ADVENTURE button, the widest of the title menu, is 120 px: a longer text
     is drawn tighter (1 px gaps), then narrower, one column at a time over the whole
     text (the widest glyphs first); past that the button grows rather than crush it. */
  const MAX_W = 120;
    // The column whose loss changes the glyph least (it looks like its neighbours), as long as
  // no stroke falls under 3 px and no hole closes; 0 when nothing can go
  function bestCol(g) {
    let best = null;
    for (let c = 1; c < g.w - 1; c++) {
      let cost = 0, ok = true;
      for (const row of g.rows) {
        const ch = row[c] || '.';
        let a = c, b = c;
        while (a > 0 && (row[a - 1] || '.') === ch) a--;
        while (b < row.length - 1 && (row[b + 1] || '.') === ch) b++;
        const len = b - a + 1;
        if (ch === '#' && len < 4) { ok = false; break; }
        if (ch !== '#' && len < 2 && a > 0 && b < row.length - 1) { ok = false; break; }
        cost += ((row[c - 1] || '.') !== ch) + ((row[c + 1] || '.') !== ch);
      }
      if (ok && (!best || cost < best.cost)) best = { cost, at: c };
    }
    return best;
  }
  function dropCol(g, c) {
    const rows = g.rows.map(r => r.slice(0, c) + r.slice(c + 1));
    return Object.assign({}, g, { rows, w: g.w - 1, adv: g.adv - 1 });
  }
  function layout(opts) {
    const base = Font.glyphs(opts.text);
    const icon = !!opts.icon;
    const side = icon ? 24 : 4;                      // icon block: 1 gap + 16 + 7 to the edge
    const maxW = Math.max(40, opts.maxWidth || MAX_W);
    const avail = maxW - 12 - side;
    const width = list => list.reduce((t, g, i) => t + (i === list.length - 1 ? g.w : g.adv), 0);
    let gl = base, tw = width(gl), squeezed = false;
    if (tw > avail) {                                 // tighter: 1 px between the cuts
      const tight = base.map(g => Object.assign({}, g, { adv: g.ch === ' ' ? 4 : g.w + 1 }));
      gl = tight; tw = width(gl);
      gl = gl.slice();
      while (tw > avail) {                            // narrower
        let pick = -1, run = null;
        gl.forEach((g, i) => { if (g.ch === ' ') return; const b = bestCol(g); if (b && (!run || b.cost - g.w * .25 < run.cost - gl[pick].w * .25)) { pick = i; run = b; } });
        if (pick < 0) break;
        gl[pick] = dropCol(gl[pick], run.at); squeezed = true;
        tw = width(gl);
      }
    }
    let x = 0;
    gl.forEach((g, i) => { g.x = x; x += i === gl.length - 1 ? g.w : g.adv; });
    const w = Math.max(opts.minWidth | 0, tw + 8 + 4 + side, 24);   // past maxW only when the text cannot be squeezed more
    const regionW = w - 4 - side;
    const x0 = 4 + Math.floor((regionW - tw) / 2);
    return { gl, tw, w, x0, icon, squeezed };
  }

  function render(opts) {
    const r = rng(opts.seed);
    const col = makeRecolor(opts.color || BASE);
    const { gl, w, x0, icon } = layout(opts);
    const data = new Uint8ClampedArray(w * H * 4);
    const inside = (x, y) => {
      if (x < 0 || y < 0 || x >= w || y >= H) return false;
      const dx = Math.min(x, w - 1 - x), dy = Math.min(y, H - 1 - y);
      return dx + dy >= 3;
    };

    /* --- cut mask --- */
    const M = new Uint8Array(w * H);
    const isM = (x, y) => x >= 0 && y >= 0 && x < w && y < H && M[y * w + x] === 1;
    for (const g of gl) {
      let dy = 0, shear = 0;
      if (opts.bounce && g.drawn) { const v = r(); dy = v < .2 ? -1 : v > .8 ? 1 : 0; }
      if (g.drawn && opts.chips !== false) shear = (r() - .5) * .13;   // hand cut: stems not quite upright
      const mid = g.rows.length / 2;
      g.rows.forEach((row, j) => {
        const sx = Math.round(shear * (mid - j));
        for (let i = 0; i < row.length; i++) if (row[i] === '#') {
          const x = x0 + g.x + i + sx, y = g.top + j + dy;
          if (x > 4 && x < w - 5 && y > 5 && y < H - 5) M[y * w + x] = 1;
        }
      });
      if (g.drawn && opts.chips !== false) {          // hand cut: a few corners chipped off
        g.rows.forEach((row, j) => {
          const sx = Math.round(shear * (mid - j));
          for (let i = 0; i < row.length; i++) {
            const x = x0 + g.x + i + sx, y = g.top + j + dy;
            if (!isM(x, y)) continue;
            const n = [isM(x - 1, y), isM(x + 1, y), isM(x, y - 1), isM(x, y + 1)];
            const free = n.filter(v => !v).length;
            if (free >= 2 && !(n[0] === false && n[1] === false) && !(n[2] === false && n[3] === false) && r() < .18) M[y * w + x] = 2;
          }
        });
        for (let k = 0; k < M.length; k++) if (M[k] === 2) M[k] = 0;
      }
    }

    /* --- wood: growth lines along a random direction, bent by 2D noise (domain warp),
       fibres stretched along the grain, knots as rings; then the shades by quantiles --- */
    const ang = (r() - .5) * (r() < .25 ? 1.1 : .45);          // mostly near horizontal, sometimes steep
    const ca = Math.cos(ang), sa = Math.sin(ang);
    const per = 4.4 + r() * 2, ph = r();
    const warpA = noise2(r, 26 + r() * 14, 9 + r() * 5), warpB = noise2(r, 9 + r() * 4, 4 + r() * 2);
    const fib = noise2(r, 7 + r() * 5, .9), fib2 = noise2(r, 3.5, .7);   // fibres: long along, thin across
    const tone = noise2(r, 22, 9), wid = noise2(r, 14, 6);
    const amp = 3 + r() * 3, amp2 = 1 + r() * .9;
    const knots = [];
    const nk = r() < .25 ? 0 : r() < .7 ? 1 : 2;
    for (let k = 0; k < nk; k++) knots.push({ x: 8 + r() * (w - 16), y: 9 + r() * 22, rx: 7 + r() * 12, ry: 2.2 + r() * 2.4, a: (r() < .5 ? -1 : 1) * (1.5 + r() * 2.5) });
    const field = new Float32Array(w * H);
    const ids = [];
    for (let y = 0; y < H; y++) for (let x = 0; x < w; x++) {
      const u = x * ca + y * sa, v0 = -x * sa + y * ca;      // u along the grain, v across
      let vv = v0 + amp * warpA(u, v0) + amp2 * warpB(u, v0);
      let ring = 0, core = 0;
      for (const k of knots) {
        const ku = k.x * ca + k.y * sa, kv = -k.x * sa + k.y * ca;
        const e = Math.hypot((u - ku) / k.rx, (v0 - kv) / k.ry);
        vv += k.a * Math.exp(-e * e);
        for (const ri of [.45, .9, 1.35]) ring = Math.max(ring, Math.exp(-Math.pow((e - ri) * k.ry / .7, 2)) * (ri > 1 ? .6 : 1));
        if (e < .3) core = 1;
      }
      const f = ((vv / per + ph) % 1 + 1) % 1;
      const lw = .075 + .04 * (wid(u, v0) + 1);
      const line = Math.exp(-Math.pow((f - .5) / lw, 2));
      const late = Math.exp(-Math.pow((f - .78) / .07, 2)) * .45;  // a fainter second line in each ring
      const band = Math.exp(-Math.pow((Math.min(f, 1 - f)) / .17, 2));
      let v = .38 * tone(u, v0) + .32 * fib(u, vv) + .16 * fib2(u, vv) - 1.15 * line - late + .3 * band - .9 * ring * (1 - core) + .35 * core;
      v += .5 * Math.max(0, 1 - (y - 5) / 7);         // lighter under the top bevel, as on HOST/JOIN
      v -= .3 * Math.max(0, (y - 30) / 5);            // darker over the bottom bevel
      v -= .5 * Math.max(0, (x - (w - 9)) / 4);       // and towards the right bevel
      field[y * w + x] = v;
      if (inside(x, y)) ids.push(y * w + x);
    }
    const sorted = ids.slice().sort((a, b) => field[a] - field[b]);
    const lev = new Float32Array(w * H).fill(W_BASE);
    let acc = 0, at = 0;
    for (const [li, p] of GRAIN) { acc += p; const end = Math.round(acc * sorted.length); for (; at < end && at < sorted.length; at++) lev[sorted[at]] = li; }
    for (; at < sorted.length; at++) lev[sorted[at]] = GRAIN[GRAIN.length - 1][0];

    /* --- pixels --- */
    const px = new Array(w * H).fill(null);
    const colW = opts.contrast && opts.contrast !== 1 ? makeRecolor(opts.color || BASE, opts.contrast) : col;
    const wood = li => col(WOOD[Math.max(0, Math.min(WOOD.length - 1, Math.round(li)))]);
    const grain = li => colW(WOOD[Math.max(0, Math.min(WOOD.length - 1, Math.round(li)))]);
    const pick = a => a[Math.floor(r() * a.length)];
    // run-length variation along the bevels
    const runs = (n, opts2) => { const out = []; let cur = 0, left = 0; for (let i = 0; i < n; i++) { if (left <= 0) { cur = Math.floor(r() * opts2.length); left = 3 + Math.floor(r() * 9); } out.push(opts2[cur]); left--; } return out; };
    const top2 = runs(w, ['ffc594', 'ffbd83', 'ffbd83', 'ffb47b', 'ffb473']);
    const top3 = runs(w, ['ffb473', 'ffb473', 'ffac6a', 'ffb47b', 'ffc594']);
    const top4 = runs(w, ['ffac6a', 'ffac6a', 'ffb473', 'ffb47b', 'ff9c5a']);
    const top5 = runs(w, ['ff8b4a', 'ff8b4a', 'ff8339', 'ff9c5a']);
    const l2 = runs(H, ['ffac6a', 'ff9c5a', 'ff9c5a']);
    const l3 = runs(H, ['ff9c5a', 'ff9c5a', 'f69452']);
    const l4 = runs(H, ['ff9c5a', 'f69452', 'ff8b4a', 'ff8339']);
    const r1 = runs(H, ['de5a10', 'd54a10', 'ee5208']);
    const r2 = runs(H, ['ac4110', 'a43908', 'ac4110']);
    const b36 = runs(w, ['9c3908', '9c3908', 'a43908']);
    const b37 = runs(w, ['9c3908', 'a43908', 'a43908']);

    for (let y = 0; y < H; y++) for (let x = 0; x < w; x++) {
      if (!inside(x, y)) continue;
      const k = y * w + x;
      const dx = Math.min(x, w - 1 - x), dy = Math.min(y, H - 1 - y);
      const right = x > w - 1 - x, bottom = y > H - 1 - y;
      let c = null;
      // outline (and the chamfer's steps)
      if (dx + dy === 3) {
        if (bottom && !right) c = dx === 3 ? '5a2010' : dx === 2 ? '832910' : '833110';
        else if (bottom && right) c = dx === 3 ? '5a2010' : dx === 2 ? '6a2908' : '6a2908';
        else if (right) c = dx === 3 ? '6a2908' : dx === 2 ? 'ac4110' : '6a2908';
        else c = dx === 3 ? '6a2908' : '9c3108';
      } else if (y === 0) c = '6a2908';
      else if (y === H - 1) c = '5a2010';
      else if (x === 0) c = '9c3108';
      else if (x === w - 1) c = '6a2908';
      // bottom bevel
      else if (y === H - 2) c = (x === 2 ? '832910' : x >= w - 3 ? '6a2908' : '833108');
      else if (y === H - 3) c = x === 1 ? 'bd4a18' : x === 2 ? 'ff6218' : x === 3 ? 'd54a10' : x >= w - 3 ? (x === w - 2 ? '833108' : 'bd4a18') : b37[x];
      else if (y === H - 4) c = x === 1 ? 'f68339' : x === 2 ? 'ff8339' : x === 3 ? 'ff6218' : x === 4 ? 'd54a10' : x >= w - 2 ? 'ac4110' : b36[x];
      // top bevel
      else if (y === 1) c = x >= w - 4 ? 'ac4110' : 'd57341';
      else if (y === 2) c = x === 1 ? 'd57341' : x >= w - 3 ? (x === w - 2 ? '9c3108' : 'de7339') : x >= w - 6 ? 'ffb46a' : top2[x];
      else if (y === 3 && x >= 1 && x <= w - 2) c = x === 1 ? 'bd5a29' : x === w - 2 ? 'bd4a18' : x === w - 3 ? 'ff7320' : x === w - 4 ? 'ff7b20' : x === w - 5 ? 'f69452' : top3[x];
      else if (y === 4 && x >= 1 && x <= w - 2) c = x === 1 ? 'ff9c5a' : x === w - 2 ? '9c3908' : x === w - 3 ? 'ac4110' : x === w - 4 ? 'ee5208' : x <= 5 ? 'ffc594' : top4[x];
      // left bevel
      else if (x === 1) c = 'f69452';
      else if (x === 2) c = l2[y];
      else if (x === 3) c = l3[y];
      else if (x === 4) c = l4[y];
      // right bevel
      else if (x === w - 2) c = r2[(y + 7) % H];
      else if (x === w - 3) c = r2[y];
      else if (x === w - 4) c = r2[(y + 3) % H];
      else if (x === w - 5) c = r1[y];
      if (c) { px[k] = col(c); continue; }
      if (y === 5 && x < w - 8) { px[k] = col(top5[x]); continue; }
      px[k] = grain(lev[k]);
    }

    /* --- the cut letters --- */
    const fillC = CUT.fill.map(c => hexRgb(c));
    for (let y = 0; y < H; y++) for (let x = 0; x < w; x++) {
      const k = y * w + x;
      if (!inside(x, y)) continue;
      if (isM(x, y)) {
        const up1 = !isM(x, y - 1), up2 = !isM(x, y - 2), up3 = !isM(x, y - 3);
        const lf = !isM(x - 1, y), rt = !isM(x + 1, y), dn = !isM(x, y + 1);
        let c;
        if (up1) c = hexRgb(pick(CUT.wall1));
        else if (up2) c = hexRgb(pick(CUT.wall2));
        else if (dn) c = hexRgb('a45a31');
        else if (lf) c = hexRgb('833929');
        else if (up3) c = hexRgb(r() < .5 ? CUT.wall3 : '944131');
        else { const v = r(); c = v < .5 ? fillC[0] : v < .7 ? fillC[1] : v < .82 ? fillC[2] : v < .9 ? fillC[3] : v < .96 ? fillC[4] : fillC[5]; }
        px[k] = q5(c);
      } else if (x > 4 && x < w - 5 && y > 4 && y < H - 4) {
        // a 1 px ring where the cut's edge blends with the wood: dark over it, lit under it
        const below = isM(x, y + 1), above = isM(x, y - 1), above2 = isM(x, y - 2);
        const side = isM(x + 1, y) || isM(x - 1, y);
        const diag = isM(x + 1, y + 1) || isM(x - 1, y + 1);
        const brown = hexRgb('944a39');
        if (below) px[k] = q5(mix(wood(2), hexRgb('733120'), .3));
        else if (above) px[k] = q5(mix(wood(13), brown, .42));
        else if (side) px[k] = q5(mix(grain(lev[k]), brown, .5));
        else if (diag) px[k] = grain(Math.min(lev[k], 4));
        else if (above2) px[k] = wood(Math.max(lev[k], 13));
      }
    }

    /* --- the DS icon --- */
    if (icon) {
      const ix = w - 23, iy = 12;
      ICON.forEach((row, j) => { for (let i = 0; i < 16; i++) px[(iy + j) * w + ix + i] = hexRgb(ICON_PAL[parseInt(row[i], 36)]); });
    }

    for (let k = 0; k < w * H; k++) {
      const c = px[k];
      if (!c) continue;
      data[k * 4] = c[0]; data[k * 4 + 1] = c[1]; data[k * 4 + 2] = c[2]; data[k * 4 + 3] = 255;
    }
    return { w, h: H, data };
  }

  const api = { render, layout, hexRgb, makeRecolor, BASE, MAX_W };
  if (typeof module !== 'undefined') module.exports = api; else root.SMButton = api;
})(this);
