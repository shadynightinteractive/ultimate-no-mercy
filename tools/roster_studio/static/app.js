/* Roster Studio -- the web app. Plain JavaScript, no libraries, nothing fetched from outside this computer.
   Every rule about the game's files lives in the server (validators.py); this page draws forms and asks it. */
'use strict';
(() => {
// ---- small tools ----------------------------------------------------------------------------------------------------
const main = document.getElementById('main');
const clone = (o) => (o === undefined ? undefined : JSON.parse(JSON.stringify(o)));
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
const isObj = (v) => v !== null && typeof v === 'object' && !Array.isArray(v);
const utf8len = (s) => new TextEncoder().encode(s).length;
const enc = encodeURIComponent;

function h(tag, attrs, ...kids) {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs || {})) {
    if (v === null || v === undefined || v === false) continue;
    if (k === 'class') el.className = v;
    else if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
    else if (k === 'value') el.value = v;
    else if (k === 'checked' || k === 'disabled' || k === 'selected' || k === 'hidden' || k === 'draggable') el[k] = !!v;
    else el.setAttribute(k, v === true ? '' : v);
  }
  for (const kid of kids.flat(Infinity)) {
    if (kid === null || kid === undefined || kid === false) continue;
    el.append(kid.nodeType ? kid : document.createTextNode(String(kid)));
  }
  return el;
}

async function api(route, body, opts = {}) {
  const init = { method: body === undefined && !opts.raw ? 'GET' : 'POST', headers: {} };
  if (init.method === 'POST') {
    init.headers['X-Roster-Studio'] = '1';
    if (opts.raw) init.body = opts.raw;
    else { init.headers['Content-Type'] = 'application/json'; init.body = JSON.stringify(body); }
  }
  let res;
  try { res = await fetch('/api/' + route, init); } catch (e) {
    throw Object.assign(new Error('The studio\'s server isn\'t answering. Is server.py still running?'), { status: 0 });
  }
  const data = await res.json().catch(() => ({ error: 'The server sent something that isn\'t JSON.' }));
  if (!res.ok) throw Object.assign(new Error(data.error || ('Request failed: ' + res.status)), { status: res.status, data });
  return data;
}

function toast(msg, kind) {
  const t = h('div', { class: 'toast' + (kind === 'error' ? ' error' : '') }, msg);
  document.getElementById('toasts').append(t);
  setTimeout(() => t.remove(), kind === 'error' ? 9000 : 4000);
}

function dialog(title, body, buttons) {
  return new Promise((resolve) => {
    const root = document.getElementById('modal-root');
    const close = (v) => { veil.remove(); document.removeEventListener('keydown', onKey); resolve(v); };
    const onKey = (e) => { if (e.key === 'Escape') close(null); };
    const foot = h('div', { class: 'foot' }, buttons.map((b) => h('button', {
      class: b.primary ? 'primary' : b.danger ? 'danger' : '', type: 'button',
      onclick: async () => { const v = b.action ? await b.action() : b.value; if (v !== undefined && v !== false) close(v); },
    }, b.label)));
    const box = h('div', { class: 'dialog', role: 'dialog', 'aria-modal': 'true', 'aria-label': title }, h('h2', {}, title), body, foot);
    const veil = h('div', { class: 'veil', onmousedown: (e) => { if (e.target === veil) close(null); } }, box);
    root.append(veil);
    document.addEventListener('keydown', onKey);
    (box.querySelector('input, select, textarea') || foot.lastChild).focus();
  });
}
const ask = (title, text, ok, danger) => dialog(title, h('p', {}, text), [{ label: 'Cancel', value: false }, { label: ok, value: true, primary: !danger, danger }])
  .then((v) => v === true);

function issueList(issues, withWhere) {
  if (!issues || !issues.length) return h('p', { class: 'ok' }, 'No problems found.');
  const rank = { error: 0, warning: 1, info: 2 };
  return h('ul', { class: 'issues' }, [...issues].sort((a, b) => rank[a.severity] - rank[b.severity]).map((i) =>
    h('li', { class: i.severity }, withWhere && i.where ? h('span', { class: 'where' }, i.where) : null, i.message)));
}
const countOf = (issues, sev) => (issues || []).filter((i) => i.severity === sev).length;

// The roster's rule for a string ID (arcade_wrestlers.cpp clean_id), for the wizard's preview only: the server decides.
function cleanId(s) {
  const out = [];
  for (const u of new TextEncoder().encode(s)) {
    if (u >= 0x80 || (u >= 48 && u <= 57) || (u >= 97 && u <= 122) || u === 0x7e) out.push(u);
    else if (u >= 65 && u <= 90) out.push(u + 32);
    else if (!out.length || out[out.length - 1] !== 0x5f) out.push(0x5f);
  }
  const text = new TextDecoder().decode(new Uint8Array(out)).replace(/^_+|_+$/g, '');
  return text || 'wrestler';
}

// ---- unsaved changes ------------------------------------------------------------------------------------------------
const dirty = new Map();
function setDirty(scope, label) {
  if (label) dirty.set(scope, label); else dirty.delete(scope);
  const el = document.getElementById('unsaved');
  el.hidden = !dirty.size;
  el.textContent = dirty.size ? 'Unsaved: ' + [...dirty.values()].join(', ') : '';
}
window.addEventListener('beforeunload', (e) => { if (dirty.size) { e.preventDefault(); e.returnValue = ''; } });

let STATE = null;
let SCHEMA = null;
let looksClip = null;            // a copied attire: kept while the page is open, so it can go to another wrestler too
let orgTab = 'families';
let wrestlerUi = {};

async function refreshCounts() {
  try {
    const d = await api('diagnostics');
    const pill = document.getElementById('nav-counts');
    pill.hidden = false;
    pill.className = 'pill ' + (d.counts.error ? 'error' : d.counts.warning ? 'warning' : '');
    pill.textContent = d.counts.error ? d.counts.error + (d.counts.error === 1 ? ' error' : ' errors')
      : d.counts.warning ? d.counts.warning + (d.counts.warning === 1 ? ' warning' : ' warnings') : 'clean';
    return d;
  } catch (e) { return null; }
}

// Saves a JSON document through the server's checks. Returns the result, or null when the player backed out.
async function saveJson(path, data, expect, what) {
  let force = false;
  for (;;) {
    try {
      const out = await api('json/save', { path, data, expect, force });
      toast(out.changed ? `Saved ${what || path}` + (out.backup ? ` (the old file is ${out.backup})` : '') : `${what || path} is already as it is on disk`);
      refreshCounts();
      return out;
    } catch (e) {
      if (e.status === 422) {
        const go = await dialog('The game would not accept this', h('div', {}, h('p', {}, e.message), issueList(e.data.issues)),
          [{ label: 'Go back and fix it', value: false, primary: true }, { label: 'Save anyway', value: true, danger: true }]);
        if (go !== true) return null;
        force = true;
      } else if (e.status === 409 && e.data && e.data.conflict) {
        if (!await ask('The file changed on disk', e.message, 'Overwrite it', true)) return null;
        expect = undefined;
      } else { toast(e.message, 'error'); return null; }
    }
  }
}

// A JSON file edited as text: for the files the studio has no form for.
async function rawJsonDialog(path, title, note) {
  const doc = await api('json?path=' + enc(path));
  const ta = h('textarea', { rows: 22, spellcheck: 'false' }, doc.error ? doc.raw : JSON.stringify(doc.data === null || doc.data === undefined ? {} : doc.data, null, 2));
  const msg = h('p', { class: 'hint' }, doc.error ? 'On disk this file ' + doc.error : '');
  await dialog(title, h('div', {}, note ? h('p', { class: 'muted' }, note) : null, ta, msg), [
    { label: 'Close', value: false },
    { label: 'Save', primary: true, action: async () => {
      let data;
      try { data = JSON.parse(ta.value); } catch (e) { msg.textContent = 'Not valid JSON: ' + e.message; ta.classList.add('bad'); return false; }
      return (await saveJson(path, data, doc.mtime, title)) ? true : false;
    } }]);
}

// ---- form fields bound to an object: an empty field means "the key isn't there" --------------------------------------
function textField(obj, key, label, o = {}) {
  const count = o.max ? h('span', { class: 'count' }) : null;
  const input = h(o.area ? 'textarea' : 'input', { type: o.area ? null : 'text', rows: o.area || null, placeholder: o.placeholder || '', disabled: o.disabled,
    list: o.list || null, spellcheck: 'false' });
  input.value = typeof obj[key] === 'string' ? obj[key] : '';
  const show = () => {
    if (!count) return;
    const n = o.bytes ? utf8len(input.value) : [...input.value].length;
    count.textContent = `${n} / ${o.max}`;
    count.classList.toggle('over', n > o.max);
  };
  input.addEventListener('input', () => {
    if (input.value === '' && !o.keepEmpty) delete obj[key]; else obj[key] = input.value;
    show(); if (o.onchange) o.onchange();
  });
  show();
  return h('label', { class: 'field' + (o.wide ? ' wide' : o.two ? ' two' : '') }, h('span', { style: 'display:flex' }, label, count), input,
    o.hint ? h('span', { class: 'hint' }, o.hint) : null);
}
function numField(obj, key, label, o = {}) {
  const input = h('input', { type: 'number', min: o.min === undefined ? 0 : o.min, max: o.max, step: o.step || 1, placeholder: o.placeholder || 'not set', disabled: o.disabled });
  const v = obj[key];
  input.value = typeof v === 'number' ? v : typeof v === 'string' && v.trim() !== '' && !isNaN(Number(v)) ? Number(v) : '';
  const note = h('span', { class: 'hint' }, o.hint ? (typeof o.hint === 'function' ? o.hint(obj[key]) : o.hint) : '');
  input.addEventListener('input', () => {
    if (input.value === '') delete obj[key]; else obj[key] = Number(input.value);
    input.classList.toggle('bad', input.value !== '' && (!Number.isInteger(Number(input.value)) && !o.step || Number(input.value) < (o.min || 0) || (o.max !== undefined && Number(input.value) > o.max)));
    if (typeof o.hint === 'function') note.textContent = o.hint(obj[key]);
    if (o.onchange) o.onchange();
  });
  return h('label', { class: 'field' }, label, input, note);
}
function selectField(obj, key, label, options, o = {}) {
  const sel = h('select', { disabled: o.disabled }, options.map(([v, t]) => h('option', { value: v }, t)));
  sel.value = obj[key] === undefined ? '' : String(obj[key]);
  if (sel.selectedIndex < 0) { sel.append(h('option', { value: String(obj[key]) }, String(obj[key]) + ' (not a value the game knows)')); sel.value = String(obj[key]); }
  sel.addEventListener('change', () => { if (sel.value === '') delete obj[key]; else obj[key] = o.parse ? o.parse(sel.value) : sel.value; if (o.onchange) o.onchange(); });
  return h('label', { class: 'field' }, label, sel, o.hint ? h('span', { class: 'hint' }, o.hint) : null);
}
function checkField(obj, key, label, o = {}) {
  const box = h('input', { type: 'checkbox', checked: obj[key] === true });
  box.addEventListener('change', () => { if (box.checked) obj[key] = true; else if (o.keepFalse) obj[key] = false; else delete obj[key]; if (o.onchange) o.onchange(); });
  return h('label', { class: 'check' }, box, label);
}
function debounce(fn, ms) { let t; return (...a) => { clearTimeout(t); t = setTimeout(() => fn(...a), ms); }; }

// ---- photos ---------------------------------------------------------------------------------------------------------
function photoBox(card, size) {
  const box = h('div', { class: 'photo', style: size ? `width:${size}px` : null });
  const mono = () => h('span', { class: 'monogram', 'aria-hidden': 'true' }, (card.name || card.sid || '?').split(/[\s_]+/).filter(Boolean).slice(0, 2).map((w) => w[0]).join('').toUpperCase());
  if (card.portrait) {
    const img = h('img', { alt: '', loading: 'lazy', src: `/api/portrait?path=${enc(card.path)}&v=${card.mtime || 0}` });
    img.addEventListener('error', () => { img.replaceWith(mono()); });
    box.append(img);
  } else box.append(mono());
  return box;
}

// ---- drag and drop --------------------------------------------------------------------------------------------------
let drag = null;       // {type: 'card', sid, game} | {type: 'chip', owner, index}
function dropZone(el, accepts, onDrop) {
  el.addEventListener('dragover', (e) => { if (drag && accepts(drag)) { e.preventDefault(); el.classList.add('over'); } });
  el.addEventListener('dragleave', () => el.classList.remove('over'));
  el.addEventListener('drop', (e) => { el.classList.remove('over'); if (drag && accepts(drag)) { e.preventDefault(); e.stopPropagation(); onDrop(drag, e); } });
  return el;
}
function fileDrop(el, onFile) {
  el.addEventListener('dragover', (e) => { if (e.dataTransfer && [...e.dataTransfer.types].includes('Files')) { e.preventDefault(); el.classList.add('over'); } });
  el.addEventListener('dragleave', () => el.classList.remove('over'));
  el.addEventListener('drop', (e) => { el.classList.remove('over'); if (e.dataTransfer && e.dataTransfer.files.length) { e.preventDefault(); onFile(e.dataTransfer.files[0]); } });
  return el;
}
// A row of chips over a list: drag a chip onto another to move it before that one, drop a roster card to add.
function chipRow(items, o) {
  const row = h('div', { class: 'chips' });
  const draw = () => {
    row.replaceChildren(...items.map((item, i) => {
      const chip = h('span', { class: 'chip ' + (o.cls ? o.cls(item) : ''), draggable: true, title: o.title ? o.title(item) : null },
        o.label(item, i, () => { o.changed(); draw(); }),
        h('button', { type: 'button', 'aria-label': 'Remove', onclick: () => { items.splice(i, 1); o.changed(); draw(); } }, '×'));
      chip.addEventListener('dragstart', (e) => { drag = { type: 'chip', owner: items, index: i }; e.dataTransfer.setData('text/plain', 'chip'); e.dataTransfer.effectAllowed = 'move'; });
      chip.addEventListener('dragend', () => { drag = null; });
      dropZone(chip, (d) => d.type === 'chip' && d.owner === items, (d) => {
        const [moved] = items.splice(d.index, 1);
        items.splice(d.index < i ? i - 1 : i, 0, moved);
        o.changed(); draw();
      });
      return chip;
    }));
    if (!items.length) row.append(h('span', { class: 'hint' }, o.empty || 'Drop a wrestler here'));
  };
  dropZone(row, (d) => d.type === 'card' || (d.type === 'chip' && d.owner === items), (d) => {
    if (d.type === 'card') { for (const x of o.fromCard(d)) items.push(x); } else items.push(items.splice(d.index, 1)[0]);
    o.changed(); draw();
  });
  draw();
  return row;
}

