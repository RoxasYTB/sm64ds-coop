// Coop Lab: the level in 3D (model and collision from the ROM, level.js; the
// characters, enemies and sky from models.js when it is there) with every
// console's view of every player and of the level's actors.
//  - A player's own console draws it solid; the other consoles' copies are
//    hollow, a line to the real one (the sync's error).
//  - Enemies: the reference console's (the host's, else the lowest) are drawn
//    white; one that differs on a console (moved, or missing there) takes that
//    console's player colour; one only another console has, hollow in its colour.
//  - Free camera: right drag looks, WASD/QE fly (physical keys: ZQSD on AZERTY),
//    Shift faster, wheel forward, middle drag pans, F frames everything.
//  - Drag a solid player: it is held live on its console (WebSocket "hold"),
//    at the height it had; wheel or Shift+drag changes the height, G puts it on
//    the ground under it. Released: "unhold", it falls from there.
// Positions come 30 times a second and are eased every display frame.
import * as THREE from 'three';
import { S, onState, PC, CHARS, LEVELS, levelName, api, select, sendLink, isVisible } from './lab.js';
import { t, onLang } from './ui/i18n.js';

let levelMod = null, modelsMod = null;
const levelReady = import('./level.js').then(m => (levelMod = m)).catch(e => { console.warn('level.js', e); return null; });
let romP = null;
const rom = () => romP || (romP = window.__labRom || (window.__labRom = api('rom').then(b => new Uint8Array(b))));
const modelsReady = import('./models.js').then(async m => { await m.initModels(await rom()); return (modelsMod = m); })
  .catch(e => { console.info('models.js not used:', e.message); return null; });
const $ = id => document.getElementById(id);
const UP = new THREE.Vector3(0, 1, 0);
const inLevel = s => s && s.lab && s.level >= 0 && s.level !== 255 && s.pl && s.pl[0] && s.pl[0].on;
const f0 = v => Math.round(v);

export class World {
  constructor(el, side) {
    this.el = el; this.side = side;
    window.labWorld = this; // (the console: labWorld.cam, .scene, .lvl)
    const r = this.r = new THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance' });
    r.setPixelRatio(Math.min(devicePixelRatio, 1.5));
    r.outputColorSpace = THREE.SRGBColorSpace;
    el.appendChild(r.domElement);
    r.domElement.tabIndex = 0;
    const sc = this.scene = new THREE.Scene();
    sc.background = new THREE.Color(0x101215);
    this.cam = new THREE.PerspectiveCamera(55, 1, 8, 250000);
    this.cam.position.set(1500, 1500, 1500);
    this.yaw = Math.PI / 4; this.pitch = -0.5; this.vel = new THREE.Vector3(); this.speed = 2200;
    this.keys = new Set(); this.look = null; this.pan = null; this.fly = false;
    // the DS's white light (models.js dsLights: the materials hold their ambient and emission);
    // a weak ambient for the lab's own markers and the level's few lit faces (no material ambient)
    const dl = new THREE.DirectionalLight(0xffffff, Math.PI); dl.position.set(0.4, 1, 0.3); sc.add(dl);
    sc.add(new THREE.AmbientLight(0xffffff, 1));
    this.grid = new THREE.GridHelper(40000, 200, 0x2c313a, 0x1d2026);
    this.grid.material.transparent = true; this.grid.material.opacity = 0.6;
    sc.add(this.grid);
    this.sky = null;
    this.marks = new Map(); // `${viewer}:${aid}` -> marker
    this.trails = new Map();
    const lg = new THREE.BufferGeometry();
    lg.setAttribute('position', new THREE.BufferAttribute(new Float32Array(6 * 64), 3));
    lg.setAttribute('color', new THREE.BufferAttribute(new Float32Array(6 * 64), 3));
    this.links = new THREE.LineSegments(lg, new THREE.LineBasicMaterial({ vertexColors: true, depthTest: false, transparent: true }));
    this.links.renderOrder = 10; this.links.frustumCulled = false;
    sc.add(this.links);
    // the drag's guide: a line down to the ground and a ring there
    this.guide = new THREE.Group();
    const gl = new THREE.BufferGeometry(); gl.setAttribute('position', new THREE.BufferAttribute(new Float32Array(6), 3));
    this.guideLine = new THREE.Line(gl, new THREE.LineDashedMaterial({ color: 0xffffff, dashSize: 30, gapSize: 20, depthTest: false, transparent: true }));
    this.guideLine.frustumCulled = false;
    this.guideRing = new THREE.Mesh(new THREE.RingGeometry(40, 56, 32), new THREE.MeshBasicMaterial({ color: 0xffffff, transparent: true, opacity: 0.7, side: THREE.DoubleSide, depthTest: false }));
    this.guideRing.rotation.x = -Math.PI / 2;
    this.guide.add(this.guideLine, this.guideRing); this.guide.visible = false; this.guide.renderOrder = 12;
    sc.add(this.guide);
    this.acts = this.actorLayer();
    this.parts = this.particleLayer();
    this.ray = new THREE.Raycaster();
    this.lvl = null; this.lvlKey = null; this.loadingKey = null;
    this.drag = null; this.pinned = new Map(); // marker key -> until (ms): ours, not the telemetry's
    this.fitted = false;
    this.last = performance.now();
    new ResizeObserver(() => this.size()).observe(el);
    this.size();
    this.input();
    this.fillSrc();
    onLang(() => { this.fillSrc(); this.info(t('world.help')); });
    $('wSrc').addEventListener('change', () => { this.lvlKey = null; this.fitted = false; if (S.st) this.state(S.st); });
    for (const id of ['wLevel', 'wColl', 'wGhost', 'wTrails', 'wActors']) { const c = $(id); if (c) c.addEventListener('change', () => this.toggles()); }
    this.info(t('world.help'));
    onState(st => this.state(st));
    if (S.st) this.state(S.st);
    const tick = () => { this.frame(); requestAnimationFrame(tick); };
    tick();
    setInterval(() => this.table(), 250);
  }
  info(s) { const e = $('wInfo'); if (e) { e.textContent = s; e.title = s; } }
  fillSrc() {
    const sel = $('wSrc'), v = sel.value || 'auto';
    sel.innerHTML = `<option value="auto">${t('world.srcAuto')}</option>` +
      LEVELS.map((n, i) => `<option value="${i}">${i} · ${n}</option>`).join('');
    sel.value = v;
  }
  size() {
    const w = this.el.clientWidth || 1, h = this.el.clientHeight || 1;
    this.r.setSize(w, h); this.cam.aspect = w / h; this.cam.updateProjectionMatrix();
    this.moved = performance.now();
  }
  toggles() {
    this.moved = performance.now();
    if (this.lvl) {
      this.lvl.group.visible = $('wLevel').checked;
      if (levelMod && levelMod.showCollision) levelMod.showCollision(this.lvl, $('wColl').checked);
    }
    for (const tr of this.trails.values()) tr.line.visible = $('wTrails').checked;
    this.acts.group.visible = !$('wActors') || $('wActors').checked;
  }

