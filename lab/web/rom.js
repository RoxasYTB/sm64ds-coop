// Coop Lab: the ROM's assets, as a gallery. Categories follow the ROM's folders
// (NARC archives opened in place), every file a card with its thumbnail: BMD
// models rendered in 3D, tile sheets / screens with their palette, palettes as
// swatches. A card opens in the side pane: a 3D viewer (orbit, the BCAs of its
// folder) for models, the tile viewer for images, the bytes otherwise.
import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { t } from './ui/i18n.js';
let $, api, MM = null;
let files = [];            // {path, id, data, arc?, kind, dir, name}
let byPath = new Map();
const st = { cat: '', kind: 'vis', q: '', sel: null };
const open = new Set(['data/']);
const u16 = (d, o) => d[o] | d[o + 1] << 8;
const u32 = (d, o) => (d[o] | d[o + 1] << 8 | d[o + 2] << 16 | d[o + 3] << 24) >>> 0;
const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const kb = n => n < 1024 ? n + ' ' + t('rom.b') : (n / 1024).toFixed(n < 10240 ? 1 : 0) + ' ' + t('rom.kb');
const visible = () => !window.lab || !window.lab.isVisible || window.lab.isVisible('rom');
const romBytes = () => window.__labRom || (window.__labRom = api('rom').then(b => new Uint8Array(b)));

// ---- what a file is ----
const RE_IMG = /(_ncg|_nsc|_icg|_isc)\.bin$|\.(ncg|nsc)$/i, RE_PAL = /(_ncl|_icl)\.bin$|\.ncl$/i, RE_SCR = /(_nsc|_isc)\.bin$|\.nsc$/i;
function kindOf(p) {
  if (/\.bmd$/i.test(p)) return 'model';
  if (RE_IMG.test(p)) return 'image';
  if (RE_PAL.test(p)) return 'pal';
  if (/\.(bca|btp|bta|bma)$/i.test(p)) return 'anim';
  if (/\.kcl$/i.test(p)) return 'col';
  return 'other';
}
const KINDS = ['vis', 'model', 'image', 'pal', 'anim', 'col', 'all'];
const inKind = (f, k) => k === 'all' || (k === 'vis' ? f.kind === 'model' || f.kind === 'image' || f.kind === 'pal' : f.kind === k);

export function init(ctx) {
  $ = ctx.$; api = ctx.api;
  const root = $('#romView').closest('.split');
  root.innerHTML = `
    <div class="side acats">
      <input id="romFind" type="search" placeholder="${esc(t('rom.find'))}">
      <div class="akinds" id="romKinds"></div>
      <div id="romCats" class="scroll"></div>
    </div>
    <div class="agal">
      <div class="vhead"><span id="romCrumb" class="crumb"></span><span id="romCount" class="hint" style="margin:0 0 0 auto"></span></div>
      <div id="romGrid" class="scroll agrid"><p class="hint" style="padding:16px">${esc(t('rom.reading'))}</p></div>
    </div>
    <div id="romView" class="romview scroll"><p class="hint">${esc(t('rom.pick'))}</p></div>`;
  $('#romFind').oninput = () => { st.q = $('#romFind').value.trim().toLowerCase(); render(); };
  load().catch(e => { $('#romGrid').innerHTML = `<p class="empty">${esc(e.message)}</p>`; });
}

