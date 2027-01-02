// ===================================================================================================================
// Drawn scenery: Skyrim.net's banners and the covers of profiles without a picture (canvases, no files needed). The
// people's own pictures are Phantasm's and their devices', under pictures/.
// ===================================================================================================================
const $ = (s, r = document) => r.querySelector(s);
const esc = s => String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const hash = s => { let h = 2166136261; for (const c of String(s)) { h ^= c.charCodeAt(0); h = Math.imul(h, 16777619); } return h >>> 0; };
const rng = seed => { let a = seed >>> 0; return () => { a = a + 0x6D2B79F5 | 0; let t = Math.imul(a ^ a >>> 15, 1 | a); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; }; };
const lerp = (a, b, t) => a + (b - a) * t;
const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
const canvas = (w, h) => { const c = document.createElement('canvas'); c.width = w; c.height = h; return c; };

function grad(ctx, x0, y0, x1, y1, stops) {
  const g = ctx.createLinearGradient(x0, y0, x1, y1);
  stops.forEach((c, i) => g.addColorStop(i / (stops.length - 1), c));
  return g;
}
function glow(ctx, x, y, r, color, a = 1) {
  const g = ctx.createRadialGradient(x, y, 0, x, y, r);
  g.addColorStop(0, color); g.addColorStop(1, 'rgba(0,0,0,0)');
  ctx.save(); ctx.globalAlpha = a; ctx.globalCompositeOperation = 'lighter'; ctx.fillStyle = g;
  ctx.fillRect(x - r, y - r, r * 2, r * 2); ctx.restore();
}
function ridge(ctx, w, h, r, base, amp, step, color, snow) {
  ctx.beginPath(); ctx.moveTo(0, h);
  const pts = [];
  for (let x = -step; x <= w + step; x += step) { const y = base - r() * amp; pts.push([x, y]); }
  pts.forEach(([x, y], i) => i ? ctx.lineTo(x, y) : ctx.lineTo(x, y));
  ctx.lineTo(w, h); ctx.closePath(); ctx.fillStyle = color; ctx.fill();
  if (snow) {
    ctx.fillStyle = snow;
    for (let i = 1; i < pts.length - 1; i++) {
      const [x, y] = pts[i], [px, py] = pts[i - 1], [nx, ny] = pts[i + 1];
      if (y < py && y < ny && base - y > amp * 0.45) {
        const d = (base - y) * 0.28;
        ctx.beginPath(); ctx.moveTo(x, y);
        ctx.lineTo(lerp(x, nx, d / Math.max(1, ny - y + d)), y + d);
        ctx.lineTo(x + (nx - x) * 0.12, y + d * 0.7); ctx.lineTo(x, y + d * 0.95); ctx.lineTo(x - (x - px) * 0.14, y + d * 0.65);
        ctx.lineTo(lerp(x, px, d / Math.max(1, py - y + d)), y + d); ctx.closePath(); ctx.fill();
      }
    }
  }
}
function pines(ctx, r, y, n, w, size, color) {
  ctx.fillStyle = color;
  for (let i = 0; i < n; i++) {
    const x = r() * w, s = size * (0.6 + r() * 0.7), yy = y + r() * size * 0.4;
    ctx.beginPath(); ctx.moveTo(x, yy - s * 2.4);
    for (let k = 0; k < 4; k++) { const t = (k + 1) / 4; ctx.lineTo(x + s * 0.55 * t, yy - s * 2.4 + s * 2.2 * t); ctx.lineTo(x + s * 0.2 * t, yy - s * 2.4 + s * 2.2 * t); }
    ctx.lineTo(x + s * 0.12, yy); ctx.lineTo(x - s * 0.12, yy);
    for (let k = 3; k >= 0; k--) { const t = (k + 1) / 4; ctx.lineTo(x - s * 0.2 * t, yy - s * 2.4 + s * 2.2 * t); ctx.lineTo(x - s * 0.55 * t, yy - s * 2.4 + s * 2.2 * t); }
    ctx.closePath(); ctx.fill();
  }
}
function stars(ctx, r, w, h, n, t = 0) {
  for (let i = 0; i < n; i++) {
    const x = r() * w, y = r() * h, a = 0.4 + 0.6 * Math.abs(Math.sin(t * 2 + i));
    ctx.fillStyle = `rgba(255,255,255,${a * 0.8})`; ctx.fillRect(x, y, r() < 0.1 ? 2 : 1, r() < 0.1 ? 2 : 1);
  }
}
function aurora(ctx, w, h, t, c1, c2) {
  ctx.save(); ctx.globalCompositeOperation = 'lighter';
  for (let k = 0; k < 3; k++) {
    ctx.beginPath();
    for (let x = 0; x <= w; x += 8) {
      const y = h * (0.16 + k * 0.06) + Math.sin(x / w * 5 + t * 0.6 + k) * h * 0.05 + Math.sin(x / w * 13 + t + k * 2) * h * 0.015;
      x ? ctx.lineTo(x, y) : ctx.moveTo(x, y);
    }
    for (let x = w; x >= 0; x -= 8) {
      const y = h * (0.16 + k * 0.06) + Math.sin(x / w * 5 + t * 0.6 + k) * h * 0.05 + h * (0.09 + 0.03 * Math.sin(x / w * 7 + t));
      ctx.lineTo(x, y);
    }
    ctx.closePath();
    const g = ctx.createLinearGradient(0, h * 0.1, 0, h * 0.4);
    g.addColorStop(0, 'rgba(0,0,0,0)'); g.addColorStop(0.5, k === 1 ? c2 : c1); g.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = g; ctx.globalAlpha = 0.35; ctx.fill();
  }
  ctx.restore();
}
function dragon(ctx, x, y, s, color, phase = 0) {
  const wing = Math.sin(phase) * 0.5;
  ctx.save(); ctx.translate(x, y); ctx.scale(s, s); ctx.fillStyle = color;
  ctx.beginPath(); ctx.ellipse(0, 0, 34, 8, -0.1, 0, Math.PI * 2); ctx.fill();               // body
  ctx.beginPath(); ctx.moveTo(30, -4); ctx.quadraticCurveTo(48, -14, 58, -10); ctx.lineTo(62, -6); ctx.lineTo(52, -4); ctx.quadraticCurveTo(44, -2, 32, 3); ctx.fill(); // neck and head
  ctx.beginPath(); ctx.moveTo(-30, 2); ctx.quadraticCurveTo(-60, 10, -86, 0); ctx.lineTo(-62, 6); ctx.quadraticCurveTo(-46, 8, -30, 6); ctx.fill(); // tail
  for (const side of [-1, 1]) {                                                              // wings
    ctx.beginPath(); ctx.moveTo(-6, -2);
    ctx.lineTo(-20, -40 * (1 + wing * side * 0.2) * (side < 0 ? 1 : 0.8));
    ctx.lineTo(10, -70 * (1 - wing) * (side < 0 ? 1 : 0.75));
    ctx.lineTo(22, -30 * (1 - wing)); ctx.lineTo(16, -14); ctx.lineTo(8, -2); ctx.closePath();
    ctx.globalAlpha = side < 0 ? 1 : 0.75; ctx.fill();
  }
  ctx.restore();
}