// ---- the roster ------------------------------------------------------------------------------------------------------
const KIND_LABEL = { builtin: 'built-in', replaces: 'replaces a built-in', based_on: 'based on', looks: 'looks', low_model: 'own model', hd_model: 'full-detail model', wwe13: "WWE '13 model" };

async function viewRoster() {
  const R = await api('roster');
  const f = { q: '', promo: '*', tag: '*' };
  const known = new Set(R.known_ids);
  const byId = new Map(R.wrestlers.filter((c) => c.sid).map((c) => [c.sid, c]));
  const pagesOn = !!(R.pages.exists && isObj(R.pages.data));
  const tagsOf = (c) => {
    const t = new Set(c.kinds.map((k) => KIND_LABEL[k] || k));
    if (c.class) t.add(c.class);
    for (const g of c.groups) t.add('group: ' + g);
    if (c.hidden) t.add('hidden');
    if (c.family) t.add('in a family');
    if (c.override) t.add('has an override');
    if (c.theme) t.add('own theme');
    if (c.video) t.add('own Titantron');
    if (c.status === 'skipped') t.add('skipped by the game');
    if (c.errors || c.warnings) t.add('has problems');
    if (pagesOn && c.sid) t.add(c.pages.length ? 'listed on a page' : 'unlisted');
    return t;
  };
  const allTags = [...new Set(R.wrestlers.flatMap((c) => [...tagsOf(c)]))].sort();
  const grid = h('div', {});
  const count = h('span', { class: 'muted' });

  function card(c) {
    const el = h('div', { class: 'card' + (c.status === 'skipped' ? ' skipped' : '') + (c.hidden === 15 ? ' is-hidden' : ''), tabindex: 0, role: 'link',
      draggable: !!c.sid, title: c.path, 'aria-label': c.name + (c.sid ? ', ' + c.sid : ', skipped by the game') });
    const tags = [];
    if (c.status === 'skipped') tags.push(h('span', { class: 'tag red' }, 'skipped'));
    else {
      tags.push(h('span', { class: 'tag' + (c.status === 'stock' ? ' gold' : '') }, c.status === 'stock' ? 'built-in' : c.status === 'replaces' ? 'replaces' : c.based_on ? 'from ' + c.based_on : 'folder'));
      for (const k of c.kinds) if (!['builtin', 'based_on', 'replaces'].includes(k)) tags.push(h('span', { class: 'tag dim' }, KIND_LABEL[k]));
      if (pagesOn) tags.push(h('span', { class: 'tag ' + (c.pages.length ? 'green' : 'dim'), title: c.pages.join(', ') || (R.pages.data.unlisted === 'hide' ? 'On no page: left off the select' : 'On no page: goes on a MORE page') },
        c.pages.length ? 'listed' : 'unlisted'));
      if (c.hidden) tags.push(h('span', { class: 'tag red' }, c.hidden === 15 ? 'hidden' : 'variant hidden'));
      if (c.family && c.family.size > 1) tags.push(h('span', { class: 'tag blue', title: 'Family ' + c.family.id }, c.family.head ? 'heads ' + c.family.id : 'in ' + c.family.id));
    }
    const corner = h('div', { class: 'corner' }, c.errors ? h('span', { class: 'pill error' }, c.errors) : null, c.warnings ? h('span', { class: 'pill warning' }, c.warnings) : null);
    el.append(photoBox(c), corner, h('div', { class: 'plate' }, c.name),
      h('div', { class: 'sub' }, h('span', { class: 'id mono' }, (c.sid || c.folder) + (c.number ? '  ' + c.number : '')),
        c.short_name && c.short_name !== c.name ? h('span', {}, c.short_name) : null, h('div', { class: 'tags' }, tags)));
    const open = () => { location.hash = '#/wrestler/' + enc(c.path); };
    el.addEventListener('click', open);
    el.addEventListener('keydown', (e) => { if (e.key === 'Enter') open(); });
    el.addEventListener('dragstart', (e) => { drag = { type: 'card', sid: c.sid, card: c }; e.dataTransfer.setData('text/plain', c.sid); e.dataTransfer.effectAllowed = 'copy'; });
    el.addEventListener('dragend', () => { drag = null; });
    return el;
  }
  function drawGrid() {
    const q = f.q.trim().toLowerCase();
    const shown = R.wrestlers.filter((c) => (f.promo === '*' || c.promotion === f.promo) && (f.tag === '*' || tagsOf(c).has(f.tag)) &&
      (!q || [c.name, c.short_name, c.nick, c.sid, c.folder, c.number, c.source_game, c.path].some((x) => x && String(x).toLowerCase().includes(q))));
    count.textContent = shown.length === R.wrestlers.length ? `${shown.length} folders` : `${shown.length} of ${R.wrestlers.length} folders`;
    const groups = new Map();
    for (const c of shown) { const k = c.promotion || '(in the wrestlers folder itself)'; if (!groups.has(k)) groups.set(k, []); groups.get(k).push(c); }
    grid.replaceChildren(...(shown.length ? [...groups].sort((a, b) => a[0].localeCompare(b[0])).flatMap(([name, cards]) =>
      [h('div', { class: 'group-title' }, name), h('div', { class: 'grid' }, cards.map(card))])
      : [h('div', { class: 'empty' }, R.wrestlers.length ? 'Nobody matches. Clear the search or the filters.' :
        'No wrestler folders yet. Start the game once to import them, or make one with New wrestler.')]));
  }
  const search = h('input', { type: 'search', placeholder: 'Search name, ID, number, game', 'aria-label': 'Search the roster', style: 'width:240px', oninput: (e) => { f.q = e.target.value; drawGrid(); } });
  const promo = h('select', { 'aria-label': 'Promotion folder', onchange: (e) => { f.promo = e.target.value; drawGrid(); } },
    h('option', { value: '*' }, 'Every promotion folder'), R.promotions.map((p) => h('option', { value: p }, p || '(the wrestlers folder itself)')));
  const tag = h('select', { 'aria-label': 'Tag', onchange: (e) => { f.tag = e.target.value; drawGrid(); } },
    h('option', { value: '*' }, 'Every tag'), allTags.map((t) => h('option', { value: t }, t)));
  drawGrid();

  // -- the organizer: three files, each edited as a copy until saved
  const dock = h('div', { class: 'dock' });
  const body = h('div', { class: 'dock-body' });
  const reload = () => { setDirty('families'); setDirty('pages'); setDirty('groups'); route(true); };
  const idChip = (v) => {
    const id = typeof v === 'string' ? v : isObj(v) ? (v.id || v.game_number || v.game) : String(v);
    return String(id);
  };
  const isKnown = (v) => typeof v !== 'string' || known.has(cleanId(v)) || /^0x[0-9a-f]+$/i.test(v) || /^caw_\d+$/.test(v) || byId.has(v) ||
    R.wrestlers.some((c) => c.name === v.toUpperCase() || (c.short_name || '').toUpperCase() === v.toUpperCase());

  // families.json
  const fam = { docs: R.family_docs, at: 0, doc: null, issues: [], made: null };
  const famLoad = () => { const d = fam.docs[fam.at]; fam.doc = d && isObj(d.data) ? clone(d.data) : null; fam.issues = []; };
  famLoad();
  const famCheck = debounce(async () => {
    if (!fam.doc) return;
    try { const out = await api('validate', { kind: 'families', path: fam.docs[fam.at].path, data: fam.doc }); fam.issues = out.issues; fam.made = out.families; const el = document.getElementById('fam-issues'); if (el) el.replaceChildren(famResult()); } catch (e) { /* the save will say */ }
  }, 350);
  const famTouch = () => { setDirty('families', 'families'); famCheck(); };
  const famResult = () => h('div', {}, issueList(fam.issues),
    fam.made ? h('details', {}, h('summary', {}, `What the game makes of it: ${fam.made.families.length} select boxes`),
      h('ul', { class: 'issues' }, fam.made.families.map((x) => h('li', { class: 'info' }, h('b', {}, x.id), ': ', x.variants.map((v) => `${v.wrestler} ${v.variant}`).join(', '), h('span', { class: 'where' }, x.file))),
        fam.made.notes.map((n) => h('li', { class: 'info' }, n)))) : null);
  function drawFamilies() {
    const kids = [];
    if (!fam.docs.length && !fam.doc) {
      kids.push(h('p', {}, 'There is no families.json, so the game uses the families it always had (The Undertaker with Undertaker 1999, Big Show with The Giant).'),
        h('p', { class: 'muted' }, 'Once a file has a "families" list, the files are all there is, so a new file starts with those two.'),
        h('button', { class: 'primary', onclick: () => { fam.docs = [{ path: STATE.files.families, exists: false, data: null, mtime: null }]; fam.at = 0; fam.doc = clone(R.default_families); famTouch(); drawTab(); } },
          'Start wrestlers/families.json'));
      return kids;
    }
    const d = fam.docs[fam.at];
    kids.push(h('div', { class: 'bar', style: 'margin-bottom:10px' },
      fam.docs.length > 1 ? h('select', { 'aria-label': 'Which families.json', onchange: async (e) => {
        if (dirty.has('families') && !await ask('Leave this file?', 'Your changes to this families.json are not saved.', 'Discard them', true)) { e.target.value = fam.at; return; }
        fam.at = Number(e.target.value); famLoad(); setDirty('families'); drawTab(); } },
        fam.docs.map((x, i) => h('option', { value: i, selected: i === fam.at }, x.path))) : h('code', {}, d.path),
      h('span', { style: 'flex:1' }),
      h('button', { class: 'primary', onclick: async () => {
        const out = clone(fam.doc);
        if (Array.isArray(out.hidden) && !out.hidden.length && !(isObj(d.data) && 'hidden' in d.data)) delete out.hidden;
        if (await saveJson(d.path, out, d.mtime, 'families.json')) reload(); } }, 'Save families')));
    if (!fam.doc) { kids.push(h('p', { class: 'muted' }, d.error ? 'This file ' + d.error + '. ' : 'This file is not a JSON object. '),
      h('button', { onclick: () => rawJsonDialog(d.path, d.path).then(() => route(true)) }, 'Edit it as text')); return kids; }
    if (!Array.isArray(fam.doc.families)) kids.push(h('p', { class: 'muted' }, 'This file has no "families" list: it only hides wrestlers. ',
      h('button', { class: 'quiet', onclick: () => { fam.doc.families = []; famTouch(); drawTab(); } }, 'Add a families list')));
    (Array.isArray(fam.doc.families) ? fam.doc.families : []).forEach((fj, fi) => {
      if (!isObj(fj) || !Array.isArray(fj.variants)) { kids.push(h('div', { class: 'box' }, h('span', { class: 'muted' }, `Family ${fi + 1} is malformed (it needs a "variants" list). `),
        h('button', { class: 'quiet danger', onclick: () => { fam.doc.families.splice(fi, 1); famTouch(); drawTab(); } }, 'Remove it'))); return; }
      const name = h('input', { type: 'text', value: typeof fj.id === 'string' ? fj.id : '', placeholder: 'family name', 'aria-label': 'Family name',
        oninput: (e) => { if (e.target.value) fj.id = e.target.value; else delete fj.id; famTouch(); } });
      const keep = h('input', { type: 'checkbox', checked: fj.unlisted !== 'off', onchange: (e) => { if (e.target.checked) delete fj.unlisted; else fj.unlisted = 'off'; famTouch(); } });
      kids.push(h('div', { class: 'box' },
        h('div', { class: 'box-head' }, name,
          h('label', { class: 'check hint', title: '"unlisted": "off" leaves out the variants this family doesn\'t list. On, the first wrestler\'s go at its end and another\'s keep a box of his own.' }, keep, 'keep unlisted variants'),
          h('button', { class: 'quiet danger', 'aria-label': 'Remove this family', onclick: () => { fam.doc.families.splice(fi, 1); famTouch(); drawTab(); } }, 'Remove')),
        chipRow(fj.variants, {
          label: (v) => isObj(v) ? [idChip(v.wrestler), ' ', h('b', {}, String(v.variant))] : 'malformed',
          cls: (v) => isObj(v) && isKnown(v.wrestler) ? '' : 'unknown',
          title: (v) => isObj(v) && !isKnown(v.wrestler) ? 'No wrestler has this ID now: left out while he isn\'t there' : 'Drag to reorder: the Type arrows step through the variants in this order',
          fromCard: (dr) => [1, 2, 3, 4].filter((n) => !fj.variants.some((v) => isObj(v) && v.wrestler === dr.sid && v.variant === n)).map((n) => ({ wrestler: dr.sid, variant: n })),
          changed: famTouch, empty: 'Drop a wrestler here: his four variants are added',
        })));
    });
    if (Array.isArray(fam.doc.families)) kids.push(dropZone(h('div', { class: 'drop', style: 'margin-bottom:14px' }, 'Drop a wrestler here to start a new family'), (dr) => dr.type === 'card', (dr) => {
      fam.doc.families.push({ id: dr.sid, variants: [1, 2, 3, 4].map((n) => ({ wrestler: dr.sid, variant: n })) }); famTouch(); drawTab(); }));
    if (!Array.isArray(fam.doc.hidden)) fam.doc.hidden = fam.doc.hidden === undefined ? [] : fam.doc.hidden;
    if (Array.isArray(fam.doc.hidden)) kids.push(h('h3', {}, 'Hidden'), h('p', { class: 'hint' }, 'No box and never drawn at random; nothing is deleted, and taking the entry out brings him back.'),
      chipRow(fam.doc.hidden, {
        label: (v, i, redraw) => !isObj(v) ? 'malformed' : [idChip(v.wrestler), h('select', { 'aria-label': 'Which variants are hidden', onchange: (e) => { if (e.target.value === 'all') delete v.variant; else v.variant = Number(e.target.value); redraw(); } },
          [['all', 'all'], ['1', 'variant 1'], ['2', 'variant 2'], ['3', 'variant 3'], ['4', 'variant 4']].map(([val, t]) => h('option', { value: val, selected: String(v.variant === undefined ? 'all' : v.variant) === val }, t)))],
        cls: (v) => isObj(v) && isKnown(v.wrestler) ? '' : 'unknown',
        fromCard: (dr) => fam.doc.hidden.some((v) => isObj(v) && v.wrestler === dr.sid && v.variant === undefined) ? [] : [{ wrestler: dr.sid }],
        changed: famTouch, empty: 'Drop a wrestler here to hide him',
      }));
    kids.push(h('div', { id: 'fam-issues', style: 'margin-top:12px' }, famResult()));
    return kids;
  }

  // select_pages.json
  const pg = { doc: pagesOn ? clone(R.pages.data) : null, issues: R.page_issues };
  const pgCheck = debounce(async () => { try { pg.issues = (await api('validate', { kind: 'pages', data: pg.doc })).issues; const el = document.getElementById('pg-issues'); if (el) el.replaceChildren(issueList(pg.issues)); } catch (e) { /* the save will say */ } }, 350);
  const pgTouch = () => { setDirty('pages', 'select pages'); pgCheck(); };
  function drawPages() {
    if (!pg.doc) {
      return [h('p', {}, R.pages.exists ? 'select_pages.json isn\'t a JSON object, so the game uses its own pages.' : 'There is no select_pages.json, so the game uses its own pages (the in-game page editor\'s).'),
        R.pages.exists ? h('button', { onclick: () => rawJsonDialog(R.pages.path, 'select_pages.json').then(() => route(true)) }, 'Edit it as text')
          : h('button', { class: 'primary', onclick: () => { pg.doc = { unlisted: 'append', pages: [{ name: 'MY PAGE', wrestlers: [] }] }; pgTouch(); drawTab(); } }, 'Start ' + R.pages.path)];
    }
    if (!Array.isArray(pg.doc.pages)) pg.doc.pages = [];
    const kids = [h('div', { class: 'bar', style: 'margin-bottom:10px' }, h('code', {}, R.pages.path), h('span', { style: 'flex:1' }),
      h('button', { class: 'primary', onclick: async () => { if (await saveJson(R.pages.path, pg.doc, R.pages.mtime, 'select_pages.json')) reload(); } }, 'Save pages')),
    h('label', { class: 'field', style: 'margin-bottom:10px' }, 'Wrestlers no page names',
      h('select', { onchange: (e) => { pg.doc.unlisted = e.target.value; pgTouch(); } },
        [['append', 'go on MORE pages at the end ("unlisted": "append")'], ['hide', 'are left off the select ("unlisted": "hide")']].map(([v, t]) => h('option', { value: v, selected: (pg.doc.unlisted || 'append') === v }, t))))];
    pg.doc.pages.forEach((p, pi) => {
      if (!isObj(p)) return;
      if (!Array.isArray(p.wrestlers)) p.wrestlers = [];
      const move = (by) => { const [x] = pg.doc.pages.splice(pi, 1); pg.doc.pages.splice(pi + by, 0, x); pgTouch(); drawTab(); };
      kids.push(h('div', { class: 'box' },
        h('div', { class: 'box-head' },
          h('input', { type: 'text', value: p.name || '', maxlength: SCHEMA.page_name_max, 'aria-label': 'Page name', oninput: (e) => { e.target.value = e.target.value.toUpperCase(); p.name = e.target.value; pgTouch(); } }),
          h('label', { class: 'check hint', title: 'Off: "rumble": false keeps this page out of the Royal Rumble\'s random draw' },
            h('input', { type: 'checkbox', checked: p.rumble !== false, onchange: (e) => { if (e.target.checked) delete p.rumble; else p.rumble = false; pgTouch(); } }), 'in the Rumble draw'),
          h('button', { class: 'quiet', disabled: pi === 0, 'aria-label': 'Move the page up', onclick: () => move(-1) }, '↑'),
          h('button', { class: 'quiet', disabled: pi === pg.doc.pages.length - 1, 'aria-label': 'Move the page down', onclick: () => move(1) }, '↓'),
          h('button', { class: 'quiet danger', onclick: () => { pg.doc.pages.splice(pi, 1); pgTouch(); drawTab(); } }, 'Remove')),
        chipRow(p.wrestlers, {
          label: (v) => isObj(v) && v.game ? ['everyone from ', h('b', {}, v.game)] : idChip(v),
          cls: (v) => isObj(v) && v.game ? 'special' : isKnown(isObj(v) ? v.id || v.game_number : v) ? '' : 'unknown',
          fromCard: (dr) => p.wrestlers.includes(dr.sid) ? [] : [dr.sid], changed: pgTouch,
        }),
        h('div', { class: 'bar', style: 'margin-top:6px' }, h('span', { class: 'hint' }, `${p.wrestlers.length} entries, nine boxes a page`), h('span', { style: 'flex:1' }),
          R.games.length ? h('select', { 'aria-label': 'Add everyone imported from a game', onchange: (e) => { if (e.target.value) { p.wrestlers.push({ game: e.target.value }); pgTouch(); drawTab(); } } },
            h('option', { value: '' }, 'Add a whole game…'), R.games.map((g) => h('option', { value: g }, g))) : null)));
    });
    kids.push(h('button', { onclick: () => { pg.doc.pages.push({ name: 'NEW PAGE', wrestlers: [] }); pgTouch(); drawTab(); } }, 'Add a page'),
      h('div', { id: 'pg-issues', style: 'margin-top:12px' }, issueList(pg.issues)));
    return kids;
  }

  // mod/gen/roster_groups.json
  const gr = { doc: isObj(R.groups.data) ? clone(R.groups.data) : {} };
  const grTouch = () => setDirty('groups', 'groups');
  function drawGroups() {
    const kids = [h('div', { class: 'bar', style: 'margin-bottom:10px' }, h('code', {}, R.groups.path), h('span', { style: 'flex:1' }),
      h('button', { class: 'primary', onclick: async () => { if (await saveJson(R.groups.path, gr.doc, R.groups.mtime, 'roster_groups.json')) reload(); } }, 'Save groups'))];
    if (R.groups.from_default) kids.push(h('p', { class: 'hint' }, 'This game folder has no roster_groups.json. These are the groups Roster Studio carries; saving writes the file.'));
    kids.push(h('p', { class: 'hint' }, 'Stories ask "<role> in <group>". Each group is a list of string IDs.'));
    for (const [g, members] of Object.entries(gr.doc)) {
      if (!Array.isArray(members)) continue;
      kids.push(h('div', { class: 'box' }, h('div', { class: 'box-head' }, h('b', { style: 'flex:1' }, g),
        h('button', { class: 'quiet danger', onclick: () => { delete gr.doc[g]; grTouch(); drawTab(); } }, 'Remove')),
        chipRow(members, { label: (v) => String(v), cls: (v) => isKnown(v) ? '' : 'unknown', fromCard: (dr) => members.includes(dr.sid) ? [] : [dr.sid], changed: grTouch })));
    }
    const fresh = h('input', { type: 'text', placeholder: 'new group name', 'aria-label': 'New group name' });
    kids.push(h('div', { class: 'bar' }, fresh, h('button', { onclick: () => { const n = fresh.value.trim().toLowerCase(); if (n && !(n in gr.doc)) { gr.doc[n] = []; grTouch(); drawTab(); } } }, 'Add a group')),
      h('h3', { style: 'margin-top:16px' }, 'The frozen ID table'),
      h('p', { class: 'hint' }, R.ids.exists ? `${R.ids.path} gives ${isObj(R.ids.data) ? Object.keys(R.ids.data).length : 0} built-in Superstars their game numbers. Saves, stories and presets name wrestlers by these, so change it only if you build the mod yourself.`
        : `This game folder has no ${R.ids.path}. The built-in IDs are read from ${R.roster_source || 'nowhere'}.`),
      R.ids.exists ? h('button', { onclick: () => rawJsonDialog(R.ids.path, 'roster_ids.json', 'The mod\'s frozen table: string ID to game number.').then(() => route(true)) }, 'Edit roster_ids.json as text') : null);
    return kids;
  }
  const tabs = h('div', { class: 'tabs', role: 'tablist' });
  function drawTab() {
    tabs.replaceChildren(...[['families', 'Families'], ['pages', 'Select pages'], ['groups', 'Groups']].map(([k, t]) =>
      h('button', { role: 'tab', 'aria-selected': orgTab === k, class: orgTab === k ? 'on' : '', onclick: () => { orgTab = k; drawTab(); } }, t)));
    body.replaceChildren(...(orgTab === 'families' ? drawFamilies() : orgTab === 'pages' ? drawPages() : drawGroups()));
  }
  drawTab();
  dock.append(tabs, body);

  const notes = [];
  if (R.removed.length) notes.push(h('p', { class: 'hint' }, 'Removed from the game (a stock list names them and their folder is gone): ' + R.removed.map((x) => x.sid).join(', ') + '.'));
  main.replaceChildren(
    h('div', { class: 'head' }, h('div', { class: 'grow' }, h('h1', {}, 'Roster'),
      h('p', {}, 'Drag a box into a family, a select page or a group on the right. Click one to edit the wrestler.')),
      h('button', { class: 'primary', onclick: () => newWrestler(R) }, 'New wrestler')),
    h('div', { class: 'roster-layout' },
      h('div', {}, h('div', { class: 'bar', style: 'margin-bottom:14px' }, search, promo, tag, count), notes, grid), dock));
}

