// ===================================================================================================================
// What Oculory shows, as the plugin gives it. The chat lines, the roster and the reactions reach this page as they reach
// the chatbox (cbAdd, cbWorld, cbReact, cbYou); the rest is the browser's own (obInit, obShow, obProfile, obPeople).
// Nothing here is made up: a page with nothing to show says so.
// ===================================================================================================================
const CH = {}, FILTERS = {};   // the drawn scenery's people and filters: not used here
const S = {
  player: 'You', ready: false, open: false, world: true, sn: true, version: '',
  key: { mod: 1, code: 28 }, pause: false,
  lids: new Set(), counts: {}, history: 1000,   // 2.3.0
  lines: [],                   // World lines in order: { id, who, you, kind, text, time, post, re }
  posts: new Map(),            // post number -> post
  comments: new Map(),         // post number -> its comments (lines)
  roster: new Map(),           // lower-case name -> the row (name, role, group, color, title, badge, flare, avatar...)
  you: { flare: 0, badges: [], score: 0, next: 0, from: 0 },
  badges: {}, boosts: [], reactions: true, showBadges: true,
  reacts: {},                  // post number -> its reaction state
  people: [],                  // the browser's people (WorldChat::People)
  pictures: {},                // name -> [{ f, k: portrait | selfie | photo | eye, d, at, of, id }]
  profiles: {},                // name -> the last profile the plugin gave
  page: {},                    // the page's own saved state
  shorts: [],                  // SkyTube's shorts (none until NPCs film them)
  songs: [],                   // 2.10.0: SkyTube Music bard tracks
  shops: {},                   // lower-case name -> a merchant's wares [{ id, n, price, count, f }]
  meetings: [],                // 2.8.5: active/scheduled NPC meetings [{ id, who, place, when, eta, clock, state, intel }]
};
const NO_CAPTION = '\uD83D\uDCF7';
const lower = s => String(s || '').toLowerCase();
const send = (cmd, arg) => {
  const text = cmd + '\u001f' + (arg == null ? '' : typeof arg === 'string' ? arg : JSON.stringify(arg));
  try { if (window.sncb) window.sncb(text); } catch (e) { /* not in the game */ }
};
const parse = a => { if (a == null || a === '') return null; if (typeof a !== 'string') return a; try { return JSON.parse(a); } catch (e) { return null; } };
function guard(name, fn) {
  return function (arg) {
    try { fn(arg); } catch (e) { send('log', name + ': ' + (e && e.message ? e.message : e)); }
  };
}

