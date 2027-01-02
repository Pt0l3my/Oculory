// ===================================================================================================================
// SkyTube (2.1.0; 2.2.1; 2.10.0: SkyTube Music with 50x50 auto vinyl cover studio, synced karaoke lyrics, and
// 1.0-5.0 partial-decimal star ratings across both Shorts and Music).
// Routes: { p: 'tube' } with v: 'trend', 'friends', 'liked', 'music', 'song' (id), 'tag' (tag), 'search' (q),
// 'ch' (who, sort), 'short' (id); no v: the front page.
// ===================================================================================================================
let tubeMini = false, tubeWide = false;
let musicFilter = 'all';        // 'all' | 'top' | 'ballad' | 'metal' | 'shanty' | 'synth'
let musicLyricsFull = false;    // false = live synced karaoke lyrics, true = full lyrics view
let musicMuted = false, musicLoop = false, musicShuffle = false;
const TI = (d, s) => `<svg viewBox="0 0 24 24" width="${s || 24}" height="${s || 24}" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${d}</svg>`;
const TICON = {
  menu: '<path d="M4 7h16M4 12h16M4 17h16"/>', search: '<circle cx="11" cy="11" r="6"/><path d="M15.5 15.5L20 20"/>',
  home: '<path d="M4 11.2L12 4l8 7.2V20h-5.5v-5.5h-5V20H4z"/>', reel: '<rect x="6.5" y="3.5" width="11" height="17" rx="3"/><path d="M10.6 9.2v5.6l4.4-2.8z"/>',
  music: '<path d="M9 18V5l12-2v13"/><circle cx="6" cy="18" r="3"/><circle cx="18" cy="16" r="3"/>',
  play: '<path d="M7 5v14l12-7z" fill="currentColor" stroke="none"/>',
  pause: '<rect x="6" y="5" width="4" height="14" rx="1" fill="currentColor" stroke="none"/><rect x="14" y="5" width="4" height="14" rx="1" fill="currentColor" stroke="none"/>',
  shuffle: '<path d="M16 3h5v5M4 20L21 3M21 16v5h-5M15 15l6 6M4 4l5 5"/>',
  loop: '<path d="M17 2l4 4-4 4"/><path d="M3 11V9a4 4 0 014-4h14"/><path d="M7 22l-4-4 4-4"/><path d="M21 13v2a4 4 0 01-4 4H3"/>',
  trend: '<path d="M12 3.5c.6 3.4 5 5 5 10a5 5 0 01-10 0c0-2 1-3.2 2-4 .3 1.4 1 2 1.6 2 .5-2.8-.4-5 1.4-8z"/>',
  friends: '<circle cx="9" cy="8.5" r="3.2"/><path d="M3 19.5c.5-3.7 3-5.5 6-5.5s5.5 1.8 6 5.5M16 5.8a3 3 0 010 5.6M17.5 14.5c2 .7 3.2 2.4 3.5 5"/>',
  liked: '<path d="M12 19.5C6 15.5 3.8 12.5 3.8 9.3A4.2 4.2 0 0112 7.8a4.2 4.2 0 018.2 1.5c0 3.2-2.2 6.2-8.2 10.2z"/>',
  up: '<path d="M7.5 10.5V20H4.8a1 1 0 01-1-1v-7.5a1 1 0 011-1zM7.5 10.5L11.4 4c1.5 0 2.5 1.1 2.2 2.6L13 9.7h5.3a1.7 1.7 0 011.7 2.1l-1.5 6.7A2 2 0 0116.5 20h-9"/>',
  sound: '<path d="M4.5 9.5v5h3.3L12.5 19V5L7.8 9.5z"/><path d="M15.8 9a4.2 4.2 0 010 6M18.3 6.5a7.7 7.7 0 010 11"/>', mute: '<path d="M4.5 9.5v5h3.3L12.5 19V5L7.8 9.5z"/><path d="M16 9.5l5 5M21 9.5l-5 5"/>',
  again: '<path d="M5.5 9.5A7.2 7.2 0 1112 19.2a7.2 7.2 0 01-6.7-4.5M5 4.8v4.9h4.9"/>', prev: '<path d="M12 19V5M5.5 11.5L12 5l6.5 6.5"/>', next: '<path d="M12 5v14M5.5 12.5L12 19l6.5-6.5"/>',
  share: '<path d="M4 12v7a1 1 0 001 1h14a1 1 0 001-1v-7M16 6l-4-4-4 4M12 2v13"/>',
  copy: '<rect x="9" y="9" width="11" height="11" rx="2"/><path d="M5 15H4a1 1 0 01-1-1V4a1 1 0 011-1h10a1 1 0 011 1v1"/>',
  walk: '<circle cx="13" cy="4.8" r="1.8"/><path d="M12.5 8.5l-1 6 3 2.3 1 3.7M11.5 14.5L9 20.5M8.5 12l1.2-3 2.8-.6 2 2.6 2.5.7"/>',
};
const tubeIcon = (k, s) => TI(TICON[k] || '', s);
function fmtViews(n) { n = n || 0; return n >= 1e6 ? (n / 1e6).toFixed(1) + 'M' : n >= 1000 ? (n / 1000).toFixed(n >= 10000 ? 0 : 1) + 'K' : String(n); }
const madeAgo = s => { const t = ago((s.made || 0) * 1000); return !t || t === 'just now' ? t : t + ' ago'; };
const durOf = s => { const n = Math.max(1, Math.round(s.secs || 0)); return Math.floor(n / 60) + ':' + String(n % 60).padStart(2, '0'); };
const fmtSec = sec => { const n = Math.max(0, Math.floor(sec || 0)); return Math.floor(n / 60) + ':' + String(n % 60).padStart(2, '0'); };

// ---- 2.10.0: 1.0-5.0 Partial-Decimal Star Ratings (Music & Shorts) -------------------------------------------------
function starGlyphsHtml(val) {
  const r = Math.max(0, Math.min(5, Number(val) || 0));
  let out = '<span class="st-stars" aria-hidden="true">';
  for (let k = 1; k <= 5; k++) {
    const pct = Math.max(0, Math.min(100, Math.round((r - (k - 1)) * 100)));
    out += `<span class="st-star"><i class="bg">\u2605</i><i class="fg" style="width:${pct}%">\u2605</i></span>`;
  }
  return out + '</span>';
}
function starBadge(avg, cnt) {
  const r = Number(avg) || 0;
  if (!cnt || r <= 0) return `<span class="st-badge none">\u2606 Unrated</span>`;
  return `<span class="st-badge" title="${r.toFixed(1)} / 5.0 from ${cnt} rating${cnt === 1 ? '' : 's'}">${starGlyphsHtml(r)}<b>${r.toFixed(1)}</b><small>(${cnt})</small></span>`;
}
function starRater(avg, cnt, my, act, id) {
  const r = Number(avg) || 0, curVal = my > 0 ? Number(my) : (r > 0 ? r : 4.5);
  return `<div class="st-rater" data-rate-act="${esc(act)}" data-rate-id="${esc(id)}">
    <div class="st-rater-top">
      <div class="st-rater-avg">${starGlyphsHtml(r)}<strong>${r > 0 ? r.toFixed(1) : '\u2014'}</strong><span>/ 5.0${cnt ? ' \u00b7 ' + plural(cnt, 'rating') : ' \u00b7 no ratings yet'}</span></div>
      ${my > 0 ? `<span class="st-mine">Your rating: <b>${Number(my).toFixed(1)} \u2605</b></span>` : '<span class="st-mine">Rate 1.0\u20135.0</span>'}
    </div>
    <div class="st-rater-ctl">
      <div class="st-pick" data-act="starPick" data-rate-act="${esc(act)}" data-id="${esc(id)}" title="Click anywhere across the stars to rate to 0.1 precision">${starGlyphsHtml(curVal)}</div>
      <input class="st-slider" type="range" min="1.0" max="5.0" step="0.1" value="${curVal.toFixed(1)}" data-rate-slider="1" aria-label="Star rating">
      <span class="st-val">${curVal.toFixed(1)}</span>
      <button type="button" class="st-btn" data-act="${esc(act)}" data-id="${esc(id)}">Rate</button>
    </div>
  </div>`;
}

