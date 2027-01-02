// Oculory browser hyperlinks & rich fade-shadow tooltip reference boxes (2.9.5): shared by the chatbox (index.html)
// and Oculory (browser.html); tools/browser/build.py copies this file into both. ES5.
// - Matches http://skyrim.net/..., https://skyrim.net/..., res://skyrim.net/..., bare skyrim.net/..., and
//   http://oculory/(settings|about).
// - Converts URLs into readable inline reference title links (a.oclink) with NO bulky box below the message.
// - Hovering a reference link (or faction badge) pops up its actual rich reference box as a fade-edge shadowed tooltip
//   (with faction emblems + faded HQ scenic backdrops, illustrated business signs, photo/short thumbnails, etc.).
// - Clicking a reference link pins the reference box open until clicking outside (or Esc); clicking inside the box opens
//   the page in Oculory Browser. Wrapping a link in <...> suppresses the tooltip preview while keeping direct click-to-open.
var OcLinks = (function () {
  var openFn = function () {}, askFn = function () {}, badgeIconFn = function () { return ''; };
  var cache = {}, asked = {}, anchorsByNorm = {};
  var pop = null, activeEl = null, activeKey = '', activeUrl = '', activeCustom = null, pinned = false, hideTimer = 0, eventsBound = false;

  function hexRgb(hex) {
    var m = /^#?([0-9a-f]{6})$/i.exec(String(hex || ''));
    if (!m) return '201,168,76';
    var n = parseInt(m[1], 16);
    return ((n >> 16) & 255) + ',' + ((n >> 8) & 255) + ',' + (n & 255);
  }

  var CSS = 'a.oclink{color:#6ec3ff!important;-webkit-text-fill-color:#6ec3ff;text-decoration:none;border-bottom:1px solid rgba(110,195,255,.45);cursor:pointer;pointer-events:auto;word-break:normal;overflow-wrap:break-word;font-weight:600;transition:color 120ms ease,border-color 120ms ease,text-shadow 120ms ease}'
    + 'a.oclink:hover,a.oclink.ocpinned{color:#b4e2ff!important;-webkit-text-fill-color:#b4e2ff;border-bottom-color:#b4e2ff;text-shadow:0 0 10px rgba(110,195,255,.55)}'
    // Unified Fade-Background + Feathered Gradient Border + Deep Multi-Layered Shadow Tooltip Shell
    + '#oclTip{position:fixed;z-index:9600;width:320px;max-width:calc(100vw - 20px);pointer-events:none;opacity:0;transform:translateY(5px) scale(.985);transition:opacity 140ms ease,transform 160ms ease;font:400 12.5px/1.4 var(--font-ui,var(--ui,sans-serif));text-shadow:none}'
    + '#oclTip.on{opacity:1;transform:translateY(0) scale(1);pointer-events:auto}'
    + '.oclt-box{position:relative;border-radius:12px;color:#e8dec8;cursor:pointer;overflow:hidden;isolation:isolate;'
    + 'background:radial-gradient(120% 90% at 15% 0%,rgba(var(--oc-rgb,201,168,76),.16),transparent 58%),linear-gradient(165deg,rgba(22,18,14,.95) 0%,rgba(14,11,9,.91) 62%,rgba(10,8,7,.82) 100%);'
    + 'box-shadow:0 18px 42px rgba(0,0,0,.78),0 6px 18px rgba(0,0,0,.55),0 0 26px rgba(var(--oc-rgb,201,168,76),.14),inset 0 1px 0 rgba(255,240,205,.10)}'
    + '.oclt-box::before{content:"";position:absolute;inset:0;border-radius:inherit;padding:1.2px;pointer-events:none;z-index:5;'
    + 'background:linear-gradient(148deg,rgba(var(--oc-rgb,201,168,76),.65) 0%,rgba(var(--oc-rgb,201,168,76),.24) 38%,rgba(255,242,210,.08) 70%,rgba(var(--oc-rgb,201,168,76),.02) 100%);'
    + '-webkit-mask:linear-gradient(#fff 0 0) content-box,linear-gradient(#fff 0 0);-webkit-mask-composite:xor;mask-composite:exclude}'
    + '.oclt-box::after{content:"";position:absolute;left:10%;right:10%;top:0;height:1px;pointer-events:none;z-index:6;'
    + 'background:linear-gradient(90deg,transparent,rgba(var(--oc-rgb,201,168,76),.88) 35%,rgba(255,245,220,.55) 50%,rgba(var(--oc-rgb,201,168,76),.22) 78%,transparent)}'
    + '.oclt-box:hover{box-shadow:0 20px 46px rgba(0,0,0,.84),0 6px 18px rgba(0,0,0,.6),0 0 32px rgba(var(--oc-rgb,201,168,76),.22),inset 0 1px 0 rgba(255,244,216,.16)}'
    + '.oclt-ban{position:relative;height:68px;overflow:hidden;background:#14100c}'
    + '.oclt-ban.sm{height:48px}'
    + '.oclt-ban svg{position:absolute;inset:0;width:100%;height:100%;display:block;opacity:.82}'
    + '.oclt-bfade{position:absolute;inset:0;background:linear-gradient(180deg,rgba(14,11,9,.12) 0%,rgba(14,11,9,.52) 60%,rgba(14,11,9,.97) 100%),linear-gradient(90deg,rgba(14,11,9,.52) 0%,transparent 45%,rgba(14,11,9,.42) 100%)}'
    + '.oclt-btop{position:absolute;top:7px;left:10px;right:10px;display:flex;align-items:center;justify-content:space-between;gap:6px;z-index:2}'
    + '.oclt-pill{padding:2px 8px;border-radius:99px;font-size:10px;font-weight:700;letter-spacing:.05em;text-transform:uppercase;background:rgba(8,7,5,.62);color:var(--oc-lc,#f5dc9c);border:1px solid rgba(var(--oc-rgb,201,168,76),.38);white-space:nowrap}'
    + '.oclt-pill.rec{background:rgba(20,90,55,.45);color:#7cf0a8;border-color:rgba(98,226,148,.42)}'
    + '.oclt-body{position:relative;z-index:2;padding:10px 12px 11px}'
    + '.oclt-body.over{margin-top:-24px;padding-top:0}'
    + '.oclt-head{display:flex;align-items:flex-end;gap:10px}'
    + '.oclt-emb{position:relative;width:42px;height:42px;border-radius:10px;flex:none;display:flex;align-items:center;justify-content:center;'
    + 'background:radial-gradient(circle at 35% 25%,rgba(var(--oc-rgb,201,168,76),.34),rgba(14,11,9,.94) 78%);'
    + 'box-shadow:0 6px 16px rgba(0,0,0,.68),0 0 18px rgba(var(--oc-rgb,201,168,76),.30),inset 0 0 0 1px rgba(var(--oc-rgb,201,168,76),.52)}'
    + '.oclt-emb svg{width:26px;height:26px;display:block}'
    + '.oclt-row{display:flex;align-items:stretch;gap:11px;padding:11px 12px}'
    + '.oclt-col{flex:1 1 auto;min-width:0;display:flex;flex-direction:column;gap:2px}'
    + '.oclt-s{font-size:10px;font-weight:700;letter-spacing:.05em;text-transform:uppercase;color:var(--oc-lc,#6ec3ff);white-space:nowrap;overflow:hidden;text-overflow:ellipsis}'
    + '.oclt-t{font-size:14px;font-weight:700;color:#fff6e2;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}'
    + '.oclt-sub{font-size:11.5px;color:#d6c49a;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;margin-top:1px}'
    + '.oclt-d{font-size:12px;color:#cfc1a4;margin-top:6px;line-height:1.38;display:-webkit-box;-webkit-line-clamp:3;-webkit-box-orient:vertical;overflow:hidden}'
    + '.oclt-foot{margin-top:8px;padding-top:7px;border-top:1px solid rgba(255,235,195,.09);display:flex;align-items:center;justify-content:space-between;gap:8px;font-size:11px;color:#b2a284}'
    + '.oclt-foot span:first-child{min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}'
    + '.oclt-go{color:var(--oc-lc,#f5d580);font-weight:700;flex:none}'
    + '.oclt-grid{display:grid;grid-template-columns:1fr 1fr;gap:6px;margin-top:8px}'
    + '.oclt-cell{background:linear-gradient(180deg,rgba(255,240,208,.06),rgba(255,240,208,.02));border:1px solid rgba(255,232,185,.08);border-radius:7px;padding:5px 7px;min-width:0}'
    + '.oclt-cell small{display:block;font-size:9.5px;color:#988a70;text-transform:uppercase;letter-spacing:.04em}'
    + '.oclt-cell b{display:block;font-size:11.5px;color:#f3e8cf;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}'
    + '.oclt-th{position:relative;flex:none;width:68px;height:68px;border-radius:8px;overflow:hidden;background:#0d0b08;align-self:center;box-shadow:0 4px 14px rgba(0,0,0,.6);border:1px solid rgba(255,240,210,.14)}'
    + '.oclt-box.is-short .oclt-th{width:54px;height:84px}'
    + '.oclt-th img{width:100%;height:100%;object-fit:cover;display:block}'
    + '.oclt-play{position:absolute;inset:0;display:flex;align-items:center;justify-content:center;background:rgba(0,0,0,.32);color:#fff;font-size:18px;text-shadow:0 1px 6px #000}'
    + '.oclt-hint{margin-top:5px;text-align:center;font-size:10.5px;color:rgba(246,225,172,.82);text-shadow:0 1px 4px #000}';

  // Atmospheric Skyrim place/HQ SVG backdrops (lightweight, crisp at any DPI, zero external dependencies)
  var SCENES = {
    vigilant: '<svg viewBox="0 0 360 110" preserveAspectRatio="xMidYMid slice"><defs><linearGradient id="ocsv1" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#1d2c42"/><stop offset="55%" stop-color="#4e5f74"/><stop offset="100%" stop-color="#221e1a"/></linearGradient><radialGradient id="ocsv2" cx="76%" cy="22%" r="48%"><stop offset="0%" stop-color="#ffe7a8" stop-opacity=".72"/><stop offset="100%" stop-color="#ffe7a8" stop-opacity="0"/></radialGradient></defs><rect width="360" height="110" fill="url(#ocsv1)"/><rect width="360" height="110" fill="url(#ocsv2)"/><polygon points="0,110 55,44 125,85 205,34 295,78 360,46 360,110" fill="#232c3b" opacity=".88"/><polygon points="0,110 95,62 175,92 265,52 360,82 360,110" fill="#181c24"/><polygon points="150,90 198,46 246,90" fill="#251d17"/><rect x="160" y="76" width="76" height="34" fill="#1e1712"/><rect x="195" y="34" width="6" height="18" fill="#d9be78" opacity=".78"/><rect x="190" y="40" width="16" height="4" fill="#d9be78" opacity=".78"/><rect x="176" y="84" width="9" height="14" rx="4" fill="#ffc96b" opacity=".9"/><rect x="211" y="84" width="9" height="14" rx="4" fill="#ffc96b" opacity=".9"/><rect x="193" y="82" width="10" height="18" rx="5" fill="#ffdf8a" opacity=".95"/></svg>',
    winterhold: '<svg viewBox="0 0 360 110" preserveAspectRatio="xMidYMid slice"><defs><linearGradient id="occw1" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#0b1730"/><stop offset="55%" stop-color="#193b68"/><stop offset="100%" stop-color="#101a2a"/></linearGradient><linearGradient id="occw2" x1="0" y1="0" x2="1" y2=".4"><stop offset="0%" stop-color="#48e5c2" stop-opacity="0"/><stop offset="45%" stop-color="#56d4ff" stop-opacity=".48"/><stop offset="75%" stop-color="#8b6eff" stop-opacity=".38"/><stop offset="100%" stop-color="#56d4ff" stop-opacity="0"/></linearGradient></defs><rect width="360" height="110" fill="url(#occw1)"/><path d="M0 32 Q95 6 190 28 T360 16 L360 56 Q240 44 150 60 T0 48 Z" fill="url(#occw2)"/><polygon points="175,110 212,56 320,56 360,110" fill="#131e30"/><path d="M70 110 Q140 66 218 68" fill="none" stroke="#2f486d" stroke-width="7"/><rect x="225" y="28" width="20" height="44" fill="#1d2f4a"/><polygon points="222,28 235,10 248,28" fill="#2c4970"/><rect x="262" y="18" width="28" height="52" fill="#203554"/><polygon points="258,18 276,2 294,18" fill="#325582"/><circle cx="276" cy="36" r="6" fill="#7be2ff" opacity=".88"/><circle cx="52" cy="18" r="1.2" fill="#d8f2ff"/><circle cx="110" cy="12" r="1.5" fill="#d8f2ff"/></svg>',
    whiterun: '<svg viewBox="0 0 360 110" preserveAspectRatio="xMidYMid slice"><defs><linearGradient id="ocwr1" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#3a2832"/><stop offset="48%" stop-color="#7c4c34"/><stop offset="100%" stop-color="#221914"/></linearGradient><radialGradient id="ocwr2" cx="25%" cy="30%" r="55%"><stop offset="0%" stop-color="#ffb668" stop-opacity=".48"/><stop offset="100%" stop-color="#ffb668" stop-opacity="0"/></radialGradient></defs><rect width="360" height="110" fill="url(#ocwr1)"/><rect width="360" height="110" fill="url(#ocwr2)"/><polygon points="0,110 85,54 175,80 260,36 360,72 360,110" fill="#2a1f1c" opacity=".85"/><polygon points="222,68 258,34 294,68" fill="#1d1614"/><rect x="236" y="54" width="44" height="32" fill="#1a1412"/><circle cx="258" cy="66" r="3" fill="#ffd27d"/></svg>',
    tavern: '<svg viewBox="0 0 360 110" preserveAspectRatio="xMidYMid slice"><defs><linearGradient id="octv1" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#4e2e16"/><stop offset="65%" stop-color="#29170b"/><stop offset="100%" stop-color="#140c07"/></linearGradient><radialGradient id="octv2" cx="68%" cy="48%" r="52%"><stop offset="0%" stop-color="#ffbb5c" stop-opacity=".72"/><stop offset="60%" stop-color="#d46e22" stop-opacity=".22"/><stop offset="100%" stop-color="#000" stop-opacity="0"/></radialGradient></defs><rect width="360" height="110" fill="url(#octv1)"/><rect width="360" height="110" fill="url(#octv2)"/><rect x="0" y="0" width="360" height="10" fill="#26150a"/><rect x="42" y="0" width="12" height="110" fill="#2a180c" opacity=".75"/><rect x="292" y="0" width="14" height="110" fill="#2a180c" opacity=".75"/><path d="M210 110 L210 64 Q244 40 278 64 L278 110 Z" fill="#1b120d"/><ellipse cx="244" cy="96" rx="22" ry="14" fill="#ff9436" opacity=".85"/><ellipse cx="244" cy="98" rx="12" ry="9" fill="#ffe18c" opacity=".92"/><circle cx="138" cy="34" r="9" fill="#ffca66" opacity=".88"/></svg>',
    forge: '<svg viewBox="0 0 360 110" preserveAspectRatio="xMidYMid slice"><defs><linearGradient id="ocfg1" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#2b1612"/><stop offset="60%" stop-color="#4f1e10"/><stop offset="100%" stop-color="#140b08"/></linearGradient><radialGradient id="ocfg2" cx="72%" cy="68%" r="52%"><stop offset="0%" stop-color="#ff7e32" stop-opacity=".85"/><stop offset="55%" stop-color="#c43d14" stop-opacity=".30"/><stop offset="100%" stop-color="#000" stop-opacity="0"/></radialGradient></defs><rect width="360" height="110" fill="url(#ocfg1)"/><rect width="360" height="110" fill="url(#ocfg2)"/><polygon points="0,110 80,68 180,82 360,55 360,110" fill="#1b110e"/><circle cx="240" cy="48" r="2" fill="#ffc46b"/><circle cx="272" cy="32" r="1.5" fill="#ff9c42"/><circle cx="215" cy="28" r="1.4" fill="#ffd98a"/></svg>',
    forest: '<svg viewBox="0 0 360 110" preserveAspectRatio="xMidYMid slice"><defs><linearGradient id="ocfr1" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#102924"/><stop offset="55%" stop-color="#1e4738"/><stop offset="100%" stop-color="#0d1a14"/></linearGradient><radialGradient id="ocfr2" cx="72%" cy="28%" r="48%"><stop offset="0%" stop-color="#8ff2be" stop-opacity=".38"/><stop offset="100%" stop-color="#000" stop-opacity="0"/></radialGradient></defs><rect width="360" height="110" fill="url(#ocfr1)"/><rect width="360" height="110" fill="url(#ocfr2)"/><polygon points="0,110 40,56 80,110" fill="#12281e"/><polygon points="60,110 110,40 160,110" fill="#153124"/><polygon points="210,110 265,36 320,110" fill="#12281e"/><polygon points="280,110 330,48 360,92 360,110" fill="#0d1f17"/></svg>',
    dark: '<svg viewBox="0 0 360 110" preserveAspectRatio="xMidYMid slice"><defs><linearGradient id="ocdk1" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#1b0e18"/><stop offset="55%" stop-color="#361422"/><stop offset="100%" stop-color="#120a0d"/></linearGradient><radialGradient id="ocdk2" cx="78%" cy="28%" r="42%"><stop offset="0%" stop-color="#e84a5f" stop-opacity=".46"/><stop offset="100%" stop-color="#000" stop-opacity="0"/></radialGradient></defs><rect width="360" height="110" fill="url(#ocdk1)"/><rect width="360" height="110" fill="url(#ocdk2)"/><circle cx="282" cy="30" r="16" fill="#ff9e8a" opacity=".25"/><polygon points="0,110 90,52 175,88 265,42 360,78 360,110" fill="#160c12"/></svg>',
    fortress: '<svg viewBox="0 0 360 110" preserveAspectRatio="xMidYMid slice"><defs><linearGradient id="ocft1" x1="0" y1="0" x2="0" y2="1"><stop offset="0%" stop-color="#222a38"/><stop offset="55%" stop-color="#473a2c"/><stop offset="100%" stop-color="#181410"/></linearGradient><radialGradient id="ocft2" cx="74%" cy="26%" r="50%"><stop offset="0%" stop-color="#f0c878" stop-opacity=".45"/><stop offset="100%" stop-color="#000" stop-opacity="0"/></radialGradient></defs><rect width="360" height="110" fill="url(#ocft1)"/><rect width="360" height="110" fill="url(#ocft2)"/><polygon points="0,110 70,42 140,86 240,32 360,74 360,110" fill="#201c1a"/><rect x="195" y="42" width="18" height="68" fill="#2a241e"/><rect x="213" y="54" width="46" height="56" fill="#221d18"/><rect x="259" y="38" width="20" height="72" fill="#2a241e"/><rect x="202" y="54" width="4" height="9" fill="#ffcf70"/><rect x="267" y="50" width="4" height="9" fill="#ffcf70"/></svg>',
    tribunal: '<svg viewBox="0 0 360 110" preserveAspectRatio="xMidYMid slice"><defs><linearGradient id="octr1" x1="0" y1="0" x2="1" y2="1"><stop offset="0%" stop-color="#2a1d3d"/><stop offset="55%" stop-color="#3d2b1c"/><stop offset="100%" stop-color="#14100d"/></linearGradient><radialGradient id="octr2" cx="80%" cy="25%" r="55%"><stop offset="0%" stop-color="#f6c36b" stop-opacity=".48"/><stop offset="100%" stop-color="#000" stop-opacity="0"/></radialGradient></defs><rect width="360" height="110" fill="url(#octr1)"/><rect width="360" height="110" fill="url(#octr2)"/><circle cx="290" cy="36" r="46" fill="none" stroke="#f6c36b" stroke-width="1" opacity=".24"/><circle cx="290" cy="36" r="30" fill="none" stroke="#f6c36b" stroke-width="1" stroke-dasharray="4 4" opacity=".30"/></svg>'
  };

  var FIRM_SVG = {
    inn: '<svg viewBox="0 0 24 24"><path d="M7 8h8v9a3 3 0 0 1-3 3h-2a3 3 0 0 1-3-3V8z" fill="#f7d07a"/><path d="M15 10h2.5a2 2 0 0 1 0 4H15" fill="none" stroke="#f7d07a" stroke-width="2"/><path d="M7 8c0-2 2-3 4-2.5C12.5 4.2 15 5.2 15 8z" fill="#fff4d6"/></svg>',
    forge: '<svg viewBox="0 0 24 24"><path d="M4 13h16l-2 4H7l-3-4zM8 17h8l1.5 3h-11L8 17z" fill="#d8dde4"/><path d="M9 5l6 6-1.5 1.5-6-6L9 5z" fill="#f6b36b"/><path d="M13 4l4 4-2 2-4-4 2-2z" fill="#ffb86c"/></svg>',
    alchemy: '<svg viewBox="0 0 24 24"><path d="M10 4h4v3l4.5 8.5A3 3 0 0 1 15.8 20H8.2a3 3 0 0 1-2.7-4.5L10 7V4z" fill="#65db9e" fill-opacity=".28" stroke="#8ff2be" stroke-width="1.8"/><path d="M7.8 14.5h8.4l1.2 2.2a1.5 1.5 0 0 1-1.3 2.2H7.9a1.5 1.5 0 0 1-1.3-2.2l1.2-2.2z" fill="#65db9e"/></svg>',
    market: '<svg viewBox="0 0 24 24"><path d="M12 4v16M6 7h12M8 20h8" stroke="#ffd87a" stroke-width="1.8" stroke-linecap="round"/><path d="M6 7l-2.5 6h5L6 7zM18 7l-2.5 6h5L18 7z" fill="#9bc7f9" fill-opacity=".4" stroke="#cde3fc" stroke-width="1.4"/></svg>',
    court: '<svg viewBox="0 0 24 24"><path d="M4 16l2-9 4 4 2-6 2 6 4-4 2 9H4z" fill="#f5cb6e"/><rect x="5" y="17.5" width="14" height="2.4" rx="1" fill="#ffe6a8"/></svg>',
    temple: '<svg viewBox="0 0 24 24"><circle cx="12" cy="12" r="4.5" fill="#f7e29c"/><path d="M12 3v3M12 18v3M3 12h3M18 12h3" stroke="#ebd4ff" stroke-width="1.8" stroke-linecap="round"/></svg>',
    arcane: '<svg viewBox="0 0 24 24"><path d="M3 12s3.5-6 9-6 9 6 9 6-3.5 6-9 6-9-6-9-6z" fill="#59b0ff" fill-opacity=".28" stroke="#8fd4ff" stroke-width="1.7"/><circle cx="12" cy="12" r="3" fill="#bce6ff"/></svg>',
    mill: '<svg viewBox="0 0 24 24"><path d="M12 3l6 8h-3.5l4 6H5.5l4-6H6l6-8z" fill="#97cf6e"/><rect x="10.7" y="17" width="2.6" height="4" fill="#c79b65"/></svg>',
    mine: '<svg viewBox="0 0 24 24"><path d="M5 19l9-9M10 6c3.5.5 6.5 3.5 7 7" stroke="#c8d6eb" stroke-width="2.2" stroke-linecap="round" fill="none"/><polygon points="16,4 19,7 16,10 13,7" fill="#7be0ff"/></svg>',
    farm: '<svg viewBox="0 0 24 24"><path d="M12 20V5M12 8c-3-1-4-3-4-3s3-.5 4 2M12 12c-3-1-4-3-4-3s3-.5 4 2M12 10c3-1 4-3 4-3s-3-.5-4 2" stroke="#f5d478" stroke-width="1.8" stroke-linecap="round" fill="none"/></svg>',
    yours: '<svg viewBox="0 0 24 24"><polygon points="12,3 14.8,8.8 21,9.6 16.4,14 17.6,20.2 12,17.2 6.4,20.2 7.6,14 3,9.6 9.2,8.8" fill="#ffd978"/></svg>'
  };

  function factionScene(id, hq) {
    var s = String(id || '').toLowerCase() + ' ' + String(hq || '').toLowerCase();
    if (/vigil|stendarr|pale/.test(s)) return SCENES.vigilant;
    if (/college|winterhold|cow|arcane|synod|psijic/.test(s)) return SCENES.winterhold;
    if (/volkihar|vamp|brotherhood|dark|assassin|nightingale|daedr|mythic/.test(s)) return SCENES.dark;
    if (/companion|jorrvaskr|whiterun|bard|solitude/.test(s)) return SCENES.whiterun;
    if (/thiev|riften|forsworn|hunter|hircine/.test(s)) return SCENES.forest;
    if (/dawnguard|imperial|legion|stormcloak|windhelm|blade|sky haven|guard/.test(s)) return SCENES.fortress;
    return SCENES.fortress;
  }

  function businessScene(cat) {
    if (cat === 'inn') return SCENES.tavern;
    if (cat === 'forge' || cat === 'mine') return SCENES.forge;
    if (cat === 'alchemy' || cat === 'mill' || cat === 'farm') return SCENES.forest;
    if (cat === 'arcane') return SCENES.winterhold;
    if (cat === 'court' || cat === 'temple') return SCENES.whiterun;
    return SCENES.whiterun;
  }

  function fallbackCrest(col) {
    var c = col || '#e0c072';
    return '<svg viewBox="0 0 24 24"><path d="M12 2.5l7.5 3.2v6.2c0 4.6-3.2 7.8-7.5 9.4-4.3-1.6-7.5-4.8-7.5-9.4V5.7L12 2.5z" fill="' + c + '" fill-opacity=".26" stroke="' + c + '" stroke-width="1.6"/><path d="M12 6.5v9M8.5 10.2h7" stroke="#fff7dc" stroke-width="1.7" stroke-linecap="round"/></svg>';
  }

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
    if ((m = l.match(/^skyrim\.net\/cases\/(\d+)/))) return { url: 'http://' + norm, norm: l, site: 'Resolution Center', color: '#f6c36b', title: 'Case #' + m[1], desc: 'Resolution Center case file.', kind: 'case' };
    if (l.indexOf('skyrim.net/cases') === 0) return { url: 'http://' + norm, norm: l, site: 'Resolution Center', color: '#f6c36b', title: 'Resolution Center', desc: 'Moderation tribunal & case docket.', kind: 'case' };
    if ((m = l.match(/^skyrim\.net\/store\/([^/?#]+)/))) return { url: 'http://' + norm, norm: l, site: 'Oculory Storefront', color: '#e8b95a', title: titleCaseSlug(decodeURIComponent(m[1]).replace(/^npc-/, '')) + ' \u00b7 Store', desc: 'Live Skyrim inventory, 1\u20133 day courier delivery & official receipts.', kind: 'store', slug: m[1] };
    if (l.indexOf('skyrim.net/store') === 0) return { url: 'http://' + norm, norm: l, site: 'Oculory Storefronts', color: '#e8b95a', title: 'Oculory Storefronts & Receipts', desc: 'Browse Skyrim merchant inventories, courier deliveries & receipt ledgers.', kind: 'store' };
    if ((m = l.match(/^skyrim\.net\/jobs\/service\/([^/?#]+)/))) return { url: 'http://' + norm, norm: l, site: 'Oculory Jobs & Services', color: '#7fe38a', title: titleCaseSlug(decodeURIComponent(m[1])), desc: 'Skyrim craft or specialist service on Oculory Jobs.', kind: 'service' };
    if ((m = l.match(/^skyrim\.net\/jobs\/(\d+)/))) return { url: 'http://' + norm, norm: l, site: 'Oculory Jobs & Services', color: '#7fe38a', title: 'Job Vacancy #' + m[1], desc: 'Employment contract listing on Oculory Jobs.', kind: 'job' };
    if (l.indexOf('skyrim.net/jobs') === 0) return { url: 'http://' + norm, norm: l, site: 'Oculory Jobs & Services', color: '#7fe38a', title: 'Oculory Jobs & Services', desc: 'Employment contracts, freelancers, and custom craft orders.', kind: 'job' };
    if (l.indexOf('skyrim.net/skytube') === 0) {
      var stTitle = 'SkyTube';
      if ((m = l.match(/^skyrim\.net\/skytube\/@([^/?]+)/))) stTitle = titleCaseSlug(m[1]) + ' \u00b7 SkyTube';
      else if (l.length > 19) stTitle = 'SkyTube Short';
      return { url: 'http://' + norm, norm: l, site: 'SkyTube', color: '#ff5a5f', title: stTitle, desc: 'Short video on SkyTube', kind: l.length > 19 ? 'short' : 'page' };
    }
    if (l.indexOf('skyrim.net/skybook') === 0) {
      var sbTitle = 'SkyBook', sbKind = 'page', sbId = '';
      if ((m = l.match(/^skyrim\.net\/skybook\/post\/(\d+)/))) sbTitle = 'SkyBook Post #' + m[1];
      else if ((m = l.match(/^skyrim\.net\/skybook\/([^/]+)\/photo\/(.+)/))) {
        var who = m[1] === 'me' ? 'You' : titleCaseSlug(m[1]);
        var kind = m[2].indexOf('selfie') >= 0 ? 'Selfie' : 'Photo';
        sbTitle = who + ' \u00b7 ' + kind;
      } else if ((m = l.match(/^skyrim\.net\/skybook\/business\/([^/?#]+)/))) { sbTitle = titleCaseSlug(decodeURIComponent(m[1])); sbKind = 'business'; sbId = m[1]; }
      else if ((m = l.match(/^skyrim\.net\/skybook\/groups\/([^/?#]+)/))) sbTitle = titleCaseSlug(decodeURIComponent(m[1])) + ' \u00b7 SkyBook';
      else if ((m = l.match(/^skyrim\.net\/skybook\/group\/([^/?#]+)/))) { sbTitle = titleCaseSlug(decodeURIComponent(m[1])) + ' \u00b7 Guild Hall'; sbKind = 'group'; sbId = m[1]; }
      else if ((m = l.match(/^skyrim\.net\/skybook\/([^/?]+)/)) && m[1] !== 'groups' && m[1] !== 'people' && m[1] !== 'businesses') sbTitle = titleCaseSlug(m[1]) + ' \u00b7 SkyBook';
      return { url: 'http://' + norm, norm: l, site: 'SkyBook', color: '#5ea8ff', title: sbTitle, desc: 'Page on SkyBook', kind: sbKind, id: sbId, badge: sbKind === 'group' ? sbId : '' };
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

  function ensurePop() {
    style();
    if (!pop) {
      pop = document.createElement('div');
      pop.id = 'oclTip';
      document.body.appendChild(pop);
      pop.addEventListener('mouseenter', function () { clearTimeout(hideTimer); });
      pop.addEventListener('mouseleave', function () { if (!pinned) hideSoon(); });
      pop.addEventListener('mousedown', function (e) { e.stopPropagation(); });
      pop.addEventListener('click', function (e) {
        e.preventDefault();
        e.stopPropagation();
        if (activeUrl) {
          var u = activeUrl;
          hideNow(true);
          openFn(u);
        }
      });
    }
    if (!eventsBound) {
      eventsBound = true;
      document.addEventListener('mousedown', function (e) {
        if (!pinned) return;
        if (pop && pop.contains(e.target)) return;
        if (activeEl && activeEl.contains && activeEl.contains(e.target)) return;
        hideNow(true);
      }, true);
      document.addEventListener('keydown', function (e) {
        if (pinned && e.key === 'Escape') hideNow(true);
      });
      window.addEventListener('scroll', function () { if (!pinned) hideNow(true); }, true);
    }
    return pop;
  }

  function buildRichBox(p) {
    var box = document.createElement('div');
    var col = p.color || '#4ec9b0';
    box.className = 'oclt-box' + (p.kind === 'short' ? ' is-short' : '');
    box.style.setProperty('--oc-lc', col);
    box.style.setProperty('--oc-rgb', hexRgb(col));

    // ---- 1. Faction / Guild Hall & Faction Badge Reference Box (Emblem + Faded HQ Backdrop!) ----
    if (p.kind === 'group' || p.kind === 'badge') {
      var ban = document.createElement('div');
      ban.className = 'oclt-ban' + (p.kind === 'badge' ? ' sm' : '');
      ban.innerHTML = factionScene(p.badge || p.id, p.hq) + '<div class="oclt-bfade"></div>';
      var btop = document.createElement('div'); btop.className = 'oclt-btop';
      var sp = document.createElement('span'); sp.className = 'oclt-pill';
      sp.textContent = p.kind === 'badge' ? ('Faction \u00b7 ' + (p.tag || p.id || '').toUpperCase()) : 'SkyBook \u00b7 Guild Hall';
      btop.appendChild(sp);
      if (p.openRecruit) {
        var rp = document.createElement('span'); rp.className = 'oclt-pill rec'; rp.textContent = '\u25CF Recruiting';
        btop.appendChild(rp);
      }
      ban.appendChild(btop);
      box.appendChild(ban);

      var body = document.createElement('div'); body.className = 'oclt-body over';
      var head = document.createElement('div'); head.className = 'oclt-head';
      var emb = document.createElement('div'); emb.className = 'oclt-emb';
      var svg = badgeIconFn(p.badge || p.id) || fallbackCrest(col);
      emb.innerHTML = svg;
      head.appendChild(emb);
      var colD = document.createElement('div'); colD.className = 'oclt-col';
      var ttl = document.createElement('div'); ttl.className = 'oclt-t';
      ttl.textContent = String(p.title || 'Guild Hall').replace(/\s*\u00b7\s*Guild Hall$/i, '');
      colD.appendChild(ttl);
      var sub = document.createElement('div'); sub.className = 'oclt-sub';
      sub.textContent = p.memberLine ? p.memberLine : (p.hq ? '\uD83D\uDCCD ' + p.hq : (p.meta || 'Skyrim Guild Hall'));
      colD.appendChild(sub);
      head.appendChild(colD);
      body.appendChild(head);

      if (p.desc) {
        var dd = document.createElement('div'); dd.className = 'oclt-d'; dd.textContent = p.desc;
        body.appendChild(dd);
      }
      if (p.hq || p.leader || typeof p.members === 'number') {
        var grid = document.createElement('div'); grid.className = 'oclt-grid';
        var c1 = document.createElement('div'); c1.className = 'oclt-cell';
        c1.innerHTML = '<small>Headquarters</small><b></b>';
        c1.querySelector('b').textContent = p.hq || 'Skyrim';
        var c2 = document.createElement('div'); c2.className = 'oclt-cell';
        c2.innerHTML = '<small>' + (p.leader ? 'Leader' : 'Roster') + '</small><b></b>';
        c2.querySelector('b').textContent = p.leader ? (p.leader + (typeof p.members === 'number' ? ' \u00b7 ' + p.members : '')) : (typeof p.members === 'number' ? p.members + ' members' : 'Active');
        grid.appendChild(c1); grid.appendChild(c2);
        body.appendChild(grid);
      }
      var ft = document.createElement('div'); ft.className = 'oclt-foot';
      var fl = document.createElement('span'); fl.textContent = p.meta || (p.members ? p.members + ' members' : 'Open Guild Hall');
      var fg = document.createElement('span'); fg.className = 'oclt-go'; fg.textContent = 'Open \u2197';
      ft.appendChild(fl); ft.appendChild(fg);
      body.appendChild(ft);
      box.appendChild(body);
      return box;
    }

    // ---- 2. Business / Craft House Reference Box (Shop Sign Emblem + Faded Place Backdrop!) ----
    if (p.kind === 'business') {
      var bban = document.createElement('div'); bban.className = 'oclt-ban sm';
      bban.innerHTML = businessScene(p.cat) + '<div class="oclt-bfade"></div>';
      var bbtop = document.createElement('div'); bbtop.className = 'oclt-btop';
      var bsp = document.createElement('span'); bsp.className = 'oclt-pill'; bsp.textContent = 'SkyBook \u00b7 Business';
      bbtop.appendChild(bsp);
      if (p.tagline) {
        var btp = document.createElement('span'); btp.className = 'oclt-pill'; btp.textContent = p.tagline;
        bbtop.appendChild(btp);
      }
      bban.appendChild(bbtop);
      box.appendChild(bban);

      var bbody = document.createElement('div'); bbody.className = 'oclt-body over';
      var bhead = document.createElement('div'); bhead.className = 'oclt-head';
      var bemb = document.createElement('div'); bemb.className = 'oclt-emb';
      bemb.innerHTML = FIRM_SVG[p.cat] || FIRM_SVG.market;
      bhead.appendChild(bemb);
      var bcol = document.createElement('div'); bcol.className = 'oclt-col';
      var bttl = document.createElement('div'); bttl.className = 'oclt-t';
      bttl.textContent = String(p.title || 'Business').split(' \u00b7 ')[0];
      bcol.appendChild(bttl);
      var bsub = document.createElement('div'); bsub.className = 'oclt-sub';
      bsub.textContent = '\uD83D\uDCCD ' + (p.town || 'Skyrim') + (p.owner ? ' \u00b7 ' + p.owner : '');
      bcol.appendChild(bsub);
      bhead.appendChild(bcol);
      bbody.appendChild(bhead);

      if (p.desc) { var bd = document.createElement('div'); bd.className = 'oclt-d'; bd.textContent = p.desc; bbody.appendChild(bd); }
      var bft = document.createElement('div'); bft.className = 'oclt-foot';
      var bfl = document.createElement('span'); bfl.textContent = p.meta || (p.staff ? p.staff + ' staff' : 'Skyrim Business');
      var bfg = document.createElement('span'); bfg.className = 'oclt-go'; bfg.textContent = 'Visit \u2197';
      bft.appendChild(bfl); bft.appendChild(bfg);
      bbody.appendChild(bft);
      box.appendChild(bbody);
      return box;
    }

    // ---- 2b. Merchant Storefront Reference Box (Live Skyrim Inventory + ETA) ----
    if (p.kind === 'store') {
      var sban = document.createElement('div'); sban.className = 'oclt-ban sm';
      sban.innerHTML = businessScene(p.cat || p.category) + '<div class="oclt-bfade"></div>';
      var sbtop = document.createElement('div'); sbtop.className = 'oclt-btop';
      var ssp = document.createElement('span'); ssp.className = 'oclt-pill'; ssp.textContent = p.isBusiness ? 'Business Store' : (p.slug ? 'Personal Stall' : 'Storefronts');
      sbtop.appendChild(ssp);
      if (p.etaDays) {
        var sep = document.createElement('span'); sep.className = 'oclt-pill rec'; sep.textContent = 'ETA ' + p.etaDays + 'd';
        sbtop.appendChild(sep);
      }
      sban.appendChild(sbtop);
      box.appendChild(sban);

      var sbody = document.createElement('div'); sbody.className = 'oclt-body over';
      var shead = document.createElement('div'); shead.className = 'oclt-head';
      var semb = document.createElement('div'); semb.className = 'oclt-emb';
      semb.innerHTML = FIRM_SVG[p.cat || p.category] || FIRM_SVG.market;
      shead.appendChild(semb);
      var scol = document.createElement('div'); scol.className = 'oclt-col';
      var sttl = document.createElement('div'); sttl.className = 'oclt-t';
      sttl.textContent = String(p.title || 'Oculory Storefront');
      scol.appendChild(sttl);
      var ssub = document.createElement('div'); ssub.className = 'oclt-sub';
      ssub.textContent = '\uD83D\uDCCD ' + (p.town || 'Skyrim') + (p.seller ? ' \u00b7 ' + p.seller : '');
      scol.appendChild(ssub);
      shead.appendChild(scol);
      sbody.appendChild(shead);
      if (p.desc) { var sd = document.createElement('div'); sd.className = 'oclt-d'; sd.textContent = p.desc; sbody.appendChild(sd); }
      var sft = document.createElement('div'); sft.className = 'oclt-foot';
      var sfl = document.createElement('span'); sfl.textContent = p.meta || 'Official Oculory Receipts';
      var sfg = document.createElement('span'); sfg.className = 'oclt-go'; sfg.textContent = 'Browse Store \u2197';
      sft.appendChild(sfl); sft.appendChild(sfg);
      sbody.appendChild(sft);
      box.appendChild(sbody);
      return box;
    }

    // ---- 3. Resolution Center Case Reference Box (Tribunal Backdrop + Status Pill) ----
    if (p.kind === 'case') {
      var cban = document.createElement('div'); cban.className = 'oclt-ban sm';
      cban.innerHTML = SCENES.tribunal + '<div class="oclt-bfade"></div>';
      var ctop = document.createElement('div'); ctop.className = 'oclt-btop';
      var csp = document.createElement('span'); csp.className = 'oclt-pill'; csp.textContent = '\u2696 Resolution Center';
      ctop.appendChild(csp);
      if (p.status || p.verdict) {
        var cstp = document.createElement('span'); cstp.className = 'oclt-pill';
        cstp.textContent = p.status === 'closed' ? ('Closed' + (p.verdict ? ' \u00b7 ' + p.verdict : '')) : (p.sealed ? 'Sealed' : 'Open');
        ctop.appendChild(cstp);
      }
      cban.appendChild(ctop);
      box.appendChild(cban);

      var cbody = document.createElement('div'); cbody.className = 'oclt-body';
      var cttl = document.createElement('div'); cttl.className = 'oclt-t'; cttl.textContent = p.title || 'Resolution Center';
      cbody.appendChild(cttl);
      if (p.desc) { var cd = document.createElement('div'); cd.className = 'oclt-d'; cd.textContent = p.desc; cbody.appendChild(cd); }
      var cft = document.createElement('div'); cft.className = 'oclt-foot';
      var cfl = document.createElement('span'); cfl.textContent = p.meta || 'Moderation tribunal';
      var cfg = document.createElement('span'); cfg.className = 'oclt-go'; cfg.textContent = 'Inspect \u2197';
      cft.appendChild(cfl); cft.appendChild(cfg);
      cbody.appendChild(cft);
      box.appendChild(cbody);
      return box;
    }

    // ---- 4. Standard Reference Box (SkyBook Photo/Selfie, SkyTube Short, Jobs, Hall, Lexicon, etc.) ----
    var row = document.createElement('div'); row.className = 'oclt-row';
    if (p.thumb && p.kind === 'short') {
      var sth = document.createElement('div'); sth.className = 'oclt-th';
      var sim = document.createElement('img'); sim.src = p.thumb; sim.alt = '';
      sim.onerror = function () { sth.remove(); };
      sth.appendChild(sim);
      var spl = document.createElement('span'); spl.className = 'oclt-play'; spl.textContent = '\u25B6';
      sth.appendChild(spl);
      row.appendChild(sth);
    }
    var colE = document.createElement('div'); colE.className = 'oclt-col';
    var site = document.createElement('div'); site.className = 'oclt-s'; site.textContent = p.site || 'Skyrim.net';
    var title = document.createElement('div'); title.className = 'oclt-t'; title.textContent = p.title || p.url;
    colE.appendChild(site);
    colE.appendChild(title);
    if (p.desc) { var d = document.createElement('div'); d.className = 'oclt-d'; d.textContent = p.desc; colE.appendChild(d); }
    var rft = document.createElement('div'); rft.className = 'oclt-foot';
    var rfl = document.createElement('span'); rfl.textContent = p.meta || p.site || 'Skyrim.net';
    var rfg = document.createElement('span'); rfg.className = 'oclt-go'; rfg.textContent = p.kind === 'short' ? 'Watch \u2197' : 'Open \u2197';
    rft.appendChild(rfl); rft.appendChild(rfg);
    colE.appendChild(rft);
    row.appendChild(colE);
    if (p.thumb && p.kind !== 'short') {
      var th = document.createElement('div'); th.className = 'oclt-th';
      var im = document.createElement('img'); im.src = p.thumb; im.alt = '';
      im.onerror = function () { th.remove(); };
      th.appendChild(im);
      row.appendChild(th);
    }
    box.appendChild(row);
    return box;
  }

  function placePop(el) {
    if (!pop || !el || !el.getBoundingClientRect) return;
    var r = el.getBoundingClientRect();
    var pw = pop.offsetWidth || 320, ph = pop.offsetHeight || 150;
    var vw = window.innerWidth, vh = window.innerHeight;
    var left = r.left;
    if (left + pw > vw - 10) left = vw - pw - 10;
    if (left < 10) left = 10;
    var top = r.top - ph - 10;
    if (top < 10) top = r.bottom + 10;
    if (top + ph > vh - 10) top = Math.max(10, vh - ph - 10);
    pop.style.left = left + 'px';
    pop.style.top = top + 'px';
  }

  function renderPop(p) {
    var el = ensurePop();
    el.innerHTML = '';
    el.appendChild(buildRichBox(p));
    if (pinned) {
      var hint = document.createElement('div');
      hint.className = 'oclt-hint';
      hint.textContent = 'Click card to open \u00b7 Click outside or Esc to close';
      el.appendChild(hint);
    }
    el.classList.add('on');
    placePop(activeEl);
  }

  function showFor(el, key, url, pinIt, customMeta) {
    clearTimeout(hideTimer);
    if (activeEl && activeEl !== el && activeEl.classList) activeEl.classList.remove('ocpinned');
    activeEl = el;
    activeKey = key;
    activeUrl = url;
    activeCustom = customMeta || null;
    pinned = !!pinIt;
    if (pinned && el && el.classList) el.classList.add('ocpinned');
    var p = customMeta || cache[key] || guessMeta(key);
    if (customMeta && cache[key]) {
      // Merge live guild hall details into badge preview when available
      var merged = {}, k;
      for (k in cache[key]) merged[k] = cache[key][k];
      for (k in customMeta) if (customMeta[k] !== undefined && customMeta[k] !== '') merged[k] = customMeta[k];
      merged.kind = customMeta.kind || cache[key].kind;
      p = merged;
    }
    renderPop(p);
    if (!cache[key] && !asked[key] && key) {
      asked[key] = true;
      askFn(url || ('http://' + key));
    }
  }

  function hideNow(force) {
    if (pinned && !force) return;
    clearTimeout(hideTimer);
    if (pop) pop.classList.remove('on');
    if (activeEl && activeEl.classList) activeEl.classList.remove('ocpinned');
    activeEl = null; activeKey = ''; activeUrl = ''; activeCustom = null; pinned = false;
  }

  function hideSoon() {
    clearTimeout(hideTimer);
    hideTimer = setTimeout(function () { hideNow(false); }, 180);
  }

  function set(p) {
    if (!p || !p.norm) return;
    var key = String(p.norm).toLowerCase();
    cache[key] = p;
    var alist = anchorsByNorm[key];
    if (alist) {
      var alive = [], lbl = linkTitle(p, p.url || ('http://' + key));
      for (var j = 0; j < alist.length; j++) {
        if (alist[j].isConnected) { alist[j].textContent = lbl; alive.push(alist[j]); }
      }
      anchorsByNorm[key] = alive;
    }
    if (activeKey === key && activeEl && pop && pop.classList.contains('on')) {
      showFor(activeEl, activeKey, activeUrl, pinned, activeCustom);
    }
  }

  function anchor(url, norm, fallback, suppressed) {
    var key = norm.toLowerCase();
    var p = cache[key] || guessMeta(norm);
    var a = document.createElement('a');
    a.className = 'oclink';
    a.setAttribute('data-oclink', key);
    a.textContent = linkTitle(p, fallback);
    a.addEventListener('mousedown', function (e) { e.stopPropagation(); });
    if (suppressed) {
      a.addEventListener('click', function (e) { e.preventDefault(); e.stopPropagation(); openFn(url); });
    } else {
      a.addEventListener('mouseenter', function () {
        if (!pinned) showFor(a, key, url, false, null);
      });
      a.addEventListener('mouseleave', function () {
        if (!pinned) hideSoon();
      });
      a.addEventListener('click', function (e) {
        e.preventDefault();
        e.stopPropagation();
        if (pinned && activeEl === a) {
          hideNow(true);
          openFn(url);
        } else {
          showFor(a, key, url, true, null);
        }
      });
    }
    if (!anchorsByNorm[key]) anchorsByNorm[key] = [];
    anchorsByNorm[key].push(a);
    if (!cache[key] && !asked[key]) {
      asked[key] = true;
      askFn('http://' + norm);
    }
    return a;
  }

  function link(host) {
    if (!host) return;
    var rawText = host.textContent || '';
    if (!/skyrim\.net|oculory\/(?:settings|about)/i.test(rawText)) return;
    style();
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
        f.appendChild(anchor(full, norm, matched, suppressed));
        if (trail) f.appendChild(document.createTextNode(trail));
        if (!suppressed && closeBr) f.appendChild(document.createTextNode('>'));
        last = m.index + m[0].length;
      }
      if (f) {
        f.appendChild(document.createTextNode(s.slice(last)));
        t.parentNode.replaceChild(f, t);
      }
    });
  }

  function showBadge(el, info, pinIt) {
    if (!el || !info || !info.id) return;
    var key = 'skyrim.net/skybook/group/' + String(info.id).toLowerCase();
    var url = 'http://' + key;
    var meta = {
      url: url, norm: key, site: 'SkyBook', kind: 'badge',
      id: info.id, badge: info.id, tag: info.tag || info.id,
      color: info.color || '#e0c072',
      title: info.label || info.id,
      memberLine: info.who ? (info.who + (info.rank ? ' \u00b7 ' + info.rank : ' \u00b7 Member')) : ''
    };
    showFor(el, key, url, !!pinIt, meta);
  }

  return {
    init: function (o, a) { if (o) openFn = o; if (a) askFn = a; },
    setBadgeIcons: function (fn) { if (typeof fn === 'function') badgeIconFn = fn; },
    set: set,
    link: link,
    showBadge: showBadge,
    hideSoon: hideSoon,
    hide: function () { hideNow(true); },
    isPinned: function () { return pinned; },
    norm: normUrl
  };
})();