// ---- a World line's target: "chat:you|id=12|pic=a.jpg|cap=...|pd=...|more=b.jpg,c.jpg|mpd=...|re=9|rew=...|ret=...|rep=..."
function field(target, key) {
  const t = String(target || ''), at = t.indexOf('|' + key + '=');
  if (at < 0) return '';
  const raw = t.slice(at + key.length + 2).split('|')[0];
  try { return decodeURIComponent(raw); } catch (e) { return raw.replace(/%7C/gi, '|').replace(/%25/g, '%'); }
}
const KINDS = { chat: 'Chat', trade: 'Trade', lfm: 'LFM', lfg: 'LFG', defense: 'Defense', guild: 'Recruit', news: 'News', hardcore: 'Hardcore', system: 'Network', party: 'Party', faction: 'Faction' };
function readLine(m) {
  const target = String(m.target || ''), head = target.split('|')[0].split(':');
  const type = head[0] || 'chat', mark = head[1] || '';
  const L = {
    lid: m.id, who: m.speaker || '', you: mark === 'you', divine: mark === 'divine', ad: mark === 'ad', type,
    text: m.text === NO_CAPTION ? '' : String(m.text || ''), time: m.time || 0,
    id: +field(target, 'id') || 0, re: +field(target, 're') || 0,
    reWho: field(target, 'rew'), reText: field(target, 'ret'), rePic: field(target, 'rep'), reWords: field(target, 'rwd'),
    pics: [], deal: +field(target, 'deal') || 0, lex: field(target, 'lex'), edited: !!field(target, 'ed'),
  };
  if (L.you) L.who = S.player;
  const pic = field(target, 'pic');
  if (pic) {
    L.pics.push({ f: pic, d: field(target, 'pd') });
    const more = field(target, 'more'), descs = field(target, 'mpd').split('\u001e');
    if (more) more.split(',').forEach((f, i) => { if (f) L.pics.push({ f, d: descs[i] || '' }); });
    L.cap = field(target, 'cap');
    const c = /\[caption\s*[:=-]?\s*([^\]]*)\]\s*/i.exec(L.text);   // a caption saved in the words (the chatbox does the same)
    if (c) { if (!L.cap) L.cap = c[1].trim(); L.text = (L.text.slice(0, c.index) + L.text.slice(c.index + c[0].length)).trim(); }
  }
  return L;
}
// Party and faction lines (2.0.0): "p:<id>[:you]|n=<party>[|mine]", "f:<badge>[:you]|n=<faction>", "sys" a party notice.
function readGroupLine(m) {
  const t = String(m.target || ''), you = /^[pf]:[^|:]*:you/.test(t);
  return { lid: m.id, who: you ? S.player : (m.speaker || ''), you, type: m.cat, text: String(m.text || ''), time: m.time || 0, id: 0, re: 0,
    label: t === 'sys' ? 'Party' : field(t, 'n') || KINDS[m.cat], sys: t === 'sys', pics: [] };
}
function addLine(m, quiet) {
  if (!m || (m.cat !== 'world' && m.cat !== 'party' && m.cat !== 'faction')) return false;
  if (m.id && S.lids.has(m.id)) return false;
  if (m.id) S.lids.add(m.id);
  const L = m.cat === 'world' ? readLine(m) : readGroupLine(m);
  S.lines.push(L);
  // 2.3.0: each channel keeps its own last lines (historyLines)
  const chan = l => l.type === 'trade' || l.type === 'party' || l.type === 'faction' ? l.type : 'world', ch = chan(L);
  S.counts[ch] = (S.counts[ch] || 0) + 1;
  while (S.counts[ch] > (S.history || 1000)) {
    S.lines.splice(S.lines.findIndex(l => chan(l) === ch), 1);
    S.counts[ch]--;
  }
  if (L.re) {
    if (!S.comments.has(L.re)) S.comments.set(L.re, []);
    S.comments.get(L.re).push(L);
  }
  if (L.id && !L.re) S.posts.set(L.id, L);
  if (!quiet) changed('lines');
  return true;
}

