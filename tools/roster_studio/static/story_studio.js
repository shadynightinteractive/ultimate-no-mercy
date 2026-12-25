/* story_studio.js -- Full Custom Story Creator GUI, Import & Validator, and AI Story Prompt Generator.
 * Powered by Roster Studio's local Python stdlib server (server.py + validators.py + story_prompt.py).
 */
(() => {
'use strict';

let cachedCatalog = null;

function parseSlotEntry(entry) {
  if (entry && typeof entry === 'object' && !Array.isArray(entry)) {
    const who = typeof entry.who === 'string' ? entry.who : (typeof entry.id === 'string' ? entry.id : '');
    let attire = entry.attire !== undefined ? Number(entry.attire) : (entry.costume !== undefined ? Number(entry.costume) + 1 : 0);
    if (!Number.isInteger(attire) || attire < 1 || attire > 4) attire = 0;
    const control = typeof entry.control === 'string' ? entry.control.toLowerCase() : '';
    return { who, attire, control };
  }
  if (typeof entry === 'string') {
    const m = entry.match(/^(.+)#([1-4])$/);
    if (m) return { who: m[1], attire: Number(m[2]), control: '' };
    return { who: entry, attire: 0, control: '' };
  }
  return { who: '', attire: 0, control: '' };
}

function formatSlotEntry(who, attire, control) {
  const w = (who || '').trim();
  const a = Number(attire) || 0;
  const c = (control || '').trim().toLowerCase();
  if (!a && !c) return w || '-';
  const out = { who: w || '-' };
  if (a >= 1 && a <= 4) out.attire = a;
  if (c) out.control = c;
  return out;
}

function parseCastEntry(v) {
  if (Array.isArray(v)) {
    return { text: v.map((x) => (x && typeof x === 'object' ? JSON.stringify(x) : String(x))).join(', '), attire: 0, isList: true };
  }
  if (v && typeof v === 'object') {
    const id = v.id || v.who || '';
    const attire = v.attire !== undefined ? Number(v.attire) : (v.costume !== undefined ? Number(v.costume) + 1 : 0);
    return { text: id, attire: (attire >= 1 && attire <= 4) ? attire : 0, isList: false };
  }
  if (typeof v === 'string') {
    const m = v.match(/^(.+)#([1-4])$/);
    if (m) return { text: m[1], attire: Number(m[2]), isList: false };
    return { text: v, attire: 0, isList: false };
  }
  return { text: '', attire: 0, isList: false };
}

function formatCastEntry(text, attire) {
  const parts = text.split(/,(?![^{]*})/).map((x) => x.trim()).filter(Boolean).map((x) => {
    if (x.startsWith('{')) { try { return JSON.parse(x); } catch (e) { return x; } }
    return x;
  });
  if (parts.length > 1) return parts;
  const one = parts[0] || '';
  const a = Number(attire) || 0;
  if (one && typeof one === 'string' && a >= 1 && a <= 4) return { id: one, attire: a };
  return one;
}

function categorizeIssues(issues) {
  const errors = [], subs = [], warns = [], infos = [];
  for (const i of (issues || [])) {
    if (i.severity === 'error') errors.push(i);
    else if (i.code === 'substitution') subs.push(i);
    else if (i.severity === 'warning') warns.push(i);
    else infos.push(i);
  }
  return { errors, subs, warns, infos };
}

function renderGroupedIssues(h, issues) {
  const { errors, subs, warns, infos } = categorizeIssues(issues);
  if (!issues || !issues.length) return h('div', { class: 'ok' }, 'Valid -- 0 errors, 0 substitutions, 0 warnings.');
  const box = h('div', { class: 'issue-groups' });
  const sec = (title, cls, list) => {
    if (!list.length) return;
    box.append(h('div', { class: 'issue-group' },
      h('div', { class: 'issue-group-title ' + cls }, `${title} (${list.length})`),
      h('ul', { class: 'issues' }, list.map((i) => h('li', { class: i.severity },
        h('span', { class: 'pill ' + i.severity }, i.code === 'substitution' ? 'sub' : i.severity),
        h('span', {}, i.message))))));
  };
  sec('Fatal Errors', 'error', errors);
  sec('Recoverable Roster / Arena Substitutions', 'warning', subs);
  sec('Warnings', 'warning', warns);
  sec('Notes', 'info', infos);
  return box;
}

async function getCatalog(api, force) {
  if (!cachedCatalog || force) cachedCatalog = await api('story/catalog');
  return cachedCatalog;
}

function openNewStoryModal(ctx) {
  const { h, api, modal, closeModal, toast, route, getSchema } = ctx;
  const schema = getSchema();
  const titleIn = h('input', { type: 'text', placeholder: 'e.g. Road to WrestleMania', style: 'width:100%' });
  const fileIn = h('input', { type: 'text', placeholder: 'road_to_wm.json (auto-filled)', style: 'width:100%' });
  const menuIn = h('input', { type: 'text', maxlength: schema.story_menu_max || 24, placeholder: 'Max 24 chars', style: 'width:100%' });
  const beltSel = h('select', { style: 'width:100%' }, (schema.story_belts || ['world']).map((b) => h('option', { value: b, selected: b === 'world' }, b)));
  titleIn.addEventListener('input', () => {
    if (!menuIn.dataset.touched) menuIn.value = titleIn.value.slice(0, 24);
    if (!fileIn.dataset.touched) fileIn.value = titleIn.value.toLowerCase().replace(/[^a-z0-9]+/g, '_').replace(/^_|_$/g, '');
  });
  menuIn.addEventListener('input', () => { menuIn.dataset.touched = '1'; });
  fileIn.addEventListener('input', () => { fileIn.dataset.touched = '1'; });

  const body = h('div', { class: 'form' },
    h('label', { class: 'two' }, 'Story Title', titleIn),
    h('label', {}, 'Filename (inside stories/)', fileIn),
    h('label', {}, 'In-Game Menu Label (max 24 chars)', menuIn),
    h('label', { class: 'two' }, 'Championship Division', beltSel));
  const m = modal('New Custom Story', body, [
    h('button', { onclick: () => closeModal(m) }, 'Cancel'),
    h('button', {
      class: 'primary',
      onclick: async () => {
        try {
          const out = await api('story/new', {
            title: titleIn.value.trim() || 'New Custom Story',
            filename: fileIn.value.trim() || titleIn.value.trim() || 'new_story',
            menu: menuIn.value.trim() || titleIn.value.trim().slice(0, 24) || 'New Custom Story',
            championship: beltSel.value,
          });
          closeModal(m);
          toast(`Created ${out.path}`);
          location.hash = '#/story/' + ctx.enc(out.path);
          route(true);
        } catch (e) { toast(e.message, 'error'); }
      },
    }, 'Create Story'),
  ]);
}

function openImportModal(ctx) {
  const { h, api, modal, closeModal, toast, route } = ctx;
  const rawArea = h('textarea', {
    rows: 14, class: 'mono', style: 'width:100%;font-size:12px',
    placeholder: 'Paste a Custom Story JSON here, or choose a .json file above to inspect & validate without altering the original file.',
  });
  const fnameIn = h('input', { type: 'text', placeholder: 'my_imported_story.json', style: 'width:260px' });
  const overwriteChk = h('input', { type: 'checkbox' });
  const statusBox = h('div', { class: 'import-status' }, h('p', { class: 'hint' }, 'Load or paste a JSON file and click Validate. Your original external file is never modified.'));
  const saveBtn = h('button', { class: 'primary', disabled: true }, 'Save Validated Story to stories/');
  let lastValid = null;

  const fileInput = h('input', { type: 'file', accept: '.json,application/json' });
  fileInput.addEventListener('change', async () => {
    const f = fileInput.files && fileInput.files[0];
    if (!f) return;
    rawArea.value = await f.text();
    if (!fnameIn.value) fnameIn.value = f.name;
    await runValidate();
  });

  const runValidate = async () => {
    if (!rawArea.value.trim()) {
      statusBox.replaceChildren(h('p', { class: 'hint' }, 'Paste or choose a JSON file first.'));
      saveBtn.disabled = true;
      return;
    }
    try {
      const res = await api('story/import/validate', { raw: rawArea.value });
      lastValid = res;
      const allIssues = [...(res.errors || []), ...(res.substitutions || []), ...(res.warnings || []), ...(res.info || [])];
      const badge = res.ok
        ? (res.can_play_with_substitutions
          ? h('div', { class: 'pill warning', style: 'margin-bottom:8px;display:inline-block' }, 'VALID WITH RECOVERABLE SUBSTITUTIONS -- PLAYABLE')
          : h('div', { class: 'tag green', style: 'margin-bottom:8px;display:inline-block' }, 'VALID -- READY TO SAVE & PLAY'))
        : h('div', { class: 'pill error', style: 'margin-bottom:8px;display:inline-block' }, `INVALID -- ${res.errors.length} FATAL ERROR(S)`);
      statusBox.replaceChildren(badge, renderGroupedIssues(h, allIssues));
      saveBtn.disabled = !res.ok;
      if (!fnameIn.value && res.data && res.data.title) {
        fnameIn.value = res.data.title.toLowerCase().replace(/[^a-z0-9]+/g, '_').replace(/^_|_$/g, '') + '.json';
      }
    } catch (e) {
      statusBox.replaceChildren(h('div', { class: 'pill error' }, e.message));
      saveBtn.disabled = true;
    }
  };

  saveBtn.addEventListener('click', async () => {
    if (!lastValid || !lastValid.ok) return;
    try {
      const out = await api('story/import/save', {
        raw: rawArea.value,
        filename: fnameIn.value.trim() || 'imported_story.json',
        overwrite: overwriteChk.checked,
      });
      closeModal(m);
      toast(`Imported and saved ${out.path}`);
      location.hash = '#/story/' + ctx.enc(out.path);
      route(true);
    } catch (e) {
      toast(e.message, 'error');
    }
  });

  const body = h('div', { class: 'stack' },
    h('div', { class: 'bar' },
      h('label', {}, 'Choose external JSON: ', fileInput),
      h('button', { onclick: runValidate }, 'Validate JSON')),
    rawArea,
    statusBox,
    h('div', { class: 'bar', style: 'margin-top:8px' },
      h('label', {}, 'Save as (inside stories/): ', fnameIn),
      h('label', { class: 'check' }, overwriteChk, 'Overwrite if filename exists')));

  const m = modal('Import & Validate Custom Story', body, [
    h('button', { onclick: () => closeModal(m) }, 'Close'),
    h('button', { onclick: runValidate }, 'Re-Validate'),
    saveBtn,
  ], true);
}

async function openPromptModal(ctx) {
  const { h, api, modal, closeModal, toast } = ctx;
  const cat = await getCatalog(api, true);
  const state = {
    include_all: true,
    sources: new Set(),
    groups: new Set(),
    arena_groups: new Set(),
    match_types: new Set(),
    wrestler_ids: new Set(),
    wrestler_attires: {},
    search: '',
  };

  const outArea = h('textarea', { rows: 16, class: 'mono', readonly: true, style: 'width:100%;font-size:12px' });
  const statsLine = h('div', { class: 'hint' }, 'Scanning installed game content…');
  const filterWrap = h('div', { class: 'prompt-filters', hidden: true });

  const makeCheckGrid = (items, set, labelFn) => h('div', { class: 'check-grid' }, items.map((item) => {
    const val = typeof item === 'string' ? item : item.id;
    const lbl = labelFn ? labelFn(item) : (typeof item === 'string' ? item : `${item.id} (${item.label})`);
    const cb = h('input', { type: 'checkbox', onchange: () => { if (cb.checked) set.add(val); else set.delete(val); } });
    return h('label', { class: 'check' }, cb, lbl);
  }));

  const wrestlerList = h('div', { class: 'wrestler-picker-list' });
  const drawWrestlerPicker = () => {
    const q = state.search.trim().toLowerCase();
    const shown = cat.wrestlers.filter((w) => !q || w.name.toLowerCase().includes(q) || w.sid.toLowerCase().includes(q) || w.source_game.toLowerCase().includes(q)).slice(0, 60);
    wrestlerList.replaceChildren(...shown.map((w) => {
      const cb = h('input', {
        type: 'checkbox', checked: state.wrestler_ids.has(w.sid),
        onchange: () => { if (cb.checked) state.wrestler_ids.add(w.sid); else state.wrestler_ids.delete(w.sid); },
      });
      const attBtns = [1, 2, 3, 4].map((num) => {
        const active = !state.wrestler_attires[w.sid] || state.wrestler_attires[w.sid].includes(num);
        const btn = h('button', {
          type: 'button', class: 'mini-att' + (active ? ' on' : ''),
          onclick: () => {
            if (!state.wrestler_attires[w.sid]) state.wrestler_attires[w.sid] = [1, 2, 3, 4];
            const arr = state.wrestler_attires[w.sid];
            const idx = arr.indexOf(num);
            if (idx >= 0 && arr.length > 1) arr.splice(idx, 1);
            else if (idx < 0) arr.push(num);
            arr.sort();
            btn.classList.toggle('on', arr.includes(num));
          },
        }, `#${num}`);
        return btn;
      });
      return h('div', { class: 'wrestler-pick-row' },
        h('label', { class: 'check', style: 'flex:1' }, cb, h('span', { class: 'mono' }, w.sid), h('span', { class: 'muted' }, ` — ${w.name} (${w.source_game})`)),
        h('span', { class: 'att-group' }, attBtns));
    }));
  };
  drawWrestlerPicker();

  filterWrap.append(
    h('details', { open: true }, h('summary', {}, `Source Games / Packs / Mods (${cat.sources.length})`), makeCheckGrid(cat.sources, state.sources)),
    h('details', {}, h('summary', {}, `Roster Groups (${cat.groups.length})`), makeCheckGrid(cat.groups, state.groups)),
    h('details', {}, h('summary', {}, `Arena Categories (${cat.arena_groups.length})`), makeCheckGrid(cat.arena_groups, state.arena_groups)),
    h('details', {}, h('summary', {}, `Match Modes (${cat.match_modes.length})`), makeCheckGrid(cat.match_modes, state.match_types)),
    h('details', {}, h('summary', {}, `Individual Wrestlers & Attires (${cat.wrestlers.length} installed)`),
      h('input', { type: 'search', placeholder: 'Filter wrestlers by name, ID, or source game…', style: 'width:100%;margin:6px 0', oninput: (e) => { state.search = e.target.value; drawWrestlerPicker(); } }),
      wrestlerList));

  const includeAllCb = h('input', {
    type: 'checkbox', checked: true,
    onchange: () => {
      state.include_all = includeAllCb.checked;
      filterWrap.hidden = state.include_all;
    },
  });

  const generate = async () => {
    statsLine.textContent = 'Generating prompt from live installed catalog…';
    try {
      const res = await api('story/prompt', {
        filters: {
          include_all: state.include_all,
          sources: [...state.sources],
          groups: [...state.groups],
          arena_groups: [...state.arena_groups],
          match_types: [...state.match_types],
          wrestler_ids: [...state.wrestler_ids],
          wrestler_attires: state.wrestler_attires,
        },
      });
      outArea.value = res.prompt;
      const st = res.stats;
      statsLine.textContent = `Included: ${st.wrestlers} wrestlers (${st.attires} attires), ${st.arenas} arenas, ${st.match_modes} match modes — ${st.lines} lines (${st.chars.toLocaleString()} chars).`;
    } catch (e) {
      toast(e.message, 'error');
    }
  };

  const body = h('div', { class: 'stack' },
    h('p', { class: 'hint' }, `Scanned ${cat.counts.wrestlers} wrestlers (${cat.counts.attires} attires), ${cat.counts.groups} groups, ${cat.counts.arenas} arenas, and ${cat.counts.match_modes} match modes from this game installation.`),
    h('div', { class: 'bar' },
      h('label', { class: 'check' }, includeAllCb, 'Include ALL installed wrestlers, attires, groups, arenas, and match modes (default)'),
      h('button', { class: 'primary', onclick: generate }, 'Regenerate Prompt')),
    filterWrap,
    statsLine,
    outArea);

  const m = modal('Generate AI Story Prompt', body, [
    h('button', { onclick: () => closeModal(m) }, 'Close'),
    h('button', {
      onclick: () => {
        const blob = new Blob([outArea.value], { type: 'text/markdown;charset=utf-8' });
        const a = document.createElement('a');
        a.href = URL.createObjectURL(blob);
        a.download = 'UltimateNoMercy_AI_Story_Prompt.md';
        a.click();
        setTimeout(() => URL.revokeObjectURL(a.href), 1500);
      },
    }, 'Download .md'),
    h('button', {
      class: 'primary',
      onclick: async () => {
        try {
          await navigator.clipboard.writeText(outArea.value);
          toast('Copied AI Story Prompt to clipboard');
        } catch (e) {
          outArea.select();
          document.execCommand('copy');
          toast('Copied AI Story Prompt');
        }
      },
    }, 'Copy Prompt'),
  ], true);
  await generate();
}

function buildSceneEditor(h, node, schema, touch, datalistId) {
  const wrap = h('div', { class: 'stack' });
  const getSteps = () => {
    if (Array.isArray(node.scene)) return node.scene;
    if (node.scene && typeof node.scene === 'object' && Array.isArray(node.scene.steps)) return node.scene.steps;
    return null;
  };
  const ensureSteps = () => {
    if (!Array.isArray(node.scene)) {
      if (node.scene && typeof node.scene === 'object') {
        const head = {};
        if (node.scene.place) head.place = node.scene.place;
        if (node.scene.cast) head.cast = node.scene.cast;
        if (node.scene.camera !== undefined) head.camera = node.scene.camera;
        node.scene = Object.keys(head).length ? [head, ...(node.scene.steps || [])] : (node.scene.steps || []);
      } else {
        node.scene = [];
      }
    }
    return node.scene;
  };

  const draw = () => {
    const steps = getSteps();
    if (!steps || !steps.length) {
      wrap.replaceChildren(
        h('p', { class: 'hint' }, 'No 3D pre-match cutscene yet.'),
        h('div', { class: 'bar' },
          h('button', { onclick: () => { ensureSteps().push({ place: 'ring', cast: [{ who: 'player', at: 1, do: 'stand' }], camera: 'wide' }); touch(); draw(); } }, '+ Add Ring Scene'),
          h('button', { onclick: () => { ensureSteps().push({ place: 'hall', cast: [{ who: 'player', at: 1, do: 'stand' }], camera: 'wide' }); touch(); draw(); } }, '+ Add Backstage Scene'),
          h('button', { onclick: () => { ensureSteps().push({ place: 'stage', cast: [{ who: 'player', at: 1, do: 'stand' }], camera: 'wide' }); touch(); draw(); } }, '+ Add Stage Scene')));
      return;
    }

    const rows = steps.map((st, idx) => {
      const card = h('div', { class: 'step-card' });
      const kind = st.place !== undefined ? 'place'
        : st.tron !== undefined ? 'tron'
        : st.commentary !== undefined ? 'commentary'
        : st.ask !== undefined ? 'ask'
        : st.say !== undefined ? 'say'
        : st.narrate !== undefined ? 'narrate'
        : st.music !== undefined ? 'music'
        : st.wait !== undefined ? 'wait'
        : st.who !== undefined ? 'action'
        : 'raw';

      const hdr = h('div', { class: 'step-head' },
        h('strong', {}, `#${idx + 1} ${kind.toUpperCase()}`),
        h('div', { class: 'bar' },
          h('button', { class: 'quiet', disabled: idx === 0, onclick: () => { [steps[idx - 1], steps[idx]] = [steps[idx], steps[idx - 1]]; touch(); draw(); } }, '↑'),
          h('button', { class: 'quiet', disabled: idx === steps.length - 1, onclick: () => { [steps[idx + 1], steps[idx]] = [steps[idx], steps[idx + 1]]; touch(); draw(); } }, '↓'),
          h('button', { class: 'quiet danger', onclick: () => { steps.splice(idx, 1); if (!steps.length) delete node.scene; touch(); draw(); } }, 'Remove')));
      card.append(hdr);

      if (kind === 'place') {
        const cast = Array.isArray(st.cast) ? st.cast : (st.cast = []);
        const castRows = cast.map((c, ci) => {
          const obj = (c && typeof c === 'object' && 'who' in c) ? c : { who: c, at: ci + 1, do: 'stand' };
          cast[ci] = obj;
          const sp = parseSlotEntry(obj.who);
          return h('div', { class: 'bar', style: 'margin-top:4px' },
            h('input', { type: 'text', list: datalistId, value: sp.who, placeholder: 'wrestler / role', style: 'width:170px', oninput: (e) => { obj.who = formatSlotEntry(e.target.value, sp.attire, ''); touch(); } }),
            h('select', { onchange: (e) => { obj.who = formatSlotEntry(parseSlotEntry(obj.who).who, Number(e.target.value), ''); touch(); } },
              [0, 1, 2, 3, 4].map((a) => h('option', { value: a, selected: sp.attire === a }, a ? `Attire ${a}` : 'Default Attire'))),
            h('input', { type: 'number', min: 1, max: 10, value: obj.at || ci + 1, style: 'width:58px', title: 'Spot (1-10)', oninput: (e) => { obj.at = Number(e.target.value) || 1; touch(); } }),
            h('select', { onchange: (e) => { obj.do = e.target.value; touch(); } },
              (schema.story_anims || ['stand', 'mic', 'talk']).map((a) => h('option', { value: a, selected: (obj.do || 'stand') === a }, a))),
            h('button', { class: 'quiet danger', onclick: () => { cast.splice(ci, 1); touch(); draw(); } }, '×'));
        });
        card.append(
          h('div', { class: 'bar' },
            h('label', {}, 'Place ', h('select', { onchange: (e) => { st.place = e.target.value; touch(); } },
              (schema.story_places || ['ring', 'stage', 'hall']).map((p) => h('option', { value: p, selected: st.place === p }, p)))),
            h('label', {}, 'Camera ', h('select', { onchange: (e) => { st.camera = e.target.value === 'auto' ? true : e.target.value; touch(); } },
              ['auto', 'wide', 'two', 'close'].map((c) => h('option', { value: c, selected: (st.camera === true ? 'auto' : st.camera) === c }, c)))),
            h('button', { disabled: cast.length >= 4, onclick: () => { cast.push({ who: 'rival', at: cast.length + 1, do: 'stand' }); touch(); draw(); } }, '+ Cast Actor')),
          ...castRows);
      } else if (kind === 'tron') {
        const whoStr = typeof st.tron === 'string' ? st.tron : (st.tron && st.tron.who ? st.tron.who : JSON.stringify(st.tron));
        card.append(h('div', { class: 'form' },
          h('label', {}, 'Caller (Wrestler/Role)', h('input', { type: 'text', list: datalistId, value: whoStr, oninput: (e) => { st.tron = e.target.value.trim(); touch(); } })),
          h('label', {}, 'Presentation Mode', h('select', { onchange: (e) => { st.tron_mode = e.target.value; touch(); } },
            (schema.story_tron_modes || ['live', 'stage', 'video']).map((m) => h('option', { value: m, selected: (st.tron_mode || 'live') === m },
              m === 'live' ? 'live (Titantron, stage fallback if none)' : m === 'stage' ? 'stage (Physical Stage Callout)' : 'video (Entrance Video)')))),
          h('label', { class: 'two' }, 'Dialogue (max 3 lines, 48 chars/line)', h('textarea', { rows: 2, value: Array.isArray(st.say) ? st.say.join('\n---\n') : String(st.say || ''), oninput: (e) => { st.say = e.target.value; touch(); } }))));
      } else if (kind === 'say') {
        card.append(h('div', { class: 'form' },
          h('label', {}, 'Speaker', h('input', { type: 'text', list: datalistId, value: typeof st.who === 'string' ? st.who : '', oninput: (e) => { st.who = e.target.value.trim(); touch(); } })),
          h('label', {}, 'Anim', h('select', { onchange: (e) => { if (e.target.value) st.do = e.target.value; else delete st.do; touch(); } },
            [['', '(auto mic/talk)']].concat((schema.story_anims || []).map((a) => [a, a])).map(([v, l]) => h('option', { value: v, selected: (st.do || '') === v }, l)))),
          h('label', { class: 'two' }, 'Dialogue (max 3 lines, 48 chars/line)', h('textarea', { rows: 2, value: Array.isArray(st.say) ? st.say.join('\n') : String(st.say || ''), oninput: (e) => { st.say = e.target.value; touch(); } }))));
      } else if (kind === 'ask') {
        const opts = Array.isArray(st.options) ? st.options : (st.options = ['Yes', 'No']);
        card.append(h('div', { class: 'form' },
          h('label', {}, 'Speaker', h('input', { type: 'text', list: datalistId, value: typeof st.who === 'string' ? st.who : '', oninput: (e) => { st.who = e.target.value.trim(); touch(); } })),
          h('label', {}, 'Store Choice In Var', h('input', { type: 'text', value: st.store || '', placeholder: 'optional var name', oninput: (e) => { if (e.target.value.trim()) st.store = e.target.value.trim(); else delete st.store; touch(); } })),
          h('label', { class: 'two' }, 'Question', h('input', { type: 'text', value: st.ask || '', oninput: (e) => { st.ask = e.target.value; touch(); } })),
          h('label', { class: 'two' }, 'Options (one per line, 2-4 options, max 28 chars)', h('textarea', { rows: 3, value: opts.join('\n'), oninput: (e) => { st.options = e.target.value.split('\n').map((x) => x.trim()).filter(Boolean).slice(0, 4); touch(); } }))));
      } else if (kind === 'commentary') {
        card.append(h('div', { class: 'form' },
          h('label', {}, 'Announcer (Ring only)', h('select', { onchange: (e) => { st.commentary = e.target.value; touch(); } },
            ['jr', 'king'].map((a) => h('option', { value: a, selected: st.commentary === a }, a.toUpperCase())))),
          h('label', { class: 'two' }, 'Line', h('input', { type: 'text', value: String(st.say || ''), oninput: (e) => { st.say = e.target.value; touch(); } }))));
      } else if (kind === 'action') {
        card.append(h('div', { class: 'bar' },
          h('input', { type: 'text', list: datalistId, value: typeof st.who === 'string' ? st.who : '', placeholder: 'wrestler / role', oninput: (e) => { st.who = e.target.value.trim(); touch(); } }),
          h('select', { onchange: (e) => { st.do = e.target.value; touch(); } },
            (schema.story_anims || ['stand']).map((a) => h('option', { value: a, selected: (st.do || 'stand') === a }, a)))));
      } else if (kind === 'narrate') {
        card.append(h('textarea', { rows: 2, style: 'width:100%', value: Array.isArray(st.narrate) ? st.narrate.join('\n') : String(st.narrate || ''), oninput: (e) => { st.narrate = e.target.value; touch(); } }));
      } else {
        card.append(h('textarea', {
          rows: 2, class: 'mono', style: 'width:100%;font-size:12px', value: JSON.stringify(st),
          onchange: (e) => { try { steps[idx] = JSON.parse(e.target.value); touch(); draw(); } catch (err) { /* live validation catches */ } },
        }));
      }
      return card;
    });

    wrap.replaceChildren(
      ...rows,
      h('div', { class: 'bar', style: 'margin-top:6px' },
        h('button', { onclick: () => { steps.push({ who: 'player', say: 'Let\'s settle this in the ring!' }); touch(); draw(); } }, '+ Dialogue'),
        h('button', { onclick: () => { steps.push({ tron: 'rival', tron_mode: 'live', say: 'Not so fast, {player}!' }); touch(); draw(); } }, '+ Titantron / Stage Callout'),
        h('button', { onclick: () => { steps.push({ who: 'rival', ask: 'Do you accept?', options: ['Bring it on!', 'Walk away'] }); touch(); draw(); } }, '+ Choice'),
        h('button', { onclick: () => { steps.push({ commentary: 'jr', say: 'Business is about to pick up!' }); touch(); draw(); } }, '+ Commentary'),
        h('button', { onclick: () => { steps.push({ place: 'hall', cast: [{ who: 'player', at: 1, do: 'stand' }], camera: 'wide' }); touch(); draw(); } }, '+ Change Place'),
        h('button', { onclick: () => { steps.push({ who: 'player', do: 'taunt 1' }); touch(); draw(); } }, '+ Action / Taunt')));
  };
  draw();
  return wrap;
}

function buildNodeEditor(ctx, d, nodeId, catalog, touch, redrawAll) {
  const { h, getSchema } = ctx;
  const schema = getSchema();
  const node = d.nodes[nodeId];
  if (!node || typeof node !== 'object') return h('div', { class: 'empty' }, 'Select a match node to edit.');
  if (!node.match || typeof node.match !== 'object') node.match = { type: 'single', slots: ['player', 'rival'] };
  const m = node.match;
  const mType = m.type || 'single';
  const meta = (schema.story_match_meta || {})[mType] || { min_slots: 2, max_slots: 32, fixed: false, backstage: true, runins: 0 };
  const validRules = (schema.story_match_rules || {})[mType] || ['normal'];
  const allNodeIds = Object.keys(d.nodes || {});
  const arenaList = catalog.arenas || [];
  const curArenaObj = arenaList.find((a) => a.key.toLowerCase() === String(m.arena || 'raw is war').toLowerCase() || a.sid.toLowerCase() === String(m.arena || '').toLowerCase());

  const container = h('div', { class: 'stack' });

  // Node header & basic info
  const renameIn = h('input', { type: 'text', value: nodeId, class: 'mono', style: 'width:160px' });
  container.append(
    h('div', { class: 'bar' },
      h('strong', { style: 'font-size:18px' }, `Node: ${nodeId}`),
      h('span', { class: 'grow' }),
      renameIn,
      h('button', {
        onclick: () => {
          const nn = renameIn.value.trim();
          if (!nn || nn === nodeId || nn in d.nodes) return;
          const nextNodes = {};
          for (const k of Object.keys(d.nodes)) nextNodes[k === nodeId ? nn : k] = d.nodes[k];
          d.nodes = nextNodes;
          if (d.start === nodeId) d.start = nn;
          for (const nd of Object.values(d.nodes)) {
            if (Array.isArray(nd.branches)) for (const b of nd.branches) if (b && b.next === nodeId) b.next = nn;
          }
          touch();
          redrawAll(nn);
        },
      }, 'Rename'),
      h('button', {
        onclick: () => {
          let base = nodeId + '_copy', k = 1;
          while (base in d.nodes) base = `${nodeId}_copy_${++k}`;
          d.nodes[base] = ctx.clone(node);
          touch();
          redrawAll(base);
        },
      }, 'Duplicate'),
      h('button', {
        class: 'danger', disabled: allNodeIds.length <= 1,
        onclick: () => {
          delete d.nodes[nodeId];
          const remaining = Object.keys(d.nodes);
          if (d.start === nodeId) d.start = remaining[0];
          touch();
          redrawAll(remaining[0]);
        },
      }, 'Delete Node')));

  container.append(h('div', { class: 'form' },
    h('label', {}, 'Chapter Heading', h('input', { type: 'text', value: node.chapter || '', placeholder: 'CHAPTER 1', oninput: (e) => { if (e.target.value) node.chapter = e.target.value; else delete node.chapter; touch(); } })),
    h('label', {}, 'Retries Allowed (0-15)', h('input', { type: 'number', min: 0, max: 15, value: node.retries ?? 0, oninput: (e) => { const v = Number(e.target.value); if (v > 0) node.retries = Math.min(15, v); else delete node.retries; touch(); } })),
    h('label', { class: 'two' }, 'Requirement / Objective Text', h('input', { type: 'text', value: node.requirement || '', placeholder: 'Defeat {rival} to advance!', oninput: (e) => { if (e.target.value) node.requirement = e.target.value; else delete node.requirement; touch(); } }))));

  // Show Opening section
  const soEnabled = Boolean(node.show_opening && (node.show_opening === true || node.show_opening.enabled !== false));
  const soObj = (node.show_opening && typeof node.show_opening === 'object') ? node.show_opening : {};
  const soCb = h('input', {
    type: 'checkbox', checked: soEnabled,
    onchange: () => {
      if (soCb.checked) {
        node.show_opening = { when: 'scene', show_name: d.title || 'RAW IS WAR', subtitle: node.chapter || '', theme: 'raw', ppv: false };
      } else {
        delete node.show_opening;
      }
      touch();
      redrawAll(nodeId);
    },
  });
  const soBox = h('fieldset', {}, h('legend', {}, 'Show Opening (Pyro & Broadcast Intro)'),
    h('label', { class: 'check' }, soCb, 'Play Show Opening sequence on this node'));
  if (soEnabled) {
    if (node.show_opening === true) node.show_opening = { when: 'scene', show_name: d.title || 'RAW IS WAR', subtitle: node.chapter || '', theme: 'raw', ppv: false };
    const so = node.show_opening;
    soBox.append(h('div', { class: 'form', style: 'margin-top:8px' },
      h('label', {}, 'Trigger Point', h('select', { onchange: (e) => { so.when = e.target.value; touch(); } },
        [['scene', 'Before pre-match scene (start of show)'], ['match', 'Before match entrances']].map(([v, l]) => h('option', { value: v, selected: (so.when || 'scene') === v }, l)))),
      h('label', {}, 'Theme', h('select', { onchange: (e) => { so.theme = e.target.value; touch(); } },
        (schema.story_show_themes || ['raw', 'heat', 'rumble', 'nitro', 'ppv']).map((t) => h('option', { value: t, selected: (so.theme || 'raw') === t }, t.toUpperCase())))),
      h('label', {}, 'Show Name', h('input', { type: 'text', value: so.show_name || '', oninput: (e) => { so.show_name = e.target.value; touch(); } })),
      h('label', {}, 'Subtitle', h('input', { type: 'text', value: so.subtitle || '', oninput: (e) => { so.subtitle = e.target.value; touch(); } })),
      h('label', { class: 'check two' }, h('input', { type: 'checkbox', checked: Boolean(so.ppv), onchange: (e) => { so.ppv = e.target.checked; touch(); } }), 'Pay-Per-View pyro crescendo (6-beat + ringposts)')));
  }
  container.append(soBox);

  // Match Configuration section
  const matchFs = h('fieldset', {}, h('legend', {}, 'Match Configuration'));
  const typeSel = h('select', {
    onchange: (e) => {
      m.type = e.target.value;
      delete m.teams;
      const newMeta = (schema.story_match_meta || {})[m.type] || {};
      const newRules = (schema.story_match_rules || {})[m.type] || ['normal'];
      if (m.rules && !newRules.includes(m.rules)) m.rules = newRules[0];
      if (!newMeta.backstage && m.location && m.location !== 'ring') delete m.location;
      if (!newMeta.runins && m.runins) delete m.runins;
      if (!Array.isArray(m.slots)) m.slots = ['player', 'rival'];
      while (m.slots.length < (newMeta.min_slots || 2)) m.slots.push('-');
      if (newMeta.fixed && m.slots.length > newMeta.max_slots) m.slots = m.slots.slice(0, newMeta.max_slots);
      touch();
      redrawAll(nodeId);
    },
  }, (schema.story_match_types || ['single']).map((t) => {
    const lbl = ((schema.story_match_meta || {})[t] || {}).label || t;
    return h('option', { value: t, selected: mType === t }, `${t} — ${lbl}`);
  }));

  const rulesSel = h('select', {
    onchange: (e) => { m.rules = e.target.value; touch(); },
  }, validRules.map((r) => h('option', { value: r, selected: (m.rules || validRules[0]) === r }, r)));

  const arenaIn = h('input', {
    type: 'text', list: 'story-arenas', value: m.arena || 'raw is war', style: 'width:100%',
    oninput: (e) => { if (e.target.value.trim()) m.arena = e.target.value.trim(); else delete m.arena; touch(); },
  });
  const locSel = h('select', {
    disabled: !meta.backstage,
    onchange: (e) => { if (e.target.value === 'ring') delete m.location; else m.location = e.target.value; touch(); },
  }, (schema.story_locations || ['ring']).map((loc) => h('option', { value: loc, selected: (m.location || 'ring') === loc }, loc)));

  const titleSel = h('select', {
    onchange: (e) => { if (e.target.value) m.title = e.target.value; else delete m.title; touch(); },
  }, [['', '(Non-title match)']].concat((schema.story_belts || []).map((b) => [b, b])).map(([v, l]) => h('option', { value: v, selected: (m.title || '') === v }, l)));

  matchFs.append(
    h('div', { class: 'form' },
      h('label', {}, 'Match Type', typeSel),
      h('label', {}, 'Rules Preset', rulesSel),
      h('label', {}, 'Arena ' + (curArenaObj ? (curArenaObj.has_titantron ? '(Titantron)' : '(Stage fallback)') : ''), arenaIn),
      h('label', {}, 'Location' + (meta.backstage ? '' : ' (Ring only)'), locSel),
      h('label', {}, 'Title on the Line', titleSel)),
    h('p', { class: 'hint', style: 'margin:6px 0' },
      curArenaObj && !curArenaObj.has_titantron
        ? 'Note: This arena has no Titantron screen. Any live Titantron callout in this node automatically uses a physical Stage Callout.'
        : 'All slots support individual attires (1-4) and explicit Player/CPU assignments.'));

  // Royal Rumble / Battle Royal panel
  if (mType === 'rumble' || mType === 'battle_royal') {
    matchFs.append(h('div', { class: 'subpanel' },
      h('strong', {}, 'Royal Rumble / Battle Royal Settings'),
      h('div', { class: 'form', style: 'margin-top:6px' },
        h('label', {}, 'Entrant Order', h('select', { onchange: (e) => { m.rumble_order = e.target.value; touch(); } },
          [['fixed', 'Fixed (exact slot order)'], ['random', 'Random shuffle']].map(([v, l]) => h('option', { value: v, selected: (m.rumble_order || 'fixed') === v }, l)))),
        h('label', {}, 'Total Entrants (4-30)', h('input', { type: 'number', min: 4, max: 30, value: m.entrants || Math.max(4, (m.slots || []).length), oninput: (e) => { m.entrants = Number(e.target.value) || 10; touch(); } })),
        h('label', {}, 'Player Entry Position (1..N)', h('input', { type: 'number', min: 1, max: 30, value: m.player_entry || 1, oninput: (e) => { const v = Number(e.target.value); if (v >= 1) m.player_entry = v; else delete m.player_entry; touch(); } })),
        h('label', {}, 'Max In Ring Simultaneously (4-30)', h('input', { type: 'number', min: 4, max: 30, value: m.in_ring || 4, oninput: (e) => { m.in_ring = Number(e.target.value) || 4; touch(); } })),
        h('label', {}, 'Entry Interval (sec, 5-120)', h('input', { type: 'number', min: 5, max: 120, value: m.interval || 30, oninput: (e) => { m.interval = Number(e.target.value) || 30; touch(); } })))));
  }

  // Lumberjack count panel
  if (mType === 'lumberjack') {
    matchFs.append(h('div', { class: 'subpanel' },
      h('label', {}, 'Total Outside Lumberjacks (2-28) — slots #1-#2 are ring competitors, #3+ are authored lumberjacks: ',
        h('input', { type: 'number', min: 2, max: 28, value: m.lumberjacks || 8, style: 'width:80px', oninput: (e) => { m.lumberjacks = Number(e.target.value) || 8; touch(); } }))));
  }

  // Slots / Participants editor (handles both slots and teams seamlessly)
  const slotsBox = h('div', { class: 'subpanel' });
  const usingTeams = Array.isArray(m.teams);
  if (usingTeams) {
    slotsBox.append(
      h('div', { class: 'bar' },
        h('strong', {}, 'Teams (using teams array)'),
        h('button', {
          onclick: () => {
            const flat = [];
            for (const tm of m.teams) for (const x of tm) flat.push(x);
            delete m.teams;
            m.slots = flat;
            touch();
            redrawAll(nodeId);
          },
        }, 'Convert to Editable Slots List')),
      h('pre', { class: 'mono', style: 'font-size:12px;margin-top:6px' }, JSON.stringify(m.teams)));
  } else {
    if (!Array.isArray(m.slots)) m.slots = ['player', 'rival'];
    const slotRows = m.slots.map((raw, si) => {
      const p = parseSlotEntry(raw);
      const roleHint = mType === 'lumberjack' ? (si < 2 ? `Ring #${si + 1}` : `Lumberjack #${si - 1}`)
        : (mType === 'rumble' || mType === 'battle_royal') ? `Entry #${si + 1}`
        : `Slot #${si + 1}`;
      return h('tr', {},
        h('td', { class: 'mono' }, roleHint),
        h('td', {}, h('input', {
          type: 'text', list: 'story-ids', value: p.who, style: 'width:100%',
          oninput: (e) => { const cur = parseSlotEntry(m.slots[si]); m.slots[si] = formatSlotEntry(e.target.value, cur.attire, cur.control); touch(); },
        })),
        h('td', {}, h('select', {
          onchange: (e) => { const cur = parseSlotEntry(m.slots[si]); m.slots[si] = formatSlotEntry(cur.who, Number(e.target.value), cur.control); touch(); },
        }, [0, 1, 2, 3, 4].map((a) => h('option', { value: a, selected: p.attire === a }, a ? `Attire ${a}` : 'Default')))),
        h('td', {}, h('select', {
          onchange: (e) => { const cur = parseSlotEntry(m.slots[si]); m.slots[si] = formatSlotEntry(cur.who, cur.attire, e.target.value); touch(); },
        }, [['', 'Default'], ['player', 'Player (P1)'], ['p2', 'P2'], ['p3', 'P3'], ['p4', 'P4'], ['cpu', 'CPU']].map(([v, l]) => h('option', { value: v, selected: p.control === v }, l)))),
        h('td', {},
          h('button', { class: 'quiet', disabled: si === 0, onclick: () => { [m.slots[si - 1], m.slots[si]] = [m.slots[si], m.slots[si - 1]]; touch(); redrawAll(nodeId); } }, '↑'),
          h('button', { class: 'quiet', disabled: si === m.slots.length - 1, onclick: () => { [m.slots[si + 1], m.slots[si]] = [m.slots[si], m.slots[si + 1]]; touch(); redrawAll(nodeId); } }, '↓'),
          h('button', { class: 'quiet danger', disabled: m.slots.length <= (meta.min_slots || 2), onclick: () => { m.slots.splice(si, 1); touch(); redrawAll(nodeId); } }, '×')));
    });
    slotsBox.append(
      h('div', { class: 'bar', style: 'margin-bottom:6px' },
        h('strong', {}, `Participants / Entrants (${m.slots.length})`),
        h('span', { class: 'grow' }),
        h('button', {
          disabled: meta.fixed && m.slots.length >= meta.max_slots,
          onclick: () => { m.slots.push('the_rock'); touch(); redrawAll(nodeId); },
        }, '+ Add Participant')),
      h('table', {},
        h('thead', {}, h('tr', {}, h('th', {}, 'Position'), h('th', {}, 'Wrestler ID or Role'), h('th', {}, 'Attire'), h('th', {}, 'Control'), h('th', {}))),
        h('tbody', {}, slotRows)));
  }
  matchFs.append(slotsBox);

  // Run-Ins editor (when supported by match type)
  if (meta.runins > 0) {
    const ris = Array.isArray(m.runins) ? m.runins : [];
    const riBox = h('div', { class: 'subpanel' },
      h('div', { class: 'bar' },
        h('strong', {}, `Run-Ins (${ris.length} / ${meta.runins})`),
        h('span', { class: 'grow' }),
        h('button', {
          disabled: ris.length >= meta.runins,
          onclick: () => {
            if (!Array.isArray(m.runins)) m.runins = [];
            m.runins.push({ who: 'kane', helps: 'opponents', at: '1:00' });
            touch(); redrawAll(nodeId);
          },
        }, '+ Add Run-In')));
    for (let i = 0; i < ris.length; i++) {
      const r = ris[i];
      riBox.append(h('div', { class: 'bar', style: 'margin-top:6px' },
        h('input', { type: 'text', list: 'story-ids', value: typeof r.who === 'string' ? r.who : '', placeholder: 'wrestler / role', oninput: (e) => { r.who = e.target.value.trim(); touch(); } }),
        h('select', { onchange: (e) => { const v = Number(e.target.value); if (v) r.attire = v; else delete r.attire; touch(); } },
          [0, 1, 2, 3, 4].map((a) => h('option', { value: a, selected: (r.attire || 0) === a }, a ? `Attire ${a}` : 'Default Attire'))),
        h('select', { onchange: (e) => { r.helps = e.target.value; touch(); } },
          (mType === 'handicap' ? ['opponents'] : ['opponents', 'player']).map((s) => h('option', { value: s, selected: (r.helps || 'opponents') === s }, 'Helps ' + s))),
        h('select', { onchange: (e) => { r.at = e.target.value; touch(); } },
          (schema.story_runin_times || ['1:00']).map((tm) => h('option', { value: tm, selected: String(r.at || '1:00') === tm }, 'At ' + tm))),
        h('button', { class: 'quiet danger', onclick: () => { m.runins.splice(i, 1); if (!m.runins.length) delete m.runins; touch(); redrawAll(nodeId); } }, 'Remove')));
    }
    matchFs.append(riBox);
  }
  container.append(matchFs);

  // Pre-match 3D Scene section
  container.append(h('fieldset', {}, h('legend', {}, 'Pre-Match 3D Cutscene (Backstage / Ring / Stage / Titantron)'),
    buildSceneEditor(h, node, schema, touch, 'story-ids')));

  // Branches & Outcomes section
  if (!Array.isArray(node.branches)) node.branches = [{ if: 'win', next: 'end' }, { next: 'gameover' }];
  const brFs = h('fieldset', {}, h('legend', {}, 'Outcomes & Branches (Evaluated Top-to-Bottom)'));
  const targetOpts = [['end', 'END (Story Complete)'], ['gameover', 'GAME OVER (Retry / Quit)']].concat(allNodeIds.map((nid) => [nid, `Node: ${nid}`]));
  node.branches.forEach((b, bi) => {
    brFs.append(h('div', { class: 'step-card' },
      h('div', { class: 'bar' },
        h('strong', {}, `Branch #${bi + 1}`),
        h('input', { type: 'text', value: b.if || '', placeholder: 'Condition (e.g. win, lose, win by pinfall, or blank for fallback)', style: 'flex:1', oninput: (e) => { if (e.target.value.trim()) b.if = e.target.value; else delete b.if; touch(); } }),
        h('select', { onchange: (e) => { b.next = e.target.value; touch(); } },
          targetOpts.map(([v, l]) => h('option', { value: v, selected: (b.next || 'end') === v }, l))),
        h('button', { class: 'quiet danger', onclick: () => { node.branches.splice(bi, 1); touch(); redrawAll(nodeId); } }, '×')),
      h('div', { class: 'bar', style: 'margin-top:6px' },
        h('label', { style: 'flex:1' }, 'Set vars/roles JSON (optional) ', h('input', {
          type: 'text', class: 'mono', style: 'width:100%', value: b.set ? JSON.stringify(b.set) : '', placeholder: '{"heat": "+1"}',
          onchange: (e) => {
            const v = e.target.value.trim();
            if (!v) { delete b.set; touch(); return; }
            try { b.set = JSON.parse(v); touch(); } catch (err) { /* validator reports */ }
          },
        })))));
  });
  brFs.append(h('button', { style: 'margin-top:6px', onclick: () => { node.branches.push({ if: 'win', next: 'end' }); touch(); redrawAll(nodeId); } }, '+ Add Branch'));
  container.append(brFs);

  return container;
}

async function render(path, ctx) {
  const { api, h, enc, isObj, clone, debounce, setDirty, toast, ask, saveJson, rawJsonDialog, route, countOf, flowSvg, textField, selectField, main, getSchema } = ctx;
  const schema = getSchema();
  const [S2, catalog] = await Promise.all([api('stories'), getCatalog(api, false)]);

  const list = h('div', { class: 'list' });
  for (const s of S2.stories) {
    list.append(h('button', { class: s.path === path ? 'on' : '', onclick: () => { location.hash = '#/story/' + enc(s.path); } },
      h('span', { class: 't' }, s.title || s.menu || s.file),
      h('span', { class: 's' }, `${s.file}, ${s.nodes} match${s.nodes === 1 ? '' : 'es'}` + (s.listed ? '' : ' (hidden: test_)')),
      h('span', { class: 'tags' },
        countOf(s.issues, 'error') ? h('span', { class: 'pill error' }, countOf(s.issues, 'error') + ' errors') : h('span', { class: 'tag green' }, 'valid'),
        countOf(s.issues, 'warning') ? h('span', { class: 'pill warning' }, countOf(s.issues, 'warning') + ' warn') : null)));
  }
  if (!S2.stories.length) list.append(h('div', { class: 'empty' }, 'No stories in stories/. Click "+ New Story" or "Import Story" above.'));

  const pane = h('div', {});
  if (path) {
    let X;
    try { X = await api('story?path=' + enc(path)); } catch (e) { pane.append(h('p', {}, e.message)); X = null; }
    if (X && !isObj(X.story.data)) {
      pane.append(h('h2', {}, path), h('p', {}, 'This file ' + (X.story.error || 'is not a JSON object') + '.'),
        h('button', { class: 'primary', onclick: () => rawJsonDialog(path, path).then(() => route(true)) }, 'Edit Raw JSON'));
    } else if (X) {
      const d = clone(X.story.data);
      if (!isObj(d.nodes)) d.nodes = {};
      let selectedNode = Object.keys(d.nodes)[0] || null;
      const issuesBox = h('div', {}, renderGroupedIssues(h, X.issues));
      const flowBox = h('div', { class: 'flow' });
      const nodeTabs = h('div', { class: 'node-tabs' });
      const nodeEditorWrap = h('div', {});

      const wireFlow = (graph) => {
        if (!graph) { flowBox.replaceChildren(); return; }
        const svg = flowSvg(graph);
        svg.querySelectorAll('g.n').forEach((g, idx) => {
          const nid = graph.nodes[idx] && graph.nodes[idx].id;
          if (!nid) return;
          g.style.cursor = 'pointer';
          g.addEventListener('click', () => { selectedNode = nid; drawNodeArea(); });
        });
        flowBox.replaceChildren(svg);
      };
      wireFlow(X.graph);

      const check = debounce(async () => {
        try {
          const out = await api('validate', { kind: 'story', data: d });
          issuesBox.replaceChildren(renderGroupedIssues(h, out.issues));
          if (out.graph) wireFlow(out.graph);
        } catch (e) { /* save reports */ }
      }, 300);
      const touch = () => { setDirty('story', 'story'); check(); };

      const drawNodeArea = (focusId) => {
        if (focusId !== undefined) selectedNode = focusId;
        const nids = Object.keys(d.nodes);
        if (!selectedNode || !(selectedNode in d.nodes)) selectedNode = nids[0] || null;
        nodeTabs.replaceChildren(
          ...nids.map((nid) => h('button', {
            class: nid === selectedNode ? 'tab on' : 'tab',
            onclick: () => drawNodeArea(nid),
          }, nid)),
          h('button', {
            class: 'tab add-tab',
            onclick: () => {
              let k = nids.length + 1;
              while (`match_${k}` in d.nodes) k++;
              const nid = `match_${k}`;
              d.nodes[nid] = {
                chapter: `CHAPTER ${k}`,
                requirement: 'Win the match to continue!',
                match: { type: 'single', arena: 'raw is war', rules: 'normal', slots: ['player', 'rival'] },
                branches: [{ if: 'win', next: 'end' }, { next: 'gameover' }],
              };
              touch();
              drawNodeArea(nid);
            },
          }, '+ Add Node'));
        nodeEditorWrap.replaceChildren(selectedNode ? buildNodeEditor(ctx, d, selectedNode, catalog, touch, drawNodeArea) : h('div', { class: 'empty' }, 'Click "+ Add Node" to add your first match.'));
      };
      drawNodeArea();

      // Cast editor (unlimited roles + attire picker)
      const cast = isObj(d.cast) ? d.cast : {};
      const castTouch = () => { if (Object.keys(cast).length) d.cast = cast; else delete d.cast; touch(); };
      const castBox = h('div', {});
      const drawCast = () => {
        castBox.replaceChildren(
          h('table', {},
            h('thead', {}, h('tr', {}, h('th', {}, 'Role'), h('th', {}, 'Wrestler ID(s)'), h('th', {}, 'Attire'), h('th', {}))),
            h('tbody', {}, Object.keys(cast).map((role) => {
              const parsed = parseCastEntry(cast[role]);
              return h('tr', {},
                h('td', { class: 'mono' }, role),
                h('td', {}, h('input', {
                  type: 'text', list: 'story-ids', value: parsed.text, style: 'width:100%',
                  oninput: (e) => { const cur = parseCastEntry(cast[role]); cast[role] = formatCastEntry(e.target.value, cur.attire); castTouch(); },
                })),
                h('td', {}, h('select', {
                  disabled: parsed.isList,
                  onchange: (e) => { const cur = parseCastEntry(cast[role]); cast[role] = formatCastEntry(cur.text, Number(e.target.value)); castTouch(); },
                }, [0, 1, 2, 3, 4].map((a) => h('option', { value: a, selected: parsed.attire === a }, a ? `Attire ${a}` : 'Default')))),
                h('td', {}, h('button', { class: 'quiet danger', onclick: () => { delete cast[role]; castTouch(); drawCast(); } }, '×')));
            }))),
          h('div', { class: 'bar', style: 'margin-top:6px' }, (() => {
            const i = h('input', { type: 'text', placeholder: 'new role (e.g. rival, mentor)' });
            return [i, h('button', { onclick: () => { const n = i.value.trim(); if (n && !(n in cast)) { cast[n] = 'the_rock'; castTouch(); drawCast(); } } }, '+ Add Role')];
          })()));
      };
      drawCast();

      // Variables editor
      const vars = isObj(d.vars) ? d.vars : {};
      const varsTouch = () => { if (Object.keys(vars).length) d.vars = vars; else delete d.vars; touch(); };
      const varsBox = h('div', {});
      const drawVars = () => {
        varsBox.replaceChildren(
          Object.keys(vars).length ? h('div', { class: 'bar', style: 'flex-wrap:wrap;gap:6px' }, Object.keys(vars).map((vn) =>
            h('span', { class: 'var-chip' },
              h('span', { class: 'mono' }, vn + ' = '),
              h('input', { type: 'number', value: vars[vn], style: 'width:64px', oninput: (e) => { vars[vn] = Number(e.target.value) || 0; varsTouch(); } }),
              h('button', { class: 'quiet danger', onclick: () => { delete vars[vn]; varsTouch(); drawVars(); } }, '×'))))
            : h('p', { class: 'hint' }, 'No story variables yet.'),
          h('div', { class: 'bar', style: 'margin-top:6px' }, (() => {
            const i = h('input', { type: 'text', placeholder: 'variable name (e.g. heat)' });
            return [i, h('button', { onclick: () => { const n = i.value.trim(); if (n && !(n in vars)) { vars[n] = 0; varsTouch(); drawVars(); } } }, '+ Add Variable')];
          })()));
      };
      drawVars();

      const nodeIds = Object.keys(d.nodes);
      pane.append(
        h('div', { class: 'savebar' },
          h('h2', { style: 'flex:1' }, d.title || d.menu || path.split('/').pop()),
          h('code', {}, path),
          h('button', { onclick: () => rawJsonDialog(path, path.split('/').pop(), 'Full Story JSON.').then(() => route(true)) }, 'Raw JSON'),
          h('button', {
            class: 'danger',
            onclick: async () => {
              if (!await ask('Delete story?', `Move ${path} to backup and remove it from stories/?`, 'Delete', true)) return;
              try {
                await api('story/delete', { path });
                setDirty('story');
                toast(`Deleted ${path}`);
                location.hash = '#/stories';
                route(true);
              } catch (e) { toast(e.message, 'error'); }
            },
          }, 'Delete'),
          h('button', {
            class: 'primary',
            onclick: async () => {
              if (await saveJson(path, d, X.story.mtime, path.split('/').pop())) { setDirty('story'); route(true); }
            },
          }, 'Save Story')),
        h('div', { class: 'editor' },
          h('div', { class: 'stack' },
            h('fieldset', {}, h('legend', {}, 'Story Metadata'), h('div', { class: 'form' },
              textField(d, 'title', 'Title', { onchange: touch, two: true }),
              textField(d, 'menu', 'In-Game Menu Label (max 24 chars)', { max: schema.story_menu_max, onchange: touch, placeholder: 'Custom Story' }),
              selectField(d, 'championship', 'Championship', [['', 'world (default)']].concat((schema.story_belts || []).map((b) => [b, b])), { onchange: touch }),
              selectField(d, 'start', 'Starting Node', [['', nodeIds.length ? `first (${nodeIds[0]})` : 'first']].concat(nodeIds.map((n) => [n, n])), { onchange: touch }))),
            h('fieldset', {}, h('legend', {}, 'Cast Roles & Variables'), castBox, h('hr', { style: 'border:0;border-top:1px solid var(--line);margin:10px 0' }), varsBox),
            h('fieldset', {}, h('legend', {}, 'Story Flow Graph (Click Any Node to Edit)'), flowBox),
            h('fieldset', {}, h('legend', {}, 'Nodes & Matches'), nodeTabs, nodeEditorWrap)),
          h('div', { class: 'side' },
            h('div', { class: 'panel' },
              h('h3', { style: 'margin-bottom:8px' }, 'Live Validation'),
              issuesBox,
              h('p', { class: 'hint', style: 'margin-top:8px' }, `Installed catalog: ${catalog.counts.wrestlers} wrestlers, ${catalog.counts.arenas} arenas. Direct drop-in to stories/ is always supported.`)))),
        h('datalist', { id: 'story-ids' }, ['player', 'partner', 'champion', 'champion2', ...Object.keys(cast), ...catalog.wrestlers.map((w) => w.sid)].map((s) => h('option', { value: s }))),
        h('datalist', { id: 'story-arenas' }, catalog.arenas.map((a) => h('option', { value: a.key }, `${a.name} (${a.group}${a.has_titantron ? '' : ' - Stage fallback'})`))));
    }
  } else {
    pane.append(h('div', { class: 'empty' }, 'Pick a story on the left, click "+ New Story" to author from scratch, "Import Story" to validate an external JSON, or "Generate AI Story Prompt" to build a story with an AI.'));
  }

  main.replaceChildren(
    h('div', { class: 'head' },
      h('div', { class: 'grow' },
        h('h1', {}, 'Custom Story Creator'),
        h('p', {}, 'Author multi-branch stories (>4 wrestlers, Royal Rumble ordering, Survivor Series, attires, show intros, stage/Titantron scenes), validate external JSON, or generate an AI Story Prompt from your installed content.')),
      h('div', { class: 'bar' },
        h('button', { class: 'primary', onclick: () => openNewStoryModal(ctx) }, '+ New Story'),
        h('button', { onclick: () => openImportModal(ctx) }, 'Import & Validate Story'),
        h('button', { onclick: () => openPromptModal(ctx) }, 'Generate AI Story Prompt'))),
    h('div', { class: 'split' }, list, pane));
}

window.StoryStudio = { render };
})();
