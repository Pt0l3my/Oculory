// ===================================================================================================================
// The browser: tabs, history, the address bar, the window (moved, sized, full screen, its text size), and what it keeps
// between games (the plugin saves it: obPage). Mouse events, not pointer events: the game's web view knows these.
// ===================================================================================================================
const page = $('#page'), strip = $('#tabstrip'), urlIn = $('#url'), win = $('#win');
const SITES = {
  home: { title: 'Skyrim.net', fav: '<span class="fav" style="background:#16303f;color:#7fe0c4;font:700 12px var(--lore)">S</span>', start: { p: 'home' } },
  world: { title: 'World chat', fav: '<span class="fav" style="background:#2a2318;color:#c9a35a;font:700 12px var(--lore)">W</span>', start: { p: 'world' } },
  skybook: { title: 'SkyBook', fav: '<span class="fav" style="background:#2f5f93;color:#fff;font:800 13px var(--ui)">s</span>', start: { p: 'book', v: 'feed' } },
  skytube: { title: 'SkyTube', fav: `<span class="fav">${tubeLogo(16)}</span>`, start: { p: 'tube' } },
  flare: { title: 'Flare', fav: `<span class="fav" style="background:#2a2036">${FL_SPARK}</span>`, start: { p: 'flare', v: 'featured' } },
  lexicon: { title: 'The Lexicon', fav: `<span class="fav lxfav">${LEX_CUBE}</span>`, start: { p: 'lexicon', v: '' } },   // 2.3.0
  mods: { title: 'The moderators', fav: '<span class="fav" style="background:#2b1f38;color:#d79bff">' + OcCurse.icon + '</span>', start: { p: 'mods' } },   // 2.4.0
  cases: { title: 'Resolution Center', fav: '<span class="fav" style="background:#382616;color:#f6c36b;font:700 13px var(--lore)">\u2696</span>', start: { p: 'cases', id: 0 } },   // 2.9.0
  store: { title: 'Storefronts', fav: '<span class="fav" style="background:#3a2b14;color:#ffd578;font:700 12px var(--ui)">\uD83C\uDFEA</span>', start: { p: 'store', slug: '' } },   // 2.9.7
  jobs: { title: 'Jobs & Services', fav: '<span class="fav" style="background:#183623;color:#7fe38a;font:700 12px var(--ui)">\u2692</span>', start: { p: 'jobs', id: 0, svc: '' } },   // 2.9.3
  games: { title: 'Quests and challenges', fav: '<span class="fav" style="background:#33260f;color:#f0c674;font:700 13px var(--ui)">!</span>', start: { p: 'games' } },   // 2.5.0
  hall: { title: 'The Hall of Echoes', fav: '<span class="fav" style="background:#33260f;color:#f0c674;font:700 12px var(--lore)">H</span>', start: { p: 'hall', v: '' } },
  settings: { title: 'Oculory settings', fav: '<span class="fav" style="color:#c9a35a">\u2699</span>', start: { p: 'settings' } },
  about: { title: 'About Oculory', fav: '<span class="fav" style="color:#6fd6ff">\u25C9</span>', start: { p: 'about' } },
};
const SITE_OF = { home: 'home', world: 'world', book: 'skybook', tube: 'skytube', flare: 'flare', lexicon: 'lexicon', mods: 'mods', cases: 'cases', store: 'store', jobs: 'jobs', games: 'games', hall: 'hall', settings: 'settings', about: 'about' };
const slug = n => lower(n).replace(/[^a-z0-9']+/g, '-').replace(/^-|-$/g, '');
const tabs = []; let cur = null;
function urlOf(r) {
  if (r.p === 'home') return 'http://skyrim.net/';
  if (r.p === 'world') return 'http://skyrim.net/world';
  if (r.p === 'tube') return 'http://skyrim.net/skytube' + (r.v === 'song' ? '/song/' + r.id : r.v === 'music' ? '/music' : r.v === 'short' ? '/' + r.id : r.v === 'ch' ? '/@' + slug(r.who) : r.v === 'tag' ? '/tag/' + slug(r.tag) : r.v === 'search' ? '/search?' + encodeURIComponent(r.q).replace(/%20/g, '+') : r.v && r.v !== 'home' ? '/' + r.v : '');
  if (r.p === 'flare') return 'http://skyrim.net/flare' + (flOpen ? '/item/' + encodeURIComponent(flOpen) : (r.v && r.v !== 'featured' ? '/' + r.v : ''));
  if (r.p === 'mods') return 'http://skyrim.net/moderators';
  if (r.p === 'cases') return 'http://skyrim.net/cases' + (r.id ? '/' + r.id : '');
  if (r.p === 'store') return 'http://skyrim.net/store' + (r.slug ? '/' + encodeURIComponent(r.slug) : '');
  if (r.p === 'jobs') return 'http://skyrim.net/jobs' + (r.svc ? '/service/' + encodeURIComponent(r.svc) : r.id ? '/' + r.id : '');
  if (r.p === 'games') return 'http://skyrim.net/quests' + (r.key ? '/' + encodeURIComponent(r.key) : '');
  if (r.p === 'hall') return 'http://skyrim.net/hall' + (r.v ? '/h' + r.v : '');
  if (r.p === 'lexicon') return 'http://skyrim.net/lexicon' + (r.v ? '/' + r.v : '');
  if (r.p === 'book' && r.v === 'firm') {
    const f = (S.firms || []).find(x => x.id === r.id || (r.slug && (x.slug === r.slug || slug(x.name) === r.slug)));
    return 'http://skyrim.net/skybook/business/' + (f ? (f.slug || slug(f.name)) : (r.slug || slug(r.id || '')));
  }
  if (r.p === 'book' && r.v === 'firms') return 'http://skyrim.net/skybook/businesses';
  if (r.p === 'book' && r.v === 'groups') return 'http://skyrim.net/skybook/groups' + (r.focus ? '/' + encodeURIComponent(r.focus) : '');
  if (r.p === 'book' && r.v === 'group') return 'http://skyrim.net/skybook/group/' + encodeURIComponent(r.id) + (r.sec && r.sec !== 'overview' ? '/' + r.sec : '');
  if (r.p === 'book') return 'http://skyrim.net/skybook' + (r.v === 'profile' ? '/' + (isYou(r.who) ? 'me' : slug(r.who)) + (r.sec && r.sec !== 'posts' ? '/' + r.sec : '') : r.v === 'people' ? '/people' : '');
  return 'http://oculory/' + r.p;
}
function titleOf(r) {
  if (r.p === 'cases' && r.id) return 'Case #' + r.id + ' | Resolution Center';
  if (r.p === 'store') {
    if (!r.slug) return 'Storefronts & Receipts';
    const d = S.storeDetails[lower(r.slug)];
    return (d && d.title ? d.title : r.slug.replace(/^npc-/, '')) + ' | Storefront';
  }
  if (r.p === 'jobs') return r.id ? ('Job #' + r.id + ' | Oculory Jobs') : r.svc ? ('Service | Oculory Jobs') : 'Jobs & Services';
  if (r.p === 'hall' && r.v) return 'H' + r.v + ' | The Hall of Echoes';
  if (r.p === 'lexicon' && lexOf(r.v)) return lexOf(r.v).title + ' | The Lexicon';
  if (r.p === 'book' && r.v === 'firm') {
    const f = (S.firms || []).find(x => x.id === r.id || (r.slug && (x.slug === r.slug || slug(x.name) === r.slug)));
    return (f ? f.name : (r.slug || 'Business')) + ' | SkyBook';
  }
  if (r.p === 'book' && r.v === 'group') return ((S.guilds[r.id] || S.badges[r.id] || {}).label || r.id) + ' | SkyBook';
  if (r.p === 'book' && r.v === 'profile') return (isYou(r.who) ? S.player : r.who) + ' | SkyBook';
  if (r.p === 'tube' && r.v === 'short') { const s = S.shorts.find(x => x.id === r.id); if (s) return s.title + ' | SkyTube'; }
  if (r.p === 'tube' && r.v === 'song') { const s = (S.songs || []).find(x => x.id === r.id); return (s ? s.title + ' | ' : '') + 'SkyTube Music'; }
  if (r.p === 'tube' && r.v === 'music') return 'SkyTube Music';
  if (r.p === 'tube' && r.v === 'ch') return r.who + ' | SkyTube';
  return SITES[SITE_OF[r.p] || r.p].title;
}
function drawTabs() {
  strip.innerHTML = tabs.map(t => `<div class="tab ${t === cur ? 'on' : ''}" role="tab" aria-selected="${t === cur}" data-tab="${t.id}" title="${esc(titleOf(t.hist[t.hi]))}">${t.site === 'skybook' && S.notices.n ? `<span class="favn">${SITES[t.site].fav}${nBadge()}</span>` : SITES[t.site].fav}<span class="ttl">${esc(titleOf(t.hist[t.hi]))}</span>${t.site === 'home' ? '<span class="pin" title="The homepage stays open">\uD83D\uDCCC</span>' : `<button class="x" data-close="${t.id}" aria-label="Close tab">\u00D7</button>`}</div>`).join('');
  const r = cur.hist[cur.hi];
  urlIn.value = (lbOn() && LB.url) ? LB.url : urlOf(r); $('#back').disabled = cur.hi === 0; $('#fwd').disabled = cur.hi >= cur.hist.length - 1;
}
function openSite(site, route) {
  let t = tabs.find(x => x.site === site);
  if (!t) {
    t = { id: site, site, hist: [route || SITES[site].start], hi: 0, el: document.createElement('div') };
    t.el.className = 'view'; page.appendChild(t.el); tabs.push(t); t.dirty = true;
  } else if (route) { go(t, route, true); }
  focusTab(t);
  saveState();
  return t;
}
function focusTab(t) {
  closeShareMenu(); closeCtxMenu();
  if (cur && cur !== t) cur.el.classList.remove('on');
  cur = t; t.el.classList.add('on');
  if (t.dirty) paint(t);
  drawTabs();
  syncShort();
  if (typeof syncMusic === 'function') syncMusic();
}
function closeTab(id) {
  const i = tabs.findIndex(t => t.id === id); if (i < 1) return;
  const t = tabs[i]; t.el.remove(); tabs.splice(i, 1);
  if (t === cur) { cur = null; focusTab(tabs[Math.min(i, tabs.length - 1)]); } else drawTabs();
  saveState();
}
function go(t, route, noFocus) {
  closeShareMenu(); closeCtxMenu();
  wcShown = WC_LINES; bookShown = FEED_POSTS;
  t.hist = t.hist.slice(0, t.hi + 1); t.hist.push(route); t.hi++;
  if (t.hist.length > 40) { t.hist.shift(); t.hi--; }
  paint(t); if (!noFocus) drawTabs();
}
let lastWant = { who: '', at: 0 };
const noticesOpen = r => !!r && r.p === 'book' && r.v === 'profile' && isYou(r.who) && r.sec === 'notices';
function noticesSeen() {   // looked at for a moment: off the number
  if (S.seenTimer || !(S.notices.list || []).some(n => n.fresh)) return;
  S.seenTimer = setTimeout(() => {
    S.seenTimer = 0;
    if (document.hidden || !cur || !noticesOpen(cur.hist[cur.hi])) return;
    const ids = (S.notices.list || []).filter(n => n.fresh).map(n => n.n);
    ids.forEach(n => { S.noticeWas[n] = true; });
    if (ids.length) send('noticesSeen', JSON.stringify(ids));
  }, 1500);
}
function want(r) {
  if (!noticesOpen(r)) S.noticeWas = {}; else noticesSeen();   // 2.1.6; 2.7.1: only the Notifications themselves
  // what a page asks the plugin for when it opens (once for a profile, not again for each of its tabs)
  if (r.p === 'flare') { send('flare', ''); return; }
  if (r.p === 'lexicon') { if (!LEX.entries) send('lexicon', ''); return; }
  if (r.p === 'mods') { send('mods', ''); return; }
  if (r.p === 'cases') { send('cases', ''); return; }
  if (r.p === 'home') { send('games', ''); send('mods', ''); send('cases', ''); return; }   // 2.6.0 & 2.9.0: fresh each time it opens
  if (r.p === 'games' || (r.p === 'hall' && !S.games)) { send('games', ''); return; }
  if (r.p === 'jobs') { send('jobs', ''); return; }
  if (r.p === 'store') { send('store', ''); if (r.slug) send('storeDetail', r.slug); return; }
  if (r.p === 'book' && (r.v === 'firms' || r.v === 'firm')) { send('firms', ''); if (!S.jobs) send('jobs', ''); if (!S.store) send('store', ''); return; }
  if (r.p === 'book' && r.v === 'groups') { send('groups', ''); return; }
  if (r.p === 'book' && r.v === 'group') { send('guild', r.id); if (!S.jobs) send('jobs', ''); return; }
  if (r.p === 'book' && r.v === 'profile') {
    const now = Date.now();
    if (lastWant.who === r.who && now - lastWant.at < 5000) return;
    lastWant = { who: r.who, at: now };
    send('profile', isYou(r.who) ? S.player : r.who);
    if (!isYou(r.who)) send('shop', r.who);
  }
}
// 2.6.0: a page drawn again changes only what is different in it. It was thrown away and built anew at every change (a picture
// taken, a post, a reaction), its pictures with it, which the game's engine draws a moment later: the whole page blinked.
// Links with a doing of their own and offer cards (live by themselves) are kept or replaced whole, never patched.
const OWN = 'a.lexref,a.hcode,a.oclink,.oclrow,.oclcard,.ocd,.ocg';
const keyOf = n => n.nodeType !== 1 ? '' : n.dataset.root && n.matches('.ocd,.ocg') ? 'deal' + n.dataset.root : n.classList.contains('oclrow') && n.dataset.oclrow ? 'lrow:' + n.dataset.oclrow : n.classList.contains('oclcard') && n.dataset.oclink ? 'link:' + n.dataset.oclink : n.dataset.key ? 'k:' + n.dataset.key : n.dataset.post ? 'post' + n.dataset.post : n.id ? '#' + n.id : n.nodeName === 'IMG' && n.getAttribute('src') ? 'img:' + n.getAttribute('src') : '';
function patch(a, b) {
  if (a.isEqualNode(b)) return a;
  if (a.nodeType !== b.nodeType || a.nodeName !== b.nodeName) { a.replaceWith(b); return b; }
  if (a.nodeType !== 1) { if (a.nodeValue !== b.nodeValue) a.nodeValue = b.nodeValue; return a; }
  if (a.matches(OWN) || b.matches(OWN)) {
    const ka = keyOf(a), kb = keyOf(b);
    if ((ka.startsWith('deal') || ka.startsWith('link:') || ka.startsWith('lrow:')) && ka === kb) return a;
    a.replaceWith(b); return b;
  }
  for (const x of [...a.attributes]) if (!b.hasAttribute(x.name)) a.removeAttribute(x.name);
  for (const x of [...b.attributes]) if (a.getAttribute(x.name) !== x.value) a.setAttribute(x.name, x.value);
  if (a.nodeName === 'IMG') return a;   // 2.8.3: never tear down children/texture of an existing <img>
  if (/^(INPUT|TEXTAREA|SELECT)$/.test(a.nodeName)) { if (a !== document.activeElement && a.id !== 'wcIn' && a.value !== b.value) a.value = b.value; if (a.nodeName !== 'SELECT') return a; }
  const olds = [...a.childNodes], news = [...b.childNodes], used = new Set(), pair = new Map();
  const byKey = new Map(), byHtml = new Map(), put = (m, k, n) => { if (!m.has(k)) m.set(k, []); m.get(k).push(n); };
  const looks = n => n.nodeType === 1 ? n.outerHTML : n.nodeType + ':' + n.nodeValue;
  olds.forEach(o => { const k = keyOf(o); if (k) put(byKey, k, o); else put(byHtml, looks(o), o); });
  const take = (m, k) => { const l = m.get(k); return l && l.length ? l.shift() : null; };
  news.forEach(n => { const k = keyOf(n), o = k ? take(byKey, k) : take(byHtml, looks(n)); if (o) pair.set(n, o), used.add(o); });   // the same one, wherever it stands now
  let i = 0;
  news.forEach(n => {   // the rest in order: one of its kind that nothing else claims
    if (pair.has(n) || keyOf(n)) return;
    for (let j = i; j < olds.length; j++) {
      const o = olds[j];
      if (used.has(o) || keyOf(o) || o.nodeName !== n.nodeName || (o.nodeType === 1 && o.className !== n.className)) continue;
      pair.set(n, o); used.add(o); i = j + 1; return;
    }
  });
  olds.forEach(o => { if (!used.has(o)) o.remove(); });
  let at = a.firstChild;
  news.forEach(n => {
    const o = pair.get(n);
    if (!o) { a.insertBefore(n, at); return; }
    if (o === at) at = at.nextSibling; else a.insertBefore(o, at);
    patch(o, n);
  });
  return a;
}
function paint(t, keep) {
  t.dirty = false;
  const r = t.hist[t.hi];
  const sc0 = t.el.firstChild, top = keep && sc0 ? sc0.scrollTop : 0;
  const log0 = keep ? t.el.querySelector('.log') : null, stick = log0 ? log0.scrollHeight - log0.scrollTop - log0.clientHeight < 60 : true, logTop = log0 ? log0.scrollTop : 0;
  const lb0 = keep ? t.el.querySelector('.lb.on') : null;
  const html = r.p === 'home' ? pageHome() : r.p === 'tube' ? pageTube(r) : r.p === 'book' ? pageBook(r) : r.p === 'world' ? pageWorld() : r.p === 'flare' ? pageFlare(r) : r.p === 'lexicon' ? pageLexicon(r) : r.p === 'mods' ? pageMods() : r.p === 'cases' ? pageCases(r) : r.p === 'store' ? pageStore(r) : r.p === 'jobs' ? pageJobs(r) : r.p === 'games' ? pageGames() : r.p === 'hall' ? pageHall(r) : r.p === 'settings' ? pageSettings() : pageAbout();
  if (!keep) { wcShut(); closeShareMenu(); closeCtxMenu(); LB.src = ''; LB.url = ''; LB.postId = 0; LB.opts = null; }   // 2.6.6 & 2.8.4: another page: its floating pieces go
  const live = keep && sc0 && t.drawn === JSON.stringify(r), into = live ? document.createElement(t.el.nodeName) : t.el;   // 2.6.0: the same page again: patched
  t.drawn = JSON.stringify(r);
  into.innerHTML = `<div class="sc">${html}</div>${lightboxHtml()}`;
  fillDeals(into);   // 2.3.0
  if (r.p !== 'hall' && r.p !== 'games') into.querySelectorAll('.body,.cmt span,.nitem .t,.log .txw,.tpost span,.tcmt-txt,.wpost p').forEach(x => { OcHall.link(x); OcGames.link(x); OcLinks.link(x, x.closest('.post,.cmt,.wmsg,.tpost,.tcmt-body,.wpost') || x.parentNode); }); else into.querySelectorAll('.cmt span').forEach(x => { OcHall.link(x); OcLinks.link(x, x.closest('.cmt') || x.parentNode); });   // 2.5.0, 2.8.2 & 2.8.4
  if (live) { for (const x of [...into.attributes]) into.removeAttribute(x.name); for (const x of [...t.el.attributes]) into.setAttribute(x.name, x.value); patch(t.el, into); }
  const sc = t.el.firstChild;
  if (r.p === 'games' && gameAt) setTimeout(showGame, 0);
  if (keep) sc.scrollTop = top;
  if (r.p === 'world') { const log = t.el.querySelector('.log'); if (log) log.scrollTop = !keep || stick ? log.scrollHeight : logTop; }
  if (lb0 && lb0.dataset.post) {
    const p = S.posts.get(+lb0.dataset.post), idx = +(lb0.dataset.i || 0);
    if (p) openLightbox(LB.src || lb0.querySelector('img').getAttribute('src'), p.who, (KINDS[p.type] || 'Chat') + (p.cap ? ' \u00b7 \u201C' + p.cap + '\u201D' : ''), (p.pics[idx] || {}).d, p.id, { idx, file: (p.pics[idx] || {}).f || '', url: LB.url });
  } else if (lb0 && LB.src && LB.who) {
    openLightbox(LB.src, LB.who, LB.kind, LB.desc, 0, LB.opts);
  }
  $('#status').textContent = (lbOn() && LB.url) ? LB.url : urlOf(r);
  if (!keep) want(r);
  if (t === cur) { syncShort(); if (typeof syncMusic === 'function') syncMusic(); tryOpenPendingLb(); }
}
// 2.8.3: compact signature of Home's visible data so chat messages that don't change Home never trigger a redraw/flash
let homeSig = '', homeTimer = 0;
function homeFingerprint() {
  const news = S.lines.filter(l => l.type === 'news' || l.type === 'hardcore').slice(-8);
  const top = trending(8);
  const lead = top.find(p => p.pics.length);
  return [
    THEME.home, S.world ? 1 : 0, S.roster.size, S.people.length, S.shorts.length,
    S.shorts.slice(0, 8).map(s => s.id + ':' + (s.views || 0)).join(','),
    news.map(l => (l.lid || l.id || l.time) + ':' + l.text.length).join(','),
    lead ? (lead.id + ':' + lead.pics[0].f) : '',
    top.slice(0, 5).map(p => p.id + ':' + reactRow(p.id).total + ':' + (S.comments.get(p.id) || []).length).join(','),
    S.mods ? (S.mods.on + ':' + S.mods.divine + ':' + S.mods.prince + ':' + ((S.mods.motd && S.mods.motd.divine) || '').length + ':' + (S.mods.cursed || []).length) : '',
    S.games ? (S.games.on + ':' + (S.games.quests || []).map(q => (q.key || q.name) + ':' + (q.mine ? 1 : 0) + ':' + (q.over ? 1 : 0) + ':' + (q.have || 0) + ':' + (q.have2 || 0) + ':' + (q.sum || []).join('/') + ':' + (q.yours || []).join('/') + ':' + (q.top || []).slice(0, 3).map(t => t.join('=')).join(',') + ':' + (q.count || (q.done || []).length)).join(',') + ':' + (S.games.contests || []).map(c => (c.key || c.name) + ':' + (c.judging ? 1 : 0) + ':' + (c.pic || '') + ':' + (c.entries || []).length + ':' + ((c.entries || [])[0] ? (c.entries[0].who + '=' + (c.entries[0].likes || 0)) : '') + ':' + ((c.entries || []).some(e => e.you) ? 1 : 0)).join(',') + ':' + (S.games.hall || []).length) : '',
    S.you.score || 0, S.you.flare || 0, (FL.state && FL.state.points) || 0,
  ].join('|');
}
// Something the page shows changed: drawn again, keeping its scroll, an open picture and what is being typed.
function onData(d) {
  if (d.all || d.people || d.friends) $('#me').innerHTML = av(S.player, 34) + nBadge();
  tabs.forEach(t => {
    const r = t.hist[t.hi];
    // 2.6.1: the directory and the groups have nothing to do with a post or a reaction
    if (r.p === 'book' && /^(people|groups|group|firms|firm)$/.test(r.v) && !(d.all || d.people || d.profile || d.friends || d.firms || d.groups || d.jobs || d.store || d.notices || d.you)) return;
    const shows = d.all || (r.p === 'world' && (d.lines || d.reacts || d.people)) || (r.p === 'home') || (r.p === 'book') || (r.p === 'tube' && (d.shorts || d.music || d.friends)) || (r.p === 'mods' && d.mods) || (r.p === 'cases' && (d.cases || d.mods || d.people)) || (r.p === 'store' && (d.store || d.firms || d.people)) || (r.p === 'jobs' && (d.jobs || d.firms || d.people)) || ((r.p === 'games' || r.p === 'hall') && d.games) || (r.p === 'flare' && (d.flare || d.people || d.you));
    if (!shows) return;
    if (t !== cur) { t.dirty = true; return; }
    const a = document.activeElement;   // 2.6.4: World's lines come in while you write (patch leaves its box alone)
    if (a && a.closest && a.closest('#page') && (a.tagName === 'INPUT' || a.tagName === 'TEXTAREA') && a.value && a.id !== 'wcIn' && a.id !== 'wcEd') { t.later = true; return; }   // not while typing
    if (r.p === 'home') {
      const sig = homeFingerprint();
      if (!d.all && sig === homeSig) return;
      homeSig = sig;
      clearTimeout(homeTimer);
      homeTimer = setTimeout(() => { if (cur === t && cur.hist[cur.hi].p === 'home') paint(t, true); }, 120);
      return;
    }
    paint(t, true);
  });
}
function routeFrom(text) {
  const orig = text.trim().replace(/^</, '').replace(/>$/, '').replace(/^(?:https?|res):\/\//i, '').replace(/^www\./i, '');
  const s = orig.toLowerCase();
  let m;
  if (/^(skyrim\.net\/?)?$/.test(s) || s === 'home') return ['home', { p: 'home' }];
  if ((m = s.match(/^(?:skyrim\.net\/)?skytube\/song\/([a-z0-9_]+)/))) return ['skytube', { p: 'tube', v: 'song', id: m[1] }];   // 2.10.0
  if (/^(?:skyrim\.net\/)?skytube\/music\/?$/.test(s)) return ['skytube', { p: 'tube', v: 'music' }];   // 2.10.0
  if ((m = s.match(/^(?:skyrim\.net\/)?skytube\/([a-z0-9_]+)/)) && S.shorts.some(x => x.id === m[1])) return ['skytube', { p: 'tube', v: 'short', id: m[1] }];   // 2.1.0
  if ((m = s.match(/^(?:skyrim\.net\/)?skytube\/@(.+)/))) { const c = creators().find(x => slug(x.who) === m[1]); return ['skytube', c ? { p: 'tube', v: 'ch', who: c.who } : { p: 'tube' }]; }   // 2.2.1
  if ((m = s.match(/^(?:skyrim\.net\/)?skytube\/search\?(.+)/))) { let q = m[1].replace(/\+/g, ' '); try { q = decodeURIComponent(q); } catch (x) { /* as typed */ } return ['skytube', { p: 'tube', v: 'search', q }]; }
  if ((m = s.match(/^(?:skyrim\.net\/)?skytube\/tag\/(.+)/))) { const t = tubeTags().find(x => slug(x) === m[1]); return ['skytube', t ? { p: 'tube', v: 'tag', tag: t } : { p: 'tube' }]; }
  if ((m = s.match(/^(?:skyrim\.net\/)?skytube\/(trend|friends|liked)$/))) return ['skytube', { p: 'tube', v: m[1] }];
  if (/^(skyrim\.net\/)?skytube/.test(s)) return ['skytube', { p: 'tube' }];
  if ((m = orig.match(/^(?:skyrim\.net\/)?flare\/item\/([^/?#]+)\/?$/i))) { flOpen = decodeURIComponent(m[1]); return ['flare', { p: 'flare', v: 'featured' }]; }
  if ((m = s.match(/^(?:skyrim\.net\/)?flare(?:\/(\w+))?/))) { flOpen = ''; return ['flare', { p: 'flare', v: m[1] || 'featured' }]; }
  if (/^(?:skyrim\.net\/)?moderators?\/?$/.test(s)) return ['mods', { p: 'mods' }];
  if ((m = s.match(/^(?:skyrim\.net\/)?cases?(?:\/(\d+))?\/?$/))) return ['cases', { p: 'cases', id: m[1] ? +m[1] : 0 }];
  if ((m = orig.match(/^(?:skyrim\.net\/)?store(?:\/([^/?#]+))?\/?$/i))) return ['store', { p: 'store', slug: m[1] ? decodeURIComponent(m[1]) : '' }];
  if ((m = s.match(/^(?:skyrim\.net\/)?jobs?\/service\/([^/?#]+)\/?$/))) return ['jobs', { p: 'jobs', id: 0, svc: decodeURIComponent(m[1]) }];
  if ((m = s.match(/^(?:skyrim\.net\/)?jobs?(?:\/(\d+))?\/?$/))) return ['jobs', { p: 'jobs', id: m[1] ? +m[1] : 0, svc: '' }];
  if ((m = s.match(/^(?:skyrim\.net\/)?(?:quests?|challenges?|games)(?:\/([^/?#]+))?\/?$/))) { if (m[1]) gameAt = decodeURIComponent(m[1]); return ['games', { p: 'games', key: m[1] ? decodeURIComponent(m[1]) : '' }]; }
  if ((m = s.match(/^(?:skyrim\.net\/)?hall(?:\/h?(\d+))?\/?$/)) || (m = s.match(/^h(\d+)$/))) return ['hall', { p: 'hall', v: m[1] || '' }];
  if ((m = s.match(/^(?:skyrim\.net\/)?lexicon(?:\/([a-z-]+))?/))) return ['lexicon', { p: 'lexicon', v: m[1] || '' }];
  if ((m = s.match(/^(?:skyrim\.net\/)?skybook\/business\/([^/?#]+)\/?$/))) {
    const bslug = decodeURIComponent(m[1]);
    const f = (S.firms || []).find(x => lower(x.slug || slug(x.name)) === lower(bslug) || lower(x.id) === lower(bslug));
    return ['skybook', { p: 'book', v: 'firm', id: f ? f.id : '', slug: bslug }];
  }
  if (/^(?:skyrim\.net\/)?skybook\/businesses\/?$/.test(s)) return ['skybook', { p: 'book', v: 'firms' }];
  if ((m = s.match(/^(?:skyrim\.net\/)?skybook\/groups\/([^/?#]+)\/?$/))) return ['skybook', { p: 'book', v: 'groups', focus: decodeURIComponent(m[1]) }];
  if ((m = s.match(/^(?:skyrim\.net\/)?skybook\/group\/([^/]+)(?:\/(\w+))?\/?$/))) return ['skybook', { p: 'book', v: 'group', id: decodeURIComponent(m[1]), sec: m[2] || 'overview' }];
  if ((m = s.match(/^(?:skyrim\.net\/)?skybook\/post\/(\d+)(?:\/(\d+))?\/?$/))) {
    const pid = +m[1], idx = +(m[2] || 0), p = S.posts.get(pid);
    pendingLb = { kind: 'post', postId: pid, idx, at: Date.now() };
    return ['skybook', p ? { p: 'book', v: 'profile', who: isYou(p.who) ? '@you' : p.who, sec: 'posts' } : { p: 'book', v: 'feed' }];
  }
  if ((m = orig.match(/^(?:skyrim\.net\/)?skybook\/([^/]+)\/photo\/(.+)$/i))) {
    const pslug = m[1].toLowerCase();
    let pid = m[2].replace(/\/+$/, '');
    try { pid = decodeURIComponent(pid); } catch (x) {}
    const who = pslug === 'me' ? '@you' : (S.people.find(p => slug(p.name) === pslug) || {}).name;
    if (who) {
      pendingLb = { kind: 'photo', who: who === '@you' ? S.player : who, id: pid, at: Date.now() };
      return ['skybook', { p: 'book', v: 'profile', who, sec: 'posts' }];
    }
  }
  if ((m = s.match(/^(?:skyrim\.net\/)?skybook(?:\/([^/]+)(?:\/(\w+))?)?/))) {
    if (!m[1]) return ['skybook', { p: 'book', v: 'feed' }];
    if (m[1] === 'groups' || m[1] === 'people') return ['skybook', { p: 'book', v: m[1] }];
    const who = m[1] === 'me' ? '@you' : (S.people.find(p => slug(p.name) === m[1]) || {}).name;
    return who ? ['skybook', { p: 'book', v: 'profile', who, sec: m[2] || 'posts' }] : null;
  }
  if ((m = s.match(/^oculory\/(settings|about)/))) return [m[1], { p: m[1] }];
  if (/^(skyrim\.net\/)?world/.test(s)) return ['world', { p: 'world' }];
  return null;
}
let pendingLb = null;   // 2.8.4: direct SkyBook post/photo URL waiting to open in lightbox once profile/page renders
function tryOpenPendingLb() {
  if (!pendingLb || !cur || cur.site !== 'skybook') return;
  if (Date.now() - pendingLb.at > 5000) { pendingLb = null; return; }
  const req = pendingLb;
  if (req.kind === 'post') {
    const p = S.posts.get(req.postId);
    if (!p) return;
    pendingLb = null;
    if (p.pics && p.pics.length) {
      const idx = Math.min(req.idx || 0, p.pics.length - 1);
      openLightbox(pic(p.pics[idx].f), p.who, (KINDS[p.type] || 'Chat') + (p.cap ? ' \u00b7 \u201C' + p.cap + '\u201D' : ''), p.pics[idx].d, p.id, { idx, file: p.pics[idx].f });
    } else {
      const el = cur.el.querySelector(`.post[data-post="${p.id}"]`);
      if (el) {
        try { el.scrollIntoView({ block: 'center', behavior: 'smooth' }); } catch (x) { el.scrollIntoView(); }
        el.classList.remove('hl'); void el.offsetWidth; el.classList.add('hl');
        setTimeout(() => el.classList.remove('hl'), 2400);
      }
      const u = 'http://skyrim.net/skybook/post/' + p.id;
      urlIn.value = u; $('#status').textContent = u;
    }
    return;
  }
  if (req.kind === 'photo') {
    const key = lower(req.who), prof = S.profiles[key] || {}, pics = prof.pictures || S.pictures[req.who] || [];
    const want = lower(req.id);
    const match = (id, f) => (id && lower(id) === want) || (f && (lower(f) === want || lower(f).split('/').pop() === want));
    const o = pics.find(x => match(x.id, x.f));
    if (o) {
      pendingLb = null;
      openLightbox(pic(o.f), req.who, kindLabel(o.k) + (o.at ? ' \u00b7 ' + o.at : ''), o.d, 0, { id: o.id || '', file: o.f });
      return;
    }
    const wp = (prof.wall || []).find(w => w.pic && match('', w.pic));
    if (wp) {
      pendingLb = null;
      openLightbox(pic(wp.pic), wp.who || req.who, 'Upload', wp.text || '', 0, { file: wp.pic });
    }
  }
}
let sharePopEl = null;   // 2.8.4: floating Share menu across SkyBook & SkyTube
function closeShareMenu() {
  if (sharePopEl) { sharePopEl.remove(); sharePopEl = null; }
}
function openShareMenu(anchor, item) {
  const prevSame = sharePopEl && sharePopEl._anchor === anchor;
  closeShareMenu();
  if (prevSame || !item || !item.url) return;
  const pop = document.createElement('div');
  const isLight = (item.site === 'skytube' ? THEME.tube : THEME.book) === 'light';
  pop.className = 'share-pop' + (isLight ? ' light' : '');
  pop._anchor = anchor;
  pop.innerHTML = `<div class="sp-h">Share to chat</div>
    <button type="button" data-st="chat"><i>\uD83D\uDCAC</i>World chat<small>#chat</small></button>
    <button type="button" data-st="trade"><i>\u2696</i>Trade chat<small>#trade</small></button>
    <button type="button" data-st="lfm"><i>\uD83D\uDCE3</i>LFM chat<small>#lfm</small></button>
    <button type="button" data-st="guild"><i>\uD83D\uDEE1\uFE0F</i>Recruitment<small>#recruit</small></button>
    <button type="button" data-st="party"><i>\uD83D\uDEE1</i>Party chat<small>/p</small></button>
    <button type="button" data-st="faction"><i>\u2694</i>Faction chat<small>/f</small></button>
    <div class="sp-sep"></div>
    <div class="sp-h">Share to site</div>
    <button type="button" data-st="skybook"><i>\uD83D\uDCD8</i>Your SkyBook page<small>Wall</small></button>
    <button type="button" data-st="draft"><i>\u270E</i>Draft in chatbox\u2026<small>Edit</small></button>
    <div class="sp-sep"></div>
    <button type="button" data-st="copy"><i>\uD83D\uDD17</i>Copy link</button>`;
  document.body.appendChild(pop);
  const r = anchor.getBoundingClientRect(), pw = pop.offsetWidth || 224, ph = pop.offsetHeight || 280;
  let left = r.left, top = r.bottom + 6;
  if (left + pw > innerWidth - 10) left = Math.max(10, r.right - pw);
  if (top + ph > innerHeight - 10) top = Math.max(10, r.top - ph - 6);
  pop.style.left = Math.round(left) + 'px';
  pop.style.top = Math.round(top) + 'px';
  pop.addEventListener('click', ev => {
    const b = ev.target.closest('button[data-st]'); if (!b) return;
    const target = b.dataset.st;
    closeShareMenu();
    if (target === 'copy') {
      send('clip', item.url);
      try { if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(item.url); } catch (ex) {}
      note('Copied link: ' + item.url);
      return;
    }
    send('share', { target, url: item.url, title: item.title || '', site: item.site || '' });
  });
  sharePopEl = pop;
}
document.addEventListener('mousedown', e => {
  if (sharePopEl && !sharePopEl.contains(e.target) && !(e.target.closest && e.target.closest('[data-act="shareMenu"],[data-act="shortShare"]'))) closeShareMenu();
  if (ctxMenuEl && !ctxMenuEl.contains(e.target)) closeCtxMenu();
}, true);

// ---- 2.9.8: Context-sensitive right-click menu across Oculory Browser -----------------------------------------------
let ctxMenuEl = null;
function closeCtxMenu() {
  if (ctxMenuEl) { ctxMenuEl.remove(); ctxMenuEl = null; }
}
function copyText(str, label) {
  if (!str) return;
  send('clip', str);
  try { if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(str); } catch (ex) {}
  note((label || 'Copied link') + ': ' + str);
}
function ctxTargetFrom(el) {
  if (!el || !el.closest) return null;
  // 1. Direct Oculory hyperlink
  const lnk = el.closest('a.oclink[data-url],a.oclink[href]');
  if (lnk) {
    const u = lnk.dataset.url || lnk.getAttribute('href') || '';
    if (u) return { kind: 'link', label: lnk.textContent.trim().slice(0, 40) || 'Link', url: u };
  }
  // 2. Quest or Challenge card (Quests page or Home page)
  const gm = el.closest('.gm[data-key],.ask[data-key]');
  if (gm) {
    const rawKey = gm.dataset.key || '';
    const qKey = rawKey.startsWith('ask:') ? rawKey.slice(4) : rawKey;
    const nm = gm.dataset.ctxName || (gm.querySelector('h3') ? gm.querySelector('h3').textContent.trim() : 'Quest');
    const host = gm.dataset.ctxHost || '';
    if (qKey) return { kind: 'quest', key: qKey, label: nm, host, url: 'http://skyrim.net/quests/' + encodeURIComponent(qKey) };
  }
  // 3. Flare Shop item card
  const fl = el.closest('.flcard[data-id]');
  if (fl && fl.dataset.id) {
    const id = fl.dataset.id;
    const nm = fl.querySelector('.flmeta b') ? fl.querySelector('.flmeta b').textContent.trim() : id;
    return { kind: 'flare', id, label: nm + ' (Flare Shop)', url: 'http://skyrim.net/flare/item/' + encodeURIComponent(id) };
  }
  // 4. Storefront card or Receipt card
  const rcp = el.closest('.st-rcp[data-rcp-code]');
  if (rcp) {
    const code = rcp.dataset.rcpCode || '';
    const stSlug = rcp.dataset.storeSlug || '';
    const itemNm = rcp.querySelector('h4') ? rcp.querySelector('h4').textContent.trim() : code;
    return { kind: 'receipt', code, slug: stSlug, label: code + ' \u00b7 ' + itemNm, url: stSlug ? 'http://skyrim.net/store/' + encodeURIComponent(stSlug) : 'http://skyrim.net/store' };
  }
  const stCard = el.closest('.st-card[data-key^="st:"],[data-go^="store:"]');
  if (stCard) {
    const sl = stCard.dataset.key ? stCard.dataset.key.slice(3) : (stCard.dataset.go ? stCard.dataset.go.slice(6) : '');
    if (sl) {
      const nm = stCard.querySelector('h3') ? stCard.querySelector('h3').textContent.trim() : sl;
      return { kind: 'store', slug: sl, label: nm + ' (Storefront)', url: 'http://skyrim.net/store/' + encodeURIComponent(sl) };
    }
  }
  // 5. Resolution Center case card / link
  const cas = el.closest('[data-go^="case:"]');
  if (cas) {
    const cid = cas.dataset.go.slice(5);
    if (cid) return { kind: 'case', id: cid, label: 'Case #' + cid, url: 'http://skyrim.net/cases/' + cid };
  }
  // 6. SkyTube short or music track card / link
  const sg = el.closest('[data-go^="song:"]');
  if (sg) {
    const sid = sg.dataset.go.slice(5);
    const sObj = (S.songs || []).find(x => x.id === sid);
    return { kind: 'song', id: sid, label: (sObj && sObj.title) || 'SkyTube Music Track', url: 'http://skyrim.net/skytube/song/' + sid };
  }
  const sh = el.closest('[data-go^="short:"]');
  if (sh) {
    const sid = sh.dataset.go.slice(6);
    const sObj = S.shorts.find(x => x.id === sid);
    return { kind: 'short', id: sid, label: (sObj && sObj.title) || 'SkyTube Short', url: 'http://skyrim.net/skytube/' + sid };
  }
  // 7. Hall of Echoes card / link
  const hl = el.closest('[data-go^="hall:"],a.hcode');
  if (hl) {
    const hn = hl.dataset.go ? hl.dataset.go.slice(5) : (hl.textContent || '').replace(/[^0-9]/g, '');
    if (hn) return { kind: 'hall', id: hn, label: 'Hall of Echoes H' + hn, url: 'http://skyrim.net/hall/h' + hn };
  }
  // 8. Guild Hall or Business link
  const grp = el.closest('[data-go^="group:"]');
  if (grp) {
    const gid = grp.dataset.go.slice(6).split(':')[0];
    const lbl = ((S.guilds[gid] || S.badges[gid] || {}).label) || gid;
    return { kind: 'group', id: gid, label: lbl + ' (Guild Hall)', url: 'http://skyrim.net/skybook/group/' + encodeURIComponent(gid) };
  }
  const firm = el.closest('[data-go^="firm:"]');
  if (firm) {
    const fid = decodeURIComponent(firm.dataset.go.slice(5));
    const f = (S.firms || []).find(x => x.id === fid || x.slug === fid || slug(x.name) === fid);
    const fs = f ? (f.slug || slug(f.name)) : slug(fid);
    return { kind: 'firm', id: fid, slug: fs, label: (f ? f.name : fid) + ' (Business)', url: 'http://skyrim.net/skybook/business/' + encodeURIComponent(fs) };
  }
  // 9. Lexicon entry
  const lx = el.closest('[data-go^="lex:"],a.lexref');
  if (lx && lx.dataset.go) {
    const lslug = lx.dataset.go.slice(4);
    const le = typeof lexOf === 'function' ? lexOf(lslug) : null;
    return { kind: 'lexicon', id: lslug, label: (le && le.title) || 'The Lexicon', url: 'http://skyrim.net/lexicon' + (lslug ? '/' + lslug : '') };
  }
  // 10. NPC / Profile avatar or name
  const whoEl = el.closest('[data-who],[data-go^="p:"],[data-go^="who:"]');
  if (whoEl) {
    let who = whoEl.dataset.who || '';
    if (!who && whoEl.dataset.go) {
      if (whoEl.dataset.go.startsWith('p:')) who = decodeURIComponent(whoEl.dataset.go.slice(2).split(':')[0]);
      else if (whoEl.dataset.go.startsWith('who:')) who = whoEl.dataset.go.slice(4);
    }
    if (who) {
      const display = isYou(who) ? S.player : who;
      const pUrl = 'http://skyrim.net/skybook/' + (isYou(who) ? 'me' : slug(display));
      return { kind: 'person', who: display, isSelf: isYou(who), label: display, url: pUrl };
    }
  }
  // 11. SkyBook Post or Photo
  const postEl = el.closest('.post[data-post],.msg[data-post]');
  if (postEl && postEl.dataset.post) {
    const pid = +postEl.dataset.post;
    const p = S.posts.get(pid);
    return { kind: 'post', id: pid, label: p ? (p.who + "'s post") : ('Post #' + pid), url: 'http://skyrim.net/skybook/post/' + pid };
  }
  const bigImg = el.closest('img[data-f],img[data-act="bigpic"]');
  if (bigImg && bigImg.dataset.f) {
    const who = bigImg.dataset.n || S.player;
    const pUrl = 'http://skyrim.net/skybook/' + (isYou(who) ? 'me' : slug(who)) + '/photo/' + encodeURIComponent(bigImg.dataset.f);
    return { kind: 'photo', file: bigImg.dataset.f, who, label: who + "'s picture", url: pUrl };
  }
  return null;
}

const ctxOwn = el => { const t = ctxTargetFrom(el); return !!t && t.kind !== 'post'; };   // something in a post with a menu of its own
function openCtxMenu(e) {
  if (!cur) return;
  // Allow native menu only inside editable text fields if user wants native cut/paste, unless holding Shift
  if (e.target && e.target.closest && e.target.closest('input,textarea') && !e.shiftKey) return;
  e.preventDefault();
  closeShareMenu();
  closeCtxMenu();

  const tgt = ctxTargetFrom(e.target);
  const r = cur.hist[cur.hi];
  const curUrl = (lbOn() && LB.url) ? LB.url : urlOf(r);
  const curTitle = titleOf(r);
  const sel = (window.getSelection && String(window.getSelection()).trim()) || '';

  const items = [];
  const addHead = txt => items.push({ head: txt });
  const addSep = () => { if (items.length && !items[items.length - 1].sep) items.push({ sep: true }); };
  const addAct = (ico, lbl, hint, fn, disabled) => items.push({ ico, lbl, hint: hint || '', fn, disabled: !!disabled });

  if (sel) {
    addAct('\uD83D\uDCCB', 'Copy selected text', '', () => copyText(sel, 'Copied text'));
    addSep();
  }

  if (tgt) {
    addHead(tgt.label);
    if (tgt.url) {
      addAct('\uD83D\uDD17', 'Copy link', '', () => copyText(tgt.url, 'Copied link'));
      addAct('\u270E', 'Draft link in chatbox', 'Chat', () => send('share', { target: 'draft', url: tgt.url, title: tgt.label, site: tgt.kind }));
      addAct('\uD83D\uDCAC', 'Share to World chat', '#chat', () => send('share', { target: 'chat', url: tgt.url, title: tgt.label, site: tgt.kind }));
      if (tgt.kind === 'store' || tgt.kind === 'receipt' || tgt.kind === 'firm' || tgt.kind === 'flare') {
        addAct('\u2696', 'Share to Trade chat', '#trade', () => send('share', { target: 'trade', url: tgt.url, title: tgt.label, site: tgt.kind }));
      } else if (tgt.kind === 'quest') {
        addAct('\uD83D\uDCE3', 'Share to LFM chat', '#lfm', () => send('share', { target: 'lfm', url: tgt.url, title: tgt.label, site: tgt.kind }));
      } else if (tgt.kind === 'group') {
        addAct('\uD83D\uDEE1\uFE0F', 'Share to Recruitment', '#recruit', () => send('share', { target: 'guild', url: tgt.url, title: tgt.label, site: tgt.kind }));
      }
      addAct('\uD83D\uDEE1', 'Share to Party chat', '/p', () => send('share', { target: 'party', url: tgt.url, title: tgt.label, site: tgt.kind }));
    }
    if (tgt.kind === 'quest') {
      addSep();
      addAct('\u2728', 'Open quest details', '', () => goTo('games:' + tgt.key));
      if (tgt.host) addAct('\uD83D\uDC51', 'View host (' + tgt.host + ')', '', () => goTo('p:' + encodeURIComponent(tgt.host)));
    } else if (tgt.kind === 'flare') {
      addSep();
      addAct('\uD83D\uDD25', 'Inspect Flare item', '', () => { flOpen = tgt.id; paint(cur, true); drawTabs(); });
    } else if (tgt.kind === 'receipt') {
      addSep();
      if (tgt.code) addAct('\uD83E\uDDFE', 'Copy receipt code (' + tgt.code + ')', '', () => copyText(tgt.code, 'Copied receipt'));
      if (tgt.slug) addAct('\uD83C\uDFEA', 'Visit Storefront', '', () => goTo('store:' + encodeURIComponent(tgt.slug)));
    } else if (tgt.kind === 'store') {
      addSep();
      addAct('\uD83C\uDFEA', 'Open Storefront', '', () => goTo('store:' + encodeURIComponent(tgt.slug)));
    } else if (tgt.kind === 'person') {
      addSep();
      addAct('\uD83D\uDC64', 'Open SkyBook profile', '', () => goTo('p:' + encodeURIComponent(tgt.who)));
      if (!tgt.isSelf) {
        addAct('\uD83D\uDCAC', 'Whisper ' + tgt.who, '/w', () => send('draft', { text: '/w ' + tgt.who + ' ' }));
        addAct('\uD83D\uDCC5', 'Schedule Meeting (now)', '', () => send('meet', { who: tgt.who, place: 'outside', when: 'now' }));
        addAct('\uD83C\uDFEA', 'Check Storefront', '', () => goTo('store:' + encodeURIComponent('npc-' + slug(tgt.who))));
        addAct('\u2696', 'Report in Resolution Center', '', () => { rcPrefill = tgt.who; rcTab = 'file'; openSite('cases', { p: 'cases', id: 0 }); });
      }
    } else if (tgt.kind === 'short') {
      addSep();
      addAct('\uD83C\uDFAC', 'Watch on SkyTube', '', () => goTo('short:' + tgt.id));
    } else if (tgt.kind === 'song') {
      addSep();
      addAct('\uD83C\uDFB5', 'Listen on SkyTube Music', '', () => goTo('song:' + tgt.id));
    } else if (tgt.kind === 'case') {
      addSep();
      addAct('\u2696', 'Open Case #' + tgt.id, '', () => goTo('case:' + tgt.id));
    } else if (tgt.kind === 'hall') {
      addSep();
      addAct('\uD83C\uDFC6', 'Open in Hall of Echoes', '', () => goTo('hall:' + tgt.id));
    } else if (tgt.kind === 'group') {
      addSep();
      addAct('\uD83D\uDEE1\uFE0F', 'Open Guild Hall', '', () => goTo('group:' + tgt.id));
    } else if (tgt.kind === 'firm') {
      addSep();
      addAct('\uD83C\uDFE2', 'Open SkyBook Business', '', () => goTo('firm:' + encodeURIComponent(tgt.id)));
      addAct('\uD83C\uDFEA', 'Open Live Storefront', '', () => goTo('store:' + encodeURIComponent(tgt.slug)));
    } else if (tgt.kind === 'photo') {
      addSep();
      addAct('\uD83D\uDDBC\uFE0F', 'Open full picture', '', () => openLightbox(pic(tgt.file), tgt.who, 'Upload', '', 0, { file: tgt.file }));
    } else if (tgt.kind === 'link') {
      addSep();
      addAct('\u2197', 'Open link', '', () => goTo('url:' + tgt.url));
    }
    addSep();
  }

  // Page-level navigation & link helpers
  addHead('Page');
  addAct('\uD83D\uDD17', 'Copy page link', '', () => copyText(curUrl, 'Copied page link'));
  addAct('\u270E', 'Draft page link in chatbox', '', () => send('share', { target: 'draft', url: curUrl, title: curTitle, site: cur.site }));
  addSep();
  addAct('\u2190', 'Back', '', () => { if (cur.hi > 0) { cur.hi--; paint(cur); drawTabs(); } }, cur.hi === 0);
  addAct('\u2192', 'Forward', '', () => { if (cur.hi < cur.hist.length - 1) { cur.hi++; paint(cur); drawTabs(); } }, cur.hi >= cur.hist.length - 1);
  addAct('\u21BB', 'Reload page', '', () => { send('people', ''); want(r); paint(cur); drawTabs(); });

  const menu = document.createElement('div');
  menu.id = 'ocCtxMenu';
  menu.className = 'oc-ctx';
  menu.setAttribute('role', 'menu');
  const fns = [];
  menu.innerHTML = items.map(it => {
    if (it.sep) return '<div class="oc-ctx-sep"></div>';
    if (it.head) return `<div class="oc-ctx-h">${esc(it.head)}</div>`;
    const idx = fns.length;
    fns.push(it.fn);
    return `<button type="button" class="oc-ctx-i" data-ci="${idx}"${it.disabled ? ' disabled' : ''}><i>${it.ico}</i><span>${esc(it.lbl)}</span>${it.hint ? `<small>${esc(it.hint)}</small>` : ''}</button>`;
  }).join('');
  document.body.appendChild(menu);
  const mw = menu.offsetWidth || 236, mh = menu.offsetHeight || 240;
  let left = e.clientX, top = e.clientY;
  if (left + mw > innerWidth - 10) left = Math.max(10, e.clientX - mw);
  if (top + mh > innerHeight - 10) top = Math.max(10, innerHeight - mh - 10);
  menu.style.left = Math.round(left) + 'px';
  menu.style.top = Math.round(top) + 'px';
  menu.addEventListener('click', ev => {
    const b = ev.target.closest('button[data-ci]');
    if (!b || b.disabled) return;
    const fn = fns[+b.dataset.ci];
    closeCtxMenu();
    if (fn) fn();
  });
  ctxMenuEl = menu;
}
// On the release, as a post's own menu (41_posts.js): not every engine tells of a context menu. The words of a World post have
// that menu, and only a name, a link or a card in them has this one; your emojis have their own.
page.addEventListener('contextmenu', e => { if (!e.target.closest('input,textarea') || e.shiftKey) e.preventDefault(); });
page.addEventListener('mouseup', e => { if (e.button === 2 && !(e.target.closest('.wc .msg') && !ctxOwn(e.target)) && !e.target.closest('.oce-c')) openCtxMenu(e); });
function note(text) { $('#status').textContent = String(text); }

// ---- clicks -------------------------------------------------------------------------------------------------------
strip.addEventListener('click', e => {
  const x = e.target.closest('[data-close]'); if (x) { closeTab(x.dataset.close); e.stopPropagation(); return; }
  const t = e.target.closest('[data-tab]'); if (t) { focusTab(tabs.find(k => k.id === t.dataset.tab)); saveState(); }
});
strip.addEventListener('auxclick', e => { const t = e.target.closest('[data-tab]'); if (t && e.button === 1) closeTab(t.dataset.tab); });
$('#back').onclick = () => { if (cur.hi > 0) { cur.hi--; paint(cur); drawTabs(); } };
$('#fwd').onclick = () => { if (cur.hi < cur.hist.length - 1) { cur.hi++; paint(cur); drawTabs(); } };
$('#reload').onclick = () => { send('people', ''); paint(cur); drawTabs(); };
$('#homeBtn').onclick = () => focusTab(tabs[0]);
$('#menuBtn').onclick = () => openSite('settings');
$('#flareBtn').onclick = () => goTo('fl:featured');
$('#addr').addEventListener('submit', e => {
  e.preventDefault(); const r = routeFrom(urlIn.value);
  if (!r) { note('No page answers at ' + urlIn.value + ' (the relay knows skyrim.net, skybook, skytube, flare and world)'); return; }
  const [site, route] = r; const t = tabs.find(k => k.site === site);
  if (t) { focusTab(t); go(t, route); } else openSite(site, route);
});
urlIn.addEventListener('focus', () => { setTimeout(() => urlIn.select(), 0); });
$('#copyUrlBtn').addEventListener('click', () => {
  const u = urlIn.value.trim(); if (!u) return;
  send('clip', u);
  try { if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(u); } catch (e) {}
  const b = $('#copyUrlBtn'); b.classList.add('ok'); setTimeout(() => b.classList.remove('ok'), 1200);
  note('Copied link: ' + u);
});
if (typeof OcLinks !== 'undefined') {
  OcLinks.init(u => goTo('url:' + u), u => send('linkPreview', u));
  OcLinks.setBadgeIcons(id => (typeof BADGE_ICON !== 'undefined' && BADGE_ICON[id]) || '');
}
window.obGo = guard('obGo', a => { const at = (parse(a) || {}).at; if (at) { goTo(at); drawTabs(); } });   // 2.3.0: from the chatbox
let gameAt = '';   // 2.8.0: the quest or challenge to show on its page, once it is drawn
function showGame() {
  if (!gameAt || !cur || cur.site !== 'games') return;
  const x = [...cur.el.querySelectorAll('.gm[data-key]')].find(e => e.dataset.key === gameAt);
  if (!x) return;
  gameAt = ''; x.scrollIntoView({ block: 'center' }); x.classList.add('here'); setTimeout(() => x.classList.remove('here'), 2600);
}
function goTo(v) {
  if (v && v.startsWith('url:')) {
    const r = routeFrom(v.slice(4));
    if (r) { const [site, route] = r; const t = tabs.find(k => k.site === site); if (t) { focusTab(t); go(t, route); } else openSite(site, route); }
    return;
  }
  const [k, a, b, c] = v.split(':');
  if (k === 'tab') return a === 'cases' ? openSite('cases', { p: 'cases', id: 0 }) : a === 'store' ? openSite('store', { p: 'store', slug: '' }) : openSite(a);
  if (k === 'store') { storeInvQuery = ''; storeInvCat = 'all'; return openSite('store', { p: 'store', slug: decodeURIComponent(v.slice(6)) }); }   // 2.9.7
  if (k === 'book') {
    if (a === 'firms') { bookQuery = ''; return openSite('skybook', { p: 'book', v: a }); }
    if (a === 'feed' || a === 'groups' || a === 'people') return openSite('skybook', { p: 'book', v: a });
    return openSite('skybook', { p: 'book', v: 'profile', who: a, sec: b || 'posts' });   // "book:@you[:sec]"
  }
  if (k === 'p') return openSite('skybook', { p: 'book', v: 'profile', who: decodeURIComponent(a), sec: b || 'posts' });
  if (k === 'games') { gameAt = v.slice(6); return openSite('games', { p: 'games' }); }   // 2.8.0: "games:<key>", from under a host's post
  if (k === 'who') return openSite('skybook', { p: 'book', v: 'profile', who: v.slice(4), sec: 'posts' });   // 2.8.0: "Who Is" on a name in the chatbox
  if (k === 'hall') return openSite('hall', { p: 'hall', v: a || '' });   // 2.5.0
  if (k === 'case') return openSite('cases', { p: 'cases', id: +(a || 0) });   // 2.9.0
  if (k === 'lex') { LEX.q = ''; return openSite('lexicon', { p: 'lexicon', v: a || '' }); }   // 2.3.0
  if (k === 'firm') return openSite('skybook', { p: 'book', v: 'firm', id: decodeURIComponent(v.slice(5)) });
  if (k === 'group') return openSite('skybook', { p: 'book', v: 'group', id: decodeURIComponent(a || ''), sec: b || 'overview' });
  if (k === 'fl') { flOpen = ''; return openSite('flare', { p: 'flare', v: a || 'featured' }); }
  if (k === 'tube') {   // 2.2.1: SkyTube's own pages: home, trend, friends, liked, ch:<who>[:sort], tag:<tag>
    const x = decodeURIComponent(b || '');
    return openSite('skytube', a === 'ch' ? { p: 'tube', v: 'ch', who: x, sort: c || 'new' } : a === 'tag' ? { p: 'tube', v: 'tag', tag: x } : a === 'home' ? { p: 'tube' } : { p: 'tube', v: a });
  }
  if (k === 'short') return openSite('skytube', { p: 'tube', v: 'short', id: a });   // 2.1.0
  if (k === 'song') return openSite('skytube', { p: 'tube', v: 'song', id: a });   // 2.10.0
  if (k === 'lb') {
    const p = S.posts.get(+a); if (!p || !p.pics[+b]) return;
    openLightbox(pic(p.pics[+b].f), p.who, (KINDS[p.type] || 'Chat') + (p.cap ? ' \u00b7 \u201C' + p.cap + '\u201D' : ''), p.pics[+b].d, p.id, { idx: +b, file: p.pics[+b].f });
    return;
  }
  if (k === 'lbp') {
    const name = decodeURIComponent(a), prof = S.profiles[lower(name)] || {}, list = prof.pictures || S.pictures[name] || [], o = list[+b];
    if (o) openLightbox(pic(o.f), name, kindLabel(o.k) + (o.at ? ' \u00b7 ' + o.at : ''), o.d, 0, { id: o.id || '', file: o.f });
  }
}
const isHere = who => { const r = cur.hist[cur.hi]; return r.p === 'book' && r.v === 'profile' && (lower(r.who) === lower(who) || (isYou(r.who) && isYou(who))); };   // their own page, open already
page.addEventListener('click', e => {
  const g = e.target.closest('[data-go]');
  // 2.6.1: a face or a name leads to its page wherever it stands, unless what it stands in leads somewhere closer to it
  const w = e.target.closest('[data-who]'), a = e.target.closest('[data-act]');
  if (w && !w.closest('button,a,form') && !(g && w.contains(g)) && !(a && a.closest('.quote')) && !(g && /^(p|book|tube|firm|short):/.test(g.dataset.go)) && !isHere(w.dataset.who)) {
    e.preventDefault(); goTo('p:' + encodeURIComponent(w.dataset.who)); return;
  }
  if (g && g.dataset.go) { e.preventDefault(); goTo(g.dataset.go); return; }
  if (!a) return;
  const d = a.dataset;
  switch (d.act) {
    case 'theme': THEME[d.s] = THEME[d.s] === 'dark' ? 'light' : 'dark'; saveState(); tabs.forEach(t => t.dirty = true); paint(cur, true); break;
    case 'themeset': THEME[d.s] = d.v; saveState(); tabs.forEach(t => t.dirty = true); paint(cur, true); break;
    case 'shortSound': {   // 2.1.0: the short's sound on or off (from the start when on again)
      shortMuted = !shortMuted;
      const b = cur.el.querySelector('[data-act="shortSound"]'); if (b) b.querySelector('i').innerHTML = tubeIcon(shortMuted ? 'mute' : 'sound', 24);
      if (shortMuted) send('tubeStop', ''); else if (player.s) fromStart();
      break;
    }
    case 'shortRestart': if (player.s) fromStart(); break;
    case 'shortVote': {   // 2.1.0: your vote (again: taken back); the plugin sends the shorts back with it
      const s = S.shorts.find(x => x.id === d.id); if (!s) break;
      const v = +d.v === s.vote ? 0 : +d.v;
      send('tubeVote', { id: s.id, v });
      break;
    }
    case 'shortShare': {   // 2.8.4: open multi-destination share menu for SkyTube short
      const url = d.url || (d.id ? 'http://skyrim.net/skytube/' + d.id : '');
      if (url) openShareMenu(a, { url, title: d.title || '', site: 'skytube' });
      break;
    }
    case 'shareMenu': {   // 2.8.4: open multi-destination share menu for SkyBook post/upload
      if (d.url) openShareMenu(a, { url: d.url, title: d.title || '', site: d.site || 'skybook' });
      break;
    }
    case 'copyLink': {   // 2.8.4: copy direct link from lightbox/post
      if (!d.url) break;
      send('clip', d.url);
      try { if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(d.url); } catch (ex) {}
      a.classList.add('ok'); setTimeout(() => a.classList.remove('ok'), 1200);
      note('Copied link: ' + d.url);
      break;
    }
    case 'shortCopy': {   // 2.8.2: copy http:// link for this short
      if (!d.id) break;
      const u = 'http://skyrim.net/skytube/' + d.id;
      send('clip', u);
      try { if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(u); } catch (ex) {}
      note('Copied link: ' + u);
      break;
    }
    case 'shortReact': {   // 2.8.2: toggle emoji reaction on a short
      if (!d.id || !d.e) break;
      send('tubeReact', { id: d.id, emoji: d.e });
      break;
    }
    case 'shortEmoIns': {   // 2.8.2: insert emoji into the short comment box
      const inp = cur && cur.el && cur.el.querySelector('.tcmt-form input[name="t"]');
      if (!inp || !d.e) break;
      const v = inp.value, st = inp.selectionStart == null ? v.length : inp.selectionStart, en = inp.selectionEnd == null ? st : inp.selectionEnd;
      const ins = (st > 0 && !/\s/.test(v.charAt(st - 1)) ? ' ' : '') + d.e + ' ';
      inp.value = v.slice(0, st) + ins + v.slice(en);
      inp.focus();
      inp.selectionStart = inp.selectionEnd = st + ins.length;
      break;
    }
    case 'starPick': {   // 2.10.0: click anywhere on 5-star bar to rate 1.0-5.0 at 0.1 precision
      const rc = a.getBoundingClientRect();
      const frac = Math.max(0.2, Math.min(1, (e.clientX - rc.left) / Math.max(1, rc.width)));
      const val = Math.max(1.0, Math.min(5.0, Math.round(frac * 50) / 10));
      const box = a.closest('.st-rater');
      if (box) {
        const sl = box.querySelector('.st-slider'), out = box.querySelector('.st-val');
        if (sl) sl.value = val.toFixed(1);
        if (out) out.textContent = val.toFixed(1);
        a.innerHTML = starGlyphsHtml(val);
      }
      if (d.rateAct && d.id) { send(d.rateAct, { id: d.id, stars: val }); note('Rated ' + val.toFixed(1) + ' \u2605'); }
      break;
    }
    case 'tubeRate':
    case 'musicRate': {
      const box = a.closest('.st-rater'), sl = box && box.querySelector('.st-slider');
      const val = Math.max(1.0, Math.min(5.0, Math.round((sl ? parseFloat(sl.value) : 4.5) * 10) / 10));
      if (d.id) { send(d.act, { id: d.id, stars: val }); note('Rated ' + val.toFixed(1) + ' \u2605'); }
      break;
    }
    case 'musicPlayToggle': toggleMusicPlay(); break;
    case 'musicSeek': {
      const rc = a.getBoundingClientRect();
      const frac = Math.max(0, Math.min(1, (e.clientX - rc.left) / Math.max(1, rc.width)));
      seekMusic(frac * (parseFloat(d.secs) || 42));
      break;
    }
    case 'musicSeekLine': seekMusic(parseFloat(d.t) || 0); break;
    case 'musicLoop': musicLoop = !musicLoop; paint(cur, true); break;
    case 'musicShuffle': musicShuffle = !musicShuffle; paint(cur, true); break;
    case 'musicMute':
      musicMuted = !musicMuted;
      if (musicMuted) send('musicStop', '');
      else if (musicPlayer.playing && musicPlayer.s) send('musicPlay', musicPlayer.s.id);
      paint(cur, true);
      break;
    case 'musicLyricsMode': musicLyricsFull = !musicLyricsFull; paint(cur, true); break;
    case 'musicFilter': musicFilter = d.f || 'all'; paint(cur, true); break;
    case 'musicReact': if (d.id && d.e) send('musicReact', { id: d.id, emoji: d.e }); break;
    case 'musicEmoIns': {
      const inp = cur && cur.el && cur.el.querySelector('.tcmt-form[data-form="musicComment"] input[name="t"]');
      if (!inp || !d.e) break;
      const v = inp.value, st = inp.selectionStart == null ? v.length : inp.selectionStart, en = inp.selectionEnd == null ? st : inp.selectionEnd;
      const ins = (st > 0 && !/\s/.test(v.charAt(st - 1)) ? ' ' : '') + d.e + ' ';
      inp.value = v.slice(0, st) + ins + v.slice(en);
      inp.focus(); inp.selectionStart = inp.selectionEnd = st + ins.length;
      break;
    }
    case 'musicShare': {
      const url = d.url || (d.id ? 'http://skyrim.net/skytube/song/' + d.id : '');
      if (url) openShareMenu(a, { url, title: d.title || '', site: 'skytube' });
      break;
    }
    case 'musicCopy': {
      if (!d.id) break;
      copyText('http://skyrim.net/skytube/song/' + d.id, 'Copied link');
      break;
    }
    case 'musicDrop': send('musicDrop', ''); note('Asking a Skyrim bard to compose a new song...'); break;
    case 'flMktFilter': flMktFilter = d.f || 'all'; paint(cur, true); break;
    case 'flListMode': flListMode = d.m === 'swap' ? 'swap' : 'resale'; paint(cur, true); break;
    case 'flMktCancel': send('shopMarketCancel', { id: +(d.id || 0) }); break;
    case 'flMktBuy': send('shopMarketBuy', { id: +(d.id || 0) }); break;
    case 'tubemenu': if (cur.hist[cur.hi].v === 'short') tubeWide = !tubeWide; else { tubeMini = !tubeMini; saveState(); } paint(cur, true); break;
    case 'wcre': wcRe = +d.id; wcp.fwd = null; if (wcRe && (wcType === 'party' || wcType === 'faction')) wcType = 'chat'; wcAgain(true); break;   // 2.2.1: a reply (to a World post: it goes to World)
    case 'wcty': wcMenu = !wcMenu; wcAgain(false); break;   // 2.6.4
    case 'wctype': wcMenu = false; wcTo(d.c, wcChan === 'all' || wcChan === 'news' ? wcChan : d.c); break;
    case 'chan': wcMenu = false; wcTo(d.c === 'all' || d.c === 'news' ? 'chat' : d.c, d.c); break;   // 2.6.4: and what you type goes there
    case 'wcmore': {   // what you were reading stays where it was
      const l0 = cur.el.querySelector('.log'), from = l0.scrollHeight - l0.scrollTop;
      wcShown += 150; paint(cur, true);
      const l1 = cur.el.querySelector('.log'); l1.scrollTop = l1.scrollHeight - from;
      break;
    }
    case 'bookmore': bookShown += FEED_POSTS; paint(cur, true); break;
    case 'hlpost': {   // 2.0.4: the post a reply answers, found and lit up a moment
      let el = cur.el.querySelector(`.msg[data-post="${+d.id}"]`);
      if (!el && S.lines.some(l => l.id === +d.id)) { wcChan = 'all'; wcShown = Math.max(wcShown, S.lines.length - S.lines.findIndex(l => l.id === +d.id) + 20); paint(cur); el = cur.el.querySelector(`.msg[data-post="${+d.id}"]`); }
      if (!el) break;
      try { el.scrollIntoView({ block: 'center', behavior: 'smooth' }); } catch (x) { el.scrollIntoView(); }
      el.classList.remove('hl'); void el.offsetWidth; el.classList.add('hl');
      setTimeout(() => el.classList.remove('hl'), 2400);
      break;
    }
    case 'surface': surface = d.s; paint(cur, true); break;
    case 'bookall': bookAll = d.v === '1'; paint(cur, true); break;
    case 'react': react(d.id, d.e); break;
    case 'rxpick': wcPicker(+d.id, a.getBoundingClientRect()); break;   // 2.6.6: 41_posts.js, as the bar's
    case 'wcplus': case 'wcpanel': case 'wcpic': case 'spoil': case 'edcancel': case 'edsave': case 'slotoff': wcAct(d, a); break;
    case 'lbclose': closeLightbox(); break;
    case 'lbzoom': lbZoom(+d.a); break;   // 2.7.2
    case 'facemenu': { const k = lower(d.n || S.player); faceFor = faceFor === k ? '' : k; meetFor = ''; paint(cur, true); break; }
    case 'face': send('face', { act: d.a, name: d.n || '' }); faceFor = ''; paint(cur, true); break;
    case 'meetmenu': { const k = lower(d.n || ''); meetFor = meetFor === k ? '' : k; faceFor = ''; paint(cur, true); break; }
    case 'meetnow': send('meet', { who: d.n || '', place: d.place || 'outside', when: 'now' }); meetFor = ''; paint(cur, true); break;
    case 'meetCancel': send('cancelMeet', String(d.id || '')); break;
    case 'whisper': send('chatbox', ''); break;
    case 'friend': send('friend', { act: d.a, name: d.n }); break;   // 2.1.4: add, remove, accept, decline
    case 'answerpost': { const c = S.games.contests.find(x => x.post === +d.id); send('draft', { re: +d.id, who: c ? c.host : '', text: c ? c.said : '' }); break; }   // 2.5.0
    case 'bigpic': openLightbox(pic(d.f), d.n, 'Upload', d.d || '', 0, { file: d.f }); break;
    case 'hallf': hallQ[d.k] = d.v; paint(cur, true); break;
    case 'hallvote': send('hallVote', { n: +d.n, v: +d.v }); break;
    case 'hallshare': send('draft', { text: 'H' + d.n + ' ' }); break;
    case 'modgod': modGod = d.g; paint(cur, true); break;   // 2.4.0
    case 'rcTab': rcTab = d.t || 'docket'; if (rcTab !== 'file') rcPrefill = ''; paint(cur, true); break;   // 2.9.0
    case 'rcFilter': rcFilter = d.f || 'all'; paint(cur, true); break;
    case 'rcAppealToggle': rcAppealOpen = +(d.id || 0); paint(cur, true); break;
    case 'caseOffer': send('caseOffer', { id: +(d.id || 0), kind: d.k || 'apology', gold: +(d.g || 0) }); break;
    case 'reportFile': rcPrefill = d.n || ''; rcTab = 'file'; openSite('cases', { p: 'cases', id: 0 }); break;
    case 'report': send('report', { name: d.n, why: '' }); break;
    case 'place': send('place', d.v); break;   // 2.3.0: who sees where you are
    case 'firmsuggest': send('firmSuggest', ''); break;   // 2.3.0
    case 'gchat': send('draft', { text: '/f ' }); break;   // 2.8.4: jump straight to Faction chat
    case 'jobTab': jobTab = d.v || 'board'; paint(cur, true); break;   // 2.9.3: Oculory Jobs tabs & filters
    case 'jobType': jobTypeF = d.v || 'all'; paint(cur, true); break;
    case 'jobCat': jobSvcCat = d.v || 'all'; paint(cur, true); break;
    case 'jobPostToggle': jobPostOpen = !jobPostOpen; paint(cur, true); break;
    case 'jobApplyToggle': jobApplyId = (jobApplyId === +(d.id || 0)) ? 0 : +(d.id || 0); paint(cur, true); break;
    case 'jobDraftCover': {
      const form = el.closest('form');
      const guarantor = form && form.elements.guarantor ? form.elements.guarantor.value : '';
      const extra = form ? [...form.querySelectorAll('input[name="extraSkill"]:checked')].map(x => x.value).join(', ') : '';
      send('jobAct', { act: 'draftcover', id: +(d.id || 0), guarantor, extraSkills: extra });
      break;
    }
    case 'storeTab': storeTab = d.v || 'stores'; paint(cur, true); break;   // 2.9.7: Storefronts tabs & actions
    case 'storeType': storeTypeF = d.v || 'all'; paint(cur, true); break;
    case 'storeInvCat': storeInvCat = d.v || 'all'; paint(cur, true); break;
    case 'storeRefundToggle': storeRefundOpen = +(d.id || 0); paint(cur, true); break;
    case 'storeAct': {
      send('storeAct', { act: d.a, receiptId: +(d.id || 0), slug: d.slug || '' });
      break;
    }
    case 'jobAct': {
      const payload = { act: d.a };
      if (d.id !== undefined) payload.id = +d.id;
      if (d.slug) payload.slug = d.slug;
      if (d.form !== undefined) payload.form = +d.form;
      if (d.n) payload.name = d.n;
      if (d.hold) payload.hold = d.hold;
      send('jobAct', payload);
      break;
    }
    case 'gact': {   // 2.8.4: Guild Hall action button
      const payload = { id: d.id, act: d.a };
      if (d.n) payload.name = d.n;
      if (d.r !== undefined) payload.rank = +d.r;
      if (d.open !== undefined) payload.open = d.open === '1';
      if (d.vid !== undefined) payload.vaultId = +d.vid;
      if (d.cnt !== undefined) payload.count = +d.cnt;
      send('guildAct', payload);
      break;
    }
    case 'flitem': flOpen = d.id; paint(cur, true); drawTabs(); break;
    case 'flclose': if (e.target === a) { flOpen = ''; paint(cur, true); drawTabs(); } break;
    case 'flbuy': send('flareBuy', d.id); break;
    case 'flequip': send('flareEquip', { kind: d.k, id: d.id }); break;
    case 'keymod': S.key.mod = +d.v; send('set', { key: 'obKeyMod', value: ['off', 'shift', 'ctrl', 'alt'][+d.v] }); paint(cur, true); drawHint(); break;
    case 'winreset': ['--x', '--y', '--w', '--h'].forEach(k => win.style.removeProperty(k)); uiSize = 1; setFull(false); setUi(1); paint(cur, true); break;
  }
});
// 2.6.4: the World page drawn anew with what stands in its box
function wcAgain(focus) {
  const i = cur.el.querySelector('#wcIn'), v = i ? OcTags.raw(i) : '';
  paint(cur, true);
  const j = cur.el.querySelector('#wcIn');
  if (j) { if (j !== i) OcTags.load(j, v, nameAt); if (focus) j.focus(); }
}
// The chatbox's commands: those for a channel and the party's work here too; any other goes nowhere (a "/w Name ..." was
// posted to all of World). False: not sent, the words stay.
const WC_CMD = [[/^\/(?:p|party|partychat)\s+/i, 'party'], [/^\/(?:f|faction|factionchat)\s+/i, 'faction'], [/^\/(?:1|worldchat|world|chat|general)\s+/i, 'chat'], [/^\/(?:2|trade)\s+/i, 'trade'],
  [/^\/(?:3|lfm)\s+/i, 'lfm'], [/^\/(?:4|lfg)\s+/i, 'lfg'], [/^\/(?:5|defense)\s+/i, 'defense'], [/^\/(?:6|7|guild|recruit|recruitment)\s+/i, 'guild']];
function wcPrivate(val) {
  if (!/^\/[a-z]/i.test(val)) return false;
  note(/^\/(w|whisper|t|tell|r|reply)(\s|$)/i.test(val) ? 'Whispers are written in the chatbox. Nothing was sent.' : 'That command works in the chatbox, not here. Nothing was sent.');
  return true;
}
function wcSend(val) {
  let type = wcType;
  const c = WC_CMD.find(x => x[0].test(val));
  if (c) { type = c[1]; val = val.replace(c[0], '').trim(); if (!val) return false; }
  else if (/^\/(inv|invite|kick|uninvite|leave|leaveparty|pname|partyname|ppublic|partypublic|accept|decline|friend|friends|unfriend)(\s|$)/i.test(val)) { send('partycmd', val); return true; }
  else if (wcPrivate(val)) return false;
  if (wcp.fwd) val = (val ? val + ' ' : '') + 'Forwarded from ' + wcp.fwd.who + ': "' + wcp.fwd.text + '"';   // 2.6.6: a post passed on, under your words
  if (type === 'party' || type === 'faction') send(type, { text: val });   // 2.0.0: party and faction chat
  else send('world', wcRe ? { type, text: val, re: wcRe } : { type, text: val });
  return true;
}
function wcTo(type, chan) {
  if (chan !== wcChan) wcp.ed = 0;
  if (type === 'party' || type === 'faction') wcRe = 0;   // no post of World is answered there
  wcType = type;
  if (chan !== wcChan) { wcChan = chan; wcShown = WC_LINES; }
  wcAgain(true);
  const log = cur.el.querySelector('.log'); if (log) log.scrollTop = log.scrollHeight;
}
document.addEventListener('mousedown', e => { if (wcMenu && !(e.target.closest && e.target.closest('.tyw'))) { wcMenu = false; const m = page.querySelector('.tym'); if (m) m.remove(); } }, true);
page.addEventListener('change', e => {
  const t = e.target;
  if (t.dataset.act === 'full') setFull(t.checked);
  if (t.dataset.act === 'pause') { S.pause = t.checked; send('set', { key: 'obPause', value: t.checked }); }
});
page.addEventListener('input', e => {
  if (e.target.id === 'ocui') { setUi(+e.target.value / 100); const v = cur.el.querySelector('#ocuiv'); if (v) v.textContent = e.target.value + '%'; }
  if (e.target.dataset && e.target.dataset.rateSlider) {
    const val = Math.max(1.0, Math.min(5.0, Math.round(parseFloat(e.target.value) * 10) / 10));
    const box = e.target.closest('.st-rater');
    if (box) {
      const out = box.querySelector('.st-val'), pk = box.querySelector('.st-pick');
      if (out) out.textContent = val.toFixed(1);
      if (pk) pk.innerHTML = starGlyphsHtml(val);
    }
  }
});
page.addEventListener('change', e => { const k = e.target.dataset && e.target.dataset.hallf; if (k) { hallQ[k] = e.target.value; paint(cur, true); } });   // 2.5.0
page.addEventListener('submit', e => {
  const f = e.target; e.preventDefault();
  const val = f.elements.t ? OcTags.raw(f.elements.t).trim() : '';
  switch (f.dataset.form) {
    case 'world':
      if (wcp.snaps.length && !/^\//.test(val) && !wcp.fwd) {   // 2.6.6 & 2.8.3: stacked pictures waiting, posted once described
        const d = { type: wcType === 'party' || wcType === 'faction' ? 'chat' : wcType, text: val }, re = wcRe;
        if (re) d.re = re;
        f.elements.t.value = ''; wcRe = 0;
        wcp.snapWant = d;
        if (slotBusy()) { note('Posted as soon as SkyrimNet finishes looking at the picture(s)'); setTimeout(() => wcAgain(true), 0); } else slotPost();
        break;
      }
      if (!val && !wcp.fwd) break;
      if (!wcSend(val)) break;
      f.elements.t.value = '';
      if (wcRe || wcp.fwd) { wcRe = 0; wcp.fwd = null; setTimeout(() => paint(cur, true), 0); }
      break;
    case 'wcedit': wcSave(f); break;   // 2.6.6
    case 'post': if (val && !wcPrivate(val)) { send('world', { type: 'chat', text: val }); f.elements.t.value = ''; note('Posted to World chat'); } break;
    case 'comment': if (val && !wcPrivate(val)) { send('world', { type: 'chat', text: val, re: +f.dataset.id }); f.elements.t.value = ''; } break;
    case 'tubesearch': { const q = (f.elements.q.value || '').trim(); if (q) { f.elements.q.blur(); go(cur, { p: 'tube', v: 'search', q }); } break; }
    case 'tubeComment': { if (val && f.dataset.id) { send('tubeComment', { id: f.dataset.id, text: val }); f.elements.t.value = ''; } break; }
    case 'musicComment': { if (val && f.dataset.id) { send('musicComment', { id: f.dataset.id, text: val }); f.elements.t.value = ''; } break; }
    case 'flMktList': {
      const itemId = f.elements.itemId ? f.elements.itemId.value : '';
      const mode = f.elements.mode ? f.elements.mode.value : 'resale';
      const askPoints = f.elements.askPoints ? (parseInt(f.elements.askPoints.value, 10) || 0) : 0;
      const wantItemId = f.elements.wantItemId ? f.elements.wantItemId.value : '';
      if (itemId) send('shopMarketList', { itemId, mode, askPoints, wantItemId });
      break;
    }
    case 'flMktSwap': {
      const offerItemId = f.elements.offerItemId ? f.elements.offerItemId.value : '';
      if (f.dataset.id && offerItemId) send('shopMarketSwap', { id: +f.dataset.id, offerItemId });
      break;
    }
    case 'mind': {   // 2.7.0: your status or about line, empty takes it off
      S.you[f.dataset.kind] = val; send('mind', { kind: f.dataset.kind, text: val }); f.elements.t.blur(); note(val ? 'On your page now' : 'Taken off your page'); setTimeout(() => paint(cur, true), 0); break;
    }
    case 'wall': if (val) { send('wall', { to: f.dataset.n, text: val, id: +(f.dataset.id || 0) }); f.elements.t.value = ''; } break;   // 2.5.0
    case 'hallsay': if (val) { send('hallSay', { n: +f.dataset.n, text: val }); f.elements.t.value = ''; } break;   // 2.5.0
    case 'lexsearch': LEX.q = (f.elements.q.value || '').trim(); f.elements.q.blur(); paint(cur, true); break;   // 2.3.0
    case 'firmname': { const n = (f.elements.q.value || '').trim(); if (n) { f.elements.q.value = ''; send('firmName', n); } break; }
    case 'jobSearch': jobQuery = (f.elements.q && f.elements.q.value || '').trim(); if (f.elements.q) f.elements.q.blur(); paint(cur, true); break;
    case 'storeSearch': storeQuery = (f.elements.q && f.elements.q.value || '').trim(); if (f.elements.q) f.elements.q.blur(); paint(cur, true); break;
    case 'storeInvSearch': storeInvQuery = (f.elements.q && f.elements.q.value || '').trim(); if (f.elements.q) f.elements.q.blur(); paint(cur, true); break;
    case 'storeOrder': {
      send('storeAct', {
        act: 'order',
        slug: f.dataset.slug || '',
        form: parseInt(f.dataset.formid, 10) || 0,
        qty: parseInt(f.elements.qty && f.elements.qty.value, 10) || 1
      });
      break;
    }
    case 'storeRefund': {
      const reason = (f.elements.reason && f.elements.reason.value || '').trim();
      send('storeAct', { act: 'refund_request', receiptId: +(f.dataset.id || 0), slug: f.dataset.slug || '', reason });
      storeRefundOpen = 0;
      paint(cur, true);
      break;
    }
    case 'storeDispute': {
      const statement = (f.elements.statement && f.elements.statement.value || '').trim();
      send('storeAct', { act: 'dispute', receiptId: +(f.dataset.id || 0), slug: f.dataset.slug || '', statement });
      storeRefundOpen = 0;
      paint(cur, true);
      break;
    }
    case 'jobOrder': {
      const payload = {
        act: 'order',
        slug: f.dataset.slug || '',
        form: f.elements.form ? parseInt(f.elements.form.value, 10) || 0 : 0,
        qty: f.elements.qty ? parseInt(f.elements.qty.value, 10) || 1 : 1,
        delivery: f.elements.delivery ? f.elements.delivery.value : 'courier'
      };
      send('jobAct', payload);
      break;
    }
    case 'jobApply': {
      const guarantor = f.elements.guarantor ? f.elements.guarantor.value : '';
      const extra = [...f.querySelectorAll('input[name="extraSkill"]:checked')].map(x => x.value).join(', ');
      const coverLetter = (f.elements.coverLetter && f.elements.coverLetter.value || '').trim();
      send('jobAct', { act: 'apply', id: +(f.dataset.id || 0), guarantor, extraSkills: extra, coverLetter });
      jobApplyId = 0;
      jobTab = 'interviews';
      paint(cur, true);
      break;
    }
    case 'jobInterviewSay': {
      const text = (f.elements.text && f.elements.text.value || '').trim();
      if (!text) break;
      send('jobAct', { act: 'interviewsay', id: +(f.dataset.id || 0), text });
      f.elements.text.value = '';
      break;
    }
    case 'jobPost': {
      send('jobAct', {
        act: 'postvacancy',
        title: (f.elements.title && f.elements.title.value || '').trim(),
        contractType: f.elements.contractType ? f.elements.contractType.value : 'permanent',
        pay: parseInt(f.elements.pay && f.elements.pay.value, 10) || 60,
        days: parseInt(f.elements.days && f.elements.days.value, 10) || 7,
        bonus: parseInt(f.elements.bonus && f.elements.bonus.value, 10) || 0,
        town: (f.elements.town && f.elements.town.value || 'Whiterun').trim(),
        skills: (f.elements.skills && f.elements.skills.value || '').trim(),
        desc: (f.elements.desc && f.elements.desc.value || '').trim(),
        severJob: f.elements.severJob ? f.elements.severJob.value : '',
        severArrangement: f.elements.severArrangement ? f.elements.severArrangement.value : 'Employed',
        advertise: !!(f.elements.advertise && f.elements.advertise.checked)
      });
      jobPostOpen = false;
      paint(cur, true);
      break;
    }
    case 'jobFreelance': {
      send('jobAct', {
        act: 'savefreelance',
        active: !!(f.elements.active && f.elements.active.checked),
        title: (f.elements.title && f.elements.title.value || '').trim(),
        category: f.elements.category ? f.elements.category.value : 'smithing',
        rate: parseInt(f.elements.rate && f.elements.rate.value, 10) || 150,
        town: (f.elements.town && f.elements.town.value || 'Whiterun').trim(),
        bio: (f.elements.bio && f.elements.bio.value || '').trim(),
        advertise: !!(f.elements.advertise && f.elements.advertise.checked)
      });
      break;
    }
    case 'meet': {   // 2.8.5: arrange meeting from SkyBook profile
      const place = (f.elements.place && f.elements.place.value || '').trim() || 'outside';
      const when = (f.elements.when && f.elements.when.value || '').trim() || 'now';
      send('meet', { who: f.dataset.n || '', place, when });
      meetFor = '';
      paint(cur, true);
      break;
    }
    case 'gact': {   // 2.8.4 / 2.9.9: Guild Hall form action (motd, notice, pitch, apply, invite, depositgold, withdrawgold, deposititem, callmeeting)
      const payload = { id: f.dataset.id, act: f.dataset.a };
      if (f.elements.t) { payload.text = f.elements.t.value.trim(); if (f.dataset.a === 'notice' || f.dataset.a === 'apply') f.elements.t.value = ''; }
      if (f.elements.where) payload.where = f.elements.where.value.trim();
      if (f.elements.when) payload.when = f.elements.when.value.trim();
      if (f.elements.agenda) { payload.agenda = f.elements.agenda.value.trim(); f.elements.agenda.value = ''; }
      if (f.elements.n) payload.name = f.elements.n.value;
      if (f.elements.amt) { payload.amount = parseInt(f.elements.amt.value, 10) || 0; f.elements.amt.value = ''; }
      if (f.elements.form) payload.form = parseInt(f.elements.form.value, 10) || 0;
      if (f.elements.cnt) payload.count = parseInt(f.elements.cnt.value, 10) || 1;
      send('guildAct', payload);
      break;
    }
    case 'caseFile': {   // 2.9.0: file report / open dispute in Resolution Center
      const accused = (f.elements.accused && f.elements.accused.value || '').trim();
      const category = (f.elements.category && f.elements.category.value || 'dispute').trim();
      const god = (f.elements.god && f.elements.god.value || '').trim();
      const why = (f.elements.why && f.elements.why.value || '').trim();
      if (accused && why) { send('caseFile', { accused, category, god, why }); if (f.elements.why) f.elements.why.value = ''; rcPrefill = ''; }
      break;
    }
    case 'caseSay': {   // 2.9.0: speak in open Resolution Center case room
      if (val && f.dataset.id) { send('caseSay', { id: +f.dataset.id, text: val }); f.elements.t.value = ''; }
      break;
    }
    case 'caseWitness': {   // 2.9.0: summon witness into open Resolution Center case room
      const witness = (f.elements.w && f.elements.w.value || '').trim();
      if (witness && f.dataset.id) { send('caseWitness', { id: +f.dataset.id, witness }); f.elements.w.value = ''; }
      break;
    }
    case 'caseAppeal': {   // 2.9.0: formally appeal a closed Resolution Center verdict
      if (val && f.dataset.id) { send('caseAppeal', { id: +f.dataset.id, reason: val }); f.elements.t.value = ''; rcAppealOpen = 0; }
      break;
    }
    case 'search': case 'booksearch': bookQuery = (f.elements.q.value || '').trim(); openSite('skybook', { p: 'book', v: 'people' }); paint(cur); break;
  }
  if (cur.later) { cur.later = false; setTimeout(() => paint(cur, true), 30); }
});
// ---- 2.10.0: Framerate-independent Smooth Wheel-Scroll Animation for Browser ----------------------------------------
const smoothScrollMap = new WeakMap();
const smoothActive = new Set();
let smoothRaf = 0, smoothLastTs = 0;
function findScrollTarget(start, deltaY) {
  for (let el = start; el && el !== document.body && el.nodeType === 1; el = el.parentNode) {
    const cs = getComputedStyle(el);
    if (!/(auto|scroll)/.test(cs.overflowY)) continue;
    const maxTop = el.scrollHeight - el.clientHeight;
    if (maxTop <= 1) continue;
    if ((deltaY < 0 && el.scrollTop > 0.5) || (deltaY > 0 && el.scrollTop < maxTop - 0.5)) return el;
  }
  return cur && cur.el ? cur.el.firstChild : null;
}
function smoothStep(ts) {
  const dt = smoothLastTs ? Math.min(0.05, Math.max(0.004, (ts - smoothLastTs) / 1000)) : 0.016;
  smoothLastTs = ts;
  const k = 1 - Math.exp(-dt / 0.085);
  for (const el of [...smoothActive]) {
    const st = smoothScrollMap.get(el);
    if (!st || !el.isConnected) { smoothActive.delete(el); continue; }
    const maxTop = Math.max(0, el.scrollHeight - el.clientHeight);
    st.target = Math.max(0, Math.min(maxTop, st.target));
    const diff = st.target - st.pos;
    if (Math.abs(diff) < 0.6) {
      el.scrollTop = st.target;
      smoothScrollMap.delete(el);
      smoothActive.delete(el);
    } else {
      st.pos += diff * k;
      el.scrollTop = st.pos;
    }
  }
  if (smoothActive.size) smoothRaf = requestAnimationFrame(smoothStep);
  else { smoothRaf = 0; smoothLastTs = 0; }
}
function stopSmoothScroll() { smoothActive.clear(); if (smoothRaf) { cancelAnimationFrame(smoothRaf); smoothRaf = 0; smoothLastTs = 0; } }
page.addEventListener('mousedown', stopSmoothScroll, true);
page.addEventListener('wheel', e => {
  if (e.target.closest('.sp .stage') && Math.abs(e.deltaY) > 4) { e.preventDefault(); tubeStep(e.deltaY > 0 ? 1 : -1); return; }
  if (e.ctrlKey || !e.deltaY || (e.target.closest && e.target.closest('.lb.on,input[type="number"],input[type="range"]'))) return;
  const el = findScrollTarget(e.target, e.deltaY);
  if (!el) return;
  e.preventDefault();
  const dy = e.deltaMode === 1 ? e.deltaY * 32 : e.deltaMode === 2 ? e.deltaY * el.clientHeight * 0.85 : e.deltaY;
  const maxTop = Math.max(0, el.scrollHeight - el.clientHeight);
  let st = smoothScrollMap.get(el);
  if (!st) st = { pos: el.scrollTop, target: el.scrollTop };
  else if (Math.abs(el.scrollTop - st.pos) > 36) st.pos = st.target = el.scrollTop;
  st.target = Math.max(0, Math.min(maxTop, st.target + dy * 1.15));
  smoothScrollMap.set(el, st);
  smoothActive.add(el);
  if (!smoothRaf) { smoothLastTs = 0; smoothRaf = requestAnimationFrame(smoothStep); }
}, { passive: false });
page.addEventListener('focusout', () => { if (cur && cur.later) { setTimeout(() => { const a = document.activeElement; if (!(a && a.value)) { cur.later = false; paint(cur, true); } }, 50); } });

// ---- keys: Escape closes the picture first; the open key with its modifier closes the window ----------------------------
const KEYCODES = { 28: 'Enter', 41: 'Backquote', 15: 'Tab', 57: 'Space', 14: 'Backspace' };
function scanToCode(n) {   // a DirectInput scan code as a KeyboardEvent code (Oculory's own key, 2.0.0)
  var row = function (from, keys) { var i = n - from; return i >= 0 && i < keys.length ? keys[i] : ''; };
  if (n >= 0x3B && n <= 0x44) return 'F' + (n - 0x3A);
  var named = { 0x57: 'F11', 0x58: 'F12', 0x0B: 'Digit0', 0x0C: 'Minus', 0x0D: 'Equal', 0x0E: 'Backspace', 0x0F: 'Tab', 0x1A: 'BracketLeft', 0x1B: 'BracketRight',
    0x1C: 'Enter', 0x27: 'Semicolon', 0x28: 'Quote', 0x29: 'Backquote', 0x2B: 'Backslash', 0x33: 'Comma', 0x34: 'Period', 0x35: 'Slash', 0x39: 'Space',
    0x3A: 'CapsLock', 0x46: 'ScrollLock', 0x37: 'NumpadMultiply', 0x4A: 'NumpadSubtract', 0x4E: 'NumpadAdd', 0x53: 'NumpadDecimal', 0x9C: 'NumpadEnter',
    0xB5: 'NumpadDivide', 0xC5: 'Pause', 0xC7: 'Home', 0xC9: 'PageUp', 0xCF: 'End', 0xD1: 'PageDown', 0xD2: 'Insert', 0xD3: 'Delete' };
  if (named[n]) return named[n];
  if (n >= 0x02 && n <= 0x0A) return 'Digit' + (n - 1);
  var k = row(0x10, 'QWERTYUIOP') || row(0x1E, 'ASDFGHJKL') || row(0x2C, 'ZXCVBNM');
  if (k) return 'Key' + k;
  var pad = { 0x47: 7, 0x48: 8, 0x49: 9, 0x4B: 4, 0x4C: 5, 0x4D: 6, 0x4F: 1, 0x50: 2, 0x51: 3, 0x52: 0 };
  return pad[n] !== undefined ? 'Numpad' + pad[n] : '';
}
// 2.1.1: whether a key event is this DirectInput scan code: by its code, and by its keyCode where the page's engine
// leaves code empty (the hotkey closed nothing there). The open key with its modifier is any key now (F1 too), not
// only the five KEYCODES knew.
function scanToVk(n) {
  if (n >= 0x3B && n <= 0x44) return 112 + (n - 0x3B);
  const named = { 0x57: 122, 0x58: 123, 0x1C: 13, 0x9C: 13, 0x0F: 9, 0x39: 32, 0x0E: 8, 0x29: 192, 0x0C: 189, 0x0D: 187, 0x1A: 219, 0x1B: 221, 0x27: 186, 0x28: 222,
    0x2B: 220, 0x33: 188, 0x34: 190, 0x35: 191, 0x3A: 20, 0x46: 145, 0x37: 106, 0x4A: 109, 0x4E: 107, 0x53: 110, 0xB5: 111, 0xC5: 19, 0xC7: 36, 0xC9: 33,
    0xCF: 35, 0xD1: 34, 0xD2: 45, 0xD3: 46, 0x0B: 48 };
  if (named[n]) return named[n];
  if (n >= 0x02 && n <= 0x0A) return 48 + (n - 1);
  const c = scanToCode(n);
  if (/^Key[A-Z]$/.test(c)) return c.charCodeAt(3);
  const pad = /^Numpad(\d)$/.exec(c);
  return pad ? 96 + +pad[1] : 0;
}
function isKey(e, n) {
  if (!n) return false;
  const code = scanToCode(n);
  if (e.code) return !!code && e.code === code;
  const vk = scanToVk(n);
  return !!vk && (e.keyCode || e.which) === vk;
}
function charKey(n) { return (n >= 0x02 && n <= 0x0D) || (n >= 0x10 && n <= 0x1B) || (n >= 0x1E && n <= 0x29) || (n >= 0x2B && n <= 0x35) || n === 0x39; }
let shownAt = 0;   // 2.8.3: open-grace timestamp to prevent hotkey keydown bleed from immediately closing
addEventListener('keydown', e => {
  if (e.key === 'Escape') {
    if (ctxMenuEl) { closeCtxMenu(); e.preventDefault(); return; }
    if (sharePopEl) { closeShareMenu(); e.preventDefault(); return; }
    if (OcLex.close()) { e.preventDefault(); return; }
    const lb = cur && cur.el.querySelector('.lb.on');
    if (lb) { closeLightbox(); e.preventDefault(); return; }
    if (flOpen) { flOpen = ''; paint(cur, true); e.preventDefault(); return; }
    if (e.repeat || Date.now() - shownAt < 180) return;
    send('close', 'key'); return;
  }
  if ((e.key === 'ArrowDown' || e.key === 'ArrowUp') && !(e.target.closest && e.target.closest('input,textarea')) && tubeStep(e.key === 'ArrowDown' ? 1 : -1)) { e.preventDefault(); return; }
  const mod = [false, e.shiftKey, e.ctrlKey, e.altKey][S.key.mod || 0];
  // 2.7.2: the open key outside a text field: the keyboard goes to the chatbox beside this window
  if (!mod && !e.repeat && !e.shiftKey && !e.ctrlKey && !e.altKey && isKey(e, S.key.code) && !(e.target.closest && e.target.closest('input,textarea,select,[contenteditable]'))) {
    e.preventDefault(); send('chatbox', 'key'); return;
  }
  if (mod && isKey(e, S.key.code) && !(e.target.closest && e.target.closest('input,textarea') && e.target.value)) {
    if (e.repeat || Date.now() - shownAt < 350) { e.preventDefault(); return; }
    e.preventDefault(); send('close', 'key'); return;
  }
  // Oculory's own key (2.0.0) closes it; one that types a character only when no text field has the focus
  const own = S.key.own || 0;
  if (own && isKey(e, own) && !e.shiftKey && !e.ctrlKey && !e.altKey &&
      !(charKey(own) && e.target.closest && e.target.closest('input,textarea'))) {
    if (e.repeat || Date.now() - shownAt < 350) { e.preventDefault(); return; }
    e.preventDefault(); send('close', 'key');
  }
});

// ---- the window: drag, resize, full screen, text size ---------------------------------------------------------------
let uiSize = 1;
function setUi(v) { uiSize = clamp(v, 0.7, 1.6); win.style.setProperty('--uis', win.classList.contains('full') ? 1 : uiSize); saveState(); }
function setFull(on) { win.classList.toggle('full', on); win.style.setProperty('--uis', on ? 1 : uiSize); $('#fullBtn').textContent = on ? '\u2750' : '\u26F6'; saveState(); }
$('#fullBtn').onclick = () => setFull(!win.classList.contains('full'));
$('#closeBtn').onclick = () => send('close', 'btn');
$('#uiBtn').onclick = () => openSite('settings');
$('#titlebar').addEventListener('dblclick', e => { if (!e.target.closest('.tab,button')) setFull(!win.classList.contains('full')); });
function rect() { const r = win.getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height }; }
function startDrag(e, mode) {
  if (win.classList.contains('full') || e.button !== 0) return;
  e.preventDefault(); const r0 = rect(), x0 = e.clientX, y0 = e.clientY;
  const move = ev => {
    const dx = ev.clientX - x0, dy = ev.clientY - y0; let { x, y, w, h } = r0;
    if (mode === 'move') { x = clamp(x + dx, -w + 120, innerWidth - 120); y = clamp(y + dy, 0, innerHeight - 40); }
    else { if (mode.includes('e')) w = Math.max(560, w + dx); if (mode.includes('s')) h = Math.max(380, h + dy); if (mode.includes('w')) { const nw = Math.max(560, w - dx); x += w - nw; w = nw; } if (mode.includes('n')) { const nh = Math.max(380, h - dy); y += h - nh; h = nh; } }
    win.style.setProperty('--x', x + 'px'); win.style.setProperty('--y', y + 'px'); win.style.setProperty('--w', w + 'px'); win.style.setProperty('--h', h + 'px');
    if (mode !== 'move') fitWidth();
  };
  const up = () => { removeEventListener('mousemove', move); removeEventListener('mouseup', up); saveState(); };
  addEventListener('mousemove', move); addEventListener('mouseup', up);
}
$('#titlebar').addEventListener('mousedown', e => { if (!e.target.closest('.tab,button,#brand')) startDrag(e, 'move'); });
win.querySelectorAll('[data-rz]').forEach(h => h.addEventListener('mousedown', e => startDrag(e, h.dataset.rz)));

// 2.0.4: the pages' wide layouts follow the window's own width (the screen's is the same however small the window is):
// classes on #page, set whenever the window is moved, resized, zoomed or made full screen.
function fitWidth() {
  const w = page.clientWidth || 0;
  page.style.setProperty('--ph', (page.clientHeight || 700) + 'px');   // 2.2.1: SkyTube's player is as tall as the window lets it
  page.classList.toggle('n1100', w < 1100); page.classList.toggle('n800', w < 800); page.classList.toggle('low', (page.clientHeight || 700) < 660);
  [['w1560', 1560], ['w1700', 1700], ['w1900', 1900], ['w2300', 2300]].forEach(([c, n]) => page.classList.toggle(c, w >= n));
  lbLay(true);   // 2.7.2
}
addEventListener('resize', fitWidth);

// ---- kept between games ------------------------------------------------------------------------------------------------
let saveT = 0;
function saveState() {
  fitWidth();
  if (!S.ready) return;
  clearTimeout(saveT);
  saveT = setTimeout(() => {
    const st = { win: { x: win.style.getPropertyValue('--x'), y: win.style.getPropertyValue('--y'), w: win.style.getPropertyValue('--w'), h: win.style.getPropertyValue('--h'), full: win.classList.contains('full'), ui: uiSize },
      theme: THEME, tubeMini, rxUsed: wcp.used, tabs: tabs.map(t => ({ site: t.site, route: t.hist[t.hi] })), cur: cur && cur.id };
    send('save', st);
  }, 400);
}
function restore(st) {
  if (!st) return;
  const w = st.win || {};
  ['x', 'y', 'w', 'h'].forEach(k => { if (w[k]) win.style.setProperty('--' + k, w[k]); });
  uiSize = clamp(+w.ui || 1, 0.7, 1.6);
  win.classList.toggle('full', !!w.full);
  win.style.setProperty('--uis', w.full ? 1 : uiSize);
  $('#fullBtn').textContent = w.full ? '\u2750' : '\u26F6';
  tubeMini = !!st.tubeMini;
  if (st.rxUsed && typeof st.rxUsed === 'object') wcp.used = st.rxUsed;   // 2.6.6
  if (st.theme) Object.keys(THEME).forEach(k => { if (st.theme[k] === 'dark' || st.theme[k] === 'light') THEME[k] = st.theme[k]; });
  (st.tabs || []).forEach(x => { if (x.site !== 'home' && SITES[x.site] && x.route && x.route.p) openSite(x.site, x.route); });
  const t = tabs.find(k => k.id === st.cur); if (t) focusTab(t);
}
function drawHint() { $('#keyhint').innerHTML = `${S.chat ? `<b>${esc(KEYNAMES[S.key.code] || 'The open key')}</b> writes in the chatbox \u00b7 ` : ''}${keyText()} or Escape closes Oculory \u00b7 drag the title bar, resize from any edge`; }
function onInit() { restore(S.page); fitWidth(); drawHint(); tabs.forEach(t => t.dirty = true); paint(cur); drawTabs(); }
function onShow() { shownAt = Date.now(); homeSig = homeFingerprint(); fitWidth(); drawHint(); $('#me').innerHTML = av(S.player, 34) + nBadge(); if (cur) { const r = cur.hist[cur.hi]; want(r); paint(cur, true); } }
addEventListener('mousedown', e => { if (S.outside && (e.target === document.documentElement || e.target === document.body)) send('chatbox', 'key'); });   // 2.7.2
function onHide() { stopSmoothScroll(); if (typeof stopMusic === 'function') stopMusic(); wcShut(); closeShareMenu(); closeCtxMenu(); closeLightbox(); }

openSite('home');
drawHint();
// 2.6.1: asked again until the plugin has started the page (obInit): an answer can get lost
(function ready(n) { if (S.ready || n > 60) return; send('ready', ''); setTimeout(() => ready(n + 1), 3000); })(0);
