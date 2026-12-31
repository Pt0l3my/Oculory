// Emojis of your own (2.7.1), for the chatbox and Oculory's browser page alike (tools/browser/build.py puts this file into
// both): the list the plugin keeps (src/Emojis.cpp), how one is drawn, and the panel's tab "Yours", where they are made. A
// picture from your PC or the clipboard (the plugin asks Windows for it and makes it small), a name, what it means, a kind
// and what it counts as when somebody reacts with it.
//   OcEmo.start({ send, show, changed, drawn })   send(command, argument) to the plugin; show() brings the tab up; changed()
//                                          after the list did; drawn() after the tab, which is as high as it needs to be
//   OcEmo.img(code)                        its drawing, '' when it is none of yours
//   OcEmo.of(kind), OcEmo.reactions()      [':code:'] of a kind; [[':code:', 1 | 0 | -1, words]], reactions(60) the latest 60
//   OcEmo.draw(root, pick)                 the tab's inside; pick(':code:', event) when one is taken
// 2.8.0: many at once: files, folders, .zip and .7z files dropped on the game's window (the plugin takes them while the tab
// was open lately), chosen or pasted. What was read is looked through first: a name each, some left out, one kind for all.
// And many deleted at once; a line to look for one when there are more than a few.
window.OcEmo = (function () {
  'use strict';
  var list = [], by = {}, page = { send: function () {}, show: function () {}, changed: function () {} };
  var form = null, waiting = false, sure = 0, at = null;   // at: { root, pick } drawn last
  // many: null, or { state: 'ask' | 'reading' | 'check' | 'saving', done, of, items: [{ f, code, have, on }], left, why, k, r, look, p page, room }
  var many = null, marked = null, find = '', open = {}, asking = 0, askWhy = '', said = '', dropsAt = 0;
  var PER = 40, SHOWN = 96;
  var KINDS = [['faces', 'Faces', 'Face'], ['hands', 'Hands', 'Gesture'], ['things', 'Things', 'Thing'], ['skyrim', 'Skyrim', 'Skyrim'], ['memes', 'Memes', 'Meme']];
  var COUNTS = [[1, 'Like', 'It counts as a like: +1 renown to the writer'], [0, 'Neither', 'No renown either way'], [-1, 'Dislike', 'It counts as a dislike: -1 renown to the writer'], [2, 'Not offered', 'Left out of the reactions']];
  var CSS = 'img.ocemo{display:inline-block;height:1.35em;width:auto;max-width:2.1em;object-fit:contain;vertical-align:-.3em}'
    + '.semo.own,.oemo.own{width:auto;height:auto;margin:0 .05em;vertical-align:baseline}.rx img.ocemo{height:1.15em;vertical-align:-.2em}'
    + '.oce{width:100%;box-sizing:border-box;padding:.35em .45em .5em;text-align:left;font-size:12px;line-height:1.35;color:#d9cfb6}#emoGrid .oce{font-size:calc(12px * var(--s))}'
    + '.oce small{display:block;margin:.55em 0 .2em;color:#a59a80;font-size:.92em}.oce p{margin:.5em 0;color:#b8ad94}.oce .oce-g{display:flex;flex-wrap:wrap;gap:.15em}'
    + '.oce b.oce-b{display:inline-block;box-sizing:border-box;padding:.36em .8em;border:1px solid rgba(201,168,76,.45);border-radius:.35em;background:rgba(201,168,76,.1);color:#ecd9a2;font-weight:600;cursor:pointer;white-space:nowrap;user-select:none}'
    + '.oce b.oce-b:hover,.oce b.oce-b.hv{background:rgba(201,168,76,.26)}.oce b.oce-b.main{background:linear-gradient(#ffd97f,#d8a441);border-color:#ffe6a8;color:#1d1303}.oce b.oce-b.bad{border-color:rgba(224,92,72,.6);background:rgba(224,92,72,.12);color:#f0a99c}.oce b.oce-b.off{opacity:.45;cursor:default}'
    + '.oce i.oce-c{position:relative;display:flex;align-items:center;justify-content:center;width:2.9em;height:2.9em;border-radius:.3em;cursor:pointer;font-style:normal}.oce i.oce-c:hover,.oce i.oce-c.hv{background:rgba(201,168,76,.2)}'
    + '.oce i.oce-c img{width:2.1em;height:2.1em;max-width:none;vertical-align:0}.oce u.oce-p{position:absolute;right:-.1em;top:-.1em;width:1.45em;height:1.45em;border-radius:50%;display:none;align-items:center;justify-content:center;background:#17120b;border:1px solid rgba(201,168,76,.6);color:#ecd9a2;text-decoration:none}'
    + '.oce i.oce-c:hover u.oce-p,.oce i.oce-c.hv u.oce-p{display:flex}.oce u.oce-p svg{width:.85em;height:.85em;fill:none;stroke:currentColor;stroke-width:2;stroke-linejoin:round}.oce u.oce-p:hover{background:#c9a84c;color:#17120b}'
    + '.oce .oce-r{display:flex;align-items:center;gap:.5em;margin:.5em 0}.oce .oce-r>em{flex:none;width:7.4em;font-style:normal;color:#a59a80}.oce .oce-r>div{flex:1 1 0;min-width:0;display:flex;flex-wrap:wrap;align-items:center;gap:.3em}'
    + '.oce .oce-x{flex:none;width:5.6em;height:5.6em;display:flex;align-items:center;justify-content:center;border-radius:.4em;border:1px dashed rgba(201,168,76,.45);background:rgba(255,255,255,.045);color:#8f8468;font-size:1em;cursor:pointer}.oce .oce-x img{max-width:4.8em;max-height:4.8em;width:auto;height:auto}'
    + '.oce input{flex:1 1 6em;width:auto;min-width:0;box-sizing:border-box;margin:0;padding:.4em .6em;border:1px solid rgba(201,168,76,.35);border-radius:.35em;background:#0d0a07;color:#f0e6cc;font:inherit;outline:0}.oce input:focus{border-color:#e3bd63}'
    + '.oce .oce-o{padding:.24em .6em;border:1px solid rgba(255,255,255,.16);border-radius:1em;color:#cfc4aa;cursor:pointer;font-weight:400;white-space:nowrap}.oce .oce-o:hover,.oce .oce-o.hv{border-color:rgba(201,168,76,.7)}.oce .oce-o.on{background:rgba(201,168,76,.28);border-color:#e3bd63;color:#fff3d2}'
    + '.oce .oce-w{margin:.4em 0;color:#f0a08f}.oce .oce-e{display:flex;gap:.4em;margin-top:.7em}.oce .oce-e s{flex:1;text-decoration:none}.oce .oce-t{color:#d9cfb6;font-size:1.1em}'
    + '.oce .oce-d{margin:.5em 0;padding:1.5em 1em;border:2px dashed rgba(201,168,76,.5);border-radius:.6em;background:rgba(201,168,76,.05);text-align:center;color:#cfc4aa}.oce .oce-d strong{display:block;margin-bottom:.3em;font-size:1.12em;color:#ecd9a2}'
    + '.oce .oce-n{height:.6em;margin:.7em 0 .5em;border-radius:.3em;background:rgba(255,255,255,.08);overflow:hidden}.oce .oce-n>div{height:100%;background:linear-gradient(90deg,#c9a84c,#ffd97f)}'
    + '.oce .oce-l{display:flex;flex-wrap:wrap;gap:.35em;margin:.5em 0}.oce .oce-k{position:relative;box-sizing:border-box;flex:1 1 7.6em;max-width:11em;padding:.4em;border:1px solid rgba(201,168,76,.5);border-radius:.4em;background:rgba(201,168,76,.1);text-align:center;cursor:pointer}'
    + '.oce .oce-k.no{border-color:rgba(255,255,255,.14);background:none}.oce .oce-k.no img{opacity:.35}.oce .oce-k img{display:block;height:3.2em;width:auto;max-width:100%;margin:.1em auto .3em}.oce .oce-k input{width:100%;padding:.2em .3em;text-align:center;font-size:.95em}.oce .oce-k em{display:block;margin-top:.2em;font-style:normal;font-size:.88em;color:#e0b36a}'
    + '.oce u.oce-m{position:absolute;left:.3em;top:.3em;box-sizing:border-box;width:1.35em;height:1.35em;border:1px solid rgba(201,168,76,.7);border-radius:.25em;background:#17120b;text-decoration:none;display:flex;align-items:center;justify-content:center}.oce u.oce-m svg{width:1em;height:1em;fill:none;stroke:#ffd97f;stroke-width:3}.oce i.oce-c.mk{background:rgba(224,92,72,.28);outline:1px solid rgba(224,92,72,.8)}'
    + '.oce .oce-h{display:flex;flex-wrap:wrap;align-items:center;gap:.4em}.oce .oce-h s{flex:1;text-decoration:none}.oce .oce-h input{flex:1 1 6em}';
  var TICK = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M5 12.5l4.5 4.5L19 7"/></svg>';
  var PEN = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 20l1-5L16 4l4 4L9 19z"/></svg>';
  (function () { var s = document.createElement('style'); s.textContent = CSS; document.head.appendChild(s); })();
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; }
  function read(a) { return typeof a === 'string' ? JSON.parse(a) : a; }
  function clean(t) { return String(t || '').toLowerCase().replace(/[^a-z0-9]/g, '').replace(/^[0-9]+/, '').slice(0, 20); }
  function url(f) { return 'pictures/emojis/' + f; }

  // ---- the list
  function set(a) {
    list = []; by = {};
    (Array.isArray(a) ? a : []).forEach(function (e) {
      if (!e || !/^[a-z][a-z0-9]{2,19}$/.test(e.c) || !/^[a-z0-9_]+\.png$/.test(e.f)) return;
      var x = { c: e.c, f: e.f, m: String(e.m || ''), k: e.k, r: e.r === 1 || e.r === 0 || e.r === -1 ? e.r : 2, was: Array.isArray(e.was) ? e.was : [] };
      list.push(x); by[x.c] = x;
    });
    list.forEach(function (x) { x.was.forEach(function (w) { if (!by.hasOwnProperty(w)) by[w] = x; }); });
    // those drawn already: another picture, or the name in words when it is gone
    [].slice.call(document.querySelectorAll('img.ocemo[data-own]')).forEach(function (g) {
      var c = g.getAttribute('data-own'), x = get(c);
      if (x) { if (g.getAttribute('src') !== url(x.f)) g.setAttribute('src', url(x.f)); return; }
      var t = document.createTextNode(':' + c + ':'), p = g.parentNode;
      if (p && /(^|\s)own(\s|$)/.test(p.className)) p.parentNode.replaceChild(t, p); else if (p) p.replaceChild(t, g);
    });
    page.changed();
    again();
  }
  function get(c) { return by.hasOwnProperty(c) ? by[c] : null; }
  function img(c) { var x = get(c); return x ? '<img class="ocemo" data-own="' + c + '" alt=":' + c + ':" src="' + url(x.f) + '">' : ''; }
  function words(c) { var x = get(c); return ':' + c + ':' + (x && x.m ? ' ' + x.m : ''); }

  // ---- the tab
  function again() { if (at && at.root.isConnected && at.root.querySelector('.oce')) draw(at.root, at.pick); }
  function button(text, cls, fn, title) {
    var b = el('b', 'oce-b' + (cls ? ' ' + cls : ''), text);
    if (title) b.title = title;
    b.addEventListener('mousedown', function (e) { e.preventDefault(); e.stopPropagation(); });   // the line you type in keeps the keys
    b.addEventListener('click', function (e) { e.preventDefault(); e.stopPropagation(); if (!/\boff\b/.test(b.className)) fn(e); });
    return b;
  }
  function draw(root, pick) {
    at = { root: root, pick: pick };
    var was = document.activeElement, id = was && root.contains(was) ? was.getAttribute('data-id') : '', a = id ? was.selectionStart : 0;
    root.innerHTML = '';
    var o = el('div', 'oce');
    root.appendChild(o);
    if (page.send && Date.now() - dropsAt > 60000) { dropsAt = Date.now(); page.send('emojimany', 'drop'); }   // the window takes files from now on (for a quarter of an hour)
    if (form) drawForm(o); else if (many) drawMany(o); else drawList(o, pick);
    var f = id && o.querySelector('input[data-id="' + id + '"]');
    if (f) { f.focus(); try { f.setSelectionRange(a, a); } catch (x) {} }
    if (page.drawn) page.drawn();
  }
  function drawList(o, pick) {
    var h = el('div', 'oce-h'), dumb = list.filter(function (x) { return !x.m; }).length, w = find.toLowerCase().split(/\s+/).filter(Boolean);
    if (marked) {   // some are being chosen, to be deleted
      var n = Object.keys(marked).length;
      h.appendChild(el('span', '', n ? n + ' chosen' : 'Click those that should go'));
      h.appendChild(el('s'));
      h.appendChild(button('All shown', '', function () { list.filter(hit).forEach(function (x) { marked[x.c] = 1; }); sure = 0; again(); }));
      h.appendChild(button('Cancel', '', function () { marked = null; sure = 0; again(); }));
      h.appendChild(button(sure ? 'Click again to delete ' + n : 'Delete ' + (n || ''), n ? 'bad' : 'bad off', function () { if (!sure) { sure = 1; again(); return; } page.send('emojidel', JSON.stringify(Object.keys(marked))); marked = null; sure = 0; again(); }, 'Posts with them show their names from then on'));
    } else {
      h.appendChild(button('+ Add an emoji', '', function () { said = ''; form = blank(); again(); }, 'A picture from your PC, or one you copied'));
      h.appendChild(button('+ Add many...', '', function () { said = ''; many = start(); again(); }, 'Several pictures, a folder, a .zip or a .7z'));
      if (list.length > 1) { h.appendChild(el('s')); h.appendChild(button('Delete some...', '', function () { said = ''; marked = {}; sure = 0; again(); })); }
    }
    o.appendChild(h);
    if (said) o.appendChild(el('p', '', said));
    if (!list.length) o.appendChild(el('p', '', 'None yet. Any picture will do: say what it means, and the people of the channel use it too. Many at once: drop pictures, a folder, a .zip or a .7z on the game\u2019s window while this is open.'));
    if (asking) o.appendChild(el('p', '', 'The vision model looks at them: ' + asking + ' to go. Until then their names stand in.'));
    else if (askWhy) o.appendChild(el('div', 'oce-w', 'Not looked at: ' + askWhy + '.'));
    if (dumb > 1 && !asking && !marked) { var mr = el('div', 'oce-h'); mr.appendChild(el('span', '', dumb + ' have no meaning yet (people go by their names).')); mr.appendChild(button('Let the vision model say it', '', function () { askWhy = ''; asking = dumb; page.send('emojimeanings', ''); again(); }, 'Six to a request, one request after the other')); o.appendChild(mr); }
    if (list.length > 30) { var fr = el('div', 'oce-r'); fr.appendChild(field('find', find, 'Look for one: a name or what it means', 40, function (i) { find = i.value; open = {}; again(); })); o.appendChild(fr); }
    function hit(x) { var t = (x.c + ' ' + x.m).toLowerCase(); return w.every(function (y) { return t.indexOf(y) >= 0; }); }
    KINDS.forEach(function (k) {
      var some = list.filter(function (x) { return x.k === k[0] && hit(x); }), all = some.length;
      if (!some.length) return;
      if (!open[k[0]]) some = some.slice(0, SHOWN);
      o.appendChild(el('small', '', k[1] + (list.length > 30 ? ' (' + all + ')' : '')));
      var g = el('div', 'oce-g');
      if (some.length < all) setTimeout(function () { g.appendChild(button((all - some.length) + ' more', '', function () { open[k[0]] = 1; again(); })); if (page.drawn) page.drawn(); }, 0);
      some.forEach(function (x) {
        var c = el('i', 'oce-c' + (marked && marked[x.c] ? ' mk' : '')), p = el('u', 'oce-p');
        c.title = words(x.c);
        c.innerHTML = img(x.c);
        p.innerHTML = PEN;
        p.title = 'Change or delete it';
        if (!marked) c.appendChild(p);
        c.addEventListener('mousedown', function (e) { e.preventDefault(); e.stopPropagation(); });
        c.addEventListener('click', function (e) {
          e.stopPropagation();
          if (marked) { if (marked[x.c]) delete marked[x.c]; else marked[x.c] = 1; sure = 0; again(); return; }
          if (p.contains(e.target)) edit(x); else pick(':' + x.c + ':', e);
        });
        c.addEventListener('contextmenu', function (e) { e.preventDefault(); e.stopPropagation(); edit(x); });
        g.appendChild(c);
      });
      o.appendChild(g);
    });
  }

  // ---- many at once
  function start() { return { state: 'ask', done: 0, of: 0, items: [], left: '', why: '', k: '', r: 0, look: true, p: 0, room: 0 }; }
  function gone() { if (many && many.state === 'reading') page.send('emojimany', 'stop'); page.send('emojimany', 'leave'); many = null; again(); }
  function askMany(how) { many.why = ''; page.send('emojimany', how); again(); }
  function drawMany(o) {
    var e = el('div', 'oce-e');
    if (many.state === 'ask') {
      var d = el('div', 'oce-d');
      d.appendChild(el('strong', '', 'Drop them on the game\u2019s window'));
      d.appendChild(document.createTextNode('Pictures, whole folders, .zip or .7z files, mixed as you like. (The game has to run in a window, borderless ones too, to have Explorer beside it.)'));
      o.appendChild(d);
      var b = el('div', 'oce-h');
      b.appendChild(button('Choose files...', 'main', function () { askMany('files'); }, 'Several at once: hold Ctrl or Shift. Pictures, .zip and .7z'));
      b.appendChild(button('Choose a folder...', '', function () { askMany('folder'); }, 'With all the folders in it'));
      b.appendChild(button('Paste', '', function () { askMany('paste'); }, 'Files or folders you copied in Explorer'));
      o.appendChild(b);
      o.appendChild(el('p', '', 'You look through them before any is kept. JPG, PNG, GIF (its first frame), WebP, BMP and TIFF; each is made a small one, the files stay as they are.'));
    } else if (many.state === 'reading') {
      o.appendChild(el('p', '', many.of ? 'Reading ' + Math.min(many.done, many.of) + ' of ' + many.of + '\u2026' : 'Reading\u2026'));
      var bar = el('div', 'oce-n'), fill = el('div'); fill.style.width = (many.of ? Math.min(100, 100 * many.done / many.of) : 3) + '%'; bar.appendChild(fill); o.appendChild(bar);
    } else check(o, e);
    if (many.why) o.appendChild(el('div', 'oce-w', many.why));
    e.insertBefore(button(many.state === 'reading' ? 'Stop' : 'Cancel', '', function () { if (many.state === 'reading') page.send('emojimany', 'stop'); else gone(); }, many.state === 'reading' ? 'Go on with those read so far' : ''), e.firstChild);
    e.insertBefore(el('s'), e.firstChild);
    o.appendChild(e);
  }
  function taken(x) { return get(x.code) && list.some(function (y) { return y.c === x.code; }) || many.items.some(function (y) { return y !== x && y.on && y.code === x.code; }); }
  function check(o, e) {
    function add() { return button(many.state === 'saving' ? 'Saving...' : 'Add ' + (on || ''), on && many.state === 'check' && many.room ? 'main' : 'main off', saveMany); }
    var on = many.items.filter(function (x) { return x.on; }).length, pages = Math.ceil(many.items.length / PER), h = el('div', 'oce-h');
    many.p = Math.max(0, Math.min(many.p, pages - 1));
    h.appendChild(el('span', 'oce-t', many.items.length + (many.items.length === 1 ? ' picture' : ' pictures')));
    if (many.left) h.appendChild(el('span', '', 'Left out: ' + many.left + '.'));
    h.appendChild(el('s'));
    h.appendChild(button(on ? 'None' : 'All', '', function () { many.items.forEach(function (x) { x.on = !on; }); again(); }));
    if (many.items.some(function (x) { return x.have; })) h.appendChild(button('Only new ones', '', function () { many.items.forEach(function (x) { x.on = !x.have; }); again(); }));
    h.appendChild(add());   // (the list is long: here as well as under it)
    o.appendChild(h);
    var g = el('div', 'oce-l');
    many.items.slice(many.p * PER, (many.p + 1) * PER).forEach(function (x, i) {
      var c = el('div', 'oce-k' + (x.on ? '' : ' no')), m = el('u', 'oce-m'), p = document.createElement('img'), note = el('em');
      function tell() { note.textContent = x.have ? 'You have it: :' + x.have + ':' : !x.on ? '' : x.code.length < 3 ? 'It needs a name' : taken(x) ? 'A number goes behind it' : ''; }
      if (x.on) m.innerHTML = TICK;
      p.alt = ''; p.src = url(x.f);
      c.appendChild(m); c.appendChild(p);
      var f = field('n' + (many.p * PER + i), x.code, 'its name', 24, function (inp) { var v = clean(inp.value); if (v !== inp.value) inp.value = v; x.code = v; tell(); });
      f.addEventListener('click', function (ev) { ev.stopPropagation(); });
      c.appendChild(f); tell(); c.appendChild(note);
      c.addEventListener('mousedown', function (ev) { if (ev.target !== f) { ev.preventDefault(); ev.stopPropagation(); } });
      c.addEventListener('click', function (ev) { ev.stopPropagation(); x.on = !x.on; again(); });
      g.appendChild(c);
    });
    o.appendChild(g);
    if (pages > 1) {
      var n = el('div', 'oce-h');
      n.appendChild(button('\u2039', many.p ? '' : 'off', function () { --many.p; again(); }));
      n.appendChild(el('span', '', (many.p + 1) + ' of ' + pages));
      n.appendChild(button('\u203a', many.p < pages - 1 ? '' : 'off', function () { ++many.p; again(); }));
      o.appendChild(n);
    }
    choices(row(o, 'What they mean'), [[1, 'The vision model says it', 'SkyrimNet\u2019s vision model looks at them in the background, six to a request'], [0, 'Their names will do', 'No request. You can still say it for each, or ask later']], many.look ? 1 : 0, function (v) { many.look = !!v; if (!v && !many.k) many.k = 'faces'; });
    choices(row(o, 'Category'), (many.look ? [['', '', 'By what it shows']] : []).concat(KINDS), many.k, function (k) { many.k = k; });
    choices(row(o, 'As a reaction'), COUNTS, many.r, function (r) { many.r = r; });
    if (on > many.room) many.why = many.room ? 'There is room for ' + many.room + ' more: the rest won\u2019t fit.' : 'There is no room left: delete some first.'; else if (/room/.test(many.why)) many.why = '';
    e.appendChild(add());
  }
  function saveMany() {
    if (!many || many.state !== 'check') return;
    var items = many.items.filter(function (x) { return x.on; }).map(function (x) { return { f: x.f, code: x.code }; });
    if (!items.length) return;
    many.state = 'saving';
    page.send('emojibatch', JSON.stringify({ items: items, kind: many.k, react: many.r, look: many.look }));
    again();
  }

  // ---- the form
  function blank() { sure = 0; return { f: '', code: '', m: '', k: 'faces', r: 0, was: '', why: '', busy: false, look: false, chose: false }; }
  function edit(x) { sure = 0; form = { f: x.f, code: x.c, m: x.m, k: x.k, r: x.r, was: x.c, why: '', busy: false, look: false, chose: true }; again(); }
  function row(o, name) { var r = el('div', 'oce-r'), d = el('div'); r.appendChild(el('em', '', name)); r.appendChild(d); o.appendChild(r); return d; }
  function field(id, value, hint, most, fn) {
    var i = document.createElement('input');
    i.type = 'text'; i.value = value; i.placeholder = hint; i.maxLength = most; i.autocomplete = 'off'; i.spellcheck = false;
    i.setAttribute('data-id', id);
    i.addEventListener('mousedown', function (e) { e.stopPropagation(); });
    i.addEventListener('input', function () { fn(i); });
    i.addEventListener('keydown', function (e) {
      e.stopPropagation();
      if (e.key === 'Enter') { e.preventDefault(); if (form) save(); else if (many) next(e.shiftKey ? -1 : 1); }
      else if (e.key === 'Escape') { e.preventDefault(); if (form) leave(); else if (many) gone(); else { find = ''; again(); } }
      else if (e.key === 'Tab') { e.preventDefault(); next(e.shiftKey ? -1 : 1); }
    });
    function next(by) {   // the next line of the tab, round and round
      var o = i; while (o && !/(^|\s)oce(\s|$)/.test(o.className || '')) o = o.parentNode;
      var all = o ? [].slice.call(o.querySelectorAll('input')) : [];
      if (all.length > 1) { var to = all[(all.indexOf(i) + by + all.length) % all.length]; to.focus(); to.select(); }
    }
    return i;
  }
  function choices(o, all, now, fn) {
    all.forEach(function (x) {
      var c = el('span', 'oce-o' + (x[0] === now ? ' on' : ''), x[x.length > 2 && typeof x[0] === 'string' ? 2 : 1]);
      if (typeof x[0] === 'number') c.title = x[2];
      c.addEventListener('mousedown', function (e) { e.preventDefault(); e.stopPropagation(); });
      c.addEventListener('click', function (e) { e.stopPropagation(); fn(x[0]); again(); });
      o.appendChild(c);
    });
  }
  function ask(how) { waiting = true; form.why = ''; page.send(how, ''); }
  function drawForm(o) {
    var top = el('div', 'oce-r'), x = el('span', 'oce-x', form.f ? undefined : 'Picture'), side = el('div'), said;
    if (form.f) { var g = document.createElement('img'); g.alt = ''; g.src = url(form.f); x.appendChild(g); }
    x.title = 'Choose a picture from your PC';
    x.addEventListener('mousedown', function (e) { e.preventDefault(); e.stopPropagation(); });
    x.addEventListener('click', function (e) { e.stopPropagation(); ask('emojipick'); });
    top.appendChild(x);
    side.appendChild(button(form.f ? 'Another picture...' : 'Choose a picture...', form.f ? '' : 'main', function () { ask('emojipick'); }, 'From your PC: JPG, PNG, GIF (its first frame), WebP, BMP, TIFF'));
    side.appendChild(button('Paste', '', function () { ask('emojipaste'); }, 'The picture you copied'));
    if (form.f) {   // as it stands in a line
      said = el('span', 'oce-t', 'In a line: ');
      var s = document.createElement('img'); s.className = 'ocemo'; s.alt = ''; s.src = url(form.f);
      said.appendChild(s); said.appendChild(document.createTextNode(' like that'));
      side.appendChild(said);
    }
    top.appendChild(side);
    o.appendChild(top);
    var d = row(o, 'Name');
    d.appendChild(document.createTextNode(':'));
    d.appendChild(field('code', form.code, 'sadfrog', 24, function (i) { var c = clean(i.value); if (c !== i.value) i.value = c; form.code = c; }));
    d.appendChild(document.createTextNode(':'));
    d = row(o, 'What it means');
    d.appendChild(field('m', form.m, 'a frog in tears, sorry for itself', 90, function (i) { form.m = i.value; }));
    if (form.f) d.appendChild(button(form.look ? 'Looking...' : 'Suggest', form.look ? 'off' : '', function () { form.look = true; form.why = ''; page.send('emojilook', form.f); again(); }, 'SkyrimNet\u2019s vision model looks at the picture and says what it means. Left empty, it does so once you save.'));
    choices(row(o, 'Category'), KINDS, form.k, function (k) { form.k = k; form.chose = true; });
    choices(row(o, 'As a reaction'), COUNTS, form.r, function (r) { form.r = r; });
    if (form.why) o.appendChild(el('div', 'oce-w', form.why));
    var e = el('div', 'oce-e');
    if (form.was) e.appendChild(button(sure ? 'Click again to delete it' : 'Delete', 'bad', function () { if (!sure) { sure = 1; again(); return; } page.send('emojidel', form.was); form = null; again(); }, 'Posts with it show its name from then on'));
    e.appendChild(el('s'));
    e.appendChild(button('Cancel', '', leave));
    e.appendChild(button(form.busy ? 'Saving...' : form.was ? 'Save' : 'Add it', form.f && !form.busy ? 'main' : 'main off', save));
    o.appendChild(e);
  }
  function leave() { form = null; waiting = false; sure = 0; again(); }
  function save() {
    if (!form || form.busy) return;
    if (!form.f) form.why = 'Choose a picture first.';
    else if (form.code.length < 3) form.why = 'Give it a name: 3 to 20 letters or digits, a letter first.';
    else { form.why = ''; form.busy = true; page.send('emojisave', JSON.stringify({ f: form.f, code: form.code, meaning: form.m, kind: form.k, react: form.r, was: form.was })); }
    again();
  }

  // ---- the plugin's answers (every page gets them: the one that asked takes them)
  function guard(fn) { return function (a) { try { fn(read(a)); } catch (x) { if (window.console) console.error(x); } }; }
  window.cbEmojis = guard(set);
  window.cbEmojiDraft = guard(function (d) {
    if (!waiting && !(d.why && many && many.state !== 'saving')) return;   // (2.8.0: or why many can't be read)
    waiting = false;
    if (!form) { if (many) { many.why = d.why || ''; if (many.state === 'reading') many.state = 'ask'; again(); return; } form = blank(); }
    if (d.f) { form.f = d.f; form.why = ''; if (!form.code && d.code && !get(d.code)) form.code = clean(d.code); } else form.why = d.why || '';
    page.show();
    again();
  });
  // 2.8.0: { state: reading | check | none | saved, ... }. Dropped files come unasked: to the page whose tab was open lately.
  window.cbEmojiMany = guard(function (d) {
    if (d.state === 'saved') {
      if (many && many.state === 'saving') said = (d.n === 1 ? 'One is there now.' : d.n + ' are there now.') + (d.why ? ' ' + d.why : '');
      many = null;
      return again();
    }
    if (!many && Date.now() - dropsAt > 960000) return;
    if (!many || many.state === 'check') { if (d.state === 'reading' || !many) { var was = many; many = start(); if (was) many.k = was.k, many.r = was.r, many.look = was.look; } }
    if (form && !form.f && !form.code) form = null;
    if (d.state === 'reading') { many.state = 'reading'; many.done = d.done; many.of = d.of; }
    else if (d.state === 'none') { many.state = 'ask'; many.why = 'No picture to use in there' + (d.left ? ': ' + d.left : '') + '.'; }
    else {
      many.state = 'check'; many.p = 0; many.left = d.left || ''; many.room = d.room || 0; many.why = '';
      many.items = (d.items || []).filter(function (x) { return /^[a-z0-9_]+\.png$/.test(x.f); }).map(function (x) { return { f: x.f, code: clean(x.code), have: x.have || '', on: !x.have }; });
    }
    page.show();
    again();
  });
  window.cbEmojiAsking = guard(function (d) { asking = d.left || 0; askWhy = d.why || ''; if (!form && !many && !find) again(); });
  window.cbEmojiLook = guard(function (d) {
    if (!form || !form.look || form.f !== d.f) return;
    form.look = false;
    if (d.why) form.why = 'No suggestion: ' + d.why + '.';
    else {
      form.m = d.meaning || form.m;
      if (form.code.length < 3 && d.code && !get(d.code)) form.code = d.code;
      if (d.kind && !form.chose) form.k = d.kind;
    }
    again();
  });
  window.cbEmojiSaved = guard(function (d) {
    if (!form || !form.busy) return;
    form.busy = false;
    if (d.ok) form = null; else form.why = d.why || 'It couldn\u2019t be kept.';
    again();
  });
  return {
    start: function (p) { page = p; }, set: set, img: img, words: words, draw: draw,
    has: function (c) { return !!get(c); }, making: function () { return !!form || !!many || !!marked; },
    of: function (kind) { return list.filter(function (x) { return x.k === kind; }).map(function (x) { return ':' + x.c + ':'; }); },
    reactions: function (most) { var all = list.filter(function (x) { return x.r !== 2; }); return (most ? all.slice(-most) : all).map(function (x) { return [':' + x.c + ':', x.r, x.m || x.c]; }); },
    value: function (e) { var x = get(String(e).replace(/:/g, '')); return x && x.r !== 2 ? x.r : 0; }
  };
})();
