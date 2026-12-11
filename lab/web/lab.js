// Coop Lab: the page. A live link (WebSocket) brings each console's screens
// and state as they happen and takes the keys back; the screens are WebGL
// textures (RGB565 as the emulator gives it, no conversion here). The
// workbench is a tiling layout (ui/layout.js) of views; words in i18n/.
import { t, t2, list, apply as applyI18n, setLang, getLang, onLang, LANGS } from './ui/i18n.js';
import { Layout } from './ui/layout.js';
import { showMenu } from './ui/menu.js';

const $ = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => [...r.querySelectorAll(s)];
const sleep = ms => new Promise(r => setTimeout(r, ms));
const css = getComputedStyle(document.documentElement);
export const PC = [1, 2, 3, 4].map(k => css.getPropertyValue('--p' + k).trim()); // green, red, blue, yellow
const store = {
  get(k, d) { try { const v = localStorage.getItem('cooplab.' + k); return v == null ? d : JSON.parse(v); } catch { return d; } },
  set(k, v) { try { localStorage.setItem('cooplab.' + k, JSON.stringify(v)); } catch {} },
};
const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const setText = (el, s) => { if (el && el.textContent !== s) el.textContent = s; };

// the levels, by id (the game's order); their names follow the language
export const LEVELS = [...list('levels')];
export const levelName = l => (l < 0 || l === 255 ? '—' : LEVELS[l] || t('level.n', { n: l }));
export const CHARS = ['Mario', 'Luigi', 'Wario', 'Yoshi'];

// ---------- server ----------
export async function api(path, params = {}, method = 'GET') {
  const q = new URLSearchParams(params).toString();
  const r = await fetch('/api/' + path + (q ? '?' + q : ''), { method });
  const ty = r.headers.get('content-type') || '';
  return ty.includes('json') ? r.json() : r.arrayBuffer();
}
export const post = (p, a) => api(p, a, 'POST');
let layout = null;
export const S = { st: null, sel: store.get('sel', 0), n: 0, stT: 0, holds: {} };
// S.tab: the old single-tab API, kept for world.js ('world' while the 3D view shows)
Object.defineProperty(S, 'tab', {
  get() { if (!layout) return ''; if (layout.isVisible('world')) return 'world'; const g = layout.focus; return g && g.active ? g.active : ''; },
  set(v) { if (layout && v) layout.show(v === 'screen' ? 'big' : v); },
});
export const isVisible = id => !!layout && layout.isVisible(id) && !document.hidden;
window.lab = { S, api, post, isVisible };
const listeners = new Set(); // (telemetry, previous), each message
export const onState = f => listeners.add(f);

function toast(s) {
  const e = $('#toast');
  e.textContent = s;
  e.classList.add('on');
  clearTimeout(toast.t);
  toast.t = setTimeout(() => e.classList.remove('on'), 2400);
}

// ---------- screens (WebGL) ----------
// One texture 256x384 (top screen over the bottom one); drawn stacked or side by side.
class Screen {
  constructor(cv) {
    this.cv = cv;
    this.mode = 'stack';
    this.px = null;
    const gl = this.gl = cv.getContext('webgl', { antialias: false, alpha: false, preserveDrawingBuffer: false });
    const sh = (ty, src) => { const s = gl.createShader(ty); gl.shaderSource(s, src); gl.compileShader(s); return s; };
    const p = gl.createProgram();
    gl.attachShader(p, sh(gl.VERTEX_SHADER, 'attribute vec4 a;varying vec2 v;void main(){v=a.zw;gl_Position=vec4(a.xy,0.,1.);}'));
    gl.attachShader(p, sh(gl.FRAGMENT_SHADER, 'precision mediump float;varying vec2 v;uniform sampler2D t;void main(){gl_FragColor=texture2D(t,v);}'));
    gl.linkProgram(p);
    gl.useProgram(p);
    gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
    const a = gl.getAttribLocation(p, 'a');
    gl.enableVertexAttribArray(a);
    gl.vertexAttribPointer(a, 4, gl.FLOAT, false, 0, 0);
    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 2);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, 256, 384, 0, gl.RGB, gl.UNSIGNED_SHORT_5_6_5, null);
    this.geo();
  }
  geo() {
    const gl = this.gl, side = this.mode === 'side';
    // quad: left, right, top, bottom (clip space), texture rows from vt to vb
    const q = (xl, xr, yt, yb, vt, vb) => [xl, yt, 0, vt, xr, yt, 1, vt, xl, yb, 0, vb, xr, yt, 1, vt, xr, yb, 1, vb, xl, yb, 0, vb];
    const v = side ? [...q(-1, 0, 1, -1, 0, 0.5), ...q(0, 1, 1, -1, 0.5, 1)] : [...q(-1, 1, 1, 0, 0, 0.5), ...q(-1, 1, 0, -1, 0.5, 1)];
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(v), gl.STATIC_DRAW);
    gl.viewport(0, 0, this.cv.width, this.cv.height);
  }
  setMode(m) {
    if (m === this.mode) return;
    this.mode = m;
    this.cv.width = m === 'side' ? 512 : 256;
    this.cv.height = m === 'side' ? 192 : 384;
    this.geo();
    if (this.px) this.draw(this.px);
  }
  draw(px) {
    const gl = this.gl;
    this.px = px;
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 256, 384, gl.RGB, gl.UNSIGNED_SHORT_5_6_5, px);
    gl.drawArrays(gl.TRIANGLES, 0, 12);
  }
}
const screens = []; // {el, scr, lv, f}
let big = null;
function buildScreens(n) {
  const g = $('#dsGrid');
  g.innerHTML = '';
  screens.length = 0;
  for (let i = 0; i < n; i++) {
    const el = document.createElement('div');
    el.className = 'ds';
    el.style.setProperty('--pc', PC[i]);
    el.innerHTML = `<div class="bar"><b>P${i + 1}</b><span class="lv"></span><span class="f"></span></div><canvas width="256" height="384"></canvas>`;
    g.appendChild(el);
    const cv = $('canvas', el);
    const scr = new Screen(cv);
    screens.push({ el, scr, lv: $('.lv', el), f: $('.f', el) });
    el.addEventListener('pointerdown', () => select(i));
    el.addEventListener('dblclick', () => layout.show('big'));
    touchOn(scr, () => i);
  }
  if (!n) g.innerHTML = `<div class="empty">${esc(t('scr.none'))}</div>`;
  markSel();
  subscribe();
  fitSoon();
}
function touchOn(scr, who) {
  const cv = scr.cv;
  let down = false, i = 0;
  // the bottom screen's pixel under the pointer, or null (on the top one)
  const at = (e, clamp) => {
    const r = cv.getBoundingClientRect();
    let x, y;
    if (scr.mode === 'side') { x = (e.clientX - r.left) / r.width * 512 - 256; y = (e.clientY - r.top) / r.height * 192; }
    else { x = (e.clientX - r.left) / r.width * 256; y = (e.clientY - r.top) / r.height * 384 - 192; }
    if (!clamp && (x < 0 || y < 0)) return null;
    return [Math.max(0, Math.min(255, Math.floor(x))), Math.max(0, Math.min(191, Math.floor(y)))];
  };
  cv.addEventListener('pointerdown', e => {
    const p = at(e);
    if (!p) return;
    i = who();
    down = true;
    cv.setPointerCapture(e.pointerId);
    link.send(`tc ${i} ${p[0]} ${p[1]}`);
  });
  cv.addEventListener('pointermove', e => { if (down) { const p = at(e, true); link.send(`tc ${i} ${p[0]} ${p[1]}`); } });
  const up = () => { if (down) { down = false; link.send(`tc ${i} -1 -1`); } };
  cv.addEventListener('pointerup', up);
  cv.addEventListener('pointercancel', up);
}

