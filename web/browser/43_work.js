// ===================================================================================================================
// 2.3.0 / 2.9.3: what people do for a living and what they have earned: the work card and the Achievements tab of a
// SkyBook page, and SkyBook's fleshed-out Businesses (illustrated trade signs, lore descriptions, Share links,
// Services & Custom Orders, and Open Vacancies).
// ===================================================================================================================
S.firms = null; S.deeds = {};
window.obFirms = guard('obFirms', a => { S.firms = (parse(a) || {}).firms || []; changed('firms'); });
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

// ---- illustrated Skyrim shop signs & category emblems (2.9.3) -------------------------------------------------------
const FIRM_KIND = { yours: 'Your Enterprise', employer: 'Business', place: 'Establishment' };
const FIRM_STYLE = {
  inn:     { bg: 'linear-gradient(145deg,#8a4e1e,#42220b)', bd: '#e0a958', scene: 'tavern',
             svg: '<path d="M7 8h8v9a3 3 0 0 1-3 3h-2a3 3 0 0 1-3-3V8z" fill="#f7d07a"/><path d="M15 10h2.5a2 2 0 0 1 0 4H15" fill="none" stroke="#f7d07a" stroke-width="2"/><path d="M7 8c0-2 2-3 4-2.5C12.5 4.2 15 5.2 15 8z" fill="#fff4d6"/>' },
  forge:   { bg: 'linear-gradient(145deg,#6b2a14,#291008)', bd: '#f08a42', scene: 'night',
             svg: '<path d="M4 13h16l-2 4H7l-3-4zM8 17h8l1.5 3h-11L8 17z" fill="#d8dde4"/><path d="M9 5l6 6-1.5 1.5-6-6L9 5z" fill="#f6b36b"/><path d="M13 4l4 4-2 2-4-4 2-2z" fill="#ffb86c"/>' },
  alchemy: { bg: 'linear-gradient(145deg,#1d5c45,#0a261c)', bd: '#65db9e', scene: 'forest',
             svg: '<path d="M10 4h4v3l4.5 8.5A3 3 0 0 1 15.8 20H8.2a3 3 0 0 1-2.7-4.5L10 7V4z" fill="#65db9e" fill-opacity=".28" stroke="#8ff2be" stroke-width="1.8"/><path d="M7.8 14.5h8.4l1.2 2.2a1.5 1.5 0 0 1-1.3 2.2H7.9a1.5 1.5 0 0 1-1.3-2.2l1.2-2.2z" fill="#65db9e"/><circle cx="11" cy="11" r="1.1" fill="#d9ffea"/>' },
  market:  { bg: 'linear-gradient(145deg,#254c7a,#10233b)', bd: '#7bb5f7', scene: 'vista',
             svg: '<path d="M12 4v16M6 7h12M8 20h8" stroke="#ffd87a" stroke-width="1.8" stroke-linecap="round"/><path d="M6 7l-2.5 6h5L6 7zM18 7l-2.5 6h5L18 7z" fill="#9bc7f9" fill-opacity=".4" stroke="#cde3fc" stroke-width="1.4"/>' },
  mill:    { bg: 'linear-gradient(145deg,#3e5c2b,#1a2912)', bd: '#97cf6e', scene: 'forest',
             svg: '<path d="M12 3l6 8h-3.5l4 6H5.5l4-6H6l6-8z" fill="#97cf6e"/><rect x="10.7" y="17" width="2.6" height="4" fill="#c79b65"/>' },
  mine:    { bg: 'linear-gradient(145deg,#434857,#1c1f29)', bd: '#9fb6d8', scene: 'night',
             svg: '<path d="M5 19l9-9M10 6c3.5.5 6.5 3.5 7 7" stroke="#c8d6eb" stroke-width="2.2" stroke-linecap="round" fill="none"/><polygon points="16,4 19,7 16,10 13,7" fill="#7be0ff"/>' },
  farm:    { bg: 'linear-gradient(145deg,#6e591f,#2e240b)', bd: '#e8c460', scene: 'vista',
             svg: '<path d="M12 20V5M12 8c-3-1-4-3-4-3s3-.5 4 2M12 12c-3-1-4-3-4-3s3-.5 4 2M12 10c3-1 4-3 4-3s-3-.5-4 2M12 14c3-1 4-3 4-3s-3-.5-4 2" stroke="#f5d478" stroke-width="1.8" stroke-linecap="round" fill="none"/>' },
  court:   { bg: 'linear-gradient(145deg,#692738,#2b0e17)', bd: '#f0c46c', scene: 'vista',
             svg: '<path d="M4 16l2-9 4 4 2-6 2 6 4-4 2 9H4z" fill="#f5cb6e"/><rect x="5" y="17.5" width="14" height="2.4" rx="1" fill="#ffe6a8"/>' },
  temple:  { bg: 'linear-gradient(145deg,#5a4375,#221830)', bd: '#d8b4ff', scene: 'vista',
             svg: '<circle cx="12" cy="12" r="4.5" fill="#f7e29c"/><path d="M12 3v3M12 18v3M3 12h3M18 12h3M5.6 5.6l2.1 2.1M16.3 16.3l2.1 2.1M18.4 5.6l-2.1 2.1M7.7 16.3l-2.1 2.1" stroke="#ebd4ff" stroke-width="1.8" stroke-linecap="round"/>' },
  arcane:  { bg: 'linear-gradient(145deg,#223e7a,#0e1938)', bd: '#7ac7ff', scene: 'night',
             svg: '<path d="M3 12s3.5-6 9-6 9 6 9 6-3.5 6-9 6-9-6-9-6z" fill="#59b0ff" fill-opacity=".28" stroke="#8fd4ff" stroke-width="1.7"/><circle cx="12" cy="12" r="3" fill="#bce6ff"/>' },
  yours:   { bg: 'linear-gradient(145deg,#7d5c18,#362506)', bd: '#ffd978', scene: 'vista',
             svg: '<polygon points="12,3 14.8,8.8 21,9.6 16.4,14 17.6,20.2 12,17.2 6.4,20.2 7.6,14 3,9.6 9.2,8.8" fill="#ffd978"/>' }
};
function firmEmblem(f, big) {
  const st = FIRM_STYLE[f.category] || FIRM_STYLE.market;
  return `<span class="firmav${big ? ' big' : ''}" style="background:${st.bg};border-color:${st.bd}" title="${esc(f.tagline || FIRM_KIND[f.kind] || 'Business')}"><svg viewBox="0 0 24 24" aria-hidden="true">${st.svg}</svg></span>`;
}
function firmBannerSvg(f) {
  const cat = f.category || 'market', h = hash(f.name || 'firm');
  const pal = {
    inn:     ['#2a1409', '#5a2c12', '#c8712c', '#f7b955', '#1d0d06'],
    forge:   ['#1c0d0a', '#4a1b10', '#d45a22', '#ffad54', '#140806'],
    alchemy: ['#0a1e18', '#154434', '#2e9e6e', '#7cf0b8', '#071410'],
    market:  ['#101f36', '#1f416e', '#4f86c6', '#ffd670', '#0a1322'],
    mill:    ['#132212', '#284722', '#649944', '#b8e08a', '#0c160b'],
    mine:    ['#141822', '#293044', '#4e6794', '#7ce0ff', '#0b0e15'],
    farm:    ['#261e0b', '#544216', '#b88f2d', '#f5d478', '#171106'],
    court:   ['#240b14', '#561b2f', '#a83c54', '#f2c76e', '#16060b'],
    temple:  ['#1b1229', '#3f2b61', '#8865b8', '#f5de98', '#100a1a'],
    arcane:  ['#0b1530', '#183268', '#3c78c8', '#9cd8ff', '#070d1f'],
    yours:   ['#291c07', '#614210', '#bf8c28', '#ffe182', '#170f04']
  }[cat] || ['#101f36', '#1f416e', '#4f86c6', '#ffd670', '#0a1322'];
  const gx = 28 + (h % 44), gy = 30 + ((h >> 3) % 28);
  const stars = Array.from({ length: 18 }, (_, i) => `<circle cx="${(h * (i + 7) * 37) % 1040}" cy="${12 + ((h * (i + 3) * 19) % 120)}" r="${(i % 3 === 0 ? 1.8 : 1.1)}" fill="#fff" opacity="${(0.25 + (i % 5) * 0.12).toFixed(2)}"/>`).join('');
  return `<svg class="firm-banner" viewBox="0 0 1040 315" preserveAspectRatio="xMidYMid slice" aria-hidden="true">
    <defs>
      <linearGradient id="fb-sky" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="${pal[0]}"/><stop offset="65%" stop-color="${pal[1]}"/><stop offset="100%" stop-color="${pal[4]}"/></linearGradient>
      <radialGradient id="fb-glow" cx="${gx}%" cy="${gy}%" r="52%"><stop offset="0%" stop-color="${pal[3]}" stop-opacity=".55"/><stop offset="48%" stop-color="${pal[2]}" stop-opacity=".22"/><stop offset="100%" stop-color="${pal[0]}" stop-opacity="0"/></radialGradient>
    </defs>
    <rect width="1040" height="315" fill="url(#fb-sky)"/>
    <rect width="1040" height="315" fill="url(#fb-glow)"/>
    ${stars}
    <path d="M0 240 L120 158 L245 208 L390 128 L535 198 L680 135 L835 186 L960 142 L1040 178 L1040 315 L0 315 Z" fill="${pal[1]}" opacity=".55"/>
    <path d="M0 265 L165 205 L310 242 L475 188 L645 236 L810 194 L1040 246 L1040 315 L0 315 Z" fill="${pal[4]}" opacity=".86"/>
    <rect x="0" y="255" width="1040" height="60" fill="url(#fb-glow)" opacity=".28"/>
  </svg>`;
}