// The places. t animates (aurora, torches, wisps) for shorts.
const SCENES = {
  vista(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#0b1730', '#233c63', '#a9746a', '#e3a774']); ctx.fillRect(0, 0, w, h);
    stars(ctx, r, w, h * 0.45, 70, t); aurora(ctx, w, h, t, 'rgba(90,255,190,.9)', 'rgba(120,200,255,.9)');
    ridge(ctx, w, h, r, h * 0.62, h * 0.3, w / 7, '#3b4a66', '#e8eef5');
    ridge(ctx, w, h, r, h * 0.74, h * 0.18, w / 10, '#26324a', '#cfd9e6');
    ridge(ctx, w, h, r, h * 0.86, h * 0.08, w / 14, '#151d2c');
    pines(ctx, r, h * 0.97, 14, w, h * 0.06, '#0b111b');
  },
  night(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#03050c', '#0c1830', '#1e3656']); ctx.fillRect(0, 0, w, h);
    stars(ctx, r, w, h * 0.7, 160, t);
    glow(ctx, w * 0.72, h * 0.22, h * 0.25, 'rgba(255,120,90,.35)');
    ctx.fillStyle = '#d98a6e'; ctx.beginPath(); ctx.arc(w * 0.72, h * 0.22, h * 0.11, 0, 7); ctx.fill();         // Masser
    ctx.fillStyle = 'rgba(120,60,50,.35)'; ctx.beginPath(); ctx.arc(w * 0.69, h * 0.2, h * 0.03, 0, 7); ctx.arc(w * 0.75, h * 0.25, h * 0.02, 0, 7); ctx.fill();
    ctx.fillStyle = '#eef0f5'; ctx.beginPath(); ctx.arc(w * 0.84, h * 0.14, h * 0.035, 0, 7); ctx.fill();        // Secunda
    ridge(ctx, w, h, r, h * 0.7, h * 0.22, w / 8, '#1b2840', '#9fb3cc');
    ridge(ctx, w, h, r, h * 0.85, h * 0.1, w / 12, '#cfd8e3');
    pines(ctx, r, h * 0.98, 10, w, h * 0.06, '#0a0f18');
  },
  tundra(ctx, w, h, r) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#5e93c4', '#a9cbe0', '#e7efe9']); ctx.fillRect(0, 0, w, h);
    ridge(ctx, w, h, r, h * 0.58, h * 0.2, w / 6, '#8fa6bd', '#f4f7fa');
    ctx.fillStyle = '#9a9a5a'; ctx.fillRect(0, h * 0.62, w, h);
    ctx.fillStyle = grad(ctx, 0, h * 0.6, 0, h, ['#b9a35c', '#8c7a3c', '#6b5a2a']); ctx.fillRect(0, h * 0.62, w, h);
    ctx.fillStyle = '#7d7a6a'; ctx.beginPath(); ctx.ellipse(w * 0.62, h * 0.66, w * 0.22, h * 0.07, 0, Math.PI, 0); ctx.fill(); // the hill
    ctx.fillStyle = '#4a4036';                                                                   // Dragonsreach
    ctx.beginPath(); ctx.moveTo(w * 0.52, h * 0.6); ctx.lineTo(w * 0.55, h * 0.47); ctx.lineTo(w * 0.62, h * 0.4); ctx.lineTo(w * 0.69, h * 0.47); ctx.lineTo(w * 0.72, h * 0.6); ctx.fill();
    ctx.fillRect(w * 0.6, h * 0.36, w * 0.04, h * 0.1);
    for (let i = 0; i < 40; i++) { ctx.fillStyle = `rgba(80,70,30,${0.3 + r() * 0.3})`; ctx.fillRect(r() * w, h * 0.7 + r() * h * 0.3, 2, -6 - r() * 10); }
  },
  dragon(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#1c212b', '#4b5361', '#9aa0a3']); ctx.fillRect(0, 0, w, h);
    for (let i = 0; i < 6; i++) { ctx.fillStyle = `rgba(30,34,42,${0.25 + r() * 0.25})`; ctx.beginPath(); ctx.ellipse(r() * w, r() * h * 0.4, w * (0.2 + r() * 0.3), h * 0.05, 0, 0, 7); ctx.fill(); }
    ridge(ctx, w, h, r, h * 0.7, h * 0.25, w / 7, '#2a303a', '#d6dbe0');
    ridge(ctx, w, h, r, h * 0.88, h * 0.08, w / 12, '#171b21');
    dragon(ctx, w * 0.42 + Math.sin(t * 0.7) * w * 0.05, h * 0.3 + Math.sin(t) * h * 0.02, w / 420, '#0d0f13', t * 3);
  },
  tavern(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#1f120a', '#3d2312', '#2a170c']); ctx.fillRect(0, 0, w, h);
    ctx.fillStyle = '#140b05'; for (let i = 0; i < 5; i++) ctx.fillRect(i * w / 4 - 8, 0, 16, h * 0.75);
    ctx.fillRect(0, h * 0.08, w, 14);
    const hx = w * 0.5, hy = h * 0.66;
    ctx.fillStyle = '#2b2520'; ctx.fillRect(hx - w * 0.18, hy - h * 0.16, w * 0.36, h * 0.2);
    glow(ctx, hx, hy - h * 0.02, w * 0.5, 'rgba(255,140,40,.55)', 0.9 + 0.1 * Math.sin(t * 9));
    ctx.fillStyle = '#ffb347'; for (let i = 0; i < 5; i++) { ctx.beginPath(); ctx.ellipse(hx - 30 + i * 15, hy - 10 - Math.abs(Math.sin(t * 7 + i)) * 10, 6, 14, 0, 0, 7); ctx.fill(); }
    ctx.fillStyle = '#3a2412'; ctx.fillRect(0, h * 0.8, w, h);
    ctx.fillStyle = '#5a3a1e'; ctx.fillRect(w * 0.05, h * 0.78, w * 0.3, 10); ctx.fillRect(w * 0.65, h * 0.8, w * 0.3, 10);
    for (const x of [0.12, 0.8]) { glow(ctx, w * x, h * 0.75, 40, 'rgba(255,200,90,.6)'); ctx.fillStyle = '#fff1c1'; ctx.fillRect(w * x - 2, h * 0.74, 4, 8); }
    ctx.fillStyle = '#4a2c14'; ctx.beginPath(); ctx.ellipse(w * 0.9, h * 0.72, 22, 30, 0, 0, 7); ctx.fill();
  },
  dungeon(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#08090b', '#16181c', '#0c0d10']); ctx.fillRect(0, 0, w, h);
    for (let k = 0; k < 3; k++) {
      const s = 1 - k * 0.27, cx = w / 2, top = h * (0.15 + k * 0.12), aw = w * 0.42 * s;
      ctx.strokeStyle = `rgba(110,110,105,${0.6 - k * 0.15})`; ctx.lineWidth = 16 * s;
      ctx.beginPath(); ctx.moveTo(cx - aw, h * 0.9); ctx.lineTo(cx - aw, top + aw * 0.6); ctx.quadraticCurveTo(cx - aw, top, cx, top); ctx.quadraticCurveTo(cx + aw, top, cx + aw, top + aw * 0.6); ctx.lineTo(cx + aw, h * 0.9); ctx.stroke();
    }
    for (const x of [0.16, 0.84]) {
      const f = 0.85 + 0.15 * Math.sin(t * 11 + x * 9);
      glow(ctx, w * x, h * 0.45, w * 0.35 * f, 'rgba(255,130,40,.6)');
      ctx.fillStyle = '#ffcf6a'; ctx.beginPath(); ctx.ellipse(w * x, h * 0.44, 5, 11 * f, 0, 0, 7); ctx.fill();
      ctx.fillStyle = '#3a2a1a'; ctx.fillRect(w * x - 3, h * 0.46, 6, 18);
    }
    ctx.fillStyle = grad(ctx, 0, h * 0.85, 0, h, ['rgba(140,150,160,0)', 'rgba(140,150,160,.25)']); ctx.fillRect(0, h * 0.8, w, h);
    ctx.fillStyle = '#2a2622'; ctx.beginPath(); ctx.ellipse(w * 0.7, h * 0.86, 16, 20, 0, 0, 7); ctx.fill();   // an urn
  },
  market(ctx, w, h, r) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#7fb2dd', '#d6e6ee']); ctx.fillRect(0, 0, w, h);
    ctx.fillStyle = '#8b8378'; ctx.fillRect(0, h * 0.35, w, h * 0.4);
    ctx.fillStyle = '#6e675d'; for (let x = 0; x < w; x += 28) ctx.fillRect(x, h * 0.3, 16, h * 0.06);
    const cols = [['#b8322a', '#f1e6d0'], ['#2f5f93', '#f1e6d0'], ['#4f7a3a', '#efe2c2']];
    for (let i = 0; i < 3; i++) {
      const x = w * (0.04 + i * 0.33), sw = w * 0.28, [a, b] = cols[i];
      for (let k = 0; k < 6; k++) { ctx.fillStyle = k % 2 ? b : a; ctx.beginPath(); ctx.moveTo(x + k * sw / 6, h * 0.5); ctx.lineTo(x + (k + 1) * sw / 6, h * 0.5); ctx.lineTo(x + (k + 1) * sw / 6 + 4, h * 0.58); ctx.lineTo(x + k * sw / 6 + 4, h * 0.58); ctx.fill(); }
      ctx.fillStyle = '#5a3a1e'; ctx.fillRect(x, h * 0.58, 5, h * 0.3); ctx.fillRect(x + sw, h * 0.58, 5, h * 0.3); ctx.fillRect(x, h * 0.72, sw + 5, 12);
      for (let k = 0; k < 5; k++) { ctx.fillStyle = ['#d24a3a', '#e8c04a', '#7aa84a', '#a86ad0', '#e88a3a'][(k + i) % 5]; ctx.beginPath(); ctx.arc(x + 14 + k * sw / 5.5, h * 0.71, 6, 0, 7); ctx.fill(); }
    }
    ctx.fillStyle = '#9a8f80'; ctx.fillRect(0, h * 0.88, w, h);
  },
  shop(ctx, w, h, r) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#3a2614', '#5a3c20']); ctx.fillRect(0, 0, w, h);
    for (let row = 0; row < 3; row++) {
      const y = h * (0.22 + row * 0.2);
      ctx.fillStyle = '#2a1a0c'; ctx.fillRect(w * 0.05, y, w * 0.9, 8);
      for (let i = 0; i < 12; i++) {
        const x = w * 0.08 + i * w * 0.072, hh = 14 + r() * 14;
        ctx.fillStyle = ['#c0392b', '#2e86c1', '#27ae60', '#8e44ad', '#d4ac0d', '#7f8c8d'][Math.floor(r() * 6)];
        ctx.fillRect(x, y - hh, 10, hh); ctx.fillStyle = 'rgba(255,255,255,.35)'; ctx.fillRect(x + 2, y - hh + 2, 2, hh - 4);
      }
    }
    glow(ctx, w * 0.8, h * 0.15, w * 0.5, 'rgba(255,190,100,.35)');
    ctx.fillStyle = grad(ctx, 0, h * 0.72, 0, h, ['#6b4423', '#4a2e16']); ctx.fillRect(0, h * 0.74, w, h);
    ctx.fillStyle = '#7a5230'; ctx.fillRect(0, h * 0.72, w, 8);
  },
  home(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#4a3422', '#6a4a2e']); ctx.fillRect(0, 0, w, h);
    ctx.fillStyle = '#a9c8e0'; ctx.fillRect(w * 0.12, h * 0.2, w * 0.18, h * 0.26);
    ctx.fillStyle = '#3a2614'; ctx.fillRect(w * 0.2, h * 0.2, 4, h * 0.26); ctx.fillRect(w * 0.12, h * 0.32, w * 0.18, 4);
    ctx.save(); ctx.globalCompositeOperation = 'lighter'; ctx.fillStyle = 'rgba(255,240,200,.12)';
    ctx.beginPath(); ctx.moveTo(w * 0.12, h * 0.2); ctx.lineTo(w * 0.3, h * 0.2); ctx.lineTo(w * 0.6, h); ctx.lineTo(w * 0.3, h); ctx.fill(); ctx.restore();
    glow(ctx, w * 0.78, h * 0.7, w * 0.4, 'rgba(255,140,50,.5)', 0.9 + 0.1 * Math.sin(t * 8));
    ctx.fillStyle = '#7a1f1f'; ctx.beginPath(); ctx.ellipse(w * 0.5, h * 0.92, w * 0.3, h * 0.06, 0, 0, 7); ctx.fill();
    ctx.fillStyle = '#3a2614'; ctx.fillRect(0, h * 0.86, w, 4);
  },
  forest(ctx, w, h, r) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#a9c9cf', '#e6ede2']); ctx.fillRect(0, 0, w, h);
    pines(ctx, r, h * 0.62, 30, w, h * 0.07, '#7f9a94');
    pines(ctx, r, h * 0.74, 24, w, h * 0.09, '#4f6a5e');
    ctx.fillStyle = grad(ctx, 0, h * 0.75, 0, h, ['#7fb3b8', '#3f6f78']); ctx.beginPath(); ctx.moveTo(w * 0.3, h * 0.75); ctx.lineTo(w * 0.55, h * 0.75); ctx.lineTo(w * 0.9, h); ctx.lineTo(w * 0.05, h); ctx.fill();
    ctx.fillStyle = 'rgba(255,255,255,.25)'; ctx.fillRect(0, h * 0.66, w, h * 0.05);
    pines(ctx, r, h * 1.02, 8, w, h * 0.14, '#24372f');
  },
  soulcairn(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#140a1e', '#3e2652', '#86679e']); ctx.fillRect(0, 0, w, h);
    for (let i = 0; i < 5; i++) { const x = r() * w, y = h * (0.15 + r() * 0.3), s = 20 + r() * 40; ctx.fillStyle = '#2a1a36'; ctx.beginPath(); ctx.moveTo(x - s, y); ctx.lineTo(x + s, y); ctx.lineTo(x + s * 0.3, y + s * 0.9); ctx.lineTo(x - s * 0.2, y + s * 0.7); ctx.fill(); }
    ctx.fillStyle = '#1e1228'; for (const x of [0.15, 0.3, 0.7, 0.86]) ctx.fillRect(w * x, h * 0.5, w * 0.04, h * 0.4);
    ctx.fillRect(w * 0.13, h * 0.48, w * 0.22, 10);
    ctx.fillStyle = '#2b1d33'; ctx.fillRect(0, h * 0.86, w, h);
    for (let i = 0; i < 9; i++) { const x = (r() * w + t * 12 * (i % 3 + 1)) % w, y = h * (0.5 + r() * 0.35) - Math.sin(t + i) * 8; glow(ctx, x, y, 18, 'rgba(170,220,255,.8)'); }
  },
  forge(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#2a3550', '#a26a4a', '#e0a060']); ctx.fillRect(0, 0, w, h);
    ridge(ctx, w, h, r, h * 0.6, h * 0.2, w / 6, '#4a3a3a');
    ctx.fillStyle = '#6a625a'; ctx.beginPath(); ctx.moveTo(w * 0.2, h * 0.75); ctx.lineTo(w * 0.32, h * 0.3); ctx.lineTo(w * 0.42, h * 0.22); ctx.lineTo(w * 0.5, h * 0.3); ctx.lineTo(w * 0.6, h * 0.24); ctx.lineTo(w * 0.7, h * 0.32); ctx.lineTo(w * 0.8, h * 0.75); ctx.fill(); // the stone eagle
    glow(ctx, w * 0.5, h * 0.78, w * 0.4, 'rgba(255,120,30,.7)', 0.9 + 0.1 * Math.sin(t * 10));
    ctx.fillStyle = '#2a2622'; ctx.fillRect(0, h * 0.82, w, h);
    ctx.fillStyle = '#1a1816'; ctx.fillRect(w * 0.4, h * 0.74, w * 0.2, h * 0.06); ctx.fillRect(w * 0.46, h * 0.8, w * 0.08, h * 0.06);
    for (let i = 0; i < 18; i++) { ctx.fillStyle = 'rgba(255,190,80,.9)'; ctx.fillRect((w * 0.5 + Math.sin(i * 7 + t) * w * 0.2), h * 0.75 - ((t * 40 + i * 30) % (h * 0.6)), 2, 2); }
  },
  hotspring(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#8aa6c0', '#d9e2ea']); ctx.fillRect(0, 0, w, h);
    ridge(ctx, w, h, r, h * 0.55, h * 0.2, w / 6, '#7d8ea0', '#f5f8fb');
    ctx.fillStyle = '#eef3f7'; ctx.fillRect(0, h * 0.6, w, h);
    ctx.fillStyle = grad(ctx, 0, h * 0.7, 0, h, ['#4fb3b8', '#2a7f8a']); ctx.beginPath(); ctx.ellipse(w * 0.5, h * 0.82, w * 0.45, h * 0.13, 0, 0, 7); ctx.fill();
    ctx.fillStyle = '#6a6a6a'; for (let i = 0; i < 9; i++) { ctx.beginPath(); ctx.ellipse(w * (0.08 + i * 0.11), h * (0.7 + (i % 2) * 0.22), 18, 10, 0, 0, 7); ctx.fill(); }
    for (let i = 0; i < 7; i++) { ctx.fillStyle = 'rgba(255,255,255,.18)'; ctx.beginPath(); ctx.ellipse(w * (0.2 + i * 0.1), h * 0.62 - ((t * 15 + i * 20) % 60), 30, 14, 0, 0, 7); ctx.fill(); }
  },
  blackreach(ctx, w, h, r, t) {
    ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#03060d', '#0b1a2e', '#071019']); ctx.fillRect(0, 0, w, h);
    glow(ctx, w * 0.5, h * 0.12, w * 0.4, 'rgba(255,230,160,.6)'); ctx.fillStyle = '#fff4cf'; ctx.beginPath(); ctx.arc(w * 0.5, h * 0.12, 8, 0, 7); ctx.fill(); // the Sun
    ctx.fillStyle = '#2a2418'; ctx.fillRect(w * 0.46, h * 0.18, w * 0.08, h * 0.5);
    for (let i = 0; i < 6; i++) {
      const x = w * (0.08 + i * 0.17), s = 30 + r() * 30, y = h * 0.86;
      ctx.fillStyle = '#16303a'; ctx.fillRect(x - 4, y - s * 1.6, 8, s * 1.6);
      glow(ctx, x, y - s * 1.6, s * 1.5, 'rgba(60,200,255,.55)', 0.8 + 0.2 * Math.sin(t * 2 + i));
      ctx.fillStyle = '#3fd0ff'; ctx.beginPath(); ctx.ellipse(x, y - s * 1.6, s, s * 0.45, 0, Math.PI, 0); ctx.fill();
    }
    ctx.fillStyle = '#0a141c'; ctx.fillRect(0, h * 0.86, w, h);
  },
};

