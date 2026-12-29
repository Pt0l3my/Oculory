// ===================================================================================================================
// 2.3.0: what people do for a living and what they have earned: the work card and the Achievements tab of a SkyBook
// page, and SkyBook's businesses (obFirms: {id, name, town, kind, owner, staff, sells}).
// ===================================================================================================================
S.firms = null; S.deeds = {};
window.obFirms = guard('obFirms', a => { S.firms = (parse(a) || {}).firms || []; changed('people'); });
window.obDeeds = guard('obDeeds', a => { const d = parse(a); if (d && 'ladders' in d) { S.deeds[lower(d.who)] = d; changed('people'); } });

const TIERS = ['Bronze', 'Silver', 'Gold', 'Aetherium'], TIER_COL = ['#b87b4b', '#aeb8c2', '#e0b23c', '#6fe0ff'];
const medal = (t, n) => `<svg class="medal" viewBox="0 0 24 24" aria-hidden="true"><path d="M7 2h4l2 6H9zM17 2h-4l-2 6h4z" fill="${t < 0 ? '#5a5f66' : '#3f6fa5'}"/><circle cx="12" cy="15" r="7.4" fill="${t < 0 ? '#43474d' : TIER_COL[t]}"/><circle cx="12" cy="15" r="5.5" fill="none" stroke="rgba(0,0,0,.28)"/>${n ? `<text x="12" y="18.2" font-size="8.5" font-weight="800" text-anchor="middle" fill="rgba(0,0,0,.62)">${n}</text>` : ''}</svg>`;
const short = n => n >= 10000 ? Math.round(n / 1000) + 'k' : Number(n || 0).toLocaleString('en-GB');

function workLine(w) { return `${esc(w.role)}${w.place ? ' at ' + esc(w.place) : w.town ? ' in ' + esc(w.town) : ''}`; }
function workCard(name, w) {
  if (!w) return '';
  const boss = w.kind === 'retainer' ? S.player : w.employer;
  return `<section class="card"><h5>Work</h5><div class="work">
    <div class="wk"><i>\uD83D\uDCBC</i><div><b${w.page ? ` data-go="firm:${encodeURIComponent(w.page)}" class="lk"` : ''}>${workLine(w)}</b>
      <small>${w.time === 'since today' ? 'Since today' : esc(w.time) + ' \u00b7 since ' + (w.atLeast ? 'before ' : '') + esc(w.since)}</small>${boss ? `<small>Works for <a ${goP(boss)} class="lk">${esc(boss)}</a></small>` : ''}${w.fortune ? `<small>Business: ${esc(w.fortune)}</small>` : ''}</div></div>
    ${(w.before || []).map(b => `<div class="wk old"><i>\u2022</i><div><b>${esc(b.role)}${b.place ? ', ' + esc(b.place) : ''}</b><small>${esc(b.time)} \u00b7 ${esc(b.from)} to ${esc(b.to)}${b.for ? ' \u00b7 for ' + esc(b.for) : ''}</small></div></div>`).join('')}
  </div></section>`;
}