// fit DS screens in their box: the arrangement (columns) and each DS's
// stacking that give the biggest picture, keeping 256x384 (or 512x192)
const BAR = 22, GAP = 8;
function bestFit(W, H, n, arr, mode, integer, bar) {
  let best = null;
  const modes = mode === 'auto' ? ['stack', 'side'] : [mode];
  const colsOf = arr === 'row' ? [n] : arr === 'col' ? [1] : arr === 'grid' ? [Math.min(n, 2)] : Array.from({ length: n }, (_, k) => k + 1);
  for (const m of modes) {
    const bw = m === 'side' ? 512 : 256, bh = m === 'side' ? 192 : 384;
    for (const cols of colsOf) {
      const rows = Math.ceil(n / cols);
      let w = Math.min((W - GAP * (cols - 1)) / cols, ((H - GAP * (rows - 1)) / rows - bar) * bw / bh);
      if (integer && w >= bw) w = Math.floor(w / bw) * bw;
      w = Math.floor(w);
      if (w < 40) w = 40;
      const score = w * w * bh / bw - (cols * rows - n) * 0.01; // prefer fewer empty cells on ties
      if (!best || score > best.score + 0.5) best = { score, w, h: Math.round(w * bh / bw), cols, mode: m };
    }
  }
  return best;
}
const fitOpts = {
  screens: { arr: store.get('dsArr', 'auto'), mode: store.get('dsMode', 'auto'), integer: store.get('dsInt', false) },
  big: { mode: store.get('bigMode', 'auto'), integer: store.get('bigInt', false) },
};
let fitQ = 0;
function fitSoon() { if (!fitQ) fitQ = requestAnimationFrame(() => { fitQ = 0; fitScreens(); }); }
function fitScreens() {
  const g = $('#dsGrid');
  if (screens.length && g.clientWidth) {
    const o = fitOpts.screens, f = bestFit(g.clientWidth - 16, g.clientHeight - 16, screens.length, o.arr, o.mode, o.integer, BAR);
    g.style.gridTemplateColumns = `repeat(${f.cols}, ${f.w}px)`;
    for (const s of screens) { s.scr.setMode(f.mode); s.scr.cv.style.width = f.w + 'px'; s.scr.cv.style.height = f.h + 'px'; }
  }
  const bb = $('#bigBox');
  if (big && bb.clientWidth) {
    const o = fitOpts.big, f = bestFit(bb.clientWidth - 16, bb.clientHeight - 16, 1, 'auto', o.mode, o.integer, 0);
    big.setMode(f.mode);
    big.cv.style.width = f.w + 'px';
    big.cv.style.height = f.h + 'px';
  }
}
new ResizeObserver(fitSoon).observe($('#dsGrid'));
new ResizeObserver(fitSoon).observe($('#bigBox'));

// ---------- the live link ----------
const link = (() => {
  let ws = null, open = false, frames = 0, fpsT = performance.now(), pageFps = 0;
  function send(m) { if (open) ws.send(m); }
  async function connect() {
    for (;;) {
      try {
        const st = await api('state');
        onTelemetry(st);
        await new Promise(res => {
          ws = new WebSocket(`ws://${location.hostname}:${st.ws}/`);
          ws.binaryType = 'arraybuffer';
          ws.onopen = () => { open = true; $('#stLink').classList.remove('off'); subscribe(); pushKeys(true); for (const i in S.holds) sendHold(+i); };
          ws.onclose = () => { open = false; $('#stLink').classList.add('off'); setText($('#stConn'), t('st.lost')); res(); };
          ws.onmessage = e => {
            if (typeof e.data === 'string') { onTelemetry(JSON.parse(e.data)); return; }
            const h = new Uint8Array(e.data, 0, 8);
            if (h[0] !== 1) return;
            const i = h[1], px = new Uint16Array(e.data, 8, 98304);
            const s = screens[i];
            if (s && vis.screens) s.scr.draw(px);
            if (i === S.sel && big && vis.big) big.draw(px);
            frames++;
          };
        });
      } catch { $('#stLink').classList.add('off'); setText($('#stConn'), t('st.unreachable')); }
      await sleep(800);
    }
  }
  setInterval(() => { const now = performance.now(); pageFps = frames * 1000 / (now - fpsT); S.pageFps = pageFps; frames = 0; fpsT = now; }, 1000);
  return { connect, send, get fps() { return pageFps; }, get open() { return open; } };
})();
export function sendLink(msg) { link.send(msg); }
// the page's errors and warnings go to the lab's journal ("LAB page: ...", run/logs/lab.log)
export const clientLog = (() => {
  const seen = new Map();
  let n = 0, t0 = performance.now();
  return (msg, i) => {
    msg = String(msg).slice(0, 500);
    const now = performance.now();
    if (now - t0 > 60000) { t0 = now; n = 0; }
    const k = msg.slice(0, 120), last = seen.get(k) || 0;
    if (now - last < 10000 || ++n > 30) return; // (the same one at most every 10 s, 30 a minute)
    seen.set(k, now);
    const q = new URLSearchParams({ msg });
    if (i != null) q.set('i', i);
    fetch('/api/clientlog?' + q, { method: 'POST' }).catch(() => {});
  };
})();
addEventListener('error', e => clientLog(`error: ${e.message} @ ${(e.filename || '').split('/').pop()}:${e.lineno}:${e.colno}`));
addEventListener('unhandledrejection', e => clientLog(`unhandled: ${e.reason && (e.reason.stack || e.reason.message) || e.reason}`));
for (const lv of ['error', 'warn']) {
  const f = console[lv].bind(console);
  console[lv] = (...a) => { f(...a); try { clientLog(`${lv}: ${a.map(x => (x && x.stack) || (typeof x === 'object' ? JSON.stringify(x) : String(x))).join(' ')}`); } catch {} };
}
const vis = { screens: false, big: false, world: false, worldinfo: false };
document.addEventListener('visibilitychange', () => subscribe());
let subKey = '';
function subscribe() {
  if (!S.n) return;
  const all = $('#dsAll').checked;
  // the screens wanted: every console while the Screens view shows, else the active one for the Big Screen
  const hid = document.hidden;
  const mask = hid ? 0 : vis.screens ? (1 << S.n) - 1 : vis.big ? 1 << S.sel : 0;
  const div = [0, 1, 2, 3].map(i => (i === S.sel || all ? 1 : 2));
  const k = `sub ${mask} ${div.join(' ')}`;
  subKey = k;
  link.send(k);
  // the state: 30/s with the actors for the 3D world, else 10/s without them (2/s hidden)
  const w3 = !hid && (vis.world || vis.worldinfo);
  link.send(`opt acts ${w3 ? 1 : 0}`);
  link.send(`opt tele ${hid ? 500 : vis.world ? 33 : 100}`);
}
$('#dsAll').checked = store.get('dsAll', false);
$('#dsAll').onchange = e => { store.set('dsAll', e.target.checked); subscribe(); };

// ---------- the active console, input ----------
export function select(i) {
  if (i < 0 || i >= S.n || i === S.sel) { markSel(); return; }
  kb = 0;
  pushKeys(true);
  S.sel = i;
  store.set('sel', i);
  pos.dirty = false;
  markSel();
  subscribe();
  vram.dirty = true;
  ui(true);
}
function markSel() {
  screens.forEach((s, k) => s.el.classList.toggle('sel', k === S.sel));
  $$('.orow').forEach((c, k) => c.classList.toggle('sel', k === S.sel));
  setText($('#stCtl'), S.n ? t('st.controls', { p: S.sel + 1 }) : '');
  for (const id of ['#vramWho', '#insWho', '#bigWho']) { const e = $(id); setText(e, 'P' + (S.sel + 1)); e.style.setProperty('--pc', PC[S.sel]); }
}
const BIT = { A: 1, B: 2, SELECT: 4, START: 8, RIGHT: 16, LEFT: 32, UP: 64, DOWN: 128, R: 256, L: 512, X: 1024, Y: 2048 };
let kb = 0;
const sent = [-1, -1, -1, -1], padBits = [0, 0, 0, 0];
function pushKeys(force) {
  const each = $('#padEach').checked;
  for (let i = 0; i < S.n; i++) {
    let k = i === S.sel ? kb : 0;
    if (each) k |= padBits[i];
    else if (i === S.sel) k |= padBits[0] | padBits[1] | padBits[2] | padBits[3];
    if (k !== sent[i] || force) { sent[i] = k; link.send(`in ${i} ${k}`); }
  }
}
const typing = e => /INPUT|SELECT|TEXTAREA/.test(e.target.tagName) && e.target.type !== 'checkbox';
addEventListener('keydown', e => {
  if (typing(e) || e.target.closest('.menu')) return;
  if (e.code === 'F5') { e.preventDefault(); saveState(); return; }
  if (e.code === 'F8') { e.preventDefault(); loadState(); return; }
  if (/^Digit[1-4]$/.test(e.code) && !e.ctrlKey && !e.altKey) { select(+e.code[5] - 1); return; }
  if (e.code === 'KeyP' && !e.ctrlKey) { post('pause'); return; }
  if (e.code === 'KeyF' && !e.ctrlKey && isVisible('world')) { world.fit(); return; }
  // (no DS keys on the keyboard: the gamepad drives the active console)
});
let padN = -1;
function padLoop() {
  const pads = navigator.getGamepads ? [...navigator.getGamepads()].filter(Boolean) : [];
  padBits.fill(0);
  pads.slice(0, 4).forEach((p, k) => {
    const b = i => p.buttons[i] && p.buttons[i].pressed;
    let m = 0;
    if (b(0)) m |= BIT.B; if (b(1)) m |= BIT.A; if (b(2)) m |= BIT.Y; if (b(3)) m |= BIT.X;
    if (b(4) || b(6)) m |= BIT.L; if (b(5) || b(7)) m |= BIT.R; if (b(8)) m |= BIT.SELECT; if (b(9)) m |= BIT.START;
    if (b(12) || p.axes[1] < -0.5) m |= BIT.UP; if (b(13) || p.axes[1] > 0.5) m |= BIT.DOWN;
    if (b(14) || p.axes[0] < -0.5) m |= BIT.LEFT; if (b(15) || p.axes[0] > 0.5) m |= BIT.RIGHT;
    padBits[k] = m;
  });
  if (pads.length !== padN) { padN = pads.length; padText(); }
  pushKeys();
  requestAnimationFrame(padLoop);
}
const padText = () => setText($('#stPad'), padN > 0 ? t2('st.pads', padN) : t('st.noPad'));
$('#padEach').checked = store.get('padEach', false);
$('#padEach').onchange = e => store.set('padEach', e.target.checked);