  // ---- which level, and loading it ----
  wanted(st) {
    const src = $('wSrc').value;
    if (src !== 'auto') return { level: +src, from: null };
    const me = st.inst[S.sel];
    if (inLevel(me)) return { level: me.level, from: me.i };
    const counts = new Map();
    for (const s of st.inst) if (inLevel(s)) counts.set(s.level, (counts.get(s.level) || 0) + (s.host ? 1.5 : 1));
    let best = null, n = 0;
    for (const [l, c] of counts) if (c > n) { best = l; n = c; }
    if (best === null) return null; // nobody in a level: keep what is shown
    return { level: best, from: (st.inst.find(s => inLevel(s) && s.level === best) || {}).i };
  }
  async level(st) {
    const w = this.wanted(st);
    if (!w) return;
    const key = String(w.level);
    if (key === this.lvlKey || key === this.loadingKey) return;
    this.loadingKey = key;
    this.shownLevel = w.level;
    this.info(t('world.loading', { name: levelName(w.level) }));
    try {
      await levelReady;
      if (!levelMod) throw new Error('level.js');
      const romB = await rom();
      const t0 = performance.now();
      let lvl;
      if (w.from != null) { // the console's RAM tells the stage (areas, unusual levels)
        const ram = await api('mem', { i: w.from, kind: 'ram', addr: 0x02000000, len: 0x400000 });
        lvl = await levelMod.loadLevel({ rom: romB, ram: new Uint8Array(ram), levelId: w.level });
      } else lvl = await levelMod.loadLevel({ rom: romB, levelId: w.level });
      if (this.loadingKey !== key) return;
      if (this.lvl) this.scene.remove(this.lvl.group);
      this.lvl = lvl;
      this.scene.add(lvl.group);
      if (lvl.bounds) this.grid.position.y = lvl.bounds.min.y - 1;
      this.toggles();
      this.lvlKey = key;
      this.fitted = false;
      for (const tr of this.trails.values()) tr.n = 0;
      this.skybox(w.level, lvl.name);
      this.info(t('world.loaded', { name: `${levelName(w.level)} (${lvl.name})`, ms: (performance.now() - t0).toFixed(0) }) + ' · ' + t('world.help'));
    } catch (e) {
      this.lvlKey = key;
      this.info(t('world.noScenery', { e: e.message }));
    } finally {
      if (this.loadingKey === key) this.loadingKey = null;
    }
  }
  async skybox(levelId, stage) {
    const m = await modelsReady;
    if (this.sky) { this.scene.remove(this.sky); this.sky = null; }
    if (!m || !m.createSkybox || new URLSearchParams(location.search).has('nosky')) return;
    try {
      const sky = await m.createSkybox(levelId, stage);
      if (sky && String(this.shownLevel) === String(levelId)) { this.sky = sky; this.scene.add(sky); }
    } catch (e) { console.warn('skybox', e); }
  }

