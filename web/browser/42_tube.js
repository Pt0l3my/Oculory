// ===================================================================================================================
// SkyTube (2.1.0; 2.2.1: a video site as people know them: a menu, search, filters, cards, channels, a player with what
// to watch next). Routes: { p: 'tube' } with v: 'trend', 'friends', 'liked', 'tag' (tag), 'search' (q), 'ch' (who, sort),
// 'short' (id); no v: the front page. Its drawings are SkyTube's own.
// ===================================================================================================================
let tubeMini = false, tubeWide = false;   // the menu folded to its icons; beside the player it is, unless opened there
const TI = (d, s) => `<svg viewBox="0 0 24 24" width="${s || 24}" height="${s || 24}" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${d}</svg>`;
const TICON = {
  menu: '<path d="M4 7h16M4 12h16M4 17h16"/>', search: '<circle cx="11" cy="11" r="6"/><path d="M15.5 15.5L20 20"/>',
  home: '<path d="M4 11.2L12 4l8 7.2V20h-5.5v-5.5h-5V20H4z"/>', reel: '<rect x="6.5" y="3.5" width="11" height="17" rx="3"/><path d="M10.6 9.2v5.6l4.4-2.8z"/>',
  trend: '<path d="M12 3.5c.6 3.4 5 5 5 10a5 5 0 01-10 0c0-2 1-3.2 2-4 .3 1.4 1 2 1.6 2 .5-2.8-.4-5 1.4-8z"/>',
  friends: '<circle cx="9" cy="8.5" r="3.2"/><path d="M3 19.5c.5-3.7 3-5.5 6-5.5s5.5 1.8 6 5.5M16 5.8a3 3 0 010 5.6M17.5 14.5c2 .7 3.2 2.4 3.5 5"/>',
  liked: '<path d="M12 19.5C6 15.5 3.8 12.5 3.8 9.3A4.2 4.2 0 0112 7.8a4.2 4.2 0 018.2 1.5c0 3.2-2.2 6.2-8.2 10.2z"/>',
  up: '<path d="M7.5 10.5V20H4.8a1 1 0 01-1-1v-7.5a1 1 0 011-1zM7.5 10.5L11.4 4c1.5 0 2.5 1.1 2.2 2.6L13 9.7h5.3a1.7 1.7 0 011.7 2.1l-1.5 6.7A2 2 0 0116.5 20h-9"/>',
  sound: '<path d="M4.5 9.5v5h3.3L12.5 19V5L7.8 9.5z"/><path d="M15.8 9a4.2 4.2 0 010 6M18.3 6.5a7.7 7.7 0 010 11"/>', mute: '<path d="M4.5 9.5v5h3.3L12.5 19V5L7.8 9.5z"/><path d="M16 9.5l5 5M21 9.5l-5 5"/>',
  again: '<path d="M5.5 9.5A7.2 7.2 0 1112 19.2a7.2 7.2 0 01-6.7-4.5M5 4.8v4.9h4.9"/>', prev: '<path d="M12 19V5M5.5 11.5L12 5l6.5 6.5"/>', next: '<path d="M12 5v14M5.5 12.5L12 19l6.5-6.5"/>',
  share: '<path d="M4 12v7a1 1 0 001 1h14a1 1 0 001-1v-7M16 6l-4-4-4 4M12 2v13"/>',
  copy: '<rect x="9" y="9" width="11" height="11" rx="2"/><path d="M5 15H4a1 1 0 01-1-1V4a1 1 0 011-1h10a1 1 0 011 1v1"/>',
  walk: '<circle cx="13" cy="4.8" r="1.8"/><path d="M12.5 8.5l-1 6 3 2.3 1 3.7M11.5 14.5L9 20.5M8.5 12l1.2-3 2.8-.6 2 2.6 2.5.7"/>',
};
const tubeIcon = (k, s) => TI(TICON[k] || '', s);
function fmtViews(n) { n = n || 0; return n >= 1e6 ? (n / 1e6).toFixed(1) + 'M' : n >= 1000 ? (n / 1000).toFixed(n >= 10000 ? 0 : 1) + 'K' : String(n); }
const madeAgo = s => { const t = ago((s.made || 0) * 1000); return !t || t === 'just now' ? t : t + ' ago'; };
const durOf = s => { const n = Math.max(1, Math.round(s.secs || 0)); return Math.floor(n / 60) + ':' + String(n % 60).padStart(2, '0'); };
// a short upright, as on a shelf, on Skyrim.net's front page and on SkyBook
function shortThumb(s, who) {
  return `<div class="sthumb" data-key="sthumb:${esc(s.id)}" data-go="short:${esc(s.id)}"><img src="${esc(s.thumb)}" alt=""><span class="views">\u25B6 ${fmtViews(s.views)}</span><span class="dur">${durOf(s)}</span><div class="cap">${esc(s.title)}</div>${who ? `<small>${esc(s.who)}</small>` : ''}</div>`;
}
const chGo = who => `data-go="tube:ch:${encodeURIComponent(who)}"`;
// a card of the front page: the short on a wide frame, blurred out to its sides, and below it who, what and when
function tubeCard(s, noWho) {
  return `<div class="vcard" data-key="vcard:${esc(s.id)}" data-go="short:${esc(s.id)}"><div class="vt"><img class="bg" src="${esc(s.thumb)}" alt=""><img class="fg" src="${esc(s.thumb)}" alt=""><span class="dur">${durOf(s)}</span></div>
    <div class="vm">${noWho ? '' : `<span class="va" ${chGo(s.who)}>${av(s.who, 36)}</span>`}<div><b class="vtl">${esc(s.title)}</b>${noWho ? '' : `<span class="vw" ${chGo(s.who)}>${nt(s.who, { badge: false })}</span>`}<span class="vs">${fmtViews(s.views)} views${madeAgo(s) ? ' \u00b7 ' + esc(madeAgo(s)) : ''}</span></div></div></div>`;
}
// a row beside the player
function tubeRow(s) {
  return `<div class="vrow" data-key="vrow:${esc(s.id)}" data-go="short:${esc(s.id)}"><div class="vt"><img class="fg" src="${esc(s.thumb)}" alt=""><span class="dur">${durOf(s)}</span></div><div><b class="vtl">${esc(s.title)}</b><span class="vw">${esc(s.who)}</span><span class="vs">${fmtViews(s.views)} views${madeAgo(s) ? ' \u00b7 ' + esc(madeAgo(s)) : ''}</span></div></div>`;
}
const tubeHeat = s => (s.views || 0) * (1 + 0.04 * ((s.likes || 0) - (s.dislikes || 0))) / Math.pow(Math.max(1, (Date.now() / 1000 - (s.made || 0)) / 86400) + 1, 0.6);
const byHeat = list => [...list].sort((a, b) => tubeHeat(b) - tubeHeat(a));
const isFriend = who => friendRel(who) === 'friends';
function creators() {   // who films, the most watched first: { who, n, views }
  const m = new Map();
  S.shorts.forEach(s => { const k = lower(s.who), c = m.get(k) || { who: s.who, n: 0, views: 0 }; c.n++; c.views += s.views || 0; m.set(k, c); });
  return [...m.values()].sort((a, b) => b.views - a.views);
}
function tubeTags() {   // what the shorts are tagged with, the commonest first
  const m = new Map();
  S.shorts.forEach(s => (s.tags || []).forEach(t => { const k = lower(t); const c = m.get(k) || { t, n: 0 }; c.n++; m.set(k, c); }));
  return [...m.values()].sort((a, b) => b.n - a.n).map(c => c.t);
}
const hasTag = (s, tag) => (s.tags || []).some(t => lower(t) === lower(tag));
function tubeFind(q) {
  const words = lower(q).split(/\s+/).filter(Boolean);
  return S.shorts.filter(s => { const all = lower([s.title, s.who, s.place, s.line, (s.tags || []).join(' ')].join(' ')); return words.every(w => all.includes(w)); });
}
function tubeHead(r) {
  return `<div class="ttop"><div class="tleft"><button class="tib" data-act="tubemenu" title="Menu" aria-label="Menu">${tubeIcon('menu')}</button><span class="tl" data-go="tube:home">${tubeLogo(24)}<b>SkyTube</b></span></div>
    <form class="tsearch" data-form="tubesearch"><input name="q" aria-label="Search SkyTube" placeholder="Search" value="${r && r.v === 'search' ? esc(r.q) : ''}" autocomplete="off"><button title="Search" aria-label="Search">${tubeIcon('search', 22)}</button></form>
    <div class="tright">${themeBtn('tube')}<span class="tme" data-go="book:@you" title="Your SkyBook page">${av(S.player, 32)}</span></div></div>`;
}
function tubeSide(r) {
  const v = r.v || 'home', item = (k, icon, name) => `<button class="${v === k ? 'on' : ''}" data-go="tube:${k}" title="${name}">${tubeIcon(icon)}<span>${name}</span></button>`;
  const list = creators(), newest = S.shorts[0];
  return `<nav class="tside">${item('home', 'home', 'Home')}${newest ? `<button class="${v === 'short' ? 'on' : ''}" data-go="short:${esc(newest.id)}" title="Shorts">${tubeIcon('reel')}<span>Shorts</span></button>` : ''}${item('trend', 'trend', 'Trending')}
    <div class="wide"><hr>${item('friends', 'friends', 'Friends')}${item('liked', 'liked', 'Liked shorts')}
    ${list.length ? `<hr><h4>Creators</h4>${list.slice(0, 10).map(c => `<button class="${v === 'ch' && lower(r.who) === lower(c.who) ? 'on' : ''}" ${chGo(c.who)}>${av(c.who, 24)}<span>${esc(c.who)}</span></button>`).join('')}` : ''}
    <hr><h4>More from the network</h4><button data-go="tab:home"><i>S</i><span>Skyrim.net</span></button><button data-go="tab:skybook"><i>s</i><span>SkyBook</span></button><button data-go="tab:world"><i>W</i><span>World chat</span></button></div></nav>`;
}
const tubeGrid = (list, noWho) => `<div class="vgrid">${list.map(s => tubeCard(s, noWho)).join('')}</div>`;
const tubeNone = (h, p) => `<div class="tempty">${tubeLogo(64)}<h2>${h}</h2><p>${p}</p></div>`;
function tubeBody(r) {
  const v = r.v || 'home', all = S.shorts;
  if (v === 'ch') return tubeChannel(r);
  if (!all.length) return tubeNone('No shorts yet', 'Nobody has filmed a short yet. When people of the channel film one, it shows here, and on their SkyBook page.');
  const chip = (go, name, on) => `<button class="${on ? 'on' : ''}" data-go="${go}">${esc(name)}</button>`;
  const chips = `<div class="chips">${chip('tube:home', 'All', v === 'home')}${chip('tube:trend', 'Trending', v === 'trend')}${chip('tube:friends', 'Friends', v === 'friends')}${tubeTags().slice(0, 12).map(t => chip('tube:tag:' + encodeURIComponent(t), t.replace(/^#/, ''), v === 'tag' && lower(r.tag) === lower(t))).join('')}</div>`;
  if (v === 'trend') return `${chips}<h2 class="th">Trending in Skyrim</h2>${tubeGrid(byHeat(all).slice(0, 24))}`;
  if (v === 'tag') { const l = all.filter(s => hasTag(s, r.tag)); return `${chips}<h2 class="th">${esc(r.tag)} <small>${plural(l.length, 'short')}</small></h2>${tubeGrid(l)}`; }
  if (v === 'friends') { const l = all.filter(s => isFriend(s.who)); return `${chips}<h2 class="th">From your friends</h2>${l.length ? tubeGrid(l) : `<p class="tnote">None of your friends has filmed a short yet. The list is the same as on SkyBook: add someone on either site.</p>`}`; }
  if (v === 'liked') { const l = all.filter(s => s.vote > 0); return `<h2 class="th">Liked shorts</h2>${l.length ? tubeGrid(l) : `<p class="tnote">Shorts you like are kept here.</p>`}`; }
  if (v === 'search') {
    const l = tubeFind(r.q), who = creators().filter(c => lower(c.who).includes(lower(r.q)));
    return `<h2 class="th">${plural(l.length, 'result')} for \u201C${esc(r.q)}\u201D</h2>${who.slice(0, 3).map(c => `<div class="chrow" ${chGo(c.who)}>${av(c.who, 88)}<div><b>${nt(c.who)}</b><span class="vs">${plural(c.n, 'short')} \u00b7 ${fmtViews(c.views)} views</span></div></div>`).join('')}${l.length ? tubeGrid(l) : `<p class="tnote">Try a name, a place, a tag or a word of a title.</p>`}`;
  }
  // the front page: what is worth watching, a shelf of the newest among it, then the rest
  const top = byHeat(all), lead = top.slice(0, 8), rest = all.filter(s => !lead.includes(s));
  if (rest.length < 3) return chips + tubeGrid(top);
  return `${chips}${tubeGrid(lead)}<section class="tshelf"><h2>${tubeIcon('reel', 26)} New shorts</h2><div class="sgrid">${rest.slice(0, 8).map(s => shortThumb(s, true)).join('')}</div></section>${rest.length > 8 ? tubeGrid(rest.slice(8)) : ''}`;
}
function tubeChannel(r) {
  const key = lower(r.who), mine = S.shorts.filter(s => lower(s.who) === key), P = personOf(r.who), name = (mine[0] || {}).who || r.who;
  const views = mine.reduce((n, s) => n + (s.views || 0), 0), sort = r.sort || 'new';
  const list = sort === 'pop' ? [...mine].sort((a, b) => (b.views || 0) - (a.views || 0)) : sort === 'old' ? [...mine].reverse() : mine;
  const cbg = OcCos.bgCss(P.cos), sortBtn = (k, n) => `<button class="${k === sort ? 'on' : ''}" data-go="tube:ch:${encodeURIComponent(name)}:${k}">${n}</button>`;
  return `<div class="chan"><div class="chb"${cbg ? ` style="background:${cbg}"` : ''}>${!cbg && mine[0] ? `<img src="${esc(mine[0].thumb)}" alt="">` : ''}</div>
    <div class="chh">${av(name, 140)}<div><h1>${nt(name)}</h1><p>${[P.title || P.role, plural(mine.length, 'short'), fmtViews(views) + ' views'].filter(Boolean).map(esc).join(' \u00b7 ')}</p><div class="chbtn">${S.friends.on !== false && P.group !== 'divine' && !isYou(name) ? friendBtns(name) : ''}<button class="sec" ${goP(name)}>SkyBook page</button></div></div></div>
    <div class="chips">${sortBtn('new', 'Latest')}${sortBtn('pop', 'Popular')}${sortBtn('old', 'Oldest')}</div>
    ${list.length ? `<div class="sgrid">${list.map(s => shortThumb(s, false)).join('')}</div>` : `<p class="tnote">${esc(name)} has not filmed a short yet.</p>`}</div>`;
}
function tubeWatch(s, i) {   // one short in the player, the ones around it a step away
  const prev = S.shorts[i - 1], next = S.shorts[i + 1], act = (k, icon, n, on, attrs) => `<button class="ra${on ? ' on' : ''}" ${attrs}><i class="${k}">${tubeIcon(icon, 24)}</i><span>${n}</span></button>`;
  const theirs = S.shorts.filter(x => x !== s && lower(x.who) === lower(s.who)).slice(0, 3);
  const after = S.shorts.slice(i + 1).concat(S.shorts.slice(0, i)).filter(x => !theirs.includes(x)).slice(0, 8);
  const vote = v => `data-act="shortVote" data-id="${esc(s.id)}" data-v="${v}"`;
  const rxMap = s.reacts || {}, myRx = new Set(s.myReacts || []), quickEmos = ['👍', '❤️', '😂', '🔥', '😮', '👏', '💀', ':sweetroll:', ':fusrodah:', ':dragon:'];
  const customEmos = typeof OcEmo !== 'undefined' && OcEmo.list ? OcEmo.list().slice(0, 6).map(x => ':' + x.code + ':') : [];
  const rxShown = Object.keys(rxMap).filter(k => rxMap[k] > 0);
  const rxBar = `<div class="trxs"><div class="trx-pills">${rxShown.map(e => `<button class="trx${myRx.has(e) ? ' on' : ''}" data-act="shortReact" data-id="${esc(s.id)}" data-e="${esc(e)}" title="Toggle reaction">${OcCos.artHtml(esc(e))} <b>${rxMap[e]}</b></button>`).join('')}</div>
    <div class="trx-add"><span class="vs">React:</span>${quickEmos.concat(customEmos).map(e => `<button class="trxq${myRx.has(e) ? ' on' : ''}" data-act="shortReact" data-id="${esc(s.id)}" data-e="${esc(e)}" title="React ${esc(e)}">${OcCos.artHtml(esc(e))}</button>`).join('')}</div></div>`;
  const cmts = s.comments || [];
  const cmtBox = `<div class="tcmts"><h3>Comments <small>(${cmts.length})</small></h3>
    <form class="tcmt-form" data-form="tubeComment" data-id="${esc(s.id)}">
      <div class="tcmt-row"><input name="t" placeholder="Add a comment or post (supports emojis & links)..." autocomplete="off" maxlength="400"><button type="submit">Post</button></div>
      <div class="tcmt-emos">${['😂', '🔥', '❤️', '👍', '👏', '😮', '💀', ':sweetroll:', ':cheese:', ':dragon:'].map(e => `<button type="button" data-act="shortEmoIns" data-e="${esc(e)}" title="Insert ${esc(e)}">${OcCos.artHtml(esc(e))}</button>`).join('')}</div>
    </form>
    <div class="tcmt-list">${cmts.length ? [...cmts].reverse().map(c => `<div class="tcmt"><span class="tcmt-av" ${goP(c.who)}>${av(c.who, 30)}</span><div class="tcmt-body"><div class="tcmt-h"><b ${goP(c.who)}>${nt(c.who, { badge: false })}</b><span class="vs">${c.at ? esc(ago(c.at * 1000) === 'just now' ? 'just now' : ago(c.at * 1000) + ' ago') : ''}</span></div><span class="tcmt-txt">${cosText(c.who, wordsHtml(c.text))}</span></div></div>`).join('') : `<p class="tnote">No comments yet. Be the first to comment or react!</p>`}</div></div>`;
  return `<div class="sp" data-short="${esc(s.id)}">
    <div class="stage"><img class="fr" src="${esc(s.base)}f0000.jpg" alt=""><canvas class="fr" width="720" height="1280"></canvas><div class="txs"></div><div class="cc"></div><div class="bar" style="width:0"></div></div>
    <div class="rail">${act('votes up', 'up', fmtViews(s.likes), s.vote > 0, vote(1) + ' title="Like"')}${act('votes down', 'up', fmtViews(s.dislikes), s.vote < 0, vote(-1) + ' title="Dislike"')}
      <button class="ra" data-act="shortShare" data-id="${esc(s.id)}" data-url="http://skyrim.net/skytube/${esc(s.id)}" data-title="${esc(s.title || (s.who + '\u2019s short'))}" title="Share to chat or SkyBook"><i>${tubeIcon('share', 22)}</i><span>Share</span></button>
      <button class="ra" data-act="shortCopy" data-id="${esc(s.id)}" title="Copy http:// link"><i>${tubeIcon('copy', 22)}</i><span>Link</span></button>
      <button class="ra" data-act="shortSound" title="Sound"><i>${tubeIcon(shortMuted ? 'mute' : 'sound', 24)}</i><span>Sound</span></button>${act('', 'again', 'Again', false, 'data-act="shortRestart" title="From the start"')}
      <span class="gap"></span><button class="ra step" ${prev ? `data-go="short:${esc(prev.id)}"` : 'disabled'} title="Newer" aria-label="Newer"><i>${tubeIcon('prev', 24)}</i></button><button class="ra step" ${next ? `data-go="short:${esc(next.id)}"` : 'disabled'} title="Older" aria-label="Older"><i>${tubeIcon('next', 24)}</i></button></div>
    <div class="side"><h1>${esc(s.title)}</h1>
      <div class="chl"><div class="who" ${chGo(s.who)}>${av(s.who, 40)}<div><b>${nt(s.who, { badge: false })}</b><span class="vs">${plural(theirs.length ? S.shorts.filter(x => lower(x.who) === lower(s.who)).length : 1, 'short')}</span></div></div>${S.friends.on !== false && personOf(s.who).group !== 'divine' ? `<div class="chbtn">${friendBtns(s.who)}</div>` : ''}</div>
      <div class="desc"><b>${fmtViews(s.views)} views${madeAgo(s) ? ' \u00b7 ' + esc(madeAgo(s)) : ''}</b>${s.tags && s.tags.length ? ` ${s.tags.map(t => `<a data-go="tube:tag:${encodeURIComponent(t)}">${esc(t)}</a>`).join(' ')}` : ''}
        ${s.line ? `<p>\u201C${esc(s.line)}\u201D</p>` : ''}<p class="vs">${[s.place ? 'Filmed at ' + s.place + (s.when ? ', ' + s.when : '') : s.when ? 'Filmed ' + s.when : '', s.walk ? 'filmed walking' : '', s.audio ? 'their own voice and the place, as their resonator heard it' : 'no sound: Skyrim\u2019s sound is recorded on Windows 11'].filter(Boolean).map(esc).join(' \u00b7 ')}</p></div>
      ${rxBar}${cmtBox}
      ${theirs.length ? `<h3>More from ${esc(s.who)}</h3>${theirs.map(tubeRow).join('')}` : ''}${after.length ? `<h3>Up next</h3>${after.map(tubeRow).join('')}` : ''}</div></div>`;
}
function pageTube(r) {
  let body;
  if (r.v === 'short') {
    const i = S.shorts.findIndex(s => s.id === r.id);
    body = i >= 0 ? tubeWatch(S.shorts[i], i) : `<div class="tempty"><h2>This short is gone</h2><p>It was deleted, or older ones made room for newer.</p><button class="btn" data-go="tube:home">All shorts</button></div>`;
  } else body = `<div class="tin">${tubeBody(r)}</div>`;
  return `<div class="tube ${THEME.tube}${(r.v === 'short' ? !tubeWide : tubeMini) ? ' mini' : ''}">${tubeHead(r)}<div class="tmain">${tubeSide(r)}${body}</div></div>`;
}
// A step to the short before or after with the wheel over the player, or the arrow keys.
let tubeStepAt = 0;
function tubeStep(by) {
  const r = cur && cur.hist[cur.hi]; if (!r || r.p !== 'tube' || r.v !== 'short' || Date.now() - tubeStepAt < 450) return false;
  const s = S.shorts[S.shorts.findIndex(x => x.id === r.id) + by]; if (!s || !S.shorts.some(x => x.id === r.id)) return false;
  tubeStepAt = Date.now();
  go(cur, { p: 'tube', v: 'short', id: s.id });
  return true;
}
