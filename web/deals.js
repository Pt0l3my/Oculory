// Offer cards (2.3.0), for the chatbox and Oculory's browser page alike (tools/browser/build.py puts this file into both):
// the thing, how many are left, the price, and Buy (Deal for one meant for you), Haggle and Refuse. More than one: the
// button asks how many first; haggling asks for a price, then how many. All sums are done here. The plugin keeps the cards
// (src/Offers.cpp) and sends each again as it changes: OcDeals.set, then every place that shows it is drawn anew.
var OcDeals = (function () {
  var cards = {}, ui = {}, send = function () {}, picture = function (f) { return 'pictures/' + encodeURIComponent(f); }, changed = [];
  // One row as wide as there is room for, so a card takes little of the chat's height: the thing, its name, price and last
  // words at the left, the buttons (or the slider they open) at the right. Only where it is narrow does the right half go
  // below (flex-wrap: no measuring).
  var CSS = '.ocd{--g:#e3bd63;position:relative;box-sizing:border-box;width:100%;margin:.25em 0 .1em;padding:.35em .5em .35em .35em;border:1px solid rgba(227,189,99,.42);border-radius:.45em;background:linear-gradient(180deg,rgba(38,31,20,.94),rgba(20,16,11,.94));color:#e9dfc8;font:500 1em/1.28 var(--font-ui,var(--ui,sans-serif));text-shadow:none;overflow:hidden;pointer-events:auto;display:flex;flex-wrap:wrap;align-items:center;gap:.35em .8em}'
    + '.ocd .top{display:flex;gap:.6em;align-items:center;flex:1 1 13em;min-width:0}.ocd .im{flex:none;width:3.7em;height:3.7em;border-radius:.35em;display:grid;place-items:center;background:radial-gradient(circle at 50% 42%,rgba(227,189,99,.26),rgba(0,0,0,.28) 72%)}.ocd .im img{width:100%;height:100%;object-fit:contain;display:block}.ocd .im svg{width:58%;height:58%}'
    + '.ocd .tx{flex:1 1 0;min-width:0}.ocd .nm,.ocd .lg{white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.ocd .nm{font-weight:700;color:#fff3d2}.ocd .lf{color:#b3a78c;font-size:.86em;font-weight:500}.ocd .pr{font-weight:700;color:var(--g);overflow-wrap:anywhere}.ocd .pr s{color:#8f8672;font-weight:500;margin-right:.35em}.ocd .pr small{color:#b3a78c;font-weight:500;font-size:.86em}'
    + '.ocd .lg{font-size:.88em;color:#cfc4aa}.ocd .lg b{color:#d9c48f;font-weight:600}.ocd .lg .you{color:#9fd6a0}'
    + '.ocd .ct{flex:1 1 14.5em;max-width:24em;margin-left:auto;min-width:0}.ocd .bt{display:flex;flex-wrap:wrap;gap:.35em}.ocd button{flex:1 1 4em;padding:.42em .4em;border-radius:.35em;border:1px solid rgba(227,189,99,.45);background:rgba(227,189,99,.12);color:#f3e3b8;font:600 .94em/1.2 var(--font-ui,var(--ui,sans-serif));white-space:nowrap;cursor:pointer}.ocd button:hover{background:rgba(227,189,99,.26)}.ocd button.go{background:linear-gradient(#f6d27a,#cf9c3d);border-color:#ffe6a8;color:#1d1303}.ocd button.go:hover{filter:brightness(1.1)}.ocd button.no{border-color:rgba(200,120,110,.4);background:rgba(200,90,80,.1);color:#e2b3aa}.ocd button[disabled]{opacity:.45;cursor:default}'
    + '.ocd .rw{display:flex;align-items:center;gap:.35em}.ocd .rw>span{flex:none;color:#b3a78c;font-size:.88em}.ocd .rw button{flex:none;width:1.8em;padding:.12em 0}.ocd input{flex:1 1 0;min-width:2.5em;height:1.2em;margin:0;accent-color:#e3bd63}.ocd .rw b{flex:none;min-width:2.2em;text-align:right;color:#fff3d2}'
    + '.ocd .bt .sum{flex:1 0 auto;max-width:100%;align-self:center;white-space:nowrap;font-size:.92em}.ocd .sum b{color:var(--g)}.ocd .rw+.bt,.ocd .rw+.rw{margin-top:.3em}'
    + '.ocd.off>.top{filter:grayscale(1) brightness(.6);opacity:.7}.ocd.off{border-color:rgba(150,150,150,.3)}.ocd .stamp{position:absolute;inset:0;display:grid;place-items:center;pointer-events:none;font:800 1.55em/1 var(--font-ui,var(--ui,sans-serif));letter-spacing:.09em}.ocd .stamp i{font-style:normal;transform:rotate(-4deg);color:#ffd98a;text-shadow:0 0 .25em #ffb52e,0 0 .8em rgba(255,150,20,.85);animation:ocdglow 2.2s ease-in-out infinite}.ocd .stamp.dull i{color:#c9c2b4;text-shadow:0 0 .3em #000;animation:none}'
    + '@keyframes ocdglow{50%{text-shadow:0 0 .4em #ffcf66,0 0 1.3em rgba(255,170,40,1)}}@media(prefers-reduced-motion:reduce){.ocd .stamp i{animation:none}}';
  // drawn when there is no picture of the thing: one simple shape for each kind
  var ICON = {
    weapon: '<path d="M19 3l-9 9 2 2 9-9V3zM9 13l-3 3-2-1-1 1 4 4 1-1-1-2 3-3z"/>', arrow: '<path d="M4 20L18 6M13 5h6v6M4 20l1-4M4 20l4-1"/>', armour: '<path d="M6 4l3 2h6l3-2 2 4-2 2v10H6V10L4 8z"/>', cloth: '<path d="M8 3l4 2 4-2 5 5-3 3-2-1v11H8V10l-2 1-3-3z"/>',
    food: '<path d="M5 13c0-5 3-8 8-8s6 4 5 7-4 6-8 6-5-2-5-5zM9 18l-3 3"/>', potion: '<path d="M10 3h4v5l4 8c1 3-1 5-3 5H9c-2 0-4-2-3-5l4-8zM7.5 15h9"/>', herb: '<path d="M12 21V9M12 13c-5 0-7-3-7-7 5 0 7 3 7 7zM12 11c0-4 2-6 6-6 0 4-2 6-6 6z"/>',
    book: '<path d="M5 4h11a3 3 0 0 1 3 3v13H8a3 3 0 0 1-3-3zM5 17a3 3 0 0 1 3-3h11"/>', gem: '<path d="M8 4h8l4 5-8 11L4 9zM4 9h16M8 4l4 16 4-16"/>', thing: '<path d="M12 3l8 4.5v9L12 21l-8-4.5v-9zM4 7.5l8 4.5 8-4.5M12 12v9"/>'
  };
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; }
  function gold(n) { return Number(n || 0).toLocaleString('en-GB'); }
  function style() { if (!document.getElementById('ocdcss')) { var s = el('style'); s.id = 'ocdcss'; s.textContent = CSS; document.head.appendChild(s); } }
  function clamp(v, a, b) { return Math.max(a, Math.min(b, v)); }
  // A row to set a number without a keyboard (in the game the keys may belong to the chat line): minus, a slider, plus.
  function row(label, get, set, lo, hi, done) {
    var r = el('div', 'rw'), minus = el('button', '', '\u2212'), plus = el('button', '', '+'), s = el('input'), b = el('b');
    var steps = Math.max(1, Math.round((hi - lo) / 60));
    s.type = 'range'; s.min = lo; s.max = hi; s.step = 1; s.setAttribute('aria-label', label);
    minus.setAttribute('aria-label', label + ' down'); plus.setAttribute('aria-label', label + ' up');
    function show() { s.value = get(); b.textContent = gold(get()); done(); }
    function to(v) { set(clamp(Math.round(v), lo, hi)); show(); }
    minus.addEventListener('click', function (e) { e.stopPropagation(); to(get() - steps); });
    plus.addEventListener('click', function (e) { e.stopPropagation(); to(get() + steps); });
    s.addEventListener('input', function () { set(clamp(Number(s.value), lo, hi)); b.textContent = gold(get()); done(); });
    r.appendChild(el('span', '', label)); r.appendChild(minus); r.appendChild(s); r.appendChild(plus); r.appendChild(b);
    r.show = show;
    return r;
  }
  function draw(host, id) {
    var c = cards[id];
    host.className = 'ocd'; host.innerHTML = ''; host.dataset.deal = id;
    if (!c) { host.appendChild(el('div', 'lf', 'An old offer.')); return; }
    var u = ui[id] || (ui[id] = { step: '', n: 0, price: 0 });
    var mine = c.byYou, open = c.state === 'open', bidOn = mine && !!c.bidder, stands = c.yours || c.price, each = bidOn ? c.bid : stands;
    host.classList.toggle('off', !open);
    // the thing
    var top = el('div', 'top'), im = el('div', 'im'), tx = el('div', 'tx');
    if (c.pic) { var i = el('img'); i.alt = ''; i.src = picture(c.pic); im.appendChild(i); }
    else im.innerHTML = '<svg viewBox="0 0 24 24" fill="none" stroke="#e3bd63" stroke-width="1.5" stroke-linejoin="round" stroke-linecap="round">' + (ICON[c.kind] || ICON.thing) + '</svg>';
    var nm = el('div', 'nm', c.item + ' ');
    nm.title = c.item;
    nm.appendChild(el('span', 'lf', c.qty > 1 ? c.left + ' of ' + c.qty + ' left' : ''));
    tx.appendChild(nm);
    var pr = el('div', 'pr');
    if (each !== c.price) pr.appendChild(el('s', '', gold(c.price)));
    pr.appendChild(document.createTextNode(gold(each) + ' gold '));
    pr.appendChild(el('small', '', bidOn ? (c.bidQty > 1 ? 'each, ' + c.bidder + ' wants ' + c.bidQty : 'bid by ' + c.bidder) : (c.qty > 1 ? 'each' : '') + (c.yours && open ? (c.qty > 1 ? ', ' : '') + (c.last ? 'last word' : 'to you') : '')));
    tx.appendChild(pr);
    if ((c.log && c.log.length) || c.bought) {   // the last words of it in one line; the pointer on it shows all
      var lg = el('div', 'lg');
      if (c.bought) lg.appendChild(el('span', 'you', (c.qty > 1 ? 'You bought ' + c.bought + '.' : 'You bought it.') + ' '));
      (c.log || []).slice(-2).forEach(function (s) { lg.appendChild(el('b', '', s[0] + ': ')); lg.appendChild(document.createTextNode(s[1] + '  ')); });
      lg.title = (c.log || []).map(function (s) { return s[0] + ': ' + s[1]; }).join('\n');
      tx.appendChild(lg);
    }
    top.appendChild(im); top.appendChild(tx); host.appendChild(top);
    if (!open) {
      var st = el('div', 'stamp' + (c.state === 'sold' ? '' : ' dull'));
      st.appendChild(el('i', '', c.state === 'sold' ? 'SOLD OUT' : c.state === 'refused' ? 'REFUSED' : 'OFFER OVER'));
      host.appendChild(st);
      return;
    }
    if ((!mine && c.to && !c.toYou) || c.whisper && !mine && !c.toYou) return;   // for somebody else: you only watch
    function act(what, more) { var m = { id: Number(id), act: what }; for (var k in more || {}) m[k] = more[k]; u.step = ''; send(m); }
    function btn(text, cls, fn, title) { var b = el('button', cls, text); if (title) b.title = title; b.addEventListener('click', function (e) { e.stopPropagation(); fn(); }); return b; }
    function again() { draw(host, id); }
    var ct = el('div', 'ct'), bt = el('div', 'bt'), sum = el('span', 'sum'), most = bidOn ? c.bidQty : c.left, word = c.toYou || mine ? 'Deal' : 'Buy';
    host.appendChild(ct);
    if (mine && !bidOn) { bt.appendChild(btn('Take it back', 'no', function () { act('withdraw'); })); ct.appendChild(bt); return; }
    if (!u.n || u.n > most) u.n = mine || c.toYou ? most : 1;
    if (u.step === 'price') {   // haggling: a price first
      var lo = mine ? c.bid : 1, hi = mine ? Math.max(c.price, c.bid + 1) : Math.max(1, stands - 1);
      if (!u.price || u.price < lo || u.price > hi) u.price = clamp(mine ? Math.round((c.bid + c.price) / 2) : Math.max(c.bid || 0, Math.round(stands * .8)), lo, hi);
      var r1 = row(c.qty > 1 ? 'Price each' : 'Price', function () { return u.price; }, function (v) { u.price = v; }, lo, hi, function () { sum.textContent = mine ? 'bid ' + gold(c.bid) + ', asked ' + gold(c.price) : Math.round(100 - 100 * u.price / c.price) + '% off'; });
      ct.appendChild(r1); bt.appendChild(sum);
      bt.appendChild(most > 1 && !mine ? btn('How many?', 'go', function () { u.step = 'count'; u.haggle = true; again(); }) : btn(mine ? 'Ask this' : 'Bid', 'go', function () { act('haggle', { n: mine ? most : 1, price: u.price }); }));
      bt.appendChild(btn('Back', '', function () { u.step = ''; again(); }));
      ct.appendChild(bt); r1.show();
      return;
    }
    if (u.step === 'count') {   // how many, with the total
      var p = u.haggle ? u.price : each;
      var r2 = row('How many', function () { return u.n; }, function (v) { u.n = v; }, 1, most, function () { sum.innerHTML = ''; sum.appendChild(document.createTextNode(gold(u.n) + ' \u00d7 ' + gold(p) + ' = ')); sum.appendChild(el('b', '', gold(u.n * p) + ' gold')); });
      ct.appendChild(r2); bt.appendChild(sum);
      bt.appendChild(btn(u.haggle ? 'Bid' : word, 'go', function () { u.haggle ? act('haggle', { n: u.n, price: u.price }) : act('take', { n: u.n }); }));
      bt.appendChild(btn('Back', '', function () { u.step = u.haggle ? 'price' : ''; again(); }));
      ct.appendChild(bt); r2.show();
      return;
    }
    bt.appendChild(btn(word, 'go', function () { if (most > 1 && !mine) { u.step = 'count'; u.haggle = false; again(); } else act('take', { n: most }); }, most > 1 && !mine ? 'Choose how many' : gold(each * most) + ' gold'));
    var hg = btn('Haggle', '', function () { u.step = 'price'; again(); }, c.last ? 'That was the last word' : 'Name your price');
    if (c.last || (!mine && stands <= 1)) hg.disabled = true;
    bt.appendChild(hg);
    if (!c.passed) bt.appendChild(btn('Refuse', 'no', function () { act('refuse'); }));
    ct.appendChild(bt);
  }
  function make(id) {
    style();
    var host = el('div');
    ['mousedown', 'click', 'contextmenu'].forEach(function (k) { host.addEventListener(k, function (e) { e.stopPropagation(); if (k === 'mousedown' && e.target.tagName !== 'INPUT') e.preventDefault(); }); });
    draw(host, id);
    return host;
  }
  return {
    init: function (sender, pic) { send = sender; if (pic) picture = pic; },
    onChange: function (fn) { changed.push(fn); },
    get: function (id) { return cards[id]; },
    all: function () { return Object.keys(cards).map(function (k) { return cards[k]; }); },
    make: make,
    row: row, el: el, gold: gold, icon: function (k) { return ICON[k] || ICON.thing; }, picture: function (f) { return picture(f); }, style: style,
    set: function (list) {
      (list || []).forEach(function (c) {
        cards[c.id] = c;
        [].forEach.call(document.querySelectorAll('.ocd[data-deal="' + c.id + '"]'), function (h) { draw(h, c.id); });
      });
      changed.forEach(function (f) { f(list || []); });
    }
  };
})();