  // ---- players ----
  marker(key, aid, solid) {
    let m = this.marks.get(key);
    if (m) return m;
    const color = new THREE.Color(PC[aid & 3]);
    const g = new THREE.Group();
    const mat = solid ? new THREE.MeshStandardMaterial({ color, roughness: 0.55, metalness: 0.05 })
      : new THREE.MeshBasicMaterial({ color, wireframe: true, transparent: true, opacity: 0.55 });
    const body = new THREE.Mesh(new THREE.CapsuleGeometry(38, 84, 4, 14), mat);
    body.position.y = 80;
    g.add(body);
    // the pick volume (also with a real model): a capsule, invisible
    const hit = new THREE.Mesh(new THREE.CapsuleGeometry(60, 110, 2, 8), new THREE.MeshBasicMaterial({ visible: false }));
    hit.position.y = 90; g.add(hit);
    m = { g, body, hit, mat };
    if (solid) {
      const ring = new THREE.Mesh(new THREE.RingGeometry(52, 64, 40), new THREE.MeshBasicMaterial({ color, transparent: true, opacity: 0.85, side: THREE.DoubleSide, depthTest: false }));
      ring.rotation.x = -Math.PI / 2; ring.position.y = 2; ring.renderOrder = 5;
      g.add(ring); m.ring = ring;
    }
    hit.userData.key = key;
    g.visible = false;
    this.scene.add(g);
    const tag = document.createElement('div');
    tag.className = 'tag';
    tag.style.setProperty('--pc', PC[aid & 3]);
    this.el.appendChild(tag);
    Object.assign(m, { key, aid, solid, tag, cur: new THREE.Vector3(), to: new THREE.Vector3(), ry: 0, toRy: 0, seen: 0, fresh: true, model: null, modelKey: '' });
    this.marks.set(key, m);
    return m;
  }
  realOf(m) { // the player's own console's marker
    const vs = this.views && this.views.get(m.aid), own = vs && vs.find(v => v.own);
    return own ? this.marks.get(`${own.i}:${m.aid}`) : null;
  }
  // the character's real model, once models.js is there (else the capsule stays)
  async dress(m, p) {
    if (!m.solid) return; // (another console's copy: its light capsule, no second skinned model)
    const mk = `${p.ch}:${p.bm === 4 ? 1 : 0}`;
    if (m.modelKey === mk || m.dressing === mk) return;
    m.dressing = mk;
    const mm = await modelsReady;
    if (!mm || !mm.createCharacter) return;
    try {
      const c = await mm.createCharacter(p.ch, { aid: m.aid, metal: p.bm === 4 });
      if (m.dressing !== mk) { if (c && c.dispose) c.dispose(); return; }
      if (m.model) { m.g.remove(m.model.object); if (m.model.dispose) m.model.dispose(); }
      m.model = c; m.modelKey = mk;
      m.g.add(c.object);
      m.body.visible = false;
    } catch (e) { console.warn('character', e); m.modelKey = mk; }
  }
  state(st) {
    if (!st.running || !isVisible('world')) return;
    this.level(st);
    const lv = this.shownLevel;
    const here = st.inst.filter(s => inLevel(s) && s.level === lv);
    this.here = here;
    const stamp = performance.now();
    this.views = new Map(); // aid -> [{i, p, own}]
    for (const s of here) s.pl.forEach((p, k) => {
      if (!p.on || (k > 0 && !p.ses)) return;
      const aid = k === 0 ? s.aid : p.aid;
      if (!this.views.has(aid)) this.views.set(aid, []);
      this.views.get(aid).push({ i: s.i, p, own: k === 0 });
    });
    for (const [aid, vs] of this.views) for (const v of vs) {
      const m = this.marker(`${v.i}:${aid}`, aid, v.own);
      m.seen = stamp; m.viewer = v.i; m.p = v.p;
      this.dress(m, v.p);
      if (this.drag && this.drag.m === m) continue;
      if ((this.pinned.get(m.key) || 0) > stamp) continue;
      if (m.to.x !== v.p.x || m.to.y !== v.p.y || m.to.z !== v.p.z) this.moved = performance.now();
      m.to.set(v.p.x, v.p.y, v.p.z);
      m.toRy = v.p.ry / 65536 * Math.PI * 2;
      if (m.fresh) { m.cur.copy(m.to); m.ry = m.toRy; m.fresh = false; }
      m.label = v.own ? `P${aid + 1} ${CHARS[v.p.ch]}` : '';
    }
    for (const m of this.marks.values()) if (m.seen !== stamp) { m.g.visible = false; m.tag.style.display = 'none'; m.fresh = true; }
    this.actors(st, here);
    if (!this.fitted && (this.views.size || this.lvl)) { this.fit(); this.fitted = true; }
  }

  // ---- the game's particles (dust, sparkles, splashes...): the shown console's,
  // [definition, x, y, z, rgb555] each, a soft additive sprite ----
  particleLayer() {
    const N = 400, geo = new THREE.BufferGeometry();
    const pos = new Float32Array(N * 3), col = new Float32Array(N * 3);
    geo.setAttribute('position', new THREE.BufferAttribute(pos, 3).setUsage(THREE.DynamicDrawUsage));
    geo.setAttribute('color', new THREE.BufferAttribute(col, 3).setUsage(THREE.DynamicDrawUsage));
    geo.setDrawRange(0, 0);
    const cv = document.createElement('canvas'); cv.width = cv.height = 64;
    const g = cv.getContext('2d'), gr = g.createRadialGradient(32, 32, 0, 32, 32, 32);
    gr.addColorStop(0, 'rgba(255,255,255,1)'); gr.addColorStop(0.35, 'rgba(255,255,255,0.65)'); gr.addColorStop(1, 'rgba(255,255,255,0)');
    g.fillStyle = gr; g.fillRect(0, 0, 64, 64);
    const mat = new THREE.PointsMaterial({ size: 46, map: new THREE.CanvasTexture(cv), vertexColors: true, transparent: true,
      depthWrite: false, blending: THREE.AdditiveBlending, sizeAttenuation: true });
    const pts = new THREE.Points(geo, mat);
    pts.frustumCulled = false; pts.renderOrder = 8;
    this.scene.add(pts);
    return { pts, pos, col, n: 0 };
  }
  particles(here) {
    const P = this.parts, show = !$('wActors') || $('wActors').checked;
    const src = here.find(s => s.i === S.sel && s.pt) || here.find(s => s.pt);
    const L = show && src ? src.pt : [];
    const n = Math.min(L.length, 400);
    for (let k = 0; k < n; k++) {
      const a = L[k], c = a[4];
      P.pos[k * 3] = a[1]; P.pos[k * 3 + 1] = a[2]; P.pos[k * 3 + 2] = a[3];
      const white = !c || c === 0x7fff;
      P.col[k * 3] = white ? 1 : (c & 31) / 31; P.col[k * 3 + 1] = white ? 0.95 : ((c >> 5) & 31) / 31; P.col[k * 3 + 2] = white ? 0.8 : ((c >> 10) & 31) / 31;
    }
    P.n = n;
    P.pts.geometry.setDrawRange(0, n);
    P.pts.geometry.attributes.position.needsUpdate = true;
    P.pts.geometry.attributes.color.needsUpdate = true;
  }

