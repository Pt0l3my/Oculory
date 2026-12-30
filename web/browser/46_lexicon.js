// ===================================================================================================================
// The Lexicon (2.3.0): Oculory's guide, a page of its own: entries by chapter, blue words that lead to other entries,
// notes the gods left in the margins. obLexicon: {chapters, entries [{id, title, chapter, text, notes}]}.
// ===================================================================================================================
const LEX = { chapters: [], entries: null, q: '' };
window.obLexicon = guard('obLexicon', a => { const d = parse(a) || {}; LEX.chapters = d.chapters || []; LEX.entries = d.entries || []; changed('all'); });
const lexOf = id => (LEX.entries || []).find(e => e.id === id);
function lexText(text) {
  const links = s => esc(s).replace(/\[\[([^\]|]+)(?:\|([^\]]+))?\]\]/g, (m, id, words) => { const e = lexOf(id); return e ? `<a class="lxl" data-go="lex:${id}" title="${esc(e.title)}">${words || id}</a>` : words || id; });
  return text.split(/\n\s*\n/).map(p => p.trim().startsWith('- ') ? `<ul>${p.trim().split('\n').map(l => `<li>${links(l.replace(/^- /, ''))}</li>`).join('')}</ul>` : `<p>${links(p)}</p>`).join('');
}
const LEX_CUBE = '<svg viewBox="0 0 40 40" aria-hidden="true"><path d="M20 3l15 8.5v17L20 37 5 28.5V11.5z" fill="#2a2115" stroke="#c9a35a" stroke-width="1.6"/><path d="M5 11.5L20 20l15-8.5M20 20v17" fill="none" stroke="#c9a35a" stroke-width="1.2"/><circle cx="12.5" cy="23.5" r="3.2" fill="none" stroke="#5fd8f0" stroke-width="1.3"/><path d="M24 25l7-4M24 29l7-4M16 9.5l4 2.3 4-2.3" stroke="#5fd8f0" stroke-width="1.2" fill="none"/></svg>';
// 2.6.0: where the thing itself is, over the article about it
const LEX_PAGES = { quests: ['tab:games', 'What is asked today, this week and out of the ordinary'], challenges: ['tab:games', 'The challenges open now'], hall: ['tab:hall', 'Open the Hall of Echoes'], moderators: ['tab:mods', 'Who moderates today'], hosts: ['tab:games', 'Today\u2019s hosts and what they have set'], curses: ['tab:mods', 'Who is cursed now, and the book of curses'], rules: ['tab:mods', 'Who is on duty today'],
  'flare-shop': ['fl:featured', 'Open the Flare market'], skytube: ['tab:skytube', 'Open SkyTube'], skybook: ['tab:skybook', 'Open SkyBook'], world: ['tab:world', 'Open World chat'] };
const lexPage = id => LEX_PAGES[id] ? `<p class="lxgo"><button data-go="${LEX_PAGES[id][0]}">${esc(LEX_PAGES[id][1])} \u2192</button></p>` : '';
function pageLexicon(r) {
  if (!LEX.entries) return `<div class="lx"><div class="lxin">${empty('The cube turns...')}</div></div>`;
  const q = lower(LEX.q), hits = q ? LEX.entries.filter(e => lower(e.title + ' ' + e.text).includes(q)) : null, e = lexOf(r.v);
  const from = e ? LEX.entries.filter(x => x.id !== e.id && x.text.includes('[[' + e.id)) : [];
  const nav = LEX.chapters.map(c => ({ c, list: LEX.entries.filter(x => x.chapter === c) })).filter(x => x.list.length);
  const main = hits ? `<h1>${plural(hits.length, 'entry', 'entries')} on \u201C${esc(LEX.q)}\u201D</h1>${hits.map(x => `<div class="lxhit"><a class="lxl" data-go="lex:${x.id}">${esc(x.title)}</a><p>${esc(x.text.replace(/\[\[([^\]|]+)(?:\|([^\]]+))?\]\]/g, (m, id, w) => w || id).slice(0, 170))}...</p></div>`).join('')}`
    : e ? `<div class="lxch">${esc(e.chapter)}</div><h1>${esc(e.title)}</h1>${lexPage(e.id)}${lexText(e.text)}${(e.notes || []).map(n => `<aside class="lxn"><p>${esc(n.text)}</p><span ${goP(n.by)}>${esc(n.by)}, in the margin</span></aside>`).join('')}
      ${from.length ? `<div class="lxsee">Named in: ${from.map(x => `<a class="lxl" data-go="lex:${x.id}">${esc(x.title)}</a>`).join(', ')}</div>` : ''}`
    : `<h1>The Lexicon</h1>${lexText((lexOf('lexicon') || { text: '' }).text)}<div class="lxgrid">${nav.map(({ c, list }) => `<div><h3>${esc(c)}</h3>${list.map(x => `<a class="lxl" data-go="lex:${x.id}">${esc(x.title)}</a>`).join('')}</div>`).join('')}</div>`;
  return `<div class="lx"><header><span class="lxlogo" data-go="lex:">${LEX_CUBE}<b>The Lexicon</b></span><form data-form="lexsearch"><input name="q" placeholder="Search every face" aria-label="Search the Lexicon" value="${esc(LEX.q)}"></form></header>
    <div class="lxwrap"><nav>${nav.map(({ c, list }) => `<h4>${esc(c)}</h4>${list.map(x => `<button class="${e && !hits && x.id === e.id ? 'on' : ''}" data-go="lex:${x.id}">${esc(x.title)}</button>`).join('')}`).join('')}</nav><main class="lxin">${main}</main></div></div>`;
}
