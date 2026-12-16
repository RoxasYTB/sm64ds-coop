// Coop Lab: the workbench's tiling layout, VS Code editor groups style.
// The tree: a group {type:'g', views:[ids], active} or a split
// {type:'s', dir:'row'|'col', kids:[nodes], sizes:[flex weights]}.
// Tabs drag between groups (HTML5 drag and drop); dropping on a group's
// edge splits it; sashes resize; closed views wait in a hidden parking.
// The views' elements are created once and only moved around.
import { showMenu } from './menu.js';

const MIME = 'text/x-cooplab-view';
const MIN = 90; // px, a cell's smallest side while resizing
let gid = 0;
const group = (views = [], active) => ({ type: 'g', id: ++gid, views, active: active || views[0] || null });
const split = (dir, kids, sizes) => ({ type: 's', dir, kids, sizes: sizes || kids.map(() => 1) });
const div = (cls) => { const e = document.createElement('div'); e.className = cls; return e; };
const svg = id => `<svg aria-hidden="true"><use href="#${id}"/></svg>`;

export class Layout {
  // opts: root, parking, views (Map id -> {el, icon, title(), home:[ids], edge}),
  // presets {name: () => tree json}, t (i18n), store {get,set}, onRender(visibleSet), onMenuExtra(ctx) -> items
  constructor(o) {
    Object.assign(this, o);
    this.visible = new Set();
    this.focus = null;
    this.max = null;
    this.drag = null;
    const saved = this.store.get('layout', null);
    this.tree = (saved && saved.v === 2 && this.parse(saved.tree)) || this.parse(this.presets.default());
    this.normalize();
    this.root.addEventListener('dragend', () => this.endDrag());
    addEventListener('dragend', () => this.endDrag());
    addEventListener('drop', () => this.endDrag());
  }

  // ---- the tree ----
  parse(j, seen = new Set()) {
    if (!j || typeof j !== 'object') return null;
    if (j.type === 'g' || Array.isArray(j.views)) {
      const vs = (j.views || []).filter(v => this.views.has(v) && !seen.has(v) && seen.add(v));
      return group(vs, vs.includes(j.active) ? j.active : vs[0]);
    }
    if (Array.isArray(j.kids)) {
      const kids = [], sizes = [];
      j.kids.forEach((k, i) => { const n = this.parse(k, seen); if (n) { kids.push(n); sizes.push(+(j.sizes && j.sizes[i]) > 0 ? +j.sizes[i] : 1); } });
      if (!kids.length) return null;
      return split(j.dir === 'col' ? 'col' : 'row', kids, sizes);
    }
    return null;
  }
  ser(n) { return n.type === 'g' ? { type: 'g', views: [...n.views], active: n.active } : { type: 's', dir: n.dir, kids: n.kids.map(k => this.ser(k)), sizes: n.sizes.map(s => +s.toFixed(4)) }; }
  save() { this.store.set('layout', { v: 2, tree: this.ser(this.tree) }); }
  normalize() {
    const fix = n => {
      if (n.type === 'g') { if (!n.views.includes(n.active)) n.active = n.views[0] || null; return n.views.length ? n : null; }
      const kids = [], sizes = [];
      n.kids.forEach((k, i) => {
        const f = fix(k);
        if (!f) return;
        if (f.type === 's' && f.dir === n.dir) { const sum = f.sizes.reduce((a, b) => a + b, 0); f.kids.forEach((kk, j) => { kids.push(kk); sizes.push(n.sizes[i] * f.sizes[j] / sum); }); }
        else { kids.push(f); sizes.push(n.sizes[i]); }
      });
      if (!kids.length) return null;
      if (kids.length === 1) return kids[0];
      n.kids = kids; n.sizes = sizes;
      return n;
    };
    this.tree = fix(this.tree) || group();
    if (this.max && !this.groups().includes(this.max)) this.max = null;
    if (this.focus && !this.groups().includes(this.focus)) this.focus = null;
  }
  groups(n = this.tree, out = []) { if (n.type === 'g') out.push(n); else n.kids.forEach(k => this.groups(k, out)); return out; }
  find(id) { return this.groups().find(g => g.views.includes(id)) || null; }
  parentOf(x, n = this.tree) {
    if (n.type !== 's') return null;
    if (n.kids.includes(x)) return n;
    for (const k of n.kids) { const p = this.parentOf(x, k); if (p) return p; }
    return null;
  }
  replace(old, nw) {
    if (old === this.tree) { this.tree = nw; return; }
    const p = this.parentOf(old);
    p.kids[p.kids.indexOf(old)] = nw;
  }
  splitAt(target, ng, zone) {
    const dir = zone === 'left' || zone === 'right' ? 'row' : 'col', before = zone === 'left' || zone === 'top';
    const p = this.parentOf(target);
    if (p && p.dir === dir) {
      const i = p.kids.indexOf(target), s = p.sizes[i] / 2;
      p.sizes[i] = s;
      p.kids.splice(before ? i : i + 1, 0, ng);
      p.sizes.splice(before ? i : i + 1, 0, s);
    } else this.replace(target, split(dir, before ? [ng, target] : [target, ng]));
  }
  take(id) { // out of its group
    const g = this.find(id);
    if (!g) return;
    g.views.splice(g.views.indexOf(id), 1);
    if (g.active === id) g.active = g.views[Math.max(0, g.views.length - 1)] || null;
  }

