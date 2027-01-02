// ===================================================================================================================
// 2.6.6: World's posts as on Discord, the same as in the chatbox: the pointer on a post brings up a small bar (your three
// most used reactions, all of them, reply or edit, forward, more), a right click the menu; your own posts are edited where
// they stand or deleted; words are selected and copied; and the typing box with its own buttons. The floating pieces lie in
// a layer of their own over the window (#wcl): the page under them is drawn again whenever something is posted.
// ===================================================================================================================
const PI = /*@CHATBOX:PI@*/{}, EMOJI_PICK = /*@CHATBOX:EMOJI_PICK@*/{};
const pIc = k => `<span class="pi"><svg viewBox="0 0 24 24" aria-hidden="true">${PI[k]}</svg></span>`;
const wcp = { ed: 0, sure: false, fwd: null, used: {}, open: new Set(), tab: 'Skyrim', memes: null, photos: null, morePhotos: false, q: { memes: '', photos: '', selfies: '' }, snaps: [], snapWant: null };

// ---- words marked as on Discord, and a post passed on (as the chatbox writes it)
const FWD_RX = /^([\s\S]*?)\s*Forwarded from ([^:"\n]{1,60}): "([\s\S]*)"$/;
const MARK_RX = /(`)([^`\n]+)`|(\*\*)(?=\S)([\s\S]*?\S)\*\*|(__)(?=\S)([\s\S]*?\S)__|(~~)(?=\S)([\s\S]*?\S)~~|(\|\|)(?=\S)([\s\S]*?\S)\|\||(\*)(?=[^\s*])([^*\n]*?[^\s*])\*(?!\*)/g;
const MARK_CLS = { '`': 'mcode', '**': 'mb', '__': 'mu', '~~': 'ms', '||': 'mspoil', '*': 'mi_' };
function marks(text, deep = 0) {
  const t = String(text), rx = new RegExp(MARK_RX.source, 'g');
  let out = '', last = 0, m;
  while (deep < 5 && (m = rx.exec(t)) !== null) {
    const k = [1, 3, 5, 7, 9, 11].find(i => m[i]), mark = m[k], inner = m[k + 1];
    if (mark !== '`' && /\w/.test(t.charAt(m.index - 1))) { rx.lastIndex = m.index + 1; continue; }   // in the middle of a word it is no mark
    const spoil = mark === '||' ? ` data-act="spoil" data-k="${esc(inner)}"${wcp.open.has(inner) ? '' : ' title="A spoiler: click to read it"'}` : '';
    out += textHtml(t.slice(last, m.index)) + `<span class="${MARK_CLS[mark]}${spoil && wcp.open.has(inner) ? ' on' : ''}"${spoil}>${mark === '`' ? esc(inner) : marks(inner, deep + 1)}</span>`;
    last = rx.lastIndex;
  }
  return out + textHtml(t.slice(last));
}
function wordsHtml(text) {
  const f = FWD_RX.exec(String(text)), v = f ? f[1] : String(text);
  return (/^>\s/.test(v) ? `<span class="mquote">${marks(v.replace(/^>\s+/, ''))}</span>` : v ? marks(v) : '') +
    (f ? `<span class="fwdb"><small>${pIc('fwd')} Forwarded</small><b>${esc(f[2])}:</b> ${marks(f[3])}</span>` : '');
}
const passedOn = t => { const f = FWD_RX.exec(String(t || '')); return f ? f[1] || f[2] + ': ' + f[3] : String(t || '').replace(/^>\s+/, ''); };
const plainWords = t => OcTags.plain(passedOn(t));

// ---- the layer
const wcl = document.createElement('div');
wcl.id = 'wcl';
wcl.innerHTML = '<div id="wcBar"></div><div id="wcMenu"></div><div id="wcPick"></div><div id="wcPanel"></div><div id="wcFmt"></div><div id="wcSug"></div>';
document.body.appendChild(wcl);
const wcBar = $('#wcBar'), wcMenuEl = $('#wcMenu'), wcPick = $('#wcPick'), wcPanel = $('#wcPanel'), wcFmt = $('#wcFmt'), wcSug = $('#wcSug');
let barAt = null, menuAt = null, overLayer = false, overPost = null, lastBox = null;
const inWorld = () => !!cur && cur.hist[cur.hi].p === 'world';
const lineAt = el => el ? S.lines.find(l => el.dataset.post ? l.id === +el.dataset.post : String(l.lid) === el.dataset.line) : null;
const isGroup = l => l.type === 'party' || l.type === 'faction';
const wordsOf = l => l.text || l.cap || '';
const lit = el => el.classList.contains('on');
function put(el, x, y, above) {   // shown at a place, kept on the screen; above: over y
  wcl.style.fontSize = 14.5 * (+win.style.getPropertyValue('--uis') || 1) + 'px';
  el.classList.add('on');
  const w = el.offsetWidth, h = el.offsetHeight;
  el.style.left = Math.round(clamp(x, 4, Math.max(4, innerWidth - w - 4))) + 'px';
  el.style.top = Math.round(clamp(above ? y - h : y, 4, Math.max(4, innerHeight - h - 4))) + 'px';
}
function shut(el) { el.classList.remove('on'); el.innerHTML = ''; }
function button(parent, cls, title, html, fn) {
  const b = document.createElement('button');
  b.type = 'button'; b.className = cls; b.title = title; b.innerHTML = html;
  b.addEventListener('click', e => { e.stopPropagation(); fn(b, e); });
  parent.appendChild(b);
  return b;
}
function wcShut() { barOff(); menuOff(); shut(wcPick); panelOff(); shut(wcFmt); shut(wcSug); fmtFor = null; }
wcl.addEventListener('mousedown', e => { if (!e.target.closest('input')) e.preventDefault(); });   // the box you type in keeps the keyboard
wcl.addEventListener('contextmenu', e => e.preventDefault());

// ---- the bar over a post
const quickRx = n => {
  const all = [...EMOJI_PICK.find(x => x[0] === 'Faces')[1].split(' '), ...REACT_PICK, ...Object.keys(wcp.used)].filter((e, i, a) => wcp.used[e] > 0 && (!/^:/.test(e) || OcEmo.has(e.slice(1, -1))) && a.indexOf(e) === i).sort((a, b) => wcp.used[b] - wcp.used[a]);
  ['\uD83D\uDD25', '\uD83D\uDC4D', '\u2764\uFE0F', '\uD83D\uDE02'].forEach(e => { if (!all.includes(e)) all.push(e); });
  return all.slice(0, n);
};
function barOff() { if (barAt) barAt.classList.remove('hov'); barAt = null; overLayer = false; shut(wcBar); }
function barOn(el) {
  const l = lineAt(el);
  if (!l || (l.sys && isGroup(l))) { barOff(); return; }
  if (barAt === el) { placeBar(); return; }
  barOff();
  barAt = el; el.classList.add('hov');
  if (l.id && S.reactions) {
    const mine = reactRow(l.id).mine;
    quickRx(3).forEach(e => button(wcBar, 'q' + (mine === e ? ' on' : ''), 'React with ' + e, OcCos.artHtml(e), () => { react(l.id, e); barOff(); }));
    wcBar.appendChild(document.createElement('i'));
    button(wcBar, '', l.you ? 'Add a reaction' : 'Add a reaction, or hype', pIc('smile'), b => wcPicker(l.id, b.getBoundingClientRect()));
  }
  if (l.you && l.id) button(wcBar, '', 'Edit', pIc('edit'), () => startEd(l));
  else if (S.world) button(wcBar, '', 'Reply', pIc('reply'), () => { barOff(); answerLine(l); });
  if (wordsOf(l) && S.world) button(wcBar, '', 'Forward', pIc('fwd'), b => { const r = b.getBoundingClientRect(); menuOn(el, r.left, r.bottom + 4, 'fwd'); });
  button(wcBar, '', 'More', pIc('more'), b => { const r = b.getBoundingClientRect(); menuOn(el, r.left, r.bottom + 4); });
  placeBar();
}
function placeBar() {
  if (!barAt) return;
  const log = barAt.closest('.log');
  if (!barAt.isConnected || !log || !barAt.offsetParent) { barOff(); return; }
  const r = barAt.getBoundingClientRect(), L = log.getBoundingClientRect();
  if (r.bottom < L.top + 6 || r.top > L.bottom - 6) { barOff(); return; }
  put(wcBar, 0, 0);
  const h = wcBar.offsetHeight;
  put(wcBar, L.left + log.clientWidth - wcBar.offsetWidth - 16, clamp(r.top - h * 0.55, L.top - h * 0.4, L.bottom - h));
}
const barMayGo = () => setTimeout(() => { if (!overLayer && !menuAt && !lit(wcPick) && overPost !== barAt) barOff(); }, 90);
$('#page').addEventListener('mouseover', e => {
  const el = overPost = e.target.closest('.wc .msg');
  if (e.buttons || menuAt || lit(wcPick)) return;
  if (el && !el.querySelector('.pedit')) barOn(el); else if (barAt) barMayGo();
});
$('#page').addEventListener('mouseleave', () => { overPost = null; barMayGo(); });
wcBar.addEventListener('mouseenter', () => { overLayer = true; });
wcBar.addEventListener('mouseleave', () => { overLayer = false; barMayGo(); });
$('#page').addEventListener('scroll', () => { placeBar(); if (menuAt) menuOff(); }, true);
addEventListener('resize', () => { barOff(); menuOff(); panelOff(); });

// ---- the menu
function menuOff() { if (menuAt) menuAt.classList.remove('hov'); menuAt = null; shut(wcMenuEl); wcMenuEl.classList.remove('plus'); }
function menuOn(el, x, y, part) {
  const l = lineAt(el);
  if (!l) return;
  const words = wordsOf(l), chosen = selWords(), god = personOf(l.who).group === 'divine', own = l.you;
  menuOff(); shut(wcPick);
  menuAt = el; el.classList.add('hov');
  const line = () => { if (wcMenuEl.lastChild && wcMenuEl.lastChild.nodeName !== 'HR') wcMenuEl.appendChild(document.createElement('hr')); };
  const item = (icon, text, fn, cls, stays) => button(wcMenuEl, 'mi' + (cls ? ' ' + cls : ''), '', `<span>${esc(text)}</span>${icon ? pIc(icon) : ''}`, b => { if (!stays) { menuOff(); barOff(); } fn(b); });
  if (part === 'fwd') {
    wcMenuEl.innerHTML = '<span class="mh">Forward to</span>';
    const to = t => () => passOn(l, t);
    item('', 'World', to('chat'));
    if (S.trade && S.trade.on) item('', 'Trade', to('trade'));
    item('', 'Party', to('party'));
    item('', 'Faction', to('faction'));
    line();
    ((S.friends && S.friends.friends) || []).slice(0, 4).forEach(f => { if (f.name !== l.who) item('say', f.name, () => send('draft', { to: f.name, fwd: passed(l) })); });
    line();
    item('', 'Whisper somebody else...', () => send('draft', { to: '', fwd: passed(l) }));
  } else {
    if (l.id && S.reactions) {
      const row = document.createElement('div'), mine = reactRow(l.id).mine;
      row.className = 'qs';
      quickRx(4).forEach(e => button(row, 'q' + (mine === e ? ' on' : ''), '', OcCos.artHtml(e), () => { menuOff(); barOff(); react(l.id, e); }));
      wcMenuEl.appendChild(row);
      item('smile', own ? 'Add Reaction' : 'Add Reaction or Hype', b => { const r = b.getBoundingClientRect(); menuOff(); wcPicker(l.id, r); }, '', true);
      line();
    }
    if (own && l.id) item('edit', 'Edit Post', () => startEd(l));
    if (S.world) item('reply', 'Reply', () => answerLine(l));
    if (words && S.world) item('fwd', 'Forward', () => menuOn(el, x, y, 'fwd'), '', true);
    line();
    if (chosen) item('copy', 'Copy Selection', () => copyWords(chosen));
    if (words) item('copy', 'Copy Text', () => copyWords(words));
    if (l.who && !own && !god) item('say', 'Whisper to ' + l.who, () => send('draft', { to: l.who }));
    if (own && l.id) {
      line();
      item('del', 'Delete Post', b => {   // asked once more, where it stands
        if (b.classList.contains('sure')) { menuOff(); barOff(); send('wcdel', String(l.id)); return; }
        b.classList.add('sure'); b.firstChild.textContent = 'Click again to delete it';
      }, 'red', true);
    } else if (l.id && l.who && !god) {
      line();
      item('flag', 'Report Post', () => send('report', { name: l.who, why: words ? 'this post: "' + words.slice(0, 200) + '"' : '' }), 'red');
    }
  }
  if (wcMenuEl.lastChild && wcMenuEl.lastChild.nodeName === 'HR') wcMenuEl.lastChild.remove();
  put(wcMenuEl, x, y);
}
$('#page').addEventListener('contextmenu', e => { if (e.target.closest('.wc')) e.preventDefault(); });
$('#page').addEventListener('mouseup', e => {   // on its release: not every engine tells of a context menu
  if (e.button !== 2) return;
  const el = e.target.closest('.wc .msg');
  if (el && !el.querySelector('.pedit') && !ctxOwn(e.target)) { e.preventDefault(); menuOn(el, e.clientX, e.clientY); }
});
document.addEventListener('mousedown', e => {
  const t = e.target;
  if (menuAt && !wcMenuEl.contains(t)) menuOff();
  if (lit(wcPick) && !wcPick.contains(t) && !t.closest('[data-act="rxpick"]')) { shut(wcPick); barMayGo(); }
  if (lit(wcPanel) && !wcPanel.contains(t) && !t.closest('.tbtns, #wcIn, [data-act="wcplus"]')) panelOff();
}, true);
let pickFor = 0;
function wcPicker(id, r) {
  if (lit(wcPick) && pickFor === id) { shut(wcPick); return; }
  shut(wcPick);
  pickFor = id;
  const own = (S.posts.get(id) || S.lines.find(l => l.id === id) || {}).you, first = quickRx(4);
  [...first, ...[...REACT_PICK, ...OcEmo.reactions(60).map(x => x[0])].filter(e => !first.includes(e))].forEach(e => button(wcPick, '', '', OcCos.artHtml(e), () => { react(id, e); shut(wcPick); barOff(); }));
  if (!own && S.boosts.length) {
    wcPick.appendChild(document.createElement('i'));
    S.boosts.forEach((b, k) => button(wcPick, 'h', b.name + ': ' + b.cost + ' hype', '\u2728' + esc(b.name), () => { hype(id, k); shut(wcPick); barOff(); }));
  }
  put(wcPick, r.left, r.bottom + 4);
  if (wcPick.getBoundingClientRect().top < r.bottom) put(wcPick, r.left, r.top - 4, true);
}

// ---- answering, passing on, editing
function answerLine(l) {
  wcp.fwd = null;
  if (l.id) { wcRe = l.id; if (wcType === 'party' || wcType === 'faction') wcType = 'chat'; wcAgain(true); return; }
  wcTo(l.type, wcChan === 'all' ? 'all' : l.type);
  const i = cur.el.querySelector('#wcIn');
  if (i && l.who && !l.you && !OcTags.raw(i).startsWith('@' + l.who)) { OcTags.watch(i); OcTags.put(i, 0, 0, l.who); i.selectionStart = i.selectionEnd = i.value.length; }
}
function passed(l) {   // one passed on again is still its writer's
  const w = wordsOf(l), was = FWD_RX.exec(w), f = was ? { who: was[2], text: was[3] } : { who: l.who || 'the Network', text: w };
  if (f.text.length > 300) f.text = f.text.slice(0, 300) + '...';
  return f;
}
function passOn(l, type) { wcRe = 0; wcTo(type, wcChan === 'all' ? 'all' : type === 'chat' ? 'all' : type); wcp.fwd = passed(l); wcAgain(true); }
function startEd(l) {
  barOff(); menuOff();
  wcp.ed = l.id; wcp.sure = false;
  wcAgain(false);
  const f = cur.el.querySelector('#wcEd');
  if (f) { OcTags.watch(f); OcTags.load(f, l.text, nameAt); f.focus(); f.selectionStart = f.selectionEnd = f.value.length; }
}
function edOff() { wcp.ed = 0; wcp.sure = false; wcAgain(true); }
function wcSave(f) {
  const v = OcTags.raw(f.elements.t).trim(), l = S.lines.find(x => x.id === wcp.ed);
  if (!l) { edOff(); return; }
  if (!v && !l.pics.length) {
    if (wcp.sure) { edOff(); send('wcdel', String(l.id)); return; }
    wcp.sure = true;
    f.querySelector('small').textContent = 'Nothing left of it: enter again deletes the post, escape keeps it';
    return;
  }
  edOff();
  if (v !== l.text) send('wcedit', { id: l.id, text: v });
}
const editHtml = l => `<form class="pedit" data-form="wcedit"><input id="wcEd" name="t" value="${esc(l.text)}" maxlength="1000" autocomplete="off" spellcheck="false" aria-label="Edit your post"><button hidden></button><small>${wcp.sure ? 'Nothing left of it: enter again deletes the post, escape keeps it' : 'escape to <a data-act="edcancel">cancel</a> \u2022 enter to <a data-act="edsave">save</a>'}</small></form>`;

// ---- words selected in the posts
function plainOf(root, range) {
  let out = '';
  (function walk(n) {
    if (!range.intersectsNode(n)) return;
    if (n.nodeType === 3) { out += n.nodeValue.slice(n === range.startContainer ? range.startOffset : 0, n === range.endContainer ? range.endOffset : n.nodeValue.length); return; }
    if (n.nodeType !== 1 || n.matches('.edited,small')) return;
    if (n.matches('.oemo')) { out += n.dataset.c ? ':' + n.dataset.c + ':' : '\uD83E\uDDC2'; return; }   // a drawing stands for its emoji
    if (n.matches('.cemo')) { out += n.title; return; }
    n.childNodes.forEach(walk);
  })(root);
  return out;
}
function selWords() {
  const s = getSelection();
  if (!s || !s.rangeCount || s.isCollapsed) return '';
  const r = s.getRangeAt(0), out = [];
  if (inWorld()) cur.el.querySelectorAll('.log .txw').forEach(t => { if (r.intersectsNode(t)) { const w = plainOf(t, r).trim(); if (w) out.push([lineAt(t.closest('.msg')), w]); } });
  return !out.length ? String(s).trim() : out.length < 2 ? out[0][1] : out.map(([l, w]) => ((l && l.who) || 'The Network') + ': ' + w).join('\n');
}
function copyWords(t) { send('clip', t); note('Copied'); }

// ---- the typing box
function typeBar() {
  const to = wcRe ? S.posts.get(wcRe) || S.lines.find(l => l.id === wcRe) : null, f = wcp.fwd;
  const strip = f ? `<div class="strip">Forwarding <b>${esc(f.who)}</b><em>${esc(plainWords(f.text))}</em>` : to ? `<div class="strip">Replying to <b>${esc(to.who || 'the Network')}</b><em>${esc(plainWords(wordsOf(to)))}</em>` : '';
  const b = (act, k, title, html, cls) => `<button type="button" class="tbx${cls || ''}" data-act="${act}" data-k="${k}" title="${title}">${html}</button>`;
  const shoots = 'Oculory closes for it, and the picture waits in the chatbox for your words';
  const slot = wcp.snaps.length ? wcp.snaps.map((sn, idx) => `<span class="slot ${sn.state}" title="${esc(sn.state === 'ready' ? 'Ready: ' + sn.desc : sn.state === 'failed' ? 'Not described (' + sn.why + '): it can still be posted, but people only see that it is a picture.' : 'Vision model is processing\u2026')}"><img src="${picS(sn.file)}" alt="">${sn.state === 'describing' ? '<span class="sspin"></span>' : ''}<button type="button" data-act="slotoff" data-i="${idx}" title="Remove picture">\u00d7</button></span>`).join('') : '';
  return `<form class="tbar" data-form="world">${strip ? strip + '<button type="button" data-act="wcre" data-id="0" title="Not after all">\u00d7</button></div>' : ''}<div class="tbox">${b('wcplus', '', 'Share a picture', pIc('plus'))}${slot}${tyPick()}<input id="wcIn" name="t" aria-label="Message" placeholder="${esc(wcSay())}" autocomplete="off"><button hidden></button>
    <span class="tbtns${(S.quote || {}).fold ? ' fold' : ''}${lit(wcPanel) ? ' on' : ''}">${b('wcpanel', '', 'Selfie, photo, snip, short, memes, emojis', pIc('apps'), ' fold1')}${b('wcpic', 'selfie', 'Selfie: you, with what is behind you. ' + shoots, pIc('selfie'))}${b('wcpic', 'snapquick', 'Photo: what you are looking at. ' + shoots, pIc('cam'))}${b('wcpic', 'snap', 'Snip: aim, take the picture, cut out the part you want. ' + shoots, pIc('snip'))}${b('wcpic', 'filmshort', 'Short: films what you see, for SkyTube. Oculory closes for it', pIc('film'))}<i></i>${b('wcpanel', 'Memes', "Memes: everyone's meme pictures, to post or to answer with", '<b class="mm">MEME</b>')}${b('wcpanel', 'Skyrim', 'Emojis', pIc('smile'))}</span></div></form>`;
}
function wcAct(d, a) {
  switch (d.act) {
    case 'wcpic': send(d.k, ''); break;
    case 'slotoff': { const idx = +d.i; const rm = wcp.snaps.splice(idx >= 0 ? idx : wcp.snaps.length - 1, 1)[0]; if (rm && rm.file) send('snapdrop', rm.file); if (!wcp.snaps.length) wcp.snapWant = null; wcAgain(true); break; }
    case 'spoil': wcp.open.add(d.k); a.classList.add('on'); a.title = ''; break;
    case 'edcancel': edOff(); break;
    case 'edsave': wcSave(a.closest('form')); break;
    case 'wcpanel': if (lit(wcPanel) && wcp.tab === (d.k || 'Skyrim')) panelOff(); else panelOn(d.k || 'Skyrim'); break;
    case 'wcplus': {
      const r = a.getBoundingClientRect();
      menuOff();
      [['upload', 'Share an Image...', () => send('shareimg', '')], ['paste', 'Paste an Image', () => send('pasteimg', 'asked')], 0, ['selfies', 'Selfies', () => panelOn('Selfies')], ['photo', 'Photos', () => panelOn('Photos')]].forEach(x => {
        if (!x) wcMenuEl.appendChild(document.createElement('hr'));
        else button(wcMenuEl, 'mi', '', `${pIc(x[0])}<span>${x[1]}</span>${x[0] === 'paste' ? '<small>Ctrl+V</small>' : ''}`, () => { menuOff(); x[2](); });
      });
      menuAt = a;
      wcMenuEl.classList.add('plus');
      put(wcMenuEl, r.left, r.top - 8, true);
      break;
    }
  }
}

// ---- the panel: emojis, memes, your photos
function panelOff() { if (!lit(wcPanel)) return; shut(wcPanel); const t = cur && cur.el.querySelector('.tbtns'); if (t) t.classList.remove('on'); }
function panelOn(tab) {
  const at = cur.el.querySelector('.tbtns');
  if (!at) return;
  at.classList.add('on');
  wcp.tab = tab;
  wcPanel.innerHTML = '<nav></nav>';
  EMOJI_PICK.filter(x => x[2] !== 'flare').forEach(x => button(wcPanel.firstChild, x[0] === tab ? 'on' : '', '', esc(x[0]), () => panelOn(x[0])));
  const kind = { Memes: 'memes', Photos: 'photos', Selfies: 'selfies' }[tab] || '';
  if (kind) {
    const q = document.createElement('input');
    q.placeholder = kind !== 'memes' ? 'Search what they show: a name, a place\u2026' : 'Search: smug, rage, laughing, a name\u2026';
    q.value = wcp.q[kind]; q.autocomplete = 'off'; q.spellcheck = false;
    q.addEventListener('input', () => { wcp.q[kind] = q.value; drawPics(kind); });
    q.addEventListener('keydown', e => { if (e.key === 'Enter') { const f = wcPanel.querySelector('.g button'); e.preventDefault(); if (f) f.click(); } });
    wcPanel.appendChild(q);
    setTimeout(() => q.focus(), 0);
  }
  const g = document.createElement('div');
  g.className = 'g' + (kind ? ' pics' : '');
  wcPanel.appendChild(g);
  if (kind) { send(kind === 'memes' ? 'memes' : 'photos', ''); drawPics(kind); }
  else if (tab === 'Yours') { g.className = 'g mine'; OcEmo.draw(g, (e, ev) => { putIn(e); if (!ev.shiftKey) panelOff(); }); }   // 2.7.1: emojis of your own (web/emojis.js)
  else [...OcEmo.of(lower(tab)), ...(tab === 'Skyrim' ? Object.keys(OcCos.SKYRIM).map(c => ':' + c + ':') : EMOJI_PICK.find(x => x[0] === tab)[1].split(' '))].forEach(e =>
    button(g, '', /^:/.test(e) ? OcEmo.words(e.slice(1, -1)) : '', OcCos.artHtml(e), (b, ev) => { putIn(e); if (!ev.shiftKey) panelOff(); }));
  panelAt();
}
function panelAt() {
  const r = cur.el.querySelector('.tbtns').getBoundingClientRect();
  put(wcPanel, 0, 0);
  put(wcPanel, r.right - wcPanel.offsetWidth + 14, r.top - 16, true);
}
OcEmo.start({
  send,
  drawn: () => { if (lit(wcPanel) && cur && cur.el.querySelector('.tbtns')) panelAt(); },
  show: () => { if (cur && cur.el.querySelector('.tbtns') && !(lit(wcPanel) && wcp.tab === 'Yours')) panelOn('Yours'); },
  changed: () => { if (S.ready) changed('lines'); if (lit(wcPanel) && wcp.tab !== 'Yours' && !{ Memes: 1, Photos: 1, Selfies: 1 }[wcp.tab]) panelOn(wcp.tab); }
});
function drawPics(kind) {
  const g = wcPanel.querySelector('.g'), own = kind !== 'memes', all = own ? wcp.photos && wcp.photos.filter(p => (p.k === 'selfie') === (kind === 'selfies')) : wcp.memes, words = lower(wcp.q[kind]).split(/\s+/).filter(Boolean);
  if (!g) return;
  g.innerHTML = '';
  const list = (all || []).filter(m => { const t = lower(m.d + ' ' + (m.w || '') + ' ' + String(m.i || '').replace(/_/g, ' ')); return words.every(w => t.includes(w)); });
  if (!list.length) {
    g.innerHTML = `<p>${esc(all === null || (own && wcp.morePhotos) ? 'Looking for ' + kind + '\u2026' : all.length ? 'Nothing like that.' : own ? 'No ' + kind + ' yet: take one with the ' + (kind === 'selfies' ? 'phone' : 'camera') + ' in the typing box.' : 'No memes yet: Oculory takes meme pictures of the people of the channel while they are near.')}</p>`;
    return;
  }
  list.slice(0, 120).forEach(m => button(g, '', (m.w ? m.w + ': ' : '') + (m.d || ''), `<img alt="" src="${own ? 'pictures/snapthumbs/' + encodeURIComponent(m.t || m.f) : pic(m.f)}">`, () => {   // posted at once, with whatever is typed beside it
    const i = cur.el.querySelector('#wcIn'), typed = i ? OcTags.raw(i).trim() : '', d = { type: isGroup({ type: wcType }) ? 'chat' : wcType, text: /^\//.test(typed) ? '' : typed, pic: m.f };
    if (wcRe) d.re = wcRe;
    send('world', d);
    if (i && d.text) i.value = '';
    wcRe = 0; wcp.fwd = null;
    panelOff(); wcAgain(true);
  }));
}
window.cbMemes = guard('cbMemes', a => { const d = parse(a); wcp.memes = Array.isArray(d) ? d : []; if (lit(wcPanel) && wcp.tab === 'Memes') drawPics('memes'); });
window.cbPhotos = guard('cbPhotos', a => { const d = parse(a) || {}; wcp.photos = Array.isArray(d.photos) ? d.photos : []; wcp.morePhotos = !!d.more; if (lit(wcPanel) && (wcp.tab === 'Photos' || wcp.tab === 'Selfies')) drawPics(lower(wcp.tab)); });

// ---- stacked pictures waiting for your words (2.8.3: multi-file stack + Backspace removal, synced with chatbox)
function slotOff() { wcp.snaps = []; wcp.snapWant = null; }
function slotBusy() { return wcp.snaps.some(s => s.state === 'describing'); }
function slotPost() {   // with the words of the moment it was sent
  const files = wcp.snaps.map(s => s.file).filter(Boolean), d = wcp.snapWant;
  slotOff();
  if (files.length) send('world', Object.assign({}, d, { pic: files[0], pics: files }));
  wcAgain(false);
}
window.cbSnap = guard('cbSnap', a => {
  const d = parse(a) || {};
  if ((d.state === 'attach' || d.state === 'describing') && d.file) {
    if (!wcp.snaps.some(s => s.file === d.file)) {
      if (wcp.snaps.length >= 8) wcp.snaps.shift();
      wcp.snaps.push({ state: 'describing', file: d.file, why: '', desc: '' });
    }
  } else if ((d.state === 'ready' || d.state === 'failed') && d.file) {
    const it = wcp.snaps.find(s => s.file === d.file);
    if (!it) return;
    it.state = d.state; it.desc = d.desc || ''; it.why = d.why || 'no description';
    if (wcp.snapWant && !slotBusy()) { slotPost(); return; }
  } else if (d.state === 'gone' && d.file) {
    const before = wcp.snaps.length;
    wcp.snaps = wcp.snaps.filter(s => s.file !== d.file);
    if (wcp.snaps.length === before) return;
    if (!wcp.snaps.length) wcp.snapWant = null;
  } else return;
  if (inWorld()) wcAgain(false);
});
document.addEventListener('keydown', e => {
  if (e.key === 'Backspace' && e.target && e.target.id === 'wcIn' && !e.target.value && wcp.snaps.length) {
    e.preventDefault();
    const rm = wcp.snaps.pop();
    if (rm && rm.file) send('snapdrop', rm.file);
    if (!wcp.snaps.length) wcp.snapWant = null;
    wcAgain(true);
  }
});

// ---- the line you type in: emojis put in, marks, keys
const boxOf = el => el && (el.id === 'wcIn' || el.id === 'wcEd') ? el : null;
document.addEventListener('focusin', e => { if (boxOf(e.target)) { lastBox = e.target; OcTags.watch(e.target); } });

// @ brings the people it could be, over the line: those who wrote last, then by the beginning of a name or of a word in it
let sug = { list: [], at: 0, from: 0, to: 0, off: '' };
function sugOff() { sug.list = []; shut(wcSug); }
function suggest() {
  const f = boxOf(document.activeElement);
  if (!f) { sugOff(); return; }
  const a = f.selectionStart, head = f.value.slice(0, a), at = head.lastIndexOf('@'), part = head.slice(at + 1);
  if (at < 0 || (at > 0 && !/[\s("'\u201C]/.test(head.charAt(at - 1))) || part.length > 40 || /[@#:!?,;]|^\s/.test(part) || sug.off === f.value) { sugOff(); return; }
  const p = lower(part), late = {}, names = {};
  S.lines.slice(-60).forEach((l, i) => { if (l.who && !l.you) late[lower(l.who)] = i + 1; });
  [...S.lines.slice(-200).map(l => l.who), ...[...S.roster.values()].map(r => r.name)].forEach(n => { if (n && !isYou(n)) names[lower(n)] = n; });
  const hit = k => k.startsWith(p) ? 0 : k.split(/[\s-]+/).some(w => w.startsWith(p)) ? 1 : 2;
  const list = Object.keys(names).filter(k => hit(k) < 2).sort((x, y) => hit(x) - hit(y) || (late[y] || 0) - (late[x] || 0) || x.length - y.length || (x < y ? -1 : 1)).slice(0, 10).map(k => names[k]);
  if (list.join() !== sug.list.join()) sug.at = 0;
  Object.assign(sug, { list, from: at, to: a, field: f });
  if (!list.length) { sugOff(); return; }
  drawSug();
}
function drawSug() {
  wcSug.innerHTML = '';
  sug.list.forEach((n, i) => { const P = personOf(n); button(wcSug, i === sug.at ? 'on' : '', '', `${av(n, 24)}<b>${esc(n)}</b><small>${esc(P.title || P.role || '')}</small>`, () => takeSug(i)); });
  const b = (sug.field.closest('.tbar') || sug.field).getBoundingClientRect();
  wcSug.style.width = Math.min(b.width - 32, 520) + 'px';
  put(wcSug, b.left + 16, b.top - 6, true);
}
function takeSug(i) {
  const f = sug.field, n = sug.list[i], c = OcTags.put(f, sug.from, sug.to + (f.value.charAt(sug.to) === ' ' ? 1 : 0), n);
  sugOff();
  f.focus(); f.setSelectionRange(c, c);
}
document.addEventListener('input', e => { if (boxOf(e.target)) { if (e.target.value !== sug.off) sug.off = ''; suggest(); } });
document.addEventListener('focusout', e => { if (boxOf(e.target)) sugOff(); });
function putIn(t) {
  const f = lastBox && lastBox.isConnected ? lastBox : cur.el.querySelector('#wcIn');
  if (!f) return;
  const a = f.selectionStart, b = f.selectionEnd, v = f.value, s = (/^:/.test(t) && /\S$/.test(v.slice(0, a)) ? ' ' : '') + t + (/^:/.test(t) ? ' ' : '');
  f.value = v.slice(0, a) + s + v.slice(b);
  f.focus(); f.setSelectionRange(a + s.length, a + s.length);
}
let fmtFor = null;
function wrapSel(f, mark) {
  const v = f.value, a = f.selectionStart, b = f.selectionEnd, n = mark.length;
  if (mark === '> ') { f.value = /^>\s/.test(v) ? v.replace(/^>\s+/, '') : '> ' + v; f.setSelectionRange(f.value.length, f.value.length); }
  else if (v.slice(a - n, a) === mark && v.slice(b, b + n) === mark && !(mark === '*' && v.slice(a - 2, a) === '**')) { f.value = v.slice(0, a - n) + v.slice(a, b) + v.slice(b + n); f.setSelectionRange(a - n, b - n); }
  else { f.value = v.slice(0, a) + mark + v.slice(a, b) + mark + v.slice(b); f.setSelectionRange(a + n, b + n); }
  f.focus();
}
setInterval(() => {
  const f = S.open ? boxOf(document.activeElement) : null;
  if (!f || f.selectionStart === f.selectionEnd || /^\//.test(f.value)) { if (fmtFor) { fmtFor = null; shut(wcFmt); } return; }
  if (fmtFor === f) return;
  fmtFor = f; shut(wcFmt);
  [['**', 'Bold (Ctrl+B)', '<b>B</b>'], ['*', 'Italic (Ctrl+I)', '<i style="font-style:italic">I</i>'], ['__', 'Underline (Ctrl+U)', '<u>U</u>'], ['~~', 'Struck through', '<s>S</s>'], ['> ', 'Quote', '\u201D'], ['`', 'Code', '&lt;&gt;'], ['||', 'Spoiler', '\u25CF']].forEach(x => button(wcFmt, '', x[1], x[2], () => { if (fmtFor) wrapSel(fmtFor, x[0]); }));
  const r = f.getBoundingClientRect(), s = f.closest('form').querySelector('.strip');
  put(wcFmt, r.left, (s ? s.getBoundingClientRect().top : r.top) - 6, true);
}, 160);
addEventListener('keydown', e => {
  if (!cur || !inWorld()) return;
  const done = () => { e.preventDefault(); e.stopImmediatePropagation(); }, f = boxOf(document.activeElement);
  if (sug.list.length && !e.ctrlKey && !e.altKey) {
    if (e.key === 'ArrowDown' || e.key === 'ArrowUp') { sug.at = (sug.at + (e.key === 'ArrowDown' ? 1 : sug.list.length - 1)) % sug.list.length; drawSug(); done(); return; }
    if (e.key === 'Enter' || e.key === 'Tab') { takeSug(sug.at); done(); return; }
    if (e.key === 'Escape') { sug.off = sug.field.value; sugOff(); done(); return; }
  }
  if (e.key === 'Escape') {
    if (cur.el.querySelector('.lb.on')) return;
    if (menuAt) { menuOff(); barOff(); done(); }
    else if (lit(wcPick)) { shut(wcPick); done(); }
    else if (lit(wcPanel) && OcEmo.making() && wcPanel.contains(e.target)) return;   // its own (the form of an emoji)
    else if (lit(wcPanel)) { panelOff(); const i = cur.el.querySelector('#wcIn'); if (i) i.focus(); done(); }
    else if (wcp.ed) { edOff(); done(); }
    else if (wcRe || wcp.fwd) { wcRe = 0; wcp.fwd = null; wcAgain(true); done(); }
    return;
  }
  if (!(e.ctrlKey || e.metaKey) || e.altKey) return;
  const k = lower(e.key);
  if (k === 'v' && !e.repeat) { send('pasteimg', ''); return; }   // a picture in the clipboard; words go in by themselves
  if (k === 'c' && !(document.activeElement && document.activeElement.selectionStart !== document.activeElement.selectionEnd)) { const t = selWords(); if (t) { copyWords(t); done(); } return; }
  if (k === 'arrowup' && f && f.id === 'wcIn' && !f.value) {   // your last post, to edit
    const mine = [...cur.el.querySelectorAll('.log .msg[data-post]')].map(lineAt).filter(l => l && l.you).pop();
    if (mine) { startEd(mine); done(); }
    return;
  }
  const mark = k === 'b' ? '**' : k === 'i' ? '*' : k === 'u' ? '__' : '';
  if (mark && f && f.selectionStart !== f.selectionEnd) { wrapSel(f, mark); done(); }
}, true);