// A person, flat-illustrated (in the game: the NPC as Phantasm draws them, posed by a pose pack).
// pose: { armL, armR (radians from hanging down, outward positive), lean, talk 0..1, look -1..1, hold, vsign, bob }
function person(ctx, x, y, hh, p, pose = {}) {
  const k = hh / 100, skin = p.skin, out = p.outfit;
  const bob = (pose.bob || 0) * k;
  ctx.save(); ctx.translate(x, y - bob); ctx.rotate(pose.lean || 0);
  ctx.fillStyle = 'rgba(0,0,0,.25)'; ctx.beginPath(); ctx.ellipse(0, bob, 16 * k, 3.5 * k, 0, 0, 7); ctx.fill();
  const hipY = -45 * k, shY = -78 * k, headY = -91 * k;
  ctx.fillStyle = p.legs; ctx.fillRect(-9 * k, hipY, 7.5 * k, 44 * k); ctx.fillRect(1.5 * k, hipY, 7.5 * k, 44 * k);
  ctx.fillStyle = '#2a1e14'; ctx.fillRect(-10 * k, -6 * k, 9 * k, 6 * k); ctx.fillRect(1 * k, -6 * k, 9 * k, 6 * k);
  if (p.style === 'long' || p.style === 'braids') { ctx.fillStyle = p.hair; ctx.beginPath(); ctx.ellipse(0, headY + 6 * k, 10 * k, 15 * k, 0, 0, 7); ctx.fill(); }
  ctx.fillStyle = out;
  ctx.beginPath(); ctx.moveTo(-13 * k, shY); ctx.lineTo(13 * k, shY); ctx.lineTo(10 * k, hipY + 4 * k); ctx.lineTo(13 * k, hipY + 22 * k); ctx.lineTo(-13 * k, hipY + 22 * k); ctx.lineTo(-10 * k, hipY + 4 * k); ctx.closePath(); ctx.fill();
  ctx.fillStyle = 'rgba(255,255,255,.08)'; ctx.fillRect(-12 * k, shY, 8 * k, 30 * k);
  ctx.fillStyle = p.trim; ctx.fillRect(-11 * k, hipY - 1 * k, 22 * k, 4 * k); ctx.fillRect(-1.5 * k, shY, 3 * k, 32 * k);
  const arm = (side, a) => {
    const sx = side * 12 * k, sy = shY + 3 * k, ux = sx + Math.sin(a) * side * 16 * k, uy = sy + Math.cos(a) * 16 * k;
    const b = a + (a > 1.2 ? 0.9 : 0.25), hx = ux + Math.sin(b) * side * 15 * k, hy = uy + Math.cos(b) * 15 * k;
    ctx.strokeStyle = out; ctx.lineWidth = 6 * k; ctx.lineCap = 'round';
    ctx.beginPath(); ctx.moveTo(sx, sy); ctx.lineTo(ux, uy); ctx.lineTo(hx, hy); ctx.stroke();
    ctx.fillStyle = skin; ctx.beginPath(); ctx.arc(hx, hy, 3.2 * k, 0, 7); ctx.fill();
    return [hx, hy];
  };
  const hl = arm(-1, pose.armL != null ? pose.armL : 0.15), hr = arm(1, pose.armR != null ? pose.armR : 0.15);
  if (pose.vsign) { ctx.strokeStyle = skin; ctx.lineWidth = 1.8 * k; const [vx, vy] = hl; ctx.beginPath(); ctx.moveTo(vx, vy); ctx.lineTo(vx - 2.5 * k, vy - 7 * k); ctx.moveTo(vx, vy); ctx.lineTo(vx + 1.5 * k, vy - 7.5 * k); ctx.stroke(); }
  if (pose.hold) {
    const [px, py] = hr; ctx.save(); ctx.translate(px, py - 4 * k); ctx.rotate(0.15);
    ctx.fillStyle = '#8a6a32'; ctx.fillRect(-5 * k, -8 * k, 10 * k, 14 * k);
    ctx.fillStyle = pose.screen || '#7fdcff'; ctx.fillRect(-4 * k, -7 * k, 8 * k, 12 * k);
    if (pose.light) glow(ctx, 0, -6 * k, 26 * k, 'rgba(255,250,230,.9)');
    ctx.restore();
  }
  ctx.fillStyle = skin; ctx.fillRect(-3.5 * k, shY - 6 * k, 7 * k, 7 * k);
  ctx.beginPath(); ctx.arc(0, headY, 9.5 * k, 0, 7); ctx.fill();
  const lx = (pose.look || 0) * 2 * k;
  ctx.fillStyle = p.eyes || '#2a2420'; ctx.beginPath(); ctx.arc(-3.4 * k + lx, headY, 1.2 * k, 0, 7); ctx.arc(3.4 * k + lx, headY, 1.2 * k, 0, 7); ctx.fill();
  if (p.paint) { ctx.fillStyle = p.paint; ctx.globalAlpha = 0.55; ctx.fillRect(-6 * k + lx, headY - 1.5 * k, 12 * k, 2 * k); ctx.globalAlpha = 1; }
  ctx.strokeStyle = '#7a3a2a'; ctx.lineWidth = 1.1 * k;
  const mo = (pose.talk || 0) * 2.6 * k;
  if (mo > 0.4 * k) { ctx.fillStyle = '#5a2020'; ctx.beginPath(); ctx.ellipse(lx, headY + 4.6 * k, 2.4 * k, mo * 0.6 + 0.4 * k, 0, 0, 7); ctx.fill(); }
  else { ctx.beginPath(); ctx.arc(lx, headY + 3 * k, 2.6 * k, 0.3, Math.PI - 0.3); ctx.stroke(); }
  if (p.beard) { ctx.fillStyle = p.beard; ctx.beginPath(); ctx.moveTo(-8 * k, headY + 2 * k); ctx.quadraticCurveTo(0, headY + 16 * k, 8 * k, headY + 2 * k); ctx.quadraticCurveTo(0, headY + 8 * k, -8 * k, headY + 2 * k); ctx.fill(); }
  ctx.fillStyle = p.hair;
  if (p.style === 'hood') { ctx.fillStyle = p.hood; ctx.beginPath(); ctx.arc(0, headY - 1 * k, 12 * k, Math.PI * 0.95, Math.PI * 2.05); ctx.lineTo(11 * k, headY + 12 * k); ctx.lineTo(7.5 * k, headY + 1 * k); ctx.arc(0, headY - 1 * k, 8.5 * k, 0.1, Math.PI - 0.1, true); ctx.lineTo(-11 * k, headY + 12 * k); ctx.fill(); }
  else if (p.style === 'bald') { if (p.hat) { ctx.fillStyle = p.hat; ctx.fillRect(-9 * k, headY - 13 * k, 18 * k, 6 * k); ctx.beginPath(); ctx.arc(0, headY - 13 * k, 9 * k, Math.PI, 0); ctx.fill(); } }
  else if (p.style === 'bun') { ctx.beginPath(); ctx.arc(0, headY - 3 * k, 10 * k, Math.PI, 0); ctx.fill(); ctx.beginPath(); ctx.arc(0, headY - 12 * k, 4.5 * k, 0, 7); ctx.fill(); }
  else { ctx.beginPath(); ctx.arc(0, headY - 2 * k, 10.2 * k, Math.PI * 1.02, Math.PI * 1.98); ctx.quadraticCurveTo(4 * k, headY - 4 * k, -10 * k, headY + 1 * k); ctx.fill(); }
  if (p.style === 'braids') { ctx.fillRect(-11 * k, headY, 3 * k, 18 * k); ctx.fillRect(8 * k, headY, 3 * k, 18 * k); }
  ctx.restore();
}