// ---------- title bar ----------
$('#btnBoot').onclick = () => boot(false);
$('#btnFresh').onclick = () => { if (confirm(t('boot.freshAsk'))) boot(true); };
$('#btnStop').onclick = () => post('stop');
$('#btnPause').onclick = () => post('pause');
$('#speed').onchange = e => post('speed', { x: e.target.value });
$('#btnSave').onclick = saveState;
$('#btnLoad').onclick = loadState;
async function boot(fresh) {
  toast(t('boot.starting'));
  const r = await post('boot', { n: $('#bootN').value, fresh: fresh ? 1 : 0 });
  toast(r.ok ? t('boot.ok') : t('boot.fail'));
  logs.reset();
}
async function saveState() { const k = $('#slot').value, r = await post('state/save', { slot: k }); toast(r.ok ? t('slot.saved', { k }) : t('slot.saveFail')); }
async function loadState() { const k = $('#slot').value, r = await post('state/load', { slot: k }); toast(r.ok ? t('slot.loaded', { k }) : t('slot.empty')); }
function fillBarSelects() {
  const sel = (id, opts, keep) => { const e = $(id), v = e.value || keep; e.innerHTML = opts.map(([v2, l]) => `<option value="${v2}">${esc(l)}</option>`).join(''); e.value = v; };
  sel('#bootN', [1, 2, 3, 4].map(n => [n, t2('nConsoles', n)]), '4');
  sel('#speed', [['0.25', '25 %'], ['0.5', '50 %'], ['1', '100 %'], ['2', '200 %'], ['0', t('speed.max')]], '1');
  sel('#slot', [1, 2, 3, 4, 5].map(n => [n, t('slot.n', { k: n })]), '1');
}

// ---------- the views ----------
const VIEWS = [
  ['consoles', 'i-consoles', ['inspector', 'worldinfo'], 'left'],
  ['inspector', 'i-sliders', ['consoles', 'worldinfo'], 'left'],
  ['screens', 'i-screens', [], 'right'],
  ['big', 'i-screen', ['world', 'logs', 'perf'], 'right'],
  ['world', 'i-cube', ['big', 'logs', 'perf', 'vram', 'rom'], 'right'],
  ['worldinfo', 'i-info', ['inspector', 'consoles'], 'left'],
  ['logs', 'i-list', ['world', 'perf', 'vram', 'rom', 'big'], 'bottom'],
  ['perf', 'i-pulse', ['logs', 'world', 'vram', 'rom'], 'bottom'],
  ['vram', 'i-grid', ['rom', 'world', 'logs', 'perf'], 'right'],
  ['rom', 'i-box', ['vram', 'world', 'logs', 'perf'], 'right'],
];
const views = new Map(VIEWS.map(([id, icon, home, edge]) => [id, { el: $(`#parking [data-view="${id}"]`), icon, home, edge, title: () => t('view.' + id) }]));
const G = (views, active) => ({ type: 'g', views, active: active || views[0] });
const SP = (dir, kids, sizes) => ({ type: 's', dir, kids, sizes });
const MAIN = ['world', 'logs', 'perf', 'vram', 'rom', 'big'];
const presets = {
  default: () => SP('row', [SP('col', [G(['consoles']), G(['inspector', 'worldinfo'])], [0.3, 0.7]), G(MAIN, 'world'), G(['screens'])], [270, 930, 430]),
  bottom: () => SP('col', [SP('row', [SP('col', [G(['consoles']), G(['inspector', 'worldinfo'])], [0.3, 0.7]), G(MAIN, 'world'), G(['worldinfo'])], [280, 1000, 300]), G(['screens'])], [0.62, 0.38]),
  right: () => SP('row', [SP('col', [G(['consoles']), G(['inspector'])], [0.3, 0.7]), SP('col', [G(MAIN, 'world'), G(['worldinfo', 'logs'], 'logs')], [0.65, 0.35]), G(['screens'])], [270, 800, 560]),
  play: () => SP('row', [G(['big', 'world'], 'big'), SP('col', [G(['screens']), G(['consoles', 'inspector'], 'inspector')], [0.55, 0.45])], [0.6, 0.4]),
};
const shown = new Set();
layout = new Layout({
  root: $('#wb'), parking: $('#parking'), views, presets, t, store,
  onRender(v) {
    for (const [id] of views) {
      const b = $(`#activity [data-view="${id}"]`);
      if (b) { b.classList.toggle('on', v.has(id)); b.classList.toggle('open', layout && layout.isOpen(id) && !v.has(id)); b.setAttribute('aria-pressed', v.has(id) ? 'true' : 'false'); }
    }
    for (const id of v) if (!shown.has(id)) viewShown(id);
    shown.clear();
    for (const id of v) shown.add(id);
    vis.screens = v.has('screens'); vis.big = v.has('big'); vis.world = v.has('world'); vis.worldinfo = v.has('worldinfo');
    subscribe();
    fitSoon();
  },
});
window.lab.layout = layout;
function viewShown(id) {
  if (id === 'world') world.open();
  if (id === 'vram') vram.dirty = true;
  if (id === 'rom') romTab.open();
  if (id === 'big' && !big) { big = new Screen($('#bigCv')); touchOn(big, () => S.sel); }
  if (id === 'perf') setTimeout(() => perf.draw(), 0);
  if (id === 'inspector' || id === 'consoles') ui(true);
  if (id === 'logs') logs.show();
}
function buildActivity() {
  const a = $('#activity .acts');
  a.innerHTML = '';
  for (const [id, v] of views) {
    const b = document.createElement('button');
    b.className = 'act';
    b.dataset.view = id;
    b.title = v.title();
    b.setAttribute('aria-label', v.title());
    b.innerHTML = `<svg><use href="#${v.icon}"/></svg>`;
    b.draggable = true;
    b.onclick = () => layout.toggle(id);
    b.ondragstart = e => layout.startDrag(e, id);
    a.appendChild(b);
  }
}
$('#activity').addEventListener('contextmenu', e => { e.preventDefault(); showMenu(e.clientX, e.clientY, [...layout.viewItems(), { sep: true }, ...layout.layoutItems(), { sep: true }, { label: t('layout.reset'), action: () => layout.preset('default') }]); });
function settingsMenu(e) {
  const r = e.currentTarget.getBoundingClientRect();
  showMenu(r.right + 4, Math.min(r.top, innerHeight - 340), [
    { head: t('menu.language') },
    ...Object.keys(LANGS).map(l => ({ label: LANGS[l]['lang.name'], checked: getLang() === l, action: () => setLang(l) })),
    { sep: true },
    ...layout.layoutItems(),
    { sep: true },
    { label: t('layout.reset'), action: () => layout.preset('default') },
    { label: t('menu.shortcuts'), action: () => $('#help').showModal() },
  ]);
}
$('#btnSettings').onclick = settingsMenu;
$('#stLang').onclick = e => { const r = e.currentTarget.getBoundingClientRect(); showMenu(r.left, r.top - 70, Object.keys(LANGS).map(l => ({ label: LANGS[l]['lang.name'], checked: getLang() === l, action: () => setLang(l) }))); };
$('#helpClose').onclick = () => $('#help').close();

// screens view options
{
  const bind = (id, o, k, key) => { const e = $(id); e.value = String(o[k]); e.onchange = () => { o[k] = e.type === 'checkbox' ? e.checked : e.value; store.set(key, o[k]); fitSoon(); }; if (e.type === 'checkbox') e.checked = !!o[k]; };
  bind('#dsArr', fitOpts.screens, 'arr', 'dsArr');
  bind('#dsMode', fitOpts.screens, 'mode', 'dsMode');
  bind('#dsInt', fitOpts.screens, 'integer', 'dsInt');
  bind('#bigMode', fitOpts.big, 'mode', 'bigMode');
  bind('#bigInt', fitOpts.big, 'integer', 'bigInt');
}