// ---- the New Wrestler wizard -----------------------------------------------------------------------------------------
async function newWrestler(R, cloneFrom) {
  const req = { source: cloneFrom ? 'clone' : 'template', clone_path: cloneFrom || '', collection: 'Custom', folder: '', id: '', name: '', short_name: '', based_on: 'the_rock' };
  const known = new Set(R.known_ids);
  const idNote = h('p', { class: 'hint' });
  const err = h('p', { style: 'color:var(--red)' });
  const form = h('div', {});
  const showId = () => {
    const sid = cleanId(req.id || req.folder || '');
    idNote.textContent = !req.folder ? 'His ID is his folder\'s name in small letters, unless you give one.' : known.has(sid) ? `The ID ${sid} is taken. Pick another folder name or give an ID.` : `His ID will be ${sid}.`;
    idNote.style.color = req.folder && known.has(sid) ? 'var(--red)' : '';
  };
  const draw = () => {
    form.replaceChildren(
      h('div', { class: 'seg', style: 'margin-bottom:14px' },
        h('button', { type: 'button', class: req.source === 'template' ? 'on' : '', onclick: () => { req.source = 'template'; draw(); } }, 'From the template'),
        h('button', { type: 'button', class: req.source === 'clone' ? 'on' : '', onclick: () => { req.source = 'clone'; draw(); } }, 'Copy a wrestler')),
      h('div', { class: 'form' },
        req.source === 'clone'
          ? selectField(req, 'clone_path', 'Copy of', [['', 'Pick a wrestler']].concat(R.wrestlers.filter((c) => c.sid).map((c) => [c.path, `${c.name} (${c.sid})`])), { hint: 'His whole folder is copied: looks, moves, photo, theme.' })
          : textField(req, 'based_on', 'Based on', { list: 'known-ids', hint: 'The wrestler he starts as a copy of.' }),
        textField(req, 'collection', 'Collection folder', { list: 'collections', hint: 'Inside wrestlers/. Only your own sorting; leave empty for none.', keepEmpty: true }),
        textField(req, 'folder', 'Folder name', { onchange: showId, placeholder: 'Rock On Austin' }),
        textField(req, 'id', 'ID (optional)', { onchange: showId, placeholder: 'stone_cold_99', hint: 'Keeps his ID whatever the folder is called.' }),
        textField(req, 'name', 'Name', { max: SCHEMA.text_max.name, bytes: true }),
        textField(req, 'short_name', 'Short name', { max: SCHEMA.text_max.short_name, bytes: true })),
      h('datalist', { id: 'known-ids' }, R.known_ids.map((s) => h('option', { value: s }))),
      h('datalist', { id: 'collections' }, R.collections.map((c) => h('option', { value: c.replace(/^wrestlers\//, '') }))),
      idNote, err);
    showId();
  };
  draw();
  const made = await dialog('New wrestler', form, [{ label: 'Cancel', value: false }, { label: 'Make his folder', primary: true, action: async () => {
    try { return await api('wrestler/new', req); } catch (e) { err.textContent = e.message; return false; }
  } }]);
  if (made && made.path) { toast(`Made ${made.path}`); refreshCounts(); location.hash = '#/wrestler/' + enc(made.path); }
}

// ---- one wrestler ----------------------------------------------------------------------------------------------------
const FORM_KEYS = ['id', 'builtin', 'based_on', 'replaces', 'class', 'name', 'short_name', 'nick', 'height', 'weight', 'size', 'music', 'video', 'about',
  'voice', 'looks', 'moveset', 'packed_variants', 'costumes', 'per_variant', 'per_costume', 'wwe13_models', 'entrance_model'];

async function viewWrestler(path) {
  let W;
  try { W = await api('wrestler?path=' + enc(path)); } catch (e) { main.replaceChildren(h('h1', {}, 'Not found'), h('p', {}, e.message), h('a', { href: '#/roster' }, 'Back to the roster')); return; }
  const baseOk = isObj(W.base.data);
  if (!baseOk) {
    main.replaceChildren(h('div', { class: 'head' }, h('div', { class: 'grow' }, h('h1', {}, path.split('/').pop()), h('p', {}, 'His wrestler.json ' + (W.base.error || 'is not a JSON object') + ', so the game skips him.'))),
      h('button', { class: 'primary', onclick: () => rawJsonDialog(path + '/wrestler.json', 'wrestler.json').then(() => route(true)) }, 'Edit wrestler.json as text'),
      h('p', { style: 'margin-top:14px' }, h('a', { href: '#/roster' }, 'Back to the roster')));
    return;
  }
  const seen = wrestlerUi.path === path ? wrestlerUi : {};      // (the tab he was on: a save reloads this page)
  const ed = { mode: seen.mode || W.save_mode, data: null, tab: seen.tab || 'profile', attire: seen.attire || 0, rename: false, issues: W.issues, slotsFilter: 'all' };
  wrestlerUi = { path, get tab() { return ed.tab; }, get attire() { return ed.attire; }, get mode() { return ed.mode; } };
  const load = () => { ed.data = clone(ed.mode === 'override' && W.effective ? W.effective : W.base.data); };
  load();
  const issuesBox = h('div', {});
  const saveBtn = h('button', { class: 'primary', onclick: save }, 'Save');
  const drawIssues = () => issuesBox.replaceChildren(issueList(ed.issues));
  const check = debounce(async () => {
    try {
      ed.issues = (await api('validate', { kind: 'wrestler', data: ed.data })).issues; drawIssues();
    } catch (e) { /* the save will say */ }
  }, 350);
  const touch = () => { setDirty('wrestler', 'wrestler'); saveBtn.disabled = false; check(); };
  const stock = () => 'builtin' in ed.data && !('based_on' in ed.data);
  const idLocked = () => ed.mode === 'override';

  async function save() {
    let force = false, expect = { json: W.base.mtime, override: W.override.mtime };
    for (;;) {
      try {
        const out = await api('wrestler/save', { path, data: ed.data, mode: ed.mode, expect, force });
        toast(out.removed ? 'Nothing differs from his wrestler.json any more: the override file was taken away (kept as ' + out.backup + ')'
          : out.changed ? `Saved ${out.path}` + (ed.mode === 'override' ? ` (${out.keys} key${out.keys === 1 ? '' : 's'})` : '') + (out.backup ? `; the old file is ${out.backup}` : '') : 'Nothing to save: it is already as on disk');
        setDirty('wrestler'); refreshCounts(); route(true); return;
      } catch (e) {
        if (e.status === 422) {
          const go = await dialog('The game would skip him', h('div', {}, h('p', {}, e.message), issueList(e.data.issues)),
            [{ label: 'Go back and fix it', value: false, primary: true }, { label: 'Save anyway', value: true, danger: true }]);
          if (go !== true) return; force = true;
        } else if (e.status === 409 && e.data && e.data.conflict) {
          if (!await ask('The file changed on disk', e.message, 'Overwrite it', true)) return; expect = {};
        } else { toast(e.message, 'error'); return; }
      }
    }
  }

  // -- profile
  function tabProfile() {
    const d = ed.data;
    const nickNone = h('input', { type: 'checkbox', checked: d.nick === null, disabled: ed.mode === 'override' && !('nick' in W.base.data) });
    const nickField = textField(d, 'nick', 'Nickname', { max: SCHEMA.text_max.nick, bytes: true, onchange: () => { nickNone.checked = false; touch(); }, keepEmpty: false,
      hint: 'Left empty, he keeps the nickname of the man he is based on.' });
    nickNone.addEventListener('change', () => { if (nickNone.checked) { d.nick = null; nickField.querySelector('input').value = ''; } else delete d.nick; touch(); });
    const ft = (v) => typeof v === 'number' ? `${5 + Math.floor(v / 12)}'${v % 12}" (inches over 5'0")` : 'Inches over 5\'0". Empty: his base\'s.';
    const lb = (v) => typeof v === 'number' ? `${v + 100} lb (pounds, less 100)` : 'Pounds, less 100. Empty: his base\'s.';
    if (d.voice !== undefined && !isObj(d.voice)) d.voice = {};
    const voice = isObj(d.voice) ? d.voice : {};
    const vTouch = () => { if (Object.keys(voice).length) d.voice = voice; else delete d.voice; touch(); };
    const phrases = h('textarea', { rows: 3, spellcheck: 'false', placeholder: 'One catchphrase a line', oninput: (e) => {
      const lines = e.target.value.split('\n').map((s) => s.trim()).filter(Boolean); if (lines.length) voice.catchphrases = lines; else delete voice.catchphrases; vTouch(); } },
    Array.isArray(voice.catchphrases) ? voice.catchphrases.join('\n') : typeof voice.catchphrases === 'string' ? voice.catchphrases : '');
    return [
      h('fieldset', {}, h('legend', {}, 'Who he is'), h('div', { class: 'form' },
        stock() ? textField(d, 'builtin', 'Built-in Superstar', { disabled: idLocked(), list: 'known-ids', onchange: touch, hint: 'This folder IS him. What it leaves out is the game\'s own data.' })
          : textField(d, 'based_on', 'Based on', { list: 'known-ids', onchange: touch, hint: 'The wrestler he starts as a copy of: an ID or a number like 0x0002.' }),
        textField(d, 'id', 'ID', { disabled: idLocked(), onchange: touch, placeholder: W.sid || '', hint: idLocked() ? 'An override can\'t change identity. Switch to wrestler.json to edit it.' : 'Empty: his folder\'s name. A number like 0x0379 pins his game number.' }),
        selectField(d, 'class', 'Class', [['', 'not set (the rule by his number)']].concat(SCHEMA.classes.map((c) => [c, c])), { onchange: touch, hint: 'Random draws take only a wrestler or an authority.' }),
        textField(d, 'name', 'Name', { max: SCHEMA.text_max.name, bytes: true, onchange: touch, two: true }),
        textField(d, 'short_name', 'Short name', { max: SCHEMA.text_max.short_name, bytes: true, onchange: touch, hint: 'In the match\'s bars.' }),
        nickField, h('label', { class: 'check', title: '"nick": null' }, nickNone, 'No nickname at all'))),
      h('fieldset', {}, h('legend', {}, 'Size, music and video'), h('div', { class: 'form' },
        numField(d, 'height', 'Height', { max: 255, hint: ft, onchange: touch }),
        numField(d, 'weight', 'Weight', { max: 65535, hint: lb, onchange: touch }),
        numField(d, 'size', 'Model size', { max: 255, hint: 'No Mercy\'s size for his model. Empty: from his height.', onchange: touch }),
        numField(d, 'music', 'Music slot', { max: 255, onchange: touch }),
        numField(d, 'video', 'Titantron number', { max: 255, hint: '0: none. Empty: his folder\'s video file, else none.', onchange: touch }))),
      h('fieldset', {}, h('legend', {}, 'His voice in stories'), h('div', { class: 'form' },
        textField(voice, 'nickname', 'Nickname', { max: SCHEMA.voice_max.nickname, onchange: vTouch }),
        textField(voice, 'finisher', 'Finisher', { max: SCHEMA.voice_max.finisher, onchange: vTouch, placeholder: 'the Stunner' }),
        textField(voice, 'insult', 'Insult', { max: SCHEMA.voice_max.insult, onchange: vTouch }),
        h('label', { class: 'field two' }, `Catchphrases (up to ${SCHEMA.voice_catchphrases_max}, ${SCHEMA.voice_max.catchphrase} characters each)`, phrases),
        textField(voice, 'signoff', 'Sign-off (two lines)', { area: 2, onchange: vTouch, two: true, hint: `Two lines of ${SCHEMA.voice_max.signoff_line} characters at most.` }))),
      h('fieldset', {}, h('legend', {}, 'Notes'), textField(d, 'about', 'About (not read by the game)', { area: 3, onchange: touch, wide: true }),
        isObj(d.source) && d.source.game ? h('p', { class: 'hint', style: 'margin-top:8px' }, `Imported from ${d.source.game}. A select page can take everyone from this game at once.`) : null),
    ];
  }

  // -- looks
  function tabLooks() {
    const d = ed.data;
    const F = SCHEMA.look_fields;
    const ok = Array.isArray(d.looks) && d.looks.length === 4 && d.looks.every((v) => Array.isArray(v) && v.length === F.length);
    if (!ok) {
      const start = (looks) => { d.looks = clone(looks); touch(); draw(); };
      return [h('fieldset', {}, h('legend', {}, 'Looks'),
        h('p', {}, Array.isArray(d.looks) ? 'His "looks" is not four lists of 38 numbers, so the game skips him. Start again from one of these:' : stock() ? 'This folder gives no looks, so he has the game\'s own.' : 'He has no looks of his own: he wears those of the man he is based on.'),
        h('div', { class: 'bar' },
          W.based_on_looks ? h('button', { class: 'primary', onclick: () => start(W.based_on_looks) }, `Start from ${W.based_on_sid}'s looks`) : null,
          looksClip ? h('button', { onclick: () => start([0, 1, 2, 3].map(() => looksClip)) }, 'Start from the copied attire') : null,
          h('button', { onclick: () => start([0, 1, 2, 3].map(() => F.map(() => 0))) }, 'Start from zeros')))];
    }
    const a = ed.attire, cur = d.looks[a];
    const groups = [...new Set(F.map((f) => f.group))];
    const labels = {};
    const field = (f) => {
      const num = h('input', { type: 'number', min: 0, max: 255, value: cur[f.index], 'aria-label': f.label });
      const rng = h('input', { type: 'range', min: 0, max: 255, value: cur[f.index], 'aria-label': f.label + ' slider', tabindex: -1 });
      const row = h('div', { class: 'look' + (f.documented ? '' : ' guess') + (d.looks.some((v) => v[f.index] !== cur[f.index]) ? ' differs' : ''),
        title: f.documented ? '' : 'A working name: the game\'s sources in the pack name only the body, the entrance attire and the photo. Rename fields to put the real names in.' });
      const set = (v, from) => { v = Math.max(0, Math.min(255, Math.round(Number(v) || 0))); cur[f.index] = v; if (from !== num) num.value = v; if (from !== rng) rng.value = v;
        row.classList.toggle('differs', d.looks.some((x) => x[f.index] !== v)); touch(); };
      num.addEventListener('input', () => set(num.value, num));
      rng.addEventListener('input', () => set(rng.value, rng));
      const name = ed.rename ? h('input', { type: 'text', value: f.label, 'aria-label': `Name of field ${f.index}`, oninput: (e) => { labels[f.index] = e.target.value; } }) : h('span', { class: 'l' }, f.label);
      row.append(h('div', { class: 'name' }, name, h('span', { class: 'at' }, `${f.index} at 0x${f.offset.toString(16).toUpperCase().padStart(2, '0')}`)), num, rng);
      return row;
    };
    const paste = (to) => { for (const k of to) d.looks[k] = clone(looksClip); touch(); draw(); };
    return [h('fieldset', {}, h('legend', {}, 'Looks'),
      h('div', { class: 'looks-bar' },
        h('div', { class: 'seg', role: 'tablist', 'aria-label': 'Attire' }, [0, 1, 2, 3].map((k) => h('button', { type: 'button', role: 'tab', 'aria-selected': k === a, class: k === a ? 'on' : '', onclick: () => { ed.attire = k; draw(); } }, `Attire ${k + 1}`))),
        h('button', { onclick: () => { looksClip = clone(cur); toast(`Attire ${a + 1} copied`); draw(); } }, 'Copy this attire'),
        h('button', { disabled: !looksClip, onclick: () => paste([a]) }, 'Paste here'),
        h('button', { disabled: !looksClip, onclick: () => paste([0, 1, 2, 3]) }, 'Paste into all four'),
        h('button', { onclick: () => { for (let k = 0; k < 4; k++) if (k !== a) d.looks[k] = clone(cur); touch(); draw(); toast(`Attire ${a + 1} copied to the other three`); } }, 'Use this for all four'),
        h('span', { style: 'flex:1' }),
        ed.rename ? h('button', { class: 'primary', onclick: async () => {
          const all = {}; for (const f of F) if (f.documented || labels[f.index] !== undefined) all[f.index] = labels[f.index] !== undefined ? labels[f.index] : f.label;
          for (const k of Object.keys(labels)) all[k] = labels[k];
          try { SCHEMA.look_fields = (await api('caw/labels', { labels: all })).look_fields; ed.rename = false; toast('Field names saved to caw_labels.json'); draw(); } catch (e) { toast(e.message, 'error'); } } }, 'Save names')
          : h('button', { class: 'quiet', onclick: () => { ed.rename = true; draw(); } }, 'Rename fields'),
        h('button', { class: 'quiet danger', onclick: async () => { if (await ask('Take his looks out?', stock() ? 'He will have the game\'s own looks again.' : 'He will wear the looks of the man he is based on.', 'Take them out', true)) { delete d.looks; touch(); draw(); } } }, 'Remove looks')),
      h('p', { class: 'hint' }, 'Each number is 0-255. Gold names differ between the four attires. Each field shows its place in "looks" and its byte in the game\'s looks struct. A name ending in ? is the studio\'s working name, not the game\'s.'),
      groups.map((g) => [h('h3', { style: 'margin:12px 0 4px' }, g), h('div', { class: 'looks-grid' }, F.filter((f) => f.group === g).map(field))]))];
  }

  // -- moves
  function tabMoves() {
    const d = ed.data;
    const hexCount = h('span', { class: 'count' });
    const hex = h('textarea', { rows: 5, spellcheck: 'false', placeholder: 'not set: his base\'s moveset', oninput: () => { if (hex.value.trim() === '') delete d.moveset; else d.moveset = hex.value.trim(); showHex(); touch(); } }, typeof d.moveset === 'string' ? d.moveset : '');
    const showHex = () => { const n = hex.value.replace(/\s/g, '').length / 2; hexCount.textContent = `${n} / ${SCHEMA.moves_bytes} bytes`; hexCount.classList.toggle('over', hex.value.trim() !== '' && n !== SCHEMA.moves_bytes); };
    showHex();
    const out = [h('fieldset', {}, h('legend', {}, 'Packed moveset'),
      h('label', { class: 'field' }, h('span', { style: 'display:flex' }, '"moveset": 216 bytes of hex, as the game packs it', hexCount), hex),
      h('p', { class: 'hint', style: 'margin-top:6px' }, 'It also gives his abilities, and it is what Create-a-Wrestler copies. A moves.json wins for the moves.'))];
    const M = W.moves;
    const box = h('fieldset', {}, h('legend', {}, 'moves.json: any move in any slot'));
    out.push(box);
    if (!M) {
      box.append(h('p', {}, 'His folder has no moves.json, so his packed moveset decides every slot.'),
        h('button', { onclick: async () => { if (await saveJson(path + '/moves.json', { slots: Array.from({ length: SCHEMA.slots_n }, () => [null, 0, 0, 0]) }, null, 'moves.json')) route(true); } },
          `Start a moves.json (${SCHEMA.slots_n} slots that keep the packed move)`));
      return out;
    }
    if (!isObj(M.data) || !Array.isArray(M.data.slots)) {
      box.append(h('p', {}, 'moves.json ' + (M.error || 'has no "slots" list') + ', so his packed moveset is used.'),
        h('button', { onclick: () => rawJsonDialog(path + '/moves.json', 'moves.json').then(() => route(true)) }, 'Edit it as text'));
      return out;
    }
    const mv = ed.moves || (ed.moves = clone(M.data));
    const mTouch = () => setDirty('moves', 'moves.json');
    const parse = (t) => { t = t.trim(); if (t === '') return null; return /^\d+$/.test(t) ? Number(t) : t; };
    const tbody = h('tbody', {});
    const drawSlots = () => {
      const q = (ed.slotsQ || '').toLowerCase();
      tbody.replaceChildren(...mv.slots.map((s, i) => {
        if (!Array.isArray(s) || s.length !== 4) return h('tr', {}, h('td', {}, i), h('td', { colspan: 4, class: 'muted' }, 'malformed slot: edit moves.json as text'));
        if (ed.slotsFilter === 'set' && s[0] === null) return null;
        if (q && !String(s[0] === null ? '' : s[0]).toLowerCase().includes(q) && String(i) !== q) return null;
        return h('tr', {}, h('td', { class: 'mono' }, i),
          h('td', {}, h('input', { type: 'text', value: s[0] === null ? '' : String(s[0]), placeholder: 'his packed move', 'aria-label': `Slot ${i} move`, oninput: (e) => { s[0] = parse(e.target.value); mTouch(); } })),
          [1, 2, 3].map((k) => h('td', {}, h('input', { type: 'checkbox', checked: s[k] === 1, 'aria-label': `Slot ${i} flag ${k}`, onchange: (e) => { s[k] = e.target.checked ? 1 : 0; mTouch(); } }))));
      }));
    };
    drawSlots();
    const extra = {}; for (const k of Object.keys(mv)) if (k !== 'slots') extra[k] = mv[k];
    const extraTa = h('textarea', { rows: 4, spellcheck: 'false', oninput: () => { try { const o = JSON.parse(extraTa.value || '{}'); if (!isObj(o)) throw new Error('an object'); for (const k of Object.keys(mv)) if (k !== 'slots') delete mv[k]; Object.assign(mv, o); extraTa.classList.remove('bad'); mTouch(); } catch (e) { extraTa.classList.add('bad'); } } }, JSON.stringify(extra, null, 1));
    box.append(
      h('div', { class: 'bar', style: 'margin-bottom:8px' },
        h('input', { type: 'search', placeholder: 'Find a move or a slot number', 'aria-label': 'Find a slot', value: ed.slotsQ || '', oninput: (e) => { ed.slotsQ = e.target.value; drawSlots(); } }),
        h('select', { 'aria-label': 'Which slots to show', onchange: (e) => { ed.slotsFilter = e.target.value; drawSlots(); } }, h('option', { value: 'all' }, `All ${mv.slots.length} slots`), h('option', { value: 'set', selected: ed.slotsFilter === 'set' }, 'Only slots with a move of their own')),
        h('span', { style: 'flex:1' }),
        h('button', { class: 'primary', onclick: async () => { if (extraTa.classList.contains('bad')) { toast('The records and extra entries are not valid JSON', 'error'); return; } if (await saveJson(path + '/moves.json', mv, M.mtime, 'moves.json')) { setDirty('moves'); route(true); } } }, 'Save moves.json')),
      h('p', { class: 'hint' }, 'A move is a No Mercy move number, a library ID such as revenge:58 or revenge:126c_1270@940, own:<name> for one of his folder\'s own moves, or empty for the move his packed moveset has there. The third flag marks a special.'),
      h('div', { class: 'slots' }, h('table', {}, h('thead', {}, h('tr', {}, h('th', {}, 'Slot'), h('th', {}, 'Move'), h('th', {}, 'Flag 1'), h('th', {}, 'Flag 2'), h('th', {}, 'Special'))), tbody)),
      h('label', { class: 'field', style: 'margin-top:10px' }, 'Record changes and extra entries ("records", "extra"), as JSON', extraTa));
    return out;
  }

  // -- media
  function tabMedia() {
    const files = W.files;
    const upload = async (kind, file) => {
      try {
        toast(`Sending ${file.name}…`);
        const out = await api(`media/upload?path=${enc(path)}&kind=${kind}&filename=${enc(file.name)}`, undefined, { raw: file });
        toast(`Saved as ${out.file}` + (out.backups.length ? `; kept the old one as ${out.backups.join(', ')}` : '')); refreshCounts(); route(true);
      } catch (e) { toast(e.message, 'error'); }
    };
    const portrait = async (file) => {
      try {
        const img = await createImageBitmap(file);
        const side = Math.min(img.width, img.height), sx = (img.width - side) / 2, sy = (img.height - side) / 2;
        const draw64 = (n) => { const c = h('canvas', { width: n, height: n }); const ctx = c.getContext('2d'); ctx.imageSmoothingQuality = 'high'; ctx.drawImage(img, sx, sy, side, side, 0, 0, n, n); return c; };
        const small = draw64(64).getContext('2d').getImageData(0, 0, 64, 64).data;
        let bin = ''; for (let i = 0; i < small.length; i++) bin += String.fromCharCode(small[i]);
        const png = draw64(Math.min(256, side)).toDataURL('image/png').split(',')[1];
        const out = await api('portrait', { path, rgba: btoa(bin), png });
        toast('Photo saved: photo.bin for the game, photo.png for this studio' + (out.backups.length ? `; kept ${out.backups.join(', ')}` : '')); route(true);
      } catch (e) { toast(e.message || 'That file isn\'t a picture the browser can read', 'error'); }
    };
    const pick = (accept, fn) => h('button', { onclick: () => { const i = h('input', { type: 'file', accept }); i.addEventListener('change', () => { if (i.files[0]) fn(i.files[0]); }); i.click(); } }, 'Choose a file');
    const remove = (kind, name) => h('button', { class: 'quiet danger', onclick: async () => { if (await ask(`Take ${name} out?`, 'It is kept as a .bak file, and his own theme or video from the game is back.', 'Take it out', true)) { try { await api('media/delete', { path, kind }); route(true); } catch (e) { toast(e.message, 'error'); } } } }, 'Remove');
    const src = (name) => `/api/file?path=${enc(path + '/' + name)}&v=${Date.now()}`;
    const mats = ed.mats || (ed.mats = isObj(W.materials && W.materials.data) ? clone(W.materials.data) : {});
    const matTouch = () => setDirty('materials', 'materials.json');
    return [h('div', { class: 'media' },
      fileDrop(h('div', { class: 'slot' }, h('h3', {}, 'Select photo'),
        photoBox({ path, portrait: files.portrait || files.photo_bin, name: ed.data.name || W.sid, mtime: Date.now() }, 128),
        h('p', { class: 'hint' }, 'Drop any picture. It is cropped to a square from its centre and saved as photo.bin (64 x 64, 16 colours: what the game shows) and photo.png. A close-up of the face works best.'),
        h('p', { class: 'hint' }, files.photo_bin ? 'photo.bin is there.' : 'No photo.bin: the game shows the photo his looks name.'), pick('image/*', portrait)), portrait),
      fileDrop(h('div', { class: 'slot' }, h('h3', {}, 'Entrance theme'),
        files.theme ? [h('audio', { controls: true, preload: 'none', src: src(files.theme) }), h('p', { class: 'hint' }, files.theme)] : h('p', { class: 'hint' }, files.theme_bin ? 'He has the importer\'s theme.bin. A file dropped here plays instead.' : 'No theme file: he enters to his music slot\'s song.'),
        h('p', { class: 'hint' }, 'Drop an .mp3, .ogg, .flac or .wav. It is saved as theme.<ext>, the name the game looks for, and plays as it is.'),
        h('div', { class: 'bar' }, pick('audio/*,.mp3,.ogg,.flac,.wav', (f) => upload('theme', f)), files.theme ? remove('theme', files.theme) : null)), (f) => upload('theme', f)),
      fileDrop(h('div', { class: 'slot' }, h('h3', {}, 'Titantron video'),
        files.video ? [h('video', { controls: true, preload: 'metadata', src: src(files.video) }), h('p', { class: 'hint' }, files.video)] : h('p', { class: 'hint' }, files.video_bin ? 'He has the importer\'s video.bin. A file dropped here plays instead.' : 'No video file. With no "video" number either, he has no Titantron.'),
        h('p', { class: 'hint' }, 'Drop an .mp4 or .webm (.mkv, .wmv work in the game too). It is saved as titantron.<ext>.'),
        h('div', { class: 'bar' }, pick('video/*,.mp4,.webm,.mkv,.wmv', (f) => upload('video', f)), files.video ? remove('video', files.video) : null)), (f) => upload('video', f))),
    h('fieldset', { style: 'margin-top:16px' }, h('legend', {}, 'Material (materials.json, Enhanced mode)'),
      h('div', { class: 'form' }, SCHEMA.material_fields.map((f) => numField(mats, f.key, f.key[0].toUpperCase() + f.key.slice(1), { min: f.min, max: f.max, step: f.step, hint: `${f.min} to ${f.max}; empty: the game's own`, onchange: matTouch }))),
      h('div', { class: 'bar', style: 'margin-top:10px' }, h('button', { onclick: async () => { if (await saveJson(path + '/materials.json', mats, W.materials ? W.materials.mtime : null, 'materials.json')) { setDirty('materials'); route(true); } } }, 'Save materials.json'),
        h('span', { class: 'hint' }, 'The game reads these from materials.json in his folder.')))];
  }

  // -- advanced
  function tabAdvanced() {
    const d = ed.data;
    const perKey = 'per_variant' in d ? 'per_variant' : 'per_costume' in d ? 'per_costume' : 'per_variant';
    const packKey = 'packed_variants' in d ? 'packed_variants' : 'costumes' in d ? 'costumes' : 'packed_variants';
    const per = Array.isArray(d[perKey]) && d[perKey].length === 4 && d[perKey].every(isObj) ? d[perKey] : null;
    const perBox = per ? h('table', {}, h('thead', {}, h('tr', {}, ['Variant', 'Name', 'Short name', 'Nickname', 'Height', 'Weight', 'Music', 'Video'].map((t) => h('th', {}, t)))),
      h('tbody', {}, per.map((c, k) => h('tr', {}, h('td', {}, k + 1),
        ['name', 'short_name', 'nick'].map((key) => h('td', {}, h('input', { type: 'text', style: 'width:100%', value: typeof c[key] === 'string' ? c[key] : '', 'aria-label': `Variant ${k + 1} ${key}`, placeholder: 'same', oninput: (e) => { if (e.target.value) c[key] = e.target.value; else delete c[key]; touch(); } }))),
        ['height', 'weight', 'music', 'video'].map((key) => h('td', {}, h('input', { type: 'number', min: 0, max: SCHEMA.per_variant_number_max[key], style: 'width:76px', value: typeof c[key] === 'number' ? c[key] : '', 'aria-label': `Variant ${k + 1} ${key}`, placeholder: 'same', oninput: (e) => { if (e.target.value !== '') c[key] = Number(e.target.value); else delete c[key]; touch(); } })))))))
      : h('div', { class: 'bar' }, h('span', { class: 'muted' }, perKey in d ? `"${perKey}" is not a list of 4 objects.` : 'None: every variant has the folder\'s own fields.'),
        h('button', { onclick: () => { d[perKey] = [{}, {}, {}, {}]; touch(); draw(); } }, 'Add per-variant fields'));
    const packed = Array.isArray(d[packKey]) && d[packKey].length === 4 ? d[packKey] : null;
    const models = Array.isArray(d.wwe13_models) ? d.wwe13_models : null;
    const other = {}; for (const k of Object.keys(d)) if (!FORM_KEYS.includes(k)) other[k] = d[k];
    const otherTa = h('textarea', { rows: Math.min(18, 3 + JSON.stringify(other, null, 1).split('\n').length), spellcheck: 'false' }, JSON.stringify(other, null, 1));
    otherTa.addEventListener('input', () => { try { const o = JSON.parse(otherTa.value || '{}'); if (!isObj(o)) throw new Error('an object');
      const clash = Object.keys(o).find((k) => FORM_KEYS.includes(k)); if (clash) throw new Error(clash);
      for (const k of Object.keys(d)) if (!FORM_KEYS.includes(k)) delete d[k]; Object.assign(d, o); otherTa.classList.remove('bad'); touch(); } catch (e) { otherTa.classList.add('bad'); } });
    return [
      h('fieldset', {}, h('legend', {}, 'Each variant\'s own record (a built-in\'s folder)'), perBox,
        h('p', { class: 'hint', style: 'margin-top:6px' }, 'For a stock costume that is another man: Taka\'s second is Funaki. The game reads it for a "builtin" folder.'), per ? h('button', { class: 'quiet danger', onclick: () => { delete d[perKey]; touch(); draw(); } }, 'Remove per-variant fields') : null),
      h('fieldset', {}, h('legend', {}, 'Packed looks (the older form of "looks")'),
        packed ? h('div', { class: 'form' }, packed.map((c, k) => h('label', { class: 'field wide' }, `Variant ${k + 1}: 23 bytes of hex`, h('input', { type: 'text', class: 'mono', value: typeof c === 'string' ? c : '', spellcheck: 'false', oninput: (e) => { packed[k] = e.target.value; e.target.classList.toggle('bad', e.target.value.replace(/\s/g, '').length !== SCHEMA.key_bytes * 2); touch(); } }))))
          : h('p', { class: 'muted' }, `None. "looks" replaced "${packKey}": the game reads this only when "looks" is not there.`),
        packed ? h('button', { class: 'quiet danger', onclick: () => { delete d[packKey]; touch(); draw(); } }, `Remove "${packKey}"`) : null),
      h('fieldset', {}, h('legend', {}, 'WWE \'13 models'), h('div', { class: 'form' },
        [0, 1, 2, 3].map((k) => h('label', { class: 'field' }, `Variant ${k + 1} model file`, h('input', { type: 'text', value: models && typeof models[k] === 'string' ? models[k] : '', oninput: (e) => {
          const m = Array.isArray(d.wwe13_models) ? d.wwe13_models : (d.wwe13_models = []); m[k] = e.target.value; for (let i = 0; i < k; i++) if (m[i] === undefined) m[i] = '';
          while (m.length && !m[m.length - 1]) m.pop(); if (!m.length) delete d.wwe13_models; touch(); } }))),
        textField(d, 'entrance_model', 'Entrance model file', { onchange: touch })),
        h('p', { class: 'hint', style: 'margin-top:6px' }, 'File names inside his folder. The first must be there for the game to register the model.')),
      h('fieldset', {}, h('legend', {}, 'Identity and other keys'), h('div', { class: 'form' },
        textField(d, 'replaces', 'Replaces the built-in', { disabled: idLocked(), list: 'known-ids', onchange: touch, hint: 'This folder IS that Superstar from now on: his ID and number.' })),
        h('label', { class: 'field', style: 'margin-top:10px' }, 'Every other key, as JSON (the importers\' notes: "source", "model", "class_from" and anything else)', otherTa)),
      h('fieldset', {}, h('legend', {}, 'The files'),
        h('p', {}, 'wrestler.json: ', h('code', {}, W.base.path), W.override.exists ? [h('br'), 'Override: ', h('code', {}, W.override.path), ` (${isObj(W.override.data) ? Object.keys(W.override.data).length + ' keys' : 'not a JSON object: not used'})`] : null),
        h('div', { class: 'bar' }, h('button', { onclick: () => rawJsonDialog(path + '/wrestler.json', 'wrestler.json', 'The file as it is on disk, without the override.').then(() => route(true)) }, 'Edit wrestler.json as text'),
          W.override.exists ? h('button', { onclick: () => rawJsonDialog(path + '/wrestler.override.json', 'wrestler.override.json', 'A JSON Merge Patch: null removes a key, a list replaces the whole list.').then(() => route(true)) }, 'Edit the override as text') : null),
        h('p', { class: 'hint', style: 'margin-top:8px' }, 'In his folder: ' + W.listing.join(', '))),
    ];
  }

  const tabsEl = h('div', { class: 'tabs', role: 'tablist', style: 'margin-bottom:14px' });
  const content = h('div', {});
  function draw() {
    tabsEl.replaceChildren(...[['profile', 'Profile'], ['looks', 'Looks'], ['moves', 'Moves'], ['media', 'Media'], ['advanced', 'Advanced']].map(([k, t]) =>
      h('button', { role: 'tab', 'aria-selected': ed.tab === k, class: ed.tab === k ? 'on' : '', onclick: () => { ed.tab = k; draw(); } }, t)));
    content.replaceChildren(...({ profile: tabProfile, looks: tabLooks, moves: tabMoves, media: tabMedia, advanced: tabAdvanced })[ed.tab]().flat(Infinity).filter(Boolean),
      h('datalist', { id: 'known-ids' }, W.known_ids.map((s) => h('option', { value: s }))));
  }
  const setMode = async (m) => {
    if (m === ed.mode) return;
    if (dirty.has('wrestler') && !await ask('Switch where changes are saved?', 'The form is reloaded from disk for the other file, and your unsaved changes are lost.', 'Discard them', true)) return;
    ed.mode = m; load(); setDirty('wrestler'); drawHead(); draw(); check();
  };
  const head = h('div', {});
  function drawHead() {
    const name = ed.data.name || (W.sid || path.split('/').pop()).replace(/_/g, ' ').toUpperCase();
    head.replaceChildren(
      h('p', {}, h('a', { href: '#/roster' }, 'Roster'), ' / ', path.replace(/^wrestlers\//, '')),
      h('div', { class: 'hero' }, photoBox({ path, portrait: W.files.portrait || W.files.photo_bin, name, mtime: Date.now() }),
        h('div', {}, h('h1', {}, name),
          h('p', { class: 'muted', style: 'margin:4px 0 0' }, W.status === 'skipped' ? 'The game skips this folder.' :
            `${W.sid}, game number ${W.number}. ` + (W.status === 'stock' ? 'This folder is the built-in Superstar himself.' : W.status === 'replaces' ? 'This folder replaces a built-in Superstar.' : `A folder wrestler based on ${W.based_on_sid}.`)))),
      h('div', { class: 'savebar' },
        h('span', {}, 'Save changes to'),
        h('div', { class: 'seg' },
          h('button', { type: 'button', class: ed.mode === 'override' ? 'on' : '', onclick: () => setMode('override'), title: 'Only what you change, laid over his wrestler.json each time the game reads him. A re-import never touches it.' }, 'wrestler.override.json'),
          h('button', { type: 'button', class: ed.mode === 'json' ? 'on' : '', onclick: () => setMode('json'), title: 'The file itself. Right for a wrestler you made; an imported folder you edit is no longer refreshed by a re-import.' }, 'wrestler.json')),
        saveBtn,
        h('button', { onclick: () => api('roster').then((R) => newWrestler(R, path)) }, 'Copy this wrestler'),
        h('span', { class: 'hint' }, ed.mode === 'override' ? (W.imported ? 'An imported or built-in folder: your changes go in an override, so a re-import keeps refreshing him.' : 'The form shows him as the game loads him, override included.')
          : (W.override.exists ? 'The form shows wrestler.json alone. His override file is still laid over it by the game.' : 'Your own wrestler: his wrestler.json is edited directly.'))));
  }
  drawHead(); draw(); drawIssues();
  saveBtn.disabled = !dirty.has('wrestler');
  main.replaceChildren(head, h('div', { class: 'editor' }, h('div', {}, tabsEl, content),
    h('div', { class: 'side' }, h('div', { class: 'panel' }, h('h3', { style: 'margin-bottom:8px' }, 'Checks, as the game reads him'), issuesBox))));
}

// ---- arenas ----------------------------------------------------------------------------------------------------------
async function viewArenas(path) {
  const A = await api('arenas');
  const list = h('div', { class: 'list' });
  const pane = h('div', {});
  const groups = new Map();
  for (const a of A.arenas) { if (!groups.has(a.category_label)) groups.set(a.category_label, []); groups.get(a.category_label).push(a); }
  for (const [label, arenas] of groups) {
    list.append(h('div', { class: 'group-title' }, label));
    for (const a of arenas) list.append(h('button', { class: a.path === path ? 'on' : '', onclick: () => { location.hash = '#/arena/' + enc(a.path); } },
      h('span', { class: 't' }, a.name || a.folder),
      h('span', { class: 's' }, a.number === null ? 'skipped by the game' : `arena ${a.number}, based on ${a.based_on}` + (a.game_arena ? ' (one of the game\'s own)' : '')),
      h('span', { class: 'tags' }, a.era ? h('span', { class: 'tag ' + (a.era === 'attitude' ? 'gold' : 'dim') }, a.era === 'attitude' ? 'Attitude Era' : 'modern WWE \'13') : null,
        a.has_lighting ? h('span', { class: 'tag dim' }, 'own lighting') : null, a.info.stage_wall ? h('span', { class: 'tag dim' }, 'stage wall') : null, a.info.stage_banner ? h('span', { class: 'tag dim' }, 'banner') : null,
        countOf(a.issues, 'error') ? h('span', { class: 'pill error' }, countOf(a.issues, 'error')) : null, countOf(a.issues, 'warning') ? h('span', { class: 'pill warning' }, countOf(a.issues, 'warning')) : null)));
  }
  if (!A.arenas.length) list.append(h('div', { class: 'empty' }, 'No arena folders yet. Make one with New arena: it starts as a copy of an added arena.'));
  list.append(...[h('div', { class: 'group-title' }, 'Shared files'),
    h('button', { onclick: () => rawJsonDialog(A.lighting_defaults.path, 'lighting_defaults.json', 'Lighting for the built-in arenas, keyed by arena number: {"0": {"exposure": 1.1}, ...}. The fields are the same as a folder\'s lighting.json.').then(() => route(true)) },
      h('span', { class: 't' }, 'lighting_defaults.json'), h('span', { class: 's' }, A.lighting_defaults.exists ? 'Lighting for the built-in arenas' : 'Not there yet: saving makes it')),
    A.arenas_json ? h('button', { onclick: () => rawJsonDialog(A.arenas_json.path, 'arenas.json', 'The game\'s arena reader in the pack this studio was built from does not read this file; it is edited as plain JSON and saved safely.').then(() => route(true)) },
      h('span', { class: 't' }, 'arenas.json'), h('span', { class: 's' }, A.arenas_json.path)) : null].filter(Boolean));

  async function newArena() {
    const req = { folder: '', name: 'MY ARENA', based_on: 13, clone_path: '' };
    const err = h('p', { style: 'color:var(--red)' });
    const made = await dialog('New arena', h('div', {}, h('div', { class: 'form' },
      textField(req, 'folder', 'Folder name', { placeholder: 'my_arena', hint: 'Inside arenas/.' }),
      textField(req, 'name', 'Name', { max: SCHEMA.arena_name_max, bytes: true }),
      numField(req, 'based_on', 'Based on arena number', { min: 0, max: 255, hint: 'From 10 up: the added arenas. Ignored when copying.' }),
      selectField(req, 'clone_path', 'Or copy an arena folder', [['', 'No: start from the template']].concat(A.arenas.map((a) => [a.path, a.name || a.folder])))), err),
    [{ label: 'Cancel', value: false }, { label: 'Make its folder', primary: true, action: async () => { try { return await api('arena/new', req); } catch (e) { err.textContent = e.message; return false; } } }]);
    if (made && made.path) { toast(`Made ${made.path}`); refreshCounts(); location.hash = '#/arena/' + enc(made.path); }
  }

  if (path) {
    let X;
    try { X = await api('arena?path=' + enc(path)); } catch (e) { pane.append(h('p', {}, e.message)); X = null; }
    if (X && !isObj(X.arena.data)) {
      pane.append(h('h2', {}, path), h('p', {}, X.arena.exists ? 'Its arena.json ' + (X.arena.error || 'is not a JSON object') + ', so the game skips it.' : 'This folder has no arena.json, so the game skips it.'),
        h('button', { class: 'primary', onclick: () => rawJsonDialog(path + '/arena.json', 'arena.json').then(() => route(true)) }, X.arena.exists ? 'Edit arena.json as text' : 'Write an arena.json'));
    } else if (X) {
      const d = clone(X.arena.data);
      const issuesBox = h('div', {}, issueList(X.issues));
      const check = debounce(async () => { try { issuesBox.replaceChildren(issueList((await api('validate', { kind: 'arena', path, data: d })).issues)); } catch (e) { /* the save will say */ } }, 350);
      const touch = () => { setDirty('arena', 'arena'); check(); };
      const wallRow = (key, label) => { const walls = d.walls; const w = Array.isArray(walls[key]) ? walls[key] : (walls[key] = [600, 600]);
        return h('label', { class: 'field' }, label, h('span', { class: 'bar' }, [0, 1].map((i) => h('input', { type: 'number', min: 100, max: 3000, style: 'width:86px', value: w[i], 'aria-label': `${label} ${i ? 'to' : 'from'}`, oninput: (e) => { w[i] = Number(e.target.value); touch(); } })))); };
      const KNOWN = ['name', 'based_on', 'game_arena', 'walls', 'no_stage', 'no_table', 'no_steps', 'bw_mode', 'match_start', 'entrance_start', 'stage_wall', 'stage_banner', 'picture', 'stands', 'signs', 'lighting'];
      const other = {}; for (const k of Object.keys(d)) if (!KNOWN.includes(k)) other[k] = d[k];
      const otherTa = h('textarea', { rows: Math.min(14, 3 + JSON.stringify(other, null, 1).split('\n').length), spellcheck: 'false' }, JSON.stringify(other, null, 1));
      otherTa.addEventListener('input', () => { try { const o = JSON.parse(otherTa.value || '{}'); if (!isObj(o) || Object.keys(o).some((k) => KNOWN.includes(k))) throw new Error('x'); for (const k of Object.keys(d)) if (!KNOWN.includes(k)) delete d[k]; Object.assign(d, o); otherTa.classList.remove('bad'); touch(); } catch (e) { otherTa.classList.add('bad'); } });
      const wallsBox = h('div', {});
      const drawWalls = () => { const es = Array.isArray(d.entrance_start) ? d.entrance_start : null;
        wallsBox.replaceChildren(
          isObj(d.walls) ? h('div', { class: 'form' }, wallRow('x', 'Sides (x): from, to'), wallRow('z_plus', 'Stage side (z+): from, to'), wallRow('z_minus', 'Far side (z-): from, to'),
            h('button', { class: 'quiet danger', onclick: () => { delete d.walls; touch(); drawWalls(); } }, 'Remove "walls"'))
            : h('div', { class: 'bar' }, h('span', { class: 'muted' }, 'Its walls are the based-on arena\'s.'), h('button', { onclick: () => { d.walls = { x: [600, 600], z_plus: [600, 600], z_minus: [600, 600] }; touch(); drawWalls(); } }, 'Move its walls')),
          h('p', { class: 'hint', style: 'margin-top:6px' }, 'Each from the based-on arena\'s to here, 100 to 3000. Used only for an arena that plays as one of the game\'s own.'),
          h('div', { class: 'form', style: 'margin-top:10px' }, es ? [[0, 1].map((i) => h('label', { class: 'field' }, i ? 'Entrance start z' : 'Entrance start x', h('input', { type: 'number', step: 'any', value: es[i], oninput: (e) => { es[i] = Number(e.target.value); touch(); } }))),
            h('button', { class: 'quiet danger', onclick: () => { delete d.entrance_start; touch(); drawWalls(); } }, 'Remove "entrance_start"')]
            : h('button', { onclick: () => { d.entrance_start = [0, 440]; touch(); drawWalls(); } }, 'Set where the entrance starts'))); };
      drawWalls();
      const upload = async (kind, file) => { try { toast(`Sending ${file.name}…`); const out = await api(`media/upload?path=${enc(path)}&kind=${kind}&filename=${enc(file.name)}`, undefined, { raw: file });
        toast(`Saved as ${out.file}` + (out.note ? `; ${out.note}` : '') + (out.backups.length ? `; kept ${out.backups.join(', ')}` : '')); route(true); } catch (e) { toast(e.message, 'error'); } };
      const stage = (kind, title, shape) => { const name = X.info[kind]; const isVideo = name && /\.(mp4|webm|mkv|wmv|avi|mov|m4v)$/i.test(name);
        return fileDrop(h('div', { class: 'slot' }, h('h3', {}, title),
          name ? [isVideo ? h('video', { controls: true, muted: true, preload: 'metadata', src: `/api/file?path=${enc(path + '/' + name)}&v=${Date.now()}` }) : h('img', { alt: '', style: 'max-width:100%', src: `/api/file?path=${enc(path + '/' + name)}&v=${Date.now()}` }), h('p', { class: 'hint' }, name)] : h('p', { class: 'hint' }, 'None: the based-on arena\'s own.'),
          h('p', { class: 'hint' }, `Drop a video (${shape}). It is saved as ${kind}.<ext>, which the game finds by itself.`),
          name ? h('button', { class: 'quiet danger', onclick: async () => { if (await ask(`Take ${name} out?`, 'It is kept as a .bak file.', 'Take it out', true)) { await api('media/delete', { path, kind }).catch((e) => toast(e.message, 'error')); route(true); } } }, 'Remove') : null), (f) => upload(kind, f)); };
      // lighting.json: a document of its own
      const L = { doc: isObj(X.lighting.data) ? clone(X.lighting.data) : {} };
      const lTouch = () => setDirty('lighting', 'lighting');
      const lightBox = h('div', {});
      const drawLight = () => lightBox.replaceChildren(h('div', { class: 'form' }, SCHEMA.lighting_fields.map((f) => {
        const on = f.key in L.doc;
        const vals = on ? (f.n === 3 ? L.doc[f.key] : [L.doc[f.key]]) : null;
        const set = (i, v) => { if (f.n === 3) L.doc[f.key][i] = v; else L.doc[f.key] = v; lTouch(); };
        return h('div', { class: 'field' }, h('label', { class: 'check' }, h('input', { type: 'checkbox', checked: on, onchange: (e) => { if (e.target.checked) L.doc[f.key] = f.n === 3 ? [1, 1, 1].map((x) => Math.min(f.max, x)) : Math.min(f.max, Math.max(f.min, 1)); else delete L.doc[f.key]; lTouch(); drawLight(); } }), f.label),
          on && Array.isArray(vals) ? h('span', { class: 'bar' }, vals.slice(0, f.n).map((v, i) => h('input', { type: 'number', min: f.min, max: f.max, step: 0.01, style: 'width:74px', value: v, 'aria-label': `${f.label} ${i + 1}`, oninput: (e) => set(i, Number(e.target.value)) }))) : null,
          h('span', { class: 'hint' }, on ? `${f.min} to ${f.max}` : 'not set: the game\'s own'));
      })));
      drawLight();
      pane.append(
        h('div', { class: 'savebar' }, h('h2', { style: 'flex:1' }, d.name || path), h('code', {}, path + '/arena.json'),
          h('button', { class: 'primary', onclick: async () => { if (otherTa.classList.contains('bad')) { toast('The other keys are not valid JSON', 'error'); return; } if (await saveJson(path + '/arena.json', d, X.arena.mtime, 'arena.json')) { setDirty('arena'); route(true); } } }, 'Save arena.json')),
        h('div', { class: 'editor' }, h('div', {},
          h('fieldset', {}, h('legend', {}, 'The arena'), h('div', { class: 'form' },
            textField(d, 'name', 'Name', { max: SCHEMA.arena_name_max, bytes: true, onchange: touch, two: true }),
            numField(d, 'based_on', 'Based on arena number', { min: 0, max: 255, onchange: touch, hint: d.game_arena === true ? '0-9: one of the game\'s own ten.' : 'From 10 up: the added arenas, in their own order.' }),
            checkField(d, 'game_arena', 'Plays as one of the game\'s own ten', { onchange: touch }),
            selectField(d, 'match_start', 'How a match starts', [['', 'the normal start'], ['in_ring_taunt', 'in the ring, with a taunt'], ['ringside_walk', 'a walk at ringside']], { onchange: touch }),
            checkField(d, 'no_stage', 'No stage (ring only)', { onchange: touch }), checkField(d, 'no_table', 'No announce table', { onchange: touch }),
            checkField(d, 'no_steps', 'No ring steps', { onchange: touch, keepFalse: 'no_steps' in d }), checkField(d, 'bw_mode', 'Black and white television', { onchange: touch }))),
          h('fieldset', {}, h('legend', {}, 'Stage screens'), h('div', { class: 'media' }, stage('stage_wall', 'Stage wall or minitron', '128 x 64'), stage('stage_banner', 'Scrolling banner', '512 x 16'))),
          h('fieldset', {}, h('legend', {}, 'Barricade and entrance'), wallsBox),
          h('fieldset', {}, h('legend', {}, 'WWE \'13 set, crowd and ring'), h('div', { class: 'form' },
            textField(d, 'picture', 'Set and crowd pieces file', { onchange: touch, hint: 'A W13A file in this folder.' }),
            textField(d, 'stands', 'Stands crowd file', { onchange: touch, hint: 'A W13D file; needs the pieces file.' }),
            textField(d, 'signs', 'Crowd signs file', { onchange: touch, hint: 'A W13G file; needs the stands file.' })),
            h('label', { class: 'field', style: 'margin-top:10px' }, 'Every other key, as JSON ("ring", "walk", "barricade", and keys such as "mini_still" that this studio has no form for)', otherTa)),
          h('fieldset', {}, h('legend', {}, 'Lighting (lighting.json)'),
            h('div', { class: 'bar', style: 'margin-bottom:10px' },
              h('select', { 'aria-label': 'Start from a lighting mood', onchange: (e) => { if (e.target.value) { L.doc = clone(SCHEMA.lighting_presets[e.target.value]); lTouch(); drawLight(); e.target.value = ''; } } },
                h('option', { value: '' }, 'Start from one of the game\'s moods…'), Object.keys(SCHEMA.lighting_presets).map((k) => h('option', { value: k }, k))),
              h('span', { style: 'flex:1' }),
              h('button', { class: 'primary', onclick: async () => { if (await saveJson(path + '/lighting.json', L.doc, X.lighting.mtime, 'lighting.json')) { setDirty('lighting'); route(true); } } }, 'Save lighting.json')),
            lightBox, h('p', { class: 'hint', style: 'margin-top:8px' }, 'Tick a field to set it. The game clamps each to its range. A "lighting" object inside arena.json is read first, then this file over it.'))),
        h('div', { class: 'side' }, h('div', { class: 'panel' }, h('h3', { style: 'margin-bottom:8px' }, 'Checks, as the game reads it'), issuesBox),
          h('div', { class: 'panel' }, h('h3', { style: 'margin-bottom:8px' }, 'In its folder'),
            h('p', { class: 'hint' }, `${X.info.replaced.length} replaced game file${X.info.replaced.length === 1 ? '' : 's'} in files/` + (X.info.replaced.length ? ': ' + X.info.replaced.slice(0, 12).join(', ') + (X.info.replaced.length > 12 ? ' …' : '') : '')),
            h('p', { class: 'hint' }, X.info.label === null ? 'No label.bin: the game draws the name on its ARENA row itself.' : `label.bin, ${X.info.label} bytes`),
            h('p', { class: 'hint' }, X.info.preview === null ? 'No preview.bin.' : `preview.bin, ${X.info.preview} bytes`)))));
    }
  } else pane.append(h('div', { class: 'empty' }, 'Pick an arena on the left.'));
  main.replaceChildren(h('div', { class: 'head' }, h('div', { class: 'grow' }, h('h1', {}, 'Arenas'),
    h('p', {}, `Each folder in arenas/ is one arena. They follow the game's ten and the ${A.first_number - 10} added ones, from number ${A.first_number}; up to ${A.folder_max} fit.`)),
    h('button', { class: 'primary', onclick: newArena }, 'New arena')), h('div', { class: 'split' }, list, pane));
}

// ---- stories ---------------------------------------------------------------------------------------------------------
function flowSvg(graph) {
  const NS = 'http://www.w3.org/2000/svg';
  const s = (tag, attrs, ...kids) => { const el = document.createElementNS(NS, tag); for (const [k, v] of Object.entries(attrs || {})) el.setAttribute(k, v); for (const kid of kids) el.append(kid); return el; };
  const nodes = graph.nodes, byId = new Map(nodes.map((n) => [n.id, n]));
  const level = new Map();
  const queue = byId.has(graph.start) ? [graph.start] : [];
  if (queue.length) level.set(graph.start, 0);
  while (queue.length) { const id = queue.shift(); for (const b of byId.get(id).branches) if (byId.has(b.next) && !level.has(b.next)) { level.set(b.next, level.get(id) + 1); queue.push(b.next); } }
  let maxL = Math.max(0, ...level.values());
  const lost = nodes.filter((n) => !level.has(n.id));
  if (lost.length) { maxL += 1; for (const n of lost) level.set(n.id, maxL); }
  const cols = []; for (const n of nodes) { const l = level.get(n.id); (cols[l] = cols[l] || []).push(n); }
  const W = 176, H = 64, GX = 72, GY = 26, pos = new Map();
  cols.forEach((col, l) => col.forEach((n, i) => pos.set(n.id, { x: 20 + l * (W + GX), y: 40 + i * (H + GY) })));
  const terms = [...new Set(nodes.flatMap((n) => n.branches.map((b) => b.next)).filter((t) => !byId.has(t)))];
  const implicitEnd = nodes.some((n) => !n.branches.length);
  if (implicitEnd && !terms.includes('end')) terms.push('end');
  terms.forEach((t, i) => pos.set('#' + t, { x: 20 + (maxL + 1) * (W + GX), y: 40 + i * (H + GY), term: true }));
  const width = 40 + (maxL + 1 + (terms.length ? 1 : 0)) * (W + GX), height = 60 + Math.max(...cols.map((c) => c.length), terms.length, 1) * (H + GY);
  const svg = s('svg', { width, height, viewBox: `0 0 ${width} ${height}`, role: 'img', 'aria-label': 'The story\'s flow: each match and where its branches lead' });
  svg.append(s('defs', {}, s('marker', { id: 'arrow', viewBox: '0 0 10 10', refX: 9, refY: 5, markerWidth: 7, markerHeight: 7, orient: 'auto-start-reverse' }, s('path', { d: 'M0,0 L10,5 L0,10 z', fill: '#9aa8c4', stroke: 'none' }))));
  const edges = s('g', {}), boxes = s('g', {});
  const text = (x, y, t, cls) => { const el = s('text', { x, y, class: cls || '' }); el.textContent = t; return el; };
  for (const n of nodes) {
    const p = pos.get(n.id);
    const outs = n.branches.length ? n.branches : [{ if: '', next: 'end' }];
    outs.forEach((b, i) => {
      const q = pos.get(byId.has(b.next) ? b.next : '#' + b.next); if (!q) return;
      const y1 = p.y + (H * (i + 1)) / (outs.length + 1), back = !q.term && q.x <= p.x;
      const d = back ? `M${p.x + W},${y1} C${p.x + W + 50},${y1 - 70} ${q.x - 50},${q.y - 46} ${q.x + 12},${q.y}`
        : `M${p.x + W},${y1} C${p.x + W + GX / 2},${y1} ${q.x - GX / 2},${q.y + H / 2} ${q.x},${q.y + H / 2}`;
      edges.append(s('path', { d, class: back ? 'back' : '', 'marker-end': 'url(#arrow)' }));
      if (b.if) edges.append(text(p.x + W + 6, y1 - 4, b.if.length > 20 ? b.if.slice(0, 19) + '…' : b.if, 'lbl'));
    });
    const g = s('g', { class: 'n' + (n.id === graph.start ? ' start' : '') + (n.reachable ? '' : ' lost') });
    g.append(s('rect', { x: p.x, y: p.y, width: W, height: H, rx: 3 }), text(p.x + 10, p.y + 22, n.id.length > 22 ? n.id.slice(0, 21) + '…' : n.id, 'ttl'),
      text(p.x + 10, p.y + 39, [n.match, n.title ? n.title + ' title' : '', n.arena].filter(Boolean).join(', ').slice(0, 30), 'meta'),
      text(p.x + 10, p.y + 54, [n.chapter ? 'chapter ' + n.chapter : '', n.pages ? n.pages + ' pages' : '', n.has_scene ? 'a scene' : ''].filter(Boolean).join(', ').slice(0, 32), 'meta'));
    const tip = s('title', {}); tip.textContent = n.id + (n.reachable ? '' : ' (no branch leads here)'); g.append(tip);
    boxes.append(g);
  }
  for (const t of terms) { const p = pos.get('#' + t); const g = s('g', { class: 'term' }); g.append(s('rect', { x: p.x, y: p.y + 14, width: 120, height: 36, rx: 18 }), text(p.x + 18, p.y + 37, t === 'end' ? 'The end' : t === 'gameover' ? 'Game over' : t + ' (not a node)')); boxes.append(g); }
  svg.append(edges, boxes);
  return svg;
}

async function viewStories(path) {
  if (window.StoryStudio && typeof window.StoryStudio.render === 'function') {
    return window.StoryStudio.render(path, {
      api, h, enc, isObj, clone, debounce, setDirty, toast, ask, modal, closeModal,
      saveJson, rawJsonDialog, route, issueList, countOf, flowSvg, textField, selectField,
      main, getSchema: () => SCHEMA,
    });
  }
  const S2 = await api('stories');
  const list = h('div', { class: 'list' });
  for (const s of S2.stories) list.append(h('button', { class: s.path === path ? 'on' : '', onclick: () => { location.hash = '#/story/' + enc(s.path); } },
    h('span', { class: 't' }, s.title || s.menu || s.file), h('span', { class: 's' }, `${s.file}, ${s.nodes} match${s.nodes === 1 ? '' : 'es'}` + (s.listed ? '' : ', not on the Custom Story list')),
    h('span', { class: 'tags' }, countOf(s.issues, 'error') ? h('span', { class: 'pill error' }, countOf(s.issues, 'error') + ' errors') : h('span', { class: 'tag green' }, 'compiles'),
      countOf(s.issues, 'warning') ? h('span', { class: 'pill warning' }, countOf(s.issues, 'warning')) : null)));
  if (!S2.stories.length) list.append(h('div', { class: 'empty' }, 'No stories in stories/. A story is one .json file there.'));
  const pane = h('div', {});
  if (path) {
    let X;
    try { X = await api('story?path=' + enc(path)); } catch (e) { pane.append(h('p', {}, e.message)); X = null; }
    if (X && !isObj(X.story.data)) {
      pane.append(h('h2', {}, path), h('p', {}, 'This file ' + (X.story.error || 'is not a JSON object') + '.'), h('button', { class: 'primary', onclick: () => rawJsonDialog(path, path).then(() => route(true)) }, 'Edit it as text'));
    } else if (X) {
      const d = clone(X.story.data);
      const issuesBox = h('div', {}, issueList(X.issues));
      const flow = h('div', { class: 'flow' }, X.graph ? flowSvg(X.graph) : null);
      const check = debounce(async () => { try { const out = await api('validate', { kind: 'story', data: d }); issuesBox.replaceChildren(issueList(out.issues)); if (out.graph) flow.replaceChildren(flowSvg(out.graph)); } catch (e) { /* the save will say */ } }, 350);
      const touch = () => { setDirty('story', 'story'); check(); };
      if (d.cast !== undefined && !isObj(d.cast)) d.cast = {};
      const cast = isObj(d.cast) ? d.cast : {};
      const castTouch = () => { if (Object.keys(cast).length) d.cast = cast; else delete d.cast; touch(); };
      const castBox = h('div', {});
      const refText = (v) => Array.isArray(v) ? v.map((x) => isObj(x) ? JSON.stringify(x) : x).join(', ') : isObj(v) ? JSON.stringify(v) : String(v === null || v === undefined ? '' : v);
      const refParse = (t) => { const parts = t.split(/,(?![^{]*})/).map((x) => x.trim()).filter(Boolean).map((x) => { if (x.startsWith('{')) { try { return JSON.parse(x); } catch (e) { return x; } } return x; }); return parts.length > 1 ? parts : parts[0] || ''; };
      const drawCast = () => castBox.replaceChildren(
        h('table', {}, h('thead', {}, h('tr', {}, h('th', {}, 'Role'), h('th', {}, 'Who plays it'), h('th', {}))),
          h('tbody', {}, Object.keys(cast).map((role) => h('tr', {}, h('td', { class: 'mono' }, role),
            h('td', {}, h('input', { type: 'text', style: 'width:100%', list: 'story-ids', value: refText(cast[role]), 'aria-label': `Who plays ${role}`, oninput: (e) => { cast[role] = refParse(e.target.value); castTouch(); } })),
            h('td', {}, h('button', { class: 'quiet danger', onclick: () => { delete cast[role]; castTouch(); drawCast(); } }, 'Remove')))))),
        h('div', { class: 'bar', style: 'margin-top:8px' }, (() => { const i = h('input', { type: 'text', placeholder: 'new role, e.g. rival', 'aria-label': 'New role' });
          return [i, h('button', { disabled: Object.keys(cast).length >= 4, onclick: () => { const n = i.value.trim(); if (n && !(n in cast)) { cast[n] = 'the_rock'; castTouch(); drawCast(); } } }, 'Add a role')]; })(),
        h('span', { class: 'hint' }, 'Up to four. One ID, or a list separated by commas: the first of them who isn\'t the player.')));
      drawCast();
      const nodeIds = isObj(d.nodes) ? Object.keys(d.nodes) : [];
      const refs = new Map(); for (const r of X.refs) { const k = refText(r.value); if (!k || k === '-') continue; if (!refs.has(k)) refs.set(k, []); refs.get(k).push(r.where); }
      pane.append(
        h('div', { class: 'savebar' }, h('h2', { style: 'flex:1' }, d.title || d.menu || path.split('/').pop()), h('code', {}, path),
          h('button', { onclick: () => rawJsonDialog(path, path.split('/').pop(), 'The whole story as JSON.').then(() => route(true)) }, 'Edit as text'),
          h('button', { class: 'primary', onclick: async () => { if (await saveJson(path, d, X.story.mtime, path.split('/').pop())) { setDirty('story'); route(true); } } }, 'Save story')),
        h('div', { class: 'editor' }, h('div', {},
          h('fieldset', {}, h('legend', {}, 'The story'), h('div', { class: 'form' },
            textField(d, 'title', 'Title', { onchange: touch, two: true }),
            textField(d, 'menu', 'Name on the Custom Story list', { max: SCHEMA.story_menu_max, onchange: touch, placeholder: 'Custom Story' }),
            selectField(d, 'championship', 'Championship', [['', 'world (the default)']].concat(SCHEMA.story_belts.map((b) => [b, b])), { onchange: touch }),
            selectField(d, 'start', 'Starts at', [['', nodeIds.length ? `the first match (${nodeIds[0]})` : 'the first match']].concat(nodeIds.map((n) => [n, n])), { onchange: touch }))),
          h('fieldset', {}, h('legend', {}, 'Cast'), castBox),
          h('fieldset', {}, h('legend', {}, 'Flow'), flow, h('p', { class: 'hint', style: 'margin-top:6px' }, 'Gold outline: where it starts. Dashed box: no branch leads there. Dashed line: a branch back to an earlier match.')),
          h('fieldset', {}, h('legend', {}, 'Who it names'),
            refs.size ? h('table', {}, h('thead', {}, h('tr', {}, h('th', {}, 'Superstar or role'), h('th', {}, 'Times'), h('th', {}, 'First at'))),
              h('tbody', {}, [...refs].sort((a, b) => b[1].length - a[1].length).map(([k, where]) => h('tr', {}, h('td', { class: 'mono' }, k), h('td', {}, where.length), h('td', { class: 'muted' }, where[0])))))
              : h('p', { class: 'muted' }, 'Nobody by name yet.'))),
        h('div', { class: 'side' }, h('div', { class: 'panel' }, h('h3', { style: 'margin-bottom:8px' }, 'Checks'), issuesBox,
          h('p', { class: 'hint', style: 'margin-top:8px' }, `Schema: ${S2.schema_from || 'none found'}. ` + (S2.strict_refs ? 'Names are checked against stories/_roster.json and the wrestler folders.' : 'There is no stories/_roster.json here, so unknown names are warnings.'))))),
        h('datalist', { id: 'story-ids' }, ['player', 'partner', 'champion', 'champion2'].concat((await api('roster')).known_ids).map((s) => h('option', { value: s }))));
    }
  } else pane.append(h('div', { class: 'empty' }, 'Pick a story on the left.'));
  main.replaceChildren(h('div', { class: 'head' }, h('div', { class: 'grow' }, h('h1', {}, 'Stories'),
    h('p', {}, 'Each file is checked against story.schema.json and the rules of the game\'s own story compiler.'))), h('div', { class: 'split' }, list, pane));
}

// ---- checks ----------------------------------------------------------------------------------------------------------
async function viewChecks() {
  main.replaceChildren(h('h1', {}, 'Checks'), h('p', { class: 'muted' }, 'Reading the game folder…'));
  const D = await refreshCounts();
  if (!D) { main.replaceChildren(h('h1', {}, 'Checks'), h('p', {}, 'The server didn\'t answer.')); return; }
  const f = { sev: new Set(['error', 'warning']), area: '*', q: '' };
  const areas = [...new Set(D.issues.map((i) => i.area))].sort();
  const body = h('tbody', {});
  const target = (i) => i.area === 'wrestlers' && i.where.startsWith('wrestlers/') && i.code !== 'orphan' && i.code !== 'stock_roster' && i.code !== 'removed' ? '#/wrestler/' + enc(i.where)
    : i.area === 'arenas' && !i.where.endsWith('.json') ? '#/arena/' + enc(i.where) : i.area === 'stories' ? '#/story/' + enc(i.where) : i.area === 'families' || i.area === 'pages' || i.area === 'groups' ? '#/roster' : null;
  const draw = () => {
    const q = f.q.toLowerCase();
    const rows = D.issues.filter((i) => f.sev.has(i.severity) && (f.area === '*' || i.area === f.area) && (!q || (i.where + ' ' + i.message).toLowerCase().includes(q)));
    const rank = { error: 0, warning: 1, info: 2 };
    rows.sort((a, b) => rank[a.severity] - rank[b.severity] || a.where.localeCompare(b.where));
    body.replaceChildren(...(rows.length ? rows.map((i) => { const to = target(i);
      const tr = h('tr', { class: to ? 'link' : '', tabindex: to ? 0 : null }, h('td', {}, h('span', { class: 'pill ' + i.severity }, i.severity)), h('td', {}, i.area), h('td', { class: 'mono' }, i.where), h('td', {}, i.message));
      if (to) { tr.addEventListener('click', () => { if (i.area === 'pages') orgTab = 'pages'; else if (i.area === 'groups') orgTab = 'groups'; else if (i.area === 'families') orgTab = 'families'; location.hash = to; }); tr.addEventListener('keydown', (e) => { if (e.key === 'Enter') tr.click(); }); }
      return tr; }) : [h('tr', {}, h('td', { colspan: 4, class: 'ok' }, D.issues.length ? 'Nothing matches these filters.' : 'No problems found in this game folder.'))]));
  };
  draw();
  const c = D.counts;
  main.replaceChildren(
    h('div', { class: 'head' }, h('div', { class: 'grow' }, h('h1', {}, 'Checks'),
      h('p', {}, `${c.wrestlers} wrestlers on the roster` + (c.skipped ? `, ${c.skipped} folders skipped` : '') + `, ${c.families} select boxes with families, ${c.arenas} arena folders, ${c.stories} stories.`)),
      h('button', { onclick: () => route(true) }, 'Check again')),
    h('div', { class: 'bar', style: 'margin-bottom:12px' },
      ['error', 'warning', 'info'].map((sv) => h('label', { class: 'check' }, h('input', { type: 'checkbox', checked: f.sev.has(sv), onchange: (e) => { if (e.target.checked) f.sev.add(sv); else f.sev.delete(sv); draw(); } }),
        `${c[sv]} ${sv === 'info' ? 'notes' : sv + 's'}`)),
      h('select', { 'aria-label': 'Area', onchange: (e) => { f.area = e.target.value; draw(); } }, h('option', { value: '*' }, 'Every area'), areas.map((a) => h('option', { value: a }, a))),
      h('input', { type: 'search', placeholder: 'Find in the messages', 'aria-label': 'Find in the messages', oninput: (e) => { f.q = e.target.value; draw(); } })),
    h('p', { class: 'hint' }, 'An error is something the game leaves out: a wrestler skipped, a family left out, a story that won\'t compile. A warning is legal but probably not meant, or cut by the game.'),
    h('table', {}, h('thead', {}, h('tr', {}, h('th', {}, 'Kind'), h('th', {}, 'Area'), h('th', {}, 'Where'), h('th', {}, 'What'))), body));
}

// ---- routes ----------------------------------------------------------------------------------------------------------
let currentHash = null;
let routing = 0;
async function route(force) {
  const hash = location.hash || '#/roster';
  if (force !== true && currentHash !== null && hash !== currentHash && dirty.size) {
    const leaving = [...dirty.values()].join(', ');
    const back = currentHash;
    currentHash = hash;                                  // (so the hash put back below isn't asked about again)
    if (!await ask('Leave without saving?', `You have unsaved changes: ${leaving}.`, 'Discard them', true)) { currentHash = back; history.replaceState(null, '', back); return; }
    dirty.clear(); setDirty('x');
  }
  currentHash = hash;
  const mine = ++routing;
  const [, view, ...rest] = hash.split('/');
  const arg = rest.length ? decodeURIComponent(rest.join('/')) : '';
  for (const a of document.querySelectorAll('#nav a')) a.classList.toggle('on', a.dataset.view === ({ wrestler: 'roster', arena: 'arenas', story: 'stories' }[view] || view));
  const keep = main.scrollTop;
  try {
    if (view === 'wrestler') await viewWrestler(arg);
    else if (view === 'arenas' || view === 'arena') await viewArenas(view === 'arena' ? arg : '');
    else if (view === 'stories' || view === 'story') await viewStories(view === 'story' ? arg : '');
    else if (view === 'checks') await viewChecks();
    else await viewRoster();
  } catch (e) {
    if (mine === routing) main.replaceChildren(h('h1', {}, 'Something went wrong'), h('p', {}, e.message), h('button', { onclick: () => route(true) }, 'Try again'));
  }
  if (force === true) main.scrollTop = keep; else { main.scrollTop = 0; }
}
window.addEventListener('hashchange', () => route());

(async () => {
  try {
    STATE = await api('state');
    SCHEMA = STATE.schema;
    const g = document.getElementById('game-dir');
    g.textContent = STATE.game_dir; g.title = `The game folder. Replaced files are kept ${STATE.backups === 'central' ? 'in _roster_studio_backups' : 'beside them as .bak'}.`;
    if (!STATE.has.wrestlers) toast('This game folder has no wrestlers folder. Start server.py with --game-dir pointing at the game.', 'error');
    await route(true);
    refreshCounts();
  } catch (e) { main.replaceChildren(h('h1', {}, 'Roster Studio can\'t start'), h('p', {}, e.message)); }
})();
})();