// a short upright, as on a shelf, on Skyrim.net's front page and on SkyBook
function shortThumb(s, who) {
  const sb = s.starCount ? `<span class="st-pill-ov">\u2605 ${Number(s.stars || 0).toFixed(1)}</span>` : '';
  return `<div class="sthumb" data-key="sthumb:${esc(s.id)}" data-go="short:${esc(s.id)}"><img src="${esc(s.thumb)}" alt=""><span class="views">\u25B6 ${fmtViews(s.views)}</span><span class="dur">${durOf(s)}</span>${sb}<div class="cap">${esc(s.title)}</div>${who ? `<small>${esc(s.who)}</small>` : ''}</div>`;
}
const chGo = who => `data-go="tube:ch:${encodeURIComponent(who)}"`;
// a card of the front page: the short on a wide frame, blurred out to its sides, and below it who, what and when
function tubeCard(s, noWho) {
  return `<div class="vcard" data-key="vcard:${esc(s.id)}" data-go="short:${esc(s.id)}"><div class="vt"><img class="bg" src="${esc(s.thumb)}" alt=""><img class="fg" src="${esc(s.thumb)}" alt=""><span class="dur">${durOf(s)}</span></div>
    <div class="vm">${noWho ? '' : `<span class="va" ${chGo(s.who)}>${av(s.who, 36)}</span>`}<div><b class="vtl">${esc(s.title)}</b>${noWho ? '' : `<span class="vw" ${chGo(s.who)}>${nt(s.who, { badge: false })}</span>`}<span class="vs">${fmtViews(s.views)} views${madeAgo(s) ? ' \u00b7 ' + esc(madeAgo(s)) : ''}</span>${starBadge(s.stars, s.starCount)}</div></div></div>`;
}
// a row beside the player
function tubeRow(s) {
  return `<div class="vrow" data-key="vrow:${esc(s.id)}" data-go="short:${esc(s.id)}"><div class="vt"><img class="fg" src="${esc(s.thumb)}" alt=""><span class="dur">${durOf(s)}</span></div><div><b class="vtl">${esc(s.title)}</b><span class="vw">${esc(s.who)}</span><span class="vs">${fmtViews(s.views)} views${madeAgo(s) ? ' \u00b7 ' + esc(madeAgo(s)) : ''}</span>${s.starCount ? `<span class="vs st-mini">\u2605 ${Number(s.stars || 0).toFixed(1)} (${s.starCount})</span>` : ''}</div></div>`;
}
const tubeHeat = s => (s.views || 0) * (1 + 0.04 * ((s.likes || 0) - (s.dislikes || 0))) / Math.pow(Math.max(1, (Date.now() / 1000 - (s.made || 0)) / 86400) + 1, 0.6);
const byHeat = list => [...list].sort((a, b) => tubeHeat(b) - tubeHeat(a));
const isFriend = who => friendRel(who) === 'friends';
function creators() {   // who films or records music, the most watched/played first
  const m = new Map();
  S.shorts.forEach(s => { const k = lower(s.who), c = m.get(k) || { who: s.who, n: 0, views: 0 }; c.n++; c.views += s.views || 0; m.set(k, c); });
  (S.songs || []).forEach(s => { const k = lower(s.who), c = m.get(k) || { who: s.who, n: 0, views: 0 }; c.n++; c.views += s.plays || 0; m.set(k, c); });
  return [...m.values()].sort((a, b) => b.views - a.views);
}
function tubeTags() {   // what the shorts are tagged with, the commonest first
  const m = new Map();
  S.shorts.forEach(s => (s.tags || []).forEach(t => { const k = lower(t); const c = m.get(k) || { t, n: 0 }; c.n++; m.set(k, c); }));
  return [...m.values()].sort((a, b) => b.n - a.n).map(c => c.t);
}
const hasTag = (s, tag) => (s.tags || []).some(t => lower(t) === lower(tag));
function tubeFind(q) {
  const words = lower(q).split(/\s+/).filter(Boolean);
  return S.shorts.filter(s => { const all = lower([s.title, s.who, s.place, s.line, (s.tags || []).join(' ')].join(' ')); return words.every(w => all.includes(w)); });
}
function musicFind(q) {
  const words = lower(q).split(/\s+/).filter(Boolean);
  return (S.songs || []).filter(s => { const all = lower([s.title, s.who, s.genre, s.instrument, s.place, s.hold, s.eventSummary].join(' ')); return words.every(w => all.includes(w)); });
}

// ===================================================================================================================
// 2.10.0: 50x50 Auto Vinyl Cover Studio (50 procedural album backgrounds x 50 vinyl typography styles + composer
// portrait cutout + 12 meme/instrument pose overlays + vinyl ring-wear & Bards College / Explicit stickers).
// ===================================================================================================================
const vinylCache = new Map();
const vinylImgCache = new Map();
function vRng(seed) {
  let x = (seed >>> 0) || 1337;
  return () => { x ^= x << 13; x ^= x >>> 17; x ^= x << 5; return (x >>> 0) / 4294967296; };
}
function vHash(str) {
  let h = 2166136261 >>> 0;
  for (let i = 0; i < str.length; i++) { h ^= str.charCodeAt(i); h = Math.imul(h, 16777619) >>> 0; }
  return h;
}
const BG_PALETTES = [
  ['#120826', '#2b0f54', '#ff2e97', '#00f0ff', '#ffe66d'],
  ['#0b0404', '#380909', '#c91c1c', '#ff7b00', '#f5e6d3'],
  ['#07171f', '#103547', '#2be8a5', '#52b2ff', '#d6fff4'],
  ['#1d0c2e', '#59165e', '#ff5e3a', '#ffd000', '#38f9d7'],
  ['#171614', '#2e2b26', '#d63e2f', '#e8d8b5', '#78909c'],
  ['#14110b', '#302512', '#d4a64a', '#f7df99', '#8a5a18'],
  ['#0c060e', '#2c0b1e', '#ff3b1f', '#ff9d2e', '#a438ff'],
  ['#14110c', '#3b2c15', '#c89232', '#64d2ff', '#f3ddb0'],
  ['#070a1c', '#1c1847', '#7b5cff', '#ff77c8', '#bfe4ff'],
  ['#1a1008', '#42220c', '#e07a22', '#ffcb6b', '#f2e0c4'],
];
function drawVinylBg(ctx, W, bgStyle, rng) {
  const family = Math.floor(bgStyle / 5) % 10;
  const variant = bgStyle % 5;
  const pal = BG_PALETTES[(family + variant) % BG_PALETTES.length];
  const [c0, c1, c2, c3, c4] = [pal[0], pal[1], pal[2 + (variant % 3)], pal[2 + ((variant + 1) % 3)], pal[2 + ((variant + 2) % 3)]];
  const g = ctx.createLinearGradient(0, 0, variant % 2 ? W : 0, W);
  g.addColorStop(0, c0); g.addColorStop(0.55, c1); g.addColorStop(1, c0);
  ctx.fillStyle = g; ctx.fillRect(0, 0, W, W);

  ctx.save();
  if (family === 0) { // 80s Outrun Synthgrid
    const sunY = W * (0.36 + variant * 0.03), sunR = W * 0.24;
    const sg = ctx.createLinearGradient(0, sunY - sunR, 0, sunY + sunR);
    sg.addColorStop(0, c4); sg.addColorStop(0.5, c2); sg.addColorStop(1, c1);
    ctx.fillStyle = sg; ctx.beginPath(); ctx.arc(W / 2, sunY, sunR, 0, Math.PI * 2); ctx.fill();
    ctx.fillStyle = c0;
    for (let y = sunY + 4; y < sunY + sunR; y += 14) ctx.fillRect(W / 2 - sunR, y, sunR * 2, 3 + (y - sunY) * 0.04);
    ctx.strokeStyle = c3; ctx.globalAlpha = 0.65; ctx.lineWidth = 1.6;
    const hy = W * 0.56;
    for (let i = 0; i < 12; i++) { const y = hy + Math.pow(i / 11, 1.8) * (W - hy); ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(W, y); ctx.stroke(); }
    for (let i = -8; i <= 8; i++) { ctx.beginPath(); ctx.moveTo(W / 2 + i * 24, hy); ctx.lineTo(W / 2 + i * 165, W); ctx.stroke(); }
  } else if (family === 1) { // Heavy Metal Blood & Lightning
    const rg = ctx.createRadialGradient(W * 0.5, W * 0.4, 20, W * 0.5, W * 0.5, W * 0.65);
    rg.addColorStop(0, c2); rg.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.globalAlpha = 0.45; ctx.fillStyle = rg; ctx.fillRect(0, 0, W, W); ctx.globalAlpha = 1;
    for (let b = 0; b < 4 + variant; b++) {
      let x = rng() * W, y = 0;
      ctx.strokeStyle = b % 2 ? c4 : c3; ctx.lineWidth = b % 2 ? 3.5 : 1.8; ctx.shadowColor = c2; ctx.shadowBlur = 14;
      ctx.beginPath(); ctx.moveTo(x, y);
      while (y < W) { x += (rng() - 0.5) * 62; y += 22 + rng() * 32; ctx.lineTo(x, y); }
      ctx.stroke();
    }
    ctx.shadowBlur = 0;
  } else if (family === 2) { // Nordic Aurora Borealis
    for (let r = 0; r < 5; r++) {
      const ag = ctx.createLinearGradient(0, W * 0.08, W, W * 0.65);
      ag.addColorStop(0, 'rgba(0,0,0,0)'); ag.addColorStop(0.5, r % 2 ? c2 : c3); ag.addColorStop(1, 'rgba(0,0,0,0)');
      ctx.fillStyle = ag; ctx.globalAlpha = 0.34;
      ctx.beginPath(); ctx.moveTo(0, W * (0.2 + r * 0.09));
      for (let x = 0; x <= W; x += 32) ctx.lineTo(x, W * (0.2 + r * 0.08) + Math.sin(x * 0.015 + r + variant) * 44);
      ctx.lineTo(W, W * 0.78); ctx.lineTo(0, W * 0.78); ctx.closePath(); ctx.fill();
    }
    ctx.globalAlpha = 0.92; ctx.fillStyle = '#060a10';
    ctx.beginPath(); ctx.moveTo(0, W);
    for (let x = 0; x <= W; x += 48) ctx.lineTo(x, W * 0.74 - Math.abs(Math.sin(x * 0.012 + variant)) * 90);
    ctx.lineTo(W, W); ctx.closePath(); ctx.fill();
  } else if (family === 3) { // 70s Psychedelic Swirl
    ctx.translate(W / 2, W / 2);
    const rays = 14 + variant * 4;
    for (let i = 0; i < rays; i++) {
      const a0 = (i / rays) * Math.PI * 2, a1 = ((i + 0.5) / rays) * Math.PI * 2;
      ctx.fillStyle = i % 3 === 0 ? c2 : i % 3 === 1 ? c3 : c4; ctx.globalAlpha = 0.42;
      ctx.beginPath(); ctx.moveTo(0, 0); ctx.arc(0, 0, W * 0.85, a0, a1); ctx.closePath(); ctx.fill();
    }
    for (let r = 36; r < W * 0.65; r += 28) {
      ctx.strokeStyle = c4; ctx.globalAlpha = 0.25; ctx.lineWidth = 4;
      ctx.beginPath(); ctx.arc(0, 0, r, 0, Math.PI * 2); ctx.stroke();
    }
  } else if (family === 4) { // Grunge Halftone Poster
    ctx.fillStyle = c2; ctx.globalAlpha = 0.22;
    for (let y = 12; y < W; y += 18) for (let x = 12; x < W; x += 18) {
      const rad = 2.5 + ((x + y + variant * 40) % 90) * 0.06;
      ctx.beginPath(); ctx.arc(x, y, rad, 0, Math.PI * 2); ctx.fill();
    }
    ctx.globalAlpha = 0.35; ctx.fillStyle = c3;
    ctx.save(); ctx.rotate(-0.18 + variant * 0.07); ctx.fillRect(-60, W * 0.34, W + 120, 88); ctx.restore();
  } else if (family === 5) { // Imperial Gold Marble
    for (let k = 0; k < 24; k++) {
      ctx.strokeStyle = k % 3 === 0 ? c4 : c2; ctx.globalAlpha = 0.16 + rng() * 0.22; ctx.lineWidth = 1.5 + rng() * 5;
      ctx.beginPath(); let x = rng() * W, y = rng() * W; ctx.moveTo(x, y);
      for (let s = 0; s < 6; s++) { x += (rng() - 0.5) * 140; y += (rng() - 0.5) * 140; ctx.quadraticCurveTo(x + 20, y - 20, x, y); }
      ctx.stroke();
    }
    ctx.globalAlpha = 0.72; ctx.strokeStyle = c4; ctx.lineWidth = 4; ctx.strokeRect(20, 20, W - 40, W - 40);
    ctx.lineWidth = 1.5; ctx.strokeRect(30, 30, W - 60, W - 60);
  } else if (family === 6) { // Daedric Oblivion Void
    const rg = ctx.createRadialGradient(W / 2, W / 2, 10, W / 2, W / 2, W * 0.6);
    rg.addColorStop(0, c2); rg.addColorStop(0.5, c1); rg.addColorStop(1, c0);
    ctx.fillStyle = rg; ctx.fillRect(0, 0, W, W);
    ctx.strokeStyle = c3; ctx.globalAlpha = 0.55; ctx.lineWidth = 2.5;
    for (let r = 80; r <= 230; r += 48) { ctx.beginPath(); ctx.arc(W / 2, W / 2, r, 0, Math.PI * 2); ctx.stroke(); }
    for (let k = 0; k < 48; k++) { ctx.fillStyle = k % 2 ? c3 : c4; ctx.globalAlpha = 0.5 + rng() * 0.5; ctx.fillRect(rng() * W, rng() * W, 3 + rng() * 5, 3 + rng() * 5); }
  } else if (family === 7) { // Dwemer Brass Clockwork
    ctx.strokeStyle = c3; ctx.globalAlpha = 0.16; ctx.lineWidth = 1;
    for (let i = 0; i < W; i += 24) { ctx.beginPath(); ctx.moveTo(i, 0); ctx.lineTo(i, W); ctx.stroke(); ctx.beginPath(); ctx.moveTo(0, i); ctx.lineTo(W, i); ctx.stroke(); }
    const gear = (cx, cy, r, teeth, col) => {
      ctx.save(); ctx.translate(cx, cy); ctx.strokeStyle = col; ctx.globalAlpha = 0.45; ctx.lineWidth = 3;
      ctx.beginPath();
      for (let i = 0; i < teeth * 2; i++) {
        const a = (i / (teeth * 2)) * Math.PI * 2, rad = i % 2 ? r : r + 11;
        ctx[i ? 'lineTo' : 'moveTo'](Math.cos(a) * rad, Math.sin(a) * rad);
      }
      ctx.closePath(); ctx.stroke(); ctx.beginPath(); ctx.arc(0, 0, r * 0.45, 0, Math.PI * 2); ctx.stroke(); ctx.restore();
    };
    gear(W * 0.2, W * 0.25, 68, 12, c2); gear(W * 0.82, W * 0.72, 92, 16, c4); gear(W * 0.78, W * 0.22, 46, 10, c3);
  } else if (family === 8) { // Sovngarde Starfield Nebula
    for (let n = 0; n < 5; n++) {
      const nx = rng() * W, ny = rng() * W, nr = 120 + rng() * 140;
      const ng = ctx.createRadialGradient(nx, ny, 8, nx, ny, nr);
      ng.addColorStop(0, n % 2 ? c2 : c3); ng.addColorStop(1, 'rgba(0,0,0,0)');
      ctx.fillStyle = ng; ctx.globalAlpha = 0.45; ctx.fillRect(0, 0, W, W);
    }
    ctx.globalAlpha = 0.9;
    for (let s = 0; s < 95; s++) {
      ctx.fillStyle = s % 5 === 0 ? c4 : '#fff';
      const sz = s % 9 === 0 ? 3 : 1.4;
      ctx.beginPath(); ctx.arc(rng() * W, rng() * W, sz, 0, Math.PI * 2); ctx.fill();
    }
  } else { // Tavern Hearth Woodcut
    ctx.translate(W / 2, W * 0.52);
    for (let i = 0; i < 24; i++) {
      const a0 = (i / 24) * Math.PI * 2, a1 = ((i + 0.45) / 24) * Math.PI * 2;
      ctx.fillStyle = i % 2 ? c2 : c3; ctx.globalAlpha = 0.25;
      ctx.beginPath(); ctx.moveTo(0, 0); ctx.arc(0, 0, W * 0.85, a0, a1); ctx.closePath(); ctx.fill();
    }
  }
  ctx.restore();
}

