// ===================================================================================================================
// The sites: Skyrim.net (Home), World chat, SkyBook, SkyTube, and Oculory's own Settings and About. Each page is drawn
// from S (30_live.js) and drawn again when what it shows changes.
// ===================================================================================================================
const THEME = { home: 'dark', book: 'dark', tube: 'dark' };
const themeBtn = site => `<button class="thm" data-act="theme" data-s="${site}" title="${THEME[site] === 'dark' ? 'Light mode' : 'Dark mode'}" aria-label="Dark or light mode">${THEME[site] === 'dark' ? '\u2600' : '\u263E'}</button>`;
const goP = (name, sec) => `data-go="p:${encodeURIComponent(name)}${sec ? ':' + sec : ''}"`;
const empty = t => `<p class="npcnote">${esc(t)}</p>`;
function ago(ms) {
  if (!ms) return '';
  const s = Math.max(0, (Date.now() - ms) / 1000);
  if (s < 60) return 'just now';
  if (s < 3600) return Math.floor(s / 60) + ' min';
  if (s < 86400) return Math.floor(s / 3600) + ' h';
  return Math.floor(s / 86400) + ' d';
}
// 2.6.6: somebody called stands there by the name alone, in blue, as on Discord
let nmKey = '', nmBy = {};
function nameAt(rest) {   // the longest name of the channel these words begin with, '' none
  const key = S.rev + '|' + S.roster.size + '|' + S.people.length + '|' + S.player;
  if (key !== nmKey) {
    nmKey = key; nmBy = {};
    [...[...S.roster.values()].map(r => r.name), ...S.people.map(p => p.name), S.player].filter(Boolean).forEach(n => { const k = lower(n).split(/\s/)[0]; (nmBy[k] = nmBy[k] || []).push(n); });
    Object.values(nmBy).forEach(l => l.sort((x, y) => y.length - x.length));
  }
  const low = lower(rest), first = (/^[^\s.,!?;:)"]+/.exec(low) || [''])[0];
  return [first, first.replace(/'s?$/, '')].reduce((got, k) => got || (nmBy[k] || []).find(n => low.startsWith(lower(n)) && !/\w/.test(low.charAt(n.length))) || '', '');
}
function textHtml(t) {
  const s = String(t), rx = /(^|[^\w@#])([@#])([^\s@#.,!?;:)"']+)/g;
  let out = '', last = 0, m;
  const plain = x => OcCos.artHtml(esc(x));
  while ((m = rx.exec(s)) !== null) {
    const at = m.index + m[1].length, who = m[2] === '@' ? nameAt(s.slice(at + 1)) : '';
    if (m[2] === '#' && m[3].length < 2) continue;
    const end = who ? at + 1 + who.length : at + 1 + m[3].length;
    out += plain(s.slice(last, at)) + (m[2] === '#' ? `<span class="htag">${esc(s.slice(at, end))}</span>` : who ? `<b class="at" data-who="${esc(who)}">${esc(who)}</b>` : `<b class="at">${esc(/^[a-z]/.test(m[3]) ? '@' + m[3] : m[3])}</b>`);
    last = rx.lastIndex = end;
  }
  return out + plain(s.slice(last));
}
const postsOf = name => [...S.posts.values()].filter(p => lower(p.who) === lower(name)).reverse();
const plural = (n, one, many) => n + ' ' + (n === 1 ? one : many || one + 's');
const kindLabel = k => ({ portrait: 'Picture', selfie: 'Selfie', photo: 'Photo', eye: 'Eye picture' }[k] || 'Picture');

// ---- reactions and comments under a post -----------------------------------------------------------------------------
const SHARE_SVG = '<svg viewBox="0 0 24 24" width="14" height="14" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><circle cx="18" cy="5" r="3"/><circle cx="6" cy="12" r="3"/><circle cx="18" cy="19" r="3"/><line x1="8.59" y1="13.51" x2="15.42" y2="17.49"/><line x1="15.41" y1="6.51" x2="8.59" y2="10.49"/></svg>';
const LINK_SVG = '<svg viewBox="0 0 24 24" width="14" height="14" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M10 13a5 5 0 0 0 7.54.54l3-3a5 5 0 0 0-7.07-7.07l-1.72 1.71"/><path d="M14 11a5 5 0 0 0-7.54-.54l-3 3a5 5 0 0 0 7.07 7.07l1.71-1.71"/></svg>';
function shareBtnHtml(url, title, site) {
  return `<button type="button" class="share-btn" data-act="shareMenu" data-url="${esc(url)}" data-title="${esc(title || '')}" data-site="${esc(site || 'skybook')}" title="Share to chat or another site">${SHARE_SVG}Share</button>`;
}
function reactsHtml(id, compact, noShare) {
  const R = reactRow(id);
  const chips = R.list.map(x => `<button class="rx${R.mine === x.e ? ' mine' : ''}" data-act="react" data-id="${id}" data-e="${esc(x.e)}" title="${esc(x.who.map(w => w || S.player).join(', '))}">${OcCos.artHtml(x.e)} ${x.n}</button>`).join('');
  const mine = (S.posts.get(+id) || {}).you;
  const add = S.reactions ? `<span class="rxadd"><button class="rx plus" data-act="rxpick" data-id="${id}" title="${mine ? 'Add a reaction' : 'Add a reaction, or hype'}">${compact ? pIc('smile') : '\u263A+'}</button></span>` : '';
  const post = !compact && !noShare ? S.posts.get(+id) : null;
  const share = post ? shareBtnHtml('http://skyrim.net/skybook/post/' + post.id, (post.who || 'SkyBook') + '\u2019s post', 'skybook') : '';
  return compact ? (chips ? `<div class="re">${chips}${add}</div>` : '') : `<div class="stats"><span class="emo">${chips || '<span class="none">No reactions yet</span>'}${add}</span><span class="stats-r"><span>${plural((S.comments.get(id) || []).length, 'comment')}</span>${share}</span></div>`;
}
function commentsHtml(id) {
  const list = S.comments.get(id) || [];
  return `<div class="cmts">${list.map(c => `<div class="cmt">${av(c.who, 32)}<div><b ${goP(c.who)}>${nt(c.who, { badge: false })}</b><span${lexAt(c)}>${cosText(c.who, wordsHtml(c.text))}</span></div></div>`).join('')}
    ${S.world ? `<form class="cmtform" data-form="comment" data-id="${id}">${av(S.player, 32)}<input name="t" placeholder="Write a comment..." autocomplete="off" aria-label="Write a comment"></form>` : ''}</div>`;
}
function picsHtml(p) {
  if (!p.pics.length) return '';
  const n = p.pics.length;
  return `<div class="imgs ${n === 1 ? 'one' : ''}">${p.pics.map((o, i) => `<figure class="pf${n === 3 && i === 0 ? ' tall' : ''}"><img src="${picS(o.f)}" alt="${esc(o.d || '')}" data-go="lb:${p.id}:${i}" loading="lazy">${i === 0 && p.cap ? `<figcaption class="meme">${esc(p.cap)}</figcaption>` : ''}</figure>`).join('')}</div>`;
}
function postHtml(p) {
  const P = personOf(p.who), sub = [KINDS[p.type] || 'Chat', ago(p.time)].filter(Boolean).join(' \u00b7 ');
  return `<article class="card post" data-post="${p.id}"><div class="ph">${av(p.who, 40)}<div><b ${goP(p.who)}>${nt(p.who)}</b><span>${esc(sub)}${P.role && !p.you ? ' \u00b7 ' + esc(P.title || P.role) : ''}</span></div></div>
    ${p.text ? `<div class="body"${lexAt(p)}>${cosText(p.who, wordsHtml(p.text))}${p.edited ? '<span class="edited"> (edited)</span>' : ''}</div>` : ''}${dealSlot(p)}${picsHtml(p)}
    ${reactsHtml(p.id)}${commentsHtml(p.id)}</article>`;
}

// ---- Skyrim.net home -------------------------------------------------------------------------------------------------
function trending(n) {
  const score = p => reactRow(p.id).total * 2 + (S.comments.get(p.id) || []).length * 3 + (p.pics.length ? 2 : 0);
  return [...S.posts.values()].filter(p => p.type !== 'news' && p.type !== 'system').sort((a, b) => score(b) - score(a) || b.time - a.time).slice(0, n);
}
// 2.1.1: the Network's news shows its painted emblem (avatars/emblem_news.png, the chatbox's News avatar); other lines
// of the Network keep the plain mark
const netMark = t => t === 'news' ? '<img class="netmark netimg" src="avatars/emblem_news.png" alt="">' : '<span class="netmark">\u25C9</span>';
function meetingsBox() {
  const list = S.meetings || [];
  if (!list.length) return '';
  return `<section class="meetbox" data-key="home:meetings">
    <div class="mh"><h2 style="margin:0">Upcoming meetings <small>arranged in whispers or with /meet</small></h2></div>
    <div class="meetlist">${list.map(m => `<div class="meetrow" data-key="meet:${m.id}"><span ${goP(m.who)}>${av(m.who, 36)}</span><div class="meeti"><b ${goP(m.who)}>${nt(m.who, { badge: false })}</b><span>at <b>${esc(m.place)}</b> \u00b7 ${esc(m.eta)}</span><small>${m.state === 'waiting' ? 'Waiting for you there' : m.state === 'traveling' ? 'On the way' : 'Scheduled for ' + esc(m.clock)}${m.intel ? ' \u00b7 IntelEngine' : ''}</small></div><span class="mpill ${esc(m.state)}">${esc(m.state)}</span><button class="sec" data-act="meetCancel" data-id="${m.id}" title="Cancel this meeting">Cancel</button></div>`).join('')}</div>
  </section>`;
}
function pageHome() {
  const news = S.lines.filter(l => l.type === 'news' || l.type === 'hardcore').slice(-8).reverse();
  const top = trending(8), lead = top.find(p => p.pics.length);
  const known = S.people.filter(p => p.avatar && p.group !== 'divine').slice(0, 8);
  const renowned = [...S.people].filter(p => p.renown).sort((a, b) => b.renown - a.renown).slice(0, 6);
  const count = S.roster.size;
  return `<div class="home ${THEME.home}">
  <header class="hero" data-key="home:hero" style="--bgimg:url(${photo({ scene: 'vista', seed: 21, w: 1200, h: 420 })})">
    <div class="mast"><div class="logo">Skyrim<em>.net</em></div><div class="date"><b>The resonance network</b>${count ? count + ' people in World chat' : 'World chat is quiet'}${S.world ? '' : ' \u00b7 World chat is off'}</div></div>
    <form class="search" data-form="search"><input name="q" aria-label="Search Skyrim.net" placeholder="Search people and posts"><button>Search</button></form>
  </header>
  <nav class="sites">${[['tab:games', 'Quests and challenges'], ['tab:store', 'Storefronts'], ['tab:jobs', 'Jobs & Services'], ['tab:mods', 'The moderators'], ['tab:cases', 'Resolution Center'], ['tab:hall', 'The Hall of Echoes'], ['tab:world', 'World chat'], ['tab:skybook', 'SkyBook'], ['tab:skytube', 'SkyTube'], ['fl:featured', 'Flare'], ['lex:', 'The Lexicon']].map(([g, n]) => `<button data-go="${g}">${n}</button>`).join('')}</nav>
  ${todayBox()}${meetingsBox()}
  <div class="wrap"><main><div class="herald">
    <h2>The Resonance Herald <small>news from World chat</small></h2>
    ${lead ? `<article class="lead" data-key="lead:${lead.id}:${esc(lead.pics[0].f)}" data-go="lb:${lead.id}:0"><img src="${picS(lead.pics[0].f)}" alt=""><div class="tx"><div class="kick">${esc(KINDS[lead.type] || 'Chat')} \u00b7 ${esc(lead.who)}</div><h3>${esc(lead.cap || plainWords(lead.text).slice(0, 90) || 'A picture everyone is looking at')}</h3><p>${esc(lead.pics[0].d || '')}</p></div></article>` : ''}
    <div class="news">${news.length ? news.map(l => `<div class="nitem" data-key="news:${l.lid || l.id || l.time}"><div class="av">${l.who ? av(l.who, 44) : netMark(l.type)}</div><div><div class="t">${l.who ? `<b ${goP(l.who)}>${esc(l.who)}</b> ` : ''}${textHtml(l.text)}</div><div class="m">${esc(KINDS[l.type])} \u00b7 ${esc(ago(l.time))}</div></div></div>`).join('') : empty('No news yet. The network reports deeds, deaths and quests as they happen.')}</div>
    </div><div class="mods">${gamesBox()}<section class="mod"><div class="mh"><h2 style="margin:0">Talked about <small>the posts with the most reactions</small></h2><button class="open" data-go="tab:world">Open World chat</button></div>
      ${top.length ? `<div class="tposts">${top.slice(0, 5).map(p => `<div class="tpost" data-key="tpost:${p.id}" ${p.pics.length ? `data-go="lb:${p.id}:0"` : goP(p.who)}>${p.pics.length ? `<img src="${picS(p.pics[0].f)}" alt="">` : av(p.who, 56)}<div><b>${nt(p.who)}</b><span>${esc((p.cap ? p.cap + ' \u2014 ' : '') + plainWords(p.text)).slice(0, 140)}</span><small>${plural(reactRow(p.id).total, 'reaction')} \u00b7 ${plural((S.comments.get(p.id) || []).length, 'comment')}</small></div></div>`).join('')}</div>` : empty('Nothing has been posted since you loaded.')}</section>
    <section class="mod"><div class="mh"><h2 style="margin:0">${tubeLogo(26)} SkyTube <small>shorts from all over Skyrim</small></h2><button class="open" data-go="tab:skytube">Open SkyTube</button></div>
      ${S.shorts.length ? `<div class="shelf">${S.shorts.slice(0, 8).map(s => shortThumb(s, true)).join('')}</div>` : empty('No shorts yet.')}</section>
    <section class="mod"><div class="mh"><h2 style="margin:0"><span style="color:#8fb7e6">sky</span>book <small>people of the channel</small></h2><button class="open" data-go="tab:skybook">Open SkyBook</button></div>
      ${known.length ? `<div class="people">${known.map(p => `<button class="pcard" data-key="pcard:${esc(p.name)}" ${goP(p.name)}>${av(p.name, 64)}<div><b>${nt(p.name)}</b>${esc(p.title || p.role || GROUPS[p.group] || '')}</div></button>`).join('')}</div>` : empty('Faces appear once Phantasm has taken a portrait of someone (Oculory > Pictures).')}</section>
  </div></main>
  <aside class="side">
    <div class="box"><h2>Most renowned</h2>${renowned.length ? renowned.map(p => `<div class="row" ${goP(p.name)}><span>${nt(p.name, { badge: false })}</span><span>${p.renown} renown</span></div>`).join('') : '<p style="margin:0;color:#bcd0da">Nobody has earned renown yet.</p>'}</div>
    <div class="box"><h2>You</h2><div class="row" data-go="book:@you"><span>${nt(S.player)}</span><span>${S.you.flare ? esc(FLARE_NAMES[S.you.flare]) : 'no flare yet'}</span></div><p style="margin:8px 0 0;color:#bcd0da">${S.you.score || 0} renown and standing${S.you.next ? ' \u00b7 ' + (S.you.next - (S.you.score || 0)) + ' to the next tier' : ''}</p></div>
    <div class="box"><h2>New here?</h2><div class="row" data-go="lex:"><span>The Lexicon</span><span>How all of this works</span></div><div class="row" data-go="tab:games"><span>Quests and challenges</span><span>What the gods want today</span></div><div class="row" data-go="tab:hall"><span>The Hall of Echoes</span><span>Everyone who ever won</span></div><div class="row" data-go="tab:mods"><span>The moderators</span><span>Who moderates today, and who is cursed</span></div></div>
    <div class="box"><h2>Flare</h2><div class="row" data-go="fl:featured"><span>${FL_SPARK}${(FL.state.points || 0).toLocaleString('en-GB')} points</span><span>Open the market</span></div>${FL.state.season ? `<p style="margin:8px 0 0;color:#ffcf8a">${esc(FL.state.season.name)} wares are on sale.</p>` : ''}</div>
    <div class="box"><h2>Oculory</h2><p style="margin:0;color:#bcd0da">${keyText()} opens and closes this window; Escape closes it too. Pages open as tabs beside this one.</p></div>
  </aside></div></div>`;
}
function tubeLogo(h = 26) { return `<svg viewBox="0 0 34 26" style="height:${h}px;width:auto;vertical-align:-5px" aria-hidden="true"><path d="M3 2h28v13c0 5-6 8-14 10C9 23 3 20 3 15z" fill="#d8352a"/><path d="M13 7.5l9 5.5-9 5.5z" fill="#fff"/></svg>`; }

// ---- World chat ---------------------------------------------------------------------------------------------------------
let wcChan = 'all', wcType = 'chat';
const WC_LINES = 100, FEED_POSTS = 30;
let wcShown = WC_LINES, bookShown = FEED_POSTS;   // 2.6.1: the newest, and more when asked (a thousand lines took the engine a third of a second at every change)
const CHANS = [['all', 'World'], ['chat', 'Chat'], ['trade', 'Trade'], ['lfm', 'LFM'], ['lfg', 'LFG'], ['defense', 'Defense'], ['guild', 'Recruit'], ['news', 'News'], ['faction', 'Faction'], ['party', 'Party']];
const TYCOL = { chat: '#e8dcc4', trade: '#ff9a52', lfm: '#66e6d2', lfg: '#8cc8ff', defense: '#ff7a66', guild: '#7fe38a', news: '#ffd36e', hardcore: '#ff4a4a', system: '#a89a80', party: '#aaaaff', faction: '#40ff40' };
// 2.0.0: each chat type's words in its own colour, as in the chatbox (ordinary chat keeps the page's own)
const TXTCOL = { trade: '#e8915a', lfm: '#7fe8d6', lfg: '#9fd0ff', defense: '#ff8f7a', guild: '#92e89b', news: '#f6d98a', hardcore: '#ffb0a6', party: '#c4c4ff', faction: '#8cff8c' };
// 2.0.4: a reply's quote above it: a small picture, the writer in their flare (the chatbox's gear page decides), the post's
// own words in as many lines as the chatbox shows; a click finds the post (the picture opens it).
function quoteHtml(l) {
  const Q = S.quote || { rows: 2, flare: true }, rows = Math.min(6, Math.max(1, +Q.rows || 2));
  const who = l.reWho || 'the Network';
  const name = l.reWho && Q.flare !== false ? nt(l.reWho, { badge: false, cls: 'qn' }) : `<b class="qn">${esc(who)}</b>`;
  // the words plain (no chat-effect background), only the writer's emoji pack; the name alone keeps its flare
  const said = passedOn(l.reWords);
  const words = said ? (l.reWho ? OcCos.emojiHtml(marks(said), personOf(l.reWho).cos) : marks(said)) : esc(l.rePic ? who + '\u2019s picture' : l.reText || '');
  const img = l.rePic ? `<img class="qp" src="${picS(l.rePic)}" alt=""${S.posts.has(l.re) ? ` data-go="lb:${l.re}:0"` : ''}>` : '';
  const title = esc((l.rePic ? l.reText : l.reWords || l.reText) || '');
  // 2.6.6: over the name, on one line, a hook from the face to it, as on Discord (the chatbox's gear page: What it answers)
  if (Q.style !== 'block') return `<div class="qd" data-act="hlpost" data-id="${l.re}" title="${title}">${l.reWho ? av(l.reWho, 18) : netMark('news')}<b class="qn">${name}</b><span class="qt">${words}</span>${img}</div>`;
  return `<div class="quote" data-act="hlpost" data-id="${l.re}" style="--qr:${rows}" title="${title}">${img}<div class="qb"><div class="qh">\u21AA ${name}</div><div class="qt">${words}</div></div></div>`;
}
// 2.2.1: nothing but emojis: drawn big, as on Discord
const onlyEmojis = t => { const s = String(t).replace(/:([a-z][a-z0-9_-]{2,23}):/gi, (all, c) => { const k = c.toLowerCase().replace(/[_-]/g, ''); return OcCos.SKYRIM[k] || OcEmo.has(k) ? '\u2B50' : all; }), n = (s.match(/\p{Extended_Pictographic}/gu) || []).length; return n > 0 && n <= 12 && !/\S/.test(s.replace(/[\p{Extended_Pictographic}\uFE0F\u200D\u{1F3FB}-\u{1F3FF}]/gu, '')); };
let wcRe = 0;   // the post the next message answers
const mentionsYou = l => !l.you && !!S.player && ((l.re && lower(l.reWho) === lower(S.player)) || lower(l.text).includes('@' + lower(S.player)));   // 2.6.6
// 2.6.4: what you type goes to the channel you look at. (It went out as what the list beside the box said, Chat, whatever
// channel was open, and the engine drew that list white on white.) In World, and in News, you pick; a pick elsewhere takes
// you to that channel, where your line will stand.
let wcMenu = false;
const WC_SAY = CHANS.filter(c => c[0] !== 'all' && c[0] !== 'news');
const wcSay = () => wcType === 'party' ? 'Message your party' : wcType === 'faction' ? 'Message your faction' : 'Message #' + (KINDS[wcType] || wcType);   // 2.6.6: as Discord's
const tyPick = () => `<span class="tyw"><button type="button" class="tyb" data-act="wcty" title="Where it goes" style="color:${TYCOL[wcType] || '#ddd'}">${esc(KINDS[wcType] || 'Chat')} \u25BE</button>${wcMenu ? `<span class="tym">${WC_SAY.map(([c, n]) => `<button type="button" class="${c === wcType ? 'on' : ''}" data-act="wctype" data-c="${c}" style="color:${TYCOL[c] || '#ddd'}">${n}</button>`).join('')}</span>` : ''}</span>`;
function lineHtml(l) {
  const quote = l.re ? quoteHtml(l) : '';
  const pics = l.pics.length ? `<div class="wpics">${l.pics.map((o, i) => `<img class="pic" src="${picS(o.f)}" alt="${esc(o.d || '')}" title="${esc(o.d || '')}" ${l.id ? `data-go="lb:${l.id}:${i}"` : ''}>`).join('')}${l.cap ? `<div class="wcap">${esc(l.cap)}</div>` : ''}</div>` : '';
  const tag = l.type === 'party' || l.type === 'faction' ? l.label : KINDS[l.type] || 'Chat';
  const above = quote && (S.quote || {}).style !== 'block', editing = l.id && wcp.ed === l.id;
  return `<div class="msg${above ? ' hasq' : ''}${mentionsYou(l) ? ' tome' : ''}" data-line="${l.lid}"${l.id ? ` data-post="${l.id}"` : ''}>${above ? quote : ''}${l.who ? av(l.who, 36) : netMark(l.type)}<div><span class="ty" style="color:${TYCOL[l.type] || '#ddd'}">[${esc(tag)}]</span>${l.who ? `<span class="n" ${goP(l.who)}>${nt(l.who)}</span>` : '<span class="n">The Network</span>'}<span class="t">${esc(ago(l.time))}</span>
    ${above ? '' : quote}${editing ? editHtml(l) : l.text ? `<div${lexAt(l)} class="txw${onlyEmojis(l.text) ? ' jumbo' : ''}"${TXTCOL[l.type] ? ` style="color:${TXTCOL[l.type]}"` : ''}>${l.who ? cosText(l.who, wordsHtml(l.text)) : wordsHtml(l.text)}${l.edited ? '<span class="edited"> (edited)</span>' : ''}</div>` : ''}${wcChan !== 'trade' && S.shows && S.shows.cards === false && S.trade && S.trade.on ? '' : dealSlot(l)}${pics}${l.id ? reactsHtml(l.id, true) : ''}</div></div>`;
}
function pageWorld() {
  const list = S.lines.filter(l => wcChan === 'all' ? true : wcChan === 'news' ? (l.type === 'news' || l.type === 'hardcore') : l.type === wcChan);
  const early = Math.max(0, list.length - wcShown);
  const count = t => S.lines.filter(l => t === 'all' || l.type === t || (t === 'news' && l.type === 'hardcore')).length;
  const online = [...S.roster.values()].filter(r => r.group !== 'divine').sort((a, b) => (b.flare || 0) - (a.flare || 0) || a.name.localeCompare(b.name)).slice(0, 80);
  return `<div class="wc"><nav class="chan"><h4>Channels</h4>${CHANS.map(([c, n]) => `<button class="${c === wcChan ? 'on' : ''}" data-act="chan" data-c="${c}"># ${n}${count(c) ? `<small>${count(c)}</small>` : ''}</button>`).join('')}
      <h4 style="margin-top:18px">About</h4><p style="font-size:13px;color:#8a7a5a;margin:0 6px">The chatbox's World chat in a big window. Hover a name's mark for its flare; click a name for their SkyBook page.</p></nav>
    <section class="main"><div class="log">${early ? `<button class="wcmore" data-act="wcmore">Earlier: ${early} more</button>` : ''}${list.length ? list.slice(-wcShown).map(lineHtml).join('') : empty(S.world ? 'Nothing in this channel yet.' : 'World chat is off (Oculory > World chat in the SKSE menu).')}</div>
      ${S.world ? typeBar() : ''}</section>
    <aside class="online"><h4>In the channel (${S.roster.size})</h4>${online.map(r => `<div ${goP(r.name)}>${av(r.name, 28)}${nt(r.name, { badge: false })}</div>`).join('')}</aside></div>`;
}

// ---- SkyBook -------------------------------------------------------------------------------------------------------------
let bookAll = false, bookQuery = '';
function sbTop(active) {
  const ic = { home: ['book:feed', '<path d="M4 11l8-7 8 7v9h-5v-6H9v6H4z"/>'], people: ['book:people', '<circle cx="9" cy="8" r="3.5"/><path d="M2 20c0-4 3-6 7-6s7 2 7 6M16 4a3.5 3.5 0 0 1 0 7M18 14c2.5.6 4 2.5 4 6"/>'], guilds: ['book:groups', '<path d="M12 3l8 4v5c0 5-4 8-8 9-4-1-8-4-8-9V7z"/>'], firms: ['book:firms', '<path d="M4 9l1.5-5h13L20 9M5 9v11h14V9M4 9h16M10 20v-6h4v6"/>'], shorts: ['tab:skytube', '<rect x="6" y="2" width="12" height="20" rx="3"/><path d="M10 9l5 3-5 3z"/>'] };
  return `<div class="top"><div class="lg" data-go="book:feed"><i>s</i></div><form class="q" data-form="booksearch">\u2315<input name="q" aria-label="Search SkyBook" placeholder="Search SkyBook" value="${esc(bookQuery)}"></form>
    <div class="mid">${Object.entries(ic).map(([k, [go, d]]) => `<button class="${k === active ? 'on' : ''}" data-go="${go}" aria-label="${k}"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linejoin="round">${d}</svg></button>`).join('')}</div>
    ${themeBtn('book')}<span class="mebtn" data-go="book:@you${(S.friends.incoming || []).length ? ':friends' : S.notices.n ? ':notices' : ''}" style="cursor:pointer" title="${esc(noticeText(S.notices)) || 'Your page'}">${av(S.player, 40)}${nBadge()}</span></div>`;
}
function pageBook(r) {
  if (r.v === 'groups') return `<div class="sb ${THEME.book}">${sbTop('guilds')}${groupsHtml(r.focus || '')}</div>`;
  if (r.v === 'group') return `<div class="sb ${THEME.book}">${sbTop('guilds')}${guildHallHtml(r.id, r.sec || 'overview')}</div>`;
  if (r.v === 'firms') return `<div class="sb ${THEME.book}">${sbTop('firms')}${firmsHtml()}</div>`;   // 2.3.0
  if (r.v === 'firm') return `<div class="sb ${THEME.book}">${sbTop('firms')}${firmHtml(r.id || r.slug)}</div>`;
  if (r.v === 'people') return `<div class="sb ${THEME.book}">${sbTop('people')}${peopleHtml()}</div>`;
  if (r.v === 'profile') return `<div class="sb ${THEME.book}">${sbTop('')}${profileHtml(r.who, r.sec || 'posts')}</div>`;
  const posts = [...S.posts.values()].filter(p => p.type !== 'news' && p.type !== 'system' && (bookAll || p.pics.length || p.you)).reverse();
  const contacts = [...S.roster.values()].filter(x => x.avatar && x.group !== 'divine').slice(0, 14);
  return `<div class="sb ${THEME.book}">${sbTop('home')}<div class="feedwrap">
    <nav class="lnav"><button data-go="book:@you">${av(S.player, 36)}${esc(S.player)}</button><button data-go="book:people"><i>\uD83D\uDC65</i>People</button><button data-go="book:groups"><i>\uD83D\uDEE1\uFE0F</i>Groups</button><button data-go="book:firms"><i>\uD83C\uDFEA</i>Businesses</button><button data-go="tab:jobs"><i>\uD83D\uDCBC</i>Jobs &amp; Services</button><button data-go="lex:"><i>\uD83D\uDCD6</i>The Lexicon</button>${S.friends.on !== false ? `<button data-go="book:@you:friends"><i>\uD83E\uDD1D</i>Friends${(S.friends.incoming || []).length ? ` <b class="frcount">${S.friends.incoming.length}</b>` : ''}</button>` : ''}<button data-go="book:@you:photos"><i>\uD83D\uDDBC\uFE0F</i>Your pictures</button><button data-go="tab:skytube"><i>\u25B6</i>SkyTube shorts</button><button data-go="tab:world"><i>#</i>World chat</button><button data-go="fl:featured"><i>\uD83D\uDD25</i>Flare market</button></nav>
    <main>${S.world ? `<div class="card compose"><form class="r" data-form="post">${av(S.player, 40)}<input name="t" placeholder="What's on your mind, ${esc(S.player)}?" autocomplete="off" aria-label="Write a post"><button class="go">Post</button></form><div class="hint">Posts go to World chat, where the people of the channel read and answer them.</div></div>` : ''}
      <div class="chips"><button class="${bookAll ? '' : 'on'}" data-act="bookall" data-v="0">With pictures</button><button class="${bookAll ? 'on' : ''}" data-act="bookall" data-v="1">Everything</button></div>
      ${posts.length ? `<div class="posts">${posts.slice(0, bookShown).map(postHtml).join('')}</div>${posts.length > bookShown ? `<button class="wcmore" data-act="bookmore">Older posts: ${posts.length - bookShown} more</button>` : ''}` : `<div class="card">${empty(bookAll ? 'Nothing posted since you loaded.' : 'No pictures posted since you loaded. Selfies, photos and memes show here as people post them.')}</div>`}</main>
    <aside class="rcol"><h6>People with faces</h6>${contacts.length ? contacts.map(c => `<div class="contact" ${goP(c.name)}>${av(c.name, 36)}${nt(c.name, { badge: false })}</div>`).join('') : empty('Nobody yet.')}</aside>
  </div></div>`;
}
function peopleHtml() {
  const q = lower(bookQuery);
  const list = S.people.filter(p => !q || lower(p.name).includes(q) || lower(p.role).includes(q) || lower(p.title).includes(q)).slice(0, 300);
  return `<div class="groups"><h2>People <small>${S.people.length} in the channel and among the traders${q ? ' \u00b7 ' + list.length + ' match \u201C' + esc(bookQuery) + '\u201D' : ''}</small></h2>
    <div class="pdir">${list.map(p => `<div class="pdc" ${goP(p.name)}>${av(p.name, 56)}<div><b>${nt(p.name)}</b><span>${esc(p.title || p.role || '')}</span><small>${esc(GROUPS[p.group] || '')}${p.dead ? ' \u00b7 dead' : ''}${(S.pictures[p.name] || []).length ? ' \u00b7 ' + S.pictures[p.name].length + ' pictures' : ''}</small></div></div>`).join('') || empty('Nobody matches.')}</div></div>`;
}
function groupsHtml(focus) {
  const by = {};
  S.people.forEach(p => { if (p.badge && badgeOk(p.badge)) (by[p.badge] = by[p.badge] || []).push(p.name); });
  (S.you.badges || []).forEach(b => { if (badgeOk(b)) (by[b] = by[b] || []).unshift(S.player); });
  const fam = {};
  S.people.forEach(p => { if (p.group) (fam[p.group] = fam[p.group] || []).push(p.name); });
  const dir = (S.groups && S.groups.length) ? S.groups : Object.keys(by).filter(b => b !== 'daedra' && b !== 'aedra').sort((a, b) => by[b].length - by[a].length).map(b => ({
    id: b, label: (S.badges[b] || {}).label || b, tag: (S.badges[b] || {}).tag || '', color: (S.badges[b] || {}).color || '#c9a35a',
    secret: !!(S.badges[b] || {}).secret, memberCount: by[b].length, isMember: (S.you.badges || []).includes(b), openRecruit: !(S.badges[b] || {}).secret, gold: 0, leader: '', motd: '', hq: '', creed: '', desc: '', appCount: 0
  }));
  const guildCard = g => `<section class="card grp gdir" style="--bc:${esc(g.color)}" data-go="group:${esc(g.id)}">
    <div class="gh">${BADGE_ICON[g.id] || ''}<div style="flex:1;min-width:0">
      <div class="gtrow"><b>${esc(g.label)}</b>${g.tag ? `<span class="gbadge-pill" style="--bc:${esc(g.color)}">${esc(g.tag)}</span>` : ''}${g.isMember ? `<span class="gpill mem">${esc(g.myRankName || 'Member')}</span>` : ''}</div>
      <small>${plural(g.memberCount, 'member')}${g.leader ? ' \u00b7 Leader: ' + esc(g.leader) : ''}${g.hq ? ' \u00b7 ' + esc(g.hq) : ''}${g.gold ? ' \u00b7 Bank: ' + g.gold.toLocaleString('en-GB') + 'g' : ''}</small>
    </div></div>
    ${g.desc ? `<p class="gdesc">${esc(g.desc)}</p>` : g.motd ? `<p class="gmotd-p">\u201C${esc(g.motd.slice(0, 120))}${g.motd.length > 120 ? '\u2026' : ''}\u201D</p>` : ''}
    <div class="gfoot"><span class="gpill ${g.openRecruit ? 'open' : 'closed'}">${g.secret ? 'Secret order' : g.openRecruit ? 'Recruiting' : 'Invite only'}</span>${g.appCount ? `<span class="gpill apps">${g.appCount} pending</span>` : ''}<span class="gopen">Open Guild Hall \u2192</span></div>
  </section>`;
  const famCard = (key, title, sub, color, names) => `<section class="card grp${focus && lower(focus) === lower(key) ? ' jhi' : ''}" style="--bc:${esc(color)}" data-key="fam:${esc(key)}"><div class="gh"><div style="flex:1"><b>${esc(title)}</b><small>${esc(sub)}</small></div>${shareBtnHtml('http://skyrim.net/skybook/groups/' + encodeURIComponent(key), title + ' | SkyBook', 'skybook')}</div>
      <div class="gm">${names.slice(0, 30).map(n => `<div ${goP(n)}>${av(n, 36)}${nt(n, { badge: false })}</div>`).join('')}${names.length > 30 ? `<div class="more">and ${names.length - 30} more</div>` : ''}</div></section>`;
  return `<div class="groups"><div class="gh-top"><h2>Guild Halls &amp; Factions <small>WoW-style faction management: rosters, ranks, recruitment, guild banks, and open contracts. Click any faction to enter its Guild Hall.</small></h2><button class="pri" data-go="tab:jobs">\uD83D\uDCBC Open Contracts</button></div>
    <div class="ggrid">${dir.map(guildCard).join('') || empty('Loading faction halls\u2026')}</div>
    <h2 style="margin-top:26px">SkyBook Circles &amp; Groups <small>linkable groups across the resonance network</small></h2>
    <div class="ggrid">${Object.keys(fam).map(g => famCard(g, GROUPS[g] || g, plural(fam[g].length, 'person', 'people'), '#8a7a5a', fam[g])).join('')}</div></div>`;
}
function guildHallHtml(id, sec) {
  const g = S.guilds[id];
  if (!g) return `<div class="groups"><div class="card" style="padding:28px;text-align:center"><b>Loading Guild Hall\u2026</b><p style="color:#8a8d91">Reading roster, ranks, and bank ledger from Skyrim.</p><button class="sec" data-go="book:groups">\u2190 All Guild Halls</button></div></div>`;
  const agoD = d => d === 0 ? 'today' : d === 1 ? 'yesterday' : d + ' days ago';
  if (sec === 'bank' && !g.isMember) sec = 'overview';
  const tabs = [['overview', 'Overview'], ['roster', 'Roster (' + g.memberCount + ')'], ['recruit', 'Recruitment' + (g.apps.length ? ' (' + g.apps.length + ')' : '')]]
    .concat(g.isMember ? [['bank', 'Guild Bank (' + (g.gold || 0).toLocaleString('en-GB') + 'g)']] : [])
    .concat([['log', 'Activity Log']]);
  const url = 'http://skyrim.net/skybook/group/' + encodeURIComponent(id);
  const heroBtns = g.isMember
    ? `<button class="pri" data-act="gchat" title="Open chatbox in /f Faction chat">\uD83D\uDCAC Faction chat (/f)</button><button class="sec" data-act="gact" data-a="boost" data-id="${esc(id)}" title="Boost Guild Hall (200g; half goes into Guild Bank)">\u26A1 Boost (200g)</button>${shareBtnHtml(url, g.label + ' Guild Hall', 'skybook')}<button class="sec" data-act="gact" data-a="leave" data-id="${esc(id)}" title="Leave this faction">Leave</button>`
    : `${g.playerApplied ? '<span class="gpill apps" style="padding:7px 12px">Application pending</span>' : `<button class="pri" data-act="gact" data-a="${g.openRecruit ? 'join' : 'apply'}" data-id="${esc(id)}">${g.openRecruit ? '\uFF0B Join Guild' : '\u2709 Apply to Join'}</button>`}${shareBtnHtml(url, g.label + ' Guild Hall', 'skybook')}`;
  const tier = g.tier || 0;
  const gPct = g.nextTierGold ? Math.min(100, Math.round(100 * (g.gold || 0) / g.nextTierGold)) : 100;
  const bPct = g.nextTierBoosts ? Math.min(100, Math.round(100 * (g.boosts || 0) / g.nextTierBoosts)) : 100;
  let body = '';
  if (sec === 'overview') {
    body = `<div class="gh-grid">
      <div class="gh-main">
        ${g.desc ? `<section class="card gsec"><h5>About ${esc(g.label)}${g.creed ? ` <small>\u201C${esc(g.creed)}\u201D</small>` : ''}</h5><p class="fabout">${esc(g.desc)}</p>
          <div class="intro" style="margin-top:8px">${g.hq ? `<div><i>\uD83C\uDFF0</i>Headquarters: <b>${esc(g.hq)}</b></div>` : ''}${g.patron ? `<div><i>\u2728</i>Lore Patron: <b>${esc(g.patron)}</b>${g.patronTitle ? ` <small>(${esc(g.patronTitle)})</small>` : ''}</div>` : ''}<div><i>\uD83D\uDD17</i>SkyBook Link: <span class="furl">${esc(url)}</span></div></div></section>` : ''}
        <section class="card gsec">
          <h5>Guild Progression &amp; Blessing <small>Tier ${tier} / 5 \u00b7 ${esc(g.tierName || 'Fledgling Circle')}</small></h5>
          <div class="gtier-bar">
            <div class="gtier-buff"><b>${g.buffPct > 0 ? `+${g.buffPct}%` : 'Tier 0'}</b><span>${g.buffPct > 0 ? (g.buffsOn ? 'Active Member Buff: ' : 'Buffs Paused: ') + esc(g.buffDesc || '') : 'Advance to Tier 1 for +1% (up to +15% at Tier 5): ' + esc(g.buffDesc || '')}</span></div>
            ${tier < 5 ? `<div class="gtier-reqs">
              <div><small>Member Boosts: <b>${g.boosts || 0} / ${g.nextTierBoosts}</b></small><div class="bar"><i style="width:${bPct}%"></i></div></div>
              ${g.isMember ? `<div><small>Guild Bank Gold: <b>${(g.gold || 0).toLocaleString('en-GB')} / ${(g.nextTierGold || 0).toLocaleString('en-GB')}g</b></small><div class="bar"><i style="width:${gPct}%"></i></div></div>` : ''}
            </div>
            ${g.isMember ? `<div class="grec-bar" style="margin-top:10px"><button class="sec" data-act="gact" data-a="boost" data-id="${esc(id)}">\u26A1 Boost Guild Hall (200g)</button>${g.canUpgrade ? `<button class="pri" data-act="gact" data-a="upgrade" data-id="${esc(id)}">\u2B06 Advance to Tier ${tier + 1}</button>` : ''}</div>` : ''}` : '<p class="gmotd" style="margin-top:8px">\uD83D\uDC51 Maximum Sovereign Order achieved (+15% stacking member blessing &amp; unlimited Guild Vault).</p>'}
          </div>
        </section>
        <section class="card gsec"><h5>Message of the Day</h5><p class="gmotd">\u201C${esc(g.motd || 'No message of the day set.')}\u201D</p>
          ${g.canManage ? `<form class="gctl" data-form="gact" data-a="motd" data-id="${esc(id)}"><input name="t" maxlength="240" value="${esc(g.motd || '')}" placeholder="Update Message of the Day..." autocomplete="off"><button class="pri">Save MOTD</button></form>` : ''}</section>
        ${g.isMember ? `<section class="card gsec"><h5>Faction Meetings <small>${(g.meetings || []).length} scheduled</small></h5>
          ${g.canManage ? `<form class="gctl" data-form="gact" data-a="callmeeting" data-id="${esc(id)}" style="flex-wrap:wrap;gap:6px"><input name="where" maxlength="120" value="${esc(g.hq || '')}" placeholder="Venue (Guild HQ)" style="flex:1;min-width:140px"><input name="when" maxlength="60" value="in 2 hours" placeholder="When (e.g. at dusk)" style="max-width:130px"><input name="agenda" maxlength="220" placeholder="Meeting agenda..." style="flex:2;min-width:180px"><button class="pri">Call Meeting</button></form>` : ''}
          <div class="glist">${(g.meetings || []).length ? g.meetings.map(m => `<div class="gnotice"><div class="gnh"><b>\uD83D\uDCC5 ${esc(m.where)} (${esc(m.when)})</b><small>called by ${esc(m.by)} \u00b7 ${esc(agoD(m.ago))}</small></div><p>${esc(m.agenda)}</p></div>`).join('') : '<p class="gnone">No faction meetings scheduled yet.</p>'}</div></section>` : ''}
        ${guildJobsHtml(id)}
        <section class="card gsec"><h5>Guild Announcements <small>${g.notices.length} pinned</small></h5>
          ${g.canManage ? `<form class="gctl" data-form="gact" data-a="notice" data-id="${esc(id)}"><input name="t" maxlength="300" placeholder="Post a pinned guild announcement..." autocomplete="off"><button class="pri">Post</button></form>` : ''}
          <div class="glist">${g.notices.length ? g.notices.map(n => `<div class="gnotice"><div class="gnh"><b>${esc(n.by)}</b><small>${esc(agoD(n.ago))}</small></div><p>${textHtml(n.text)}</p></div>`).join('') : '<p class="gnone">No announcements posted yet.</p>'}</div></section>
      </div>
      <aside class="gh-side">
        <section class="card gsec"><h5>Guild Summary</h5><div class="gstats">
          <div><b>${g.memberCount}</b><span>Members</span></div>
          <div><b>Tier ${tier}</b><span>Guild Rank</span></div>
          ${g.isMember ? `<div><b>${(g.gold || 0).toLocaleString('en-GB')}g</b><span>Bank Gold</span></div><div><b>${g.vault.length}/${g.vaultCap || 12}</b><span>Vault Slots</span></div>` : `<div><b>${g.boosts || 0}</b><span>Boosts</span></div><div><b>${g.apps.length}</b><span>Pending Apps</span></div>`}
        </div>
        <div class="gmeta"><div>Leader: <b>${esc(g.leader || 'None')}</b></div><div>Your standing: <b>${g.isMember ? esc(g.myRankName) : 'Visitor'}</b></div><div>Recruitment: <b>${g.openRecruit ? 'Open' : 'Invite Only'}</b></div>${g.patron ? `<div>Patron: <b>${esc(g.patron)}</b></div>` : ''}</div></section>
        <section class="card gsec"><h5>Recent Activity</h5><div class="glog">${g.log.slice(0, 8).map(l => `<div class="glr"><span class="glk ${esc(l.kind)}">${esc(l.kind)}</span><span>${esc(l.text)}</span><small>${esc(agoD(l.ago))}</small></div>`).join('') || '<p class="gnone">Quiet so far.</p>'}</div></section>
      </aside>
    </div>`;
  } else if (sec === 'roster') {
    body = `<section class="card gsec"><h5>Guild Roster <small>${plural(g.memberCount, 'member')} \u00b7 sorted by rank &amp; renown</small></h5>
      <div class="gtable-w"><table class="gtable"><thead><tr><th>Member</th><th>Rank</th><th>Role</th><th>Renown</th><th>Bank Dues</th><th>Note</th>${g.canManage ? '<th>Manage</th>' : ''}</tr></thead><tbody>
      ${g.roster.map(m => `<tr class="${m.you ? 'gyou' : ''}${m.dead ? ' gdead' : ''}">
        <td><div class="gmem" ${m.you ? 'data-go="book:@you"' : goP(m.name)}>${av(m.name, 34)}<div><b>${nt(m.name, { badge: false })}</b>${m.dead ? '<small>dead</small>' : m.custom ? '<small>recruited</small>' : ''}</div></div></td>
        <td><span class="grank r${m.rank}">${esc(m.rankName)}</span></td>
        <td class="grole">${esc(m.role || '')}</td>
        <td>${m.renown || 0}</td>
        <td>${m.contributed ? m.contributed.toLocaleString('en-GB') + 'g' : '\u2014'}</td>
        <td class="gnote">${esc(m.note || '')}</td>
        ${g.canManage ? `<td class="gmgr">${!m.you && m.rank < g.myRank ? `${m.rank + 1 < g.myRank ? `<button class="gmb" data-act="gact" data-a="promote" data-id="${esc(id)}" data-n="${esc(m.name)}" data-r="${m.rank}" title="Promote">\u2191</button>` : ''}${m.rank > 0 ? `<button class="gmb" data-act="gact" data-a="demote" data-id="${esc(id)}" data-n="${esc(m.name)}" data-r="${m.rank}" title="Demote">\u2193</button>` : ''}<button class="gmb kick" data-act="gact" data-a="kick" data-id="${esc(id)}" data-n="${esc(m.name)}" data-r="${m.rank}" title="Kick from guild">\u2715</button>` : '<span class="gnone">\u2014</span>'}</td>` : ''}
      </tr>`).join('')}</tbody></table></div></section>`;
  } else if (sec === 'recruit') {
    body = `<div class="gh-grid">
      <div class="gh-main">
        <section class="card gsec"><h5>Recruitment Pitch <small>${g.openRecruit ? 'Open recruitment' : 'Invite / application only'}</small></h5>
          <p class="gmotd">${esc(g.pitch || '')}</p>
          ${g.canManage ? `<div class="grec-bar">
            <button class="${g.openRecruit ? 'pri' : 'sec'}" data-act="gact" data-a="openrecruit" data-id="${esc(id)}" data-open="${g.openRecruit ? '0' : '1'}">${g.openRecruit ? '\u2713 Open Recruitment (Click to Close)' : 'Invite Only (Click to Open)'}</button>
            <button class="pri" data-act="gact" data-a="postad" data-id="${esc(id)}">\uD83D\uDCE3 Post Ad in [Recruit] Chat</button>
          </div>
          <form class="gctl" data-form="gact" data-a="pitch" data-id="${esc(id)}" style="margin-top:10px"><input name="t" maxlength="240" value="${esc(g.pitch || '')}" placeholder="Edit recruitment pitch..." autocomplete="off"><button class="sec">Save Pitch</button></form>` : !g.isMember && !g.playerApplied ? `<form class="gctl" data-form="gact" data-a="apply" data-id="${esc(id)}"><input name="t" maxlength="200" placeholder="Why do you want to join ${esc(g.label)}?" autocomplete="off"><button class="pri">${g.openRecruit ? 'Join Now' : 'Send Application'}</button></form>` : ''}
        </section>
        <section class="card gsec"><h5>Pending Applications <small>${g.apps.length} waiting</small></h5>
          <div class="glist">${g.apps.length ? g.apps.map(a => `<div class="gapp"><div class="gmem" ${a.you ? 'data-go="book:@you"' : goP(a.name)}>${av(a.name, 40)}<div><b>${esc(a.name)}</b><small>${esc(agoD(a.ago))}</small><p>${esc(a.message)}</p></div></div>
            ${g.canManage ? `<div class="gapp-b"><button class="pri" data-act="gact" data-a="appaccept" data-id="${esc(id)}" data-n="${esc(a.name)}">Accept</button><button class="sec" data-act="gact" data-a="appdecline" data-id="${esc(id)}" data-n="${esc(a.name)}">Decline</button></div>` : ''}</div>`).join('') : '<p class="gnone">No pending applications right now.</p>'}</div></section>
      </div>
      <aside class="gh-side">
        ${g.canManage ? `<section class="card gsec"><h5>Recruit / Invite NPC</h5><p style="margin:0 0 10px;font-size:13px;color:#8a8d91">Invite someone from the resonance channel directly into ${esc(g.label)}.</p>
          ${g.inviteCands.length ? `<form class="gctl col" data-form="gact" data-a="invite" data-id="${esc(id)}"><select name="n">${g.inviteCands.map(c => `<option value="${esc(c.name)}">${esc(c.name)}${c.role ? ' \u2014 ' + esc(c.role.slice(0, 34)) : ''}</option>`).join('')}</select><button class="pri">\uFF0B Recruit into Guild</button></form>` : '<p class="gnone">Everyone in the channel is already recruited.</p>'}</section>` : ''}
      </aside>
    </div>`;
  } else if (sec === 'bank') {
    body = `<div class="gh-grid">
      <div class="gh-main">
        <section class="card gsec"><h5>Guild Gold Treasury</h5>
          <div class="gbank-bal"><div><small>Treasury Balance</small><b>${(g.gold || 0).toLocaleString('en-GB')} gold</b></div><div><small>Your Purse</small><b>${(g.playerGold || 0).toLocaleString('en-GB')} gold</b></div><div><small>Your Withdrawal Allowance</small><b>${!g.isMember ? 'Members only' : g.dailyLimit < 0 ? 'Unlimited (Leader)' : g.dailyLimit > 0 ? g.canWithdraw.toLocaleString('en-GB') + 'g left today' : 'Deposit only'}</b></div></div>
          ${g.isMember ? `<div class="gbank-forms">
            <form class="gctl" data-form="gact" data-a="depositgold" data-id="${esc(id)}"><input name="amt" type="number" min="1" max="${Math.max(1, g.playerGold || 1)}" placeholder="Gold to deposit"><button class="pri">Deposit Gold</button></form>
            ${g.canWithdraw > 0 ? `<form class="gctl" data-form="gact" data-a="withdrawgold" data-id="${esc(id)}"><input name="amt" type="number" min="1" max="${g.canWithdraw}" placeholder="Gold to withdraw"><button class="sec">Withdraw Gold</button></form>` : ''}
          </div>` : '<p class="gnone" style="margin-top:10px">Join this guild to deposit or withdraw from its treasury.</p>'}
        </section>
        <section class="card gsec"><h5>Shared Item Vault <small>${g.vault.length} stored stack(s)</small></h5>
          ${g.isMember ? `<form class="gctl" data-form="gact" data-a="deposititem" data-id="${esc(id)}" style="margin-bottom:12px">
            <select name="form">${(g.playerItems || []).map(it => `<option value="${it.form}">${esc(it.name)} (x${it.count}, ${it.value}g)</option>`).join('') || '<option value="0">No depositable items in inventory</option>'}</select>
            <input name="cnt" type="number" min="1" max="50" value="1" style="max-width:74px" title="Quantity">
            <button class="pri"${!(g.playerItems || []).length ? ' disabled' : ''}>Deposit Item</button>
          </form>` : ''}
          <div class="gvault">${g.vault.length ? g.vault.map(v => `<div class="gvrow"><div><b>${esc(v.name)}</b> <span class="gvc">x${v.count}</span><small>Deposited by ${esc(v.by)} \u00b7 ${esc(agoD(v.ago))}</small></div>${g.isMember && g.myRank >= 1 ? `<button class="sec" data-act="gact" data-a="withdrawitem" data-id="${esc(id)}" data-vid="${v.id}" data-cnt="1">Take 1</button>${v.count > 1 ? `<button class="sec" data-act="gact" data-a="withdrawitem" data-id="${esc(id)}" data-vid="${v.id}" data-cnt="${v.count}">Take All</button>` : ''}` : ''}</div>`).join('') : '<p class="gnone">The guild vault is empty. Deposit spare gear, potions, or materials above.</p>'}</div>
        </section>
      </div>
      <aside class="gh-side">
        <section class="card gsec"><h5>Bank Ledger</h5><div class="glog">${g.log.filter(l => l.kind === 'bank').slice(0, 18).map(l => `<div class="glr"><span class="glk bank">bank</span><span>${esc(l.text)}</span><small>${esc(agoD(l.ago))}</small></div>`).join('') || '<p class="gnone">No bank transactions yet.</p>'}</div></section>
      </aside>
    </div>`;
  } else {
    body = `<section class="card gsec"><h5>Guild Activity Log <small>${g.log.length} entries</small></h5>
      <div class="glog">${g.log.map(l => `<div class="glr"><span class="glk ${esc(l.kind)}">${esc(l.kind)}</span><span>${esc(l.text)}</span><small>${esc(agoD(l.ago))}</small></div>`).join('') || '<p class="gnone">No activity recorded yet.</p>'}</div></section>`;
  }
  return `<div class="groups ghall">
    <div class="gcrumb"><button class="sec" data-go="book:groups">\u2190 All Guild Halls</button></div>
    <header class="card ghero" style="--bc:${esc(g.color)}">
      <div class="gh-id">${BADGE_ICON[id] || ''}<div>
        <div class="gtrow"><h1>${esc(g.label)}</h1>${g.tag ? `<span class="gbadge-pill big" style="--bc:${esc(g.color)}">${esc(g.tag)}</span>` : ''}<span class="gpill ${g.openRecruit ? 'open' : 'closed'}">${g.secret ? 'Secret Order' : g.openRecruit ? 'Recruiting' : 'Invite Only'}</span></div>
        <div class="gh-sub">${plural(g.memberCount, 'member')} \u00b7 Leader: <b>${esc(g.leader || 'None')}</b> \u00b7 <b>Tier ${tier} (${esc(g.tierName || 'Fledgling Circle')})</b>${g.isMember ? ` \u00b7 Treasury: <b>${(g.gold || 0).toLocaleString('en-GB')} gold</b> \u00b7 Your rank: <b>${esc(g.myRankName)}</b>` : ''}</div>
      </div></div>
      <div class="gh-acts">${heroBtns}</div>
    </header>
    <nav class="gtabs">${tabs.map(([k, n]) => `<button class="${k === sec ? 'on' : ''}" data-go="group:${esc(id)}:${k}">${n}</button>`).join('')}</nav>
    ${body}
  </div>`;
}
function profileHtml(name, sec) {
  const you = isYou(name), P = personOf(name), key = lower(you ? S.player : name), prof = S.profiles[key] || {};
  name = you ? S.player : (P.name || name);
  const pics = (prof.pictures || S.pictures[name] || []);
  const posted = postsOf(name);
  const archive = (prof.posts || []).filter(x => !posted.some(p => p.text && x.text && x.text.indexOf(p.text.slice(0, 40)) >= 0));
  const flare = you ? S.you.flare || 0 : (prof.flare != null ? prof.flare : P.flare || 0);
  const score = you ? S.you.score || 0 : (prof.renown || P.renown || 0) + (prof.standing || 0);
  const badges = (you ? S.you.badges || [] : (prof.badge || P.badge ? [prof.badge || P.badge] : [])).filter(badgeOk);
  const role = you
    ? ([(S.you.ranks && S.you.ranks[0] && S.you.ranks[0].title) || '', (S.jobs && S.jobs.myFreelance && S.jobs.myFreelance.active ? S.jobs.myFreelance.title : ''), prof.title || P.title, prof.role || P.role].filter(Boolean)[0] || 'Traveller of Skyrim')
    : [prof.title || P.title, prof.role || P.role || (prof.work ? prof.work.role : '')].filter(Boolean).filter((v, i, a) => a.indexOf(v) === i).join(' \u00b7 ');
  const portrait = pics.find(o => o.k === 'portrait');
  const curse = prof.curse !== undefined ? prof.curse : (you ? S.you.curse : P.curse) || null;   // 2.4.0
  const foe = (() => { const n = {}; S.lines.forEach(l => { if (lower(l.who) === key && l.reWho) n[l.reWho] = (n[l.reWho] || 0) + 1; }); return Object.keys(n).sort((a, b) => n[b] - n[a])[0] || ''; })();
  const nb = OcCurse.notice(curse, name, [...S.roster.values()].filter(r => r.group !== 'divine').map(r => r.name), foe);
  const cuCard = nb ? `<section class="card cucard"><h5>${nb.icon} ${esc(nb.title)}</h5><p>${esc(nb.text)}</p>${nb.lines.map(([w, t]) => `<div class="cmt">${av(w, 32)}<div><b ${goP(w)}>${esc(w)}</b><span>${esc(t)}</span></div></div>`).join('')}</section>` : '';
  const mind = (you ? { status: S.you.status, about: S.you.about } : prof.mind) || {};   // 2.7.0: what they wrote of themselves
  const wares = you ? [] : (S.shops[key] || []);
  const theirShorts = you ? [] : S.shorts.filter(s => lower(s.who) === key);
  const knows = you ? [] : (prof.knows || []);   // 2.1.4 (Who knows whom): whom they know, closest first
  // 2.1.4: SkyBook friends: theirs from their profile, yours from what the plugin keeps pushing
  const frOn = S.friends.on !== false && P.group !== 'divine' && (prof.group || '') !== 'divine';
  const frList = !frOn || OcCurse.friendless(prof.curse || P.curse) ? [] : you ? (S.friends.friends || []).map(f => f.name) : ((prof.friends || {}).list || []);
  const incoming = you ? S.friends.incoming || [] : [], outgoing = you ? S.friends.outgoing || [] : [];
  const tabs = [['posts', 'Posts'], ['photos', 'Pictures'], ['selfies', 'Selfies']].concat(theirShorts.length ? [['shorts', 'Shorts']] : [], wares.length ? [['shop', 'Shop']] : [], frOn && (frList.length || you) ? [['friends', 'Friends' + (frList.length ? ' ' + frList.length : '') + (incoming.length ? ' \u00b7 ' + incoming.length + ' new' : '')]] : [], knows.length ? [['knows', 'Knows']] : [], prof.deeds && prof.deeds.on ? [['deeds', 'Achievements']] : [], [['about', 'About']]).concat(you ? [['notices', 'Notifications' + (S.notices.n ? ' \u00b7 ' + S.notices.n + ' new' : '')]] : []);
  const next = FLARE_NEED[Math.min(flare + 1, 10)], prev = FLARE_NEED[flare] || 0, pct = flare >= 10 ? 100 : Math.max(0, Math.min(100, Math.round(100 * (score - prev) / Math.max(1, next - prev))));
  const stand = `<section class="card"><h5>Standing <small style="font-weight:400;color:#8a8d91">flare and factions, as in World chat</small></h5><div class="stand"><div class="row1">${flare ? flareMark(flare) : '<span class="fmk none">\u00b7</span>'}<div><b class="flr${flare ? ' flare' + flare : ''}">${flare ? 'Flare ' + flare + ' \u00b7 ' + esc(FLARE_NAMES[flare]) : 'No flare yet'}</b>
    <small>${score} renown and standing${flare < 10 ? ' \u00b7 ' + Math.max(0, next - score) + ' to ' + esc(FLARE_NAMES[flare + 1]) : ''}</small></div></div><div class="bar"><i style="width:${pct}%"></i></div>
    ${badges.length ? `<div class="bdgs">${badges.map(b => badgeChip(b, true)).join('')}</div>` : '<div class="nob">No faction badge</div>'}</div></section>`;
  const got = prof.received || (you ? S.you.received : null);
  const today = got ? `<section class="card"><h5>What ${you ? 'your' : 'their'} posts got <small style="font-weight:400;color:#8a8d91">today: ${got.likesToday || 0}, ${got.dislikesToday || 0}, ${got.hypeToday || 0}</small></h5><div class="stat"><div><b>${got.likes || 0}</b><span>Likes</span></div><div><b>${got.dislikes || 0}</b><span>Dislikes</span></div><div><b>${got.hype || 0}</b><span>Hype</span></div></div></section>` : '';
  const grid = (list, big) => list.length ? `<div class="pgrid${big ? ' big' : ''}">${list.map(o => `<figure><img src="${picS(o.f)}" alt="${esc(o.d || '')}" data-go="lbp:${encodeURIComponent(name)}:${pics.indexOf(o)}" loading="lazy">${big ? `<figcaption><b>${esc(kindLabel(o.k))}</b>${o.at ? ' \u00b7 ' + esc(o.at) : ''}${o.of ? ' \u00b7 of ' + esc(o.of) : ''}<br>${esc((o.d || '').slice(0, 160))}</figcaption>` : ''}</figure>`).join('')}</div>` : '';
  const knowsCard = knows.length ? `<section class="card"><h5>Knows <small style="font-weight:400;color:#8a8d91">${knows.length} ${knows.length > 1 ? 'people' : 'person'}</small></h5><div class="knows">${knows.slice(0, 6).map(k => knowsRow(k, prof.today, false)).join('')}</div>${knows.length > 6 ? `<button class="btn kall" data-go="p:${encodeURIComponent(name)}:knows">See all</button>` : ''}</section>` : '';
  const frGrid = (list, big) => `<div class="frgrid${big ? ' big' : ''}">${list.map(f => `<div ${goP(f)}>${av(f, big ? 72 : 60)}<span>${nt(f, { badge: false })}</span></div>`).join('')}</div>`;
  const frCard = OcCurse.friendless(prof.curse || P.curse) ? '<section class="card"><h5>Friends</h5><p style="margin:0;color:#8a8d91">None who would admit it.</p></section>' : frOn && frList.length ? `<section class="card"><h5>Friends <small style="font-weight:400;color:#8a8d91">${frList.length} on SkyBook</small></h5>${frGrid(frList.slice(0, 9), false)}${frList.length > 9 ? `<button class="btn kall" data-go="p:${encodeURIComponent(you ? '@you' : name)}:friends">See all</button>` : ''}</section>` : '';
  const aboutCard = you ? `<section class="card mind"><h5>About you <small>your status and a few words, for everyone to read</small></h5>
      <form class="cmtform" data-form="mind" data-kind="status"><input name="t" maxlength="100" value="${esc(mind.status || '')}" placeholder="Status: what you are up to" autocomplete="off" aria-label="Your status"><button class="btn">Save</button></form>
      <form class="cmtform" data-form="mind" data-kind="about"><input name="t" maxlength="220" value="${esc(mind.about || '')}" placeholder="About: who you are, in your own words" autocomplete="off" aria-label="About you"><button class="btn">Save</button></form></section>`
    : mind.about ? `<section class="card mind"><h5>About</h5><p>${textHtml(mind.about)}</p></section>` : '';
  let body = '', full = false;
  if (sec === 'notices' && you) {   // 2.1.6: whispers to you, answers and mentions, friend requests answered
    full = true;
    const ago = ms => { const m = Math.max(0, Math.round((Date.now() - ms) / 60000)); return m < 1 ? 'just now' : m < 60 ? m + ' min ago' : Math.round(m / 60) + ' h ago'; };
    const what = { wall: 'wrote on your page', whisper: 'whispered to you', post: 'wrote to you in World chat', achievement: 'earned an achievement', friend: '' };
    const list = S.notices.list || [];
    body = `<section class="card"><h5>Notifications <small style="font-weight:400;color:#8a8d91">whispers, answers and mentions, friend requests</small></h5><div class="knows">
      ${(S.friends.incoming || []).length ? `<div class="kp frq" data-go="book:@you:friends" style="cursor:pointer"><span>\uD83E\uDD1D</span><div><b>${S.friends.incoming.length} friend request${S.friends.incoming.length > 1 ? 's' : ''} waiting</b><small>Answer them under Friends</small></div></div>` : ''}
      ${list.map(n => `<div class="kp ntc${n.fresh || S.noticeWas[n.n] ? ' fresh' : ''}" ${goP(n.who)}>${av(n.who, 44)}<div><b>${nt(n.who, { badge: false })}</b> ${what[n.kind] || ''}<small>${esc(ago(n.ms))}</small><p>${textHtml(n.text)}</p></div></div>`).join('') || ((S.friends.incoming || []).length ? '' : empty('Nothing yet.'))}</div></section>`;
  } else if (sec === 'friends') {
    full = true;
    const ago = d => d == null || S.friends.today == null ? '' : S.friends.today - d <= 0 ? ' today' : S.friends.today - d === 1 ? ' yesterday' : ' ' + (S.friends.today - d) + ' days ago';
    const reqRow = (r, mine) => `<div class="kp frq"><span ${goP(r.name)}>${av(r.name, 44)}</span><div><b ${goP(r.name)}>${nt(r.name, { badge: false })}</b><small>${mine ? 'waiting for an answer' : 'sent you a friend request'}${esc(ago(r.day))}</small></div><span class="frb">${mine
      ? `<button class="sec" data-act="friend" data-a="remove" data-n="${esc(r.name)}">Take back</button>`
      : `<button class="pri" data-act="friend" data-a="accept" data-n="${esc(r.name)}">Accept</button><button class="sec" data-act="friend" data-a="decline" data-n="${esc(r.name)}">Decline</button>`}</span></div>`;
    body = `<section class="card"><h5>Friends <small style="font-weight:400;color:#8a8d91">${you ? 'yours on SkyBook: people send you requests, and you them (a profile\u2019s Add friend)' : 'on SkyBook'}</small></h5>
      ${incoming.length ? `<h6 class="kh">Friend requests</h6><div class="knows">${incoming.map(r => reqRow(r, false)).join('')}</div>` : ''}
      ${outgoing.length ? `<h6 class="kh">Sent</h6><div class="knows">${outgoing.map(r => reqRow(r, true)).join('')}</div>` : ''}
      <h6 class="kh">${you ? 'Your friends' : esc(name) + '\u2019s friends'}</h6>${frList.length ? frGrid(frList, true) : `<div class="knows">${empty(you ? 'No friends on SkyBook yet.' : OcCurse.friendless(prof.curse || P.curse) ? 'None who would admit it.' : name + ' has no friends on SkyBook yet.')}</div>`}</section>`;
  } else if (sec === 'knows') {
    full = true;
    const by = l => knows.filter(k => (k.level >= 4 ? 4 : k.level) === l);
    body = `<section class="card"><h5>Knows <small style="font-weight:400;color:#8a8d91">how ${esc(name)} knows people, as Oculory keeps it: it changes as they meet</small></h5>
      ${[[4, 'Close'], [3, 'In person'], [2, 'Only from the network']].map(([l, h]) => by(l).length ? `<h6 class="kh">${h}</h6><div class="knows">${by(l).map(k => knowsRow(k, prof.today, true)).join('')}</div>` : '').join('')}</section>`;
  } else if (sec === 'deeds') {   // 2.3.0
    full = true;
    body = deedsHtml(name, prof.deeds, you);
  } else if (sec === 'posts') {
    body = `<div>${aboutCard}${workCard(name, prof.work)}${stand}${deedsCard(name, prof.deeds, you)}${today}${frCard}${knowsCard}<section class="card"><h5>Pictures</h5>${grid(pics.slice(0, 9)) || empty(you ? 'Your selfies are the ones you post from the chatbox.' : 'No pictures of ' + name + ' yet.')}</section></div>
      <div>${cuCard}${wallHtml(name, prof, you)}${posted.slice(0, 40).map(postHtml).join('')}${archive.length ? `<section class="card"><h5>Earlier in World chat</h5>${archive.slice(0, 30).map(x => `<div class="arch"><span class="ty" style="color:${TYCOL[x.type] || '#ccc'}">[${esc(KINDS[x.type] || 'Chat')}]</span> ${textHtml(x.text)}${x.day != null && prof.today != null ? `<small>${prof.today - x.day ? (prof.today - x.day) + ' days ago' : 'today'}</small>` : ''}</div>`).join('')}</section>` : ''}
      ${!posted.length && !archive.length ? `<div class="card">${empty(name + ' has not posted in World chat yet.')}</div>` : ''}</div>`;
  } else if (sec === 'photos' || sec === 'selfies') {
    full = true;
    const list = pics.filter(o => sec === 'selfies' ? o.k === 'selfie' : o.k !== 'selfie');
    body = `<section class="card"><h5>${sec === 'selfies' ? 'Selfies' : 'Pictures'} <small style="font-weight:400;color:#8a8d91">${sec === 'selfies' ? 'taken with their own device' : 'Phantasm portraits, their photos and what their eyes caught'}</small></h5>${grid(list, true) || empty('None yet.')}</section>`;
  } else if (sec === 'shorts') {   // 2.1.0: their SkyTube shorts
    full = true;
    body = `<section class="card"><h5>Shorts <small style="font-weight:400;color:#8a8d91">filmed on their own device, on SkyTube</small></h5>${theirShorts.length ? `<div class="sgrid">${theirShorts.map(s => shortThumb(s, false)).join('')}</div>` : empty('None yet.')}</section>`;
  } else if (sec === 'shop') {
    full = true;
    body = shopHtml(name, wares);
  } else {
    full = true;
    body = `<div>${workCard(name, prof.work)}${stand}<section class="card"><h5>About</h5><div class="intro">${role ? `<div><i>\uD83D\uDCBC</i>${esc(role)}</div>` : ''}${P.group ? `<div><i>\uD83D\uDC65</i>${esc(GROUPS[P.group] || P.group)}</div>` : ''}${prof.dead || P.dead ? '<div><i>\u2620</i>Dead</div>' : ''}<div><i>\uD83D\uDCDD</i>${posted.length + archive.length} posts in World chat</div><div><i>\uD83D\uDDBC</i>${pics.length} pictures</div></div></section>${today}</div>`;
  }
  const cbg = OcCos.bgCss(personOf(name).cos);
  return `<div class="prof"><div class="cover"${cbg ? ` style="background:${cbg}"` : ''}>${cbg ? '' : portrait ? `<img src="${picS(portrait.f)}" alt="" class="blur">` : `<img src="${photo({ scene: ['vista', 'night', 'forest', 'tavern'][hash(name) % 4], seed: hash(name) % 50, w: 1200, h: 420 })}" alt="">`}</div>
    <div class="headw"><div class="head"><div class="pic${av(name, 40).includes('cosw') ? ' ringed' : ''}">${av(name, av(name, 40).includes('cosw') ? 138 : 168)}</div>
      <div class="who"><h1>${nt(name)}</h1><div class="role">${esc(role)}</div>${mind.status ? `<div class="stat7">\u201C${esc(mind.status)}\u201D</div>` : ''}${curseLine(curse)}${placeHtml(prof.at || P.at || (you && S.you.at), you)}<div class="fr">${flare ? esc(FLARE_NAMES[flare]) + ' \u00b7 ' : ''}${score} renown and standing</div>${prof.champion ? `<div class="champ" title="Won or finished the most for them">\uD83D\uDC51 Champion of ${esc(prof.champion)}</div>` : ''}</div>
      <div class="btns">${you ? '<button class="pri" data-go="book:feed">\uFF0B Create post</button><button class="sec" data-act="facemenu" data-n="">Your portrait</button>' : (frOn ? friendBtns(name) : '') + `<button class="pri" data-act="whisper" data-n="${esc(name)}" title="Open the chatbox to whisper">\u2709 Whisper</button>${P.group !== 'divine' ? `<button class="sec" data-act="meetmenu" data-n="${esc(name)}" title="Ask ${esc(name)} to step outside or meet at a place and time">Meet up</button><button class="sec" data-act="reportFile" data-n="${esc(name)}" title="Open a report or dispute against ${esc(name)} in the Resolution Center">\u2696 Report / Dispute</button><button class="sec" data-act="facemenu" data-n="${esc(name)}">Portrait</button>` : ''}`}</div>${faceFor === key ? `<div class="facem">${[['again', 'Take it again', 'By Phantasm; the old one stays until the new one is there'], ['pick', 'Choose a picture...', 'One of your own, cut to a square'], ['paste', 'Paste a picture', 'The one you copied'], ['back', 'The old one back', 'The one before this']].map(([a, t, w]) => `<button class="sec" data-act="face" data-a="${a}" data-n="${you ? '' : esc(name)}" title="${w}">${t}</button>`).join('')}</div>` : ''}${!you && meetFor === key ? `<form class="meetm" data-form="meet" data-n="${esc(name)}"><button type="button" class="pri" data-act="meetnow" data-n="${esc(name)}" data-place="outside">Step outside / Come here</button><input name="place" placeholder="Place (e.g. Bannered Mare, here, outside)" autocomplete="off"><input name="when" placeholder="When (now, in 2 hours, tonight, sunset)" value="now" autocomplete="off"><button class="pri" type="submit">Arrange</button></form>` : ''}</div>
      <div class="ptabs">${tabs.map(([k, n]) => `<button class="${k === sec ? 'on' : ''}" data-go="p:${encodeURIComponent(you ? '@you' : name)}:${k}">${n}</button>`).join('')}</div></div>
    <div class="pbody ${full ? 'full' : ''}">${body}</div></div>`;
}

// 2.3.0: where somebody is, as openly as they show it; on your own page, who sees it
const PIN = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M8 1.2a4.9 4.9 0 0 0-4.9 4.9C3.1 9.7 8 14.8 8 14.8s4.9-5.1 4.9-8.7A4.9 4.9 0 0 0 8 1.2zm0 6.7a1.8 1.8 0 1 1 0-3.6 1.8 1.8 0 0 1 0 3.6z" fill="currentColor"/></svg>';
function placeHtml(at, you) {
  if (!at) return '';
  const words = at.place || (you ? 'Somewhere in Skyrim' : at.share === 'friends' ? 'Shows friends where they are' : at.share === 'private' ? 'Keeps to themselves where they are' : 'Somewhere in Skyrim');
  const seg = you ? `<span class="shr" title="Who sees where you are">${[['public', 'Everyone'], ['friends', 'Friends'], ['private', 'Nobody']].map(([k, n]) => `<button class="${at.share === k ? 'on' : ''}" data-act="place" data-v="${k}">${n}</button>`).join('')}</span>` : at.place && at.share === 'friends' ? '<small>shown to friends</small>' : '';
  return `<div class="plc${at.place ? '' : ' hid'}">${PIN}${esc(words)}${seg}</div>`;
}

// 2.5.0: what friends wrote on the page; friends of theirs, you among them, can add to it
function wallHtml(name, prof, you) {
  const list = prof.wall; if (!list) return '';
  const may = you || friendRel(name) === 'friends';
  if (!list.length && (you || !may)) return '';
  const row = (w, t) => `<div class="cmt">${av(w, 30)}<div><b ${goP(w)}>${esc(w)}</b><span>${textHtml(t)}</span></div></div>`;
  return `<section class="card wall"><h5>${you ? 'On your page' : 'On ' + esc(name) + '\u2019s page'} <small style="font-weight:400;color:#8a8d91">from friends</small></h5>
    ${you || !may ? '' : `<form class="cmtform" data-form="wall" data-n="${esc(name)}">${av(S.player, 32)}<input name="t" maxlength="500" placeholder="Write something on ${esc(name)}\u2019s page..." autocomplete="off" aria-label="Write on the page"></form>`}
    ${list.map(p => `<div class="wpost">${av(p.who, 40)}<div><b ${goP(p.who)}>${nt(p.who, { badge: false })}</b><small>${p.ago ? p.ago === 1 ? 'yesterday' : p.ago + ' days ago' : 'today'}</small>${p.text ? `<p>${textHtml(p.text)}</p>` : ''}${p.pic ? `<div class="memepic" data-act="bigpic" data-f="${esc(p.pic)}" data-n="${esc(p.who || name)}" data-d="${esc(p.text || '')}" style="margin-top:6px;cursor:pointer" title="View picture"><img src="pictures/${encodeURIComponent(p.pic)}" alt=""></div>` : ''}${p.under.map(u => row(u.who, u.text)).join('')}
      ${may && (you || isYou(p.who)) ? `<form class="cmtform" data-form="wall" data-n="${esc(name)}" data-id="${p.id}"><input name="t" maxlength="400" placeholder="Answer..." autocomplete="off" aria-label="Answer"></form>` : ''}</div></div>`).join('')}</section>`;
}

// 2.1.4: SkyBook friends: the buttons on someone's profile for you and them
function friendBtns(name) {
  const n = esc(name), rel = friendRel(name);
  if (rel === 'friends') return `<button class="frok" title="You are friends on SkyBook">\u2713 Friends</button><button class="sec" data-act="friend" data-a="remove" data-n="${n}" title="Take ${n} off your friends">Unfriend</button>`;
  if (rel === 'sent') return `<button class="sec" data-act="friend" data-a="remove" data-n="${n}" title="Waiting for ${n} to answer: click to take it back">Request sent</button>`;
  if (rel === 'received') return `<button class="pri" data-act="friend" data-a="accept" data-n="${n}">Accept friend request</button><button class="sec" data-act="friend" data-a="decline" data-n="${n}">Decline</button>`;
  return `<button class="sec" data-act="friend" data-a="add" data-n="${n}">\uFF0B Add friend</button>`;
}

// 2.1.4 (Who knows whom): one person they know: how, since when and, in full, what changed
const KNOW_LEVEL = { 2: 'Network', 3: 'In person', 4: 'Close' };
function knowsRow(k, today, full) {
  const ago = d => d == null || d < 0 || today == null ? '' : today - d <= 0 ? 'today' : today - d === 1 ? 'yesterday' : (today - d) + ' days ago';
  const how = k.how && k.how !== 'World chat only' ? k.how : k.level <= 2 ? 'World chat only' : '';
  const since = full && k.since != null && k.since >= 0 ? ' \u00b7 since ' + ago(k.since) : '';
  const notes = full && k.notes && k.notes.length ? `<ul>${k.notes.slice(-4).map(n => `<li>${esc(n)}</li>`).join('')}</ul>` : '';
  return `<div class="kp" ${goP(k.name)}>${av(k.name, full ? 40 : 32)}<div><b>${nt(k.name, { badge: false })}</b><span class="kl l${Math.min(4, k.level)}">${KNOW_LEVEL[Math.min(4, k.level)] || ''}</span>${k.friends ? '<span class="kl fr">Friends</span>' : ''}<small>${esc(how)}${since}</small>${notes}</div></div>`;
}

let surface = 'wood';
const SURF = { wood: 'Wooden counter', stone: 'Stone slab', velvet: 'Velvet cloth', brass: 'Brass tray' };
function shopHtml(name, wares) {
  return `<section class="card"><h5>${esc(name)}'s shop <small style="font-weight:400;color:#8a8d91">the best of their stock, at its value</small></h5><div class="shop"><div class="surf">${Object.entries(SURF).map(([k, n]) => `<button class="${k === surface ? 'on' : ''}" data-act="surface" data-s="${k}">${n}</button>`).join('')}</div>
    <div class="goods">${wares.map(w => `<div class="good"><div class="ware s-${surface}">${w.f ? `<img src="${picS(w.f)}" alt="">` : '<span class="drawing">drawing…</span>'}</div><div><b>${esc(w.n)}</b><span>${w.price} gold${w.count > 1 ? ' · ' + w.count + ' in stock' : ''}</span></div></div>`).join('')}</div>
    <p class="npcnote" style="padding:12px 0 0">Each piece is drawn on its own by Phantasm the first time a shop shows it, and kept.</p></div></section>`;
}

// ---- 2.1.0: the short player: the frames at their rate, the words on screen and the captions over them; the plugin
// plays the sound (the page has none) from the start whenever the short does.
let shortMuted = false;
const player = { id: '', k: 0, t0: 0, timer: 0, s: null, el: null, txKey: '', ccKey: '', pre: {}, shown: -1 };
const AHEAD = 14;   // frames fetched before their time (about a second)
function stopShort() {
  if (player.timer) clearInterval(player.timer);
  if (player.id) send('tubeStop', '');
  player.timer = 0; player.id = ''; player.s = null; player.el = null; player.pre = {}; player.shown = -1;
}
function startShort(s, el) {
  stopShort();
  player.id = s.id; player.s = s; player.el = el; player.txKey = player.ccKey = '';
  fromStart();
  player.timer = setInterval(stepShort, 33);
  stepShort();
}
function fromStart() {
  player.t0 = performance.now(); player.k = 0; player.shown = -1;
  if (player.s.audio && !shortMuted) send('tubePlay', player.s.id);
}
function frameUrl(s, k) { return s.base + 'f' + String(k).padStart(4, '0') + '.jpg'; }
// 2.2.0: by the clock, as the sound runs, and drawn on a canvas only once a frame is there: giving the picture's element a
// new file fifteen times a second left it empty for a moment now and then, a flicker over the whole short.
function stepShort() {
  const s = player.s, el = player.el; if (!s || !el || !el.isConnected) { stopShort(); return; }
  const fps = s.fps || 15;
  let k = Math.floor((performance.now() - player.t0) / 1000 * fps);
  if (k >= s.frames) { fromStart(); k = 0; }   // again from the start, the sound too
  player.k = k;
  const t = k / fps;
  for (let n = k; n <= Math.min(s.frames - 1, k + AHEAD); n++) {   // the next frames on their way
    if (!player.pre[n]) { const im = new Image(); im.src = frameUrl(s, n); player.pre[n] = im; }
  }
  let have = -1;   // the newest frame that is here, never one gone by already
  for (const n of Object.keys(player.pre)) {
    const im = player.pre[n];
    if (+n < k - 6 || +n > k + AHEAD) delete player.pre[n];
    else if (+n <= k && +n > have && im.complete && im.naturalWidth) have = +n;
  }
  if (have >= 0 && have !== player.shown) {
    const c = el.querySelector('canvas.fr'), im = player.pre[have];
    if (c.width !== im.naturalWidth || c.height !== im.naturalHeight) { c.width = im.naturalWidth; c.height = im.naturalHeight; }
    c.getContext('2d').drawImage(im, 0, 0);
    c.dataset.k = have;
    player.shown = have;
  }
  const items = (s.text || []).filter(x => t >= (x.from || 0) && t < (x.to || 3));
  const key = items.map(x => x.style + x.text).join('|');
  if (key !== player.txKey) { player.txKey = key; el.querySelector('.txs').innerHTML = items.map(x => `<div class="tx ${esc(x.style || 'bold')}">${esc(x.text)}</div>`).join(''); }
  const c = (s.caps || []).find(x => t >= x.from && t < x.to), ck = c ? c.w : '';
  if (ck !== player.ccKey) { player.ccKey = ck; el.querySelector('.cc').textContent = ck; }
  el.querySelector('.bar').style.width = (100 * (k + 1) / s.frames).toFixed(1) + '%';
}
// After each paint and tab change: the short on the page in front plays (on from where it was when only drawn again).
function syncShort() {
  const box = cur && cur.el.querySelector('.sp[data-short]');
  if (!box || !S.open) { stopShort(); return; }
  const s = S.shorts.find(x => x.id === box.dataset.short); if (!s) { stopShort(); return; }
  const stage = box.querySelector('.stage');
  if (player.id === s.id && player.timer) { player.el = stage; player.txKey = player.ccKey = ''; player.shown = -1; return; }
  startShort(s, stage);
}

// ---- Oculory's own pages ---------------------------------------------------------------------------------------------------
const MODS = ['Off', 'Shift', 'Ctrl', 'Alt'];
const KEYNAMES = { 28: 'Enter', 41: '~', 15: 'Tab', 57: 'Space', 14: 'Backspace', 199: 'Home', 207: 'End', 210: 'Insert' };
const ownKeyName = () => { const c = typeof scanToCode === 'function' && S.key.own ? scanToCode(S.key.own) : ''; return c.replace(/^(Key|Digit)/, '').replace(/^Numpad/, 'Num '); };
const keyText = () => { const own = ownKeyName(); const mod = S.key.mod ? `<b>${MODS[S.key.mod]} + ${esc(KEYNAMES[S.key.code] || 'the chatbox\'s key')}</b>` : ''; return mod && own ? `${mod} or <b>${esc(own)}</b>` : mod || (own ? `<b>${esc(own)}</b>` : 'The chatbox\'s Oculory button'); };
function pageSettings() {
  const sw = (id, on, act) => `<span class="sw"><input type="checkbox" id="${id}" data-act="${act}" ${on ? 'checked' : ''}><span></span></span>`;
  return `<div class="oc"><div class="in"><h1>Oculory settings</h1><p class="sub">The window and its sites. Saved at once.</p>
    <section><h2>Opening Oculory</h2>
      <div class="set"><div><b>Key</b><small>The chatbox's open key with a modifier held. Off: only the chatbox's Oculory button opens it.</small></div><div class="segs">${MODS.map((m, i) => `<button class="${S.key.mod === i ? 'on' : ''}" data-act="keymod" data-v="${i}">${m}</button>`).join('')}</div></div>
      <div class="set"><div><b>Its own key</b><small>A key of its own that opens and closes Oculory: set it in the SKSE menu (Oculory &gt; Chatbox).</small></div><div>${ownKeyName() ? `<b>${esc(ownKeyName())}</b>` : 'none'}</div></div>
      <div class="set"><div><b>Pause the game while it is open</b><small>Off: World chat goes on while you read, and new posts come in.</small></div>${sw('ocpause', S.pause, 'pause')}</div></section>
    <section><h2>The window</h2>
      <div class="set"><div><b>Full screen</b><small>Or double-click the title bar.</small></div>${sw('ocfull', $('#win').classList.contains('full'), 'full')}</div>
      <div class="set"><div><b>Text and buttons size</b><small>The window's own scale, from 70% to 160%.</small></div><div><input type="range" id="ocui" min="70" max="160" step="5" value="${Math.round(uiSize * 100)}"><span id="ocuiv">${Math.round(uiSize * 100)}%</span></div></div>
      <div class="set"><div><b>Reset the window</b><small>Back to its first place and size.</small></div><button class="btn" data-act="winreset">Reset</button></div></section>
    <section><h2>Looks</h2>${['home', 'book', 'tube'].map(s => `<div class="set"><div><b>${{ home: 'Skyrim.net', book: 'SkyBook', tube: 'SkyTube' }[s]}</b><small>Dark or light.</small></div><div class="segs"><button class="${THEME[s] === 'dark' ? 'on' : ''}" data-act="themeset" data-s="${s}" data-v="dark">Dark</button><button class="${THEME[s] === 'light' ? 'on' : ''}" data-act="themeset" data-s="${s}" data-v="light">Light</button></div></div>`).join('')}</section>
  </div></div>`;
}
function pageAbout() {
  return `<div class="oc"><div class="in"><h1>About Oculory</h1><p class="sub">Version ${esc(S.version || '?')}</p>
    <section><p>Oculory is the browser of the resonance network: the chatbox's World chat, its people and their pictures, in a window of its own. Everything on its pages comes from the game and SkyrimNet: what the people of the channel post, the pictures Phantasm and their devices take, their flare and their factions.</p>
    <p>Sites: <b>Skyrim.net</b> (news and what is talked about), <b>World chat</b>, <b>SkyBook</b> (people, their posts and pictures, groups), <b>SkyTube</b> (shorts) and <b>Flare</b> (the points market: embellishments for names, messages and portraits).</p></section></div></div>`;
}

let faceFor = '';   // 2.7.2: whose portrait's buttons are shown on their page
let meetFor = '';   // 2.8.5: whose Meet up form is shown on their page
// ---- the picture viewer ------------------------------------------------------------------------------------------------------
function lightboxHtml() { return `<div class="lb ${THEME.book}" role="dialog" aria-label="Picture"><div class="im"><div class="pan"><div class="hold"><img alt="" draggable="false"></div></div><button class="x" data-act="lbclose" aria-label="Close">\u2715</button><div class="zoomb"><button data-act="lbzoom" data-a="-1" title="Further away">\u2212</button><button class="t" data-act="lbzoom" data-a="0" title="All of it">Whole</button><button data-act="lbzoom" data-a="1" title="Closer (or click the picture)">+</button></div></div><aside></aside></div>`; }
function openLightbox(src, who, kind, desc, postId, opts) {
  const lb = cur.el.querySelector('.lb'); if (!lb) return;
  const img = lb.querySelector('img'), aside = lb.querySelector('aside');
  const o = opts || {}, idx = o.idx || 0;
  if (LB.src !== src) { LB.src = src; LB.z = 1; LB.x = LB.y = 0; LB.side = 0; }   // the same one again (the page was drawn anew): as it was
  img.onload = () => lbLay(true);
  if (img.getAttribute('src') !== src) img.src = src;
  lb.dataset.post = postId || '';
  lb.dataset.i = idx;
  let directUrl = o.url || '';
  if (!directUrl) {
    if (postId) directUrl = 'http://skyrim.net/skybook/post/' + postId + (idx > 0 ? '/' + idx : '');
    else if (who && (o.id || o.file)) directUrl = 'http://skyrim.net/skybook/' + (isYou(who) ? 'me' : slug(who)) + '/photo/' + encodeURIComponent(o.id || o.file);
  }
  LB.url = directUrl; LB.who = who || ''; LB.kind = kind || ''; LB.desc = desc || ''; LB.postId = postId || 0;
  LB.opts = { url: directUrl, id: o.id || '', file: o.file || '', idx };
  if (directUrl) {
    urlIn.value = directUrl;
    $('#status').textContent = directUrl;
  }
  const p = postId ? S.posts.get(postId) : null;
  const shareTitle = (who || 'SkyBook') + (kind ? ' \u00b7 ' + kind.split(' \u00b7 ')[0] : '');
  const acts = directUrl ? `<div class="lb-acts">${shareBtnHtml(directUrl, shareTitle, 'skybook')}<button type="button" class="share-btn" data-act="copyLink" data-url="${esc(directUrl)}" title="Copy direct link">${LINK_SVG}Copy link</button></div>` : '';
  aside.innerHTML = `<div style="display:flex;gap:10px;align-items:center">${av(who, 40)}<div><b ${goP(who)}>${nt(who)}</b><div style="font-size:13px;color:#8a8d91">${esc(kind)}</div></div></div>
    ${acts}${p && p.text ? `<div class="body">${textHtml(p.text)}</div>` : ''}<div class="desc">${esc(desc || '')}</div>${p ? reactsHtml(p.id, false, true) + commentsHtml(p.id) : ''}`;
  lb.classList.add('on');
  lbLay(true);
  aside.scrollTop = LB.side;
}
function closeLightbox() {
  const lb = cur && cur.el && cur.el.querySelector('.lb');
  if (lb) lb.classList.remove('on');
  LB.src = ''; LB.url = ''; LB.postId = 0; LB.who = ''; LB.kind = ''; LB.desc = ''; LB.opts = null;
  if (cur && cur.hist && cur.hist[cur.hi]) {
    const u = urlOf(cur.hist[cur.hi]);
    urlIn.value = u;
    $('#status').textContent = u;
  }
}
// 2.7.2: the picture whole at first (a tall one was cut off below), then closer: a click on it or the buttons, Ctrl and the
// wheel. What does not fit scrolls: the wheel, the bars, or dragged with the mouse.
const LB = { src: '', url: '', who: '', kind: '', desc: '', postId: 0, opts: null, z: 1, x: 0, y: 0, side: 0, drag: null };
function lbOn() { return cur && cur.el.querySelector('.lb.on'); }
function lbSizes(lb) {
  const pan = lb.querySelector('.pan'), img = lb.querySelector('img'), im = lb.querySelector('.im');
  const W = im.clientWidth, H = im.clientHeight, nw = img.naturalWidth, nh = img.naturalHeight, pad = 16;
  if (!W || !H || !nw || !nh) return null;
  const fit = Math.min((W - 2 * pad) / nw, (H - 2 * pad) / nh, 1.5);
  return { pan, img, W, H, nw, nh, pad, fit, most: Math.max(4, 1.5 / fit), wide: Math.max(1.6, Math.min((W - 2 * pad) / nw, 1.5) / fit) };
}
function lbLay(keep, px, py) {   // px, py: the spot of the window that stays where it is
  const lb = lbOn(); if (!lb) return;
  lb.classList.toggle('slim', cur.el.clientWidth < 860);
  const s = lbSizes(lb); if (!s) return;
  LB.z = Math.max(1, Math.min(LB.z, s.most));
  const { pan, img, W, H, pad } = s, old = { w: img.offsetWidth, h: img.offsetHeight, l: img.offsetLeft, t: img.offsetTop, x: pan.scrollLeft, y: pan.scrollTop };
  const w = Math.round(s.nw * s.fit * LB.z), h = Math.round(s.nh * s.fit * LB.z), big = LB.z > 1.001;
  const hw = Math.max(big ? pan.clientWidth || W : W, w + 2 * pad), hh = Math.max(big ? pan.clientHeight || H : H, h + 2 * pad);
  const l = Math.max(pad, Math.round((hw - w) / 2)), t = Math.max(pad, Math.round((hh - h) / 2)), hold = pan.firstElementChild;
  pan.classList.toggle('big', big && (w + 2 * pad > W || h + 2 * pad > H));
  hold.style.width = hw + 'px'; hold.style.height = hh + 'px';
  img.style.width = w + 'px'; img.style.height = h + 'px'; img.style.left = l + 'px'; img.style.top = t + 'px';
  if (keep) { pan.scrollLeft = LB.x; pan.scrollTop = LB.y; }
  else if (old.w) {
    const cx = px === undefined ? W / 2 : px, cy = py === undefined ? H / 2 : py;
    pan.scrollLeft = (old.x + cx - old.l) / old.w * w + l - cx;
    pan.scrollTop = (old.y + cy - old.t) / old.h * h + t - cy;
  }
  LB.x = pan.scrollLeft; LB.y = pan.scrollTop;
  lb.querySelector('.zoomb .t').textContent = big ? 'Whole' : Math.round(s.fit * 100) + ' %';
}
function lbZoom(dir, px, py) {
  LB.z = dir === 0 ? 1 : LB.z * (dir > 0 ? 1.3 : 1 / 1.3);
  lbLay(false, px, py);
}
function lbSpot(e) { const r = lbOn().querySelector('.im').getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top]; }
addEventListener('mousedown', e => {
  const pan = !e.button && e.target.closest && e.target.closest('.lb.on .pan'); if (!pan) return;
  const r = pan.getBoundingClientRect();
  if (e.clientX - r.left > pan.clientWidth || e.clientY - r.top > pan.clientHeight) return;   // the bars are the page's own
  LB.drag = { x: e.clientX, y: e.clientY, l: pan.scrollLeft, t: pan.scrollTop, far: 0, on: e.target.nodeName === 'IMG' };
  e.preventDefault();
});
addEventListener('mousemove', e => {
  const d = LB.drag, lb = d && lbOn(); if (!lb) { LB.drag = null; return; }
  if (e.buttons === 0) { LB.drag = null; return; }
  const pan = lb.querySelector('.pan');
  d.far = Math.max(d.far, Math.abs(e.clientX - d.x) + Math.abs(e.clientY - d.y));
  if (d.far > 4) { pan.scrollLeft = d.l + d.x - e.clientX; pan.scrollTop = d.t + d.y - e.clientY; }
});
addEventListener('mouseup', e => {
  const d = LB.drag, lb = lbOn(); LB.drag = null;
  if (!d || !lb || d.far > 4 || !d.on) return;
  const s = lbSizes(lb); if (!s) return;
  LB.z = LB.z > 1.001 ? 1 : s.wide;
  lbLay(false, ...lbSpot(e));
});
addEventListener('wheel', e => {
  if (!e.ctrlKey || !(e.target.closest && e.target.closest('.lb.on .im'))) return;
  e.preventDefault(); lbZoom(e.deltaY < 0 ? 1 : -1, ...lbSpot(e));
}, { passive: false });
addEventListener('scroll', e => {
  if (!e.target.closest || !e.target.closest('.lb.on')) return;
  if (e.target.nodeName === 'ASIDE') LB.side = e.target.scrollTop;
  else if (e.target.classList.contains('pan')) { LB.x = e.target.scrollLeft; LB.y = e.target.scrollTop; }
}, true);