async function load() {
  const rom = await romBytes();
  const top = walk(rom.subarray(u32(rom, 0x40), u32(rom, 0x40) + u32(rom, 0x44)), rom.subarray(u32(rom, 0x48), u32(rom, 0x48) + u32(rom, 0x4c)), rom, 0, '');
  files = [];
  for (const f of top) {
    files.push(f);
    if (/\.narc$/i.test(f.path)) {
      const sub = narc(f.data) || [];
      const an = f.path.split('/').pop();
      for (const s of sub) { const p = /^data\//.test(s.path) ? s.path : 'ARCHIVE/' + an.replace(/\.narc$/i, '') + '/' + s.path; files.push({ ...s, path: p, arc: an }); }
    }
  }
  byPath = new Map();
  for (const f of files) {
    f.kind = kindOf(f.path);
    const k = f.path.lastIndexOf('/');
    f.dir = f.path.slice(0, k + 1); f.name = f.path.slice(k + 1);
    if (!byPath.has(f.path)) byPath.set(f.path, f);
  }
  files = [...byPath.values()];
  files.sort((a, b) => a.path < b.path ? -1 : 1);
  st.cat = 'data/';
  render();
  // the model decoder (shared with the 3D view)
  import('./models.js').then(async m => { await m.initModels(rom); MM = m; pump(); }).catch(e => console.warn('models.js', e));
}
function walk(fnt, fat, data, base, prefix) {
  const out = [];
  const dir = (id, path) => {
    let off = u32(fnt, (id & 0xfff) * 8), fid = u16(fnt, (id & 0xfff) * 8 + 4);
    for (;;) {
      const l = fnt[off++];
      if (!l) break;
      const n = new TextDecoder('latin1').decode(fnt.subarray(off, off + (l & 0x7f)));
      off += l & 0x7f;
      if (l & 0x80) { const sub = u16(fnt, off); off += 2; dir(sub, path + n + '/'); }
      else { const s = u32(fat, fid * 8), e = u32(fat, fid * 8 + 4); out.push({ path: prefix + path + n, id: fid, data: data.subarray(base + s, base + e) }); fid++; }
    }
  };
  dir(0xf000, '');
  return out;
}
function narc(d) {
  let o = 16;
  if (String.fromCharCode(...d.subarray(o, o + 4)) !== 'BTAF') return null;
  const fat = d.subarray(o + 12, o + 12 + u16(d, o + 8) * 8); o += u32(d, o + 4);
  const fnt = d.subarray(o + 8, o + u32(d, o + 4)); o += u32(d, o + 4);
  return walk(fnt, fat, d, o + 8, '');
}
export function lz10(d, o = 0) {
  if (d[o] !== 0x10) return null;
  const n = d[o + 1] | d[o + 2] << 8 | d[o + 3] << 16;
  if (!n || n > 1 << 24 || n < d.length - o - 8) return null;
  const out = new Uint8Array(n);
  let i = o + 4, p = 0;
  while (p < n) {
    if (i >= d.length) return null;
    const f = d[i++];
    for (let b = 0; b < 8 && p < n; b++) {
      if (f & (0x80 >> b)) {
        if (i + 1 >= d.length) return null;
        const x = d[i] << 8 | d[i + 1]; i += 2;
        const len = (x >> 12) + 3, disp = (x & 0xfff) + 1;
        if (disp > p) return null;
        for (let k = 0; k < len && p < n; k++, p++) out[p] = out[p - disp];
      } else { if (i >= d.length) return null; out[p++] = d[i++]; }
    }
  }
  return out;
}
const unpacked = new WeakMap();
function unpack(d) {
  let r = unpacked.get(d);
  if (r) return r;
  r = [d, ''];
  if (d.length > 8 && d[0] === 0x4c && d[1] === 0x5a && d[2] === 0x37 && d[3] === 0x37) { const u = lz10(d, 4); if (u) r = [u, 'LZ77']; }
  else if (d[0] === 0x10) { const u = lz10(d); if (u) r = [u, 'LZ10']; }
  unpacked.set(d, r);
  return r;
}

// ---- the categories (the ROM's folders) ----
function render() { cats(); grid(); }
function cats() {
  const q = st.q, k = st.kind;
  const match = f => inKind(f, k) && (!q || f.path.toLowerCase().includes(q));
  const count = new Map();
  let total = 0;
  for (const f of files) {
    if (!match(f)) continue;
    total++;
    const parts = f.dir.split('/');
    let acc = '';
    for (let i = 0; i < parts.length - 1; i++) { acc += parts[i] + '/'; count.set(acc, (count.get(acc) || 0) + 1); }
  }
  const kc = Object.fromEntries(KINDS.map(x => [x, 0]));
  for (const f of files) if (!q || f.path.toLowerCase().includes(q)) for (const x of KINDS) if (inKind(f, x)) kc[x]++;
  $('#romKinds').innerHTML = KINDS.map(x => `<button data-k="${x}" class="${x === k ? 'on' : ''}">${esc(t('rom.k.' + x))}<i>${kc[x]}</i></button>`).join('');
  $('#romKinds').querySelectorAll('[data-k]').forEach(b => b.onclick = () => { st.kind = b.dataset.k; render(); });
  const dirs = [...count.keys()].sort();
  const rows = [`<div class="c ${st.cat === '' ? 'sel' : ''}" data-c="" style="--d:0"><span>${esc(t('rom.allFiles'))}</span><i>${total}</i></div>`];
  for (const d of dirs) {
    const parts = d.split('/').filter(Boolean);
    let shown = true, acc = '';
    for (let i = 0; i < parts.length - 1; i++) { acc += parts[i] + '/'; if (!open.has(acc) && !q) { shown = false; break; } }
    if (!shown) continue;
    const kids = dirs.some(x => x !== d && x.startsWith(d) && x.slice(d.length).split('/').length === 2);
    rows.push(`<div class="c ${st.cat === d ? 'sel' : ''}" data-c="${esc(d)}" style="--d:${parts.length}">${kids ? `<b data-t="${esc(d)}">${open.has(d) || q ? '▾' : '▸'}</b>` : '<b></b>'}<span>${esc(parts[parts.length - 1])}</span><i>${count.get(d)}</i></div>`);
  }
  const box = $('#romCats'), top = box.scrollTop;
  box.innerHTML = rows.join('');
  box.scrollTop = top;
  box.querySelectorAll('[data-t]').forEach(e => e.onclick = ev => { ev.stopPropagation(); const d = e.dataset.t; open.has(d) ? open.delete(d) : open.add(d); cats(); });
  box.querySelectorAll('[data-c]').forEach(e => e.onclick = () => { st.cat = e.dataset.c; if (st.cat) open.add(st.cat); render(); $('#romGrid').scrollTop = 0; });
}

// ---- the gallery ----
let io = null;
function grid() {
  const q = st.q, list = files.filter(f => f.path.startsWith(st.cat) && inKind(f, st.kind) && (!q || f.path.toLowerCase().includes(q)));
  $('#romCrumb').innerHTML = (st.cat ? st.cat.split('/').filter(Boolean) : [t('rom.allFiles')]).map(esc).join('<span class="sep">›</span>');
  $('#romCount').textContent = t('rom.nFiles', { n: list.length });
  const box = $('#romGrid');
  if (io) io.disconnect();
  queue.length = 0; want.clear();
  // a header for each folder of the category
  const groups = new Map();
  for (const f of list) { if (!groups.has(f.dir)) groups.set(f.dir, []); groups.get(f.dir).push(f); }
  const html = [];
  // small folders (one object each, like enemy/*): one grid, the folder on the card
  const flat = groups.size > 1 && list.length / groups.size < 6;
  const card = f => `<div class="card${f.path === st.sel ? ' sel' : ''}" data-p="${esc(f.path)}" title="${esc(f.path)}"><div class="th k-${f.kind}"><span>${esc(f.name.split('.').pop().slice(0, 4))}</span></div><div class="nm">${esc(f.name.replace(/\.(bmd|bin)$/i, ''))}</div><div class="sz">${flat ? esc(f.dir.slice(st.cat.length).replace(/\/$/, '') || t('rom.k1.' + f.kind)) : esc(t('rom.k1.' + f.kind))} · ${kb(f.data.length)}</div></div>`;
  if (flat) html.push('<div class="cards" style="padding-top:12px">', ...list.map(card), '</div>');
  else for (const [d, fs] of groups) {
    if (groups.size > 1 || d !== st.cat) html.push(`<h4>${esc(d.slice(st.cat.length) || d)}<i>${fs.length}</i></h4>`);
    html.push('<div class="cards">', ...fs.map(card), '</div>');
  }
  box.innerHTML = html.join('') || `<p class="hint" style="padding:16px">${esc(t('rom.none'))}</p>`;
  io = new IntersectionObserver(es => {
    for (const e of es) { const p = e.target.dataset.p; if (e.isIntersecting) { if (!want.has(p)) { want.add(p); queue.push(e.target); } } else want.delete(p); }
    pump();
  }, { root: box, rootMargin: '300px 0px' });
  box.querySelectorAll('.card').forEach(c => {
    const th = thumbs.get(c.dataset.p);
    if (th) put(c, th); else if (c.querySelector('.th.k-model, .th.k-image, .th.k-pal')) io.observe(c);
    c.onclick = () => pick(c.dataset.p);
  });
}
function pick(p) {
  st.sel = p;
  $('#romGrid').querySelectorAll('.card.sel').forEach(c => c.classList.remove('sel'));
  $('#romGrid').querySelector(`.card[data-p="${CSS.escape(p)}"]`)?.classList.add('sel');
  show(byPath.get(p));
}

// ---- thumbnails: one per frame budget, visible cards first ----
const TH = 160;
const thumbs = new Map(); // path -> canvas | false
const queue = [], want = new Set();
let pumping = false;
function put(card, cv) {
  const th = card.querySelector('.th');
  if (!th || cv === false) { if (th) th.classList.add('bad'); return; }
  th.textContent = ''; th.classList.add('has');
  th.appendChild(cv.parentNode ? cloneCv(cv) : cv);
}
function cloneCv(cv) { const c = document.createElement('canvas'); c.width = cv.width; c.height = cv.height; c.getContext('2d').drawImage(cv, 0, 0); return c; }
function pump() {
  if (pumping) return;
  pumping = true;
  const step = () => {
    const t0 = performance.now();
    while (queue.length && performance.now() - t0 < 10) {
      const card = queue.shift(), p = card.dataset.p;
      if (!want.has(p) || !card.isConnected) continue;
      const f = byPath.get(p);
      if (f.kind === 'model' && !MM) { queue.push(card); break; }
      let cv = thumbs.get(p);
      if (cv === undefined) { try { cv = thumbOf(f); } catch (e) { console.warn(p, e); cv = false; } thumbs.set(p, cv || false); }
      want.delete(p);
      put(card, cv || false);
    }
    if (queue.length && !(queue.every(c => byPath.get(c.dataset.p).kind === 'model') && !MM)) requestAnimationFrame(step);
    else pumping = false;
  };
  requestAnimationFrame(step);
}
function thumbOf(f) {
  if (f.kind === 'model') return modelThumb(f);
  if (f.kind === 'pal') { const p = palOf(unpack(f.data)[0]); const rows = Math.max(1, Math.ceil(p.length / 16)); return fitCanvas(16, rows, px => { for (let k = 0; k < p.length; k++) px[k] = rgba(p[k]); }); }
  if (f.kind === 'image') { const im = tileImage(f, defaults(f)); return im && fitCanvas(im.w, im.h, px => px.set(im.px)); }
  return false;
}
function fitCanvas(w, h, put) {
  const src = canvas(w, h, put, 1);
  const k = Math.min(TH / w, TH / h), W = Math.max(1, Math.round(w * k)), H = Math.max(1, Math.round(h * k));
  const c = document.createElement('canvas'); c.width = W; c.height = H;
  const x = c.getContext('2d'); x.imageSmoothingEnabled = k < 1; x.drawImage(src, 0, 0, W, H);
  return c;
}
let TR = null;
function lights(sc) {
  MM.dsLights(sc);
}
function frameCam(cam, obj, dir = new THREE.Vector3(0.75, 0.45, 1)) {
  obj.updateMatrixWorld(true);
  const box = new THREE.Box3().setFromObject(obj);
  if (box.isEmpty()) box.set(new THREE.Vector3(-50, -50, -50), new THREE.Vector3(50, 50, 50));
  const s = box.getBoundingSphere(new THREE.Sphere());
  const r = Math.max(1, s.radius), d = r / Math.sin(THREE.MathUtils.degToRad(cam.fov) / 2) * 1.02;
  cam.position.copy(s.center).addScaledVector(dir.normalize(), d);
  cam.near = Math.max(0.5, d - r * 2.5); cam.far = d + r * 3;
  cam.lookAt(s.center); cam.updateProjectionMatrix();
  return s;
}
function modelThumb(f) {
  const m = MM.createModel(f.path);
  if (!m) return false;
  if (!TR) {
    const r = new THREE.WebGLRenderer({ antialias: true, alpha: true, preserveDrawingBuffer: true });
    r.setPixelRatio(1); r.setSize(TH, TH, false); r.outputColorSpace = THREE.SRGBColorSpace;
    const sc = new THREE.Scene(); lights(sc);
    TR = { r, sc, cam: new THREE.PerspectiveCamera(30, 1, 1, 1e6) };
  }
  TR.sc.add(m.object);
  frameCam(TR.cam, m.object);
  TR.r.render(TR.sc, TR.cam);
  TR.sc.remove(m.object);
  const c = document.createElement('canvas'); c.width = c.height = TH;
  c.getContext('2d').drawImage(TR.r.domElement, 0, 0);
  return c;
}

// ---- drawing (2D) ----
const c555 = h => { const r = h & 31, g = (h >> 5) & 31, b = (h >> 10) & 31; return [r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2]; };
const rgba = (h, a = 255) => { const [r, g, b] = c555(h); return (a << 24 | b << 16 | g << 8 | r) >>> 0; };
function canvas(w, h, put, scale = 2) {
  const cv = document.createElement('canvas');
  cv.width = w; cv.height = h;
  cv.style.width = w * scale + 'px'; cv.style.height = h * scale + 'px';
  const ctx = cv.getContext('2d'), img = ctx.createImageData(w, h);
  put(new Uint32Array(img.data.buffer));
  ctx.putImageData(img, 0, 0);
  return cv;
}
function palOf(d) { const p = new Uint16Array(d.length >> 1); for (let k = 0; k < p.length; k++) p[k] = u16(d, k * 2); return p; }
function sibling(path, kind) {
  // its palette / sheet: the same base name first, else any of the folder
  const dir = path.slice(0, path.lastIndexOf('/') + 1), base = path.replace(/(_\d+)?(_ncg|_ncl|_nsc|_icg|_icl|_isc)?\.(bin|ncg|ncl|nsc)$/i, '');
  const re = kind === 'ncl' ? RE_PAL : /(_ncg|_icg)\.bin$|\.ncg$/i;
  const same = files.filter(f => f.dir === dir && re.test(f.path));
  same.sort((a, b) => (b.path.startsWith(base) ? 1 : 0) - (a.path.startsWith(base) ? 1 : 0));
  return same;
}
function defaults(f) {
  const pals = sibling(f.path, 'ncl'), sheets = RE_SCR.test(f.path) ? sibling(f.path, 'ncg') : [];
  const pal = pals[0] ? palOf(unpack(pals[0].data)[0]) : null;
  // 8 bpp: the minimap's (icg/isc), or a 256-colour palette whose screen keeps palette row 0
  let b8 = /_i(cg|sc)\.bin$/i.test(f.path);
  if (!b8 && pal && pal.length > 16) {
    const scr = RE_SCR.test(f.path) ? unpack(f.data)[0] : null;
    if (scr) { let rows = 0; for (let e = 0; e < scr.length >> 1; e++) rows |= 1 << (u16(scr, e * 2) >> 12); b8 = rows === 1; }
    else b8 = pal.length >= 256;
  }
  return { pal, pk: pals.length ? 0 : -1, sheet: sheets[0] ? unpack(sheets[0].data)[0] : null, row: 0, b8, tw: 32 };
}
function tileImage(f, o) {
  const d = unpack(f.data)[0], isScr = RE_SCR.test(f.path);
  const { pal, row, b8, tw } = o;
  const col = k => pal ? rgba(pal[(b8 ? k : row * 16 + k) % pal.length] || 0) : (0xff000000 | (k * (b8 ? 1 : 17)) * 0x10101) >>> 0;
  const sheet = isScr ? o.sheet : d;
  if (!sheet) return null;
  const tb = b8 ? 64 : 32;
  const texel = (ti, x, y) => { if (b8) return sheet[ti * 64 + y * 8 + x] || 0; const b = sheet[ti * 32 + y * 4 + (x >> 1)] || 0; return x & 1 ? b >> 4 : b & 15; };
  if (!isScr) {
    const n = Math.floor(d.length / tb), W = tw * 8, H = Math.max(8, Math.ceil(n / tw) * 8), px = new Uint32Array(W * H);
    for (let ti = 0; ti < n; ti++) for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) { const c = texel(ti, x, y); if (c) px[((ti / tw | 0) * 8 + y) * W + (ti % tw) * 8 + x] = col(c); }
    return { w: W, h: H, px, n };
  }
  const n = d.length >> 1, w = n >= 1024 ? 32 : Math.min(32, n), h = Math.max(1, Math.ceil(n / w)), W = w * 8, H = h * 8, px = new Uint32Array(W * H);
  for (let e = 0; e < n; e++) {
    const m = u16(d, e * 2), ti = m & 1023, hf = m & 0x400, vf = m & 0x800, pr = m >> 12;
    for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) {
      const c = texel(ti, hf ? 7 - x : x, vf ? 7 - y : y);
      if (!c) continue;
      px[((e / w | 0) * 8 + y) * W + (e % w) * 8 + x] = pal ? rgba(pal[(b8 ? c : pr * 16 + c) % pal.length] || 0) : col(c);
    }
  }
  return { w: W, h: H, px, n };
}

