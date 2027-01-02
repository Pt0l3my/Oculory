// The Hall of Echoes in chat (2.5.0): "H27" in a line becomes a link once the plugin says there is such an entry (cbGames'
// codes: {27: {who, name, host, pic, text, likes}}); resting on it shows the winner, a click opens its page. Both pages:
// OcHall.init(open, picUrl), OcHall.set(codes), OcHall.link(element).
var OcHall = (function () {
  var go = function () {}, url = function (f) { return 'pictures/' + String(f).split('/').map(encodeURIComponent).join('/'); }, codes = {}, tip = null;
  var CSS = 'a.hcode{color:#f0c674!important;-webkit-text-fill-color:#f0c674;font-weight:700;text-decoration:none;border-bottom:1px dotted rgba(240,198,116,.6);cursor:pointer;pointer-events:auto;transition:color 120ms ease,text-shadow 120ms ease}a.hcode:hover{color:#ffe6ad!important;-webkit-text-fill-color:#ffe6ad;text-shadow:0 0 10px rgba(240,198,116,.55)}'
    + '.hctip{position:fixed;z-index:9400;max-width:19em;padding:.75em .85em;color:#ece2cc;border-radius:12px;isolation:isolate;overflow:hidden;pointer-events:none;font:400 12.5px/1.42 var(--font-ui,var(--ui,sans-serif));'
    + 'background:radial-gradient(120% 90% at 15% 0%,rgba(240,198,116,.16),transparent 58%),linear-gradient(165deg,rgba(24,19,14,.95) 0%,rgba(14,11,9,.91) 62%,rgba(10,8,7,.82) 100%);'
    + 'box-shadow:0 18px 42px rgba(0,0,0,.78),0 6px 18px rgba(0,0,0,.55),0 0 24px rgba(240,198,116,.14),inset 0 1px 0 rgba(255,240,205,.10)}'
    + '.hctip::before{content:"";position:absolute;inset:0;border-radius:inherit;padding:1.2px;pointer-events:none;background:linear-gradient(148deg,rgba(240,198,116,.65) 0%,rgba(240,198,116,.24) 38%,rgba(255,242,210,.08) 70%,rgba(240,198,116,.02) 100%);-webkit-mask:linear-gradient(#fff 0 0) content-box,linear-gradient(#fff 0 0);-webkit-mask-composite:xor;mask-composite:exclude}'
    + '.hctip::after{content:"";position:absolute;left:12%;right:12%;top:0;height:1px;pointer-events:none;background:linear-gradient(90deg,transparent,rgba(240,198,116,.85) 45%,rgba(255,246,220,.5) 55%,transparent)}'
    + '.hctip img{display:block;width:100%;max-height:11em;object-fit:cover;border-radius:7px;margin-bottom:.55em;box-shadow:0 4px 12px rgba(0,0,0,.55);border:1px solid rgba(255,238,200,.14)}'
    + '.hctip b{display:block;color:#fff6e0;font-size:13.5px}.hctip i{display:block;font-style:italic;color:#d6c7a8;margin-top:3px}.hctip small{display:block;color:#b4a074;margin-top:6px;padding-top:5px;border-top:1px solid rgba(255,235,195,.09)}';
  function style() { if (document.getElementById('hccss')) return; var s = document.createElement('style'); s.id = 'hccss'; s.textContent = CSS; document.head.appendChild(s); }
  function hide() { if (tip) { tip.remove(); tip = null; } }
  function show(n, a) {
    hide();
    var c = codes[n]; if (!c) return;
    tip = document.createElement('div'); tip.className = 'hctip';
    if (c.pic) { var im = document.createElement('img'); im.src = url(c.pic); im.onerror = function () { im.remove(); }; tip.appendChild(im); }
    [['b', c.who + ', ' + c.name], ['i', c.text ? '\u201C' + (c.text.length > 120 ? c.text.slice(0, 118) + '\u2026' : c.text) + '\u201D' : ''], ['small', 'Chosen by ' + c.host + ' \u00b7 ' + c.likes + ' likes \u00b7 H' + n]].forEach(function (x) {
      if (!x[1]) return; var e = document.createElement(x[0]); e.textContent = x[1]; tip.appendChild(e);
    });
    document.body.appendChild(tip);
    var r = a.getBoundingClientRect(), w = tip.offsetWidth, h = tip.offsetHeight;
    tip.style.left = Math.max(8, Math.min(window.innerWidth - w - 8, r.left)) + 'px';
    tip.style.top = (r.top - h - 8 > 8 ? r.top - h - 8 : r.bottom + 8) + 'px';
  }
  function anchor(n, words) {
    var a = document.createElement('a'); a.className = 'hcode'; a.textContent = words;
    a.addEventListener('mousedown', function (e) { e.stopPropagation(); });
    a.addEventListener('mouseenter', function () { show(n, a); }); a.addEventListener('mouseleave', hide);
    a.addEventListener('click', function (e) { e.preventDefault(); e.stopPropagation(); hide(); go(n); });
    return a;
  }
  function link(host) {
    if (!host || !/\bH\d/i.test(host.textContent)) return;
    style();
    var w = document.createTreeWalker(host, NodeFilter.SHOW_TEXT), nodes = [], n;
    while ((n = w.nextNode())) if (!(n.parentNode.closest && n.parentNode.closest('a'))) nodes.push(n);
    nodes.forEach(function (t) {
      var re = /(^|[^A-Za-z0-9_\u0080-\uFFFF])([Hh](\d{1,4}))(?![A-Za-z0-9_\u0080-\uFFFF])/g, m, last = 0, f = null, s = t.nodeValue;
      while ((m = re.exec(s))) {
        if (!codes[+m[3]]) continue;
        f = f || document.createDocumentFragment();
        f.appendChild(document.createTextNode(s.slice(last, m.index + m[1].length))); f.appendChild(anchor(+m[3], m[2])); last = m.index + m[0].length;
      }
      if (f) { f.appendChild(document.createTextNode(s.slice(last))); t.parentNode.replaceChild(f, t); }
    });
  }
  return { init: function (g, u) { go = g; if (u) url = u; }, set: function (c) { codes = c || {}; }, has: function (n) { return !!codes[n]; }, link: link, hide: hide };
})();