// ---- people ---------------------------------------------------------------------------------------------------------
const row = name => S.roster.get(lower(name)) || null;
const isYou = name => lower(name) === lower(S.player) || name === '@you';
function personOf(name) {
  if (isYou(name)) return { name: S.player, you: true, flare: S.you.flare || 0, badges: S.you.badges || [], avatar: S.you.avatar || '', score: S.you.score || 0, cos: S.you.cos || null, curse: S.you.curse || null };
  const r = row(name) || S.people.find(p => lower(p.name) === lower(name)) || { name };
  return { ...r, badges: r.badge ? [r.badge] : [] };
}
const flareOf = name => personOf(name).flare || 0;
function badgeOk(b) {   // a secret guild's sigil shows only to a fellow member, as in World chat
  const B = S.badges[b];
  return B && S.showBadges && (!B.secret || (S.you.badges || []).includes(b));
}
function badgeChip(b, big) {
  const B = S.badges[b]; if (!B) return '';
  return `<span class="bdg${big ? ' big' : ''}${B.secret ? ' sec' : ''}" style="--bc:${esc(B.color || '#c9a35a')}" title="${esc(B.label)}${B.secret ? ' (only fellow members see it)' : ''}">${BADGE_ICON[b] || ''}<b>${esc(big ? B.label : (B.tag || B.label))}</b></span>`;
}
const flareMark = t => t ? `<span class="fmk" title="Flare ${t}: ${esc(FLARE_NAMES[t] || '')}">${FLARE_MARK[t] || ''}</span>` : '';
// A name as Skyrim.net shows it: its flare mark, the name in its flare effect, the first badge.
function nt(name, o = {}) {
  const P = personOf(name), b = (P.badges || []).filter(badgeOk)[0], c = P.cos;
  const cn = OcCos.nameClass(c), cs = OcCos.nameStyle(c);
  return `<span class="ntag${o.cls ? ' ' + o.cls : ''}" data-who="${esc(P.name || name)}">${o.mark === false ? '' : flareMark(P.flare)}<span class="flr${P.flare ? ' flare' + P.flare : ''}${cn ? ' ' + cn : ''}"${cs ? ` style="${cs}"` : ''}>${esc(OcCurse.name(P.curse, P.name || name))}</span>${o.badge === false || !b ? '' : badgeChip(b)}${o.badge === false ? '' : OcCos.badgeHtml(c)}</span>`;
}
// What someone wrote, with their chat effect and emoji pack from Flare (2.0.0): html is already escaped.
const cosText = (name, html) => { const c = personOf(name).cos, k = OcCos.msgClass(c), h = OcCos.emojiHtml(html, c); return k ? `<span class="${k}">${h}</span>` : h; };
const initials = n => String(n || '?').split(/\s+/).filter(Boolean).slice(0, 2).map(w => w[0]).join('').toUpperCase();
// A face: the Phantasm portrait the plugin keeps under avatars/, else initials on their colour.
function av(name, size = 40, cls = '') {
  const P = personOf(name), cu = P.curse || null, faces = OcCurse.swaps(cu) ? [...S.roster.values()].filter(r => r.avatar && r.name !== P.name) : [];   // 2.4.0
  // 2.6.1: another's face for half a minute, not another at every redraw (the page flickered with them)
  let h0 = 0; if (faces.length) for (const c of (P.name || name) + Math.floor(Date.now() / 30000)) h0 = (h0 * 31 + c.codePointAt(0)) >>> 0;
  const src = faces.length ? faces[h0 % faces.length].avatar : P.avatar || '';
  const st = `width:${size}px;height:${size}px`;
  let h;
  if (src) h = `<img class="av ${cls}" data-who="${esc(P.name || name)}" src="${esc(src)}" alt="" style="${st};border-radius:50%;object-fit:cover">`;
  else {
    const col = P.color || '#5a4a2e';
    h = `<span class="av ini ${cls}" data-who="${esc(P.name || name)}" style="${st};border-radius:50%;display:inline-grid;place-items:center;flex:none;background:${esc(col)}33;border:1px solid ${esc(col)}88;color:${esc(col)};font:700 ${Math.round(size * 0.38)}px var(--ui)">${esc(initials(P.name || name))}</span>`;
  }
  const f = OcCurse.face(cu);
  if (f) h = `<span class="${f.cls}" style="display:inline-grid;flex:none;width:${size}px;height:${size}px;${f.css}">${h}${f.over}</span>`;
  return OcCos.wrap(h, P.cos, size);   // a Flare frame, adornment or tint around it (2.0.0)
}
const picNew = {};   // 2.2.1: pictures written over since (NR), under the new names the plugin gives them
OcDeals.init(m => send('deal', m), f => pic(f), () => send('chatbox', ''));   // 2.3.0: the offer cards (web/deals.js)
window.cbDeals = guard('cbDeals', a => OcDeals.set((parse(a) || {}).cards));
const gameSlot = l => OcGames.has(l.id) ? `<div data-gameid="${l.id}"></div>` : '';   // 2.8.0
const dealSlot = l => gameSlot(l) + dealSlot_(l);
const dealSlot_ = l => l.deal ? `<div class="ocdslot" data-dealid="${l.deal}"></div>` : '';
const fillDeals = root => { root.querySelectorAll('[data-gameid]').forEach(x => { const c = OcGames.make(x.dataset.gameid); if (c) x.replaceWith(c); else x.remove(); }); root.querySelectorAll('[data-dealid]').forEach(x => x.replaceWith(OcDeals.make(x.dataset.dealid))); root.querySelectorAll('[data-lex]').forEach(x => { OcLex.link(x, x.dataset.lex); x.removeAttribute('data-lex'); }); };
const lexAt = l => l.lex ? ` data-lex="${esc(l.lex)}"` : '';   // 2.3.0: the Lexicon's entries a line quotes (web/lexpop.js)
OcLex.init(id => send('lexEntry', id), id => goTo('lex:' + id));
window.cbLexEntry = guard('cbLexEntry', a => OcLex.set(parse(a)));
const pic = f => 'pictures/' + (picNew[f] ? 'fresh/' + encodeURIComponent(picNew[f]) : f.split('/').map(encodeURIComponent).join('/'));   // 2.5.0: the Hall's lie in hall/
// 2.8.0: lists show the small copies (pictures/small); a picture without one, from before, is shown itself
const picS = f => !/^(nsfw\/)?(selfie|photo|eye|player_snap)_/.test(f) ? pic(f) : 'pictures/small/' + (picNew[f] ? encodeURIComponent(picNew[f]) : f.split('/').map(encodeURIComponent).join('/'));
addEventListener('error', e => { const i = e.target, at = i && i.nodeName === 'IMG' && i.getAttribute('src'); if (!at || !at.startsWith('pictures/small/')) return; const name = at.slice(15), fresh = Object.keys(picNew).some(f => encodeURIComponent(picNew[f]) === name); i.src = 'pictures/' + (fresh ? 'fresh/' : '') + name; }, true);
window.cbPicNew = guard('cbPicNew', a => { const d = parse(a) || {}; for (const f of Object.keys(d)) { if (picNew[f] === d[f]) continue; const old = pic(f), small = picS(f); picNew[f] = d[f]; document.querySelectorAll('img').forEach(i => { const at = i.getAttribute('src'); if (at === old) i.src = pic(f); else if (at === small) i.src = picS(f); }); } });
const GROUPS = { court: 'Court', faction: 'Faction', legend: 'Legend', notable: 'Notable', divine: 'The gods', follower: 'Follower', met: 'Met you', added: 'Added', local: 'Local', questgiver: 'Has work', worker: 'Works for you', trader: 'Trader' };

