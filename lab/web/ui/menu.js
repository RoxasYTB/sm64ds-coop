// Coop Lab: context menus. showMenu(x, y, items): items are
// {label, action, checked?, disabled?, hint?, icon?} | {sep: true} | {head: 'text'}.
let box = null;
function close() { if (box) { box.remove(); box = null; } }
addEventListener('pointerdown', e => { if (box && !box.contains(e.target)) close(); }, true);
addEventListener('keydown', e => { if (box && e.key === 'Escape') { e.preventDefault(); close(); } }, true);
addEventListener('blur', close);
addEventListener('resize', close);

export function showMenu(x, y, items) {
  close();
  box = document.createElement('div');
  box.className = 'menu';
  box.setAttribute('role', 'menu');
  for (const it of items) {
    if (it.sep) { box.appendChild(Object.assign(document.createElement('div'), { className: 'menu-sep' })); continue; }
    if (it.head) { box.appendChild(Object.assign(document.createElement('div'), { className: 'menu-head', textContent: it.head })); continue; }
    const b = document.createElement('button');
    b.className = 'menu-item';
    b.setAttribute('role', it.checked != null ? 'menuitemcheckbox' : 'menuitem');
    if (it.checked != null) b.setAttribute('aria-checked', it.checked ? 'true' : 'false');
    b.disabled = !!it.disabled;
    b.innerHTML = `<span class="menu-chk">${it.checked ? '<svg><use href="#i-check"/></svg>' : ''}</span><span class="menu-l"></span><span class="menu-h"></span>`;
    b.querySelector('.menu-l').textContent = it.label;
    b.querySelector('.menu-h').textContent = it.hint || '';
    b.onclick = () => { close(); it.action && it.action(); };
    box.appendChild(b);
  }
  document.body.appendChild(box);
  const r = box.getBoundingClientRect();
  box.style.left = Math.max(4, Math.min(x, innerWidth - r.width - 4)) + 'px';
  box.style.top = Math.max(4, Math.min(y, innerHeight - r.height - 4)) + 'px';
  const first = box.querySelector('.menu-item:not(:disabled)');
  if (first) first.focus({ preventScroll: true });
  box.addEventListener('keydown', e => {
    const its = [...box.querySelectorAll('.menu-item:not(:disabled)')], k = its.indexOf(document.activeElement);
    if (e.key === 'ArrowDown') { e.preventDefault(); its[(k + 1) % its.length].focus(); }
    if (e.key === 'ArrowUp') { e.preventDefault(); its[(k - 1 + its.length) % its.length].focus(); }
  });
}
export const closeMenu = close;
