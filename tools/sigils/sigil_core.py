"""The painter behind the gods' sigils (make_sigils.py): shapes drawn with cairo in a 100 x 100 box, then lit as
struck metal, enamel, bone or glass (a height field from each shape's distance to its edge, its normals, a light from
the upper left, a sky-and-ground reflection for metals), laid over a painted ground (gradients, cloud noise, brush
texture, motes) inside an engraved ring, with shadows, glow and grain. Everything is drawn here; nothing is copied.
"""
import math, random
import numpy as np, cv2
import cairocffi as cairo

S = 1024            # the working size; the sigils are saved at half that
U = S / 100.0       # pixels per unit of the 100 x 100 box


# ---- masks -----------------------------------------------------------------------------------------------------------
class Pen:
    """A cairo context in the 100 x 100 box; mask() turns what was filled or stroked into an alpha array."""
    def __init__(self):
        self.surf = cairo.ImageSurface(cairo.FORMAT_A8, S, S)
        self.c = cairo.Context(self.surf)
        self.c.scale(U, U)
        self.c.set_source_rgba(1, 1, 1, 1)
        self.c.set_line_cap(cairo.LINE_CAP_ROUND)
        self.c.set_line_join(cairo.LINE_JOIN_ROUND)

    def mask(self):
        self.surf.flush()
        buf = np.frombuffer(self.surf.get_data(), np.uint8).reshape(S, self.surf.get_stride())[:, :S]
        return buf.astype(np.float32) / 255.0


def draw(fn):
    p = Pen()
    fn(p.c)
    return p.mask()


def sub(a, b): return np.clip(a - b, 0, 1)
def add(*ms): return np.clip(sum(ms), 0, 1)
def mul(a, b): return a * b


# ---- shape helpers (cairo, in the 100 box) -----------------------------------------------------------------------------
def circle(c, x, y, r): c.new_sub_path(); c.arc(x, y, r, 0, 2 * math.pi)
def ellipse(c, x, y, rx, ry, ang=0):
    c.save(); c.translate(x, y); c.rotate(ang); c.scale(rx, ry); c.new_sub_path(); c.arc(0, 0, 1, 0, 2 * math.pi); c.restore()
def poly(c, pts, close=True):
    c.move_to(*pts[0])
    for p in pts[1:]: c.line_to(*p)
    if close: c.close_path()
def star(c, x, y, ro, ri, n, rot=-math.pi / 2):
    pts = []
    for i in range(n * 2):
        r = ro if i % 2 == 0 else ri
        a = rot + i * math.pi / n
        pts.append((x + math.cos(a) * r, y + math.sin(a) * r))
    poly(c, pts)
def teardrop(c, x, y, length, width, ang):
    """A pointed drop from (x, y) (its round end) toward ang: feathers, petals, flames' cores."""
    c.save(); c.translate(x, y); c.rotate(ang)
    c.move_to(0, -width); c.curve_to(length * 0.45, -width * 1.05, length * 0.8, -width * 0.45, length, 0)
    c.curve_to(length * 0.8, width * 0.45, length * 0.45, width * 1.05, 0, width)
    c.curve_to(-width * 0.9, width, -width * 0.9, -width, 0, -width); c.close_path(); c.restore()
def feather(c, x, y, length, width, ang):
    """A flight feather from its quill end (x, y) toward ang, its tip rounded."""
    c.save(); c.translate(x, y); c.rotate(ang)
    c.move_to(0, -width * 0.3)
    c.curve_to(length * 0.3, -width, length * 0.7, -width, length - width * 0.9, -width * 0.85)
    c.arc(length - width * 0.9, 0, width * 0.85, -math.pi / 2, math.pi / 2)
    c.curve_to(length * 0.7, width, length * 0.3, width, 0, width * 0.3)
    c.close_path(); c.restore()