  // ---- enemies: every console's, compared with the reference console's ----
  actorLayer() {
    const group = new THREE.Group();
    const geo = new THREE.OctahedronGeometry(42, 0);
    const solid = new THREE.InstancedMesh(geo, new THREE.MeshStandardMaterial({ roughness: 0.6, metalness: 0.1 }), 1024);
    const hollow = new THREE.InstancedMesh(geo, new THREE.MeshBasicMaterial({ wireframe: true, transparent: true, opacity: 0.8 }), 512);
    const white = new THREE.Color(0xffffff);
    for (let i = 0; i < 1024; i++) solid.setColorAt(i, white);
    for (let i = 0; i < 512; i++) hollow.setColorAt(i, white);
    solid.count = hollow.count = 0; solid.frustumCulled = hollow.frustumCulled = false;
    group.add(solid, hollow);
    this.scene.add(group);
    return { group, solid, hollow, models: new Map(), list: [], stat: [] };
  }
  actors(st, here) {
    const A = this.acts;
    this.particles(here);
    if (!here.length || !$('wActors') || !$('wActors').checked) { A.solid.count = A.hollow.count = 0; A.list = []; A.stat = []; this.actorModels([]); return; }
    const ref = here.find(s => s.host) || here.reduce((a, b) => (a.i < b.i ? a : b));
    const key = a => (a[6] >= 0 ? `d${a[6]}:${a[1]}` : null);
    // match each console's actors to the reference's: level objects by death id, the rest by kind + nearest
    const refActs = (ref.act || []).filter(a => a[1] !== 0xbf);
    const out = refActs.map(a => ({ a, diff: null }));
    const extra = [];
    const stat = [];
    for (const s of here) {
      if (s === ref || !s.act) { if (s === ref) stat.push({ i: s.i, aid: s.aid, n: refActs.length, diff: 0, miss: 0, ref: true }); continue; }
      const byKey = new Map(), byId = new Map();
      for (const a of s.act) { const k = key(a); if (k) byKey.set(k, a); else { if (!byId.has(a[1])) byId.set(a[1], []); byId.get(a[1]).push(a); } }
      const used = new Set();
      let diff = 0, miss = 0;
      for (const o of out) {
        const a = o.a, k = key(a);
        let b = k ? byKey.get(k) : null;
        if (!k) {
          let best = null, bd = 400 * 400;
          for (const c of byId.get(a[1]) || []) { if (used.has(c)) continue; const d = (c[2] - a[2]) ** 2 + (c[3] - a[3]) ** 2 + (c[4] - a[4]) ** 2; if (d < bd) { bd = d; best = c; } }
          b = best;
        }
        if (b) used.add(b);
        const bad = !b || Math.hypot(b[2] - a[2], b[3] - a[3], b[4] - a[4]) > 100;
        if (bad) { if (!b) miss++; else diff++; if (o.diff === null) o.diff = s.aid; }
      }
      for (const a of s.act) if (!used.has(a) && a[1] !== 0xbf && !(key(a) && refActs.some(r => key(r) === key(a)))) extra.push({ a, aid: s.aid });
      stat.push({ i: s.i, aid: s.aid, n: s.act.length, diff, miss });
    }
    A.stat = stat.sort((x, y) => x.i - y.i); A.ref = ref;
    A.list = out;
    this.actorModels(out);
    // a marker where no model came, and over a model that differs (its console's colour)
    const m4 = new THREE.Matrix4(), q = new THREE.Quaternion(), v = new THREE.Vector3(), sc = new THREE.Vector3(1, 1, 1), c = new THREE.Color();
    let n = 0;
    for (const o of out) {
      if (n >= 1024) break;
      const e = A.models.get(o.a[0]), model = e && e.obj;
      // real textures only: a marker just where a console differs (its colour)
      if (o.diff === null) continue;
      q.setFromAxisAngle(UP, o.a[5] / 65536 * Math.PI * 2);
      v.set(o.a[2], o.a[3] + (model ? 260 : 50), o.a[4]);
      sc.setScalar(model ? 0.6 : 1);
      m4.compose(v, q, sc);
      A.solid.setMatrixAt(n, m4);
      A.solid.setColorAt(n, c.set(PC[o.diff & 3]));
      n++;
    }
    sc.setScalar(1);
    A.solid.count = n;
    A.solid.instanceMatrix.needsUpdate = true; if (A.solid.instanceColor) A.solid.instanceColor.needsUpdate = true;
    let h = 0;
    for (const e of extra) {
      if (h >= 512) break;
      v.set(e.a[2], e.a[3] + 50, e.a[4]); q.identity(); m4.compose(v, q, sc);
      A.hollow.setMatrixAt(h, m4); A.hollow.setColorAt(h, c.set(PC[e.aid & 3])); h++;
    }
    A.hollow.count = h;
    A.hollow.instanceMatrix.needsUpdate = true; if (A.hollow.instanceColor) A.hollow.instanceColor.needsUpdate = true;
  }
  // real models for the reference's actors (models.js createActor), kept by uniqueID
  actorModels(out) {
    const A = this.acts, mm = modelsMod;
    if (!mm || !mm.createActor) return;
    const seen = new Set();
    for (const o of out) {
      const uid = o.a[0];
      seen.add(uid);
      let e = A.models.get(uid);
      if (!e) {
        e = { obj: null, id: o.a[1] };
        A.models.set(uid, e);
        Promise.resolve(mm.createActor(o.a[1], { stage: this.lvl && this.lvl.name, param1: o.a[7] })).then(res => {
          if (!res || !res.object) return;
          if (A.models.get(uid) !== e) { if (res.dispose) res.dispose(); return; }
          e.obj = res.object; e.ctl = res; A.group.add(res.object);
        }).catch(() => {});
      }
      if (e.obj) {
        const a = o.a;
        // where it goes (frame() glides there: telemetry comes at 30/s or less)
        if (!e.to) { e.to = new THREE.Vector3(a[2], a[3], a[4]); e.obj.position.copy(e.to); e.ry = a[5] / 65536 * Math.PI * 2; }
        else if (e.to.x !== a[2] || e.to.y !== a[3] || e.to.z !== a[4]) { e.to.set(a[2], a[3], a[4]); this.moved = performance.now(); }
        e.toRy = a[5] / 65536 * Math.PI * 2;
        // full angle (x, z sent only when not 0) and the game's mScale, for the classes that draw with it
        e.orient = a.length > 8 && e.ctl.orient ? a : null;
        if (e.orient) e.ctl.orient(a[8], a[5], a[9]);
        if (e.ctl.mscale && e.ctl.setScale) { const k = a.length > 10 ? a : null; if (e.sk !== (k ? k[10] + ':' + k[11] + ':' + k[12] : '1')) { e.sk = k ? k[10] + ':' + k[11] + ':' + k[12] : '1'; e.ctl.setScale(k ? k[10] / 4096 : 1, k ? k[11] / 4096 : 1, k ? k[12] / 4096 : 1); } }
      }
    }
    for (const [uid, e] of A.models) if (!seen.has(uid)) { if (e.obj) A.group.remove(e.obj); if (e.ctl && e.ctl.dispose) e.ctl.dispose(); A.models.delete(uid); }
  }