// ---------- inspector: the console's game state, live and editable ----------
const pos = { dirty: false };
const me = () => { const s = S.st && S.st.inst[S.sel]; return s && s.lab && s.pl && s.pl[0] && s.pl[0].on ? s.pl[0] : null; };
const deg = ry => Math.round(((ry & 0xffff) / 65536) * 360) % 360;
function fillLevelSelect() {
  const sel = $('#warpTo'), v = sel.value || store.get('warp', 6);
  sel.innerHTML = LEVELS.map((n, i) => `<option value="${i}">${String(i).padStart(2, '0')}  ${esc(n)}</option>`).join('');
  sel.value = v;
  const st = $('#warpStar'), sv = st.value || '0';
  st.innerHTML = `<option value="0">${esc(t('ins.starKeep'))}</option>` + [1, 2, 3, 4, 5, 6, 7].map(k => `<option value="${k}">${esc(t('ins.starN', { n: k }))}</option>`).join('');
  st.value = sv;
}
{
  const sel = $('#warpTo');
  sel.onchange = () => store.set('warp', +sel.value);
  const go = all => {
    const id = +sel.value, arg = (id & 255) | ((+$('#warpEnt').value & 255) << 8) | ((+$('#warpStar').value & 255) << 16);
    post('lab', all ? { cmd: 1, arg, all: 1 } : { cmd: 1, arg, i: S.sel }).then(r => toast(t2('ins.warped', r.sent, { level: levelName(id) })));
  };
  $('#warpSel').onclick = () => go(false);
  $('#warpAll').onclick = () => go(true);
  const seg = $('#charSeg');
  seg.innerHTML = CHARS.map((c, k) => `<button data-ch="${k}">${c}</button>`).join('');
  $$('button', seg).forEach(b => b.onclick = () => {
    post('lab', { i: S.sel, cmd: 3, arg: +b.dataset.ch }).then(r => toast(r.sent ? t('ins.charSent', { c: CHARS[+b.dataset.ch], p: S.sel + 1 }) : t('ins.noConsole')));
  });
  const fields = ['#posX', '#posY', '#posZ', '#posA', '#posAn'];
  const vals = () => [+$('#posX').value, +$('#posY').value, +$('#posZ').value];
  for (const f of fields) $(f).addEventListener('input', () => {
    if (f === '#posA') $('#posAn').value = $('#posA').value;
    if (f === '#posAn') $('#posA').value = $('#posAn').value;
    if (f === '#posA' || f === '#posAn') $('#posAng').checked = true;
    pos.dirty = true;
    $('#posForm').classList.add('dirty');
    if (S.holds[S.sel]) { S.holds[S.sel] = vals(); sendHold(S.sel); }
  });
  const read = () => { pos.dirty = false; $('#posForm').classList.remove('dirty'); liveFields(true); };
  $('#posHere').onclick = read;
  $('#posGo').onclick = () => {
    const [x, y, z] = vals();
    const a = $('#posAng').checked ? Math.round((+$('#posAn').value % 360) / 360 * 65536) & 0xffff : undefined;
    movePlayer(S.sel, x, y, z, a).then(r => toast(r.sent ? t('ins.placed', { p: S.sel + 1 }) : t('ins.noConsole')));
    pos.dirty = false;
    $('#posForm').classList.remove('dirty');
  };
  $('#posHold').onchange = e => {
    if (e.target.checked) { if (!pos.dirty) liveFields(true); S.holds[S.sel] = vals(); sendHold(S.sel); }
    else { delete S.holds[S.sel]; link.send(`unhold ${S.sel}`); }
    ui();
  };
  $('#posBring').onclick = () => {
    const p = me();
    if (!p) return;
    S.st.inst.forEach((s, i) => { if (i !== S.sel && s.lab && s.level === S.st.inst[S.sel].level) movePlayer(i, p.x + 80 * Math.cos(i * 1.7), p.y + 40, p.z + 80 * Math.sin(i * 1.7)); });
    toast(t('ins.brought'));
  };
}
function sendHold(i) { const h = S.holds[i]; if (h) link.send(`hold ${i} ${h[0].toFixed(1)} ${h[1].toFixed(1)} ${h[2].toFixed(1)}`); }
setInterval(() => { for (const i in S.holds) sendHold(+i); }, 1000); // a hold outlives a lost message
function liveFields(force) {
  const p = me();
  if (!p || (pos.dirty && !force)) return;
  const set = (id, v) => { const e = $(id); if (document.activeElement !== e || force) { const s = String(v); if (e.value !== s) e.value = s; } };
  set('#posX', p.x.toFixed(0)); set('#posY', p.y.toFixed(0)); set('#posZ', p.z.toFixed(0));
  set('#posA', deg(p.ry)); set('#posAn', deg(p.ry));
}
export function movePlayer(i, x, y, z, angle) {
  const q = { i, cmd: 2, x: x.toFixed(1), y: y.toFixed(1), z: z.toFixed(1) };
  if (angle != null) q.arg = angle & 0xffff;
  return post('lab', q);
}
window.lab.movePlayer = movePlayer;
$$('[data-tap]').forEach(b => b.onclick = () => { const [x, y] = b.dataset.tap.split(','); post('press', { i: S.sel, frames: 8, tx: x, ty: y }); });
$$('[data-press]').forEach(b => b.onclick = () => post('press', { i: S.sel, keys: b.dataset.press, frames: 6 }));
$$('[data-pressall]').forEach(b => b.onclick = () => { for (let i = 0; i < S.n; i++) post('press', { i, keys: b.dataset.pressall, frames: 6 }); });
$('#macroLobby').onclick = async () => {
  // P1 hosts (file A), the others join, P1 starts once all are in
  toast(t('lobby.host'));
  await post('press', { i: 0, frames: 8, tx: 62, ty: 163 });
  await sleep(2500);
  await post('press', { i: 0, frames: 8, tx: 55, ty: 66 });
  for (let i = 1; i < S.n; i++) { await sleep(500); post('press', { i, frames: 8, tx: 192, ty: 163 }); }
  for (let k = 0; k < 40; k++) {
    await sleep(500);
    const h = S.st && S.st.inst[0];
    if (h && h.lab && (h.connected & ((1 << S.n) - 1)) === (1 << S.n) - 1) break;
  }
  await sleep(1500);
  await post('press', { i: 0, frames: 8, tx: 128, ty: 166 });
  toast(t('lobby.started'));
};
// collapsible sections remember their state
for (const d of $$('details.sec')) {
  const k = 'sec.' + d.dataset.sec;
  d.open = store.get(k, true);
  d.addEventListener('toggle', () => store.set(k, d.open));
}

// ---------- telemetry ----------
function onTelemetry(st) {
  const prev = S.st;
  S.st = st;
  const n = st.running ? st.n : 0;
  if (n !== S.n) { S.n = n; if (S.sel >= n) S.sel = 0; buildScreens(n); logs.who(); ui(true); }
  for (const f of listeners) f(st, prev);
  const now = performance.now();
  if (now - S.stT > 200) { S.stT = now; ui(); }
}
const where = s => (!s.lab ? '' : s.pl[0].on ? levelName(s.level) : t('menuScreen'));
const role = s => (!s.lab ? '' : s.host ? t('role.host') : s.connected ? t('role.guest') : t('role.solo'));
const PROPS = ['level', 'area', 'role', 'links', 'session', 'frame', 'char', 'pos', 'actors', 'game', 'ping', 'emu'];
function buildProps() {
  $('#props').innerHTML = PROPS.map(k => `<span>${esc(t('prop.' + k))}</span><span data-p="${k}"></span>`).join('');
}
function ui(rebuild) {
  const st = S.st;
  if (!st) return;
  setText($('#rom'), st.rom.split('/').slice(-1)[0]);
  $('#rom').title = st.rom;
  $('#btnPause').classList.toggle('on', st.paused);
  setText($('#stConn'), st.running ? (st.paused ? t('st.paused') : t2('st.running', st.n, { fps: link.fps.toFixed(0) })) : t('st.stopped'));
  const out = $('#outliner');
  if (!st.running) {
    if (!out.querySelector('.empty')) out.innerHTML = `<div class="empty">${esc(t('cons.none'))}</div>`;
    $$('#props [data-p]').forEach(e => setText(e, '—'));
    setText($('#stFps'), '');
    return;
  }
  if (rebuild || out.children.length !== st.inst.length || !out.querySelector('.orow')) {
    out.innerHTML = st.inst.map((_, i) => `<div class="orow" style="--pc:${PC[i]}" title="${esc(t('cons.rowTip'))}"><span class="sw"></span><b>P${i + 1}</b><span class="lv"></span><span class="ro"></span><span class="fp"></span></div>`).join('');
    $$('.orow', out).forEach((r, i) => r.onclick = () => select(i));
    markSel();
  }
  st.inst.forEach((s, i) => {
    const r = out.children[i];
    setText($('.lv', r), s.lab ? where(s) : t('cons.noMailbox'));
    setText($('.ro', r), s.lab ? role(s) + (s.phase ? ' · ' + t('cons.inSession') : '') + (S.holds[i] || s.hold ? ' · ' + t('cons.held') : '') : '');
    const fp = $('.fp', r);
    const g = s.lab && s.stFps > 0 ? s.stFps : null;
    setText(fp, g != null ? `${g} ${t('u.fps')}` : `${s.fps.toFixed(0)} ${t('u.fps')}`);
    fp.classList.toggle('low', g != null ? g < 28 : s.fps < 57);
    const sc = screens[i];
    if (sc) { setText(sc.lv, where(s)); setText(sc.f, g != null ? `${g} ${t('u.fps')}` : ''); }
  });
  const s = st.inst[S.sel];
  if (s) {
    if (!$('#props [data-p]')) buildProps();
    const p = s.lab ? s.pl[0] : null, on = p && p.on;
    const P = k => $(`#props [data-p="${k}"]`);
    setText(P('level'), s.lab ? (on ? `${levelName(s.level)} (${s.level})` : t('menuScreen')) : '—');
    setText(P('area'), s.lab ? String(s.area) : '—');
    setText(P('role'), s.lab ? `${role(s)} · aid ${s.aid}` : '—');
    const lk = P('links'), key = s.lab ? String(s.connected) : '-';
    if (lk.dataset.k !== key) {
      lk.dataset.k = key;
      lk.innerHTML = s.lab ? `<span class="links">${[0, 1, 2, 3].map(a => `<i class="${s.connected & (1 << a) ? 'on' : ''}" style="--pc:${PC[a]}" title="aid ${a}"></i>`).join('')}</span> <span class="mono dim">${(s.connected >>> 0).toString(2).padStart(4, '0')}</span>` : '—';
    }
    setText(P('session'), s.lab ? (s.phase ? t2('ins.sessionWith', s.nm) : t('no')) : '—');
    setText(P('frame'), s.lab ? String(s.F) : '—');
    setText(P('char'), on ? `${CHARS[p.ch] || p.ch}${p.form ? ' · ' + t('ins.form', { f: p.form }) : ''}` : '—');
    setText(P('pos'), on ? `${p.x.toFixed(0)}  ${p.y.toFixed(0)}  ${p.z.toFixed(0)}  ${deg(p.ry)}°` : '—');
    setText(P('actors'), s.lab && Array.isArray(s.act) ? String(s.act.length) : '—');
    setText(P('game'), s.lab && s.stFps > 0 ? `${s.stFps} ${t('u.fps')}` : '—');
    setText(P('ping'), s.lab && s.stPing > 0 ? `${s.stPing} ms` : '—');
    setText(P('emu'), `${s.fps.toFixed(1)} ${t('u.fps')} · ${s.frameMs.toFixed(1)} ms`);
    $$('#charSeg button').forEach((b, k) => b.classList.toggle('on', !!on && p.ch === k));
    setText($('#insTitle'), s.lab ? where(s) : t('cons.noMailbox'));
    $('#posHold').checked = !!S.holds[S.sel];
    $('#inspector-body').classList.toggle('nolab', !s.lab);
    liveFields();
  }
  const fps = $('#stFps');
  if (fps.children.length !== st.inst.length) fps.innerHTML = st.inst.map((_, i) => `<span style="color:${PC[i]}"></span>`).join('');
  st.inst.forEach((s, i) => setText(fps.children[i], `P${i + 1} ${s.lab && s.stFps > 0 ? s.stFps : s.fps.toFixed(0)}`));
}