// Items, as Phantasm's item stills would show them, on a surface (wood, stone, velvet, a tray).
const ITEMS = {
  potion(ctx, s, c) { ctx.fillStyle = 'rgba(230,240,255,.35)'; ctx.beginPath(); ctx.arc(0, -s * 0.35, s * 0.32, 0, 7); ctx.fill(); ctx.fillRect(-s * 0.09, -s * 0.9, s * 0.18, s * 0.3); ctx.fillStyle = c; ctx.beginPath(); ctx.arc(0, -s * 0.35, s * 0.27, 0.1, Math.PI - 0.1); ctx.fill(); ctx.fillStyle = '#6b4423'; ctx.fillRect(-s * 0.1, -s * 1.0, s * 0.2, s * 0.12); ctx.fillStyle = 'rgba(255,255,255,.6)'; ctx.fillRect(-s * 0.18, -s * 0.5, s * 0.05, s * 0.2); },
  sword(ctx, s, c) { ctx.rotate(-0.7); ctx.fillStyle = c; ctx.beginPath(); ctx.moveTo(-s * 0.05, -s * 0.2); ctx.lineTo(s * 0.05, -s * 0.2); ctx.lineTo(s * 0.04, -s * 1.25); ctx.lineTo(0, -s * 1.38); ctx.lineTo(-s * 0.04, -s * 1.25); ctx.fill(); ctx.fillStyle = 'rgba(255,255,255,.4)'; ctx.fillRect(-s * 0.01, -s * 1.2, s * 0.02, s * 0.95); ctx.fillStyle = '#8a6a32'; ctx.fillRect(-s * 0.22, -s * 0.22, s * 0.44, s * 0.06); ctx.fillStyle = '#3a2a1a'; ctx.fillRect(-s * 0.04, -s * 0.16, s * 0.08, s * 0.3); ctx.fillStyle = '#8a6a32'; ctx.beginPath(); ctx.arc(0, s * 0.16, s * 0.06, 0, 7); ctx.fill(); },
  apple(ctx, s, c) { ctx.fillStyle = c; ctx.beginPath(); ctx.arc(-s * 0.12, -s * 0.3, s * 0.28, 0, 7); ctx.arc(s * 0.12, -s * 0.3, s * 0.28, 0, 7); ctx.fill(); ctx.fillStyle = '#4a2e16'; ctx.fillRect(-s * 0.02, -s * 0.7, s * 0.04, s * 0.16); ctx.fillStyle = '#5a8a3a'; ctx.beginPath(); ctx.ellipse(s * 0.1, -s * 0.64, s * 0.1, s * 0.05, -0.5, 0, 7); ctx.fill(); ctx.fillStyle = 'rgba(255,255,255,.4)'; ctx.beginPath(); ctx.arc(-s * 0.2, -s * 0.42, s * 0.06, 0, 7); ctx.fill(); },
  bread(ctx, s, c) { ctx.fillStyle = c; ctx.beginPath(); ctx.ellipse(0, -s * 0.25, s * 0.55, s * 0.25, 0, Math.PI, 0); ctx.lineTo(s * 0.55, -s * 0.1); ctx.lineTo(-s * 0.55, -s * 0.1); ctx.fill(); ctx.strokeStyle = 'rgba(255,230,170,.6)'; ctx.lineWidth = s * 0.04; for (let i = -1; i <= 1; i++) { ctx.beginPath(); ctx.moveTo(i * s * 0.22 - s * 0.08, -s * 0.38); ctx.lineTo(i * s * 0.22 + s * 0.08, -s * 0.2); ctx.stroke(); } },
  cheese(ctx, s, c) { ctx.fillStyle = c; ctx.beginPath(); ctx.ellipse(0, -s * 0.22, s * 0.5, s * 0.18, 0, 0, 7); ctx.fill(); ctx.fillRect(-s * 0.5, -s * 0.22, s, s * 0.18); ctx.beginPath(); ctx.ellipse(0, -s * 0.04, s * 0.5, s * 0.18, 0, 0, Math.PI); ctx.fill(); ctx.fillStyle = 'rgba(255,255,255,.25)'; ctx.beginPath(); ctx.ellipse(0, -s * 0.22, s * 0.5, s * 0.18, 0, 0, 7); ctx.fill(); },
  ring(ctx, s, c) { ctx.strokeStyle = c; ctx.lineWidth = s * 0.08; ctx.beginPath(); ctx.ellipse(0, -s * 0.22, s * 0.25, s * 0.2, 0, 0, 7); ctx.stroke(); ctx.fillStyle = '#c03060'; ctx.beginPath(); ctx.arc(0, -s * 0.44, s * 0.08, 0, 7); ctx.fill(); },
  gem(ctx, s, c) { ctx.fillStyle = c; ctx.beginPath(); ctx.moveTo(0, -s * 0.85); ctx.lineTo(s * 0.28, -s * 0.45); ctx.lineTo(0, -s * 0.05); ctx.lineTo(-s * 0.28, -s * 0.45); ctx.fill(); ctx.fillStyle = 'rgba(255,255,255,.45)'; ctx.beginPath(); ctx.moveTo(0, -s * 0.85); ctx.lineTo(s * 0.1, -s * 0.45); ctx.lineTo(0, -s * 0.2); ctx.lineTo(-s * 0.08, -s * 0.45); ctx.fill(); },
  book(ctx, s, c) { ctx.fillStyle = c; ctx.fillRect(-s * 0.4, -s * 0.36, s * 0.8, s * 0.3); ctx.fillStyle = '#efe4c8'; ctx.fillRect(-s * 0.38, -s * 0.12, s * 0.76, s * 0.06); ctx.fillStyle = '#c9a35a'; ctx.fillRect(-s * 0.1, -s * 0.33, s * 0.2, s * 0.03); },
  helmet(ctx, s, c) { ctx.fillStyle = c; ctx.beginPath(); ctx.arc(0, -s * 0.35, s * 0.32, Math.PI, 0); ctx.lineTo(s * 0.32, -s * 0.08); ctx.lineTo(-s * 0.32, -s * 0.08); ctx.fill(); ctx.fillStyle = '#e8e0c8'; for (const d of [-1, 1]) { ctx.beginPath(); ctx.moveTo(d * s * 0.3, -s * 0.45); ctx.quadraticCurveTo(d * s * 0.6, -s * 0.6, d * s * 0.5, -s * 0.9); ctx.quadraticCurveTo(d * s * 0.45, -s * 0.6, d * s * 0.24, -s * 0.55); ctx.fill(); } ctx.fillStyle = 'rgba(0,0,0,.35)'; ctx.fillRect(-s * 0.04, -s * 0.36, s * 0.08, s * 0.28); },
  coins(ctx, s, c) { for (let i = 0; i < 6; i++) { ctx.fillStyle = i % 2 ? '#d4ac2d' : '#e8c34a'; ctx.beginPath(); ctx.ellipse((i % 3 - 1) * s * 0.22, -s * 0.08 - Math.floor(i / 3) * s * 0.1, s * 0.16, s * 0.07, 0, 0, 7); ctx.fill(); } ctx.fillStyle = '#7a5a3a'; ctx.beginPath(); ctx.arc(s * 0.3, -s * 0.35, s * 0.25, 0, 7); ctx.fill(); ctx.fillStyle = '#5a3a1e'; ctx.fillRect(s * 0.22, -s * 0.62, s * 0.16, s * 0.08); },
  soulgem(ctx, s, c) { glow(ctx, 0, -s * 0.45, s * 0.7, 'rgba(190,120,255,.6)'); ctx.fillStyle = c; ctx.beginPath(); ctx.moveTo(0, -s * 0.95); ctx.lineTo(s * 0.22, -s * 0.5); ctx.lineTo(s * 0.12, -s * 0.06); ctx.lineTo(-s * 0.12, -s * 0.06); ctx.lineTo(-s * 0.22, -s * 0.5); ctx.fill(); ctx.fillStyle = 'rgba(255,255,255,.5)'; ctx.fillRect(-s * 0.04, -s * 0.8, s * 0.05, s * 0.5); },
  arrows(ctx, s, c) { ctx.rotate(-0.25); for (let i = -2; i <= 2; i++) { ctx.strokeStyle = '#8a6a42'; ctx.lineWidth = s * 0.03; ctx.beginPath(); ctx.moveTo(i * s * 0.05, -s * 0.05); ctx.lineTo(i * s * 0.08, -s * 1.1); ctx.stroke(); ctx.fillStyle = c; ctx.beginPath(); ctx.moveTo(i * s * 0.08, -s * 1.22); ctx.lineTo(i * s * 0.08 + s * 0.04, -s * 1.08); ctx.lineTo(i * s * 0.08 - s * 0.04, -s * 1.08); ctx.fill(); ctx.fillStyle = '#e8e8e8'; ctx.fillRect(i * s * 0.05 - s * 0.03, -s * 0.18, s * 0.06, s * 0.12); } },
};
const SURFACES = {
  wood(ctx, w, h, r) { ctx.fillStyle = '#7a4f2a'; ctx.fillRect(0, 0, w, h); for (let i = 0; i < 6; i++) { ctx.fillStyle = i % 2 ? 'rgba(0,0,0,.08)' : 'rgba(255,220,160,.05)'; ctx.fillRect(0, i * h / 6, w, h / 6); ctx.fillStyle = 'rgba(40,20,5,.5)'; ctx.fillRect(0, i * h / 6, w, 1.5); } ctx.strokeStyle = 'rgba(50,25,8,.25)'; ctx.lineWidth = 1; for (let i = 0; i < 26; i++) { const y = r() * h; ctx.beginPath(); ctx.moveTo(0, y); ctx.bezierCurveTo(w * 0.3, y + r() * 8 - 4, w * 0.6, y + r() * 8 - 4, w, y + r() * 6 - 3); ctx.stroke(); } },
  stone(ctx, w, h, r) { ctx.fillStyle = '#7d7a74'; ctx.fillRect(0, 0, w, h); for (let y = 0; y < h; y += h / 4) for (let x = (y / (h / 4)) % 2 ? -w / 6 : 0; x < w; x += w / 3) { ctx.fillStyle = `rgba(${90 + r() * 40},${88 + r() * 36},${82 + r() * 30},1)`; ctx.fillRect(x + 2, y + 2, w / 3 - 4, h / 4 - 4); } for (let i = 0; i < 400; i++) { ctx.fillStyle = `rgba(0,0,0,${r() * 0.12})`; ctx.fillRect(r() * w, r() * h, 2, 2); } },
  velvet(ctx, w, h, r) { ctx.fillStyle = grad(ctx, 0, 0, w, h, ['#4a0f1c', '#7a1a2c', '#3a0a14']); ctx.fillRect(0, 0, w, h); for (let i = 0; i < 5; i++) { ctx.fillStyle = 'rgba(255,255,255,.04)'; ctx.beginPath(); ctx.ellipse(r() * w, r() * h, w * 0.4, h * 0.08, r(), 0, 7); ctx.fill(); } },
  tray(ctx, w, h) { ctx.fillStyle = grad(ctx, 0, 0, 0, h, ['#d8c08a', '#9a7a3a', '#c9a35a']); ctx.fillRect(0, 0, w, h); ctx.strokeStyle = 'rgba(80,50,10,.4)'; ctx.lineWidth = 6; ctx.strokeRect(10, 10, w - 20, h - 20); },
};