  // ---- every display frame ----
  frame() {
    const now = performance.now();
    if (!isVisible('world')) { this.last = now; return; }
    // every display frame while the camera moves or a player is held; 60/s while
    // something in the world moves (telemetry in the last 400 ms); 15/s when all is still
    const busy = this.look || this.pan || this.drag || this.vel.lengthSq() > 1 || this.keys.size;
    const live = now - (this.moved || 0) < 400;
    // emulation stopped or paused: nothing animates; a picture when the view changes (the wheel,
    // a fit), else one a second (a model or texture loaded meanwhile)
    const frozen = !S.st || !S.st.running || S.st.paused;
    const p = this.cam.position, sig = `${p.x},${p.y},${p.z},${this.pitch},${this.yaw},${this.scene.children.length}`;
    if (!busy && (frozen && !live && sig === this.drawn ? now - this.last < 1000 : now - this.last < (live ? 15 : 66))) return;
    const dt = Math.min(0.1, (now - this.last) / 1000);
    this.last = now;
    this.flyStep(dt);
    const k = 1 - Math.exp(-dt * 18);
    const ghost = $('wGhost').checked;
    for (const m of this.marks.values()) {
      if (!m.seen || m.fresh) continue;
      m.cur.lerp(m.to, this.drag && this.drag.m === m ? 0.6 : k);
      let d = m.toRy - m.ry; d = Math.atan2(Math.sin(d), Math.cos(d)); m.ry += d * k;
      m.g.position.copy(m.cur);
      m.g.rotation.y = m.ry;
      if (m.solid) m.g.visible = true;
      else { // a copy shows only where it parts from the real one (in step: one model)
        const real = this.realOf(m);
        m.g.visible = ghost && (!real || real.cur.distanceTo(m.cur) > 60);
      }
      if (!m.g.visible) continue;
      if (m.model && m.model.setPose && m.p && m.p.bca != null) {
        // between two states the frame runs on at the pace the game showed
        // (frames per second from the last two states of that animation)
        const p = m.p, nfr = p.nfr || 0;
        if (p !== m.poseP) {
          if (m.poseP && m.poseP.bca === p.bca && now > m.poseT) {
            let d = p.fr - m.poseP.fr;
            if (nfr && d < -nfr / 2) d += nfr;
            const r = d / ((now - m.poseT) / 1000);
            m.poseRate = r >= 0 && r < 240 ? (m.poseRate == null ? r : m.poseRate * 0.6 + r * 0.4) : 0;
          } else m.poseRate = 60;
          m.poseP = p; m.poseT = now; m.poseFr = p.fr;
        }
        let fr = m.poseFr + (now - m.poseT) / 1000 * (m.poseRate ?? 60);
        if (nfr) fr = p.fr <= nfr ? (fr >= nfr ? fr % nfr : fr) : fr; // (a loop wraps, a one-shot stops at its last frame below)
        if (nfr && fr > nfr - 1 && m.poseRate === 0) fr = nfr - 1;
        m.model.setPose(p.bca, fr);
      }
    }
    // links between a player's copies and its real self; trails
    const pos = this.links.geometry.attributes.position, col = this.links.geometry.attributes.color;
    let n = 0;
    if (this.views) for (const [aid, vs] of this.views) {
      const real = this.marks.get(`${(vs.find(v => v.own) || {}).i}:${aid}`);
      if (!real) continue;
      if ($('wTrails').checked) this.trail(aid, real.cur);
      if (!ghost) continue;
      for (const v of vs) {
        if (v.own || n >= 64) continue;
        const m = this.marks.get(`${v.i}:${aid}`);
        if (!m) continue;
        const d = m.cur.distanceTo(real.cur);
        if (d <= 60) continue; // (in step: nothing drawn, as the copy)
        const c = new THREE.Color(d > 300 ? 0xe5646a : d > 60 ? 0xd9a441 : 0x5fbf7f);
        pos.setXYZ(n * 2, m.cur.x, m.cur.y + 80, m.cur.z); pos.setXYZ(n * 2 + 1, real.cur.x, real.cur.y + 80, real.cur.z);
        col.setXYZ(n * 2, c.r, c.g, c.b); col.setXYZ(n * 2 + 1, c.r, c.g, c.b);
        n++;
      }
    }
    this.links.geometry.setDrawRange(0, n * 2);
    pos.needsUpdate = col.needsUpdate = true;
    // follow the active console's player (the camera keeps its offset)
    if ($('wFollow').checked && !this.drag && !this.look) {
      const me = S.st && S.st.inst[S.sel];
      const m = me && me.lab ? this.marks.get(`${S.sel}:${me.aid}`) : null;
      if (m && m.g.visible) {
        if (!this.followOff) this.followOff = this.cam.position.clone().sub(m.cur);
        this.cam.position.lerp(m.cur.clone().add(this.followOff), k);
      }
    } else this.followOff = null;
    for (const e of this.acts.models.values()) {
      if (!e.obj) continue;
      if (e.to) e.obj.position.lerp(e.to, k);
      if (!e.orient && e.toRy !== undefined) { let d = e.toRy - e.ry; d = Math.atan2(Math.sin(d), Math.cos(d)); e.ry += d * k; e.obj.rotation.set(0, e.ry, 0); }
      if (e.ctl && e.ctl.tick) e.ctl.tick(dt);
    }
    if (!this.gameCam()) this.cam.rotation.set(this.pitch, this.yaw, 0, 'YXZ');
    const r0 = performance.now();
    this.r.render(this.scene, this.cam);
    this.tags();
    this.drawn = sig;
    // the cost, for the Performance view
    const st = this.stat || (this.stat = { n: 0, t: now, ms: 0 });
    st.ms = st.ms * 0.9 + (performance.now() - r0) * 0.1; st.n++;
    if (now - st.t > 1000) { S.world3d = { fps: st.n * 1000 / (now - st.t), ms: st.ms, calls: this.r.info.render.calls, tris: this.r.info.render.triangles }; st.n = 0; st.t = now; }
  }
  // the game's own camera (telemetry "cam": g_view_mtx 4x3 + the GPU's projection, fx32; the GPU's
  // world is ours >> 3): the picture of that console's top screen, to check the placement
  gameCam() {
    const on = $('wGameCam') && $('wGameCam').checked;
    const me = on && S.st && S.st.inst[S.sel], c = me && me.cam;
    if (!c || c.length < 28 || !(c[0] | c[4] | c[8])) { if (this.gcOn) { this.gcOn = false; this.cam.fov = 55; this.cam.updateProjectionMatrix(); } return false; }
    if (c !== this._gcLast) { this._gcLast = c; this.moved = performance.now(); }
    const f = 1 / 4096, m = this._gcM || (this._gcM = new THREE.Matrix4());
    m.set(c[0] * f, c[3] * f, c[6] * f, c[9] * f, c[1] * f, c[4] * f, c[7] * f, c[10] * f, c[2] * f, c[5] * f, c[8] * f, c[11] * f, 0, 0, 0, 1);
    m.multiply(this._gcS || (this._gcS = new THREE.Matrix4().makeScale(1 / 8, 1 / 8, 1 / 8))).invert();
    const s = this._gcV || (this._gcV = new THREE.Vector3());
    m.decompose(this.cam.position, this.cam.quaternion, s);
    const py = c[12 + 11] ? c[12 + 5] / -c[12 + 11] : 0; // (the projection is scaled by its W scale: y over -w)
    const fov = py > 0 ? 2 * Math.atan(1 / py) * 180 / Math.PI : 55;
    if (Math.abs(fov - this.cam.fov) > 0.01) { this.cam.fov = fov; this.cam.updateProjectionMatrix(); }
    // leaving it: the free camera goes on from here
    const e = this._gcE || (this._gcE = new THREE.Euler());
    e.setFromQuaternion(this.cam.quaternion, 'YXZ'); this.pitch = e.x; this.yaw = e.y;
    this.gcOn = true;
    return true;
  }
  trail(aid, p) {
    let tr = this.trails.get(aid);
    if (!tr) {
      const geo = new THREE.BufferGeometry();
      geo.setAttribute('position', new THREE.BufferAttribute(new Float32Array(3 * 2000), 3));
      tr = { n: 0, line: new THREE.Line(geo, new THREE.LineBasicMaterial({ color: PC[aid & 3], transparent: true, opacity: 0.5 })) };
      tr.line.frustumCulled = false;
      this.scene.add(tr.line);
      this.trails.set(aid, tr);
    }
    const a = tr.line.geometry.attributes.position;
    if (tr.n) { const dx = a.getX(tr.n - 1) - p.x, dy = a.getY(tr.n - 1) - p.y - 6, dz = a.getZ(tr.n - 1) - p.z; if (dx * dx + dy * dy + dz * dz < 400) return; }
    if (tr.n >= 2000) { a.array.copyWithin(0, 3); tr.n--; }
    a.setXYZ(tr.n++, p.x, p.y + 6, p.z);
    a.needsUpdate = true;
    tr.line.geometry.setDrawRange(0, tr.n);
  }
  tags() {
    const w = this.el.clientWidth, h = this.el.clientHeight, v = new THREE.Vector3();
    for (const m of this.marks.values()) {
      if (!m.g.visible || !m.label) { if (m.tag.style.display !== 'none') m.tag.style.display = 'none'; continue; }
      v.copy(m.cur); v.y += 210; v.project(this.cam);
      if (v.z > 1 || v.z < -1) { m.tag.style.display = 'none'; continue; }
      m.tag.style.display = '';
      const lab = this.drag && this.drag.m === m ? `${m.label} · y ${f0(m.to.y)}` : m.label;
      if (m.tag.textContent !== lab) m.tag.textContent = lab;
      m.tag.style.transform = `translate(${((v.x + 1) / 2 * w).toFixed(1)}px, ${((1 - v.y) / 2 * h).toFixed(1)}px) translate(-50%, -100%)`;
    }
  }

