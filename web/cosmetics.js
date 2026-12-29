// Oculory cosmetics (2.0.0): how the Flare shop's wares are drawn, shared by the chatbox (index.html) and Oculory
// (browser.html); tools/browser/build.py copies this file into both. ES5, no outside files: every drawing here is
// original and fixed (never chat text), so it may go in through innerHTML.
//
// A person's worn wares come from the plugin as cos = { kind: [style, color 1, color 2, name] }, kind one of name, chat,
// frame, adorn, filter, badge, emoji, bg. window.OcCos:
//   name(el, cos) / nameClass(cos) + nameStyle(cos)  a name effect on a name element
//   msg(el, cos) / msgClass(cos)                     a chat effect on a message's text
//   avatar(av, cos) / wrap(html, cos, size)          a frame, an adornment and a filter on a portrait
//   badgeHtml(cos)                                   a bought badge, after the faction badge
//   emojify(el, cos) / emojiHtml(html, cos)          an emoji pack's :tokens: drawn in a message
//   emojiArt(e) / artHtml(html)                     2.2.1: an ordinary emoji of Oculory's own drawing (the salt shaker)
//   bgCss(cos)                                       a background for a card or a cover
//   preview(item, opts)                              a ware drawn for the shop's card
(function () {
  'use strict';
  if (window.OcCos) return;
  var uid = 0;
  function nid(p) { uid += 1; return p + uid; }
  function col(v, d) { return /^#[0-9a-f]{3,8}$/i.test(String(v || '')) ? v : d; }
  // The salt shaker tipped over and pouring (the system's stands idle); written by tools/emoji/make_emoji.py.
  var SALT = '<svg viewBox="0 0 16 16"><path d="M10.7 8.85C9.36 10.47 7.93 10.43 6.87 9.47C5.8 8.51 5.61 7.1 7.08 5.59L10.39 0.66C10.94 -0.08 11.77 -0.13 12.4 0.44L15.27 3.02C15.89 3.58 15.94 4.41 15.26 5.05L10.7 8.85z" fill="#33414d"/><path d="M10.61 8.32L7.62 5.62L10.73 0.97C11.15 0.44 11.62 0.42 12.12 0.87L14.87 3.34C15.37 3.79 15.4 4.26 14.91 4.74L10.61 8.32z" fill="#a9d3e6"/><path d="M10.61 8.32L7.62 5.62L9.41 2.94C10.98 2.89 11.59 5.36 13.86 5.59L10.61 8.32z" fill="#ffffff"/><path d="M8.57 5.69L8.23 5.38L11.05 1.37L11.69 1.6L8.57 5.69z" fill="#dff3fb"/><path d="M10.39 8.57C9.21 9.88 8.08 9.88 7.2 9.1C6.33 8.31 6.21 7.18 7.39 5.87L10.39 8.57z" fill="#aab4be"/><path d="M10.47 9.1L6.85 5.84L7.44 5.13L11.12 8.44L10.47 9.1z" fill="#dfe5ea"/><path d="M8.81 9.08C8.7 9.2 8.51 9.21 8.39 9.1C8.26 8.99 8.25 8.8 8.36 8.67C8.48 8.55 8.67 8.54 8.79 8.65C8.92 8.76 8.93 8.95 8.81 9.08zM7.85 8.83C7.74 8.95 7.55 8.96 7.42 8.85C7.3 8.74 7.29 8.55 7.4 8.43C7.51 8.3 7.7 8.29 7.83 8.4C7.95 8.52 7.96 8.71 7.85 8.83zM7.5 7.9C7.39 8.02 7.2 8.03 7.08 7.92C6.95 7.81 6.94 7.62 7.05 7.49C7.17 7.37 7.36 7.36 7.48 7.47C7.6 7.58 7.61 7.77 7.5 7.9z" fill="#33414d"/><path d="M5.85 9.93L5.58 9.8L5.19 9.33L5.46 8.87L5.73 8.78L6.21 9.08L6.12 9.46L5.85 9.93zM4.88 8.95L4.75 9.03L4.49 9.03L4.18 8.9L4.05 8.81L3.99 8.59L4.04 8.46L4.2 8.32L4.49 8.43L4.64 8.5L4.83 8.75L4.88 8.95zM6.73 10.86L6.7 11.09L6.34 11.33L6.05 11.24L5.93 11.09L5.77 10.83L6.07 10.5L6.37 10.56L6.63 10.7L6.73 10.86zM5.19 10.51L5.22 10.8L5.11 10.94L4.65 10.95L4.34 10.9L4.18 10.65L4.11 10.42L4.06 10.27L4.28 10.06L4.52 9.78L4.87 9.87L5.07 9.99L5.28 10.28L5.19 10.51zM2.41 9.52L2.82 9.06L3.18 9.12L3.64 9.36L3.19 9.74L2.72 9.74L2.41 9.52zM5.76 12.43L5.67 12.54L5.55 12.55L5.31 12.54L5.19 12.49L5 12.4L4.82 12.26L4.86 12.18L4.84 11.98L4.9 11.86L5.06 11.81L5.25 11.9L5.47 11.93L5.56 12L5.7 12.08L5.68 12.23L5.76 12.43zM3.39 11.1L3.7 11.03L3.91 11.38L3.99 11.91L3.79 12.15L3.37 12.06L3.26 11.79L3.19 11.41L3.39 11.1zM1.52 11.07L1.48 10.87L1.46 10.62L1.49 10.44L1.7 10.11L1.85 10.19L1.98 10.33L2 10.54L1.85 10.81L1.8 10.98L1.52 11.07zM7.17 12.78L7.18 12.95L7.01 13.22L6.7 13.23L6.45 13.25L6.29 13.17L6.06 13.05L6.14 12.74L6.42 12.59L6.54 12.54L6.99 12.56L7.16 12.7L7.17 12.78zM4.63 13.95L4.55 13.98L4.45 13.94L4.31 13.92L4.19 13.85L4.04 13.72L4.03 13.54L3.89 13.4L3.85 13.22L3.85 13.07L4 13.11L4.08 13.08L4.14 12.99L4.31 13.15L4.4 13.12L4.61 13.34L4.68 13.47L4.65 13.58L4.7 13.76L4.7 13.91L4.63 13.95zM3 12.62L3 12.99L2.64 13.36L2.21 13.44L1.78 13.39L1.67 13.14L1.82 12.84L2.22 12.54L2.8 12.58L3 12.62zM1.4 12.17L1 12.35L0.78 12.33L0.41 12L0.74 11.89L1.19 11.98L1.4 12.17zM5.19 14.97L5.28 14.73L5.71 14.22L6.17 14.08L6.24 14.34L6.02 14.69L5.5 15.03L5.19 14.97zM3.19 14.53L3.38 14.53L3.42 14.67L3.53 14.85L3.58 14.97L3.52 15.12L3.32 15.23L3.21 15.31L3.07 15.29L2.98 15.14L2.85 14.94L2.85 14.77L2.95 14.62L3 14.51L3.19 14.53zM1.15 14.72L1.06 14.61L0.96 14.27L1.1 14.17L1.24 14.03L1.57 13.95L1.73 14.06L1.92 14.43L1.79 14.59L1.53 14.75L1.44 14.81L1.15 14.72z" fill="#7f94a3"/><path d="M5.81 9.79L5.61 9.67L5.31 9.33L5.53 8.99L5.72 8.92L6.1 9.13L6 9.41L5.81 9.79zM4.74 8.88L4.64 8.92L4.46 8.91L4.26 8.82L4.17 8.77L4.15 8.63L4.17 8.55L4.26 8.44L4.46 8.53L4.56 8.57L4.68 8.74L4.74 8.88zM6.58 10.87L6.58 11.03L6.33 11.22L6.13 11.14L6.06 11.03L5.91 10.85L6.13 10.6L6.35 10.68L6.51 10.77L6.58 10.87zM5.06 10.48L5.11 10.72L5.03 10.83L4.66 10.83L4.41 10.8L4.3 10.59L4.25 10.41L4.2 10.29L4.38 10.14L4.55 9.89L4.83 9.98L4.99 10.08L5.15 10.31L5.06 10.48zM2.57 9.48L2.87 9.15L3.12 9.21L3.46 9.37L3.14 9.64L2.79 9.65L2.57 9.48zM5.62 12.36L5.56 12.44L5.47 12.44L5.31 12.43L5.23 12.39L5.09 12.34L4.96 12.25L5.01 12.18L4.98 12.05L5.02 11.96L5.13 11.92L5.27 12.01L5.42 12.02L5.47 12.07L5.57 12.12L5.53 12.22L5.62 12.36zM3.45 11.24L3.67 11.17L3.82 11.44L3.89 11.83L3.74 12.01L3.43 11.95L3.36 11.74L3.31 11.46L3.45 11.24zM1.58 10.91L1.57 10.75L1.56 10.61L1.57 10.5L1.7 10.27L1.79 10.35L1.88 10.43L1.89 10.56L1.79 10.72L1.76 10.84L1.58 10.91zM7.02 12.82L7.03 12.93L6.93 13.14L6.7 13.12L6.52 13.14L6.41 13.09L6.22 13.01L6.28 12.78L6.5 12.67L6.59 12.64L6.91 12.66L7.02 12.76L7.02 12.82zM4.52 13.81L4.47 13.82L4.4 13.79L4.31 13.79L4.22 13.75L4.11 13.66L4.13 13.52L4.01 13.43L3.98 13.3L3.98 13.19L4.11 13.25L4.16 13.23L4.19 13.14L4.31 13.28L4.37 13.22L4.52 13.38L4.58 13.48L4.53 13.55L4.57 13.68L4.57 13.78L4.52 13.81zM2.87 12.7L2.86 12.99L2.58 13.26L2.26 13.32L1.91 13.31L1.81 13.11L1.95 12.88L2.26 12.65L2.7 12.68L2.87 12.7zM1.23 12.15L0.96 12.25L0.83 12.25L0.58 12.04L0.81 11.99L1.06 12.03L1.23 12.15zM5.33 14.87L5.42 14.69L5.71 14.34L6.05 14.21L6.1 14.41L5.92 14.66L5.56 14.9L5.33 14.87zM3.19 14.67L3.32 14.65L3.33 14.76L3.41 14.87L3.46 14.95L3.41 15.05L3.27 15.1L3.21 15.17L3.11 15.16L3.07 15.04L2.97 14.92L2.97 14.81L3.04 14.72L3.06 14.63L3.19 14.67zM1.23 14.62L1.17 14.54L1.08 14.3L1.2 14.25L1.29 14.15L1.52 14.07L1.64 14.16L1.79 14.42L1.67 14.54L1.49 14.63L1.43 14.68L1.23 14.62z" fill="#ffffff"/></svg>';
  var SALT_RX = /\uD83E\uDDC2\uFE0F?/g;
  function get(cos, kind) { var v = cos && cos[kind]; return v && v.length && v[0] ? v : null; }
  function esc(s) { return String(s).replace(/[&<>"']/g, function (c) { return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]; }); }

  // ---- styles ------------------------------------------------------------------------------------------------------
  var CSS = [
    // name effects: a static look sets text-shadow !important; an animated one sets its animation !important (an
    // animation outranks the page's own name glow and inline colour, an !important text-shadow would freeze it)
    '.cn-ember{color:#ffb36b!important;animation:cnEmber 2.2s ease-in-out infinite!important}',
    '@keyframes cnEmber{0%,100%{text-shadow:0 1px 1px rgba(0,0,0,.85),0 0 3px #ff7a2a,0 0 8px rgba(255,90,20,.5)}50%{text-shadow:0 1px 1px rgba(0,0,0,.85),0 0 5px #ffb040,0 0 12px rgba(255,120,30,.75)}}',
    '.cn-frost{color:#d8f2ff!important;animation:none!important;text-shadow:0 1px 1px rgba(0,0,0,.85),0 0 3px #8fd3ff,0 0 9px rgba(120,190,255,.6),0 1px 0 #3a6a8a!important}',
    '.cn-verdant{color:#b9f0a0!important;animation:none!important;text-shadow:0 0 4px rgba(90,200,90,.75),0 1px 0 #1e3a14!important}',
    '.cn-gold{color:#ffe08a!important;animation:cnGold 2.6s ease-in-out infinite!important}',
    '@keyframes cnGold{0%,100%{text-shadow:0 1px 1px rgba(0, 0, 0, 0.9), 0 0 2px rgba(0, 0, 0, 0.75),0 1px 0 #6a4a10,0 0 6px rgba(255,200,80,.35)}50%{text-shadow:0 1px 1px rgba(0, 0, 0, 0.9), 0 0 2px rgba(0, 0, 0, 0.75),0 1px 0 #6a4a10,0 0 12px rgba(255,215,100,.8)}}',
    '.cn-shadow{color:#c4bfd4!important;animation:cnShadow 3.4s ease-in-out infinite!important}',
    '@keyframes cnShadow{0%,100%{opacity:1;text-shadow:0 0 4px #000,0 0 10px #2a1a3a}50%{opacity:.55;text-shadow:0 0 8px #000,0 0 16px #3a2050}}',
    '.cn-dwemer{color:#f0c070!important;animation:cnDwemer 1.6s ease-in-out infinite!important}',
    '@keyframes cnDwemer{0%,100%{text-shadow:0 1px 0 #3a2408,0 0 3px rgba(255,170,60,.4)}50%{text-shadow:0 1px 0 #3a2408,0 0 9px rgba(255,190,80,.9),0 0 2px #5fd8f0}}',
    '.cn-aurora{animation:cnAurora 6s linear infinite!important;text-shadow:0 1px 1px rgba(0,0,0,.9),0 0 2px rgba(0,0,0,.7),0 0 6px rgba(120,255,200,.45)!important}',
    '@keyframes cnAurora{0%,100%{color:#7dffc8}25%{color:#5fd8f0}50%{color:#b48cff}75%{color:#8cffa0}}',
    '.cn-bloodmoon{color:#ff6a5a!important;animation:cnBlood 3s ease-in-out infinite!important}',
    '@keyframes cnBlood{0%,100%{text-shadow:0 0 3px #a01010,0 0 8px rgba(200,20,20,.5)}50%{text-shadow:0 0 5px #ff2a2a,0 0 14px rgba(255,40,40,.7)}}',
    '.cn-ghost{color:rgba(225,242,255,.9)!important;animation:none!important;text-shadow:0 1px 1px rgba(0,0,0,.9),0 0 2px rgba(0,0,0,.7),0 0 6px rgba(200,230,255,.85),0 0 14px rgba(160,210,255,.4)!important}',
    '.cn-madness{animation:cnMad 2.4s linear infinite!important;text-shadow:0 1px 1px rgba(0,0,0,.9),0 0 2px rgba(0,0,0,.7),0 0 4px rgba(255,255,255,.35)!important}',
    '@keyframes cnMad{0%,100%{color:#ff6a6a}16%{color:#ffd34a}33%{color:#7dff7a}50%{color:#5fd8f0}66%{color:#8a8aff}83%{color:#ff7ae0}}',
    '.cn-thuum{display:inline-block;color:#dff4ff!important;animation:cnThuum 2.8s ease-in-out infinite!important}',
    '@keyframes cnThuum{0%,80%,100%{transform:translate(0,0);text-shadow:0 1px 1px rgba(0,0,0,.85),0 0 4px #9fd3ff,0 0 10px rgba(110,180,255,.5)}84%{transform:translate(-1px,0)}88%{transform:translate(1px,0);text-shadow:0 1px 1px rgba(0,0,0,.85),0 0 8px #bfe6ff,0 0 18px rgba(140,200,255,.9)}92%{transform:translate(-1px,0)}96%{transform:translate(1px,0)}}',
    '.cn-faction{color:var(--cn1,#c9a35a)!important;animation:none!important;text-shadow:0 0 5px var(--cn1,#c9a35a),1px 1px 0 var(--cn2,#000)!important}',
    // chat effects, on the text of a message
    '.cc-parchment,.cc-frost,.cc-ember,.cc-nordic,.cc-dwemer,.cc-starfall,.cc-daedric,.cc-void{padding:0 .32em;border-radius:3px;-webkit-box-decoration-break:clone;box-decoration-break:clone}',
    '.cc-parchment{background:linear-gradient(180deg,rgba(236,214,166,.22),rgba(196,160,100,.15));box-shadow:inset 0 0 0 1px rgba(214,180,120,.28)}',
    '.cc-frost{background:linear-gradient(90deg,rgba(150,210,255,.18),rgba(220,245,255,.06));box-shadow:inset 0 -1px 0 rgba(200,235,255,.5);text-shadow:0 0 6px rgba(150,215,255,.6)}',
    '.cc-ember{background:linear-gradient(0deg,rgba(255,110,40,.22),rgba(255,110,40,0) 85%);text-shadow:0 0 5px rgba(255,130,50,.55)}',
    '.cc-nordic{border-radius:0;border-left:3px double #b8a06a;border-right:3px double #b8a06a;background:rgba(80,60,30,.2)}',
    '.cc-dwemer{background:linear-gradient(180deg,rgba(217,164,65,.26),rgba(110,76,22,.22));box-shadow:inset 0 0 0 1px rgba(217,164,65,.5)}',
    '.cc-starfall{background:radial-gradient(circle,rgba(255,255,255,.75) 0,rgba(255,255,255,.75) 1px,rgba(255,255,255,0) 1.6px) 0 0/15px 13px,radial-gradient(circle,rgba(190,220,255,.55) 0,rgba(190,220,255,.55) 1px,rgba(190,220,255,0) 1.6px) 7px 6px/15px 13px,linear-gradient(90deg,rgba(30,40,90,.4),rgba(60,30,90,.34));animation:ccStar 9s linear infinite}',
    '@keyframes ccStar{from{background-position:0 0,7px 6px,0 0}to{background-position:0 26px,7px 32px,0 0}}',
    '.cc-daedric{background:linear-gradient(90deg,rgba(90,10,10,.5),rgba(40,5,5,.38));color:#ffd8c8!important;box-shadow:inset 0 0 0 1px rgba(200,35,27,.55);text-shadow:0 0 4px rgba(255,60,40,.5)}',
    '.cc-void{background:radial-gradient(ellipse at 50% 50%,rgba(70,20,110,.55),rgba(10,0,20,.6));color:#e6d8ff!important;text-shadow:0 0 6px rgba(170,110,255,.75)}',
    // portraits: the wrapper lets a frame and an adornment reach past the circle; the picture keeps its own circle
    '.cosw{position:relative;display:inline-block;overflow:visible!important;flex:none;vertical-align:middle}',
    '.cosw>img,.cosw>.mono,.cosw>.av,.cosw>span.ini{border-radius:50%}',
    '.cosw.cos-hasfr::after{display:none!important}',
    '.cos-fr,.cos-ad,.cos-ft{position:absolute;pointer-events:none}',
    '.cos-fr{left:-14%;top:-14%;width:128%;height:128%;z-index:4}',
    '.cos-ad{left:-14%;top:-14%;width:128%;height:128%;z-index:5}',
    '.cos-fr svg,.cos-ad svg{display:block;width:100%;height:100%;overflow:visible}',
    '.cos-ft{left:0;top:0;width:100%;height:100%;border-radius:50%;z-index:3}',
    '.cos-fx-spin{transform-origin:50px 50px;animation:cosSpin 24s linear infinite}',
    '.cos-fx-flick{animation:cosFlick 1.3s ease-in-out infinite;transform-origin:50px 50px}',
    '.cos-fx-twinkle{animation:cosTwinkle 2.4s ease-in-out infinite}',
    '@keyframes cosSpin{to{transform:rotate(360deg)}}',
    '@keyframes cosFlick{0%,100%{opacity:.9;transform:scale(1)}50%{opacity:1;transform:scale(1.035)}}',
    '@keyframes cosTwinkle{0%,100%{opacity:.35}50%{opacity:1}}',
    '.cf-sepia>img{filter:sepia(.85) saturate(1.1)}.cf-mono>img{filter:grayscale(1) contrast(1.08)}.cf-frost>img{filter:saturate(.55) brightness(1.05)}',
    '.cf-ember>img{filter:saturate(1.2) brightness(1.04)}.cf-nighteye>img{filter:brightness(1.18) saturate(.6)}.cf-spectral>img{filter:grayscale(.65) brightness(1.15);opacity:.82}',
    '.cf-soulgem>img{filter:saturate(.7)}.cf-witchlight>img{filter:saturate(.6)}',
    // badges and emoji
    '.cbadge{display:inline-block;width:1.05em;height:1.05em;margin:0 .1em 0 .25em;vertical-align:-.16em}',
    '.cbadge svg,.cemo svg{display:block;width:100%;height:100%}',
    '.cemo{display:inline-block;width:1.25em;height:1.25em;vertical-align:-.28em;margin:0 .06em}',
    // shop previews
    '.cosprev{display:grid;place-items:center;width:100%;height:100%}',
    '.cosprev .pn{font-weight:700;font-size:1.35em}',
    '.cosprev .pc{font-size:.95em;line-height:1.6}',
    '.cosprev .pb{width:52px;height:52px}',
    '.cosprev .pe{display:flex;gap:6px;flex-wrap:wrap;justify-content:center}.cosprev .pe .cemo{width:30px;height:30px}',
    '.cosprev .pbg{width:86%;height:74%;border-radius:8px;box-shadow:inset 0 0 0 1px rgba(255,255,255,.12)}'
  ].join('\n');
  function injectCss() {
    if (document.getElementById('occos')) return;
    var st = document.createElement('style');
    st.id = 'occos';
    st.textContent = CSS;
    (document.head || document.documentElement).appendChild(st);
  }

  // ---- frames (a 100 x 100 box over the portrait's 128 %: the portrait is the circle r 39 about the middle) -------------
  function around(n, r, fn) {
    var out = '';
    for (var i = 0; i < n; i++) {
      var a = (i / n) * Math.PI * 2 - Math.PI / 2;
      out += fn(50 + Math.cos(a) * r, 50 + Math.sin(a) * r, a * 180 / Math.PI + 90, i);
    }
    return out;
  }
  function f1(n) { return Math.round(n * 10) / 10; }
  function ringBase(c1, c2, w) {
    var g = nid('cg');
    return '<defs><linearGradient id="' + g + '" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="' + c1 + '"/><stop offset="1" stop-color="' + c2 + '"/></linearGradient></defs>' +
      '<circle cx="50" cy="50" r="41.5" fill="none" stroke="url(#' + g + ')" stroke-width="' + (w || 5) + '"/>' +
      '<circle cx="50" cy="50" r="39.2" fill="none" stroke="' + c2 + '" stroke-opacity=".7" stroke-width=".8"/>';
  }
  var FRAMES = {
    ring: function (c1, c2) { return ringBase(c1, c2, 5) + '<circle cx="50" cy="50" r="44.2" fill="none" stroke="' + c1 + '" stroke-opacity=".55" stroke-width=".8"/>'; },
    gear: function (c1, c2) {
      return '<g class="cos-fx-spin">' + around(16, 44.5, function (x, y, d) { return '<rect x="' + f1(x - 2.6) + '" y="' + f1(y - 3.2) + '" width="5.2" height="6.4" rx="1" fill="' + c1 + '" stroke="' + c2 + '" stroke-width=".7" transform="rotate(' + f1(d) + ' ' + f1(x) + ' ' + f1(y) + ')"/>'; }) + '</g>' +
        ringBase(c1, c2, 5.5) + around(8, 41.5, function (x, y) { return '<circle cx="' + f1(x) + '" cy="' + f1(y) + '" r="1.1" fill="' + c2 + '"/>'; });
    },
    bones: function (c1, c2) {
      return around(14, 43.5, function (x, y, d) { return '<ellipse cx="' + f1(x) + '" cy="' + f1(y) + '" rx="2.2" ry="5.6" fill="' + c1 + '" stroke="' + c2 + '" stroke-width=".8" transform="rotate(' + f1(d) + ' ' + f1(x) + ' ' + f1(y) + ')"/>'; }) +
        ringBase(c1, c2, 3.5);
    },
    spikes: function (c1, c2) {
      return around(12, 44, function (x, y, d) { return '<path d="M' + f1(x - 3) + ' ' + f1(y + 3) + 'L' + f1(x) + ' ' + f1(y - 6) + 'L' + f1(x + 3) + ' ' + f1(y + 3) + 'z" fill="' + c1 + '" stroke="' + c2 + '" stroke-width=".9" transform="rotate(' + f1(d) + ' ' + f1(x) + ' ' + f1(y) + ')"/>'; }) +
        ringBase(c1, c2, 5) + '<circle cx="50" cy="50" r="41.5" fill="none" stroke="' + c2 + '" stroke-opacity=".8" stroke-width="1.2" stroke-dasharray="3 5"/>';
    },
    runes: function (c1, c2) {
      return ringBase(c1, c2, 7) + around(12, 41.5, function (x, y, d, i) {
        var k = ['M-1.6 -2.2L0 2.2L1.6 -2.2', 'M-1.8 -2L1.8 -2M0 -2L0 2.2', 'M-1.6 2L0 -2.2L1.6 2M-1 0.6L1 0.6', 'M-1.8 -2.2L-1.8 2.2M-1.8 0L1.8 -2.2M-1.8 0L1.8 2.2'][i % 4];
        return '<path d="' + k + '" fill="none" stroke="' + c2 + '" stroke-width="1" stroke-linecap="round" transform="translate(' + f1(x) + ' ' + f1(y) + ') rotate(' + f1(d) + ')"/>';
      });
    },
    flames: function (c1, c2) {
      return '<g class="cos-fx-flick">' + around(18, 44.5, function (x, y, d, i) { var h = i % 2 ? 6 : 8.5; return '<path d="M' + f1(x - 2.4) + ' ' + f1(y + 2) + 'Q' + f1(x - 2.2) + ' ' + f1(y - h * 0.6) + ' ' + f1(x) + ' ' + f1(y - h) + 'Q' + f1(x + 2.2) + ' ' + f1(y - h * 0.6) + ' ' + f1(x + 2.4) + ' ' + f1(y + 2) + 'z" fill="' + (i % 2 ? c1 : c2) + '" fill-opacity=".9" transform="rotate(' + f1(d) + ' ' + f1(x) + ' ' + f1(y) + ')"/>'; }) + '</g>' +
        ringBase(c1, c2, 4.5);
    },
    stars: function (c1, c2) {
      return ringBase(c1, c2, 3.5) + around(10, 45, function (x, y, d, i) {
        return '<path class="cos-fx-twinkle" style="animation-delay:' + (i * 0.24).toFixed(2) + 's" d="M' + f1(x) + ' ' + f1(y - 3.4) + 'L' + f1(x + 0.9) + ' ' + f1(y - 0.9) + 'L' + f1(x + 3.4) + ' ' + f1(y) + 'L' + f1(x + 0.9) + ' ' + f1(y + 0.9) + 'L' + f1(x) + ' ' + f1(y + 3.4) + 'L' + f1(x - 0.9) + ' ' + f1(y + 0.9) + 'L' + f1(x - 3.4) + ' ' + f1(y) + 'L' + f1(x - 0.9) + ' ' + f1(y - 0.9) + 'z" fill="' + (i % 2 ? c1 : '#ffffff') + '"/>';
      });
    },
    hearts: function (c1, c2) {
      return ringBase(c1, c2, 4) + around(8, 43.5, function (x, y) { return '<path d="M' + f1(x) + ' ' + f1(y + 2.6) + 'C' + f1(x - 4.4) + ' ' + f1(y - 0.6) + ' ' + f1(x - 2.2) + ' ' + f1(y - 3.8) + ' ' + f1(x) + ' ' + f1(y - 1.6) + 'C' + f1(x + 2.2) + ' ' + f1(y - 3.8) + ' ' + f1(x + 4.4) + ' ' + f1(y - 0.6) + ' ' + f1(x) + ' ' + f1(y + 2.6) + 'z" fill="' + c1 + '" stroke="' + c2 + '" stroke-width=".6"/>'; });
    },
    wreath: function (c1, c2) {
      return around(26, 42.5, function (x, y, d, i) { return '<ellipse cx="' + f1(x) + '" cy="' + f1(y) + '" rx="1.6" ry="4.2" fill="' + (i % 2 ? c1 : c2) + '" transform="rotate(' + f1(d + (i % 2 ? 35 : -35)) + ' ' + f1(x) + ' ' + f1(y) + ')"/>'; }) +
        around(5, 44.5, function (x, y) { return '<circle cx="' + f1(x) + '" cy="' + f1(y) + '" r="2.3" fill="#c8322a" stroke="#5a1010" stroke-width=".5"/>'; });
    },
    holly: function (c1, c2) {
      return around(14, 43, function (x, y, d) { return '<path d="M' + f1(x) + ' ' + f1(y - 5) + 'q2.4 1.4 1.4 2.8q1.6 .8 1 2.4q-1.4 -.2 -2.4 1.4q-1 -1.6 -2.4 -1.4q-.6 -1.6 1 -2.4q-1 -1.4 1.4 -2.8z" fill="' + c1 + '" stroke="#103a18" stroke-width=".4" transform="rotate(' + f1(d) + ' ' + f1(x) + ' ' + f1(y) + ')"/>'; }) +
        around(7, 44.5, function (x, y) { return '<circle cx="' + f1(x) + '" cy="' + f1(y) + '" r="1.7" fill="' + c2 + '"/>'; });
    }
  };

  // ---- adornments (the same box; the head's crown is near y 12, its sides near x 14 and 86) ---------------------------
  function ear(x, y, tilt, h, c1, c2, tip) {
    return '<g transform="translate(' + x + ' ' + y + ') rotate(' + tilt + ')"><path d="M-11 5L0 -' + h + 'L11 5z" fill="' + c1 + '" stroke="rgba(0,0,0,.45)" stroke-width=".8" stroke-linejoin="round"/>' +
      '<path d="M-6 4L0 -' + (h - 7) + 'L6 4z" fill="' + c2 + '"/>' + (tip ? '<path d="M-2.6 -' + (h - 4.5) + 'L0 -' + h + 'L2.6 -' + (h - 4.5) + 'z" fill="' + tip + '"/>' : '') + '</g>';
  }
  function hand(x, y, s, body) {
    s *= 1.45; return '<g transform="translate(' + x + ' ' + y + ') scale(' + s + ')" stroke="rgba(60,35,20,.85)" stroke-width="1.4" stroke-linejoin="round" stroke-linecap="round">' + body + '</g>'; }
  var ADORNS = {
    ears_cat: function (c1, c2) { return ear(28, 22, -24, 21, c1, c2) + ear(72, 22, 24, 21, c1, c2); },
    ears_fox: function (c1, c2) { return ear(27, 21, -18, 27, c1, c2, '#2a1a10') + ear(73, 21, 18, 27, c1, c2, '#2a1a10'); },
    ears_wolf: function (c1, c2) { return ear(27, 20, -14, 24, c1, c2) + ear(73, 20, 14, 24, c1, c2); },
    horns: function (c1, c2) {
      return '<path d="M30 20C22 14 18 5 24 -4C24 4 30 10 37 14z" fill="' + c1 + '" stroke="' + c2 + '" stroke-width="1.2"/><path d="M70 20C78 14 82 5 76 -4C76 4 70 10 63 14z" fill="' + c1 + '" stroke="' + c2 + '" stroke-width="1.2"/>' +
        '<path d="M26 8l4 2M23 2l4 1M74 8l-4 2M77 2l-4 1" stroke="' + c2 + '" stroke-width="1"/>';
    },
    antlers: function (c1, c2) {
      var side = function (m) { return '<g transform="translate(50 0) scale(' + m + ' 1) translate(-50 0)" fill="none" stroke="' + c1 + '" stroke-width="2.6" stroke-linecap="round"><path d="M36 17C30 10 28 2 22 -6M30 8L20 6M27 2L30 -8M24 -2L14 -6"/><path d="M36 17C30 10 28 2 22 -6M30 8L20 6M27 2L30 -8M24 -2L14 -6" stroke="' + c2 + '" stroke-width="1" stroke-opacity=".6"/></g>'; };
      return side(1) + side(-1);
    },
    halo: function (c1, c2) {
      return '<ellipse cx="50" cy="4" rx="21" ry="5.2" fill="none" stroke="' + c2 + '" stroke-width="3.4" stroke-opacity=".55"/><ellipse cx="50" cy="4" rx="21" ry="5.2" fill="none" stroke="' + c1 + '" stroke-width="1.8"/>' +
        '<ellipse class="cos-fx-twinkle" cx="50" cy="4" rx="24" ry="7" fill="none" stroke="' + c1 + '" stroke-opacity=".35" stroke-width="1"/>';
    },
    crown: function (c1, c2) {
      return '<path d="M30 18L32 4L40 11L50 0L60 11L68 4L70 18z" fill="' + c1 + '" stroke="' + c2 + '" stroke-width="1.2" stroke-linejoin="round"/><rect x="30" y="15" width="40" height="5" rx="1.5" fill="' + c2 + '"/>' +
        '<circle cx="50" cy="8.5" r="2.4" fill="#d8352a"/><circle cx="38" cy="16.6" r="1.3" fill="#5fd8f0"/><circle cx="62" cy="16.6" r="1.3" fill="#5fd8f0"/><circle cx="50" cy="16.6" r="1.4" fill="#7dff8a"/>';
    },
    hood: function (c1, c2) {
      return '<path d="M12 86C6 50 18 14 50 8C82 14 94 50 88 86L80 84C84 50 74 22 50 18C26 22 16 50 20 84z" fill="' + c1 + '" stroke="' + c2 + '" stroke-width="1.2"/>' +
        '<path d="M50 8C40 9 30 14 24 22" fill="none" stroke="rgba(255,255,255,.12)" stroke-width="1.5"/>';
    },
    flowers: function (c1, c2) {
      var out = '';
      for (var i = 0; i < 7; i++) {
        var a = Math.PI * (1.15 + i * 0.7 / 6), x = 50 + Math.cos(a) * 36, y = 50 + Math.sin(a) * 36 + 2;
        var c = i % 2 ? c1 : c2;
        out += '<g transform="translate(' + f1(x) + ' ' + f1(y) + ')">' + [0, 72, 144, 216, 288].map(function (r) { return '<ellipse cx="0" cy="-2.6" rx="1.9" ry="2.8" fill="' + c + '" transform="rotate(' + r + ')"/>'; }).join('') + '<circle r="1.4" fill="#fff3b0"/></g>';
      }
      return '<path d="M18 30Q50 4 82 30" fill="none" stroke="#3a7a3a" stroke-width="1.6"/>' + out;
    },
    hat: function (c1, c2) {
      return '<path d="M40 14L56 -16Q60 -20 62 -14L64 12z" fill="' + c1 + '" stroke="#0a0610" stroke-width="1"/><ellipse cx="51" cy="15" rx="29" ry="5.5" fill="' + c1 + '" stroke="#0a0610" stroke-width="1"/>' +
        '<path d="M42 11L63 9" stroke="' + c2 + '" stroke-width="3"/><rect x="50" y="7.6" width="5" height="4.4" fill="none" stroke="#e0c050" stroke-width="1"/>';
    },
    gesture_thumb: function (c1) { return hand(78, 80, 1, '<rect x="-8" y="-4" width="15" height="13" rx="4" fill="' + c1 + '"/><path d="M-6 -4Q-7 -14 -2 -15Q1 -15 0 -4z" fill="' + c1 + '"/><path d="M-1 1h8M-1 5h8" fill="none"/>'); },
    gesture_wave: function (c1) { return hand(78, 78, 1, '<path d="M-7 10Q-9 0 -7 -6L-6 -12Q-4 -14 -3 -11L-2 -4L-2 -14Q0 -16 1 -13L1 -4L2 -13Q4 -15 5 -12L5 -3L6 -9Q8 -11 9 -8L8 4Q6 12 -1 13z" fill="' + c1 + '"/><path d="M-12 -10q-3 4 0 8M13 -12q3 4 0 8" fill="none" stroke="#ffffff" stroke-opacity=".8"/>'); },
    gesture_vsign: function (c1) { return hand(78, 80, 1, '<path d="M-7 12Q-9 3 -6 -1L-5 -4L-8 -15Q-7 -18 -4 -16L0 -6L2 -17Q5 -19 6 -16L4 -3Q8 0 7 6Q5 13 -1 13z" fill="' + c1 + '"/>'); },
    gesture_heart: function (c1, c2) { return '<g transform="translate(79 79) scale(1.4)"><path d="M0 9C-14 0 -9 -11 0 -5C9 -11 14 0 0 9z" fill="' + c1 + '" stroke="' + c2 + '" stroke-width="1.3"/><path d="M-5 -4q-3 1 -3 4" fill="none" stroke="#fff" stroke-opacity=".7" stroke-width="1.2"/></g>'; }
  };

  // ---- portrait filters: a CSS filter on the picture (where the web view has them) and a tint over it (always) --------
  var TINTS = {
    sepia: 'rgba(120,80,30,.22)', mono: 'rgba(128,128,128,.14)', frost: 'linear-gradient(180deg,rgba(150,210,255,.34),rgba(200,240,255,.14))',
    ember: 'radial-gradient(circle at 50% 100%,rgba(255,120,30,.38),rgba(255,80,20,.08))', nighteye: 'rgba(60,90,255,.28)',
    spectral: 'rgba(170,230,255,.3)', soulgem: 'radial-gradient(circle,rgba(160,80,255,.18),rgba(110,40,200,.42))', witchlight: 'rgba(80,255,120,.26)'
  };

  // ---- badges and emoji: 16 x 16 drawings ------------------------------------------------------------------------------
  var BADGES = {
    sweetroll: function (c) { return '<ellipse cx="8" cy="10" rx="6.5" ry="4.2" fill="' + c + '"/><path d="M3 9Q8 4 13 9Q8 7 3 9z" fill="#fff6e8"/><path d="M5.5 8.6q2.5 -2 5 0" fill="none" stroke="#a8642a" stroke-width=".8"/>'; },
    arrow: function (c) { return '<path d="M2.5 13.5L12 4" stroke="' + c + '" stroke-width="1.5"/><path d="M13.8 2.2L9.6 3.6L12.4 6.4z" fill="#9aa0a8"/><path d="M2 12l-1 3 3-1zM4 14.6l-2.5 .6M1.4 11.6l.6 -2.4" stroke="#d8352a" stroke-width="1.2"/>'; },
    cheese: function (c) { return '<path d="M1.5 12L14.5 12L14.5 6L1.5 9z" fill="' + c + '"/><path d="M1.5 9L14.5 6L11 4z" fill="#ffe28a"/><circle cx="6" cy="10.6" r=".9" fill="#c99a20"/><circle cx="11" cy="9.4" r="1.1" fill="#c99a20"/>'; },
    mudcrab: function (c) { return '<ellipse cx="8" cy="10" rx="5" ry="3.4" fill="' + c + '"/><path d="M3.2 8L1 4.5L3 3.8L4.4 6.6M12.8 8L15 4.5L13 3.8L11.6 6.6" fill="' + c + '" stroke="#5a2a14" stroke-width=".6"/><circle cx="6.4" cy="8.4" r=".7" fill="#111"/><circle cx="9.6" cy="8.4" r=".7" fill="#111"/><path d="M4 12.6l-1.5 1.6M12 12.6l1.5 1.6M6 13.2l-.8 1.6M10 13.2l.8 1.6" stroke="#5a2a14" stroke-width=".8"/>'; },
    shout: function (c) { return '<circle cx="3.5" cy="8" r="2" fill="' + c + '"/><path d="M7 4.5q2.4 3.5 0 7M10 2.8q3.6 5.2 0 10.4M13 1.4q4.6 6.6 0 13.2" fill="none" stroke="' + c + '" stroke-width="1.4" stroke-linecap="round"/>'; },
    lute: function (c) { return '<ellipse cx="6.5" cy="10.5" rx="4.6" ry="4.2" fill="' + c + '"/><circle cx="6.5" cy="10.5" r="1.3" fill="#3a2410"/><path d="M9.5 7.5L14 2.5" stroke="#6a4420" stroke-width="2"/><path d="M13 1.5l2 2" stroke="#3a2410" stroke-width="1.4"/>'; },
    snowflake: function (c) { return '<g stroke="' + c + '" stroke-width="1.3" stroke-linecap="round"><path d="M8 1.5v13M2.4 4.8l11.2 6.4M2.4 11.2l11.2 -6.4"/><path d="M6.4 2.6L8 4l1.6 -1.4M6.4 13.4L8 12l1.6 1.4" fill="none"/></g>'; },
    sun: function (c) { return '<circle cx="8" cy="8" r="3.4" fill="' + c + '"/><g stroke="' + c + '" stroke-width="1.3" stroke-linecap="round"><path d="M8 1v2M8 13v2M1 8h2M13 8h2M3 3l1.4 1.4M11.6 11.6L13 13M3 13l1.4 -1.4M11.6 4.4L13 3"/></g>'; },
    coin: function (c) { return '<circle cx="8" cy="8" r="6.4" fill="' + c + '" stroke="#8a6a20" stroke-width="1"/><circle cx="8" cy="8" r="4.4" fill="none" stroke="#8a6a20" stroke-width=".7"/><path d="M9.6 6.2Q8 5 6.6 6q-1 1 .6 1.8l1.6 .6q1.6.8.4 1.8Q7.8 11 6.2 9.8" fill="none" stroke="#6a4a10" stroke-width="1"/>'; },
    candle: function (c) { return '<rect x="5.5" y="6.5" width="5" height="8" rx="1" fill="#f3ead2"/><path d="M8 1.2Q10.4 4 8 6Q5.6 4 8 1.2z" fill="' + c + '"/><path d="M8 3.4q.8 1.2 0 2.2q-.8 -1 0 -2.2z" fill="#fff"/>'; }
  };
  var EMOJI = {
    mudcrab: BADGES.mudcrab('#d0703a'),
    skeever: '<ellipse cx="7" cy="10" rx="5" ry="3.2" fill="#8a7f74"/><circle cx="11.8" cy="8.6" r="2.6" fill="#8a7f74"/><circle cx="12.6" cy="8" r=".6" fill="#d8352a"/><circle cx="10.8" cy="6.4" r="1.2" fill="#c9a49a"/><path d="M2.2 10.4Q-1 12 1.4 14.6" fill="none" stroke="#c9a49a" stroke-width=".9"/><path d="M14.4 9.2l1.2 .4" stroke="#c9a49a" stroke-width=".6"/>',
    horker: '<path d="M2 12Q2 4 8 4Q14 4 14 12z" fill="#7a6a5e"/><circle cx="6" cy="7.4" r=".7" fill="#111"/><circle cx="10" cy="7.4" r=".7" fill="#111"/><ellipse cx="8" cy="9.4" rx="2.2" ry="1.4" fill="#5a4a40"/><path d="M6.6 10L6.2 14M9.4 10L9.8 14" stroke="#f3ead2" stroke-width="1.1" stroke-linecap="round"/>',
    chicken: '<ellipse cx="7.4" cy="10" rx="4.6" ry="3.8" fill="#f3ead2"/><circle cx="11" cy="5.6" r="2.4" fill="#f3ead2"/><path d="M13 5.4l2 .6-2 .6z" fill="#e0a020"/><path d="M10.4 3.4q.6 -1.4 1.4 -.4q.8 -.8 1 .4" fill="#d8352a"/><circle cx="11.4" cy="5.2" r=".5" fill="#111"/><path d="M6 13.6v1.6M8.6 13.6v1.6" stroke="#e0a020" stroke-width=".9"/>',
    goat: '<ellipse cx="7" cy="9.6" rx="4.8" ry="3.2" fill="#e2dccd"/><path d="M10.6 7.6L13.8 6.4L14.8 9.6L12 10.4z" fill="#e2dccd"/><path d="M12.4 6.6Q11.6 3 13.8 2.4M13.4 6.4Q13.6 3.4 15.4 3.2" fill="none" stroke="#8a7a5a" stroke-width=".9"/><path d="M13.8 10l.2 1.8" stroke="#c9c2b0" stroke-width=".8"/><path d="M4 12.4v2.4M9 12.4v2.4" stroke="#8a7a5a" stroke-width="1"/>',
    slaughterfish: '<path d="M1.5 8Q6 2.6 11.5 8Q6 13.4 1.5 8z" fill="#5a7a6a"/><path d="M11.5 8L15 4.6L14.2 8L15 11.4z" fill="#3a5a4a"/><circle cx="4.6" cy="7.2" r=".7" fill="#ffd34a"/><path d="M2.4 8.6l.6 .8l.6 -.8l.6 .8l.6 -.8" fill="none" stroke="#fff" stroke-width=".6"/>'
  };
  var PACKS = { critters: ['mudcrab', 'skeever', 'horker', 'chicken', 'goat', 'slaughterfish'] };
  function svg16(body) { return '<svg viewBox="0 0 16 16" aria-hidden="true">' + body + '</svg>'; }
  // The shop's stand-in portrait when the player has none yet: a figure's head and shoulders, as an <img> so a tint's
  // CSS filter reaches it as it reaches a real portrait.
  var SILHOUETTE = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 96"><defs><radialGradient id="b" cx=".5" cy=".35" r=".7"><stop offset="0" stop-color="#5a4a6e"/><stop offset="1" stop-color="#241c30"/></radialGradient><linearGradient id="f" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#d9b48a"/><stop offset="1" stop-color="#a87e58"/></linearGradient></defs><rect width="96" height="96" fill="url(#b)"/><path d="M14 96C16 74 30 64 48 64C66 64 80 74 82 96z" fill="#6a4a30"/><path d="M38 58h20v10c-3 4-17 4-20 0z" fill="#b48a62"/><ellipse cx="48" cy="40" rx="17" ry="20" fill="url(#f)"/><path d="M30 38C29 22 38 16 48 16C60 16 68 23 66 40C63 30 58 26 48 26C40 26 34 30 30 38z" fill="#5a3a24"/><circle cx="41.5" cy="42" r="1.8" fill="#2a1a10"/><circle cx="54.5" cy="42" r="1.8" fill="#2a1a10"/><path d="M43 51q5 3 10 0" fill="none" stroke="#7a4a30" stroke-width="1.6" stroke-linecap="round"/></svg>');

  // ---- backgrounds ----------------------------------------------------------------------------------------------------------
  var BGS = {
    snowfall: 'radial-gradient(circle,rgba(255,255,255,.9) 0,rgba(255,255,255,.9) 1.2px,rgba(255,255,255,0) 2.2px) 3px 5px/37px 41px,radial-gradient(circle,rgba(255,255,255,.6) 0,rgba(255,255,255,.6) .8px,rgba(255,255,255,0) 1.6px) 19px 13px/23px 29px,radial-gradient(circle,rgba(220,235,255,.45) 0,rgba(220,235,255,.45) 1.6px,rgba(220,235,255,0) 3px) 31px 2px/71px 53px,linear-gradient(180deg,#1b2a3c,#0e1620)',
    aurora: 'linear-gradient(170deg,rgba(0,0,0,0) 30%,rgba(60,255,170,.28) 45%,rgba(0,0,0,0) 60%),linear-gradient(150deg,rgba(0,0,0,0) 40%,rgba(150,90,255,.26) 58%,rgba(0,0,0,0) 72%),linear-gradient(180deg,#07121e,#0b2230 60%,#050a12)',
    ember: 'radial-gradient(ellipse at 50% 120%,rgba(255,120,30,.75),rgba(160,40,10,.35) 45%,rgba(0,0,0,0) 70%),radial-gradient(circle,rgba(255,190,90,.9) 0,rgba(255,190,90,.9) 1px,rgba(255,190,90,0) 2px) 4px 8px/31px 37px,#140a06',
    dwemer: 'radial-gradient(circle at 20% 80%,rgba(80,200,255,.35),rgba(0,0,0,0) 30%),radial-gradient(circle at 75% 70%,rgba(90,140,255,.3),rgba(0,0,0,0) 28%),radial-gradient(circle at 55% 20%,rgba(120,255,230,.18),rgba(0,0,0,0) 35%),linear-gradient(180deg,#05080f,#0a1420)',
    sovngarde: 'radial-gradient(ellipse at 50% 30%,rgba(255,236,170,.55),rgba(0,0,0,0) 60%),linear-gradient(180deg,rgba(255,255,255,0) 60%,rgba(255,240,210,.35)),linear-gradient(180deg,#5a4a2a,#2a2214)',
    apocrypha: 'radial-gradient(circle at 30% 40%,rgba(80,255,140,.18),rgba(0,0,0,0) 25%),radial-gradient(circle at 70% 60%,rgba(80,255,140,.14),rgba(0,0,0,0) 22%),repeating-linear-gradient(135deg,rgba(255,255,255,.03) 0,rgba(255,255,255,.03) 2px,rgba(0,0,0,0) 2px,rgba(0,0,0,0) 9px),linear-gradient(180deg,#0a120c,#020604)',
    fireworks: 'radial-gradient(circle at 25% 30%,rgba(255,90,90,.55),rgba(0,0,0,0) 18%),radial-gradient(circle at 70% 25%,rgba(255,220,90,.55),rgba(0,0,0,0) 16%),radial-gradient(circle at 55% 65%,rgba(110,200,255,.45),rgba(0,0,0,0) 18%),linear-gradient(180deg,#0a0c24,#05060e)'
  };

  // ---- the pieces ---------------------------------------------------------------------------------------------------------
  function overlays(cos) {
    var fr = get(cos, 'frame'), ad = get(cos, 'adorn'), ft = get(cos, 'filter'), out = '';
    if (ft && TINTS[ft[0]]) out += '<span class="cos-ft" style="background:' + TINTS[ft[0]] + '"></span>';
    if (fr && FRAMES[fr[0]]) out += '<span class="cos-fr"><svg viewBox="0 0 100 100" aria-hidden="true">' + FRAMES[fr[0]](col(fr[1], '#c9a35a'), col(fr[2], '#5a4428')) + '</svg></span>';
    if (ad && ADORNS[ad[0]]) out += '<span class="cos-ad"><svg viewBox="0 0 100 100" aria-hidden="true">' + ADORNS[ad[0]](col(ad[1], '#c9965a'), col(ad[2], '#f2c9a0')) + '</svg></span>';
    return out;
  }
  function avatarClass(cos) {
    var fr = get(cos, 'frame'), ft = get(cos, 'filter'), cls = '';
    if (fr && FRAMES[fr[0]]) cls += ' cos-hasfr';
    if (ft && TINTS[ft[0]]) cls += ' cf-' + ft[0];
    return cls;
  }
  var O = {
    nameClass: function (cos) { var n = get(cos, 'name'); return n ? 'cn-' + n[0] : ''; },
    nameStyle: function (cos) { var n = get(cos, 'name'); return n && n[0] === 'faction' ? '--cn1:' + col(n[1], '#c9a35a') + ';--cn2:' + col(n[2], '#000') : ''; },
    name: function (el, cos) {
      if (!el) return;
      el.className = el.className.replace(/\s*\bcn-[a-z]+\b/g, '');
      var c = O.nameClass(cos);
      if (c) el.className += ' ' + c;
      var st = O.nameStyle(cos);
      if (st) { var n = get(cos, 'name'); el.style.setProperty('--cn1', col(n[1], '#c9a35a')); el.style.setProperty('--cn2', col(n[2], '#000')); }
    },
    msgClass: function (cos) { var c = get(cos, 'chat'); return c ? 'cc-' + c[0] : ''; },
    msg: function (el, cos) {
      if (!el) return;
      el.className = el.className.replace(/\s*\bcc-[a-z]+\b/g, '');
      var c = O.msgClass(cos);
      if (c) el.className += ' ' + c;
    },
    has: function (cos) { return !!(get(cos, 'frame') || get(cos, 'adorn') || get(cos, 'filter')); },
    avatar: function (av, cos) {
      if (!av || !O.has(cos)) return av;
      av.className += ' cosw' + avatarClass(cos);
      av.insertAdjacentHTML('beforeend', overlays(cos));
      return av;
    },
    wrap: function (html, cos, size) {
      if (!O.has(cos)) return html;
      return '<span class="cosw' + avatarClass(cos) + '" style="width:' + size + 'px;height:' + size + 'px">' + html + overlays(cos) + '</span>';
    },
    badgeHtml: function (cos) {
      var b = get(cos, 'badge');
      if (!b || !BADGES[b[0]]) return '';
      return '<span class="cbadge" title="' + esc(b[3] || '') + '">' + svg16(BADGES[b[0]](col(b[1], '#c9a35a'))) + '</span>';
    },
    emojiArt: function (e) { return String(e).replace('\uFE0F', '') === '\uD83E\uDDC2' ? SALT : ''; },
    artHtml: function (html) { return String(html).replace(SALT_RX, '<span class="oemo">' + SALT + '</span>'); },
    emojiHtml: function (html, cos) {
      var p = get(cos, 'emoji'), list = p && PACKS[p[0]];
      if (!list) return html;
      return String(html).replace(/:([a-z]+):/g, function (all, k) { return list.indexOf(k) >= 0 ? '<span class="cemo" title=":' + k + ':">' + svg16(EMOJI[k]) + '</span>' : all; });
    },
    emojify: function (el, cos) {
      var p = get(cos, 'emoji'), list = p && PACKS[p[0]];
      if (!el || !list) return;
      var walk = document.createTreeWalker(el, 4, null, false), nodes = [], n;
      while ((n = walk.nextNode())) if (/:[a-z]+:/.test(n.nodeValue)) nodes.push(n);
      nodes.forEach(function (t) {
        var parts = t.nodeValue.split(/(:[a-z]+:)/), frag = document.createDocumentFragment();
        parts.forEach(function (s) {
          var k = /^:([a-z]+):$/.exec(s);
          if (k && list.indexOf(k[1]) >= 0) {
            var e = document.createElement('span');
            e.className = 'cemo';
            e.title = s;
            e.innerHTML = svg16(EMOJI[k[1]]);
            frag.appendChild(e);
          } else if (s) frag.appendChild(document.createTextNode(s));
        });
        t.parentNode.replaceChild(frag, t);
      });
    },
    bgCss: function (cos) { var b = get(cos, 'bg'); return b && BGS[b[0]] ? BGS[b[0]] : ''; },
    // A ware for the shop's card: item {kind, style, colors, name}; opts {name (the player's), avatar (an <img> or
    // initials html at 96 px)}.
    preview: function (item, opts) {
      opts = opts || {};
      var c = item.colors || [], cos = {};
      cos[item.kind] = [item.style, c[0] || '', c[1] || '', item.name];
      var k = item.kind, body = '';
      if (k === 'name') body = '<span class="pn ' + O.nameClass(cos) + '" style="' + O.nameStyle(cos) + '">' + esc(opts.name || 'Your name') + '</span>';
      else if (k === 'chat') body = '<span class="pc"><span class="' + O.msgClass(cos) + '">Well met, traveller!</span></span>';
      else if (k === 'frame' || k === 'adorn' || k === 'filter') body = O.wrap(opts.avatar || '<img class="av" src="' + SILHOUETTE + '" alt="" style="width:96px;height:96px;border-radius:50%;display:block">', cos, 96);
      else if (k === 'badge') body = '<span class="pb">' + (BADGES[item.style] ? svg16(BADGES[item.style](col(c[0], '#c9a35a'))) : '') + '</span>';
      else if (k === 'emoji') body = '<span class="pe">' + (PACKS[item.style] || []).map(function (e) { return '<span class="cemo" title=":' + e + ':">' + svg16(EMOJI[e]) + '</span>'; }).join('') + '</span>';
      else if (k === 'bg') body = '<span class="pbg" style="background:' + (BGS[item.style] || '#222') + '"></span>';
      return '<span class="cosprev">' + body + '</span>';
    },
    packs: PACKS
  };
  window.OcCos = O;
  if (document.head) injectCss(); else document.addEventListener('DOMContentLoaded', injectCss);
})();