// ---- what changed reaches the page ---------------------------------------------------------------------------------
// 2.6.1: a closed browser draws nothing (it drew every change of the channel all along, a third of a second each with the
// World page left open); a page that takes long to draw is drawn less often; and nothing is drawn between a mouse button's
// press and its release, or the thing pressed was no longer there to be clicked.
let pend = 0, held = false, drawTook = 0;
function flushChanges() {
  pend = 0;
  if (held || S.closed) return;
  const d = S.dirty || {}; S.dirty = {};
  if (!Object.keys(d).length || typeof onData !== 'function') return;
  const t = performance.now();
  onData(d);
  drawTook = performance.now() - t;
}
function changed(what) {
  S.dirty = S.dirty || {};
  S.dirty[what] = true;
  if (pend || S.closed) return;
  pend = setTimeout(flushChanges, Math.min(1500, Math.max(120, drawTook * 12)));
}
addEventListener('mousedown', () => { held = true; }, true);
addEventListener('mouseup', () => { setTimeout(() => { held = false; if (S.dirty && Object.keys(S.dirty).length && !pend) flushChanges(); }, 0); }, true);   // (after the click)
addEventListener('mousemove', e => { if (held && e.buttons === 0) { held = false; if (!pend) flushChanges(); } }, true);   // let go outside the window