def bird_wing(side, sx, sy, span, lift, droop=0.0):
    """A spread bird's wing from the shoulder (sx, sy): masks back to front (primaries, secondaries, coverts, the
    leading edge). lift: the arm's rise above level in radians; droop bends the feathers' fan downward."""
    def at(c):
        c.save(); c.translate(sx, sy); c.scale(side, 1)
    da = -lift
    wrist = (math.cos(da) * span * 0.42, math.sin(da) * span * 0.42)
    tipd = da + lift * 0.35
    prim = Pen(); c = prim.c; at(c)
    for i in range(8):
        t = i / 7
        ax, ay = wrist[0] + math.cos(tipd) * span * 0.18 * t, wrist[1] + math.sin(tipd) * span * 0.18 * t
        ang = tipd - 0.15 + (1 - t) * (1.15 + droop)
        feather(c, ax, ay, span * (0.38 + 0.24 * t), 1.6 + 0.4 * (1 - t), ang); c.fill()
    c.restore()
    sec = Pen(); c = sec.c; at(c)
    for i in range(9):
        t = i / 8
        ax, ay = wrist[0] * (1 - t * 0.95), wrist[1] * (1 - t * 0.95)
        ang = da + math.pi / 2 - 0.25 - 0.25 * t + droop * 0.5
        feather(c, ax, ay, span * (0.30 - 0.06 * t), 2.2, ang); c.fill()
    c.restore()
    cov = Pen(); c = cov.c; at(c)
    for row, (ln, w, off) in enumerate(((span * 0.17, 1.9, 0.0), (span * 0.1, 1.6, -1.6))):
        for i in range(10):
            t = i / 9
            ax, ay = wrist[0] * (1 - t) + math.cos(da - math.pi / 2) * off, wrist[1] * (1 - t) + math.sin(da - math.pi / 2) * off
            feather(c, ax, ay, ln, w, da + math.pi / 2 - 0.45 + droop * 0.3); c.fill()
    c.restore()
    edge = Pen(); c = edge.c; at(c)
    tapered(c, bez((0, 0), (wrist[0] * 0.4, wrist[1] * 0.4 - 1.5), (wrist[0] * 0.8, wrist[1] * 0.9 - 1), wrist, 20) + bez(wrist, (wrist[0] + math.cos(tipd) * span * 0.1, wrist[1] + math.sin(tipd) * span * 0.1 - 0.6), (wrist[0] + math.cos(tipd) * span * 0.16, wrist[1] + math.sin(tipd) * span * 0.16), (wrist[0] + math.cos(tipd) * span * 0.2, wrist[1] + math.sin(tipd) * span * 0.2), 12)[1:], 3.6, 1.2); c.fill()
    c.restore()
    return prim.mask(), sec.mask(), cov.mask(), edge.mask()
def leaf(c, x, y, length, width, ang):
    c.save(); c.translate(x, y); c.rotate(ang)
    c.move_to(0, 0); c.curve_to(length * 0.3, -width, length * 0.7, -width, length, 0)
    c.curve_to(length * 0.7, width, length * 0.3, width, 0, 0); c.close_path(); c.restore()
def bez(p0, p1, p2, p3, n=48):
    out = []
    for i in range(n + 1):
        t = i / n; m = 1 - t
        out.append((m ** 3 * p0[0] + 3 * m * m * t * p1[0] + 3 * m * t * t * p2[0] + t ** 3 * p3[0],
                    m ** 3 * p0[1] + 3 * m * m * t * p1[1] + 3 * m * t * t * p2[1] + t ** 3 * p3[1]))
    return out