// The image cache: every picture is drawn once and kept as a data URL.
const cache = new Map();
function render(key, w, h, draw) {
  if (cache.has(key)) return cache.get(key);
  const c = canvas(w, h), ctx = c.getContext('2d');
  draw(ctx, w, h);
  let url = '';
  try { url = c.toDataURL('image/jpeg', 0.86); } catch (e) { url = ''; }
  if (!url || url.length < 32) { try { url = c.toDataURL('image/png'); } catch (e) { url = ''; } }
  cache.set(key, url);
  return url;
}
// A photo: a place, people in it, a filter. o = { scene, seed, people: [[who, x 0..1, y 0..1, height 0..1, pose]], filter, w, h, selfie }
function photo(o) {
  const w = o.w || 480, h = o.h || 360;
  return render('ph' + JSON.stringify(o), w, h, (ctx) => {
    const r = rng(o.seed || hash(o.scene));
    SCENES[o.scene](ctx, w, h, r, o.t || 0);
    (o.people || []).forEach(([who, x, y, s, pose]) => person(ctx, x * w, y * h, s * h, CH[who].p, pose || {}));
    if (o.dragon) dragon(ctx, w * o.dragon[0], h * o.dragon[1], o.dragon[2], '#0d0f13', 1);
    if (o.filter) FILTERS[o.filter].bake(ctx, w, h, 0);
    if (o.selfie) { const g = ctx.createRadialGradient(w / 2, h / 2, h * 0.3, w / 2, h / 2, h * 0.8); g.addColorStop(0, 'rgba(0,0,0,0)'); g.addColorStop(1, 'rgba(0,0,0,.35)'); ctx.fillStyle = g; ctx.fillRect(0, 0, w, h); }
  });
}
function avatar(who, size = 160) {
  const c = CH[who];
  return render('av' + who + size, size, size, (ctx) => {
    ctx.fillStyle = grad(ctx, 0, 0, size, size, c.bg || ['#5a6e86', '#2a3646']); ctx.fillRect(0, 0, size, size);
    person(ctx, size / 2, size * 2.86, size * 2.6, c.p, { armL: 0.15, armR: 0.15 });
  });
}
function goods(item, surface, seed) {
  return render('gd' + item.kind + item.color + surface + seed, 300, 300, (ctx, w, h) => {
    const r = rng(seed);
    SURFACES[surface](ctx, w, h, r);
    const g = ctx.createRadialGradient(w / 2, h * 0.35, 10, w / 2, h / 2, w * 0.75); g.addColorStop(0, 'rgba(255,240,210,.18)'); g.addColorStop(1, 'rgba(0,0,0,.45)'); ctx.fillStyle = g; ctx.fillRect(0, 0, w, h);
    ctx.save(); ctx.translate(w / 2, h * 0.72);
    ctx.fillStyle = 'rgba(0,0,0,.35)'; ctx.beginPath(); ctx.ellipse(0, 0, w * 0.26, h * 0.05, 0, 0, 7); ctx.fill();
    ITEMS[item.kind](ctx, w * 0.42, item.color); ctx.restore();
  });
}