// ---------- logs ----------
const logs = (() => {
  let codes = {};
  fetch('codes.json').then(r => r.json()).then(j => { codes = j; redecode(); }).catch(() => {});
  const rows = [], last = [0, 0, 0, 0], on = store.get('logWho', [1, 1, 1, 1]);
  const list = $('#logList');
  let selRow = null;
  const BAD = new Set([20, 95, 99, 140, 141, 142, 143, 144, 177, 178, 184]);
  const sentence = d => { if (!d) return ''; const m = d.match(/^(.*?)(\.\s|\s:\s|$)/); return m[1].length > 110 ? m[1].slice(0, 107) + '…' : m[1]; };
  const kv = (k, v) => `<span class="k">${esc(k)}</span> <span class="v">${esc(v)}</span>`;
  const bits = (v, names) => names.map((n, b) => (v & (1 << b) ? n : null)).filter(Boolean).join(', ') || t('log.none');
  const L = k => list('log.' + k); // word lists of the decoders
  const DEC = {
    169: (a, b, c) => {
      const why = L('meetWhy')[a] || t('log.reason', { n: a });
      if (a === 1) { const ph = Math.floor(b / 1000), m = b % 1000; return `<b>${esc(t('log.noMeet'))}</b> : ${esc(why)} — ${esc(bits(m, L('meetBits')))}${ph ? ', ' + esc(t('log.inSession')) : ''}`; }
      return `<b>${esc(t('log.noMeet'))}</b> : ${esc(why)} · ${kv('a', b)} ${kv('b', c)}`;
    },
    178: (a, b, c) => `<b>${esc(t('log.noRoom', { level: levelName(a) }))}</b> : ${kv(t('log.tables'), b + ' ' + t('u.kb'))} ${kv(t('log.free'), c + ' ' + t('u.kb'))} — ${esc(t('log.noSessionHere'))}`,
    186: (a, b, c) => { const host = c % 10, ev = host ? ({ 7: t('log.connected'), 9: t('log.disconnected') }[a] || t('log.state', { n: a })) : a & 0x80 ? t('log.connected') : t('log.state', { n: a }); return `<b>Wi-Fi</b> : aid ${b} ${esc(ev)} · ${kv(t('log.linked'), Math.floor(c / 10).toString(2).padStart(4, '0'))} ${esc(host ? t('role.host') : t('role.guest'))}`; },
    20: (a, b, c) => `<b>${esc(t('log.desync'))}</b> ${esc(t('log.frame'))} ${a} : ${esc(bits(b, L('desyncBits')))} · n° ${c}`,
    121: (a, b, c) => `<b>${esc(t('log.netIcon'))}</b> ${esc(L('iconState')[Math.floor(a / 100)] || a)} · ${kv(t('log.radio'), Math.floor(a / 10) % 10)} ${kv(t('log.bars'), a % 10)} ${kv(t('log.vblLost'), b)} ${kv(t('log.gap'), Math.floor(c / 1000))} ${kv(t('log.noPacket'), c % 1000)}`,
    180: (a, b, c) => `<b>${esc(t('log.pace'))}</b> ${Math.floor(a / 1000)} ${t('u.fps')} · ${kv(t('log.missed'), a % 1000)} ${kv(t('log.late'), Math.floor(b / 1000))} ${kv(t('log.fast'), b % 1000)} ${kv(t('log.vblLost'), Math.floor(c / 10))}`,
    184: (a, b, c) => `<b>${esc(t('log.longWait'))}</b> ${esc(t('log.frame'))} ${a} · ${c} ms · ${esc(bits(Math.floor(b / 1000), L('waitBits')))}`,
  };
  function decode(s) {
    const m = s.match(/^COOP (-?\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)/);
    if (!m) return null;
    const [h, f, c, a, b, d] = m.slice(1).map(Number);
    const e = codes[c] || {};
    let html;
    if (DEC[c]) html = DEC[c](a, b, d);
    else {
      const title = sentence(e.doc) || (e.sites && e.sites[0] && (e.sites[0].note || e.sites[0].fn)) || t('log.code', { n: c });
      let names = e.fields ? e.fields.split(/\s+/) : null;
      if (!names || names.length !== 3) names = e.sites && e.sites[0] ? e.sites[0].args.map(x => (x.length > 26 ? x.slice(0, 24) + '…' : x)) : ['a', 'b', 'c'];
      html = `<b>${esc(title)}</b> · ${[a, b, d].map((v, k) => kv(names[k] || 'abc'[k], v)).join(' ')}`;
    }
    return { host: h, f, c, html, bad: BAD.has(c) };
  }
  function match(r, q) {
    if (!on[r.i]) return false;
    if ($('#logCoop').checked && !r.d) return false;
    if (!q) return true;
    if (/^\d+$/.test(q)) return r.d ? r.d.c === +q : false;
    if (/^p[1-4]$/i.test(q)) return r.i === +q[1] - 1;
    return (r.s + ' ' + (r.d ? r.d.html.replace(/<[^>]+>/g, '') : '')).toLowerCase().includes(q.toLowerCase());
  }
  function rowEl(r) {
    const el = document.createElement('div');
    el.className = 'lr' + (r.d ? (r.d.bad ? ' bad' : '') : ' raw');
    el.innerHTML = `<span class="tm">${r.t.toFixed(2)}</span><span class="who" style="color:${PC[r.i]}">P${r.i + 1}</span><span class="fr">${r.d ? 'F' + r.d.f : r.f}</span><span class="cd">${r.d ? r.d.c : ''}</span><span class="msg">${r.d ? r.d.html : esc(r.s)}</span>`;
    el.onclick = () => info(r, el);
    return el;
  }
  function info(r, el) {
    if (selRow) selRow.classList.remove('sel');
    selRow = el;
    el.classList.add('sel');
    const box = $('#logInfo');
    box.classList.remove('dim');
    if (!r.d) { box.innerHTML = `<h4>${esc(t('log.emulator'))}</h4><code>${esc(r.s)}</code>`; return; }
    const e = codes[r.d.c] || {};
    box.innerHTML = `<h4>${esc(t('log.infoHead', { c: r.d.c, p: r.i + 1, host: r.d.host ? t('log.hostTag') : '', f: r.d.f }))}</h4>
      ${e.fields ? `<div class="dim">${esc(t('log.fields'))} ${esc(e.fields)}</div>` : ''}<div>${esc(e.doc || t('log.undoc'))}</div>
      <div class="dim" style="margin-top:4px">${esc(t('log.raw'))} <code>${esc(r.s)}</code></div>
      ${(e.sites || []).map(s => `<div class="src">${esc(s.at)} · ${esc(s.fn)}(${s.args.map(esc).join(', ')})${s.note ? ' — ' + esc(s.note) : ''}</div>`).join('')}`;
  }
  function rebuild() {
    const q = $('#logFind').value.trim();
    list.innerHTML = '';
    const fr = document.createDocumentFragment();
    rows.filter(r => match(r, q)).slice(-3000).forEach(r => fr.appendChild(rowEl(r)));
    list.appendChild(fr);
    if ($('#logFollow').checked) list.scrollTop = list.scrollHeight;
  }
  function redecode() { for (const r of rows) r.d = decode(r.s); rebuild(); }
  function add(batch) {
    if (!batch.length) return;
    batch.sort((x, y) => x.t - y.t);
    const q = $('#logFind').value.trim(), fr = document.createDocumentFragment();
    for (const r of batch) { rows.push(r); if (match(r, q)) fr.appendChild(rowEl(r)); }
    list.appendChild(fr);
    while (list.children.length > 3000) list.firstChild.remove();
    if (rows.length > 60000) rows.splice(0, rows.length - 50000);
    if ($('#logFollow').checked && isVisible('logs')) list.scrollTop = list.scrollHeight;
  }
  async function poll() {
    for (;;) {
      await sleep(350);
      if (!S.st || !S.st.running) continue;
      const batch = [];
      await Promise.all(S.st.inst.map(async (_, i) => {
        try { for (const [n, f, tm, s] of await api('log', { i, after: last[i], max: 3000 })) { last[i] = n; batch.push({ i, n, f, t: tm, s, d: decode(s) }); } } catch {}
      }));
      add(batch);
    }
  }
  function who() {
    const w = $('#logWho');
    w.innerHTML = '';
    for (let i = 0; i < Math.max(S.n, 1); i++) {
      const b = document.createElement('button');
      b.textContent = 'P' + (i + 1);
      b.style.setProperty('--pc', PC[i]);
      b.classList.toggle('on', !!on[i]);
      b.onclick = () => { on[i] = on[i] ? 0 : 1; store.set('logWho', on); b.classList.toggle('on', !!on[i]); rebuild(); };
      w.appendChild(b);
    }
  }
  $('#logCoop').onchange = rebuild;
  let ft;
  $('#logFind').oninput = () => { clearTimeout(ft); ft = setTimeout(rebuild, 180); };
  $('#logClear').onclick = () => { rows.length = 0; rebuild(); };
  // the list follows again when shown
  return { poll, who, redecode, reset() { rows.length = 0; last.fill(0); rebuild(); }, show() { if ($('#logFollow').checked) list.scrollTop = list.scrollHeight; } };
})();