// ---- businesses -----------------------------------------------------------------------------------------------------
const FIRM_KIND = { yours: 'Your business', employer: 'Business', place: 'Workplace' };
function firmsHtml() {
  if (!S.firms) return `<div class="groups">${empty('Asking around...')}</div>`;
  const q = lower(bookQuery), hit = f => !q || lower(f.name).includes(q) || lower(f.town).includes(q) || f.staff.some(s => lower(s.name).includes(q) || lower(s.role).includes(q));
  const list = S.firms.filter(hit).sort((a, b) => (b.kind === 'yours') - (a.kind === 'yours') || (b.kind === 'employer') - (a.kind === 'employer') || b.staff.length - a.staff.length || a.name.localeCompare(b.name));
  return `<div class="groups"><h2>Businesses <small>${list.length} with somebody at work: shops, inns, mills, mines and enterprises</small></h2>
    <div class="pdir">${list.map(f => `<div class="pdc" data-go="firm:${encodeURIComponent(f.id)}"><span class="firmav" style="--fh:${hash(f.name) % 360}">${esc(f.name.replace(/^The /, '')[0] || '?')}</span><div><b>${esc(f.name)}</b><span>${esc([FIRM_KIND[f.kind], f.town].filter(Boolean).join(' \u00b7 '))}</span><small>${plural(f.staff.length, 'person', 'people')}${f.sells.length ? ' \u00b7 ' + esc(f.sells.slice(0, 3).join(', ')) : ''}</small></div></div>`).join('') || empty('Nobody at work anywhere you know of yet.')}</div></div>`;
}
function firmHtml(id) {
  const f = (S.firms || []).find(x => x.id === id);
  if (!f) return `<div class="groups">${empty(S.firms ? 'That business has closed.' : 'Asking around...')}</div>`;
  const names = new Set(f.staff.map(s => lower(s.name))), offers = [...S.posts.values()].filter(p => p.type === 'trade' && names.has(lower(p.who))).reverse().slice(0, 12);
  return `<div class="prof firm"><div class="cover"><img src="${photo({ scene: ['tavern', 'vista', 'forest', 'night'][hash(f.name) % 4], seed: hash(f.name) % 50, w: 1200, h: 420 })}" alt=""></div>
    <div class="headw"><div class="head"><div class="pic"><span class="firmav big" style="--fh:${hash(f.name) % 360}">${esc(f.name.replace(/^The /, '')[0] || '?')}</span></div>
      <div class="who"><h1>${esc(f.name)}</h1><div class="role">${esc([FIRM_KIND[f.kind], f.town].filter(Boolean).join(' \u00b7 '))}${f.owner && f.kind !== 'yours' ? ` \u00b7 run by <a class="lk" ${goP(f.owner)}>${esc(f.owner)}</a>` : ''}</div><div class="fr">${plural(f.staff.length, 'person', 'people')} at work</div></div>
      ${f.kind === 'yours' && f.sever ? '<div class="btns"><small title="SeverActions, Enterprises page: Name your enterprise">Named in SeverActions</small></div>' : f.kind === 'yours' ? `<form class="btns" data-form="firmname"><input name="q" maxlength="48" aria-label="Name of your business" placeholder="Give it a name"><button class="pri">Rename</button>${f.suggest ? `<button type="button" class="sec" data-act="firmsuggest"${f.naming ? ' disabled' : ''}>${f.naming ? 'Thinking...' : 'Suggest a name'}</button>` : ''}</form>` : ''}</div></div>
    <div class="pbody"><div><section class="card"><h5>About</h5><div class="intro">${f.town ? `<div><i>\uD83D\uDCCD</i>${esc(f.town)}</div>` : ''}${f.sells.length ? `<div><i>\uD83D\uDCE6</i>Makes ${esc(f.sells.join(', '))}</div>` : ''}<div><i>\uD83D\uDD70\uFE0F</i>Longest here: ${esc(f.staff[0].name)}, ${esc(f.staff[0].time)}</div></div></section>
      <section class="card"><h5>People</h5><div class="knows">${f.staff.map(s => `<div class="kp" ${goP(s.name)}>${av(s.name, 44)}<div><b>${nt(s.name, { badge: false })}</b><small>${esc(s.role)}${f.kind !== 'place' && (s.place || s.town) ? ' \u00b7 ' + esc(s.place || s.town) : ''}</small><small>${s.time === 'since today' ? 'since today' : esc(s.time) + ' \u00b7 since ' + (s.atLeast ? 'before ' : '') + esc(s.since)}</small></div></div>`).join('')}</div></section></div>
      <div>${offers.length ? offers.map(postHtml).join('') : `<div class="card">${empty('Nothing of theirs in Trade lately.')}</div>`}</div></div></div>`;
}

