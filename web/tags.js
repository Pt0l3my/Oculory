// 2.6.6: people called in a line you type (the chatbox's and the browser's), as on Discord: @ brings the list, and the one
// taken stands in the line by the name alone, in blue; the @ goes with the line when it is sent. A name is one
// piece: a backspace takes all of it.
//   OcTags.watch(field)                         from here on names in it are kept and drawn
//   OcTags.put(field, from, to, name, after)    a person in place of [from, to); where the caret goes
//   OcTags.raw(field)                           the line as it is sent: "@Lydia hello"
//   OcTags.load(field, text, known)             a sent line back into it; known("lydia hello") -> "Lydia" or ''
//   OcTags.plain(text)                         a post in plain words, for a line that quotes it
//   OcTags.marks(field)                         [{ at, name }] in it now
//   OcTags.caret, OcTags.scroll, OcTags.self     the chatbox types by itself in the game: it has its own of these
window.OcTags = (function () {
  'use strict';
  var fields = [];
  function of(f) { return f.ocT || (f.ocT = { tags: [], was: f.value, el: null, sig: '' }); }
  // The line changed: what lies before the change stays, what lies behind it moves, a name in it is looked for again.
  function sync(f) {
    var s = of(f), v = f.value, w = s.was, p = 0, q = 0, m = Math.min(v.length, w.length);
    s.lost = null;
    if (v === w) return s;
    s.was = v;
    if (!s.tags.length) return s;
    while (p < m && v.charCodeAt(p) === w.charCodeAt(p)) p++;
    while (q < m - p && v.charCodeAt(v.length - 1 - q) === w.charCodeAt(w.length - 1 - q)) q++;
    var by = v.length - w.length, taken = {};
    s.tags = s.tags.filter(function (t) {
      if (t.at + t.name.length <= p) { taken[t.at] = 1; return true; }
      if (t.at >= w.length - q) { t.at += by; taken[t.at] = 1; return true; }
      for (var k = v.indexOf(t.name, Math.max(0, p - t.name.length)); k >= 0; k = v.indexOf(t.name, k + 1)) if (!taken[k]) { t.at = k; taken[k] = 1; return true; }
      s.lost = { at: t.at, left: t.name.length - 1, by: by };
      return false;
    });
    return s;
  }
  function raw(f) {
    var s = sync(f), v = f.value, out = '', at = 0;
    s.tags.sort(function (a, b) { return a.at - b.at; }).forEach(function (t) { if (t.at < at || v.substr(t.at, t.name.length) !== t.name) return; out += v.slice(at, t.at) + '@'; at = t.at; });
    return out + v.slice(at);
  }
  function marks(f) { return sync(f).tags.sort(function (a, b) { return a.at - b.at; }); }
  function put(f, from, to, name, after) {
    var tail = after === undefined ? ' ' : after, v = f.value;
    sync(f);
    f.value = v.slice(0, from) + name + tail + v.slice(to);
    sync(f);
    of(f).tags.push({ at: from, name: name });
    draw(f);
    return from + name.length + tail.length;
  }
  function load(f, text, known) {
    var s = of(f), rx = /(^|[^\w@#])@/g, out = '', at = 0, m, tags = [];
    text = String(text || '');
    while ((m = rx.exec(text)) !== null) {
      var i = m.index + m[1].length, n = known(text.slice(i + 1));
      if (!n) continue;
      out += text.slice(at, i);
      tags.push({ at: out.length, name: text.substr(i + 1, n.length) });
      at = i + 1;
    }
    f.value = s.was = out + text.slice(at);
    s.tags = tags;
    draw(f);
  }
  var esc = function (t) { return String(t).replace(/[&<>]/g, function (c) { return { '&': '&amp;', '<': '&lt;', '>': '&gt;' }[c]; }); };
  function draw(f) {   // a field's words have one colour: with a name in it they are drawn over it, the name in blue
    var s = sync(f), on = s.tags.length && f.isConnected && !api.self(f);
    f.classList.toggle('octagged', !!on);
    if (!on) { if (s.el) { s.el.remove(); s.el = null; s.sig = ''; } return; }
    var r = f.getBoundingClientRect(), k = f.offsetWidth ? r.width / f.offsetWidth : 0, cs = getComputedStyle(f);
    if (!s.el) {
      s.el = document.createElement('div');
      s.el.className = 'octags';
      s.el.innerHTML = '<span></span>';
      document.body.appendChild(s.el);
    }
    if (!k || cs.visibility === 'hidden') { s.el.style.display = 'none'; s.sig = ''; return; }
    var x = api.scroll(f), sig = [f.value, x, r.left, r.top, r.width, r.height, cs.color, marks(f).map(function (t) { return t.at; })].join('|');
    if (sig === s.sig) return;
    s.sig = sig;
    var pl = (parseFloat(cs.paddingLeft) || 0) + (parseFloat(cs.borderLeftWidth) || 0), pr = (parseFloat(cs.paddingRight) || 0) + (parseFloat(cs.borderRightWidth) || 0), st = s.el.style, v = f.value, out = '', at = 0;
    st.display = 'block'; st.color = cs.color;
    st.left = (r.left + pl * k) + 'px'; st.top = r.top + 'px'; st.width = Math.max(0, f.offsetWidth - pl - pr) + 'px'; st.height = st.lineHeight = f.offsetHeight + 'px';
    st.fontFamily = cs.fontFamily; st.fontSize = cs.fontSize; st.fontWeight = cs.fontWeight; st.fontStyle = cs.fontStyle; st.letterSpacing = cs.letterSpacing;
    st.transform = k === 1 ? '' : 'scale(' + k + ')';
    s.tags.forEach(function (t) { out += esc(v.slice(at, t.at)) + '<b>' + esc(t.name) + '</b>'; at = t.at + t.name.length; });
    s.el.firstChild.innerHTML = out + esc(v.slice(at));
    s.el.firstChild.style.transform = 'translateX(' + -x + 'px)';
  }
  function watch(f) {
    if (fields.indexOf(f) >= 0) return;
    fields.push(f);
    of(f);
    f.addEventListener('input', function () {
      var s = sync(f), l = s.lost;
      if (l && l.by === -1) {   // one letter of a name taken away: the whole of it goes
        var v = f.value;
        f.value = v.slice(0, l.at) + v.slice(l.at + l.left);
        sync(f);
        api.caret(f, l.at);
      }
      draw(f);
    }, true);
  }
  setInterval(function () { fields = fields.filter(function (f) { if (f.ocT.tags.length || f.ocT.el) draw(f); return f.isConnected; }); }, 100);
  // A post in a few plain words, for a line that quotes it: no marks, no @, what is hidden stays hidden.
  function plain(t) {
    t = String(t || '').replace(/^>\s+/, '');
    for (var i = 0; i < 3; i++) t = t.replace(/\|\|(?=\S)[\s\S]*?\S\|\|/g, '\u2026').replace(/`([^`\n]+)`/g, '$1').replace(/(\*\*|__|~~)(?=\S)([\s\S]*?\S)\1/g, '$2').replace(/(^|[^\w*])\*(?=[^\s*])([^*\n]*?[^\s*])\*(?![\w*])/g, '$1$2');
    return t.replace(/(^|[^\w@#])@(?=[A-Z\u00C0-\u024F])/g, '$1');
  }
  var css = document.createElement('style');
  css.textContent = '.octags{position:fixed;z-index:46;pointer-events:none;overflow:hidden;white-space:pre;transform-origin:0 0}.octags>span{display:inline-block;white-space:pre}.octags b{font-weight:inherit;color:#9ba8ff}.octagged{-webkit-text-fill-color:transparent!important}' +
    '#win~.octags{z-index:59}';
  document.head.appendChild(css);
  var api = { watch: watch, put: put, raw: raw, load: load, draw: draw, marks: marks, plain: plain, self: function () { return false; }, caret: function (f, at) { f.setSelectionRange(at, at); }, scroll: function (f) { return f.scrollLeft; } };
  return api;
})();