  // ---- the free camera ----
  fwd() { return new THREE.Vector3(0, 0, -1).applyEuler(new THREE.Euler(this.pitch, this.yaw, 0, 'YXZ')); }
  flyStep(dt) {
    const K = this.keys, f = this.fwd(), r = new THREE.Vector3().crossVectors(f, UP).normalize();
    const want = new THREE.Vector3();
    if (this.fly) {
      if (K.has('KeyW')) want.add(f);
      if (K.has('KeyS')) want.sub(f);
      if (K.has('KeyD')) want.add(r);
      if (K.has('KeyA')) want.sub(r);
      if (K.has('KeyE') || K.has('Space')) want.y += 1;
      if (K.has('KeyQ') || K.has('KeyC')) want.y -= 1;
    }
    if (want.lengthSq()) want.normalize().multiplyScalar(this.speed * (K.has('ShiftLeft') || K.has('ShiftRight') ? 4 : 1));
    this.vel.lerp(want, 1 - Math.exp(-dt * 10));
    if (this.vel.lengthSq() > 1) this.cam.position.addScaledVector(this.vel, dt);
  }
  lookAt(p, dist) {
    const d = dist || 1800;
    const dir = this.fwd();
    this.cam.position.copy(p).addScaledVector(dir, -d);
  }
  aim(p) { // turn the camera toward p
    const d = p.clone().sub(this.cam.position);
    this.yaw = Math.atan2(-d.x, -d.z);
    this.pitch = Math.atan2(d.y, Math.hypot(d.x, d.z));
  }

