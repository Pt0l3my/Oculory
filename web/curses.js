// The gods' curses on the pages (2.4.0): what one does to a face and a name, the line that says so, and the notices it puts on
// a SkyBook page. Both pages. A curse: {id, name, god, kind, what, why, worse, hours, left} (src/Curses.cpp).
var OcCurse = (function () {
  var CSS = '.cu{position:relative}.cu-citizen{filter:grayscale(1) contrast(.9)}.cu-num{position:absolute;left:0;right:0;bottom:10%;pointer-events:none;text-align:center;font:700 clamp(8px,.6em,15px)/1 monospace;color:#fff;text-shadow:0 0 .2em #000}'
    + '.cu-somebody>*{filter:brightness(0)!important}.cu-somebody{background:#3d4147!important;border-radius:50%}'
    + '.cu-going-off>img,.cu-going-off>.mono,.cu-going-off>.ini{filter:sepia(var(--ro,.5)) hue-rotate(calc(var(--ro,.5)*62deg)) saturate(calc(1 + var(--ro,.5)*1.4)) brightness(calc(1 - var(--ro,.5)*.3))!important}.cu-rot{position:absolute;inset:4%;border-radius:50%;pointer-events:none;opacity:var(--ro,.5);background:radial-gradient(circle at 28% 62%,#23330f 0 9%,transparent 11%),radial-gradient(circle at 66% 30%,#3b4a16 0 7%,transparent 9%),radial-gradient(circle at 58% 74%,#1d2a10 0 12%,transparent 14%),radial-gradient(circle at 38% 26%,#4a5a1e 0 5%,transparent 7%),radial-gradient(circle at 80% 58%,#2c3a12 0 6%,transparent 8%)}'
    + '.cu-that-picture{overflow:hidden;border-radius:50%}.cu-that-picture>img,.cu-that-picture>.mono,.cu-that-picture>.ini{transform:scale(1.9,1.5) translateY(-4%) rotate(-9deg);filter:contrast(1.25) brightness(1.15)}'
    + '.cu-eyeball{position:absolute;left:16%;right:16%;top:32%;height:36%;border-radius:50%;background:radial-gradient(ellipse at 50% 45%,#f4efd8 0 62%,#b9a56a 100%);box-shadow:0 0 0 .12em #1b2410,0 .1em .5em #000a;overflow:hidden;pointer-events:none;animation:cublink 6.5s infinite}.cu-eyeball i{position:absolute;left:50%;top:50%;width:42%;aspect-ratio:1;margin:-21% 0 0 -21%;border-radius:50%;background:radial-gradient(circle,#0a0d05 0 26%,#8fae35 30% 58%,#3d5216 70%);transform:translate(var(--ex,0),var(--ey,0))}@keyframes cublink{0%,94%,100%{transform:scaleY(1)}97%{transform:scaleY(.06)}}'
    + '.cu-draw{position:absolute;inset:0;width:100%!important;height:100%!important;pointer-events:none}'
    + '.cu-line{color:#d79bff;font-size:.92em}.cu-line svg{width:1em;height:1em;vertical-align:-.14em;margin-right:.3em}.cu-grey{color:#9a9d a2!important}@media(prefers-reduced-motion:reduce){.cu-eyeball{animation:none}}';
  CSS = CSS.replace('#9a9d a2', '#9a9da2');
  var ICON = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M8 1c3.600 0 6 2.500 6 5.800 0 2.200-1.100 3.600-2.500 4.500V13.500c0 .6-.4 1-1 1h-5c-.6 0-1-.4-1-1v-2.200C3.100 10.400 2 9 2 6.800 2 3.500 4.400 1 8 1z" fill="currentColor"/><circle cx="5.700" cy="7" r="1.500" fill="#1b1420"/><circle cx="10.300" cy="7" r="1.500" fill="#1b1420"/><path d="M8 9l-.9 1.700h1.800z" fill="#1b1420"/></svg>'.replace(/(\d\.\d)00/g, '$1');
  var GOAT = ['a goat', 'a barrel', 'a hagraven', 'a cartwheel', 'the well in the square', 'a stubborn mule', 'a haystack', 'somebody else\u2019s horse'];
  var MOURN = ['Taken too soon. Or at all.', 'They owed me forty septims.', 'I had only just got used to them.', 'At least the arguing will stop.', 'We were never close, but the funeral bread was good.', 'I saw them this morning. They looked fine.', 'Gone, but not quiet about it.'];
  var CHEER = ['Finally!', 'You make a lovely couple.', 'I always knew. Well, not this.', 'Does the family know?', 'I wish you both patience.', 'Beautiful. When is the feast?'];
  function hash(s) { var h = 7, i; for (i = 0; i < s.length; i++) h = (h * 31 + s.charCodeAt(i)) >>> 0; return h; }
  function style() { if (document.getElementById('cucss')) return; var s = document.createElement('style'); s.id = 'cucss'; s.textContent = CSS; document.head.appendChild(s); }
  function look() {   // the eyes turn to the pointer
    var at = null, busy = false;
    document.addEventListener('mousemove', function (e) {
      at = e; if (busy) return; busy = true;
      setTimeout(function () {
        busy = false;
        [].forEach.call(document.querySelectorAll('.cu-eyeball'), function (b) {
          var r = b.getBoundingClientRect(); if (!r.width) return;
          var x = at.clientX - r.left - r.width / 2, y = at.clientY - r.top - r.height / 2, d = Math.sqrt(x * x + y * y) || 1, k = Math.min(1, d / 160);
          b.style.setProperty('--ex', (x / d * k * r.width * 0.2).toFixed(1) + 'px'); b.style.setProperty('--ey', (y / d * k * r.height * 0.24).toFixed(1) + 'px');
        });
      }, 50);
    });
  }
  look();
  // What a curse adds to the element that holds a face: its classes, a style and what lies over it (html).
  function face(c) {
    if (!c) return null;
    style();
    if (c.id === 'it-looks-back') return { cls: 'cu', css: '', over: '<span class="cu-eyeball"><i></i></span>' };
    if (c.id === 'going-off') return { cls: 'cu cu-going-off', css: '--ro:' + Math.min(1, 0.15 + (c.hours || 0) / 20).toFixed(2), over: '<span class="cu-rot"></span>' };
    if (c.id === 'open-season') {   // an arrow for every post, those near the middle later
      var hit = [[38, 22], [70, 36], [26, 58], [62, 74], [44, 40], [78, 60], [34, 78], [58, 50], [50, 60]], n = Math.min(hit.length, 1 + (c.posts || 0)), a = '';
      for (var i = 0; i < n; i++) a += '<path d="M' + hit[i][0] + ' ' + hit[i][1] + 'l17 -19" stroke="#3a2412" stroke-width="3"/><path d="M' + (hit[i][0] + 12) + ' ' + (hit[i][1] - 18) + 'l5 -1l1 5M' + (hit[i][0] + 16) + ' ' + (hit[i][1] - 22) + 'l5 -1l1 5" stroke="#f4efe0" stroke-width="2.4"/>';
      return { cls: 'cu', css: '', over: '<svg class="cu-draw" viewBox="0 0 100 100" fill="none" stroke-linecap="round"><g stroke="#d3261f" stroke-width="7" opacity=".82"><circle cx="50" cy="50" r="42"/><circle cx="50" cy="50" r="25"/></g><circle cx="50" cy="50" r="8" fill="#d3261f" opacity=".9"/>' + a + '</svg>' };
    }
    if (c.id === 'tusks') return { cls: 'cu', css: '', over: '<svg class="cu-draw" viewBox="0 0 100 100" fill="#fffbe8" stroke="#1a1a1a" stroke-width="2.6" stroke-linejoin="round" stroke-linecap="round"><path d="M38 64c-4 -5 -8 -14 -5 -24c2 8 6 13 12 19z"/><path d="M61 65c5 -4 9 -12 8 -22c-4 7 -8 11 -14 17z"/><path d="M35 66c8 5 22 5 30 0" fill="none"/></svg>' };
    if (c.id === 'citizen') return { cls: 'cu cu-citizen', css: '', over: '<span class="cu-num">4417</span>' };
    if (c.id === 'somebody' || c.id === 'that-picture') return { cls: 'cu cu-' + c.id, css: '', over: '' };
    return null;
  }
  function wear(el, c) { var f = face(c); if (!f) return; el.className += ' ' + f.cls; if (f.css) el.style.setProperty('--ro', f.css.slice(5)); if (f.over) el.insertAdjacentHTML('beforeend', f.over); }
  function name(c, n) { return c && c.id === 'citizen' ? 'Citizen 4,417' : c && c.id === 'somebody' ? 'Somebody' : n; }
  function grey(c) { return !!c && c.id === 'citizen'; }
  function swaps(c) { return !!c && c.id === 'not-my-face'; }
  function text(c) { return 'Cursed by ' + c.god + ': ' + c.name + (c.worse ? ', and it got worse' : '') + '. ' + (c.left > 1 ? c.left + ' hours to go' : 'Nearly over'); }
  function pick(list, seed, n) { var out = [], i = 0; while (out.length < Math.min(n, list.length) && i < 60) { var x = list[(seed + i * 7919) % list.length]; if (out.indexOf(x) < 0) out.push(x); i++; } return out; }
  // The notice a curse puts on somebody's SkyBook page: {title, text, lines [[who, words]]}, or null. people: names to sign it.
  function notice(c, n, people, foe) {
    if (!c) return null;
    var h = hash(n + c.id), p = pick(people.filter(function (x) { return x !== n; }), h, 4);
    if (c.id === 'engaged-again') return { icon: '\uD83D\uDC8D', title: n + ' is engaged to ' + GOAT[(h + Math.floor((c.hours || 0) / 6)) % GOAT.length], text: 'The families have been informed. One of them did not react.', lines: p.map(function (x, i) { return [x, CHEER[(h + i) % CHEER.length]]; }) };
    if (c.id === 'early-obituary') return { icon: '\u26B0\uFE0F', title: 'In loving memory of ' + n, text: n + ' passed away peacefully in the middle of a sentence. The funeral is tomorrow, and ' + n + ' is expected to attend.', lines: p.map(function (x, i) { return [x, MOURN[(h + i) % MOURN.length]]; }) };
    if (c.id === 'matchmaker') return { icon: '\uD83D\uDC98', title: n + ' is in a relationship with ' + (foe || p[0] || 'their worst enemy'), text: 'Mara has seen how often the two of them write to each other, and draws her own conclusions.', lines: p.slice(1).map(function (x, i) { return [x, CHEER[(h + i + 2) % CHEER.length]]; }) };
    return null;
  }
  return { style: style, icon: ICON, face: face, wear: wear, name: name, grey: grey, swaps: swaps, text: text, notice: notice, friendless: function (c) { return !!c && c.id === 'friend-of-nobody'; } };
})();
