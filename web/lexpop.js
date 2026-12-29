// The Lexicon quoted in chat (2.3.0): words in a line become blue ("|lex=<id>~<words>;..." in its target: the plugin took
// "[[id|words]]" out of what was written); a click opens the entry in a window over everything, with a button to its page.
// It closes with its button, a click beside it, or Escape. Both pages: OcLex.init(ask, open), OcLex.link(element, lex).
var OcLex = (function () {
  var ask = function () {}, go = function () {}, known = {}, win = null, now = '';
  var CSS = 'a.lexref{color:#6fb7f2!important;-webkit-text-fill-color:#6fb7f2;text-decoration:underline;text-decoration-color:rgba(111,183,242,.45);text-underline-offset:.15em;cursor:pointer;pointer-events:auto}a.lexref:hover{color:#a5d6ff!important;-webkit-text-fill-color:#a5d6ff}'
    + '.lexpop{position:fixed;left:0;top:0;right:0;bottom:0;z-index:9000;background:rgba(0,0,0,.42);pointer-events:auto;font:400 calc(15px*var(--s,1))/1.55 var(--font-book,var(--lore,serif))}'
    + '.lexpop .c{position:absolute;box-sizing:border-box;width:min(30em,94vw);max-height:72vh;display:flex;flex-direction:column;background:linear-gradient(180deg,#1d1811,#14110c);color:#d9cfba;border:1px solid #6d5527;border-radius:.5em;box-shadow:0 1em 3em rgba(0,0,0,.7);text-shadow:none;cursor:default}'
    + '.lexpop .h{display:flex;align-items:center;gap:.7em;padding:.7em .9em .6em;border-bottom:1px solid #3a2f1d}.lexpop .h svg{width:2em;height:2em;flex:none}.lexpop .h div{flex:1;min-width:0}.lexpop .h small{display:block;color:#9a8659;font-size:.8em;line-height:1.2}.lexpop .h b{color:#f0dcae;font-size:1.2em;line-height:1.25;font-weight:600}'
    + '.lexpop .b{flex:0 1 auto;min-height:3em;overflow-y:auto;padding:.2em 1.1em .5em}.lexpop p{margin:.7em 0}.lexpop ul{margin:.6em 0;padding-left:1.3em}.lexpop li{margin:.25em 0}.lexpop .n{margin:.8em 0;padding:.1em .9em;border-left:2px solid #4c86b5;color:#b9cfdf;font-style:italic}.lexpop .n p{margin:.3em 0}.lexpop .n span{font-style:normal;font-size:.82em;color:#8aa3b5}'
    + '.lexpop .f{display:flex;gap:.5em;padding:.6em .9em .75em;border-top:1px solid #3a2f1d}.lexpop button{flex:1 1 auto;padding:.45em .9em;border-radius:.35em;border:1px solid rgba(227,189,99,.45);background:rgba(227,189,99,.12);color:#f3e3b8;font:600 .88em/1.2 var(--font-ui,var(--ui,sans-serif));cursor:pointer}.lexpop button:hover{background:rgba(227,189,99,.26)}.lexpop button.go{background:linear-gradient(#f6d27a,#cf9c3d);border-color:#ffe6a8;color:#1d1303}.lexpop button.x{flex:none;border:0;background:none;padding:.2em .4em;font-size:1.1em;color:#b3a78c}';
  var CUBE = '<svg viewBox="0 0 40 40" aria-hidden="true"><path d="M20 3l15 8.5v17L20 37 5 28.5V11.5z" fill="#2a2115" stroke="#c9a35a" stroke-width="1.6"/><path d="M5 11.5L20 20l15-8.5M20 20v17" fill="none" stroke="#c9a35a" stroke-width="1.2"/><circle cx="12.5" cy="23.5" r="3.2" fill="none" stroke="#5fd8f0" stroke-width="1.3"/></svg>';
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; }
  function style() { if (document.getElementById('lexcss')) return; var s = el('style'); s.id = 'lexcss'; s.textContent = CSS; document.head.appendChild(s); }
  function anchor(id, words) {
    var a = el('a', 'lexref', words);
    a.title = 'From the Lexicon: read it';
    a.addEventListener('mousedown', function (e) { e.stopPropagation(); });
    a.addEventListener('click', function (e) { e.preventDefault(); e.stopPropagation(); open(id, a); });
    return a;
  }
  // Text with "[[id|words]]" in it, as an entry's own text has: each a link that turns this window to that entry.
  function rich(host, text) {
    var re = /\[\[([^\]|]+)(?:\|([^\]]+))?\]\]/g, last = 0, m;
    while ((m = re.exec(text))) { host.appendChild(document.createTextNode(text.slice(last, m.index))); host.appendChild(anchor(m[1], m[2] || m[1])); last = re.lastIndex; }
    host.appendChild(document.createTextNode(text.slice(last)));
  }
  function link(host, lex) {
    if (!host || !lex) return;
    style();
    lex.split(';').forEach(function (part) {
      var i = part.indexOf('~'), id = part.slice(0, i), words = part.slice(i + 1), n, at, w;
      if (i < 1 || !words) return;
      w = document.createTreeWalker(host, NodeFilter.SHOW_TEXT);
      while ((n = w.nextNode())) {
        if ((at = n.nodeValue.indexOf(words)) < 0 || (n.parentNode.closest && n.parentNode.closest('a.lexref'))) continue;
        var rest = n.splitText(at); rest.nodeValue = rest.nodeValue.slice(words.length);
        rest.parentNode.insertBefore(anchor(id, words), rest);
        return;
      }
      host.appendChild(document.createTextNode(' '));   // the words were cut or drawn in pieces: the link stands behind them
      host.appendChild(anchor(id, words));
    });
  }
  function draw() {
    if (!win) return;
    var e = known[now], c = win.firstChild, h = el('div', 'h'), t = el('div'), b = el('div', 'b'), f = el('div', 'f');
    c.innerHTML = ''; h.innerHTML = CUBE;
    t.appendChild(el('small', '', e && e.title ? 'The Lexicon \u00b7 ' + (e.chapter || '') : 'The Lexicon')); t.appendChild(el('b', '', e ? e.title || 'A blank face' : 'The cube turns...'));
    var x = el('button', 'x', '\u2715'); x.title = 'Close'; x.addEventListener('click', close); h.appendChild(t); h.appendChild(x);
    if (e && !e.title) b.appendChild(el('p', '', 'Nothing is written about this now.'));
    if (e && e.text) e.text.split(/\n\s*\n/).forEach(function (p) {
      p = p.trim();
      if (p.indexOf('- ') !== 0) { var q = el('p'); rich(q, p); b.appendChild(q); return; }
      var ul = el('ul'); p.split('\n').forEach(function (l) { var li = el('li'); rich(li, l.replace(/^- /, '')); ul.appendChild(li); }); b.appendChild(ul);
    });
    (e && e.notes || []).forEach(function (n) { var d = el('div', 'n'); d.appendChild(el('p', '', n.text)); d.appendChild(el('span', '', n.by + ', in the margin')); b.appendChild(d); });
    var g = el('button', 'go', 'See it in the Lexicon'), id = now; g.addEventListener('click', function () { close(); go(id); });
    var k = el('button', '', 'Close'); k.addEventListener('click', close);
    if (!e || e.title) f.appendChild(g); f.appendChild(k);
    c.appendChild(h); c.appendChild(b); c.appendChild(f); place();
  }
  function place() {   // over the words that were clicked where there is room, else as near as the screen lets it
    var c = win.firstChild, W = window.innerWidth, H = window.innerHeight, w = c.offsetWidth, h = c.offsetHeight, g = 12;
    var y = win.at.top - h - g >= g ? win.at.top - h - g : win.at.bottom + g + h <= H - g ? win.at.bottom + g : (H - h) / 2;
    c.style.left = Math.max(g, Math.min(W - w - g, (win.at.left + win.at.right - w) / 2)) + 'px'; c.style.top = Math.max(g, y) + 'px';
  }
  function open(id, from) {
    style();
    if (!win) {
      var r = from ? from.getBoundingClientRect() : { left: window.innerWidth / 2, right: window.innerWidth / 2, top: 0, bottom: 0 };
      win = el('div', 'lexpop'); win.at = { left: r.left, right: r.right, top: r.top, bottom: r.bottom };
      win.appendChild(el('div', 'c'));
      win.addEventListener('mousedown', function (e) { e.stopPropagation(); });
      win.addEventListener('click', function (e) { e.stopPropagation(); if (e.target === win) close(); });
      win.addEventListener('wheel', function (e) { e.stopPropagation(); });
      document.body.appendChild(win);
    }
    now = id; draw();
    if (!known[id]) ask(id);
  }
  function close() { if (!win) return false; win.remove(); win = null; return true; }
  function set(e) { if (!e || !e.id) return; known[e.id] = e; if (win && now === e.id) draw(); }
  document.addEventListener('keydown', function (e) { if (e.key === 'Escape' && close()) { e.preventDefault(); e.stopPropagation(); } }, true);
  return { init: function (a, g) { ask = a; go = g; }, link: link, open: open, close: close, set: set, forget: function () { known = {}; } };
})();