  // ---- input: camera and the drag ----
  pick(e) {
    const r = this.r.domElement.getBoundingClientRect();
    this.ray.setFromCamera(new THREE.Vector2((e.clientX - r.left) / r.width * 2 - 1, -(e.clientY - r.top) / r.height * 2 + 1), this.cam);
  }
  hitMarker() {
    const hits = [...this.marks.values()].filter(m => m.solid && m.g.visible).map(m => m.hit);
    const h = this.ray.intersectObjects(hits, false)[0];
    return h ? this.marks.get(h.object.userData.key) : null;
  }
  groundBelow(p) {
    if (!this.lvl || !this.lvl.collision) return null;
    const rc = new THREE.Raycaster(new THREE.Vector3(p.x, p.y + 40, p.z), new THREE.Vector3(0, -1, 0), 0, 60000);
    const h = rc.intersectObject(this.lvl.collision, true)[0];
    return h ? h.point.y : null;
  }
  sendHold(m) {
    const now = performance.now();
    if (this.drag && now - (this.drag.sent || 0) < 30) return;
    if (this.drag) this.drag.sent = now;
    sendLink(`hold ${m.viewer} ${m.to.x.toFixed(1)} ${m.to.y.toFixed(1)} ${m.to.z.toFixed(1)}`);
    this.info(t('world.moving', { p: m.aid + 1, x: f0(m.to.x), y: f0(m.to.y), z: f0(m.to.z) }));
  }
  showGuide(p) {
    const g = this.groundBelow(p);
    if (g === null) { this.guide.visible = false; return; }
    const a = this.guideLine.geometry.attributes.position;
    a.setXYZ(0, p.x, p.y + 80, p.z); a.setXYZ(1, p.x, g, p.z); a.needsUpdate = true;
    this.guideLine.computeLineDistances();
    this.guideRing.position.set(p.x, g + 2, p.z);
    this.guide.visible = true;
  }
  input() {
    const cv = this.r.domElement;
    cv.addEventListener('contextmenu', e => e.preventDefault());
    cv.addEventListener('pointerdown', e => {
      cv.focus({ preventScroll: true });
      this.pick(e);
      if (e.button === 0) {
        const m = this.hitMarker();
        if (!m) { this.look = { x: e.clientX, y: e.clientY, orbit: true }; cv.setPointerCapture(e.pointerId); return; }
        select(m.viewer);
        // a horizontal plane at the player's height; its height moves with the wheel / Shift
        this.drag = { m, y: m.cur.y, plane: new THREE.Plane(UP, -m.cur.y), off: null, lastY: e.clientY };
        const p = new THREE.Vector3();
        if (this.ray.ray.intersectPlane(this.drag.plane, p)) this.drag.off = m.cur.clone().sub(p).setY(0);
        m.to.copy(m.cur);
        cv.setPointerCapture(e.pointerId);
        this.el.classList.add('drag');
        this.sendHold(m);
      } else if (e.button === 2) {
        this.look = { x: e.clientX, y: e.clientY }; this.fly = true;
        cv.setPointerCapture(e.pointerId);
      } else if (e.button === 1) {
        this.pan = { x: e.clientX, y: e.clientY }; e.preventDefault();
        cv.setPointerCapture(e.pointerId);
      }
    });
    cv.addEventListener('pointermove', e => {
      if (this.look) {
        const dx = e.clientX - this.look.x, dy = e.clientY - this.look.y;
        this.look.x = e.clientX; this.look.y = e.clientY;
        this.yaw -= dx * 0.004; this.pitch = Math.max(-1.55, Math.min(1.55, this.pitch - dy * 0.004));
        return;
      }
      if (this.pan) {
        const dx = e.clientX - this.pan.x, dy = e.clientY - this.pan.y;
        this.pan.x = e.clientX; this.pan.y = e.clientY;
        const s = this.speed * 0.0012, f = this.fwd(), r = new THREE.Vector3().crossVectors(f, UP).normalize(), u = new THREE.Vector3().crossVectors(r, f);
        this.cam.position.addScaledVector(r, -dx * s).addScaledVector(u, dy * s);
        return;
      }
      this.pick(e);
      const d = this.drag;
      if (!d) { this.el.classList.toggle('grab', !!this.hitMarker()); return; }
      if (e.shiftKey) { // Shift: up and down with the mouse
        d.y -= (e.clientY - d.lastY) * Math.max(2, this.cam.position.distanceTo(d.m.cur) / 600);
        d.lastY = e.clientY;
        d.m.to.y = d.y; d.plane.constant = -d.y;
      } else {
        d.lastY = e.clientY;
        const p = new THREE.Vector3();
        if (!this.ray.ray.intersectPlane(d.plane, p)) return;
        if (d.off) p.add(d.off);
        d.m.to.set(p.x, d.y, p.z);
      }
      this.showGuide(d.m.to);
      this.sendHold(d.m);
    });
    const end = e => {
      if (this.look || this.pan) { this.look = this.pan = null; this.fly = false; this.keys.clear(); return; }
      if (!this.drag) return;
      const { m } = this.drag;
      this.drag = null;
      this.guide.visible = false;
      this.el.classList.remove('drag');
      this.pinned.set(m.key, performance.now() + 500);
      sendLink(`hold ${m.viewer} ${m.to.x.toFixed(1)} ${m.to.y.toFixed(1)} ${m.to.z.toFixed(1)}`);
      setTimeout(() => sendLink(`unhold ${m.viewer}`), 60);
      this.info(t('world.placed', { p: m.aid + 1, x: f0(m.to.x), y: f0(m.to.y), z: f0(m.to.z) }));
    };
    cv.addEventListener('pointerup', end);
    cv.addEventListener('pointercancel', end);
    cv.addEventListener('wheel', e => {
      e.preventDefault();
      const d = this.drag;
      if (d) { // the held player's height
        d.y -= Math.sign(e.deltaY) * (e.altKey ? 10 : 60);
        d.m.to.y = d.y; d.plane.constant = -d.y;
        this.showGuide(d.m.to); this.sendHold(d.m);
        return;
      }
      if (this.fly) { this.speed = Math.max(200, Math.min(40000, this.speed * (e.deltaY < 0 ? 1.2 : 1 / 1.2))); return; }
      // forward / back along the view, toward the cursor
      this.pick(e);
      this.cam.position.addScaledVector(this.ray.ray.direction, -Math.sign(e.deltaY) * this.speed * 0.25);
    }, { passive: false });
    cv.addEventListener('dblclick', e => {
      this.pick(e);
      const m = this.hitMarker();
      if (m) { this.lookAt(m.cur.clone().setY(m.cur.y + 80), 900); return; }
      if (this.lvl && this.lvl.collision) { const h = this.ray.intersectObject(this.lvl.collision, true)[0]; if (h) this.lookAt(h.point, this.cam.position.distanceTo(h.point) * 0.5); }
    });
    // keys: only while the camera flies (right button) or a player is held, so the DS keys keep theirs
    addEventListener('keydown', e => {
      if (!this.fly && !this.drag) return;
      if (this.drag && e.code === 'KeyG') {
        const g = this.groundBelow(this.drag.m.to);
        if (g !== null) { this.drag.y = g + 1; this.drag.m.to.y = g + 1; this.drag.plane.constant = -this.drag.y; this.showGuide(this.drag.m.to); this.sendHold(this.drag.m); }
      }
      this.keys.add(e.code);
      e.preventDefault(); e.stopImmediatePropagation();
    }, true);
    addEventListener('keyup', e => {
      if (!this.keys.has(e.code)) return;
      this.keys.delete(e.code);
      e.preventDefault(); e.stopImmediatePropagation();
    }, true);
    addEventListener('blur', () => { this.keys.clear(); this.fly = false; this.look = null; });
  }