// ---- businesses -----------------------------------------------------------------------------------------------------
function firmsHtml() {
  if (!S.firms) return `<div class="groups">${empty('Asking around...')}</div>`;
  const q = lower(bookQuery), hit = f => !q || lower(f.name + ' ' + f.town + ' ' + (f.tagline || '') + ' ' + (f.desc || '')).includes(q) || f.staff.some(s => lower(s.name + ' ' + s.role).includes(q));
  const list = S.firms.filter(hit).sort((a, b) => (b.kind === 'yours') - (a.kind === 'yours') || (b.kind === 'employer') - (a.kind === 'employer') || b.staff.length - a.staff.length || a.name.localeCompare(b.name));
  return `<div class="groups">
    <div class="gh-top"><h2>Businesses &amp; Trade Houses <small>${list.length} active across Skyrim: inns, forges, apothecaries, shops, mills, mines, and Jarl courts</small></h2>
      <button class="pri" data-go="tab:jobs">\uD83D\uDCBC Open Jobs &amp; Services</button></div>
    <div class="pdir fdir">${list.map(f => `<div class="pdc fcard" data-go="firm:${encodeURIComponent(f.slug || f.id)}">
      ${firmEmblem(f, false)}
      <div class="fci">
        <div class="fct"><b>${esc(f.name)}</b>${f.tagline ? `<span class="ftag">${esc(f.tagline)}</span>` : ''}</div>
        <span>${esc([FIRM_KIND[f.kind], f.town].filter(Boolean).join(' \u00b7 '))} \u00b7 ${plural(f.staff.length, 'person', 'people')}${f.sells.length ? ' \u00b7 ' + esc(f.sells.slice(0, 3).join(', ')) : ''}</span>
        ${f.desc ? `<p class="fdesc">${esc(f.desc)}</p>` : ''}
      </div>
    </div>`).join('') || empty('Nobody at work anywhere you know of yet.')}</div></div>`;
}
function firmHtml(idOrSlug) {
  const key = lower(idOrSlug || '');
  const f = (S.firms || []).find(x => lower(x.id) === key || lower(x.slug || slug(x.name)) === key);
  if (!f) return `<div class="groups">${empty(S.firms ? 'That business could not be found.' : 'Loading business page...')}</div>`;
  const st = FIRM_STYLE[f.category] || FIRM_STYLE.market;
  const fUrl = f.url || ('http://skyrim.net/skybook/business/' + (f.slug || slug(f.name)));
  const names = new Set(f.staff.map(s => lower(s.name))), offers = [...S.posts.values()].filter(p => (p.type === 'trade' || p.type === 'guild') && names.has(lower(p.who))).reverse().slice(0, 12);
  return `<div class="prof firm">
    <div class="cover">${firmBannerSvg(f)}</div>
    <div class="headw"><div class="head">
      <div class="pic">${firmEmblem(f, true)}</div>
      <div class="who">
        <div class="fct"><h1>${esc(f.name)}</h1>${f.tagline ? `<span class="ftag big">${esc(f.tagline)}</span>` : ''}</div>
        <div class="role">${esc([FIRM_KIND[f.kind], f.town].filter(Boolean).join(' \u00b7 '))}${f.owner && f.kind !== 'yours' ? ` \u00b7 run by <a class="lk" ${goP(f.owner)}>${esc(f.owner)}</a>` : ''}${f.established ? ` \u00b7 Est. ${esc(f.established)}` : ''}</div>
        <div class="fr">${plural(f.staff.length, 'person', 'people')} at work${f.sells.length ? ' \u00b7 Trades in ' + esc(f.sells.join(', ')) : ''}</div>
      </div>
      <div class="btns">
        <button class="pri" data-go="store:${esc(f.slug || slug(f.name))}">\uD83C\uDFEA Live Store</button>
        ${shareBtnHtml(fUrl, f.name + ' | SkyBook', 'skybook')}
        <button class="sec" data-go="tab:jobs">\uD83D\uDCBC Jobs &amp; Orders</button>
        ${f.kind === 'yours' && f.sever ? '<small title="SeverActions, Enterprises page: Name your enterprise">Named in SeverActions</small>' : f.kind === 'yours' ? `<form class="btns" data-form="firmname"><input name="q" maxlength="48" aria-label="Name of your business" placeholder="Give it a name"><button class="pri">Rename</button>${f.suggest ? `<button type="button" class="sec" data-act="firmsuggest"${f.naming ? ' disabled' : ''}>${f.naming ? 'Thinking...' : 'Suggest a name'}</button>` : ''}</form>` : ''}
      </div>
    </div></div>
    <div class="pbody">
      <div>
        <section class="card"><h5>About ${esc(f.name)}</h5>
          ${f.desc ? `<p class="fabout">${esc(f.desc)}</p>` : ''}
          <div class="intro">
            ${f.town ? `<div><i>\uD83D\uDCCD</i>Located in <b>${esc(f.town)}</b></div>` : ''}
            ${f.established ? `<div><i>\uD83C\uDFDB\uFE0F</i>Established: <b>${esc(f.established)}</b>${f.estAge > 0 ? ` (${f.estAge >= 1000 ? 'ancient' : f.estAge + ' years'})` : ''}</div>` : ''}
            ${f.tagline ? `<div><i>\uD83C\uDFF7\uFE0F</i>Trade: <b>${esc(f.tagline)}</b></div>` : ''}
            ${f.sells.length ? `<div><i>\uD83D\uDCE6</i>Produces &amp; deals: <b>${esc(f.sells.join(', '))}</b></div>` : ''}
            ${f.staff.length ? `<div><i>\uD83D\uDD70\uFE0F</i>Longest serving: <a class="lk" ${goP(f.staff[0].name)}>${esc(f.staff[0].name)}</a> (${esc(f.staff[0].time)})</div>` : ''}
            <div><i>\uD83D\uDD17</i>Link: <span class="furl">${esc(fUrl)}</span></div>
          </div>
        </section>
        <section class="card"><h5>People at Work <small>${f.staff.length}</small></h5>
          <div class="knows">${f.staff.map(s => `<div class="kp" ${goP(s.name)}>${av(s.name, 44)}<div><b>${nt(s.name, { badge: false })}${s.owner ? ' <span class="fown">Owner</span>' : ''}</b><small>${esc(s.role)}${f.kind !== 'place' && (s.place || s.town) ? ' \u00b7 ' + esc(s.place || s.town) : ''}</small><small>${s.time === 'since today' ? 'since today' : esc(s.time) + ' \u00b7 since ' + (s.atLeast ? 'before ' : '') + esc(s.since)}</small></div></div>`).join('')}</div>
        </section>
      </div>
      <div>
        ${firmStoreHtml(f)}
        ${firmJobsHtml(f)}
        ${offers.length ? offers.map(postHtml).join('') : `<div class="card">${empty('No recent Trade or Recruitment posts from this business.')}</div>`}
      </div>
    </div>
  </div>`;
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
