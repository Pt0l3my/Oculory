// Under every post of a host about what they have set (2.8.0): a card with what the page "Quests and challenges" says: what
// it is, what to do, until when, what it pays, how far you are or how many are in it, "Enter" on a contest, and a link to its
// place on that page. For the chatbox and Oculory's browser page alike (tools/browser/build.py puts it into both).
// The plugin sends what is on (cbGames' cards) and which posts are about it (under: [post, key, name, slot, first]).
// OcGames.init(open(key), enter(card, post)), .set(d), .has(post), .make(post), .link(element), .writing(key).
var OcGames = (function () {
  var cards = {}, under = {}, names = [], open = function () {}, enter = function () {}, busy = '';
  var CSS = '.ogc{--g:#e3bd63;position:relative;box-sizing:border-box;width:100%;margin:.25em 0 .15em;padding:.5em .75em;border:1px solid rgba(227,189,99,.38);border-left:.22em solid var(--g);border-radius:.45em;background:linear-gradient(180deg,rgba(38,31,20,.93),rgba(20,16,11,.93));color:#e9dfc8;font:500 .95em/1.38 var(--font-ui,var(--ui,sans-serif));text-shadow:none;-webkit-text-fill-color:currentColor;display:flex;flex-wrap:wrap;align-items:center;gap:.4em .9em;pointer-events:auto;cursor:pointer}'
    + '.ogc:hover{border-color:rgba(255,217,138,.75)}.ogc .m{flex:1 1 15em;min-width:0}.ogc .t{display:block;color:#fff3d2;font-weight:700;font-size:1.06em}.ogc .t em{font-style:normal;color:#e3bd63;font-weight:600}'
    + '.ogc .s{display:inline-block;margin:0 .55em .12em 0;color:#b9ab8a;font-weight:600;font-size:.86em}.ogc.new .s{padding:.12em .6em;border-radius:.3em;background:linear-gradient(90deg,#b98a2f,#e9c873,#b98a2f);background-size:200% 100%;color:#1a1306;font-weight:800;letter-spacing:.04em;text-transform:uppercase;font-size:.8em;animation:ogcshine 3.2s linear infinite}'
    + '.ogc.new.contest .s{background-image:linear-gradient(90deg,#8d5bd1,#c9a4ff,#8d5bd1)}@keyframes ogcshine{to{background-position:-200% 0}}@media (prefers-reduced-motion:reduce){.ogc.new .s{animation:none}}'
    + '.ogc .w{display:block;overflow-wrap:anywhere}.ogc .w small,.ogc .f{color:#b9ab8a;font-size:.9em}.ogc .f{display:flex;flex-wrap:wrap;gap:.1em .9em;margin-top:.12em}.ogc .f b{color:var(--g);font-weight:700}.ogc a.gl,a.gname{color:#8cc4ff!important;-webkit-text-fill-color:#8cc4ff;text-decoration:none;border-bottom:1px solid rgba(140,196,255,.45);cursor:pointer;pointer-events:auto}.ogc a.gl:hover,a.gname:hover{border-bottom-color:#8cc4ff}'
    + '.ogc .r{flex:0 1 auto;display:flex;flex-direction:column;gap:.25em;min-width:9.5em}.ogc .b{position:relative;height:1.35em;border-radius:.7em;background:rgba(0,0,0,.5);overflow:hidden;text-align:center;font-weight:700;font-size:.86em;color:#fff3d2}.ogc .b i{position:absolute;left:0;top:0;bottom:0;background:#8f6a26}.ogc .b.done i{background:#4d8a45}.ogc .b.two i{background:#5b6fb0}.ogc .b span{position:relative;padding:0 .7em;white-space:nowrap}'
    + '.ogc button{padding:.42em 1.3em;border-radius:.4em;border:1px solid #f0cf86;background:linear-gradient(180deg,#d9ae55,#a87a2b);color:#1b1409;-webkit-text-fill-color:#1b1409;font:700 1em/1.2 var(--font-ui,var(--ui,sans-serif));cursor:pointer;pointer-events:auto}.ogc button:hover{filter:brightness(1.13)}.ogc button.on{background:#2f2616;color:#ffe2a6;-webkit-text-fill-color:#ffe2a6;border-color:#e3bd63}.ogc.over{border-color:rgba(150,150,150,.35);cursor:pointer;opacity:.75}'
    + 'body.closedbox .ogc button{display:none}';
  function style() { if (!document.getElementById('ogccss')) { var s = document.createElement('style'); s.id = 'ogccss'; s.textContent = CSS; document.head.appendChild(s); } }
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; }
  function cap(s) { s = String(s || ''); return s.charAt(0).toUpperCase() + s.slice(1); }
  function num(n) { return Number(n || 0).toLocaleString('en-GB'); }
  // The press alone counts: a card may be drawn anew between press and release. Not every engine tells of both.
  function pressed(b, fn) {
    var last = 0;
    b.addEventListener('mousedown', function (e) { if (e.button) return; e.preventDefault(); e.stopPropagation(); last = Date.now(); fn(); });
    b.addEventListener('click', function (e) { e.preventDefault(); e.stopPropagation(); if (Date.now() - last > 1500) fn(); });
    b.addEventListener('keydown', function (e) { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); e.stopPropagation(); fn(); } });
  }
  function bar(have, need, words, cls) {
    var b = el('div', 'b' + (need && have >= need ? ' done' : '') + (cls ? ' ' + cls : '')), i = el('i');
    i.style.width = (need ? Math.max(0, Math.min(100, 100 * have / need)) : 0) + '%';
    b.appendChild(i); b.appendChild(el('span', '', words));
    return b;
  }
  function draw(host, post) {
    var u = under[post], c = u && cards[u.key], over = !c || c.over;
    host.className = 'ogc' + (u && u.first && !over ? ' new' : '') + (c && c.contest ? ' contest' : '') + (over ? ' over' : '');
    host.innerHTML = ''; host.dataset.game = post;
    if (!u) return;
    var m = el('div', 'm'), t = el('span', 't');
    m.appendChild(el('span', 's', (u.first && !over ? 'New ' : '') + (u.first && !over ? u.slot : cap(u.slot))));
    t.style.display = 'inline'; t.textContent = u.name;
    if (c && c.theme) { t.appendChild(document.createTextNode(': ')); t.appendChild(el('em', '', c.theme)); }
    m.appendChild(t);
    if (!over) {
      var w = el('span', 'w', cap(c.what) + '. ');
      if (c.contest && c.judge) w.appendChild(el('small', '', 'What counts: ' + c.judge + '. ' + (c.medium === 'short' ? 'Every short on SkyTube takes part.' : 'One entry each.')));
      m.appendChild(w);
    }
    var f = el('div', 'f');
    if (over) f.appendChild(el('span', '', 'Over'));
    else {
      f.appendChild(el('span', '', cap(c.until)));
      if (c.points) { var p = el('span'); p.appendChild(el('b', '', num(c.points) + ' Flare')); p.appendChild(document.createTextNode(' and ' + c.renown + ' renown' + (c.contest ? ' for the winner' : ''))); f.appendChild(p); }
      f.appendChild(el('span', '', c.contest ? (c.n ? c.n + ' in it' : 'Nobody in it yet') : c.type === 'all' || c.type === 'rivals' ? 'Everyone\u2019s counts' : c.n ? c.n + (c.n === 1 ? ' has done it' : ' have done it') : 'Nobody has done it yet'));
    }
    var a = el('a', 'gl', 'skyrim.net/quests'); a.title = 'Open it in Oculory'; pressed(a, function () { open(u.key); }); f.appendChild(a);
    m.appendChild(f); host.appendChild(m);
    if (over) return;
    var r = el('div', 'r');
    if (c.contest) {
      var b = el('button', busy === c.key ? 'on' : '', c.judging ? 'Being judged' : busy === c.key ? 'Writing your entry\u2026' : c.medium === 'short' ? (c.in ? 'Film another' : 'Film one') : c.in ? 'You are in. Another?' : 'Enter this');
      b.type = 'button';
      b.title = c.medium === 'words' || c.medium === 'caption' ? 'Your answer to this post is your entry' : c.medium === 'short' ? 'Your short takes part once it is on SkyTube' : 'Answer this post with your picture: the camera, or a meme';
      if (c.judging) b.disabled = true; else pressed(b, function () { enter(c, post); });
      r.appendChild(b);
    } else if (c.type === 'all' && c.sum) r.appendChild(bar(c.sum[0], c.need, num(c.sum[0]) + ' of ' + num(c.need) + (c.yours && c.yours[0] ? ', ' + num(c.yours[0]) + ' yours' : '')));
    else if (c.type === 'rivals' && c.sum) { r.appendChild(bar(c.sum[0], c.need, c.host + ': ' + num(c.sum[0]))); r.appendChild(bar(c.sum[1], c.need2, c.host2 + ': ' + num(c.sum[1]), 'two')); }
    else if (c.mine) r.appendChild(bar(1, 1, 'Done'));
    else if (c.need) { r.appendChild(bar(c.have, c.need, num(c.have) + ' of ' + num(c.need))); if (c.need2) r.appendChild(bar(c.have2, c.need2, num(c.have2) + ' of ' + num(c.need2), 'two')); }
    if (r.childNodes.length) host.appendChild(r);
  }
  function make(post) {
    if (!under[post]) return null;
    style();
    var host = el('div');
    draw(host, post);
    host.addEventListener('mousedown', function (e) { e.stopPropagation(); if (!e.button) e.preventDefault(); });
    host.addEventListener('click', function (e) { e.stopPropagation(); if (under[post]) open(under[post].key); });
    return host;
  }
  function again() { [].forEach.call(document.querySelectorAll('.ogc[data-game]'), function (h) { if (under[h.dataset.game]) draw(h, h.dataset.game); }); }
  // A quest's name in anybody's post is a link to it: names of two words and more, written as they are ("Market Leader").
  function link(host) {
    if (!host || !names.length) return;
    var text = host.textContent, some = names.filter(function (n) { return text.indexOf(n.name) >= 0; });
    if (!some.length) return;
    style();
    var w = document.createTreeWalker(host, NodeFilter.SHOW_TEXT), nodes = [], n;
    while ((n = w.nextNode())) if (!(n.parentNode.closest && n.parentNode.closest('a, .ogc'))) nodes.push(n);
    nodes.forEach(function (t) {
      for (var i = 0; i < some.length; i++) {
        var s = t.nodeValue, at = s.indexOf(some[i].name), end = at + some[i].name.length;
        if (at < 0 || /[A-Za-z0-9]/.test(s.charAt(at - 1)) || /[A-Za-z0-9]/.test(s.charAt(end))) continue;
        var a = el('a', 'gname', some[i].name), rest = t.splitText(at); rest.nodeValue = rest.nodeValue.slice(some[i].name.length);
        a.title = 'Open it in Oculory'; pressed(a, open.bind(null, some[i].key)); rest.parentNode.insertBefore(a, rest); t = rest;
      }
    });
  }
  return {
    init: function (o, e) { open = o || open; enter = e || enter; }, has: function (post) { return !!under[post]; }, make: make, link: link, card: function (key) { return cards[key]; },
    of: function (post) { var u = under[post]; return u ? cards[u.key] : null; },
    writing: function (key) { key = key || ''; if (key !== busy) { busy = key; again(); } },
    set: function (d) {
      cards = {}; under = {}; names = [];
      ((d && d.cards) || []).forEach(function (c) { cards[c.key] = c; if (!c.over && /\S\s\S/.test(c.name)) names.push({ name: c.name, key: c.key }); });
      ((d && d.under) || []).forEach(function (u) { under[u[0]] = { key: u[1], name: u[2], slot: u[3], first: u[4] }; });
      again();
      return Object.keys(under);
    }
  };
})();