// ---- achievements ---------------------------------------------------------------------------------------------------
const FIRST_OF = (d, id, step) => (d.firsts || []).includes(id + '#' + step);
function ladderHtml(d, l) {
  const top = l.done >= l.steps.length, from = l.done ? l.steps[l.done - 1] : 0, to = top ? l.steps[l.steps.length - 1] : l.steps[l.done];
  const pct = top ? 100 : Math.max(0, Math.min(100, 100 * (l.have - from) / Math.max(1, to - from)));
  return `<div class="ach${l.done ? '' : ' none'}" title="${esc(l.steps.map((s, i) => (i < l.done ? '\u2713 ' : '') + s.toLocaleString('en-GB')).join('  '))}">${medal(l.done ? l.tier : -1, l.done || '')}
    <div><b>${esc(l.name)}${FIRST_OF(d, l.id, l.done) ? '<em>first in Skyrim</em>' : ''}</b><small>${esc(l.what.replace('{n}', top ? short(l.have) : short(l.have) + ' of ' + short(to)))}</small><div class="bar"><i style="width:${pct}%;background:${TIER_COL[Math.min(3, Math.max(0, l.tier + (top ? 0 : 1)))]}"></i></div></div></div>`;
}
function deedsSum(d) { return d ? d.ladders.reduce((a, l) => a + l.done, 0) + d.secrets.filter(s => s.name).length : 0; }
function deedsCard(name, d, you) {   // on the profile's front: the best few
  if (!d || !d.on || !deedsSum(d)) return '';
  const best = d.ladders.filter(l => l.done).sort((a, b) => b.tier - a.tier || b.done - a.done).slice(0, 6);
  return `<section class="card"><h5>Achievements <small style="font-weight:400;color:#8a8d91">${deedsSum(d)}${d.place ? ' \u00b7 ' + d.place + ' of ' + d.of + ' in Skyrim' : ''}</small></h5><div class="medals">${best.map(l => `<span title="${esc(l.name + ': ' + l.what.replace('{n}', short(l.have)))}">${medal(l.tier, l.done)}<small>${esc(l.name)}</small></span>`).join('')}</div><button class="btn kall" data-go="p:${encodeURIComponent(you ? '@you' : name)}:deeds">See all</button></section>`;
}
function deedsHtml(name, d, you) {
  if (!d) return `<section class="card">${empty('Counting...')}</section>`;
  if (!d.on) return `<section class="card">${empty('Achievements are off (Oculory > World chat > Achievements).')}</section>`;
  const groups = [...new Set(d.ladders.map(l => l.group))], found = d.secrets.filter(s => s.name), hidden = d.secrets.filter(s => !s.name);
  const pct = (v, m) => `${Math.min(v, m).toFixed(2).replace(/\.?0+$/, '')} %`;
  return `<div class="deeds"><section class="card dsum"><h5>Achievements</h5><div class="stat"><div><b>${deedsSum(d)}</b><span>earned</span></div><div><b>${d.place || '\u2013'}</b><span>of ${d.of} in Skyrim</span></div><div><b>+${pct(d.points, d.bonusMax)}</b><span>Flare points, for good</span></div><div><b>+${pct(d.renown, d.renownMax)}</b><span>renown, for good</span></div>${d.streak ? `<div><b>${d.streak}</b><span>${d.streak === 1 ? 'day' : 'days in a row'}</span></div>` : ''}</div>
      <p class="dnote">Today: ${d.today.points} points, ${d.today.renown} of at most ${d.today.limit} renown from taking part. <a class="lk" data-go="lex:achievements">How this works</a></p></section>
    ${groups.map(g => `<section class="card"><h5>${esc(g)}</h5><div class="achs">${d.ladders.filter(l => l.group === g).sort((a, b) => (b.done > 0) - (a.done > 0)).map(l => ladderHtml(d, l)).join('')}</div></section>`).join('')}
    <section class="card"><h5>Secrets <small style="font-weight:400;color:#8a8d91">${found.length} of ${d.secrets.length} found</small></h5><div class="achs">${found.map(s => `<div class="ach">${medal(3, '\u2605')}<div><b>${esc(s.name)}${(d.firsts || []).includes(s.id) ? '<em>first in Skyrim</em>' : ''}</b><small>${esc(s.what)}</small></div></div>`).join('')}${hidden.map(s => `<div class="ach none">${medal(-1, '?')}<div><b>?</b><small>${esc(you ? s.hint || 'Nobody will say.' : 'Not found yet.')}</small></div></div>`).join('')}</div></section>
    <section class="card"><h5>Skyrim's most decorated</h5><div class="knows">${d.top.map(([n, k], i) => `<div class="kp" ${goP(n)}><span class="rk">${i + 1}</span>${av(n, 36)}<div><b>${nt(n, { badge: false })}</b><small>${k} achievements</small></div></div>`).join('') || empty('Nobody yet.')}</div></section></div>`;
}
