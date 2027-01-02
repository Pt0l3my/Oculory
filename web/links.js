// Oculory browser hyperlinks & Discord-style site previews (2.8.2): shared by the chatbox (index.html) and Oculory
// (browser.html); tools/browser/build.py copies this file into both. ES5.
// - Matches http://skyrim.net/..., https://skyrim.net/..., res://skyrim.net/..., bare skyrim.net/..., and
//   http://oculory/(settings|about).
// - Plain links show a Discord-style site preview card below the message.
// - Wrapping a link in <...> hides the preview card while keeping the clickable hyperlink (just like Discord).
// Both pages: OcLinks.init(openUrl, askPreview), OcLinks.set(preview), OcLinks.link(textEl, msgEl).
var OcLinks = (function () {
  var openFn = function () {}, askFn = function () {}, cache = {}, asked = {}, cardsByNorm = {}, anchorsByNorm = {};
  var CSS = 'a.oclink{color:#6ec3ff!important;-webkit-text-fill-color:#6ec3ff;text-decoration:none;border-bottom:1px solid rgba(110,195,255,.45);cursor:pointer;pointer-events:auto;word-break:normal;overflow-wrap:break-word;font-weight:600}'
    + 'a.oclink:hover{color:#a8dcff!important;-webkit-text-fill-color:#a8dcff;border-bottom-color:#a8dcff}'
    + '.oclrow{display:flex;flex-direction:column;align-items:flex-start;gap:5px;width:100%;margin-top:5px;box-sizing:border-box}'
    + '.oclcard{display:flex;align-items:stretch;gap:10px;width:100%;max-width:28em;padding:7px 10px 7px 11px;border-radius:6px;background:rgba(16,14,11,.92);border:1px solid rgba(201,168,76,.22);border-left:3.5px solid var(--oc-lc,#4ec9b0);cursor:pointer;pointer-events:auto;box-sizing:border-box;font:400 12.5px/1.38 var(--font-ui,var(--ui,sans-serif));color:#e6dcc8;text-shadow:none;box-shadow:0 2px 8px rgba(0,0,0,.38);transition:background 110ms linear,border-color 110ms linear}'
    + '.oclcard:hover{background:rgba(28,24,18,.96);border-color:rgba(201,168,76,.48);border-left-color:var(--oc-lc,#4ec9b0)}'
    + '.oclcard .oclb{flex:1 1 auto;min-width:0;display:flex;flex-direction:column;gap:2px}'
    + '.oclcard .ocls{font-size:10.5px;font-weight:700;letter-spacing:.04em;text-transform:uppercase;color:var(--oc-lc,#4ec9b0);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}'
    + '.oclcard .oclt{font-size:13.5px;font-weight:700;color:#fff4dc;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}'
    + '.oclcard .ocld{font-size:12px;color:#cbbca0;display:-webkit-box;-webkit-line-clamp:2;-webkit-box-orient:vertical;overflow:hidden}'
    + '.oclcard .oclm{font-size:11px;color:#9b8e76;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}'
    + '.oclcard .oclth{position:relative;flex:none;width:58px;height:58px;border-radius:5px;overflow:hidden;background:#0d0b08;align-self:center}'
    + '.oclcard.is-short .oclth{width:50px;height:78px}'
    + '.oclcard .oclth img{width:100%;height:100%;object-fit:cover;display:block}'
    + '.oclcard .oclplay{position:absolute;inset:0;display:flex;align-items:center;justify-content:center;background:rgba(0,0,0,.34);color:#fff;font-size:18px;text-shadow:0 1px 4px #000}'
    + '.msg.haslink > .oclrow{order:7;flex:0 0 100%;width:100%;box-sizing:border-box}'
    + '.msg.haslink > .oclcard{order:7;flex:0 0 100%;box-sizing:border-box}';

  function style() {
    if (document.getElementById('oclcss')) return;
    var s = document.createElement('style');
    s.id = 'oclcss';
    s.textContent = CSS;
    document.head.appendChild(s);
  }

  function normUrl(raw) {
    var s = String(raw || '').trim();
    s = s.replace(/^(?:https?|res):\/\//i, '').replace(/^www\./i, '');
    s = s.replace(/[.,!?;)\]]+$/, '');
    while (s.length > 1 && s.charAt(s.length - 1) === '/') s = s.slice(0, -1);
    return s;
  }

  function titleCaseSlug(s) {
    return String(s || '').replace(/[-_]+/g, ' ').replace(/\b[a-z]/g, function (c) { return c.toUpperCase(); }).trim();
  }

  function guessMeta(norm) {
    var l = norm.toLowerCase(), m;
    if ((m = l.match(/^skyrim\.net\/cases\/(\d+)/))) return { url: 'http://' + norm, norm: l, site: 'Resolution Center', color: '#f6c36b', title: 'Case #' + m[1], desc: 'Resolution Center case file.', kind: 'page' };
    if (l.indexOf('skyrim.net/cases') === 0) return { url: 'http://' + norm, norm: l, site: 'Resolution Center', color: '#f6c36b', title: 'Resolution Center', desc: 'Moderation tribunal & case docket.', kind: 'page' };
    if ((m = l.match(/^skyrim\.net\/jobs\/service\/([^/?#]+)/))) return { url: 'http://' + norm, norm: l, site: 'Oculory Jobs & Services', color: '#7fe38a', title: titleCaseSlug(decodeURIComponent(m[1])), desc: 'Skyrim craft or specialist service on Oculory Jobs.', kind: 'service' };
    if ((m = l.match(/^skyrim\.net\/jobs\/(\d+)/))) return { url: 'http://' + norm, norm: l, site: 'Oculory Jobs & Services', color: '#7fe38a', title: 'Job Vacancy #' + m[1], desc: 'Employment contract listing on Oculory Jobs.', kind: 'job' };
    if (l.indexOf('skyrim.net/jobs') === 0) return { url: 'http://' + norm, norm: l, site: 'Oculory Jobs & Services', color: '#7fe38a', title: 'Oculory Jobs & Services', desc: 'Employment contracts, freelancers, and custom craft orders.', kind: 'page' };
    if (l.indexOf('skyrim.net/skytube') === 0) {
      var stTitle = 'SkyTube';
      if ((m = l.match(/^skyrim\.net\/skytube\/@([^/?]+)/))) stTitle = titleCaseSlug(m[1]) + ' \u00b7 SkyTube';
      else if (l.length > 19) stTitle = 'SkyTube Short';
      return { url: 'http://' + norm, norm: l, site: 'SkyTube', color: '#ff4d4d', title: stTitle, desc: 'Short video on SkyTube', kind: l.length > 19 ? 'short' : 'page' };
    }
    if (l.indexOf('skyrim.net/skybook') === 0) {
      var sbTitle = 'SkyBook';
      if ((m = l.match(/^skyrim\.net\/skybook\/post\/(\d+)/))) sbTitle = 'SkyBook Post #' + m[1];
      else if ((m = l.match(/^skyrim\.net\/skybook\/([^/]+)\/photo\/(.+)/))) {
        var who = m[1] === 'me' ? 'You' : titleCaseSlug(m[1]);
        var kind = m[2].indexOf('selfie') >= 0 ? 'Selfie' : 'Photo';
        sbTitle = who + ' \u00b7 ' + kind;
      } else if ((m = l.match(/^skyrim\.net\/skybook\/business\/([^/?#]+)/))) sbTitle = titleCaseSlug(decodeURIComponent(m[1]));
      else if ((m = l.match(/^skyrim\.net\/skybook\/groups\/([^/?#]+)/))) sbTitle = titleCaseSlug(decodeURIComponent(m[1])) + ' \u00b7 SkyBook';
      else if ((m = l.match(/^skyrim\.net\/skybook\/group\/([^/?#]+)/))) sbTitle = titleCaseSlug(decodeURIComponent(m[1]));
      else if ((m = l.match(/^skyrim\.net\/skybook\/([^/?]+)/)) && m[1] !== 'groups' && m[1] !== 'people' && m[1] !== 'businesses') sbTitle = titleCaseSlug(m[1]) + ' \u00b7 SkyBook';
      return { url: 'http://' + norm, norm: l, site: 'SkyBook', color: '#4a8ee8', title: sbTitle, desc: 'Page on SkyBook', kind: 'page' };
    }
    if (l.indexOf('skyrim.net/flare') === 0) return { url: 'http://' + norm, norm: l, site: 'Flare', color: '#b078ff', title: 'Flare Points Market', desc: 'Spend Flare points on name effects, frames, and badges.', kind: 'page' };
    if (l.indexOf('skyrim.net/hall') === 0) return { url: 'http://' + norm, norm: l, site: 'The Hall of Echoes', color: '#f0c674', title: 'The Hall of Echoes', desc: 'Challenge and contest winners.', kind: 'hall' };
    if (l.indexOf('skyrim.net/quests') === 0) return { url: 'http://' + norm, norm: l, site: 'Quests and challenges', color: '#f0c674', title: 'Quests and challenges', desc: 'Active quests, challenges, and events.', kind: 'page' };
    if (l.indexOf('skyrim.net/lexicon') === 0) return { url: 'http://' + norm, norm: l, site: 'The Lexicon', color: '#c9a35a', title: 'The Lexicon', desc: 'Guide to the resonance network.', kind: 'page' };
    if (l.indexOf('skyrim.net/moderators') === 0) return { url: 'http://' + norm, norm: l, site: 'The Moderators', color: '#c39bf5', title: 'Today\'s Hosts & Moderators', desc: 'The Divines and Daedric Princes on duty.', kind: 'page' };
    if (l.indexOf('skyrim.net/world') === 0) return { url: 'http://' + norm, norm: l, site: 'World chat', color: '#c9a35a', title: 'World chat', desc: 'Live resonance channel across Skyrim.', kind: 'page' };
    if (l.indexOf('oculory/') === 0) return { url: 'http://' + norm, norm: l, site: 'Oculory', color: '#6fd6ff', title: l.indexOf('about') >= 0 ? 'About Oculory' : 'Oculory Settings', desc: 'Oculory browser page.', kind: 'page' };
    return { url: 'http://' + norm, norm: l, site: 'Skyrim.net', color: '#4ec9b0', title: 'Skyrim.net', desc: 'Skyrim.net front page.', kind: 'page' };
  }

  function linkTitle(p, fallback) {
    if (!p) return fallback;
    if (p.title && p.title !== p.url) return p.title;
    if (p.site) return p.site;
    return fallback;
  }

  function fillCard(card, p) {
    card.style.setProperty('--oc-lc', p.color || '#4ec9b0');
    card.classList.toggle('is-short', p.kind === 'short');
    card.innerHTML = '';
    var body = document.createElement('div');
    body.className = 'oclb';
    var site = document.createElement('div'); site.className = 'ocls'; site.textContent = p.site || 'Skyrim.net';
    var title = document.createElement('div'); title.className = 'oclt'; title.textContent = p.title || p.url;
    body.appendChild(site);
    body.appendChild(title);
    if (p.desc) { var d = document.createElement('div'); d.className = 'ocld'; d.textContent = p.desc; body.appendChild(d); }
    if (p.meta) { var m = document.createElement('div'); m.className = 'oclm'; m.textContent = p.meta; body.appendChild(m); }
    card.appendChild(body);
    if (p.thumb) {
      var th = document.createElement('div'); th.className = 'oclth';
      var im = document.createElement('img'); im.src = p.thumb; im.alt = '';
      im.onerror = function () { th.remove(); };
      th.appendChild(im);
      if (p.kind === 'short') {
        var pl = document.createElement('span'); pl.className = 'oclplay'; pl.textContent = '\u25B6';
        th.appendChild(pl);
      }
      card.appendChild(th);
    }
  }

  function makeCard(norm) {
    var key = norm.toLowerCase();
    var p = cache[key] || guessMeta(norm);
    var card = document.createElement('div');
    card.className = 'oclcard';
    card.setAttribute('data-oclink', key);
    card.title = 'Open ' + p.url + ' in Oculory';
    fillCard(card, p);
    card.addEventListener('mousedown', function (e) { e.stopPropagation(); });
    card.addEventListener('click', function (e) { e.preventDefault(); e.stopPropagation(); openFn(p.url || ('http://' + norm)); });
    if (!cardsByNorm[key]) cardsByNorm[key] = [];
    cardsByNorm[key].push(card);
    if (!cache[key] && !asked[key]) {
      asked[key] = true;
      askFn('http://' + norm);
    }
    return card;
  }

  function set(p) {
    if (!p || !p.norm) return;
    var key = String(p.norm).toLowerCase();
    cache[key] = p;
    var list = cardsByNorm[key];
    if (list) {
      var live = [];
      for (var i = 0; i < list.length; i++) {
        if (list[i].isConnected) { fillCard(list[i], p); live.push(list[i]); }
      }
      cardsByNorm[key] = live;
    }
    var alist = anchorsByNorm[key];
    if (alist) {
      var alive = [], lbl = linkTitle(p, p.url || ('http://' + key));
      for (var j = 0; j < alist.length; j++) {
        if (alist[j].isConnected) { alist[j].textContent = lbl; alive.push(alist[j]); }
      }
      anchorsByNorm[key] = alive;
    }
  }

  function anchor(url, norm, fallback) {
    var key = norm.toLowerCase();
    var p = cache[key] || guessMeta(norm);
    var a = document.createElement('a');
    a.className = 'oclink';
    a.setAttribute('data-oclink', key);
    a.textContent = linkTitle(p, fallback);
    a.title = 'Open ' + url + ' in Oculory';
    a.addEventListener('mousedown', function (e) { e.stopPropagation(); });
    a.addEventListener('click', function (e) { e.preventDefault(); e.stopPropagation(); openFn(url); });
    if (!anchorsByNorm[key]) anchorsByNorm[key] = [];
    anchorsByNorm[key].push(a);
    if (!cache[key] && !asked[key]) {
      asked[key] = true;
      askFn('http://' + norm);
    }
    return a;
  }

  function link(host, container) {
    if (!host) return;
    var rawText = host.textContent || '';
    if (!/skyrim\.net|oculory\/(?:settings|about)/i.test(rawText)) return;
    style();
    var target = container || host.parentNode;
    var previews = [], seenPrev = {};
    var w = document.createTreeWalker(host, NodeFilter.SHOW_TEXT), nodes = [], n;
    while ((n = w.nextNode())) {
      if (!(n.parentNode && n.parentNode.closest && n.parentNode.closest('a'))) nodes.push(n);
    }
    var re = /(<)?((?:(?:https?|res):\/\/)?(?:www\.)?(?:(?:skyrim\.net(?:\/[^\s<>)"']*)?)|(?:oculory\/(?:settings|about))))(>)?/gi;
    nodes.forEach(function (t) {
      var s = t.nodeValue, m, last = 0, f = null;
      re.lastIndex = 0;
      while ((m = re.exec(s))) {
        var openBr = !!m[1], closeBr = !!m[3], suppressed = openBr && closeBr;
        var matched = m[2], trail = '';
        var tm = matched.match(/([.,!?;)\]]+)$/);
        if (tm && !suppressed) { trail = tm[1]; matched = matched.slice(0, -trail.length); }
        var norm = normUrl(matched);
        if (!norm) continue;
        var full = 'http://' + norm;
        f = f || document.createDocumentFragment();
        f.appendChild(document.createTextNode(s.slice(last, m.index + (suppressed ? 0 : (openBr ? 1 : 0)))));
        f.appendChild(anchor(full, norm, matched));
        if (trail) f.appendChild(document.createTextNode(trail));
        if (!suppressed && closeBr) f.appendChild(document.createTextNode('>'));
        last = m.index + m[0].length;
        if (!suppressed) {
          var k = norm.toLowerCase();
          if (!seenPrev[k]) { seenPrev[k] = true; previews.push(norm); }
        }
      }
      if (f) {
        f.appendChild(document.createTextNode(s.slice(last)));
        t.parentNode.replaceChild(f, t);
      }
    });
    if (previews.length && target) {
      if (target.classList) target.classList.add('haslink');
      var row = null;
      for (var ci = 0; target.children && ci < target.children.length; ci++) {
        if (target.children[ci].classList && target.children[ci].classList.contains('oclrow')) { row = target.children[ci]; break; }
      }
      for (var i = 0; i < previews.length && i < 3; i++) {
        var k = previews[i].toLowerCase();
        if (target.querySelector && target.querySelector('.oclcard[data-oclink="' + k.replace(/"/g, '\\"') + '"]')) continue;
        if (!row) {
          row = document.createElement('div');
          row.className = 'oclrow';
          row.setAttribute('data-oclrow', k);
          target.appendChild(row);
        }
        row.appendChild(makeCard(previews[i]));
      }
    }
  }

  return {
    init: function (o, a) { if (o) openFn = o; if (a) askFn = a; },
    set: set,
    link: link,
    norm: normUrl
  };
})();
