// Coop Lab: the UI's words. One table per language (web/i18n/*.js), English
// by default; t('key', {n: 2}) fills {n}; data-i18n / data-i18n-title /
// data-i18n-ph / data-i18n-aria on elements are filled by apply().
import en from '../i18n/en.js';
import fr from '../i18n/fr.js';

export const LANGS = { en, fr };
let lang = 'en';
try { const v = localStorage.getItem('cooplab.lang'); if (v && LANGS[JSON.parse(v)]) lang = JSON.parse(v); } catch {}
{ const q = new URLSearchParams(location.search).get('lang'); if (q && LANGS[q]) { lang = q; try { localStorage.setItem('cooplab.lang', JSON.stringify(q)); } catch {} } } // ?lang=fr
const subs = new Set();

export const getLang = () => lang;
export function t(key, vars) {
  let s = LANGS[lang][key];
  if (s == null) s = en[key];
  if (s == null) { console.warn('i18n: missing', key); return key; }
  if (typeof s === 'function') return s(vars || {});
  if (vars) s = s.replace(/\{(\w+)\}/g, (m, k) => (k in vars ? vars[k] : m));
  return s;
}
// plural helper: t2('consoles', n) picks key.one / key.other
export const t2 = (key, n, vars) => t(key + (n === 1 ? '.one' : '.other'), { n, ...vars });
export const list = key => LANGS[lang][key] || en[key] || [];

export function apply(root = document) {
  document.documentElement.lang = lang;
  for (const e of root.querySelectorAll('[data-i18n]')) e.textContent = t(e.dataset.i18n);
  for (const e of root.querySelectorAll('[data-i18n-title]')) e.title = t(e.dataset.i18nTitle);
  for (const e of root.querySelectorAll('[data-i18n-ph]')) e.placeholder = t(e.dataset.i18nPh);
  for (const e of root.querySelectorAll('[data-i18n-aria]')) e.setAttribute('aria-label', t(e.dataset.i18nAria));
}
export function setLang(l) {
  if (!LANGS[l] || l === lang) return;
  lang = l;
  try { localStorage.setItem('cooplab.lang', JSON.stringify(l)); } catch {}
  apply();
  for (const f of subs) f(l);
}
export const onLang = f => subs.add(f);