  // ---- actions ----
  isVisible(id) { return this.visible.has(id); }
  isOpen(id) { return !!this.find(id); }
  activate(g, id) {
    g.active = id;
    if (this.max && this.max !== g) this.max = null;
    this.focus = g;
    this.render();
  }
  show(id) {
    const g = this.find(id);
    if (g) { if (g.active !== id || (this.max && this.max !== g)) this.activate(g, id); return; }
    this.open(id);
  }
  open(id, near) {
    const v = this.views.get(id);
    const home = (near ? [near] : []).concat(v.home || []).map(h => this.find(h)).find(Boolean);
    if (home) { home.views.push(id); home.active = id; this.focus = home; }
    else {
      const ng = group([id]);
      const empty = this.tree.type === 'g' && !this.tree.views.length;
      if (empty) this.tree = ng;
      else {
        const edge = v.edge || 'right', dir = edge === 'left' || edge === 'right' ? 'row' : 'col', before = edge === 'left' || edge === 'top';
        const t = this.tree;
        if (t.type === 's' && t.dir === dir) {
          const sum = t.sizes.reduce((a, b) => a + b, 0), s = sum * 0.3;
          before ? (t.kids.unshift(ng), t.sizes.unshift(s)) : (t.kids.push(ng), t.sizes.push(s));
        } else this.tree = split(dir, before ? [ng, t] : [t, ng], before ? [0.3, 0.7] : [0.7, 0.3]);
      }
      this.focus = ng;
    }
    this.max = null;
    this.normalize();
    this.render();
  }
  close(id) { this.take(id); this.normalize(); this.render(); }
  toggle(id) { this.isVisible(id) ? this.close(id) : this.show(id); }
  closeOthers(g, id) { g.views = [id]; g.active = id; this.normalize(); this.render(); }
  splitView(g, id, zone) {
    if (g.views.length < 2) return;
    this.take(id);
    this.splitAt(g, group([id]), zone);
    this.normalize();
    this.render();
  }
  toggleMax(g) { this.max = this.max === g ? null : g; this.render(); }
  preset(name) { this.max = null; this.tree = this.parse((this.presets[name] || this.presets.default)()); this.normalize(); this.render(); }
  move(id, target, zone, index) {
    const src = this.find(id);
    if (zone === 'center') {
      if (src === target) {
        const k = target.views.indexOf(id);
        target.views.splice(k, 1);
        if (index != null && index > k) index--;
      } else this.take(id);
      target.views.splice(index == null ? target.views.length : Math.min(index, target.views.length), 0, id);
      target.active = id;
      this.focus = target;
    } else {
      if (src === target && target.views.length === 1) return;
      this.take(id);
      const ng = group([id]);
      if (!target.views.length && target === this.tree) this.tree = ng;
      else this.splitAt(target, ng, zone);
      this.focus = ng;
    }
    this.max = null;
    this.normalize();
    this.render();
  }