// ---- the side pane ----
function show(f, from) {
  if (!f) return;
  const v = $('#romView');
  stopViewer();
  const [d, how] = unpack(f.data);
  const name = f.path;
  const head = `<h3>${esc(f.name)}</h3><div class="meta">${esc(f.dir)}<br>${esc(t('rom.meta', { id: f.id, size: kb(f.data.length) }))}${how ? ` · ${how} → ${kb(d.length)}` : ''}${f.arc ? ` · ${esc(t('rom.inArchive', { name: f.arc }))}` : ''}${from ? ` · ${esc(t('rom.inArchive', { name: from }))}` : ''}</div>`;
  const magic = String.fromCharCode(...d.subarray(0, 4));
  if (magic === 'NARC') {
    const sub = narc(d) || [];
    v.innerHTML = head + `<p class="hint">${esc(t('rom.archive', { n: sub.length }))}</p><div id="narcList"></div>`;
    $('#narcList').innerHTML = sub.map((s, k) => `<div class="f" data-k="${k}">${esc(s.path)} <span class="hint">${kb(s.data.length)}</span></div>`).join('');
    $('#narcList').querySelectorAll('[data-k]').forEach(e => e.onclick = () => { const s = sub[+e.dataset.k]; const g = byPath.get(s.path); if (g) { st.cat = g.dir; render(); pick(g.path); } else show({ ...s, name: s.path.split('/').pop(), dir: name + '/' }, name); });
    return;
  }
  if (f.kind === 'model') return showModel(v, head, f, d);
  if (f.kind === 'pal') {
    const p = palOf(d);
    const rows = Math.ceil(p.length / 16);
    v.innerHTML = head + `<p class="hint">${esc(t('rom.colours', { n: p.length, rows }))}</p>`;
    v.appendChild(canvas(16, rows, px => { for (let k = 0; k < p.length; k++) px[k] = rgba(p[k]); }, 18));
    return;
  }
  if (f.kind === 'image') return showTiles(v, head, f);
  const n = Math.min(d.length, 4096);
  let h = '';
  for (let o = 0; o < n; o += 16) {
    const b = [...d.subarray(o, Math.min(o + 16, n))];
    h += o.toString(16).padStart(6, '0') + '  ' + b.map(x => x.toString(16).padStart(2, '0')).join(' ').padEnd(48) + '  ' + b.map(x => x >= 32 && x < 127 ? String.fromCharCode(x) : '.').join('') + '\n';
  }
  v.innerHTML = head + `<pre class="hex">${esc(h)}${d.length > n ? '…' : ''}</pre>`;
}
function showTiles(v, head, f) {
  const isScr = RE_SCR.test(f.path);
  const pals = sibling(f.path, 'ncl'), sheets = isScr ? sibling(f.path, 'ncg') : [];
  const o = defaults(f);
  v.innerHTML = head + `<div class="toolbar">
    <label>${esc(t('rom.palette'))} <select id="rtPal">${pals.map((p, k) => `<option value="${k}">${esc(p.name)}</option>`).join('')}<option value="-1">${esc(t('rom.grey'))}</option></select></label>
    ${isScr ? `<label>${esc(t('rom.sheet'))} <select id="rtSheet">${sheets.map((p, k) => `<option value="${k}">${esc(p.name)}</option>`).join('')}</select></label>` : ''}
    <label>${esc(t('rom.row'))} <input id="rtRow" type="number" min="0" max="15" value="0" style="width:48px"></label>
    <label class="chk"><input type="checkbox" id="rt8" ${o.b8 ? 'checked' : ''}><span>8 bpp</span></label>
    ${isScr ? '' : `<label>${esc(t('rom.perLine'))} <select id="rtW"><option>8</option><option>16</option><option selected>32</option><option>64</option></select></label>`}
    </div><div id="rtOut"></div>`;
  const draw = () => {
    const pk = +$('#rtPal').value;
    const opt = { pal: pk >= 0 && pals[pk] ? palOf(unpack(pals[pk].data)[0]) : null, row: +$('#rtRow').value, b8: $('#rt8').checked, tw: isScr ? 32 : +$('#rtW').value,
      sheet: isScr && sheets[+$('#rtSheet').value] ? unpack(sheets[+$('#rtSheet').value].data)[0] : null };
    const out = $('#rtOut');
    const im = tileImage(f, opt);
    if (!im) { out.innerHTML = `<p class="hint">${esc(t('rom.noSheet'))}</p>`; return; }
    out.innerHTML = '';
    const sc = Math.max(1, Math.min(3, Math.floor(380 / im.w)));
    out.appendChild(canvas(im.w, im.h, px => px.set(im.px), sc));
    if (!isScr) out.insertAdjacentHTML('beforeend', `<p class="hint">${esc(t('rom.tiles', { n: im.n }))}</p>`);
  };
  v.querySelectorAll('select, input').forEach(e => e.onchange = draw);
  draw();
}

