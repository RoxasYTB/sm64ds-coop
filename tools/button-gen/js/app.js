/* Button Generator: the page. State in the URL hash, so a button is a link. */
(function () {
  const $ = id => document.getElementById(id);
  const T = {
    fr: {
      sub: 'Boutons en bois du menu titre de Super Mario 64 DS', text: 'Texte', color: 'Couleur du bois', wood: 'Motif boisé',
      reroll: 'Nouveau motif', seed: 'graine', contrast: 'Contraste des veines', shape: 'Forme',
      icon: 'Icône DS (comme HOST / JOIN / VS)', bounce: 'Lettres qui sautillent (±1 px)', minw: 'Largeur min.', minwHint: 'px (0 : suit le texte)',
      export: 'Export PNG', exportHint: '1x : un pixel par pixel DS, couleurs RGB555. 4x : agrandi au plus proche, net.',
      share: 'Lien', examples: 'Exemples', copied: 'lien copié',
      textHint: 'A–Z, 0–9 et ! ? . , \' : - + /. Les accents sont retirés ; trop long, le texte se resserre jusqu’à la largeur du bouton ADVENTURE (120 px) ; au-delà le bouton s’élargit plutôt que d’écraser les lettres.',
      squeezed: 'texte resserré', wider: 'plus large qu’ADVENTURE (120 px)',
      foot: 'Lettres : HOST/JOIN du mod co-op, A D E R U V calquées sur ADVENTURE, le reste dessiné dans ce style. Rien de la ROM n’est chargé.',
    },
    en: {
      sub: 'Wooden title-menu buttons of Super Mario 64 DS', text: 'Text', color: 'Wood colour', wood: 'Wood grain',
      reroll: 'New grain', seed: 'seed', contrast: 'Grain contrast', shape: 'Shape',
      icon: 'DS icon (as on HOST / JOIN / VS)', bounce: 'Bouncy letters (±1 px)', minw: 'Min. width', minwHint: 'px (0: follows the text)',
      export: 'PNG export', exportHint: '1x: one pixel per DS pixel, RGB555 colours. 4x: nearest-neighbour, crisp.',
      share: 'Link', examples: 'Examples', copied: 'link copied',
      textHint: 'A–Z, 0–9 and ! ? . , \' : - + /. Accents are dropped; a long text is drawn tighter, up to the ADVENTURE button\'s width (120 px); past that the button grows rather than crush the letters.',
      squeezed: 'text tightened', wider: 'wider than ADVENTURE (120 px)',
      foot: 'Letters: HOST/JOIN from the co-op mod, A D E R U V traced from ADVENTURE, the rest drawn in that style. Nothing is loaded from the ROM.',
    },
  };
  let lang = (navigator.language || 'fr').startsWith('fr') ? 'fr' : 'en';
  const tr = k => T[lang][k] || k;
  function applyLang() {
    document.documentElement.lang = lang;
    document.querySelectorAll('[data-i18n]').forEach(e => { e.textContent = tr(e.dataset.i18n); });
    document.querySelectorAll('#lang button').forEach(b => b.classList.toggle('on', b.dataset.lang === lang));
    draw();
  }

  /* presets: HOST and JOIN as in the mod (grain contrast 1: their own) */
  const SWATCHES = ['#FF7320', '#A4D539', '#EEAC4A', '#E8B060', '#5A8CFF', '#C060E0', '#E04848', '#9AA0A8'];
  const EXAMPLES = [
    { text: 'HOST', color: '#FF7320', icon: true, minWidth: 96, contrast: 1, seed: 1846 },
    { text: 'JOIN', color: '#A4D539', icon: true, minWidth: 96, contrast: 1, seed: 3 },
    { text: 'OPTIONS', color: '#5A8CFF', icon: false, minWidth: 96, contrast: 1.6, seed: 2024 },
    { text: 'PLAY!', color: '#C060E0', icon: true, minWidth: 0, contrast: 1.8, seed: 77 },
  ];

  const S = { text: 'HOST', color: '#FF7320', seed: 1846, icon: true, bounce: false, minWidth: 96, contrast: 1 };
  const randSeed = () => 1 + Math.floor(Math.random() * 0xfffffffe);

  function fromHash() {
    const p = new URLSearchParams(location.hash.slice(1));
    if (p.has('t')) S.text = p.get('t');
    if (/^[0-9a-f]{6}$/i.test(p.get('c') || '')) S.color = '#' + p.get('c').toUpperCase();
    if (p.has('s')) S.seed = (+p.get('s') >>> 0) || 1;
    if (p.has('i')) S.icon = p.get('i') === '1';
    if (p.has('b')) S.bounce = p.get('b') === '1';
    if (p.has('w')) S.minWidth = Math.max(0, Math.min(256, +p.get('w') | 0));
    if (p.has('k')) S.contrast = Math.max(1, Math.min(2.6, +p.get('k') || 1));
  }
  function toHash() {
    const p = new URLSearchParams({ t: S.text, c: S.color.slice(1), s: S.seed, i: S.icon ? 1 : 0, b: S.bounce ? 1 : 0, w: S.minWidth, k: S.contrast });
    history.replaceState(null, '', '#' + p.toString());
  }
  function toUi() {
    $('text').value = S.text; $('hex').value = S.color; $('pick').value = S.color.toLowerCase();
    $('seed').value = S.seed; $('icon').checked = S.icon; $('bounce').checked = S.bounce; $('minw').value = S.minWidth;
    $('contrast').value = S.contrast; $('contrastV').textContent = (+S.contrast).toFixed(1);
    document.querySelectorAll('#swatches button').forEach(b => b.classList.toggle('on', b.dataset.c === S.color));
  }

  function paint(cv, o, scale) {
    const img = new ImageData(o.data, o.w, o.h);
    const src = document.createElement('canvas'); src.width = o.w; src.height = o.h;
    src.getContext('2d').putImageData(img, 0, 0);
    cv.width = o.w * scale; cv.height = o.h * scale;
    const g = cv.getContext('2d'); g.imageSmoothingEnabled = false;
    g.clearRect(0, 0, cv.width, cv.height); g.drawImage(src, 0, 0, cv.width, cv.height);
  }
  let last = null;
  function draw() {
    last = SMButton.render(S);
    paint($('cv'), last, 1);
    const z = +$('zoom').value;
    $('cv').style.width = last.w * z + 'px'; $('cv').style.height = last.h * z + 'px';
    $('zoomV').textContent = z + 'x';
    $('size').textContent = last.w + ' × ' + last.h;
    const L = SMButton.layout(S);
    $('note').textContent = L.w > SMButton.MAX_W ? tr('wider') : L.squeezed ? tr('squeezed') : '';
    toHash();
  }
  const set = (k, v) => { S[k] = v; toUi(); draw(); };

  function download(scale) {
    const cv = document.createElement('canvas');
    paint(cv, last, scale);
    const name = 'button-' + (S.text.trim() || 'blank').toLowerCase().replace(/[^a-z0-9]+/g, '-') + '-' + scale + 'x.png';
    cv.toBlob(b => { const a = document.createElement('a'); a.href = URL.createObjectURL(b); a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 2000); }, 'image/png');
  }

  function examples() {
    const box = $('examples'); box.textContent = '';
    for (const ex of EXAMPLES) {
      const o = SMButton.render(Object.assign({ bounce: false }, ex));
      const card = document.createElement('div'); card.className = 'card';
      const th = document.createElement('div'); th.className = 'th';
      const cv = document.createElement('canvas'); paint(cv, o, 1);
      const z = o.w <= 128 ? 2 : 1; cv.style.width = o.w * z + 'px'; cv.style.height = o.h * z + 'px';
      th.appendChild(cv);
      const nm = document.createElement('div'); nm.className = 'nm';
      const b = document.createElement('b'); b.textContent = ex.text; nm.append(b, ex.color + ' · ' + o.w + '×' + o.h);
      card.append(th, nm);
      card.onclick = () => { Object.assign(S, { bounce: false }, ex); toUi(); draw(); };
      box.appendChild(card);
    }
  }

  /* wiring */
  const sw = $('swatches');
  for (const c of SWATCHES) { const b = document.createElement('button'); b.dataset.c = c; b.title = c; b.style.setProperty('--c', c); b.onclick = () => set('color', c); sw.appendChild(b); }
  $('text').oninput = e => { S.text = e.target.value; draw(); };
  $('pick').oninput = e => set('color', e.target.value.toUpperCase());
  $('hex').onchange = e => { let v = e.target.value.trim().replace(/^#?/, '#'); if (/^#[0-9a-f]{3}$/i.test(v)) v = '#' + v.slice(1).replace(/./g, c => c + c); if (/^#[0-9a-f]{6}$/i.test(v)) set('color', v.toUpperCase()); else toUi(); };
  $('reroll').onclick = () => set('seed', randSeed());
  $('seed').onchange = e => set('seed', (+e.target.value >>> 0) || 1);
  $('contrast').oninput = e => set('contrast', +e.target.value);
  $('icon').onchange = e => set('icon', e.target.checked);
  $('bounce').onchange = e => set('bounce', e.target.checked);
  $('minw').onchange = e => set('minWidth', Math.max(0, Math.min(256, +e.target.value | 0)));
  $('zoom').oninput = draw;
  $('png1').onclick = () => download(1);
  $('png4').onclick = () => download(4);
  $('share').onclick = () => { navigator.clipboard && navigator.clipboard.writeText(location.href).then(() => { $('note').textContent = tr('copied'); }); };
  document.querySelectorAll('#lang button').forEach(b => b.onclick = () => { lang = b.dataset.lang; applyLang(); });
  window.addEventListener('keydown', e => { if (e.key === 'r' && e.target.tagName !== 'INPUT') set('seed', randSeed()); });

  if (location.hash.length > 1) fromHash();
  toUi(); examples(); applyLang();
})();