function drawInstrumentOverlay(ctx, W, inst, poseStyle) {
  const k = lower(inst || 'lute');
  ctx.save();
  const side = poseStyle % 2 === 0 ? 1 : -1;
  ctx.translate(W * (0.5 + side * 0.25), W * 0.62);
  ctx.rotate(side * (0.28 + (poseStyle % 4) * 0.08));
  ctx.shadowColor = 'rgba(0,0,0,0.75)'; ctx.shadowBlur = 14;
  if (k.includes('flute') || k.includes('horn')) {
    ctx.fillStyle = '#e8c47a'; ctx.strokeStyle = '#3b240b'; ctx.lineWidth = 3;
    ctx.beginPath(); ctx.roundRect(-12, -92, 24, 184, 10); ctx.fill(); ctx.stroke();
    ctx.fillStyle = '#2a1806';
    for (let y = -45; y <= 55; y += 20) { ctx.beginPath(); ctx.arc(0, y, 4.5, 0, Math.PI * 2); ctx.fill(); }
  } else if (k.includes('drum')) {
    ctx.fillStyle = '#7c431d'; ctx.strokeStyle = '#f2d399'; ctx.lineWidth = 5;
    ctx.beginPath(); ctx.arc(0, 0, 58, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
    ctx.fillStyle = '#e5cfa0'; ctx.beginPath(); ctx.arc(0, 0, 44, 0, Math.PI * 2); ctx.fill();
    ctx.strokeStyle = '#3c1e0c'; ctx.lineWidth = 6;
    ctx.beginPath(); ctx.moveTo(-48, -58); ctx.lineTo(44, 52); ctx.moveTo(48, -58); ctx.lineTo(-44, 52); ctx.stroke();
  } else { // Nordic Lute
    ctx.fillStyle = '#9c5624'; ctx.strokeStyle = '#f3d18c'; ctx.lineWidth = 4;
    ctx.beginPath(); ctx.ellipse(0, 26, 46, 58, 0, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
    ctx.fillStyle = '#361a08'; ctx.beginPath(); ctx.arc(0, 24, 16, 0, Math.PI * 2); ctx.fill();
    ctx.fillStyle = '#5c3112'; ctx.fillRect(-10, -96, 20, 74); ctx.strokeRect(-10, -96, 20, 74);
    ctx.strokeStyle = '#f7e5b7'; ctx.lineWidth = 1.4;
    for (let sx = -5; sx <= 5; sx += 3.3) { ctx.beginPath(); ctx.moveTo(sx, -92); ctx.lineTo(sx, 54); ctx.stroke(); }
  }
  ctx.restore();
}

function drawComposerPose(ctx, W, song, img) {
  const pose = (song.poseStyle || 0) % 12;
  const cx = W * 0.5, cy = W * 0.53, r = W * (pose % 3 === 0 ? 0.25 : 0.23);
  ctx.save();
  // Pose-specific meme halo / stage framing behind composer
  if (pose === 1 || pose === 7) { // Comic starburst behind composer
    ctx.translate(cx, cy); ctx.fillStyle = 'rgba(255,212,72,0.85)';
    ctx.beginPath();
    for (let i = 0; i < 24; i++) {
      const a = (i / 24) * Math.PI * 2, rad = i % 2 ? r * 1.15 : r * 1.42;
      ctx[i ? 'lineTo' : 'moveTo'](Math.cos(a) * rad, Math.sin(a) * rad);
    }
    ctx.closePath(); ctx.fill();
    ctx.translate(-cx, -cy);
  } else if (pose === 2 || pose === 8) { // Neon spotlight ring
    ctx.strokeStyle = '#00f0ff'; ctx.lineWidth = 8; ctx.shadowColor = '#ff2e97'; ctx.shadowBlur = 24;
    ctx.beginPath(); ctx.arc(cx, cy, r + 10, 0, Math.PI * 2); ctx.stroke(); ctx.shadowBlur = 0;
  } else if (pose === 4 || pose === 10) { // Polaroid tilted sleeve
    ctx.translate(cx, cy); ctx.rotate(pose === 4 ? -0.11 : 0.11);
    ctx.fillStyle = '#f5f1e6'; ctx.shadowColor = 'rgba(0,0,0,0.65)'; ctx.shadowBlur = 20;
    ctx.fillRect(-r - 16, -r - 16, (r + 16) * 2, (r + 16) * 2 + 28);
    ctx.shadowBlur = 0; ctx.translate(-cx, -cy);
  }
  ctx.translate(cx, cy);
  if (pose % 4 === 1) ctx.rotate(-0.08);
  else if (pose % 4 === 3) ctx.rotate(0.08);
  ctx.beginPath();
  if (pose === 4 || pose === 10) ctx.rect(-r, -r, r * 2, r * 2);
  else if (pose === 5 || pose === 11) { ctx.moveTo(0, -r * 1.15); ctx.lineTo(r * 1.15, 0); ctx.lineTo(0, r * 1.15); ctx.lineTo(-r * 1.15, 0); ctx.closePath(); }
  else ctx.arc(0, 0, r, 0, Math.PI * 2);
  ctx.save(); ctx.clip();
  if (img && img.complete && img.naturalWidth) {
    const s = Math.max((r * 2.2) / img.naturalWidth, (r * 2.2) / img.naturalHeight);
    ctx.drawImage(img, -img.naturalWidth * s / 2, -img.naturalHeight * s / 2, img.naturalWidth * s, img.naturalHeight * s);
  } else {
    ctx.fillStyle = '#252130'; ctx.fillRect(-r, -r, r * 2, r * 2);
    ctx.fillStyle = '#ffd578'; ctx.font = '800 84px Georgia,serif'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
    ctx.fillText(initials(song.who), 0, 4);
  }
  ctx.restore();
  ctx.strokeStyle = 'rgba(255,240,200,0.85)'; ctx.lineWidth = 4; ctx.stroke();
  // Meme stage sunglasses on pose 3 & 9!
  if (pose === 3 || pose === 9) {
    ctx.fillStyle = '#09090d'; ctx.strokeStyle = '#ffcf56'; ctx.lineWidth = 2.5;
    ctx.fillRect(-52, -32, 42, 20); ctx.strokeRect(-52, -32, 42, 20);
    ctx.fillRect(10, -32, 42, 20); ctx.strokeRect(10, -32, 42, 20);
    ctx.beginPath(); ctx.moveTo(-10, -24); ctx.lineTo(10, -24); ctx.stroke();
  }
  ctx.restore();
  drawInstrumentOverlay(ctx, W, song.instrument, pose);
}

function drawVinylTypography(ctx, W, song) {
  const ts = (song.textStyle || 0) % 50;
  const family = Math.floor(ts / 5), variant = ts % 5;
  const title = String(song.title || 'Untitled Ballad').trim();
  const artist = String(song.who || 'Skyrim Bard').trim();
  const sub = [song.genre, song.hold || song.place].filter(Boolean).join(' \u00b7 ');
  const colors = [
    ['#ffe799', '#ff5436', '#160909'],
    ['#00f5ff', '#ff2e97', '#0c0620'],
    ['#ffffff', '#e8b95a', '#0a0a0d'],
    ['#b8ff6b', '#ff8c2e', '#11160d'],
    ['#ffd1f2', '#7a5cff', '#140b24'],
  ][variant];
  const [fg, acc, stroke] = colors;

  ctx.save();
  ctx.textAlign = 'center';
  const words = title.split(/\s+/);
  const lines = [];
  let curL = '';
  words.forEach(w => {
    if ((curL + ' ' + w).trim().length > 16 && curL) { lines.push(curL); curL = w; }
    else curL = (curL + ' ' + w).trim();
  });
  if (curL) lines.push(curL);
  const topLines = lines.slice(0, 2);

  if (family === 0) { // 80s Chrome Heavy Metal
    ctx.font = 'italic 900 44px Impact,"Arial Black",sans-serif';
    topLines.forEach((ln, idx) => {
      const y = 62 + idx * 46;
      const mg = ctx.createLinearGradient(0, y - 34, 0, y + 6);
      mg.addColorStop(0, '#fff'); mg.addColorStop(0.45, fg); mg.addColorStop(0.55, stroke); mg.addColorStop(1, acc);
      ctx.lineWidth = 8; ctx.strokeStyle = stroke; ctx.strokeText(ln.toUpperCase(), W / 2, y, W - 40);
      ctx.fillStyle = mg; ctx.fillText(ln.toUpperCase(), W / 2, y, W - 40);
    });
  } else if (family === 1) { // Gothic Bardic Lore
    ctx.font = '700 38px Georgia,"Times New Roman",serif';
    ctx.shadowColor = '#000'; ctx.shadowBlur = 12;
    topLines.forEach((ln, idx) => {
      const y = 58 + idx * 42;
      ctx.lineWidth = 5; ctx.strokeStyle = '#090705'; ctx.strokeText(ln, W / 2, y, W - 44);
      ctx.fillStyle = fg; ctx.fillText(ln, W / 2, y, W - 44);
    });
    ctx.strokeStyle = acc; ctx.lineWidth = 2; ctx.beginPath(); ctx.moveTo(76, 114); ctx.lineTo(W - 76, 114); ctx.stroke();
  } else if (family === 2) { // Punk Ransom Zine
    topLines.forEach((ln, idx) => {
      ctx.save(); ctx.translate(W / 2, 56 + idx * 48); ctx.rotate(idx % 2 ? 0.04 : -0.05);
      ctx.fillStyle = idx % 2 ? acc : fg; ctx.fillRect(-W * 0.43, -24, W * 0.86, 42);
      ctx.font = '900 30px Impact,sans-serif'; ctx.fillStyle = '#0c0b0e';
      ctx.fillText(ln.toUpperCase(), 0, 8, W * 0.82); ctx.restore();
    });
  } else if (family === 3) { // 70s Psychedelic Bubble
    ctx.font = '900 40px "Trebuchet MS","Arial Black",sans-serif';
    topLines.forEach((ln, idx) => {
      const y = 62 + idx * 46;
      ctx.fillStyle = acc; ctx.fillText(ln, W / 2 + 5, y + 5, W - 40);
      ctx.lineWidth = 6; ctx.strokeStyle = stroke; ctx.strokeText(ln, W / 2, y, W - 40);
      ctx.fillStyle = fg; ctx.fillText(ln, W / 2, y, W - 40);
    });
  } else if (family === 4) { // Synthwave Laser Chrome
    ctx.font = 'italic 800 40px "Segoe UI",sans-serif';
    ctx.shadowColor = acc; ctx.shadowBlur = 18;
    topLines.forEach((ln, idx) => {
      const y = 62 + idx * 44;
      ctx.fillStyle = fg; ctx.fillText(ln.toUpperCase(), W / 2, y, W - 40);
    });
  } else if (family === 5) { // Tavern Woodblock Broadside
    ctx.fillStyle = 'rgba(18,12,6,0.84)'; ctx.strokeStyle = acc; ctx.lineWidth = 3;
    ctx.fillRect(26, 20, W - 52, 96); ctx.strokeRect(26, 20, W - 52, 96);
    ctx.font = '700 34px Georgia,serif'; ctx.fillStyle = fg;
    topLines.forEach((ln, idx) => ctx.fillText(ln, W / 2, 60 + idx * 38, W - 76));
  } else if (family === 6) { // Blue Note Jazz Asymmetric
    ctx.textAlign = 'left'; ctx.font = '900 42px "Segoe UI",Arial,sans-serif';
    topLines.forEach((ln, idx) => {
      ctx.fillStyle = idx === 0 ? fg : acc;
      ctx.shadowColor = '#000'; ctx.shadowBlur = 10;
      ctx.fillText(ln.toLowerCase(), 28, 60 + idx * 44, W - 56);
    });
  } else if (family === 7) { // 90s Grunge Stencil
    ctx.font = '900 38px Consolas,monospace';
    topLines.forEach((ln, idx) => {
      const y = 60 + idx * 42;
      ctx.fillStyle = 'rgba(0,0,0,0.65)'; ctx.fillRect(26, y - 30, W - 52, 36);
      ctx.fillStyle = fg; ctx.fillText(ln.toUpperCase(), W / 2, y, W - 64);
    });
  } else if (family === 8) { // Classical Imperial Gold
    ctx.font = '700 32px Georgia,serif';
    ctx.shadowColor = '#000'; ctx.shadowBlur = 8; ctx.fillStyle = fg;
    topLines.forEach((ln, idx) => ctx.fillText(ln.toUpperCase().split('').join(' '), W / 2, 56 + idx * 38, W - 44));
  } else { // Indie Minimal Polaroid
    ctx.fillStyle = 'rgba(10,12,18,0.72)'; ctx.fillRect(0, 0, W, 110);
    ctx.font = '800 34px "Segoe UI",sans-serif'; ctx.fillStyle = '#fff';
    topLines.forEach((ln, idx) => ctx.fillText(ln, W / 2, 52 + idx * 38, W - 40));
  }
  ctx.restore();

  // Artist & Genre bottom strip
  ctx.save();
  const bgBar = ctx.createLinearGradient(0, W - 108, 0, W);
  bgBar.addColorStop(0, 'rgba(0,0,0,0)'); bgBar.addColorStop(0.45, 'rgba(0,0,0,0.78)'); bgBar.addColorStop(1, 'rgba(0,0,0,0.92)');
  ctx.fillStyle = bgBar; ctx.fillRect(0, W - 108, W, 108);
  ctx.textAlign = 'center';
  ctx.font = '800 26px var(--ui),sans-serif'; ctx.fillStyle = '#ffffff';
  ctx.fillText(artist.toUpperCase(), W / 2, W - 44, W - 44);
  if (sub) {
    ctx.font = '600 15px var(--ui),sans-serif'; ctx.fillStyle = fg;
    ctx.fillText(sub, W / 2, W - 18, W - 48);
  }
  ctx.restore();

  // Vinyl ring-wear patina + parental advisory / Bards College stamp
  ctx.save();
  ctx.strokeStyle = 'rgba(255,255,255,0.09)'; ctx.lineWidth = 10;
  ctx.beginPath(); ctx.arc(W / 2, W / 2, W * 0.46, 0, Math.PI * 2); ctx.stroke();
  ctx.strokeStyle = 'rgba(0,0,0,0.22)'; ctx.lineWidth = 3;
  ctx.strokeRect(1.5, 1.5, W - 3, W - 3);
  if (song.explicit) {
    ctx.fillStyle = '#111'; ctx.fillRect(W - 144, W - 122, 128, 44);
    ctx.strokeStyle = '#fff'; ctx.lineWidth = 2; ctx.strokeRect(W - 144, W - 122, 128, 44);
    ctx.fillStyle = '#fff'; ctx.textAlign = 'center';
    ctx.font = '900 11px Arial,sans-serif'; ctx.fillText('PARENTAL ADVISORY', W - 80, W - 105);
    ctx.font = '700 10px Arial,sans-serif'; ctx.fillStyle = '#ffcf56'; ctx.fillText('EXPLICIT DAEDRIC', W - 80, W - 88);
  } else {
    ctx.translate(W - 64, 150); ctx.rotate(0.14);
    ctx.fillStyle = 'rgba(212,166,74,0.92)'; ctx.beginPath(); ctx.arc(0, 0, 36, 0, Math.PI * 2); ctx.fill();
    ctx.strokeStyle = '#2d1c04'; ctx.lineWidth = 2; ctx.beginPath(); ctx.arc(0, 0, 31, 0, Math.PI * 2); ctx.stroke();
    ctx.fillStyle = '#1c1102'; ctx.textAlign = 'center'; ctx.font = '900 9px Arial,sans-serif';
    ctx.fillText('BARDS', 0, -6); ctx.fillText('COLLEGE', 0, 5); ctx.fillText('LP', 0, 16);
  }
  ctx.restore();
}

function drawVinylCoverCanvas(canvas, song) {
  if (!canvas || !song) return;
  const W = 512;
  const avSrc = song.avatar || personOf(song.who).avatar || '';
  const cacheKey = `${song.id}|${song.bgStyle}|${song.textStyle}|${song.poseStyle}|${avSrc}`;
  const cached = vinylCache.get(cacheKey);
  if (cached) {
    if (canvas.dataset.vck === cacheKey) return;
    const im = new Image();
    im.onload = () => { canvas.width = W; canvas.height = W; canvas.getContext('2d').drawImage(im, 0, 0); canvas.dataset.vck = cacheKey; };
    im.src = cached;
    return;
  }
  const renderNow = img => {
    canvas.width = W; canvas.height = W;
    const ctx = canvas.getContext('2d');
    const rng = vRng(vHash(song.id + ':' + song.bgStyle + ':' + song.textStyle));
    drawVinylBg(ctx, W, song.bgStyle || 0, rng);
    drawComposerPose(ctx, W, song, img);
    drawVinylTypography(ctx, W, song);
    try { vinylCache.set(cacheKey, canvas.toDataURL('image/png')); } catch (e) {}
    canvas.dataset.vck = cacheKey;
  };
  if (avSrc) {
    let im = vinylImgCache.get(avSrc);
    if (!im) { im = new Image(); im.src = avSrc; vinylImgCache.set(avSrc, im); }
    if (im.complete && im.naturalWidth) renderNow(im);
    else {
      renderNow(null);
      im.addEventListener('load', () => { vinylCache.delete(cacheKey); renderNow(im); }, { once: true });
    }
  } else renderNow(null);
}

function paintVinylCovers(root) {
  const scope = root || (cur && cur.el) || document;
  scope.querySelectorAll('canvas[data-song-cover]').forEach(c => {
    const s = (S.songs || []).find(x => x.id === c.dataset.songCover);
    if (s) drawVinylCoverCanvas(c, s);
  });
}

// ===================================================================================================================
// 2.10.0: SkyTube Music Playback Engine + Synced Karaoke Lyrics
// ===================================================================================================================
const musicPlayer = { id: '', playing: false, t: 0, lastTs: 0, timer: 0, s: null, lastIdx: -2 };
function stopMusic() {
  if (musicPlayer.timer) clearInterval(musicPlayer.timer);
  if (musicPlayer.id && musicPlayer.playing) send('musicStop', '');
  musicPlayer.timer = 0; musicPlayer.playing = false; musicPlayer.id = ''; musicPlayer.s = null; musicPlayer.t = 0; musicPlayer.lastIdx = -2;
}
function startMusic(song, autoplay) {
  if (!song) { stopMusic(); return; }
  const same = musicPlayer.id === song.id;
  if (!same) {
    stopMusic();
    musicPlayer.id = song.id;
    musicPlayer.s = song;
    musicPlayer.t = 0;
    musicPlayer.lastIdx = -2;
  } else {
    musicPlayer.s = song;
  }
  if (autoplay && !musicPlayer.playing) {
    musicPlayer.playing = true;
    musicPlayer.lastTs = performance.now();
    if (!musicMuted) send('musicPlay', song.id);
    if (!musicPlayer.timer) musicPlayer.timer = setInterval(stepMusic, 66);
  }
  updateMusicDom();
}
function toggleMusicPlay() {
  const s = musicPlayer.s; if (!s) return;
  if (musicPlayer.playing) {
    musicPlayer.playing = false;
    send('musicStop', '');
  } else {
    if (musicPlayer.t >= (s.secs || 42) - 0.4) musicPlayer.t = 0;
    musicPlayer.playing = true;
    musicPlayer.lastTs = performance.now();
    if (!musicMuted) send('musicPlay', s.id);
    if (!musicPlayer.timer) musicPlayer.timer = setInterval(stepMusic, 66);
  }
  updateMusicDom();
}
function seekMusic(sec) {
  const s = musicPlayer.s; if (!s) return;
  musicPlayer.t = Math.max(0, Math.min(s.secs || 42, sec));
  musicPlayer.lastTs = performance.now();
  musicPlayer.lastIdx = -2;
  updateMusicDom();
}
function stepMusic() {
  const box = cur && cur.el && cur.el.querySelector('.mplay[data-song]');
  if (!box || !S.open || !musicPlayer.s) { stopMusic(); return; }
  if (!musicPlayer.playing) return;
  const now = performance.now();
  const dt = Math.min(0.25, Math.max(0, (now - musicPlayer.lastTs) / 1000));
  musicPlayer.lastTs = now;
  musicPlayer.t += dt;
  const dur = musicPlayer.s.secs || 42;
  if (musicPlayer.t >= dur) {
    if (musicLoop) {
      musicPlayer.t = 0;
      if (!musicMuted) send('musicPlay', musicPlayer.s.id);
    } else {
      const list = S.songs || [];
      if (list.length > 1) {
        const idx = list.findIndex(x => x.id === musicPlayer.id);
        const nextSong = musicShuffle
          ? list[Math.floor(Math.random() * list.length)]
          : list[(idx + 1) % list.length];
        if (nextSong && nextSong.id !== musicPlayer.id) {
          go(cur, { p: 'tube', v: 'song', id: nextSong.id });
          return;
        }
      }
      musicPlayer.playing = false;
      musicPlayer.t = dur;
    }
  }
  updateMusicDom();
}
function updateMusicDom() {
  const box = cur && cur.el && cur.el.querySelector('.mplay[data-song]');
  if (!box || !musicPlayer.s) return;
  const s = musicPlayer.s, dur = Math.max(1, s.secs || 42);
  box.classList.toggle('playing', musicPlayer.playing);
  const pb = box.querySelector('[data-act="musicPlayToggle"]');
  if (pb) pb.innerHTML = tubeIcon(musicPlayer.playing ? 'pause' : 'play', 24);
  const fill = box.querySelector('.mp-fill');
  if (fill) fill.style.width = Math.min(100, (musicPlayer.t / dur) * 100).toFixed(2) + '%';
  const ct = box.querySelector('.mp-cur');
  if (ct) ct.textContent = fmtSec(musicPlayer.t);
  // Synced karaoke lyric highlight
  const lyr = s.lyrics || [];
  let active = -1;
  for (let i = 0; i < lyr.length; i++) {
    if (musicPlayer.t >= (lyr[i].t0 || 0) - 0.15 && musicPlayer.t < (lyr[i].t1 || 999)) { active = i; break; }
  }
  if (active === -1 && lyr.length && musicPlayer.t >= (lyr[0].t0 || 0)) {
    for (let i = lyr.length - 1; i >= 0; i--) { if (musicPlayer.t >= (lyr[i].t0 || 0)) { active = i; break; } }
  }
  if (active !== musicPlayer.lastIdx) {
    musicPlayer.lastIdx = active;
    const rows = box.querySelectorAll('.mk-line');
    rows.forEach((el, idx) => {
      el.classList.toggle('on', idx === active);
      el.classList.toggle('past', active >= 0 && idx < active);
    });
    if (!musicLyricsFull && active >= 0 && rows[active]) {
      const pane = box.querySelector('.mk-list');
      if (pane) pane.scrollTo({ top: Math.max(0, rows[active].offsetTop - pane.clientHeight * 0.36), behavior: 'smooth' });
    }
  }
}
function syncMusic() {
  paintVinylCovers();
  const box = cur && cur.el && cur.el.querySelector('.mplay[data-song]');
  if (!box || !S.open) { if (musicPlayer.id) stopMusic(); return; }
  const s = (S.songs || []).find(x => x.id === box.dataset.song);
  if (!s) { stopMusic(); return; }
  if (musicPlayer.id !== s.id) startMusic(s, true);
  else { musicPlayer.s = s; musicPlayer.lastIdx = -2; updateMusicDom(); }
}

// ---- SkyTube Music Cards & Views -----------------------------------------------------------------------------------
function songCard(s) {
  return `<div class="mcard" data-key="mcard:${esc(s.id)}" data-go="song:${esc(s.id)}">
    <div class="mv-wrap">
      <div class="mv-disc"><i></i></div>
      <div class="mv-sleeve"><canvas class="vcover" data-song-cover="${esc(s.id)}" width="512" height="512"></canvas><span class="mv-dur">${durOf(s)}</span><span class="mv-bpm">${s.bpm || 108} BPM</span></div>
    </div>
    <div class="mv-meta">
      <b class="vtl">${esc(s.title)}</b>
      <span class="vw" ${chGo(s.who)}>${nt(s.who, { badge: false })}</span>
      <span class="vs">${esc(s.genre || 'Ballad')} \u00b7 ${esc(s.instrument || 'Lute')} \u00b7 ${fmtViews(s.plays)} plays</span>
      <div class="mv-foot">${starBadge(s.rating, s.ratingCount)}<small>${esc(s.hold || s.place || '')}</small></div>
    </div>
  </div>`;
}
function songRow(s, activeId) {
  return `<div class="vrow mrow${s.id === activeId ? ' on' : ''}" data-key="mrow:${esc(s.id)}" data-go="song:${esc(s.id)}">
    <div class="vt mvt"><canvas class="vcover" data-song-cover="${esc(s.id)}" width="512" height="512"></canvas><span class="dur">${durOf(s)}</span></div>
    <div><b class="vtl">${esc(s.title)}</b><span class="vw">${esc(s.who)} \u00b7 ${esc(s.genre || 'Ballad')}</span><span class="vs">${fmtViews(s.plays)} plays${s.ratingCount ? ' \u00b7 \u2605 ' + Number(s.rating || 0).toFixed(1) : ''}</span></div>
  </div>`;
}
function tubeMusic() {
  const all = S.songs || [];
  const fBtn = (k, lbl) => `<button class="${musicFilter === k ? 'on' : ''}" data-act="musicFilter" data-f="${k}">${lbl}</button>`;
  const matches = s => {
    const g = lower((s.genre || '') + ' ' + (s.mood || ''));
    if (musicFilter === 'all' || musicFilter === 'top') return true;
    if (musicFilter === 'metal') return /metal|rock|punk|war|anthem|drum/.test(g);
    if (musicFilter === 'shanty') return /shanty|tavern|drinking|jig|folk/.test(g);
    if (musicFilter === 'synth') return /synth|lo-fi|wave|rap|jazz|blues/.test(g);
    if (musicFilter === 'ballad') return /ballad|lute|melanchol|lullaby|epic|saga/.test(g);
    return true;
  };
  let list = all.filter(matches);
  if (musicFilter === 'top') list = [...list].sort((a, b) => (b.rating || 0) - (a.rating || 0) || (b.plays || 0) - (a.plays || 0));
  return `<section class="mhero">
      <div><span class="mkick">\uD83C\uDFB5 SKYTUBE MUSIC \u00b7 BARDS COLLEGE PRESSINGS</span>
        <h1>Skyrim's Bards, Pressed to Vinyl</h1>
        <p>Original songs composed by Skyrim's bards via SkyrimNet from real world &amp; Oculory events — never duplicated, zero player bias, synced lyrics, and 50\u00d750 procedural vinyl cover art.</p></div>
      <div class="mhero-r"><button class="mbtn" data-act="musicDrop">\uD83C\uDFB6 Have a bard drop a song</button><small>${plural(all.length, 'track')} pressed</small></div>
    </section>
    <div class="chips">${fBtn('all', 'All tracks')}${fBtn('top', 'Top rated')}${fBtn('ballad', 'Ballads & Sagas')}${fBtn('shanty', 'Tavern & Folk')}${fBtn('metal', 'Metal & War')}${fBtn('synth', 'Synth & Lo-Fi')}</div>
    ${list.length ? `<div class="mgrid">${list.map(songCard).join('')}</div>` : `<div class="tempty">${tubeIcon('music', 64)}<h2>No bard records pressed yet</h2><p>Skyrim's bards compose songs automatically from fresh hold news and Oculory events — or click <b>Have a bard drop a song</b> above.</p></div>`}`;
}
function tubeSong(s, i) {
  const list = S.songs || [], prev = list[i - 1], next = list[i + 1];
  const rxMap = s.reacts || {}, myRx = new Set(s.myReacts || []), quickEmos = ['\uD83D\uDD25', '\uD83C\uDFB6', '\u2764\uFE0F', '\uD83D\uDC4F', '\uD83E\uDD18', '\uD83D\uDE2D', '\uD83C\uDF7A', ':sweetroll:', ':dragon:'];
  const rxShown = Object.keys(rxMap).filter(k => rxMap[k] > 0);
  const rxBar = `<div class="trxs"><div class="trx-pills">${rxShown.map(e => `<button class="trx${myRx.has(e) ? ' on' : ''}" data-act="musicReact" data-id="${esc(s.id)}" data-e="${esc(e)}">${OcCos.artHtml(esc(e))} <b>${rxMap[e]}</b></button>`).join('')}</div>
    <div class="trx-add"><span class="vs">React:</span>${quickEmos.map(e => `<button class="trxq${myRx.has(e) ? ' on' : ''}" data-act="musicReact" data-id="${esc(s.id)}" data-e="${esc(e)}">${OcCos.artHtml(esc(e))}</button>`).join('')}</div></div>`;
  const cmts = s.comments || [];
  const cmtBox = `<div class="tcmts"><h3>Listener Comments <small>(${cmts.length})</small></h3>
    <form class="tcmt-form" data-form="musicComment" data-id="${esc(s.id)}">
      <div class="tcmt-row"><input name="t" placeholder="Review this track or shout out the bard..." autocomplete="off" maxlength="400"><button type="submit">Post</button></div>
      <div class="tcmt-emos">${['\uD83D\uDD25', '\uD83C\uDFB6', '\u2764\uFE0F', '\uD83D\uDC4F', '\uD83E\uDD18', '\uD83D\uDE02', ':sweetroll:', ':dragon:'].map(e => `<button type="button" data-act="musicEmoIns" data-e="${esc(e)}">${OcCos.artHtml(esc(e))}</button>`).join('')}</div>
    </form>
    <div class="tcmt-list">${cmts.length ? [...cmts].reverse().map(c => `<div class="tcmt"><span class="tcmt-av" ${goP(c.who)}>${av(c.who, 30)}</span><div class="tcmt-body"><div class="tcmt-h"><b ${goP(c.who)}>${nt(c.who, { badge: false })}</b><span class="vs">${c.at ? esc(ago(c.at * 1000) === 'just now' ? 'just now' : ago(c.at * 1000) + ' ago') : ''}</span></div><span class="tcmt-txt">${cosText(c.who, wordsHtml(c.text))}</span></div></div>`).join('') : `<p class="tnote">No comments yet. Drop a review!</p>`}</div></div>`;
  const lyr = s.lyrics || [];
  const lyrHtml = lyr.length
    ? lyr.map((l, idx) => `<div class="mk-line" data-act="musicSeekLine" data-t="${Number(l.t0 || 0).toFixed(2)}" data-li="${idx}"><small>${fmtSec(l.t0)}</small><span>${esc(l.text)}</span></div>`).join('')
    : '<p class="tnote">Instrumental pressing — no vocals recorded.</p>';
  return `<div class="mplay${musicPlayer.playing && musicPlayer.id === s.id ? ' playing' : ''}" data-song="${esc(s.id)}">
    <div class="mp-main">
      <div class="mp-toprow"><button class="mp-back" data-go="tube:music">\u2190 All Music</button><span class="vs">${esc(s.genre || 'Ballad')} \u00b7 ${esc(s.instrument || 'Lute')} \u00b7 ${s.bpm || 108} BPM \u00b7 Style #${(s.bgStyle || 0) + 1}\u00d7#${(s.textStyle || 0) + 1}</span></div>
      <div class="mp-stage">
        <div class="mp-deck">
          <div class="mp-vinyl"><i></i></div>
          <div class="mp-cover"><canvas class="vcover" data-song-cover="${esc(s.id)}" width="512" height="512"></canvas></div>
        </div>
        <div class="mp-lyrics${musicLyricsFull ? ' full' : ''}">
          <div class="mk-head"><b>${musicLyricsFull ? 'Full Lyrics' : 'Synced Lyrics'}</b><button type="button" data-act="musicLyricsMode">${musicLyricsFull ? 'Switch to Synced' : 'Show Full Lyrics'}</button></div>
          <div class="mk-list">${lyrHtml}</div>
        </div>
      </div>
      <div class="mp-ctl">
        <div class="mp-prog" data-act="musicSeek" data-secs="${Number(s.secs || 42)}" title="Click to scrub playback">
          <div class="mp-fill" style="width:0%"></div>
        </div>
        <div class="mp-bar">
          <span class="mp-time"><b class="mp-cur">0:00</b> / ${durOf(s)}</span>
          <div class="mp-btns">
            <button class="${musicShuffle ? 'on' : ''}" data-act="musicShuffle" title="Shuffle">${tubeIcon('shuffle', 18)}</button>
            <button ${prev ? `data-go="song:${esc(prev.id)}"` : 'disabled'} title="Previous track">${tubeIcon('prev', 20)}</button>
            <button class="pri" data-act="musicPlayToggle" title="Play / Pause">${tubeIcon(musicPlayer.playing && musicPlayer.id === s.id ? 'pause' : 'play', 24)}</button>
            <button ${next ? `data-go="song:${esc(next.id)}"` : 'disabled'} title="Next track">${tubeIcon('next', 20)}</button>
            <button class="${musicLoop ? 'on' : ''}" data-act="musicLoop" title="Loop track">${tubeIcon('loop', 18)}</button>
          </div>
          <div class="mp-r">
            <button class="${musicMuted ? 'on' : ''}" data-act="musicMute" title="Mute / Unmute">${tubeIcon(musicMuted ? 'mute' : 'sound', 20)}</button>
            <button data-act="musicShare" data-id="${esc(s.id)}" data-url="http://skyrim.net/skytube/song/${esc(s.id)}" data-title="${esc(s.title + ' by ' + s.who)}" title="Share track">${tubeIcon('share', 18)}</button>
            <button data-act="musicCopy" data-id="${esc(s.id)}" title="Copy link">${tubeIcon('copy', 18)}</button>
          </div>
        </div>
      </div>
      ${starRater(s.rating, s.ratingCount, s.myRating, 'musicRate', s.id)}
      <div class="desc">
        <div class="chl"><div class="who" ${chGo(s.who)}>${av(s.who, 42)}<div><h2>${esc(s.title)}</h2><span class="vs">${nt(s.who, { badge: false })} \u00b7 Recorded at ${esc(s.place || 'Skyrim')}${s.hold ? ' (' + esc(s.hold) + ')' : ''} \u00b7 ${fmtViews(s.plays)} plays${madeAgo(s) ? ' \u00b7 ' + esc(madeAgo(s)) : ''}</span></div></div></div>
        ${s.comment ? `<p class="mp-note">\u201C${esc(s.comment)}\u201D</p>` : ''}
        ${s.eventSummary ? `<div class="mp-ev"><b>Inspired by real Skyrim events:</b> ${esc(s.eventSummary)}</div>` : ''}
      </div>
      ${rxBar}${cmtBox}
    </div>
    <aside class="mp-queue">
      <h3>Up Next on SkyTube Music</h3>
      ${list.map(x => songRow(x, s.id)).join('')}
    </aside>
  </div>`;
}

function tubeHead(r) {
  return `<div class="ttop"><div class="tleft"><button class="tib" data-act="tubemenu" title="Menu" aria-label="Menu">${tubeIcon('menu')}</button><span class="tl" data-go="tube:home">${tubeLogo(24)}<b>SkyTube</b></span></div>
    <form class="tsearch" data-form="tubesearch"><input name="q" aria-label="Search SkyTube" placeholder="Search shorts &amp; bard music" value="${r && r.v === 'search' ? esc(r.q) : ''}" autocomplete="off"><button title="Search" aria-label="Search">${tubeIcon('search', 22)}</button></form>
    <div class="tright">${themeBtn('tube')}<span class="tme" data-go="book:@you" title="Your SkyBook page">${av(S.player, 32)}</span></div></div>`;
}
function tubeSide(r) {
  const v = r.v || 'home', item = (k, icon, name) => `<button class="${v === k ? 'on' : ''}" data-go="tube:${k}" title="${name}">${tubeIcon(icon)}<span>${name}</span></button>`;
  const list = creators(), newest = S.shorts[0];
  return `<nav class="tside">${item('home', 'home', 'Home')}${newest ? `<button class="${v === 'short' ? 'on' : ''}" data-go="short:${esc(newest.id)}" title="Shorts">${tubeIcon('reel')}<span>Shorts</span></button>` : ''}<button class="${v === 'music' || v === 'song' ? 'on' : ''}" data-go="tube:music" title="Music">${tubeIcon('music')}<span>Music</span></button>${item('trend', 'trend', 'Trending')}
    <div class="wide"><hr>${item('friends', 'friends', 'Friends')}${item('liked', 'liked', 'Liked shorts')}
    ${list.length ? `<hr><h4>Creators</h4>${list.slice(0, 10).map(c => `<button class="${v === 'ch' && lower(r.who) === lower(c.who) ? 'on' : ''}" ${chGo(c.who)}>${av(c.who, 24)}<span>${esc(c.who)}</span></button>`).join('')}` : ''}
    <hr><h4>More from the network</h4><button data-go="tab:home"><i>S</i><span>Skyrim.net</span></button><button data-go="tab:skybook"><i>s</i><span>SkyBook</span></button><button data-go="tab:world"><i>W</i><span>World chat</span></button></div></nav>`;
}
const tubeGrid = (list, noWho) => `<div class="vgrid">${list.map(s => tubeCard(s, noWho)).join('')}</div>`;
const tubeNone = (h, p) => `<div class="tempty">${tubeLogo(64)}<h2>${h}</h2><p>${p}</p></div>`;
function tubeBody(r) {
  const v = r.v || 'home', all = S.shorts, songs = S.songs || [];
  if (v === 'ch') return tubeChannel(r);
  if (v === 'music') return tubeMusic();
  if (!all.length && !songs.length) return tubeNone('No shorts or songs yet', 'Nobody has filmed a short or pressed a bard song yet. When people of the channel film or record one, it shows here.');
  const chip = (go, name, on) => `<button class="${on ? 'on' : ''}" data-go="${go}">${esc(name)}</button>`;
  const chips = `<div class="chips">${chip('tube:home', 'All', v === 'home')}${chip('tube:music', '\uD83C\uDFB5 Music' + (songs.length ? ' (' + songs.length + ')' : ''), v === 'music')}${chip('tube:trend', 'Trending', v === 'trend')}${chip('tube:friends', 'Friends', v === 'friends')}${tubeTags().slice(0, 10).map(t => chip('tube:tag:' + encodeURIComponent(t), t.replace(/^#/, ''), v === 'tag' && lower(r.tag) === lower(t))).join('')}</div>`;
  if (v === 'trend') return `${chips}<h2 class="th">Trending in Skyrim</h2>${tubeGrid(byHeat(all).slice(0, 24))}`;
  if (v === 'tag') { const l = all.filter(s => hasTag(s, r.tag)); return `${chips}<h2 class="th">${esc(r.tag)} <small>${plural(l.length, 'short')}</small></h2>${tubeGrid(l)}`; }
  if (v === 'friends') { const l = all.filter(s => isFriend(s.who)); return `${chips}<h2 class="th">From your friends</h2>${l.length ? tubeGrid(l) : `<p class="tnote">None of your friends has filmed a short yet. The list is the same as on SkyBook: add someone on either site.</p>`}`; }
  if (v === 'liked') { const l = all.filter(s => s.vote > 0); return `<h2 class="th">Liked shorts</h2>${l.length ? tubeGrid(l) : `<p class="tnote">Shorts you like are kept here.</p>`}`; }
  if (v === 'search') {
    const l = tubeFind(r.q), ml = musicFind(r.q), who = creators().filter(c => lower(c.who).includes(lower(r.q)));
    return `<h2 class="th">${plural(l.length + ml.length, 'result')} for \u201C${esc(r.q)}\u201D</h2>${who.slice(0, 3).map(c => `<div class="chrow" ${chGo(c.who)}>${av(c.who, 88)}<div><b>${nt(c.who)}</b><span class="vs">${plural(c.n, 'upload')} \u00b7 ${fmtViews(c.views)} views/plays</span></div></div>`).join('')}${ml.length ? `<h3 class="th">Bard Music</h3><div class="mgrid">${ml.map(songCard).join('')}</div>` : ''}${l.length ? `<h3 class="th">Shorts</h3>${tubeGrid(l)}` : (!ml.length ? `<p class="tnote">Try a name, a place, a genre, a tag or a word of a title.</p>` : '')}`;
  }
  const musicShelf = songs.length ? `<section class="tshelf"><div class="tshelf-h"><h2>${tubeIcon('music', 24)} Latest Bard Vinyl Releases</h2><button class="sec" data-go="tube:music">Open Music Tab \u2192</button></div><div class="mgrid compact">${songs.slice(0, 4).map(songCard).join('')}</div></section>` : '';
  const top = byHeat(all), lead = top.slice(0, 8), rest = all.filter(s => !lead.includes(s));
  if (rest.length < 3) return chips + musicShelf + (top.length ? tubeGrid(top) : '');
  return `${chips}${musicShelf}${tubeGrid(lead)}<section class="tshelf"><h2>${tubeIcon('reel', 26)} New shorts</h2><div class="sgrid">${rest.slice(0, 8).map(s => shortThumb(s, true)).join('')}</div></section>${rest.length > 8 ? tubeGrid(rest.slice(8)) : ''}`;
}
function tubeChannel(r) {
  const key = lower(r.who), mine = S.shorts.filter(s => lower(s.who) === key), mySongs = (S.songs || []).filter(s => lower(s.who) === key);
  const P = personOf(r.who), name = (mine[0] || mySongs[0] || {}).who || r.who;
  const views = mine.reduce((n, s) => n + (s.views || 0), 0) + mySongs.reduce((n, s) => n + (s.plays || 0), 0), sort = r.sort || 'new';
  const list = sort === 'pop' ? [...mine].sort((a, b) => (b.views || 0) - (a.views || 0)) : sort === 'old' ? [...mine].reverse() : mine;
  const cbg = OcCos.bgCss(P.cos), sortBtn = (k, n) => `<button class="${k === sort ? 'on' : ''}" data-go="tube:ch:${encodeURIComponent(name)}:${k}">${n}</button>`;
  return `<div class="chan"><div class="chb"${cbg ? ` style="background:${cbg}"` : ''}>${!cbg && mine[0] ? `<img src="${esc(mine[0].thumb)}" alt="">` : ''}</div>
    <div class="chh">${av(name, 140)}<div><h1>${nt(name)}</h1><p>${[P.title || P.role, mine.length ? plural(mine.length, 'short') : '', mySongs.length ? plural(mySongs.length, 'song') : '', fmtViews(views) + ' views/plays'].filter(Boolean).map(esc).join(' \u00b7 ')}</p><div class="chbtn">${S.friends.on !== false && P.group !== 'divine' && !isYou(name) ? friendBtns(name) : ''}<button class="sec" ${goP(name)}>SkyBook page</button></div></div></div>
    ${mySongs.length ? `<h3 class="th">Bard Discography</h3><div class="mgrid">${mySongs.map(songCard).join('')}</div>` : ''}
    <div class="chips">${sortBtn('new', 'Latest')}${sortBtn('pop', 'Popular')}${sortBtn('old', 'Oldest')}</div>
    ${list.length ? `<div class="sgrid">${list.map(s => shortThumb(s, false)).join('')}</div>` : (!mySongs.length ? `<p class="tnote">${esc(name)} has not filmed a short or recorded a song yet.</p>` : '')}</div>`;
}
function tubeWatch(s, i) {   // one short in the player, the ones around it a step away
  const prev = S.shorts[i - 1], next = S.shorts[i + 1], act = (k, icon, n, on, attrs) => `<button class="ra${on ? ' on' : ''}" ${attrs}><i class="${k}">${tubeIcon(icon, 24)}</i><span>${n}</span></button>`;
  const theirs = S.shorts.filter(x => x !== s && lower(x.who) === lower(s.who)).slice(0, 3);
  const after = S.shorts.slice(i + 1).concat(S.shorts.slice(0, i)).filter(x => !theirs.includes(x)).slice(0, 8);
  const vote = v => `data-act="shortVote" data-id="${esc(s.id)}" data-v="${v}"`;
  const rxMap = s.reacts || {}, myRx = new Set(s.myReacts || []), quickEmos = ['\uD83D\uDC4D', '\u2764\uFE0F', '\uD83D\uDE02', '\uD83D\uDD25', '\uD83D\uDE2E', '\uD83D\uDC4F', '\uD83D\uDC80', ':sweetroll:', ':fusrodah:', ':dragon:'];
  const customEmos = typeof OcEmo !== 'undefined' && OcEmo.list ? OcEmo.list().slice(0, 6).map(x => ':' + x.code + ':') : [];
  const rxShown = Object.keys(rxMap).filter(k => rxMap[k] > 0);
  const rxBar = `<div class="trxs"><div class="trx-pills">${rxShown.map(e => `<button class="trx${myRx.has(e) ? ' on' : ''}" data-act="shortReact" data-id="${esc(s.id)}" data-e="${esc(e)}" title="Toggle reaction">${OcCos.artHtml(esc(e))} <b>${rxMap[e]}</b></button>`).join('')}</div>
    <div class="trx-add"><span class="vs">React:</span>${quickEmos.concat(customEmos).map(e => `<button class="trxq${myRx.has(e) ? ' on' : ''}" data-act="shortReact" data-id="${esc(s.id)}" data-e="${esc(e)}" title="React ${esc(e)}">${OcCos.artHtml(esc(e))}</button>`).join('')}</div></div>`;
  const cmts = s.comments || [];
  const cmtBox = `<div class="tcmts"><h3>Comments <small>(${cmts.length})</small></h3>
    <form class="tcmt-form" data-form="tubeComment" data-id="${esc(s.id)}">
      <div class="tcmt-row"><input name="t" placeholder="Add a comment or post (supports emojis & links)..." autocomplete="off" maxlength="400"><button type="submit">Post</button></div>
      <div class="tcmt-emos">${['\uD83D\uDE02', '\uD83D\uDD25', '\u2764\uFE0F', '\uD83D\uDC4D', '\uD83D\uDC4F', '\uD83D\uDE2E', '\uD83D\uDC80', ':sweetroll:', ':cheese:', ':dragon:'].map(e => `<button type="button" data-act="shortEmoIns" data-e="${esc(e)}" title="Insert ${esc(e)}">${OcCos.artHtml(esc(e))}</button>`).join('')}</div>
    </form>
    <div class="tcmt-list">${cmts.length ? [...cmts].reverse().map(c => `<div class="tcmt"><span class="tcmt-av" ${goP(c.who)}>${av(c.who, 30)}</span><div class="tcmt-body"><div class="tcmt-h"><b ${goP(c.who)}>${nt(c.who, { badge: false })}</b><span class="vs">${c.at ? esc(ago(c.at * 1000) === 'just now' ? 'just now' : ago(c.at * 1000) + ' ago') : ''}</span></div><span class="tcmt-txt">${cosText(c.who, wordsHtml(c.text))}</span></div></div>`).join('') : `<p class="tnote">No comments yet. Be the first to comment or react!</p>`}</div></div>`;
  return `<div class="sp" data-short="${esc(s.id)}">
    <div class="stage"><img class="fr" src="${esc(s.base)}f0000.jpg" alt=""><canvas class="fr" width="720" height="1280"></canvas><div class="txs"></div><div class="cc"></div><div class="bar" style="width:0"></div></div>
    <div class="rail">${act('votes up', 'up', fmtViews(s.likes), s.vote > 0, vote(1) + ' title="Like"')}${act('votes down', 'up', fmtViews(s.dislikes), s.vote < 0, vote(-1) + ' title="Dislike"')}
      <button class="ra" data-act="shortShare" data-id="${esc(s.id)}" data-url="http://skyrim.net/skytube/${esc(s.id)}" data-title="${esc(s.title || (s.who + '\u2019s short'))}" title="Share to chat or SkyBook"><i>${tubeIcon('share', 22)}</i><span>Share</span></button>
      <button class="ra" data-act="shortCopy" data-id="${esc(s.id)}" title="Copy http:// link"><i>${tubeIcon('copy', 22)}</i><span>Link</span></button>
      <button class="ra" data-act="shortSound" title="Sound"><i>${tubeIcon(shortMuted ? 'mute' : 'sound', 24)}</i><span>Sound</span></button>${act('', 'again', 'Again', false, 'data-act="shortRestart" title="From the start"')}
      <span class="gap"></span><button class="ra step" ${prev ? `data-go="short:${esc(prev.id)}"` : 'disabled'} title="Newer" aria-label="Newer"><i>${tubeIcon('prev', 24)}</i></button><button class="ra step" ${next ? `data-go="short:${esc(next.id)}"` : 'disabled'} title="Older" aria-label="Older"><i>${tubeIcon('next', 24)}</i></button></div>
    <div class="side"><h1>${esc(s.title)}</h1>
      <div class="chl"><div class="who" ${chGo(s.who)}>${av(s.who, 40)}<div><b>${nt(s.who, { badge: false })}</b><span class="vs">${plural(theirs.length ? S.shorts.filter(x => lower(x.who) === lower(s.who)).length : 1, 'short')}</span></div></div>${S.friends.on !== false && personOf(s.who).group !== 'divine' ? `<div class="chbtn">${friendBtns(s.who)}</div>` : ''}</div>
      ${starRater(s.stars, s.starCount, s.myStars, 'tubeRate', s.id)}
      <div class="desc"><b>${fmtViews(s.views)} views${madeAgo(s) ? ' \u00b7 ' + esc(madeAgo(s)) : ''}</b>${s.tags && s.tags.length ? ` ${s.tags.map(t => `<a data-go="tube:tag:${encodeURIComponent(t)}">${esc(t)}</a>`).join(' ')}` : ''}
        ${s.line ? `<p>\u201C${esc(s.line)}\u201D</p>` : ''}<p class="vs">${[s.place ? 'Filmed at ' + s.place + (s.when ? ', ' + s.when : '') : s.when ? 'Filmed ' + s.when : '', s.walk ? 'filmed walking' : '', s.audio ? 'their own voice and the place, as their resonator heard it' : 'no sound: Skyrim\u2019s sound is recorded on Windows 11'].filter(Boolean).map(esc).join(' \u00b7 ')}</p></div>
      ${rxBar}${cmtBox}
      ${theirs.length ? `<h3>More from ${esc(s.who)}</h3>${theirs.map(tubeRow).join('')}` : ''}${after.length ? `<h3>Up next</h3>${after.map(tubeRow).join('')}` : ''}</div></div>`;
}
function pageTube(r) {
  let body;
  if (r.v === 'short') {
    const i = S.shorts.findIndex(s => s.id === r.id);
    body = i >= 0 ? tubeWatch(S.shorts[i], i) : `<div class="tempty"><h2>This short is gone</h2><p>It was deleted, or older ones made room for newer.</p><button class="btn" data-go="tube:home">All shorts</button></div>`;
  } else if (r.v === 'song') {
    const list = S.songs || [], i = list.findIndex(s => s.id === r.id);
    body = i >= 0 ? `<div class="tin">${tubeSong(list[i], i)}</div>` : `<div class="tempty"><h2>This track is gone</h2><p>It was archived or cleared from the pressing catalog.</p><button class="btn" data-go="tube:music">All Music</button></div>`;
  } else body = `<div class="tin">${tubeBody(r)}</div>`;
  return `<div class="tube ${THEME.tube}${(r.v === 'short' ? !tubeWide : tubeMini) ? ' mini' : ''}">${tubeHead(r)}<div class="tmain">${tubeSide(r)}${body}</div></div>`;
}
// A step to the short before or after with the wheel over the player, or the arrow keys.
let tubeStepAt = 0;
function tubeStep(by) {
  const r = cur && cur.hist[cur.hi]; if (!r || r.p !== 'tube' || r.v !== 'short' || Date.now() - tubeStepAt < 450) return false;
  const s = S.shorts[S.shorts.findIndex(x => x.id === r.id) + by]; if (!s || !S.shorts.some(x => x.id === r.id)) return false;
  tubeStepAt = Date.now();
  go(cur, { p: 'tube', v: 'short', id: s.id });
  return true;
}