// ---------- perf ----------
const perf = (() => {
  const H = 240; // 4 samples/s: a minute
  const series = { gfps: { u: 'u.fps', max: 32 }, host: { u: 'ms', max: 17 }, hold: { u: 'u.pctTime', max: 20 }, ping: { u: 'ms', max: 0 }, rx: { u: 'u.perS', max: 0 }, efps: { u: 'u.fps', max: 64 }, cpu: { u: 'ms', max: 8 } };
  const data = {};
  for (const k in series) data[k] = [[], [], [], []];
  const pv = [];
  setInterval(() => {
    const st = S.st;
    if (!st || !st.running) return;
    const now = performance.now();
    st.inst.forEach((s, i) => {
      const p = pv[i], dt = p ? (now - p.now) / 1000 : 0;
      const v = {
        efps: s.fps, host: s.frameMs, cpu: s.cpuMs,
        gfps: p && s.lab && dt > 0 ? (s.tick - p.tick) / dt : null,
        hold: p && s.lab && dt > 0 ? Math.min(100, (s.holdMs - p.holdMs) / 10 / dt) : null,
        ping: s.lab && s.stPing > 0 ? s.stPing : null,
        rx: p && s.lab && dt > 0 ? (s.rxN - p.rxN) / dt : null,
      };
      for (const k in series) { const a = data[k][i]; a.push(v[k]); if (a.length > H) a.shift(); }
      pv[i] = { now, tick: s.tick, holdMs: s.holdMs, rxN: s.rxN };
    });
    if (isVisible('perf')) draw();
  }, 250);
  const fmt = v => (v == null || isNaN(v) ? '—' : v >= 100 ? v.toFixed(0) : v.toFixed(1));
  // "DS réelle": the server's counters in emulated time (ARM9 busy cycles, the
  // game's vblanks, its holds and fingerprints): the host PC's load never shows
  const VB = 59.8261;
  let dsLv = null, dsT = 0;
  const dsVals = a => {
    if (!a || !a.fr) return null;
    return {
      fps: a.fr * VB / a.vb, budget: a.busy * a.vb / (2 * a.fr) * 100, worst: a.worst / 10,
      lost: a.lost, lostCpu: a.lostCpu, slow: a.slow, heavy: a.heavy, holdN: a.holdN, holdMs: a.holdMs, holdMax: a.holdMax,
      hold40: a.hold40, div: a.div, spikes: a.spikes, fr: a.fr,
    };
  };
  const dsCls = (v, ok, warn) => (v <= ok ? 'good' : v <= warn ? 'warn' : 'bad');
  const dsCell = v => !v ? '<td class="dim">—</td>' : `<td><span class="${dsCls(VB / 2 - v.fps, 0.01, 1)}">${v.fps.toFixed(2)}</span> · <span class="${dsCls(v.budget, 80, 100)}">${v.budget.toFixed(0)} %</span> · <span class="${dsCls(v.worst, 90, 100)}">${v.worst.toFixed(0)} %</span> · <span class="${dsCls(v.holdN, 0, 3)}">${v.holdN}</span> · <span class="${dsCls(v.div, 0, 0)}">${v.div}</span></td>`;
  function drawDs(st) {
    const el = $('#perfDs');
    const now = performance.now();
    if (now - dsT > 2000) { dsT = now; api('ds').then(j => { dsLv = j; }).catch(() => {}); }
    const row = (k, f) => `<span class="lbl">${esc(t(k))}</span>` + st.inst.map((s, i) => { const v = dsVals(s.ds && s.ds.cur); return `<span>${v ? f(v, s) : '—'}</span>`; }).join('');
    const rowA = (k, f, w = 'all') => `<span class="lbl">${esc(t(k))}</span>` + st.inst.map((s, i) => { const v = dsVals(s.ds && s.ds[w]); return `<span>${v ? f(v, s) : '—'}</span>`; }).join('');
    const c = (v, ok, warn, txt) => `<b class="${dsCls(v, ok, warn)}">${txt}</b>`;
    let h = `<div class="dsh"><b>${esc(t('ds.title'))}</b><span class="dim">${esc(t('ds.sub'))}</span><span class="grow"></span>
      <span class="dim">${esc(t('ds.net'))} : ${st.hw ? esc(t('ds.netHw')) : esc(t('ds.netWall'))}${st.hwCap ? ` · ${st.hwCap} ${esc(t('ds.cap'))}` : ''}</span>
      <button id="dsHw">${st.hw ? esc(t('ds.toWall')) : esc(t('ds.toHw'))}</button><button id="dsReset">${esc(t('ds.reset'))}</button></div>
      <div class="dsg" style="--n:${st.inst.length}"><span></span>${st.inst.map((s, i) => `<span style="color:${PC[i]}"><b>P${i + 1}</b> <span class="dim">${s.ds && s.ds.lv < 64 ? esc(levelName(s.ds.lv)) : ''}</span></span>`).join('')}
      ${row('ds.fps', v => c(VB / 2 - v.fps, 0.01, 1, v.fps.toFixed(2) + ' ' + esc(t('u.fps'))))}
      ${row('ds.budget', v => c(v.budget, 80, 100, v.budget.toFixed(1) + ' %'))}
      ${row('ds.worst', v => c(v.worst, 90, 100, v.worst.toFixed(0) + ' %'))}
      ${row('ds.lost', v => `${c(v.lostCpu, 0, 0, v.lostCpu)} / ${c(v.lost - v.lostCpu, 0, 0, v.lost - v.lostCpu)}`)}
      ${row('ds.holds', v => `${c(v.holdN, 0, 3, v.holdN)} · ${v.holdMs} ms · max ${v.holdMax} ms`)}
      ${row('ds.div', v => c(v.div, 0, 0, v.div))}
      ${row('ds.frames', v => `${v.fr} · ${v.slow} ${esc(t('ds.slow'))}`)}
      ${rowA('ds.ses', v => `${c(VB / 2 - v.fps, 0.01, 1, v.fps.toFixed(2))} · ${c(v.worst, 90, 100, v.worst.toFixed(0) + ' %')} · ${c(v.holdN, 0, 3, v.holdN)} · ${c(v.div, 0, 0, v.div)}`, 'ses')}
      ${rowA('ds.all', v => `${c(VB / 2 - v.fps, 0.01, 1, v.fps.toFixed(2))} · ${c(v.worst, 90, 100, v.worst.toFixed(0) + ' %')} · ${c(v.holdN, 0, 3, v.holdN)} · ${c(v.div, 0, 0, v.div)}`)}
      </div>`;
    if (dsLv && dsLv.inst) {
      const lvs = new Set();
      dsLv.inst.forEach(x => Object.keys(x.levels).forEach(k => lvs.add(+k)));
      if (lvs.size) {
        h += `<table class="dst"><thead><tr><th>${esc(t('ds.level'))}</th>${dsLv.inst.map((x, i) => `<th style="color:${PC[i]}">P${i + 1}</th>`).join('')}</tr>
          <tr class="dim"><th></th>${dsLv.inst.map(() => `<th>${esc(t('ds.cols'))}</th>`).join('')}</tr></thead><tbody>` +
          [...lvs].sort((a, b) => a - b).map(l => `<tr><td>${esc(levelName(l))}</td>${dsLv.inst.map(x => dsCell(dsVals(x.levels[l]))).join('')}</tr>`).join('') + '</tbody></table>';
      }
    }
    el.innerHTML = h;
    $('#dsReset', el).onclick = () => post('ds/reset').then(() => { dsLv = null; dsT = 0; });
    $('#dsHw', el).onclick = () => post('hw', { on: st.hw ? 0 : 1 });
  }
  const lastOf = a => { for (let k = a.length - 1; k >= 0; k--) if (a[k] != null) return a[k]; return null; };
  const U = u => (u === 'ms' ? 'ms' : t(u));
  function draw() {
    const st = S.st;
    if (!st || !st.running) return;
    const fps = t('u.fps');
    const lab = `<div class="tile" style="--pc:var(--acc)"><div class="h"><b>${esc(t('perf.lab'))}</b><span class="dim">${st.cores} ${esc(t('perf.cores'))}</span></div><div class="m">
      <span>${esc(t('perf.proc'))}</span><span>${st.cpu != null ? st.cpu + ' %' : '—'}${st.cores ? ` · ${(st.cpu / st.cores).toFixed(0)} % ${esc(t('perf.ofMachine'))}` : ''}</span>
      <span>${esc(t('perf.page'))}</span><span>${fmt(S.pageFps)} ${fps}</span>
      <span>${esc(t('perf.render3d'))}</span><span>${S.world3d ? `${fmt(S.world3d.fps)} ${fps} · ${fmt(S.world3d.ms)} ms` : '—'}</span>
      <span>${esc(t('perf.clock'))}</span><span>${st.lockstep ? esc(t('perf.on')) : esc(t('perf.off'))}</span>
      <span>${esc(t('perf.skip'))}</span><span>${st.skipHidden ? esc(t('perf.on')) : esc(t('perf.off'))}</span></div></div>`;
    drawDs(st);
    $('#perfTiles').innerHTML = lab + st.inst.map((s, i) => `<div class="tile" style="--pc:${PC[i]}"><div class="h"><b>P${i + 1}</b><span class="dim">${s.lab ? esc(levelName(s.level)) : ''}</span></div><div class="m">
      <span>${esc(t('perf.game'))}</span><span>${fmt(lastOf(data.gfps[i]))} ${fps}</span>
      <span>${esc(t('perf.counter'))}</span><span>${s.lab && s.stFps > 0 ? s.stFps + ' ' + fps : '—'}</span>
      <span>${esc(t('perf.emu'))}</span><span>${fmt(s.fps)} ${fps}</span>
      <span>${esc(t('perf.cpu'))}</span><span>${fmt(s.frameMs)} ms · ${esc(t('perf.cpuOnly'))} ${fmt(s.cpuMs)} ms</span>
      <span>${esc(t('perf.drawn'))}</span><span>${s.drawn ? esc(t('perf.yes')) : esc(t('perf.no'))}${s.stepOut ? ' · ' + esc(t('perf.leftOut')) : ''}</span>
      <span>${esc(t('perf.clockWaits'))}</span><span>${s.stepWaitN != null ? `${s.stepWaitN} · ${fmt(s.stepWaitMs)} ms` : '—'}</span>
      ${s.crash ? `<span class="bad">${esc(t('perf.crash'))}</span><span class="bad" title="${esc(s.crash.text)}">${esc(s.crash.kind)} · ${esc(s.crash.sym || s.crash.pc)}</span>` : ''}
      <span>${esc(t('perf.waits'))}</span><span>${s.lab ? `${s.holdN} · max ${s.holdMax} ms` : '—'}</span>
      <span>${esc(t('perf.ping'))}</span><span>${s.lab && s.stPing > 0 ? s.stPing + ' ms' : '—'}</span>
      <span>${esc(t('perf.late'))}</span><span>${s.lab ? `${s.stLate} · ${s.stLost} vbl` : '—'}</span></div></div>`).join('');
    const box = $('#perfCharts');
    if (box.children.length !== Object.keys(series).length)
      box.innerHTML = Object.keys(series).map(k => `<div class="chart" data-k="${k}"><div class="h"><b>${esc(t('perf.s.' + k))}</b><span class="cur"></span></div><canvas></canvas></div>`).join('');
    for (const [k, s] of Object.entries(series)) {
      const el = box.querySelector(`[data-k="${k}"]`), cv = $('canvas', el), dpr = devicePixelRatio;
      const W = cv.clientWidth * dpr, Hh = cv.clientHeight * dpr;
      if (!W || !Hh) continue;
      if (cv.width !== W || cv.height !== Hh) { cv.width = W; cv.height = Hh; }
      const c = cv.getContext('2d');
      c.clearRect(0, 0, W, Hh);
      let max = s.max;
      for (let i = 0; i < st.inst.length; i++) for (const v of data[k][i]) if (v != null && v > max) max = v;
      max = max || 1;
      c.font = `${10 * dpr}px ${css.getPropertyValue('--mono')}`;
      for (let g = 0; g <= 4; g++) {
        const y = Math.round(Hh - 1 - (Hh - 12 * dpr) * g / 4) + 0.5;
        c.strokeStyle = '#ffffff0d'; c.lineWidth = 1;
        c.beginPath(); c.moveTo(0, y); c.lineTo(W, y); c.stroke();
        c.fillStyle = '#6a707a'; c.fillText((max * g / 4).toFixed(max < 10 ? 1 : 0), 2, y - 2);
      }
      for (let i = 0; i < st.inst.length; i++) {
        const a = data[k][i];
        c.strokeStyle = PC[i]; c.lineWidth = 1.5 * dpr; c.lineJoin = 'round';
        c.beginPath();
        let pen = false;
        a.forEach((v, x) => {
          if (v == null) { pen = false; return; }
          const px = W - (a.length - 1 - x) * W / (H - 1), py = Hh - 1 - (Hh - 12 * dpr) * Math.min(v, max) / max;
          pen ? c.lineTo(px, py) : c.moveTo(px, py);
          pen = true;
        });
        c.stroke();
      }
      $('.cur', el).innerHTML = st.inst.map((_, i) => `<span style="color:${PC[i]}">${fmt(lastOf(data[k][i]))}</span>`).join(' ') + ` <span class="dim">${esc(U(s.u))}</span>`;
    }
  }
  return { draw, relabel() { $('#perfCharts').innerHTML = ''; } };
})();