  fit() {
    const box = new THREE.Box3();
    let any = false;
    for (const m of this.marks.values()) if (m.g.visible || (m.seen && !m.fresh)) { box.expandByPoint(m.to); any = true; }
    if (!any && this.lvl && this.lvl.bounds) { box.copy(this.lvl.bounds); any = true; }
    if (!any) return;
    const c = box.getCenter(new THREE.Vector3()), size = Math.max(2600, box.getSize(new THREE.Vector3()).length());
    this.cam.position.set(c.x + size * 0.6, c.y + size * 0.55, c.z + size * 0.6);
    this.aim(c);
    this.speed = Math.max(800, Math.min(12000, size * 0.6));
  }

  table() {
    if (!isVisible('worldinfo') && !isVisible('world')) return;
    if (!S.st || !S.st.running) return;
    const me = S.st.inst[S.sel];
    if (!me || !me.lab) { this.side.innerHTML = `<p class="empty">${t('world.noLab')}</p>`; return; }
    const rows = [], own = [];
    if (this.views) for (const [aid, vs] of this.views) {
      const real = vs.find(v => v.own);
      if (real) own.push({ aid, p: real.p, i: real.i });
      if (real) for (const v of vs) if (!v.own) rows.push({ aid, who: v.i, d: Math.hypot(v.p.x - real.p.x, v.p.y - real.p.y, v.p.z - real.p.z) });
    }
    const cls = d => (d > 300 ? 'bad' : d > 60 ? 'warn' : 'ok');
    const here = (this.here || []).length;
    const A = this.acts;
    const actRows = (A.stat || []).map(s => `<tr><td style="color:${PC[s.aid & 3]}">P${s.aid + 1}${s.ref ? ' ★' : ''}</td><td class="r">${s.n}</td><td class="r ${s.diff ? 'warn' : 'ok'}">${s.ref ? '—' : s.diff}</td><td class="r ${s.miss ? 'bad' : 'ok'}">${s.ref ? '—' : s.miss}</td></tr>`).join('');
    const html = `<h3>${levelName(this.shownLevel ?? me.level)}</h3>
      <div class="dim">${this.lvl ? this.lvl.name + ' · ' : ''}${t('world.consolesHere', { n: here, p: S.sel + 1 })}</div>
      <h3>${t('world.copyErr')}</h3>
      ${rows.length ? `<table class="t"><tr><th>${t('world.player')}</th><th>${t('world.at')}</th><th class="r">${t('world.err')}</th></tr>${rows.sort((a, b) => b.d - a.d).map(r => `<tr><td style="color:${PC[r.aid & 3]}">P${r.aid + 1}</td><td>P${r.who + 1}</td><td class="r ${cls(r.d)}">${r.d.toFixed(0)}</td></tr>`).join('')}</table>`
        : `<p class="dim">${t('world.noCopies')}</p>`}
      <h3>${t('world.positions')}</h3>
      <table class="t"><tr><th></th><th class="r">x</th><th class="r">y</th><th class="r">z</th><th class="r">${t('world.angle')}</th></tr>
      ${own.sort((a, b) => a.aid - b.aid).map(o => `<tr><td style="color:${PC[o.aid & 3]}">P${o.aid + 1}</td><td class="r">${o.p.x.toFixed(0)}</td><td class="r">${o.p.y.toFixed(0)}</td><td class="r">${o.p.z.toFixed(0)}</td><td class="r">${((o.p.ry & 0xffff) / 65536 * 360).toFixed(0)}°</td></tr>`).join('')}</table>
      <p class="dim" style="margin-top:8px">${t('world.legend')}</p>
      ${actRows ? `<h3>${t('world.actSync')}</h3><div class="dim">${t('world.actRef', { p: (A.ref ? A.ref.aid : 0) + 1 })}</div>
      <table class="t"><tr><th></th><th class="r">${t('world.actCount')}</th><th class="r">${t('world.actDiff')}</th><th class="r">${t('world.actMiss')}</th></tr>${actRows}</table>
      <p class="dim" style="margin-top:8px">${t('world.actLegend')}</p>` : ''}`;
    if (html !== this.lastSide) { this.side.innerHTML = html; this.lastSide = html; }
  }
}