def tapered(c, pts, w0, w1, round_end=True):
    """A stroke along pts whose width runs from w0 to w1: tentacles, antlers, serpents, flames' tongues."""
    left, right = [], []
    n = len(pts)
    for i, (x, y) in enumerate(pts):
        a = pts[max(i - 1, 0)]; b = pts[min(i + 1, n - 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]; l = math.hypot(dx, dy) or 1
        nx, ny = -dy / l, dx / l
        w = (w0 + (w1 - w0) * (i / (n - 1))) / 2
        left.append((x + nx * w, y + ny * w)); right.append((x - nx * w, y - ny * w))
    poly(c, left + right[::-1])
    if round_end:
        circle(c, pts[0][0], pts[0][1], w0 / 2)
def spiral(cx, cy, r0, r1, turns, a0=0, n=160):
    return [(cx + math.cos(a0 + t * turns * 2 * math.pi) * (r0 + (r1 - r0) * t), cy + math.sin(a0 + t * turns * 2 * math.pi) * (r0 + (r1 - r0) * t)) for t in (i / n for i in range(n + 1))]
def ring(c, x, y, r0, r1):
    circle(c, x, y, r1); c.new_sub_path(); c.arc_negative(x, y, r0, 2 * math.pi, 0)
def stroke(c, w):
    c.set_line_width(w); c.stroke()


# ---- materials ---------------------------------------------------------------------------------------------------------
def rgb(*v): return np.array(v, np.float32) / 255.0
MAT = {
    'gold':     dict(d=rgb(70, 40, 6), m=rgb(196, 142, 44), l=rgb(255, 226, 140), s=rgb(255, 248, 214), sh=36, env=0.55),
    'paleGold': dict(d=rgb(90, 70, 30), m=rgb(214, 182, 110), l=rgb(255, 240, 196), s=rgb(255, 252, 236), sh=40, env=0.5),
    'silver':   dict(d=rgb(48, 50, 58), m=rgb(162, 168, 180), l=rgb(238, 241, 250), s=rgb(255, 255, 255), sh=48, env=0.6),
    'steel':    dict(d=rgb(36, 40, 48), m=rgb(126, 136, 150), l=rgb(214, 222, 234), s=rgb(246, 250, 255), sh=44, env=0.55),
    'bronze':   dict(d=rgb(58, 30, 12), m=rgb(166, 98, 44), l=rgb(240, 178, 104), s=rgb(255, 228, 190), sh=30, env=0.45),
    'rosegold': dict(d=rgb(80, 36, 34), m=rgb(204, 124, 110), l=rgb(255, 206, 192), s=rgb(255, 238, 230), sh=40, env=0.5),
    'ebony':    dict(d=rgb(6, 6, 10), m=rgb(34, 30, 44), l=rgb(110, 98, 136), s=rgb(196, 186, 236), sh=64, env=0.35),
    'bone':     dict(d=rgb(84, 72, 54), m=rgb(198, 186, 158), l=rgb(250, 244, 224), s=rgb(255, 250, 236), sh=10, env=0.1),
    'iron':     dict(d=rgb(22, 22, 24), m=rgb(78, 78, 84), l=rgb(156, 156, 162), s=rgb(210, 210, 216), sh=18, env=0.3),
    'verdigris': dict(d=rgb(16, 42, 34), m=rgb(66, 134, 104), l=rgb(168, 220, 190), s=rgb(220, 255, 236), sh=20, env=0.25),
    'crimson':  dict(d=rgb(50, 4, 8), m=rgb(164, 18, 28), l=rgb(255, 110, 100), s=rgb(255, 220, 220), sh=70, env=0.3),
    'daedric':  dict(d=rgb(20, 4, 4), m=rgb(86, 18, 14), l=rgb(196, 64, 36), s=rgb(255, 170, 120), sh=50, env=0.3),
    'crystal':  dict(d=rgb(50, 62, 86), m=rgb(160, 182, 216), l=rgb(246, 250, 255), s=rgb(255, 255, 255), sh=90, env=0.7),
    'moon':     dict(d=rgb(62, 66, 96), m=rgb(180, 186, 214), l=rgb(248, 248, 255), s=rgb(255, 255, 255), sh=56, env=0.55),
    'amethyst': dict(d=rgb(34, 10, 54), m=rgb(124, 64, 176), l=rgb(226, 186, 255), s=rgb(250, 236, 255), sh=70, env=0.4),
    'jade':     dict(d=rgb(10, 40, 24), m=rgb(50, 140, 90), l=rgb(170, 236, 190), s=rgb(230, 255, 240), sh=60, env=0.35),
    'sapphire': dict(d=rgb(8, 20, 60), m=rgb(40, 84, 176), l=rgb(150, 190, 255), s=rgb(230, 240, 255), sh=70, env=0.4),
    'ash':      dict(d=rgb(18, 16, 16), m=rgb(64, 58, 56), l=rgb(130, 120, 112), s=rgb(170, 160, 150), sh=8, env=0.1),
    'wood':     dict(d=rgb(40, 22, 10), m=rgb(110, 70, 38), l=rgb(186, 136, 86), s=rgb(220, 190, 150), sh=10, env=0.1),
    'vellum':   dict(d=rgb(110, 92, 62), m=rgb(214, 196, 158), l=rgb(252, 244, 222), s=rgb(255, 250, 236), sh=8, env=0.05),
    'flesh':    dict(d=rgb(70, 40, 40), m=rgb(150, 96, 92), l=rgb(220, 170, 160), s=rgb(255, 230, 220), sh=14, env=0.1),
    'leaf':     dict(d=rgb(14, 40, 16), m=rgb(56, 120, 50), l=rgb(150, 210, 120), s=rgb(220, 255, 200), sh=16, env=0.1),
    'rose':     dict(d=rgb(70, 6, 24), m=rgb(190, 40, 72), l=rgb(255, 150, 170), s=rgb(255, 230, 236), sh=24, env=0.15),
    'wine':     dict(d=rgb(40, 0, 10), m=rgb(120, 10, 30), l=rgb(220, 70, 90), s=rgb(255, 200, 210), sh=80, env=0.3),
}

_LIGHT = np.array([-0.52, -0.62, 0.58], np.float32); _LIGHT /= np.linalg.norm(_LIGHT)
_HALF = _LIGHT + np.array([0, 0, 1], np.float32); _HALF /= np.linalg.norm(_HALF)


def noise(seed, scales=(4, 8, 16, 32, 64), weights=None):
    rng = np.random.default_rng(seed)
    out = np.zeros((S, S), np.float32)
    weights = weights or [1.0 / (i + 1) for i in range(len(scales))]
    for sc, w in zip(scales, weights):
        g = rng.random((sc, sc), dtype=np.float32)
        out += cv2.resize(g, (S, S), interpolation=cv2.INTER_CUBIC) * w
    out -= out.min(); out /= max(out.max(), 1e-6)
    return out


_GRAIN = None
def grain_field():
    global _GRAIN
    if _GRAIN is None:
        _GRAIN = noise(991, scales=(128, 256, 512), weights=(0.5, 0.35, 0.25))
    return _GRAIN


def shade(alpha, mat, bevel=2.2, dome=0.0, hammer=0.0, seed=0, flat=False, tint=None):
    """Light a shape as its material: returns (rgb, alpha). bevel: the edge's rounding in units; dome: a swell over the
    whole shape (0..1); hammer: hammered-metal pitting."""
    m = MAT[mat] if isinstance(mat, str) else mat
    a = np.clip(alpha, 0, 1)
    binm = (a > 0.5).astype(np.uint8)
    dist = cv2.distanceTransform(binm, cv2.DIST_L2, 5) / U
    h = np.clip(dist / bevel, 0, 1); h = h * h * (3 - 2 * h)
    if dome:
        far = cv2.GaussianBlur(dist, (0, 0), 6)
        h = h + dome * far / max(far.max(), 1e-6) * 2.2
    if hammer:
        hammer *= 0.35   # a light planish: enough to break the light up, never rough stone
        h = h + hammer * (noise(seed + 7, scales=(48, 96, 160), weights=(0.6, 0.3, 0.2)) - 0.5) * binm
    h = cv2.GaussianBlur(h.astype(np.float32), (0, 0), 1.1)
    k = 26.0 if not flat else 6.0
    gx = cv2.Sobel(h, cv2.CV_32F, 1, 0, ksize=3) * k
    gy = cv2.Sobel(h, cv2.CV_32F, 0, 1, ksize=3) * k
    nz = np.ones_like(h)
    inv = 1.0 / np.sqrt(gx * gx + gy * gy + 1.0)
    nx, ny, nz = -gx * inv, -gy * inv, nz * inv
    ndl = np.clip(nx * _LIGHT[0] + ny * _LIGHT[1] + nz * _LIGHT[2], 0, 1)
    ndh = np.clip(nx * _HALF[0] + ny * _HALF[1] + nz * _HALF[2], 0, 1)
    spec = ndh ** m['sh']
    t = ndl[..., None]
    col = np.where(t < 0.55, m['d'] + (m['m'] - m['d']) * (t / 0.55), m['m'] + (m['l'] - m['m']) * ((t - 0.55) / 0.45))
    # metals reflect a bright sky above and a dark ground below
    env = m['env']
    if env:
        sky = np.clip(-ny * 0.5 + 0.5, 0, 1)[..., None]
        col = col * (1 - env * 0.35) + (m['l'] * sky + m['d'] * (1 - sky)) * env * 0.35
    col = col + spec[..., None] * m['s'] * 0.85
    if tint is not None:
        col = col * np.array(tint, np.float32)
    return np.clip(col, 0, 1.4), a


# ---- the painting ------------------------------------------------------------------------------------------------------
def blur_u(img, units):
    """A wide blur done at quarter size (cheap), back to full size."""
    small = cv2.resize(img, (S // 4, S // 4), interpolation=cv2.INTER_AREA)
    small = cv2.GaussianBlur(small, (0, 0), max(units * U / 4, 0.5))
    return cv2.resize(small, (S, S), interpolation=cv2.INTER_LINEAR)


class Canvas:
    def __init__(self, ground, seed):
        self.seed = seed
        self.rgb = np.zeros((S, S, 3), np.float32)
        self.paint_ground(ground)

    def paint_ground(self, g):
        yy, xx = np.mgrid[0:S, 0:S].astype(np.float32) / U
        cx, cy = g.get('center', (50, 46))
        r = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / 50.0
        c0, c1 = np.array(g['inner'], np.float32) / 255, np.array(g['outer'], np.float32) / 255
        t = np.clip(r, 0, 1)[..., None] ** g.get('falloff', 1.2)
        col = c0 * (1 - t) + c1 * t
        if 'split' in g:   # two halves (Sheogorath's)
            left = np.array(g['split'][0], np.float32) / 255; right = np.array(g['split'][1], np.float32) / 255
            ramp = np.clip((xx - 50) / 3 + 0.5, 0, 1)[..., None]
            col = col * 0.45 + (left * (1 - ramp) + right * ramp) * 0.55 * (1 - t * 0.5)
        if 'band' in g:     # a horizontal band of colour (Azura's dusk, a horizon)
            bc = np.array(g['band'][0], np.float32) / 255; by, bw = g['band'][1], g['band'][2]
            k = np.exp(-((yy - by) / bw) ** 2)[..., None]
            col = col * (1 - k * 0.6) + bc * k * 0.6
        n1 = noise(self.seed + 1, scales=(3, 6, 12, 24), weights=(1, .6, .35, .2))
        n2 = noise(self.seed + 2, scales=(5, 10, 20, 40, 80), weights=(1, .5, .3, .2, .1))
        neb = np.array(g.get('cloud', g['inner']), np.float32) / 255
        cloud = np.clip((n1 - 0.45) * 2.2, 0, 1)[..., None] * g.get('cloudAmt', 0.45)
        col = col * (1 - cloud) + (col * 0.4 + neb * 0.8) * cloud
        col = col * (0.9 + 0.2 * n2[..., None])
        # brush strokes: noise smeared along a slant
        bn = noise(self.seed + 3, scales=(64, 128, 256), weights=(1, .6, .4))
        ang = g.get('brush', 25)
        kern = np.zeros((31, 31), np.float32); kern[15, :] = 1
        rot = cv2.getRotationMatrix2D((15, 15), ang, 1.0)
        kern = cv2.warpAffine(kern, rot, (31, 31)); kern /= kern.sum()
        bn = cv2.filter2D(bn, -1, kern)
        col = col * (0.93 + 0.14 * bn[..., None])
        self.rgb = col.astype(np.float32)
        # motes: stars, embers, spores, snow
        if g.get('motes'):
            rng = random.Random(self.seed)
            kind, colr, count = g['motes']
            mc = np.array(colr, np.float32) / 255
            p = Pen(); c = p.c
            for _ in range(count):
                a = rng.random() * 2 * math.pi; rr = math.sqrt(rng.random()) * 44
                x, y = 50 + math.cos(a) * rr, 50 + math.sin(a) * rr
                s = rng.choice([0.25, 0.35, 0.5, 0.7]) * (1.6 if kind == 'spore' else 1)
                if kind == 'star' and rng.random() < 0.18: star(c, x, y, s * 2.6, s * 0.5, 4, rng.random())
                else: circle(c, x, y, s)
                c.fill()
            m = p.mask()
            glow = blur_u(m, 0.9)
            self.rgb = self.rgb + (m[..., None] * 0.9 + glow[..., None] * 1.6) * mc

    def glow(self, alpha, color, radius=4.0, strength=1.0):
        g = blur_u(alpha, radius)
        self.rgb = self.rgb + g[..., None] * (np.array(color, np.float32) / 255) * strength

    def shadow(self, alpha, off=(0.9, 1.3), radius=1.6, strength=0.65):
        M = np.float32([[1, 0, off[0] * U], [0, 1, off[1] * U]])
        sh = cv2.warpAffine(alpha, M, (S, S))
        sh = blur_u(sh, radius) * strength
        self.rgb = self.rgb * (1 - np.clip(sh, 0, 0.9)[..., None])

    def put(self, layer, shadow=True, sh_strength=0.6):
        col, a = layer
        if shadow: self.shadow(a, strength=sh_strength)
        a3 = a[..., None]
        self.rgb = self.rgb * (1 - a3) + col * a3

    def light(self, alpha, color, strength=1.0):
        """An emissive shape: added light plus its bloom."""
        c = np.array(color, np.float32) / 255
        self.rgb = self.rgb * (1 - alpha[..., None] * 0.5) + alpha[..., None] * c * strength
        self.glow(alpha, color, 2.2, 0.9 * strength)

    def finish(self, ring_mat, ornament, ring_glow=None, vignette=0.55):
        yy, xx = np.mgrid[0:S, 0:S].astype(np.float32) / U
        r = np.sqrt((xx - 50) ** 2 + (yy - 50) ** 2)
        # a vignette inside the ring
        v = np.clip((r - 22) / 24, 0, 1) ** 1.6
        self.rgb = self.rgb * (1 - v[..., None] * vignette)
        # the ring: a band of metal, its ornament cut into it, and its inner lip
        band = draw(lambda c: (ring(c, 50, 50, 44.2, 49.6), c.fill()))
        cut = draw(lambda c: ornament(c))
        lip = draw(lambda c: (ring(c, 50, 50, 43.2, 44.6), c.fill()))
        self.shadow(add(band, lip), off=(0, 0), radius=2.4, strength=0.8)
        col, a = shade(sub(band, cut * 0.85), ring_mat, bevel=1.6, hammer=0.12, seed=self.seed)
        a3 = a[..., None]
        self.rgb = self.rgb * (1 - a3) + col * a3
        if ring_glow is not None:
            self.light(cut * band, ring_glow, 0.9)
        else:   # the cuts read as engraved: dark, with a lit lower edge
            colc, ac = shade(cut * band, ring_mat, bevel=0.5, tint=(0.35, 0.35, 0.35))
            self.rgb = self.rgb * (1 - ac[..., None]) + colc * ac[..., None]
        coll, al = shade(lip, ring_mat, bevel=0.6)
        self.rgb = self.rgb * (1 - al[..., None]) + coll * al[..., None]
        # grain, a gentle tone curve
        gr = grain_field()
        self.rgb = self.rgb * (0.965 + 0.07 * gr[..., None])
        self.rgb = np.clip(self.rgb, 0, None)
        self.rgb = self.rgb / (1 + self.rgb * 0.18) * 1.12   # soft highlight roll-off
        disc = draw(lambda c: (circle(c, 50, 50, 49.6), c.fill()))
        return self.rgb, disc

    def save(self, path, ring_mat, ornament, ring_glow=None, size=512):
        rgb, disc = self.finish(ring_mat, ornament, ring_glow)
        img = np.dstack([np.clip(rgb, 0, 1) * 255, disc * 255]).astype(np.uint8)
        img = cv2.resize(img, (size, size), interpolation=cv2.INTER_AREA)
        cv2.imwrite(str(path), cv2.cvtColor(img, cv2.COLOR_RGBA2BGRA))
        return img


# ---- ring ornaments (cut into the ring band, r 44.2..49.6) ------------------------------------------------------------------
def orn_dots(n=36, r=46.9, s=0.75):
    def f(c):
        for i in range(n):
            a = i / n * 2 * math.pi; circle(c, 50 + math.cos(a) * r, 50 + math.sin(a) * r, s if i % 3 else s * 1.4); c.fill()
    return f
def orn_ticks(n=60, major=5):
    def f(c):
        for i in range(n):
            a = i / n * 2 * math.pi; l = 2.6 if i % major == 0 else 1.4
            c.move_to(50 + math.cos(a) * (46.9 - l / 2), 50 + math.sin(a) * (46.9 - l / 2)); c.line_to(50 + math.cos(a) * (46.9 + l / 2), 50 + math.sin(a) * (46.9 + l / 2))
            stroke(c, 0.45 if i % major else 0.7)
    return f
def orn_leaves(n=28):
    def f(c):
        for i in range(n):
            a = i / n * 2 * math.pi
            leaf(c, 50 + math.cos(a) * 46.9, 50 + math.sin(a) * 46.9, 3.2, 0.9, a + math.pi / 2 + 0.5); c.fill()
        c.arc(50, 50, 46.9, 0, 2 * math.pi); stroke(c, 0.25)
    return f
def orn_flames(n=24):
    def f(c):
        for i in range(n):
            a = i / n * 2 * math.pi
            teardrop(c, 50 + math.cos(a) * 45.4, 50 + math.sin(a) * 45.4, 3.4, 0.8, a + 0.35); c.fill()
    return f
def orn_thorns(n=30):
    def f(c):
        c.arc(50, 50, 46.9, 0, 2 * math.pi); stroke(c, 0.6)
        for i in range(n):
            a = i / n * 2 * math.pi; x, y = 50 + math.cos(a) * 46.9, 50 + math.sin(a) * 46.9
            t = a + math.pi / 2
            poly(c, [(x - math.cos(t) * 0.6, y - math.sin(t) * 0.6), (x + math.cos(a + 0.6) * 2.2, y + math.sin(a + 0.6) * 2.2), (x + math.cos(t) * 0.6, y + math.sin(t) * 0.6)]); c.fill()
    return f
def orn_stars(n=16):
    def f(c):
        for i in range(n):
            a = i / n * 2 * math.pi; star(c, 50 + math.cos(a) * 46.9, 50 + math.sin(a) * 46.9, 1.7 if i % 2 == 0 else 1.0, 0.45, 4 if i % 2 else 8, a); c.fill()
    return f
def orn_links(n=22):
    def f(c):
        for i in range(n):
            a = i / n * 2 * math.pi
            c.save(); c.translate(50 + math.cos(a) * 46.9, 50 + math.sin(a) * 46.9); c.rotate(a + math.pi / 2)
            c.new_sub_path(); c.arc(-1.2, 0, 0.9, math.pi / 2, 3 * math.pi / 2); c.arc(1.2, 0, 0.9, -math.pi / 2, math.pi / 2); c.close_path()
            c.restore(); stroke(c, 0.45)
    return f
def orn_waves(n=18):
    def f(c):
        pts = [(50 + math.cos(t) * (46.9 + 1.2 * math.sin(t * n)), 50 + math.sin(t) * (46.9 + 1.2 * math.sin(t * n))) for t in (i / 720 * 2 * math.pi for i in range(721))]
        poly(c, pts, close=False); stroke(c, 0.55)
        pts = [(50 + math.cos(t) * (46.9 - 1.2 * math.sin(t * n)), 50 + math.sin(t) * (46.9 - 1.2 * math.sin(t * n))) for t in (i / 720 * 2 * math.pi for i in range(721))]
        poly(c, pts, close=False); stroke(c, 0.35)
    return f
def orn_eyes(n=12):
    def f(c):
        for i in range(n):
            a = i / n * 2 * math.pi; x, y = 50 + math.cos(a) * 46.9, 50 + math.sin(a) * 46.9
            c.save(); c.translate(x, y); c.rotate(a + math.pi / 2); c.move_to(-2, 0); c.curve_to(-0.8, -1.2, 0.8, -1.2, 2, 0); c.curve_to(0.8, 1.2, -0.8, 1.2, -2, 0); c.close_path(); c.restore()
            c.fill()
    return f
def orn_grid(n=48):
    def f(c):
        for r in (45.3, 48.5):
            c.arc(50, 50, r, 0, 2 * math.pi); stroke(c, 0.35)
        for i in range(n):
            a = i / n * 2 * math.pi
            c.move_to(50 + math.cos(a) * 45.3, 50 + math.sin(a) * 45.3); c.line_to(50 + math.cos(a) * 48.5, 50 + math.sin(a) * 48.5); stroke(c, 0.3)
    return f
def orn_web(n=24):
    def f(c):
        for i in range(n):
            a = i / n * 2 * math.pi; b = (i + 1) / n * 2 * math.pi
            c.move_to(50 + math.cos(a) * 44.8, 50 + math.sin(a) * 44.8); c.line_to(50 + math.cos(a) * 49, 50 + math.sin(a) * 49); stroke(c, 0.3)
            for r in (46.1, 47.6):
                m = (a + b) / 2
                c.move_to(50 + math.cos(a) * r, 50 + math.sin(a) * r)
                c.curve_to(50 + math.cos(m) * (r - 0.8), 50 + math.sin(m) * (r - 0.8), 50 + math.cos(m) * (r - 0.8), 50 + math.sin(m) * (r - 0.8), 50 + math.cos(b) * r, 50 + math.sin(b) * r)
                stroke(c, 0.28)
    return f