// ---------- VRAM ----------
const vram = (() => {
  const v = { dirty: true, row: 0 };
  const cv = $('#vramCv'), ctx = cv.getContext('2d');
  const c555 = h => { const r = h & 31, g = (h >> 5) & 31, b = (h >> 10) & 31; return [r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2]; };
  const SIZES = [[[8, 8], [16, 16], [32, 32], [64, 64]], [[16, 8], [32, 8], [32, 16], [64, 32]], [[8, 16], [8, 32], [16, 32], [32, 64]]];
  $('#vramKind').onchange = () => { $('#vramTexCtl').hidden = $('#vramKind').value !== 'tex'; v.dirty = true; };
  ['vramRow', 'vram8', 'texFmt', 'texW', 'texOff', 'texPal'].forEach(id => $('#' + id).addEventListener('change', () => { v.row = +$('#vramRow').value; draw(); }));
  async function load() {
    const i = S.sel, kind = $('#vramKind').value;
    const [pal, oam, io] = await Promise.all([api('mem', { i, kind: 'pal' }), api('mem', { i, kind: 'oam' }), api('mem', { i, kind: 'io' })]);
    v.pal = new Uint16Array(pal); v.oam = new Uint16Array(oam); v.io = new Uint32Array(io);
    if (kind === 'tex') { const [tx, tp] = await Promise.all([api('mem', { i, kind: 'tex' }), api('mem', { i, kind: 'texpal' })]); v.tex = new Uint8Array(tx); v.texpal = new Uint16Array(tp); }
    else v.obj = new Uint8Array(await api('mem', { i, kind: kind === 'sobj' ? 'bobj' : 'aobj' }));
    v.kind = kind;
    draw();
  }
  function palRows(base, title) {
    let h = `<div class="dim mono" style="margin-bottom:4px">${title}</div><div class="pal">`;
    for (let r = 0; r < 16; r++) {
      h += `<span class="rn ${r === v.row ? 'on' : ''}" data-r="${r}">${r.toString(16)}</span>`;
      for (let c = 0; c < 16; c++) { const x = v.pal[base + r * 16 + c], [R, G, B] = c555(x); h += `<i style="background:rgb(${R},${G},${B})" title="${r}:${c} #${x.toString(16).padStart(4, '0')}" data-r="${r}"></i>`; }
    }
    return h + '</div>';
  }
  function draw() {
    if (!v.pal) return;
    if (v.kind === 'tex') return drawTex();
    const sub = v.kind === 'sobj', pbase = sub ? 768 : 256;
    $('#palBox').innerHTML = palRows(pbase, sub ? '0x05000600' : '0x05000200');
    $$('#palBox [data-r]').forEach(e => e.onclick = () => { v.row = +e.dataset.r; $('#vramRow').value = v.row; draw(); });
    const dc = v.io[sub ? 1 : 0], oneD = !!(dc & 0x10), bound = 32 << ((dc >> 20) & 3);
    const b8 = $('#vram8').checked, tb = b8 ? 64 : 32, n = Math.min(v.obj.length / tb, 4096), W = 256, Hh = Math.ceil(n / 32) * 8;
    cv.width = W; cv.height = Hh; cv.style.width = W * 2 + 'px'; cv.style.height = Hh * 2 + 'px';
    const img = ctx.createImageData(W, Hh), d = new Uint32Array(img.data.buffer), col = [];
    for (let k = 0; k < 256; k++) { const [R, G, B] = c555(v.pal[pbase + (b8 ? k : v.row * 16 + (k & 15))]); col[k] = 0xff000000 | B << 16 | G << 8 | R; }
    for (let tl = 0; tl < n; tl++) {
      const tx = (tl & 31) * 8, ty = (tl >> 5) * 8;
      for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) {
        let c;
        if (b8) c = v.obj[tl * 64 + y * 8 + x]; else { const b = v.obj[tl * 32 + y * 4 + (x >> 1)]; c = x & 1 ? b >> 4 : b & 15; }
        if (c) d[(ty + y) * W + tx + x] = col[c];
      }
    }
    ctx.putImageData(img, 0, 0);
    const base = sub ? 512 : 0;
    let h = `<div class="dim mono">${oneD ? '1D ×' + bound : '2D'} · DISPCNT ${dc.toString(16)}</div>`;
    for (let k = 0; k < 128; k++) {
      const a0 = v.oam[base + k * 4], a1 = v.oam[base + k * 4 + 1], a2 = v.oam[base + k * 4 + 2];
      const aff = a0 & 0x100, off = !aff && (a0 & 0x200), shape = a0 >> 14;
      if (shape === 3) continue;
      const [w, hh] = SIZES[shape][a1 >> 14];
      let x = a1 & 511; if (x >= 256) x -= 512;
      h += `<div class="${off ? 'off' : ''}" data-k="${k}"><span>${k}</span><span>${x},${a0 & 255}</span><span>${w}×${hh}</span><span>t${(a2 & 1023).toString(16)} p${a2 >> 12}${a0 & 0x2000 ? ' 8bpp' : ''}${aff ? ' aff' : ''}</span></div>`;
    }
    $('#oamBox').innerHTML = h;
    $$('#oamBox [data-k]').forEach(e => e.onclick = () => {
      const k = +e.dataset.k, a0 = v.oam[base + k * 4], a1 = v.oam[base + k * 4 + 1], a2 = v.oam[base + k * 4 + 2];
      v.row = a2 >> 12; $('#vramRow').value = v.row; draw();
      const [w, hh] = SIZES[a0 >> 14][a1 >> 14], tl = oneD ? (a2 & 1023) * bound / 32 : a2 & 1023;
      ctx.strokeStyle = '#ffc93c';
      if (oneD) for (let q = 0; q < w * hh / 64; q++) { const u = tl + q; ctx.strokeRect((u & 31) * 8 + 0.5, (u >> 5) * 8 + 0.5, 7, 7); }
      else ctx.strokeRect((tl & 31) * 8 + 0.5, (tl >> 5) * 8 + 0.5, w - 1, hh - 1);
    });
  }
  function drawTex() {
    let h = `<div class="dim mono" style="margin-bottom:4px">${esc(t('vram.first512'))}</div><div class="pal" style="grid-template-columns:repeat(16,1fr)">`;
    for (let k = 0; k < 512; k++) { const [R, G, B] = c555(v.texpal[k]); h += `<i style="background:rgb(${R},${G},${B})" title="${k}"></i>`; }
    $('#palBox').innerHTML = h + '</div>';
    $('#oamBox').innerHTML = '';
    const fmt = +$('#texFmt').value, W = +$('#texW').value, off = parseInt($('#texOff').value) || 0, po = (parseInt($('#texPal').value) || 0) >> 1;
    const bpp = { 1: 8, 2: 2, 3: 4, 4: 8, 6: 8, 7: 16 }[fmt], Hh = Math.min(1024, Math.floor((v.tex.length - off) * 8 / bpp / W));
    cv.width = W; cv.height = Hh; cv.style.width = W * 2 + 'px'; cv.style.height = Hh * 2 + 'px';
    const img = ctx.createImageData(W, Hh), d = new Uint32Array(img.data.buffer);
    const px = (c, a = 255) => { const [R, G, B] = c555(c); return (a << 24 | B << 16 | G << 8 | R) >>> 0; };
    for (let p = 0; p < W * Hh; p++) {
      let o;
      if (fmt === 7) { const q = off + p * 2; o = v.tex[q] | v.tex[q + 1] << 8; d[p] = o & 0x8000 ? px(o) : 0; continue; }
      if (fmt === 2) o = (v.tex[off + (p >> 2)] >> ((p & 3) * 2)) & 3; else if (fmt === 3) o = (v.tex[off + (p >> 1)] >> ((p & 1) * 4)) & 15; else o = v.tex[off + p];
      d[p] = fmt === 1 ? px(v.texpal[po + (o & 31)], ((o >> 5) * 36) & 255) : fmt === 6 ? px(v.texpal[po + (o & 7)], ((o >> 3) * 8) & 255) : px(v.texpal[po + o]);
    }
    ctx.putImageData(img, 0, 0);
  }
  cv.addEventListener('mousemove', e => {
    const r = cv.getBoundingClientRect(), x = Math.floor((e.clientX - r.left) / r.width * cv.width), y = Math.floor((e.clientY - r.top) / r.height * cv.height);
    if (v.kind === 'tex') { setText($('#vramHover'), `x ${x} y ${y}`); return; }
    const tl = (y >> 3) * 32 + (x >> 3);
    setText($('#vramHover'), t('vram.hover', { t: tl.toString(16), b: (tl * ($('#vram8').checked ? 64 : 32)).toString(16) }));
  });
  (async () => { for (;;) { await sleep(500); if (isVisible('vram') && S.st && S.st.running && (v.dirty || $('#vramLive').checked)) { v.dirty = false; try { await load(); } catch {} } } })();
  return v;
})();