// ---- BMD: the 3D viewer, then its textures ----
let V = null;
function viewer() {
  if (V) return V;
  const r = new THREE.WebGLRenderer({ antialias: true });
  r.outputColorSpace = THREE.SRGBColorSpace;
  r.setPixelRatio(Math.min(2, devicePixelRatio));
  const sc = new THREE.Scene();
  sc.background = new THREE.Color(0x15171b);
  lights(sc);
  const grid = new THREE.GridHelper(1, 20, 0x3a3f48, 0x24272d);
  sc.add(grid);
  const cam = new THREE.PerspectiveCamera(35, 1, 1, 1e6);
  const ctl = new OrbitControls(cam, r.domElement);
  ctl.enableDamping = true; ctl.dampingFactor = 0.12; ctl.autoRotateSpeed = 1.6;
  const wire = new THREE.MeshBasicMaterial({ color: 0xffc83d, wireframe: true });
  V = { r, sc, cam, ctl, grid, wire, m: null, f: null, play: true, t: 0, last: 0, raf: 0, ro: null, host: null, until: 0 };
  ctl.addEventListener('change', () => kick());
  ctl.addEventListener('start', () => { V.until = Infinity; kick(); });
  ctl.addEventListener('end', () => { V.until = performance.now() + 1500; });
  V.ro = new ResizeObserver(() => { if (!V.host) return; const w = V.host.clientWidth, h = V.host.clientHeight; if (w && h) { r.setSize(w, h, false); cam.aspect = w / h; cam.updateProjectionMatrix(); kick(); } });
  return V;
}
function kick() {
  if (!V || V.raf || !V.host) return;
  V.raf = requestAnimationFrame(tick);
}
function tick(now) {
  V.raf = 0;
  if (!V.host || !V.host.isConnected) return;
  const dt = Math.min(0.1, (now - (V.last || now)) / 1000); V.last = now;
  const anim = V.m && V.m.setFrame && V.play;
  if (anim) { V.t += dt * 30; V.m.setFrame(V.t); const fr = $('#mvFrame'); if (fr) fr.textContent = `${Math.floor(V.t) % V.m.frames} / ${V.m.frames}`; }
  V.ctl.update(dt);
  V.r.render(V.sc, V.cam);
  // keeps drawing only while something moves (and the tab is on screen)
  if (visible() && (anim || V.ctl.autoRotate || now < V.until)) kick();
  else V.last = 0;
}
function stopViewer() { if (V) { if (V.raf) cancelAnimationFrame(V.raf); V.raf = 0; if (V.host) V.ro.unobserve(V.host); V.host = null; } }
function setModel(f, bca) {
  if (V.m) { V.sc.remove(V.m.object); V.m = null; }
  const m = MM.createModel(f.path, { bca });
  if (!m) return null;
  V.m = m; V.f = f; V.t = 0;
  V.sc.add(m.object);
  return m;
}
function recentre() {
  if (!V.m) return;
  // framed on the rest pose (a skinned copy's bounds are in bone space)
  const rest = V.m.setFrame ? MM.createModel(V.f.path) : V.m;
  const s = frameCam(V.cam, rest.object, new THREE.Vector3(0.8, 0.5, 1.2));
  V.ctl.target.copy(s.center);
  V.cam.far = s.radius * 60; V.cam.near = Math.max(0.5, s.radius / 200); V.cam.updateProjectionMatrix();
  const box = new THREE.Box3().setFromObject(rest.object);
  V.grid.scale.setScalar(Math.max(10, s.radius * 4));
  V.grid.position.set(s.center.x, box.isEmpty() ? 0 : box.min.y, s.center.z);
  V.ctl.update();
  V.until = performance.now() + 300;
  kick();
}
function showModel(v, head, f, d) {
  // the animations of its folder, the likely idle one first
  const anims = files.filter(x => x.dir === f.dir && /\.bca$/i.test(x.path));
  const base = f.name.replace(/(_model)?\.bmd$/i, '');
  anims.sort((a, b) => (b.name.startsWith(base) ? 1 : 0) - (a.name.startsWith(base) ? 1 : 0) || (/wait|idle|stand|walk/.test(b.name) ? 1 : 0) - (/wait|idle|stand|walk/.test(a.name) ? 1 : 0) || (a.name < b.name ? -1 : 1));
  v.innerHTML = head + `<div class="mview"><div id="mvHost" class="mvhost"></div>
    <div class="mvbar">
      <select id="mvAnim" title="${esc(t('rom.anim'))}"><option value="">${esc(t('rom.restPose'))}</option>${anims.map(a => `<option value="${esc(a.path)}">${esc(a.name.replace(/\.bca$/i, ''))}</option>`).join('')}</select>
      <button id="mvPlay" class="ico" title="${esc(t('rom.play'))}"><svg><use href="#i-pause"/></svg></button>
      <span id="mvFrame" class="mono hint" style="margin:0"></span>
      <span style="flex:1"></span>
      <button id="mvRot">${esc(t('rom.rotate'))}</button>
      <button id="mvWire">${esc(t('rom.wire'))}</button>
      <button id="mvFit">${esc(t('rom.fit'))}</button>
    </div></div><div id="mvInfo" class="meta"></div><div id="mvTex"></div>`;
  if (!MM) { $('#mvHost').innerHTML = `<p class="hint" style="padding:12px">${esc(t('rom.reading'))}</p>`; const w = setInterval(() => { if (MM && st.sel === f.path) { clearInterval(w); show(f); } else if (st.sel !== f.path) clearInterval(w); }, 200); textures($('#mvTex'), d); return; }
  const W = viewer();
  W.host = $('#mvHost');
  W.host.appendChild(W.r.domElement);
  W.ro.observe(W.host);
  W.sc.overrideMaterial = null;
  W.ctl.autoRotate = false;
  const info = () => { const i = W.m && W.m.info; $('#mvInfo').textContent = i ? t('rom.modelInfo', { b: i.bones, m: i.meshes, tr: i.tris, tx: i.textures }) + (W.m.frames ? ' · ' + t('rom.frames', { n: W.m.frames }) : '') : t('rom.badBmd'); };
  const sel = $('#mvAnim');
  const pre = anims.find(a => a.name.startsWith(base) && /wait|idle|stand/.test(a.name)) || anims.find(a => /wait|idle|stand/.test(a.name));
  if (pre) sel.value = pre.path;
  const load = () => { setModel(f, sel.value || undefined); info(); kick(); };
  sel.onchange = load;
  load();
  recentre();
  $('#mvPlay').onclick = () => { W.play = !W.play; $('#mvPlay').innerHTML = `<svg><use href="#i-${W.play ? 'pause' : 'play'}"/></svg>`; kick(); };
  $('#mvPlay').innerHTML = `<svg><use href="#i-${W.play ? 'pause' : 'play'}"/></svg>`;
  $('#mvRot').onclick = () => { W.ctl.autoRotate = !W.ctl.autoRotate; $('#mvRot').classList.toggle('on', W.ctl.autoRotate); kick(); };
  $('#mvWire').onclick = () => { W.sc.overrideMaterial = W.sc.overrideMaterial ? null : W.wire; $('#mvWire').classList.toggle('on', !!W.sc.overrideMaterial); kick(); };
  $('#mvFit').onclick = recentre;
  textures($('#mvTex'), d);
}
const FMT = () => ['—', 'A3I5', t('fmt.c4'), t('fmt.c16'), t('fmt.c256'), t('fmt.4x4'), 'A5I3', t('fmt.direct')];
function cstr(d, o) { let s = ''; while (o < d.length && d[o]) s += String.fromCharCode(d[o++]); return s; }
export function decodeTex(fmt, w, h, tex, pal, c0t) {
  const px = new Uint32Array(w * h);
  const P = k => pal && k < pal.length ? pal[k] : 0;
  for (let p = 0; p < w * h; p++) {
    let o;
    switch (fmt) {
      case 1: o = tex[p]; px[p] = rgba(P(o & 31), ((o >> 5) * 255 / 7) | 0); break;
      case 2: o = (tex[p >> 2] >> ((p & 3) * 2)) & 3; px[p] = o || !c0t ? rgba(P(o)) : 0; break;
      case 3: o = (tex[p >> 1] >> ((p & 1) * 4)) & 15; px[p] = o || !c0t ? rgba(P(o)) : 0; break;
      case 4: o = tex[p]; px[p] = o || !c0t ? rgba(P(o)) : 0; break;
      case 6: o = tex[p]; px[p] = rgba(P(o & 7), ((o >> 3) * 255 / 31) | 0); break;
      case 7: o = u16(tex, p * 2); px[p] = o & 0x8000 ? rgba(o) : 0; break;
    }
  }
  if (fmt === 5) {
    const bw = w >> 2, pidx0 = (w * h) >> 2;
    const mix = (a, b, wa, wb, s) => { const A = c555(a), B = c555(b); return [0, 1, 2].map(k => ((A[k] * wa + B[k] * wb) / s) | 0); };
    const toPx = ([r, g, b]) => (0xff000000 | b << 16 | g << 8 | r) >>> 0;
    for (let by = 0; by < h >> 2; by++) for (let bx = 0; bx < bw; bx++) {
      const blk = by * bw + bx, word = u32(tex, blk * 4), pi = u16(tex, pidx0 + blk * 2);
      const po = (pi & 0x3fff) * 2, mode = pi >> 14;
      const c0 = P(po), c1 = P(po + 1);
      const cs = [rgba(c0), rgba(c1), 0, 0];
      if (mode === 0) cs[2] = rgba(P(po + 2));
      else if (mode === 1) cs[2] = toPx(mix(c0, c1, 1, 1, 2));
      else if (mode === 2) { cs[2] = rgba(P(po + 2)); cs[3] = rgba(P(po + 3)); }
      else { cs[2] = toPx(mix(c0, c1, 5, 3, 8)); cs[3] = toPx(mix(c0, c1, 3, 5, 8)); }
      for (let y = 0; y < 4; y++) for (let x = 0; x < 4; x++) px[(by * 4 + y) * w + bx * 4 + x] = cs[(word >> ((y * 4 + x) * 2)) & 3];
    }
  }
  return px;
}
function textures(v, d) {
  const nTex = u32(d, 0x14), oTex = u32(d, 0x18), nPal = u32(d, 0x1c), oPal = u32(d, 0x20), nMat = u32(d, 0x24), oMat = u32(d, 0x28);
  if (nTex > 512 || oTex > d.length || nPal > 512 || oPal > d.length) { v.innerHTML = `<p class="hint">${esc(t('rom.badBmd'))}</p>`; return; }
  const pals = [];
  for (let k = 0; k < nPal; k++) { const e = oPal + k * 16; pals.push({ name: cstr(d, u32(d, e)), data: d.subarray(u32(d, e + 4), u32(d, e + 4) + u32(d, e + 8)) }); }
  const pairs = new Map(); // tex -> pal, from the materials
  for (let k = 0; k < Math.min(nMat, 512); k++) {
    const e = oMat + k * 48, tx = u32(d, e + 4), p = u32(d, e + 8);
    if (tx !== 0xffffffff && !pairs.has(tx)) pairs.set(tx, p);
  }
  const box = document.createElement('div');
  box.className = 'texs';
  for (let k = 0; k < nTex; k++) {
    const e = oTex + k * 20;
    const name = cstr(d, u32(d, e)), off = u32(d, e + 4), size = u32(d, e + 8);
    const par = u32(d, e + 16);
    const w = u16(d, e + 12) || 8 << ((par >> 20) & 7), h = u16(d, e + 14) || 8 << ((par >> 23) & 7);
    const fmt = (par >> 26) & 7, c0t = (par >> 29) & 1;
    const pk = pairs.has(k) ? pairs.get(k) : pals.findIndex(p => p.name === name + '_pl' || p.name.startsWith(name));
    const pal = pk >= 0 && pals[pk] ? palOf(pals[pk].data) : null;
    const fig = document.createElement('figure');
    if (w > 1024 || h > 1024 || off + (fmt === 5 ? size + (size >> 1) : size) > d.length) { fig.innerHTML = `<figcaption>${esc(t('rom.badEntry', { name }))}</figcaption>`; box.appendChild(fig); continue; }
    // (4x4: the BMD's size counts the texels; their palette indices follow, size / 2 bytes)
    const px = decodeTex(fmt, w, h, d.subarray(off, off + (fmt === 5 ? size + (size >> 1) : size)), pal, c0t);
    const sc = Math.max(1, Math.min(3, Math.floor(96 / Math.max(w, h))));
    fig.appendChild(canvas(w, h, out => out.set(px), sc));
    fig.insertAdjacentHTML('beforeend', `<figcaption>${esc(name)}<br>${w}×${h} · ${FMT()[fmt]}${c0t ? ' · ' + esc(t('rom.c0')) : ''}${pal || fmt === 7 ? '' : `<br><span class="bad">${esc(t('rom.texPal', { p: t('rom.noPal') }))}</span>`}</figcaption>`);
    box.appendChild(fig);
  }
  v.innerHTML = `<h4 class="sub">${esc(t('rom.bmdSummary', { t: nTex, p: nPal, m: nMat }))}</h4>`;
  v.appendChild(box);
}