window.cbPing = guard('cbPing', () => send('ready', ''));
window.obInit = guard('obInit', a => {
  const d = parse(a) || {};
  S.player = d.player || S.player; S.version = d.version || ''; S.page = d.page || {}; S.world = d.world !== false; S.sn = d.sn !== false;
  S.key = d.key || S.key; S.pause = !!d.pause; S.quote = d.quote || { rows: 2, flare: true };
  S.people = d.people || []; S.pictures = d.pictures || {}; S.shorts = d.shorts || []; S.songs = d.songs || [];
  S.lines = []; S.lids.clear(); S.counts = {}; S.posts.clear(); S.comments.clear();
  if (d.history) S.history = d.history;
  OcEmo.set(d.emojis || []);   // 2.7.1: emojis of your own, before the posts that have them
  (d.backlog || []).forEach(m => addLine(m, true));
  S.closed = d.closed === true;
  S.ready = true;
  if (typeof onInit === 'function') onInit();
  changed('all');
});
window.obShow = guard('obShow', a => {
  const d = parse(a) || {};
  S.open = true;
  S.closed = false; held = false;
  if (d.people) S.people = d.people;
  if (d.pictures) S.pictures = d.pictures;
  if (d.shorts) S.shorts = d.shorts;
  if (d.songs) S.songs = d.songs;
  if ('world' in d) S.world = !!d.world;
  if (d.quote) S.quote = d.quote;
  S.outside = !!d.outside; S.chat = !!d.chat;   // 2.7.2: the chatbox beside this window
  if (typeof onShow === 'function') onShow();
  changed('people');
  changed('shorts');
  changed('music');
});
window.obHide = guard('obHide', () => { S.open = false; S.closed = true; if (typeof stopShort === 'function') stopShort(); if (typeof stopMusic === 'function') stopMusic(); if (typeof onHide === 'function') onHide(); });
window.obShorts = guard('obShorts', a => { const d = parse(a) || {}; S.shorts = d.shorts || []; changed('shorts'); });
window.obMusic = guard('obMusic', a => { const d = parse(a) || {}; S.songs = d.songs || []; changed('music'); });
// 2.1.4: your SkyBook friends and requests: {on, friends [{name, day}], incoming [{id, name, day}], outgoing, today}
S.friends = { on: true, friends: [], incoming: [], outgoing: [], today: 0 };
window.cbFriends = guard('cbFriends', a => { const d = parse(a); if (d && typeof d === 'object') { S.friends = d; changed('friends'); } });
// 2.1.6: what waits for you, as on your avatar beside the chatbox: {n, whispers, posts, friends, requests, invites, list}
S.notices = { n: 0, list: [] };
S.noticeWas = {};   // 2.7.1: those that were new as the Notifications opened, marked as new while they are open
window.cbNotices = guard('cbNotices', a => { const d = parse(a); if (d && typeof d === 'object') { S.notices = d; if (typeof drawTabs === 'function' && cur) { drawTabs(); if (noticesOpen(cur.hist[cur.hi])) noticesSeen(); } changed('friends'); } });
const nBadge = () => (S.notices.n ? `<b class="frbadge" title="${esc(noticeText(S.notices))}">${S.notices.n > 99 ? '99+' : S.notices.n}</b>` : '');
function noticeText(n) {
  const one = (c, a, b) => (c ? c + ' ' + (c === 1 ? a : b) : '');
  return [one(n.whispers, 'whisper', 'whispers'), one(n.posts, 'answer or mention', 'answers and mentions'), one(n.requests, 'friend request', 'friend requests'),
    one(n.friends, 'friend request answered', 'friend requests answered'), one(n.honours, 'new achievement', 'new achievements'), one(n.invites, 'group invitation', 'group invitations')].filter(Boolean).join(', ');
}
function friendRel(name) {   // you and name on SkyBook: 'friends', 'sent', 'received' or ''
  const k = lower(name), f = S.friends || {};
  if ((f.friends || []).some(x => lower(x.name) === k)) return 'friends';
  if ((f.incoming || []).some(x => lower(x.name) === k)) return 'received';
  if ((f.outgoing || []).some(x => lower(x.name) === k)) return 'sent';
  return '';
}
window.obProfile = guard('obProfile', a => { const p = parse(a); if (p && p.name) { S.profiles[lower(p.name)] = p; changed('profile'); } });
window.obShop = guard('obShop', a => { const d = parse(a); if (d && d.name) { S.shops[lower(d.name)] = d.items || []; changed('profile'); } });
window.obPeople = guard('obPeople', a => { const d = parse(a) || {}; S.people = d.people || S.people; S.pictures = d.pictures || S.pictures; changed('people'); });
S.groups = []; S.guilds = {};
window.obGroups = guard('obGroups', a => { const d = parse(a); if (Array.isArray(d)) { S.groups = d; changed('groups'); } });
window.obGuild = guard('obGuild', a => { const d = parse(a); if (d && d.id) { S.guilds[d.id] = d; changed('groups'); } });
window.obNote = guard('obNote', a => { if (typeof note === 'function') note(parse(a) || String(a)); });
window.obLinkPreview = guard('obLinkPreview', a => { const d = parse(a); if (d && typeof OcLinks !== 'undefined') OcLinks.set(d); });
window.cbAdd = guard('cbAdd', a => addLine(parse(a)));
// 2.6.6: a World post changed by its writer, or taken back
window.cbEdit = guard('cbEdit', a => {
  const m = parse(a); if (!m) return;
  const L = readLine(m), i = S.lines.findIndex(l => l.id && l.id === L.id);
  if (i < 0) return;
  Object.assign(S.lines[i], L);
  changed('lines');
});
window.cbGone = guard('cbGone', a => {
  const id = Number((parse(a) || {}).id), i = S.lines.findIndex(l => Number(l.id) === id);
  if (i < 0) return;
  const L = S.lines[i];
  S.lines.splice(i, 1); S.posts.delete(L.id);
  if (L.re && S.comments.has(L.re)) S.comments.set(L.re, S.comments.get(L.re).filter(l => l !== L));
  changed('lines');
});
window.cbMany = guard('cbMany', a => { (parse(a).messages || []).forEach(m => addLine(m, true)); changed('lines'); });
window.cbClear = guard('cbClear', () => { S.lines = []; S.lids.clear(); S.counts = {}; S.posts.clear(); S.comments.clear(); changed('all'); });
window.cbWorld = guard('cbWorld', a => {
  const d = parse(a) || {};
  // 2.6.1: the whole channel once ("rev"), then what changed since ("after"): see the chatbox's cbWorld
  if (typeof d.after === 'number' && d.after !== S.rev) {
    if (!S.askedAll) { S.askedAll = setTimeout(() => { S.askedAll = 0; }, 3000); send('worldFull', ''); }
    return;
  }
  if (typeof d.rev === 'number') S.rev = d.rev;
  if (d.enabled !== undefined) S.world = d.enabled !== false;
  if (d.history) S.history = d.history;
  if (typeof d.after !== 'number') S.roster.clear();
  (d.gone || []).forEach(n => S.roster.delete(lower(n)));
  (d.some || d.roster || []).forEach(r => S.roster.set(lower(r.name), r));
  if (d.badges) S.badges = d.badges;
  if (d.you) S.you = d.you;
  if (d.boosts) S.boosts = d.boosts;
  if (d.shows) S.shows = d.shows; if (d.trade) S.trade = d.trade;   // 2.6.0: cards on trade posts in World, or in Trade alone
  if (Array.isArray(d.meetings)) S.meetings = d.meetings;           // 2.8.5: scheduled NPC meetings
  if (typeof d.after !== 'number' || 'reactions' in d) S.reactions = d.reactions !== false;
  if (typeof d.after !== 'number' || 'showBadges' in d) S.showBadges = d.showBadges !== false;
  changed('people');
});
window.cbYou = guard('cbYou', a => { const y = parse(a); if (y) { S.you = y; changed('you'); } });
window.cbReact = guard('cbReact', a => {
  const d = parse(a); if (!d) return;
  if (d.all) d.all.forEach(x => { S.reacts[x.id] = x; });   // 2.6.1: a save's, together
  else if (d.id) S.reacts[d.id] = d;
  else return;
  if (d.hype) S.you.hype = d.hype;
  changed('reacts');
});
// 2.6.6: of the chatbox's gear page: how a reply shows what it answers, and whether the typing box's buttons fold into one
function boxLooks(d) {
  const st = d.style || {}, q = S.quote || (S.quote = { rows: 2, flare: true });
  if (st.quoteStyle) q.style = st.quoteStyle;
  if (st.quoteRows) q.rows = st.quoteRows;
  if (st.quoteFlare !== undefined) q.flare = st.quoteFlare !== false;
  if (d.typeBox) q.fold = d.typeBox.fold === true;
}
window.cbSettings = guard('cbSettings', a => { boxLooks(parse(a) || {}); changed('lines'); });
// The chatbox's own calls reach every view; the browser has nothing to do with these.
['cbInit', 'cbFocus', 'cbBlur', 'cbFmr', 'cbScan', 'cbParty', 'cbProfiles', 'cbDraft', 'cbPinged'].forEach(f => { window[f] = () => {}; });

// ---- reactions: the counts as the plugin keeps them -------------------------------------------------------------------
function reactRow(id) {
  const st = S.reacts[id];
  if (!st || !st.emojis) return { list: [], total: 0, mine: '' };
  const list = st.emojis.map(e => ({ e: e.e, n: (e.who || []).length, who: e.who || [] })).filter(x => x.n);
  return { list, total: list.reduce((a, b) => a + b.n, 0), mine: st.myEmoji || '', own: !!st.own };
}
const REACT_PICK = ['\uD83D\uDC4D', '\u2764\uFE0F', '\uD83D\uDE02', '\uD83D\uDD25', '\uD83D\uDE2E', '\uD83D\uDE22', '\uD83E\uDD14', '\uD83C\uDF7F', '\uD83D\uDC4E', '\uD83E\uDD21', '\uD83E\uDDC2'];
function react(id, e) {
  if (reactRow(id).mine !== e) { wcp.used[e] = (wcp.used[e] || 0) + 1; saveState(); }   // 2.6.6: those you use most come first (the same again takes it back)
  send('react', { id: +id, r: 'emoji', e });
}
function hype(id, k) { send('react', { id: +id, r: 'boost', b: +k }); }