  // ---- drawing ----
  render() {
    for (const v of this.views.values()) if (v.el.parentNode !== this.parking) this.parking.appendChild(v.el);
    this.root.textContent = '';
    this.visible = new Set();
    this.root.appendChild(this.build(this.max || this.tree));
    this.save();
    this.onRender(this.visible);
  }
  build(n) {
    if (n.type === 'g') return this.buildGroup(n);
    const el = div('lt-split ' + n.dir);
    n.kids.forEach((k, i) => {
      if (i) el.appendChild(this.sash(n, i));
      const cell = div('lt-cell');
      cell.style.flex = `${n.sizes[i]} 1 0px`;
      cell.appendChild(this.build(k));
      el.appendChild(cell);
    });
    return el;
  }
  buildGroup(g) {
    const el = div('lt-group' + (g === this.focus ? ' focus' : ''));
    const head = div('lt-head');
    head.setAttribute('role', 'tablist');
    const body = div('lt-body');
    for (const id of g.views) {
      const v = this.views.get(id);
      const tab = div('lt-tab' + (id === g.active ? ' on' : ''));
      tab.draggable = true;
      tab.tabIndex = 0;
      tab.setAttribute('role', 'tab');
      tab.setAttribute('aria-selected', id === g.active ? 'true' : 'false');
      tab.dataset.view = id;
      tab.innerHTML = `${svg(v.icon)}<span class="lt-label"></span><button class="lt-x" tabindex="-1">${svg('i-close')}</button>`;
      tab.querySelector('.lt-label').textContent = v.title();
      tab.querySelector('.lt-x').title = this.t('layout.close');
      tab.querySelector('.lt-x').onclick = e => { e.stopPropagation(); this.close(id); };
      tab.onclick = () => this.activate(g, id);
      tab.onkeydown = e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); this.activate(g, id); } };
      tab.onauxclick = e => { if (e.button === 1) { e.preventDefault(); this.close(id); } };
      tab.ondblclick = () => this.toggleMax(g);
      tab.oncontextmenu = e => { e.preventDefault(); e.stopPropagation(); this.menu(e, g, id); };
      tab.ondragstart = e => this.startDrag(e, id);
      head.appendChild(tab);
      v.el.hidden = id !== g.active;
      body.appendChild(v.el);
      if (id === g.active) this.visible.add(id);
    }
    if (!g.views.length) body.appendChild(Object.assign(div('lt-empty'), { textContent: this.t('layout.empty') }));
    head.appendChild(div('lt-fill'));
    const acts = div('lt-acts');
    const btn = (icon, title, fn) => { const b = document.createElement('button'); b.className = 'lt-act'; b.innerHTML = svg(icon); b.title = title; b.onclick = fn; acts.appendChild(b); };
    if (g.views.length > 1) btn('i-split', this.t('layout.splitRight'), () => this.splitView(g, g.active, 'right'));
    if (g.views.length) btn(this.max === g ? 'i-restore' : 'i-max', this.t(this.max === g ? 'layout.restore' : 'layout.maximize'), () => this.toggleMax(g));
    btn('i-more', this.t('layout.more'), e => { const r = e.currentTarget.getBoundingClientRect(); this.menu({ clientX: r.left, clientY: r.bottom + 2 }, g, g.active); });
    head.appendChild(acts);
    head.oncontextmenu = e => { e.preventDefault(); this.menu(e, g, null); };
    head.ondragover = e => this.overHead(e, g, head);
    head.ondragleave = () => this.clearIns(head);
    head.ondrop = e => { const d = this.dropData(e); if (!d) return; e.preventDefault(); const k = this.insIndex(e, head); this.endDrag(); this.move(d, g, 'center', k); };
    const drop = div('lt-drop');
    const ind = div('lt-ind');
    drop.appendChild(ind);
    drop.ondragover = e => { if (!this.drag) return; e.preventDefault(); e.dataTransfer.dropEffect = 'move'; ind.dataset.z = this.zone(e, drop); };
    drop.ondragleave = () => { delete ind.dataset.z; };
    drop.ondrop = e => { const d = this.dropData(e); if (!d) return; e.preventDefault(); const z = this.zone(e, drop); this.endDrag(); this.move(d, g, z); };
    el.addEventListener('pointerdown', () => { if (this.focus !== g) { this.focus = g; for (const x of this.root.querySelectorAll('.lt-group.focus')) x.classList.remove('focus'); el.classList.add('focus'); } }, true);
    el.append(head, body, drop);
    return el;
  }
  sash(n, i) {
    const s = div('lt-sash');
    s.onpointerdown = e => {
      e.preventDefault();
      const a = s.previousElementSibling, b = s.nextElementSibling, row = n.dir === 'row';
      const sz = x => (row ? x.getBoundingClientRect().width : x.getBoundingClientRect().height);
      const a0 = sz(a), b0 = sz(b), tot = a0 + b0, g = n.sizes[i - 1] + n.sizes[i], p0 = row ? e.clientX : e.clientY;
      const min = Math.min(MIN, tot / 2);
      s.setPointerCapture(e.pointerId);
      s.classList.add('drag');
      document.body.classList.add(row ? 'resizing-x' : 'resizing-y');
      const mv = ev => {
        const v = Math.max(min, Math.min(tot - min, a0 + (row ? ev.clientX : ev.clientY) - p0));
        n.sizes[i - 1] = g * v / tot; n.sizes[i] = g - n.sizes[i - 1];
        a.style.flex = `${n.sizes[i - 1]} 1 0px`; b.style.flex = `${n.sizes[i]} 1 0px`;
      };
      const up = () => { s.classList.remove('drag'); document.body.classList.remove('resizing-x', 'resizing-y'); s.removeEventListener('pointermove', mv); s.removeEventListener('pointerup', up); s.removeEventListener('pointercancel', up); this.save(); };
      s.addEventListener('pointermove', mv);
      s.addEventListener('pointerup', up);
      s.addEventListener('pointercancel', up);
    };
    s.ondblclick = () => { // even out the two neighbours
      const g = (n.sizes[i - 1] + n.sizes[i]) / 2;
      n.sizes[i - 1] = n.sizes[i] = g;
      s.previousElementSibling.style.flex = s.nextElementSibling.style.flex = `${g} 1 0px`;
      this.save();
    };
    return s;
  }

  // ---- drag and drop ----
  startDrag(e, id) {
    this.drag = id;
    e.dataTransfer.setData(MIME, id);
    e.dataTransfer.setData('text/plain', this.views.get(id).title());
    e.dataTransfer.effectAllowed = 'move';
    setTimeout(() => this.root.classList.add('lt-dnd'), 0);
  }
  endDrag() {
    this.drag = null;
    this.root.classList.remove('lt-dnd');
    for (const x of this.root.querySelectorAll('.lt-ind[data-z]')) delete x.dataset.z;
    for (const x of this.root.querySelectorAll('.lt-head')) this.clearIns(x);
  }
  dropData(e) { const d = e.dataTransfer.getData(MIME) || this.drag; return d && this.views.has(d) ? d : null; }
  zone(e, el) {
    const r = el.getBoundingClientRect(), x = (e.clientX - r.left) / r.width, y = (e.clientY - r.top) / r.height;
    const d = { left: x, right: 1 - x, top: y, bottom: 1 - y };
    const k = Object.keys(d).reduce((a, b) => (d[a] <= d[b] ? a : b));
    return d[k] > 0.28 ? 'center' : k;
  }
  insIndex(e, head) {
    const tabs = [...head.querySelectorAll('.lt-tab')];
    for (let k = 0; k < tabs.length; k++) { const r = tabs[k].getBoundingClientRect(); if (e.clientX < r.left + r.width / 2) return k; }
    return tabs.length;
  }
  overHead(e, g, head) {
    if (!this.drag) return;
    e.preventDefault();
    e.dataTransfer.dropEffect = 'move';
    const k = this.insIndex(e, head), tabs = [...head.querySelectorAll('.lt-tab')];
    this.clearIns(head);
    if (k < tabs.length) tabs[k].classList.add('ins'); else head.classList.add('ins-end');
  }
  clearIns(head) { head.classList.remove('ins-end'); for (const x of head.querySelectorAll('.ins')) x.classList.remove('ins'); }

  // ---- menus ----
  viewItems() {
    const t = this.t;
    return [{ head: t('menu.views') }, ...[...this.views.keys()].map(id => ({ label: this.views.get(id).title(), checked: this.isOpen(id), action: () => (this.isOpen(id) ? this.close(id) : this.show(id)) }))];
  }
  layoutItems() {
    const t = this.t;
    return [{ head: t('menu.layouts') }, ...Object.keys(this.presets).map(k => ({ label: t('preset.' + k), action: () => this.preset(k) }))];
  }
  menu(e, g, id) {
    const t = this.t, items = [];
    if (id) {
      items.push({ label: t('layout.close'), hint: t('layout.middleClick'), action: () => this.close(id) });
      items.push({ label: t('layout.closeOthers'), disabled: g.views.length < 2, action: () => this.closeOthers(g, id) });
      items.push({ label: t('layout.splitRight'), disabled: g.views.length < 2, action: () => this.splitView(g, id, 'right') });
      items.push({ label: t('layout.splitDown'), disabled: g.views.length < 2, action: () => this.splitView(g, id, 'bottom') });
      items.push({ label: t(this.max === g ? 'layout.restore' : 'layout.maximize'), hint: t('layout.dblClick'), action: () => this.toggleMax(g) });
      items.push({ sep: true });
    }
    items.push(...this.viewItems(), { sep: true }, ...this.layoutItems(), { sep: true }, { label: t('layout.reset'), action: () => this.preset('default') });
    showMenu(e.clientX, e.clientY, items);
  }
}