// ---------- the 3D world, the ROM (loaded with their view) ----------
const world = (() => {
  let w = null, loading = null;
  return {
    open() {
      if (!loading) loading = import('./world.js').then(m => { w = new m.World($('#world3d'), $('#worldSide')); }).catch(e => { console.warn('world.js', e); $('#world3d').innerHTML = `<p class="empty">${esc(t('world.unavailable', { e: e.message }))}</p>`; });
    },
    fit() { if (w) w.fit(); },
  };
})();
$('#wFit').onclick = () => world.fit();
const romTab = (() => {
  let r = null;
  return { open() { if (!r) r = import('./rom.js').then(m => m.init({ api, $ })).catch(e => { $('#romView').innerHTML = `<p class="empty">${esc(e.message)}</p>`; }); } };
})();

// ---------- language ----------
function relabel() {
  LEVELS.splice(0, LEVELS.length, ...list('levels'));
  fillBarSelects();
  fillLevelSelect();
  buildProps();
  buildActivity();
  perf.relabel();
  logs.redecode();
  padText();
  markSel();
  layout.render();
  ui(true);
  if (!S.n) buildScreens(0);
}
onLang(relabel);

// ---------- start ----------
{ const q = new URLSearchParams(location.search).get('layout'); if (q && presets[q]) { layout.tree = layout.parse(presets[q]()); layout.normalize(); } } // ?layout=bottom
applyI18n();
fillBarSelects();
fillLevelSelect();
buildProps();
buildActivity();
padText();
layout.render();
buildScreens(0);
link.connect();
logs.poll();
padLoop();
document.addEventListener('visibilitychange', () => { if (!document.hidden) fitSoon(); });
