#!/usr/bin/env python3
"""Paints the sigils World chat shows as the gods' portraits (they have no body to take a picture of) and the emblems
for creatures whose picture cannot be taken. Each is Oculory's own drawing of a lore motif (Azura's moon and star,
Mephala's web, Hermaeus Mora's eyes...), lit as metal, enamel and light by sigil_core.py.

Writes dist/Magelight/Oculory/avatars/divine_<name>.png (512 x 512, round, transparent outside the ring) and
emblem_<kind>.png. Run from the repository: python3 tools/sigils/make_sigils.py [--sheet FILE] [name ...]
"""
import math, pathlib, sys
import numpy as np, cv2
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from sigil_core import *   # noqa: F401,F403

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / 'dist' / 'Magelight' / 'Oculory' / 'avatars'
GODS = {}


def god(slug):
    def reg(fn):
        GODS[slug] = fn
        return fn
    return reg


def wing_feathers(c, side, cx, cy, n=9, span=30, lift=0.0):
    """A fan of long feathers from (cx, cy), side -1 left or 1 right."""
    for i in range(n):
        t = i / (n - 1)
        ang = math.pi + side * 0 if side < 0 else 0
        a = (math.pi - (0.15 + t * 1.25 + lift)) if side < 0 else (0.15 + t * 1.25 + lift)
        a = -a if side > 0 else -a + 0   # upward fan
        length = span * (0.55 + 0.45 * math.sin(t * math.pi * 0.85 + 0.25))
        teardrop(c, cx, cy, length, 2.1 - t * 0.5, a if side > 0 else math.pi - (-a))


def dragon_wing(side, cx=50, cy=50, k=1.0):
    """A dragon's wing as (bones, membrane, veins): an arm sweeping up and out, four fingers, a scalloped membrane."""
    s = side
    P = lambda dx, dy: (cx + s * dx * k, cy + dy * k)
    shoulder = P(4, 1)
    elbow = P(15, -13)
    wrist = P(25, -22)
    tips = [P(38, -24), P(41, -10), P(37, 4), P(27, 14)]
    def bones(c):
        tapered(c, bez(shoulder, (cx + s * 8, cy - 6), (cx + s * 11, cy - 11), elbow, 20), 3.0, 2.2); c.fill()
        tapered(c, bez(elbow, (cx + s * 19, cy - 18), (cx + s * 22, cy - 20), wrist, 20), 2.2, 1.6); c.fill()
        for tp in tips:
            mid = ((wrist[0] + tp[0]) / 2 + s * 1.5, (wrist[1] + tp[1]) / 2 - 1.5)
            tapered(c, bez(wrist, mid, mid, tp, 20), 1.3, 0.35); c.fill()
        circle(c, *wrist, 1.6); c.fill()
        poly(c, [(wrist[0] + s * 0.6, wrist[1] - 1), (wrist[0] + s * 2.5, wrist[1] - 5.5), (wrist[0] + s * 2.2, wrist[1] - 0.6)]); c.fill()   # the thumb claw
    def membrane(c):
        pts = [wrist] + []
        c.move_to(*shoulder); c.line_to(*elbow); c.line_to(*wrist); c.line_to(*tips[0])
        for a, b in zip(tips, tips[1:]):
            m = ((a[0] + b[0]) / 2 - s * 3.2, (a[1] + b[1]) / 2 - 0.5)
            c.curve_to(m[0], m[1], m[0], m[1], b[0], b[1])
        c.curve_to(cx + s * 16 * k, cy + 9 * k, cx + s * 9 * k, cy + 6 * k, shoulder[0], shoulder[1] + 3); c.close_path()
    def veins(c):
        for a, b in zip(tips, tips[1:]):
            m = ((a[0] + b[0]) / 2 - s * 3.4 * k, (a[1] + b[1]) / 2)
            for f in (0.35, 0.65):
                x, y = wrist[0] + (m[0] - wrist[0]) * f, wrist[1] + (m[1] - wrist[1]) * f
                c.move_to(*wrist); c.curve_to(x, y - 1, x, y, m[0] + (wrist[0] - m[0]) * 0.1, m[1]); stroke(c, 0.25)
        for t in (0.3, 0.6):
            c.move_to(shoulder[0] + (wrist[0] - shoulder[0]) * t, shoulder[1] + (wrist[1] - shoulder[1]) * t)
            c.curve_to(cx + s * 14 * k, cy + 2 * k, cx + s * 20 * k, cy + 6 * k, tips[3][0] - s * 4, tips[3][1] - 2); stroke(c, 0.22)
    return draw(lambda c: (bones(c), c.fill())), draw(lambda c: (membrane(c), c.fill())), draw(veins)


def rose_mask(cx, cy, r, turns=3):
    def f(c):
        for layer in range(turns, 0, -1):
            rr = r * layer / turns
            n = 5 + layer
            for i in range(n):
                a = i / n * 2 * math.pi + layer * 0.6
                teardrop(c, cx + math.cos(a) * rr * 0.15, cy + math.sin(a) * rr * 0.15, rr * 0.95, rr * 0.42, a)
        c.fill()
    return draw(f)


def rose_petals(cx, cy, r, turns=3):
    """The rose as separate rings of petals (for light and shade between them)."""
    out = []
    for layer in range(turns, 0, -1):
        rr = r * layer / turns
        n = 5 + layer
        out.append(draw(lambda c, rr=rr, n=n, layer=layer: ([teardrop(c, cx + math.cos(i / n * 2 * math.pi + layer * 0.6) * rr * 0.15, cy + math.sin(i / n * 2 * math.pi + layer * 0.6) * rr * 0.15, rr * 0.95, rr * 0.42, i / n * 2 * math.pi + layer * 0.6) for i in range(n)], c.fill())))
    return out


def eye_masks(cx, cy, w, h, ang=0, iris=0.42, slit=False):
    def lid(c):
        c.save(); c.translate(cx, cy); c.rotate(ang)
        c.move_to(-w, 0); c.curve_to(-w * 0.45, -h * 1.3, w * 0.45, -h * 1.3, w, 0); c.curve_to(w * 0.45, h * 1.3, -w * 0.45, h * 1.3, -w, 0); c.close_path(); c.restore()
    outer = draw(lambda c: (lid(c), c.fill()))
    ir = draw(lambda c: (circle(c, cx, cy, h * iris * 2.1), c.fill())) * outer
    if slit:
        pu = draw(lambda c: (ellipse(c, cx, cy, h * 0.22, h * 0.8, ang), c.fill())) * outer
    else:
        pu = draw(lambda c: (circle(c, cx, cy, h * iris * 0.95), c.fill())) * outer
    return outer, ir, pu


def chain_masks(pts, link=2.4, width=0.55):
    """Links along a path, alternating flat and edge-on."""
    def f(c, which):
        for i in range(len(pts) - 1):
            if i % 2 != which: continue
            (x0, y0), (x1, y1) = pts[i], pts[i + 1]
            a = math.atan2(y1 - y0, x1 - x0); mx, my = (x0 + x1) / 2, (y0 + y1) / 2
            c.save(); c.translate(mx, my); c.rotate(a)
            if which == 0:
                c.new_sub_path(); c.arc(-link * 0.45, 0, link * 0.42, math.pi / 2, 3 * math.pi / 2); c.arc(link * 0.45, 0, link * 0.42, -math.pi / 2, math.pi / 2); c.close_path()
                c.restore(); stroke(c, width)
            else:
                ellipse(c, 0, 0, link * 0.85, width * 0.8); c.restore(); c.fill()
    return draw(lambda c: f(c, 0)), draw(lambda c: f(c, 1))


def path_along(p0, p1, n):
    return [(p0[0] + (p1[0] - p0[0]) * i / n, p0[1] + (p1[1] - p0[1]) * i / n) for i in range(n + 1)]


# =====================================================================================================================
# The Nine
# =====================================================================================================================
@god('akatosh')
def akatosh(cv):
    """Akatosh, dragon god of time: an hourglass before the sun, between a dragon's two wings."""
    sun = draw(lambda c: (circle(c, 50, 46, 16), c.fill()))
    cv.glow(sun, (255, 190, 90), 10, 1.3)
    rays = draw(lambda c: [(teardrop(c, 50, 46, 36 if i % 2 == 0 else 27, 1.3 if i % 2 == 0 else 0.7, i / 24 * 2 * math.pi), c.fill()) for i in range(24)])
    cv.light(sub(rays, sun) * 0.3, (255, 210, 120), 0.8)
    cv.light(blur_u(sun, 2.5) * 0.55, (255, 214, 140), 1.0)
    for s in (-1, 1):
        bones, mem, veins = dragon_wing(s, 50, 50, 1.12)
        cv.put(shade(sub(mem, bones), 'gold', bevel=1.8, dome=0.25, hammer=0.15, seed=11, tint=(0.72, 0.6, 0.46)))
        cv.put(shade(veins * mem, 'gold', bevel=0.3, tint=(0.95, 0.82, 0.6)), sh_strength=0.25)
        cv.put(shade(bones, 'gold', bevel=1.0, dome=0.3), sh_strength=0.45)
    # the hourglass: two glass bulbs, sand running, a frame of three posts
    glass = draw(lambda c: (c.move_to(42, 34), c.curve_to(42, 44, 49, 46, 49.2, 50), c.curve_to(49, 54, 42, 56, 42, 66), c.line_to(58, 66), c.curve_to(58, 56, 51, 54, 50.8, 50), c.curve_to(51, 46, 58, 44, 58, 34), c.close_path(), c.fill()))
    sand = draw(lambda c: (c.move_to(44.5, 40), c.curve_to(46, 45, 49.4, 47, 49.8, 50), c.line_to(50.2, 50), c.curve_to(50.6, 47, 54, 45, 55.5, 40), c.close_path(), c.fill(),
                           c.move_to(43, 65), c.curve_to(45, 59, 48.5, 58.5, 50, 58), c.curve_to(51.5, 58.5, 55, 59, 57, 65), c.close_path(), c.fill(),
                           c.rectangle(49.75, 50, 0.5, 8.2), c.fill()))
    cv.put(shade(glass, 'crystal', bevel=2.4, tint=(0.75, 0.72, 0.68)), sh_strength=0.35)
    cv.light(sand, (255, 196, 90), 1.0)
    frame = draw(lambda c: (c.rectangle(38.5, 31, 23, 3.4), c.rectangle(38.5, 66, 23, 3.4), c.fill(),
                            [(c.rectangle(x, 34, 1.8, 32), c.fill()) for x in (39.4, 58.8)],
                            [(circle(c, x, y, 1.5), c.fill()) for x in (39.6, 60.4) for y in (32.7, 67.7)]))
    cv.put(shade(frame, 'gold', bevel=0.9))
    return 'gold', orn_flames(28), (255, 170, 60)


@god('arkay')
def arkay(cv):
    """Arkay, god of birth and death: the cycle as a circle, half living branch, half bone, around a candle flame."""
    leafy = draw(lambda c: ([(leaf(c, 50 + math.cos(a) * 25, 50 + math.sin(a) * 25, 7.5, 2.6, a + (1.9 if k else 1.25)), c.fill()) for i in range(13) for k in (0, 1) for a in [math.pi * 0.5 + i / 12 * math.pi]]))
    branch = draw(lambda c: (c.arc(50, 50, 25, math.pi * 0.5, math.pi * 1.5), stroke(c, 1.8)))
    bones = draw(lambda c: [(c.save(), c.translate(50 + math.cos(a) * 25, 50 + math.sin(a) * 25), c.rotate(a + math.pi / 2),
                             c.rectangle(-2.1, -1.1, 4.2, 2.2), circle(c, -2.4, -1.1, 1.3), circle(c, -2.4, 1.1, 1.3), circle(c, 2.4, -1.1, 1.3), circle(c, 2.4, 1.1, 1.3), c.restore(), c.fill())
                            for a in [-math.pi * 0.5 + i / 9 * math.pi for i in range(10)]])
    skull = draw(lambda c: (ellipse(c, 75, 50, 4.4, 5, 0), c.fill(), c.rectangle(72.6, 52, 4.8, 3.6), c.fill()))
    sockets = draw(lambda c: (ellipse(c, 73.6, 50, 1.1, 1.3), ellipse(c, 76.4, 50, 1.1, 1.3), c.fill(), poly(c, [(75, 51.6), (74.4, 53), (75.6, 53)]), c.fill()))
    bud = draw(lambda c: (teardrop(c, 25, 52, 7, 2.6, -math.pi / 2), c.fill()))
    cv.put(shade(branch, 'wood', bevel=0.8))
    cv.put(shade(leafy, 'leaf', bevel=0.9, dome=0.3))
    cv.put(shade(bud, 'rose', bevel=1.2, dome=0.4))
    cv.put(shade(bones, 'bone', bevel=0.9, hammer=0.2, seed=3))
    cv.put(shade(sub(skull, sockets), 'bone', bevel=1.6, dome=0.4))
    candle = draw(lambda c: (c.rectangle(46.6, 50, 6.8, 16), c.fill(), ellipse(c, 50, 66, 6, 1.6), c.fill()))
    cv.put(shade(candle, 'vellum', bevel=1.8))
    flame = draw(lambda c: (teardrop(c, 50, 47.5, 10, 2.5, -math.pi / 2), c.fill()))
    core = draw(lambda c: (teardrop(c, 50, 47.2, 5.5, 1.2, -math.pi / 2), c.fill()))
    cv.glow(flame, (255, 220, 160), 7, 1.0)
    cv.light(flame, (255, 190, 100), 1.0); cv.light(core, (255, 250, 230), 1.0)
    return 'silver', orn_leaves(30), None


@god('dibella')
def dibella(cv):
    """Dibella, goddess of beauty: a full-blown rose in an oval mirror's sunburst."""
    burst = draw(lambda c: [(teardrop(c, 50, 47, 30, 1.6 if i % 2 else 2.6, i / 32 * 2 * math.pi), c.fill()) for i in range(32)])
    cv.put(shade(burst, 'rosegold', bevel=0.8), sh_strength=0.3)
    mirror = draw(lambda c: (ellipse(c, 50, 47, 19, 23), c.fill()))
    glass = draw(lambda c: (ellipse(c, 50, 47, 16, 20), c.fill()))
    cv.put(shade(sub(mirror, glass), 'rosegold', bevel=1.2, hammer=0.3, seed=5))
    cv.put(shade(glass, 'crystal', bevel=3, dome=0.4, tint=(1.0, 0.86, 0.9)), shadow=False)
    stem = draw(lambda c: (poly(c, bez((50, 56), (48, 64), (52, 70), (50, 80), 30), close=False), stroke(c, 1.4)))
    leaves = draw(lambda c: (leaf(c, 50, 66, 9, 3, 0.5), leaf(c, 50, 71, 9, 3, math.pi - 0.5), c.fill()))
    cv.put(shade(stem, 'leaf', bevel=0.6)); cv.put(shade(leaves, 'leaf', bevel=1, dome=0.4))
    for k, m in enumerate(rose_petals(50, 47, 12, 4)):
        cv.put(shade(m, 'rose', bevel=1.2, dome=0.3, tint=(0.8 + k * 0.07,) * 3), sh_strength=0.5)
    cv.glow(glass, (255, 170, 200), 6, 0.35)
    return 'rosegold', orn_dots(40), None


@god('julianos')
def julianos(cv):
    """Julianos, god of wisdom and logic: an open book, a quill, and a star of reason above."""
    cv.glow(draw(lambda c: (circle(c, 50, 30, 8), c.fill())), (150, 190, 255), 7, 0.9)
    left = draw(lambda c: (c.move_to(50, 50), c.curve_to(42, 46, 30, 46, 21, 49), c.line_to(21, 69), c.curve_to(30, 66, 42, 66, 50, 70), c.close_path(), c.fill()))
    right = draw(lambda c: (c.move_to(50, 50), c.curve_to(58, 46, 70, 46, 79, 49), c.line_to(79, 69), c.curve_to(70, 66, 58, 66, 50, 70), c.close_path(), c.fill()))
    cover = draw(lambda c: (c.move_to(50, 52), c.curve_to(40, 49, 28, 49, 18, 52), c.line_to(18, 73), c.curve_to(28, 70, 40, 70, 50, 74), c.curve_to(60, 70, 72, 70, 82, 73), c.line_to(82, 52), c.curve_to(72, 49, 60, 49, 50, 52), c.close_path(), c.fill()))
    lines = draw(lambda c: [(c.move_to(x0, y + (0.0 if x0 < 50 else 0)), c.curve_to(x0 + (6 if x0 < 50 else -6), y - 1.2, x1 - (6 if x0 < 50 else -6), y - 1.2, x1, y), stroke(c, 0.35)) for y in range(53, 67, 2) for x0, x1 in ((24, 47), (53, 76))])
    cv.put(shade(cover, 'sapphire', bevel=1.2, hammer=0.25, seed=8))
    cv.put(shade(left, 'vellum', bevel=1.5, dome=0.4)); cv.put(shade(right, 'vellum', bevel=1.5, dome=0.4))
    cv.put(shade(lines, 'ash', bevel=0.3, tint=(0.8, 0.8, 0.9)), shadow=False)
    quill = draw(lambda c: (teardrop(c, 36, 74, 34, 2.6, -1.05), c.fill()))
    vane = draw(lambda c: [(c.move_to(36 + math.cos(-1.05) * t, 74 + math.sin(-1.05) * t), c.line_to(36 + math.cos(-1.05) * t + math.cos(-1.05 + 2.3) * 2.2, 74 + math.sin(-1.05) * t + math.sin(-1.05 + 2.3) * 2.2), stroke(c, 0.25)) for t in range(6, 32, 2)])
    shaft = draw(lambda c: (c.move_to(33, 79), c.line_to(36 + math.cos(-1.05) * 33, 74 + math.sin(-1.05) * 33), stroke(c, 0.6)))
    cv.put(shade(sub(quill, vane * 0.6), 'silver', bevel=1.0, dome=0.3))
    cv.put(shade(shaft, 'paleGold', bevel=0.4))
    st = draw(lambda c: (star(c, 50, 30, 9, 2.4, 8), c.fill()))
    core = draw(lambda c: (star(c, 50, 30, 4, 1.4, 4, 0), c.fill()))
    cv.put(shade(st, 'silver', bevel=1.4))
    cv.light(core, (190, 220, 255), 1.0)
    return 'silver', orn_grid(40), None


@god('kynareth')
def kynareth(cv):
    """Kynareth, goddess of the sky and the winds: a hawk on broad spread wings over the winds' spirals."""
    winds = draw(lambda c: [(poly(c, spiral(cx, cy, 0.5, r, 1.25, a0), close=False), stroke(c, 0.9)) for cx, cy, r, a0 in ((28, 74, 8, 0), (72, 74, 8, math.pi), (22, 30, 5, 1), (78, 30, 5, 2.4))])
    cv.light(winds * 0.8, (190, 230, 255), 0.7)
    for s in (-1, 1):
        prim, sec, cov, edge = bird_wing(s, 50 + s * 3, 44, 46, 0.32, droop=0.1)
        cv.put(shade(prim, 'silver', bevel=0.8, dome=0.15, tint=(0.78, 0.82, 0.92)))
        cv.put(shade(sec, 'silver', bevel=0.9, dome=0.2, tint=(0.86, 0.9, 0.98)))
        cv.put(shade(cov, 'silver', bevel=0.9, dome=0.3, tint=(0.95, 0.97, 1.0)), sh_strength=0.45)
        cv.put(shade(edge, 'silver', bevel=1.0, dome=0.4), sh_strength=0.4)
    tail = draw(lambda c: [(feather(c, 50, 56, 17, 2.1, math.pi / 2 + d), c.fill()) for d in (-0.36, -0.18, 0.18, 0.36, 0)])
    cv.put(shade(tail, 'silver', bevel=0.9, dome=0.2, tint=(0.82, 0.86, 0.95)))
    body = draw(lambda c: (teardrop(c, 50, 40, 24, 6.0, math.pi / 2), c.fill()))
    breast = draw(lambda c: [(c.move_to(46 + k * 2, 44 + (k % 2)), c.curve_to(47 + k * 2, 46, 48 + k * 2, 46, 49 + k * 2, 44 + (k % 2)), stroke(c, 0.3)) for k in range(4)] + [(c.move_to(45.5 + k * 2.2, 49 + (k % 2)), c.curve_to(46.5 + k * 2.2, 51, 47.5 + k * 2.2, 51, 48.5 + k * 2.2, 49 + (k % 2)), stroke(c, 0.3)) for k in range(4)])
    head = draw(lambda c: (c.move_to(54, 32), c.curve_to(54, 27, 49, 25, 45.5, 27.5), c.curve_to(43, 29, 43.5, 33, 46, 35.5), c.curve_to(49, 37, 54, 36.5, 54, 32), c.close_path(), c.fill()))
    beak = draw(lambda c: (c.move_to(45.8, 29.2), c.curve_to(42.4, 29, 40.6, 31, 41, 33.4), c.curve_to(42, 32.4, 43.4, 32.2, 45, 33), c.close_path(), c.fill()))
    cv.put(shade(body, 'silver', bevel=2.4, dome=0.5, hammer=0.2, seed=9))
    cv.put(shade(breast * body, 'silver', bevel=0.3, tint=(0.6, 0.62, 0.7)), shadow=False)
    cv.put(shade(head, 'silver', bevel=1.8, dome=0.5))
    cv.put(shade(beak, 'gold', bevel=0.7, dome=0.3))
    cv.put(shade(draw(lambda c: (c.move_to(46, 30.4), c.curve_to(48, 29.4, 50.5, 29.6, 52, 31), stroke(c, 0.5))), 'ebony', bevel=0.2), shadow=False)
    cv.light(draw(lambda c: (circle(c, 47.4, 30.8, 0.95), c.fill())), (255, 210, 110), 1.0)
    cv.put(shade(draw(lambda c: (circle(c, 47.4, 30.8, 0.4), c.fill())), 'ebony', bevel=0.2), shadow=False)
    return 'silver', orn_waves(16), None


@god('mara')
def mara(cv):
    """Mara, mother goddess of love: a heart in a wedding band, borne up on a lotus."""
    cv.glow(draw(lambda c: (circle(c, 50, 44, 15), c.fill())), (255, 150, 160), 9, 1.0)
    band = draw(lambda c: (ring(c, 50, 44, 18.6, 22.2), c.fill()))
    cv.put(shade(band, 'gold', bevel=1.3, hammer=0.2, seed=4))
    gems = draw(lambda c: [(circle(c, 50 + math.cos(a) * 20.4, 44 + math.sin(a) * 20.4, 1.15), c.fill()) for a in [i / 12 * 2 * math.pi for i in range(12)]])
    cv.put(shade(gems, 'crimson', bevel=0.6, dome=0.8))
    lotus_back = draw(lambda c: [(teardrop(c, 50, 70, 18, 4.0, -math.pi / 2 + d), c.fill()) for d in (-1.35, -0.95, 0.95, 1.35)])
    cv.put(shade(lotus_back, 'rosegold', bevel=1.4, dome=0.4, tint=(0.8, 0.76, 0.78)))
    heart = draw(lambda c: (c.move_to(50, 61), c.curve_to(32, 50, 34, 30, 50, 37.5), c.curve_to(66, 30, 68, 50, 50, 61), c.close_path(), c.fill()))
    cv.put(shade(heart, 'crimson', bevel=3.4, dome=0.8))
    shine = draw(lambda c: (ellipse(c, 42.5, 40.5, 3.2, 1.6, -0.6), c.fill()))
    cv.light(blur_u(shine, 0.4) * 0.6, (255, 230, 230), 0.8)
    lotus_front = draw(lambda c: [(teardrop(c, 50, 72, 12, 3.6, -math.pi / 2 + d), c.fill()) for d in (-0.62, 0.62, -0.25, 0.25)])
    cv.put(shade(lotus_front, 'rosegold', bevel=1.4, dome=0.5))
    base = draw(lambda c: (ellipse(c, 50, 73, 10, 2.4), c.fill()))
    cv.put(shade(base, 'gold', bevel=0.8, dome=0.4))
    return 'rosegold', orn_leaves(26), None


@god('stendarr')
def stendarr(cv):
    """Stendarr, god of mercy and justice: a warhammer upright behind a heater shield, beneath a merciful sun."""
    sun = draw(lambda c: (circle(c, 50, 17.5, 5.5), c.fill()))
    cv.glow(sun, (255, 250, 220), 8, 1.0)
    rays = draw(lambda c: [(teardrop(c, 50, 17.5, 11, 0.6, i / 16 * 2 * math.pi), c.fill()) for i in range(16)])
    cv.light(rays * 0.6, (255, 245, 210), 0.8)
    cv.put(shade(sun, 'paleGold', bevel=2, dome=0.5), sh_strength=0.2)
    haft = draw(lambda c: (c.rectangle(48.8, 26, 2.4, 52), c.fill()))
    head = draw(lambda c: (c.rectangle(39, 22, 22, 8), c.fill(), poly(c, [(39, 22), (35, 26), (39, 30)]), poly(c, [(61, 22), (65, 26), (61, 30)]), c.fill()))
    cv.put(shade(haft, 'wood', bevel=0.8))
    cv.put(shade(head, 'steel', bevel=1.4, hammer=0.3, seed=2))
    shield = draw(lambda c: (c.move_to(35, 36), c.line_to(65, 36), c.curve_to(65, 56, 60, 66, 50, 74), c.curve_to(40, 66, 35, 56, 35, 36), c.close_path(), c.fill()))
    inner = draw(lambda c: (c.move_to(38, 39), c.line_to(62, 39), c.curve_to(62, 55, 58, 63, 50, 70), c.curve_to(42, 63, 38, 55, 38, 39), c.close_path(), c.fill()))
    cross = draw(lambda c: (c.rectangle(48.6, 41, 2.8, 24), c.rectangle(42, 48, 16, 2.8), c.fill()))
    cv.put(shade(sub(shield, inner), 'paleGold', bevel=1.0))
    cv.put(shade(inner, 'steel', bevel=2, dome=0.5, hammer=0.15, seed=6, tint=(0.9, 0.95, 1.05)))
    cv.put(shade(cross, 'paleGold', bevel=0.8), sh_strength=0.4)
    return 'steel', orn_dots(30), None


@god('talos')
def talos(cv):
    """Talos, the ascended Tiber Septim, god of war and rule: a sword through a crown, a star above, in laurels."""
    cv.glow(draw(lambda c: (circle(c, 50, 28, 6), c.fill())), (255, 200, 120), 8, 1.0)
    laurel = draw(lambda c: [(leaf(c, 50 + s * (17 + 2 * math.sin(t * 3)) * math.cos(1.2 - t * 1.6) * 1.0, 52 + (17 + 2 * math.sin(t * 3)) * math.sin(1.2 - t * 1.6) * 1.15, 6, 1.9, (math.pi / 2 - (1.2 - t * 1.6)) * (1 if s > 0 else -1) + (0 if s > 0 else math.pi) + s * 0.5), c.fill()) for s in (-1, 1) for t in [i / 10 for i in range(11)]])
    cv.put(shade(laurel, 'gold', bevel=0.9, dome=0.3, tint=(0.85, 0.9, 0.7)))
    blade = draw(lambda c: (poly(c, [(48.3, 34), (51.7, 34), (51.7, 70), (50, 76), (48.3, 70)]), c.fill()))
    fuller = draw(lambda c: (c.rectangle(49.6, 36, 0.8, 32), c.fill()))
    guard = draw(lambda c: (c.move_to(38, 31), c.curve_to(44, 34, 56, 34, 62, 31), c.line_to(62, 34), c.curve_to(56, 36, 44, 36, 38, 34), c.close_path(), c.fill()))
    grip = draw(lambda c: (c.rectangle(48.8, 23, 2.4, 9), c.fill()))
    pommel = draw(lambda c: (circle(c, 50, 22, 2.2), c.fill()))
    cv.put(shade(sub(blade, fuller * 0.6), 'steel', bevel=0.9))
    crown = draw(lambda c: (c.move_to(36, 58), c.line_to(37, 47), c.line_to(42, 52), c.line_to(46, 44), c.line_to(50, 50), c.line_to(54, 44), c.line_to(58, 52), c.line_to(63, 47), c.line_to(64, 58), c.close_path(), c.fill(),
                            c.rectangle(36, 56, 28, 5), c.fill()))
    hole = draw(lambda c: (c.rectangle(48, 52, 4, 9), c.fill()))
    cv.put(shade(sub(crown, hole * 0), 'gold', bevel=1.2, hammer=0.25, seed=7))
    jewels = draw(lambda c: [(circle(c, x, 58.5, 1.2), c.fill()) for x in (40, 45, 55, 60)])
    cv.put(shade(jewels, 'crimson', bevel=0.6, dome=0.8))
    front = draw(lambda c: (c.rectangle(48.3, 56, 3.4, 5), c.fill())) * blade
    cv.put(shade(front, 'steel', bevel=0.6), sh_strength=0.2)
    cv.put(shade(guard, 'gold', bevel=0.9)); cv.put(shade(grip, 'crimson', bevel=0.8)); cv.put(shade(pommel, 'gold', bevel=1, dome=0.6))
    st = draw(lambda c: (star(c, 50, 14.5, 4.5, 1.8, 5), c.fill()))
    cv.put(shade(st, 'gold', bevel=0.9))
    cv.light(draw(lambda c: (circle(c, 50, 14.5, 1.2), c.fill())), (255, 230, 170), 1.0)
    return 'gold', orn_dots(36), None


@god('zenithar')
def zenithar(cv):
    """Zenithar, god of work and commerce: a hammer resting on an anvil, a coin minted at its heart."""
    anvil = draw(lambda c: (c.move_to(22, 45), c.curve_to(30, 45, 36, 44.6, 40, 44.4), c.line_to(72, 44.4), c.line_to(74, 46), c.line_to(74, 51), c.line_to(64, 52), c.curve_to(60, 54, 59, 58, 59.5, 62), c.line_to(66, 66), c.line_to(67, 70), c.line_to(33, 70), c.line_to(34, 66), c.line_to(40.5, 62), c.curve_to(41, 58, 40, 54, 36, 52), c.curve_to(30, 51, 25, 48.5, 22, 45), c.close_path(), c.fill()))
    face = draw(lambda c: (c.rectangle(40, 44.4, 32, 1.6), c.fill()))
    cv.put(shade(anvil, 'iron', bevel=1.8, dome=0.3, hammer=0.15, seed=12, tint=(1.05, 1.05, 1.1)))
    cv.put(shade(face, 'steel', bevel=0.4), shadow=False)
    holes = draw(lambda c: (c.rectangle(64, 46.4, 2, 2), c.fill(), circle(c, 68.5, 47.4, 0.9), c.fill()))
    cv.put(shade(holes, 'ebony', bevel=0.2), shadow=False)
    coin = draw(lambda c: (circle(c, 50, 34, 10), c.fill()))
    rim = draw(lambda c: (ring(c, 50, 34, 8.2, 10), c.fill(), [(c.move_to(50 + math.cos(a) * 8.6, 34 + math.sin(a) * 8.6), c.line_to(50 + math.cos(a) * 9.6, 34 + math.sin(a) * 9.6), stroke(c, 0.3)) for a in [i / 40 * 2 * math.pi for i in range(40)]]))
    face = draw(lambda c: (star(c, 50, 34, 5.5, 2.2, 6), c.fill()))
    cv.glow(coin, (255, 200, 110), 6, 0.8)
    cv.put(shade(coin, 'bronze', bevel=1.2, dome=0.3))
    cv.put(shade(rim, 'bronze', bevel=0.5), shadow=False)
    cv.put(shade(face, 'gold', bevel=0.8), sh_strength=0.3)
    handle = draw(lambda c: (c.save(), c.translate(60, 50), c.rotate(-0.55), c.rectangle(-1.2, -2, 2.4, 22), c.restore(), c.fill()))
    hhead = draw(lambda c: (c.save(), c.translate(60, 50), c.rotate(-0.55), c.rectangle(-6, -5.5, 12, 6), c.restore(), c.fill()))
    cv.put(shade(handle, 'wood', bevel=0.8)); cv.put(shade(hhead, 'steel', bevel=1.2, dome=0.3, hammer=0.1, seed=13))
    sparks = draw(lambda c: [(teardrop(c, 46, 45, 4 + i % 3, 0.25, -math.pi / 2 - 0.9 + i * 0.3), c.fill()) for i in range(7)])
    cv.light(sparks, (255, 190, 90), 1.0)
    return 'bronze', orn_ticks(60, 5), None


# =====================================================================================================================
# The Daedric Princes
# =====================================================================================================================
@god('azura')
def azura(cv):
    """Azura, Prince of dusk and dawn: the crescent moon cradling her eight-pointed star, a rose at its foot."""
    moon = sub(draw(lambda c: (circle(c, 46, 49, 25), c.fill())), draw(lambda c: (circle(c, 55.5, 43.5, 21.5), c.fill())))
    cv.glow(moon, (190, 170, 255), 7, 0.9)
    cv.put(shade(moon, 'moon', bevel=2.6, dome=0.5, hammer=0.35, seed=21))
    craters = draw(lambda c: [(circle(c, x, y, r), c.fill()) for x, y, r in ((29, 52, 1.6), (33, 63, 1.1), (27, 44, 0.9), (38, 70, 1.3))]) * moon
    cv.put(shade(craters, 'moon', bevel=0.7, tint=(0.7, 0.7, 0.8)), shadow=False)
    st = draw(lambda c: (star(c, 57, 43, 13, 3.2, 8, -math.pi / 2), c.fill()))
    st2 = draw(lambda c: (star(c, 57, 43, 7.5, 2.4, 8, -math.pi / 2 + math.pi / 8), c.fill()))
    cv.glow(st, (255, 220, 150), 6, 1.1)
    cv.put(shade(st, 'gold', bevel=1.3), sh_strength=0.4)
    cv.put(shade(st2, 'paleGold', bevel=0.9), sh_strength=0.3)
    cv.light(draw(lambda c: (circle(c, 57, 43, 1.8), c.fill())), (255, 250, 230), 1.0)
    leaves = draw(lambda c: (leaf(c, 44, 76, 9, 2.8, math.pi - 0.3), leaf(c, 44, 76, 9, 2.8, 0.35), c.fill()))
    cv.put(shade(leaves, 'leaf', bevel=1, dome=0.4))
    for k, m in enumerate(rose_petals(44, 74, 6.5, 3)):
        cv.put(shade(m, 'rose', bevel=0.9, dome=0.3, tint=(0.82 + k * 0.08,) * 3), sh_strength=0.45)
    return 'moon', orn_stars(16), None


@god('boethiah')
def boethiah(cv):
    """Boethiah, Prince of plots and betrayal: an ebony dagger driven through a broken crown, a shadow serpent coiled on it."""
    crown_l = draw(lambda c: (c.save(), c.translate(36, 64), c.rotate(-0.22), c.translate(-36, -64), c.move_to(22, 70), c.line_to(23, 52), c.line_to(29, 59), c.line_to(34, 47), c.line_to(40, 57), c.line_to(45, 51), c.line_to(44, 62), c.line_to(41, 66), c.line_to(44, 72), c.line_to(22, 74), c.close_path(), c.restore(), c.fill()))
    crown_r = draw(lambda c: (c.save(), c.translate(64, 64), c.rotate(0.22), c.translate(-64, -64), c.move_to(78, 70), c.line_to(77, 52), c.line_to(71, 59), c.line_to(66, 47), c.line_to(60, 57), c.line_to(55, 51), c.line_to(56, 61), c.line_to(59, 66), c.line_to(56, 72), c.line_to(78, 74), c.close_path(), c.restore(), c.fill()))
    jewels = draw(lambda c: [(circle(c, x, y, 1.3), c.fill()) for x, y in ((28, 67), (36, 66.6), (64, 66.6), (72, 67))])
    cv.put(shade(crown_l, 'gold', bevel=1.1, hammer=0.4, seed=31, tint=(0.8, 0.75, 0.7)))
    cv.put(shade(crown_r, 'gold', bevel=1.1, hammer=0.4, seed=32, tint=(0.8, 0.75, 0.7)))
    cv.put(shade(jewels, 'amethyst', bevel=0.6, dome=0.9))
    blade = draw(lambda c: (poly(c, [(46.4, 30), (53.6, 30), (54.6, 56), (50, 82), (45.4, 56)]), c.fill()))
    edge = draw(lambda c: (poly(c, [(50, 31), (53.6, 30), (54.6, 56), (50, 82)]), c.fill())) * blade
    cv.glow(blade, (170, 90, 255), 5, 0.6)
    cv.put(shade(blade, 'ebony', bevel=1.0))
    cv.put(shade(edge, 'ebony', bevel=0.6, tint=(1.3, 1.2, 1.5)), shadow=False)
    serpent = bez((38, 70), (66, 60), (34, 44), (60, 36), 60) + bez((60, 36), (70, 32), (60, 26), (54, 27), 20)[1:]
    sm = draw(lambda c: (tapered(c, serpent, 1.2, 4.6), c.fill()))
    head = draw(lambda c: (ellipse(c, 54, 27, 4.2, 2.8, 3.0), c.fill()))
    scl = draw(lambda c: [(circle(c, serpent[k][0], serpent[k][1], 0.6 + 1.6 * k / len(serpent)), stroke(c, 0.22)) for k in range(4, len(serpent) - 2, 3)]) * sm
    cv.put(shade(sm, 'amethyst', bevel=1.6, dome=0.5, hammer=0.4, seed=33, tint=(0.8, 0.72, 0.9)))
    cv.put(shade(scl, 'amethyst', bevel=0.3, tint=(0.45, 0.4, 0.55)), shadow=False)
    cv.put(shade(head, 'amethyst', bevel=1.4, dome=0.6, tint=(0.85, 0.78, 0.95)))
    cv.light(draw(lambda c: (circle(c, 53, 26.4, 0.6), c.fill())), (255, 120, 255), 1.0)
    guard = draw(lambda c: (c.move_to(40, 28), c.curve_to(45, 31, 55, 31, 60, 28), c.line_to(58, 31.5), c.curve_to(54, 33, 46, 33, 42, 31.5), c.close_path(), c.fill()))
    hilt = draw(lambda c: (c.rectangle(48.6, 18, 2.8, 11), c.fill(), circle(c, 50, 17, 2.4), c.fill()))
    cv.put(shade(guard, 'ebony', bevel=0.9)); cv.put(shade(hilt, 'ebony', bevel=0.8, hammer=0.3, seed=34))
    cv.light(draw(lambda c: (circle(c, 50, 17, 1.0), c.fill())), (200, 120, 255), 1.0)
    return 'ebony', orn_thorns(28), (150, 80, 220)


@god('clavicus_vile')
def clavicus_vile(cv):
    """Clavicus Vile, Prince of wishes and bargains: his grinning mask over a sealed contract, a hound's collar below."""
    scroll = draw(lambda c: (c.rectangle(30, 58, 40, 13), c.fill(), ellipse(c, 30, 64.5, 2.6, 7), ellipse(c, 70, 64.5, 2.6, 7), c.fill()))
    cv.put(shade(scroll, 'vellum', bevel=2, dome=0.4))
    writing = draw(lambda c: [(c.move_to(34, y), c.curve_to(42, y - 0.8, 56, y + 0.8, 66, y), stroke(c, 0.3)) for y in (61.5, 64, 66.5, 69)])
    cv.put(shade(writing, 'ash', bevel=0.3, tint=(0.6, 0.4, 0.3)), shadow=False)
    seal = draw(lambda c: (circle(c, 62, 69.5, 3.4), c.fill()))
    cv.put(shade(seal, 'crimson', bevel=1.2, dome=0.6, hammer=0.4, seed=41))
    collar = draw(lambda c: (ellipse(c, 50, 78, 13, 3.2), c.fill()))
    collar_in = draw(lambda c: (ellipse(c, 50, 77.4, 11, 2.0), c.fill()))
    studs = draw(lambda c: [(circle(c, 50 + 12 * math.cos(a), 78 + 3 * math.sin(a), 0.6), c.fill()) for a in [math.pi * (0.1 + i / 9 * 0.8) for i in range(10)]])
    cv.put(shade(sub(collar, collar_in), 'wood', bevel=0.7, tint=(0.9, 0.6, 0.45)))
    cv.put(shade(studs * collar, 'silver', bevel=0.4, dome=1))
    mask = draw(lambda c: (c.move_to(50, 16), c.curve_to(62, 16, 70, 22, 70, 32), c.curve_to(70, 40, 64, 46, 60, 50), c.curve_to(56, 54, 53, 57, 50, 58), c.curve_to(47, 57, 44, 54, 40, 50), c.curve_to(36, 46, 30, 40, 30, 32), c.curve_to(30, 22, 38, 16, 50, 16), c.close_path(), c.fill()))
    horns = draw(lambda c: (tapered(c, bez((37, 22), (28, 18), (24, 10), (30, 4), 24), 4.4, 0.4), c.fill(), tapered(c, bez((63, 22), (72, 18), (76, 10), (70, 4), 24), 4.4, 0.4), c.fill()))
    ears = draw(lambda c: (poly(c, [(31, 30), (22, 25), (31, 37)]), poly(c, [(69, 30), (78, 25), (69, 37)]), c.fill()))
    holes = draw(lambda c: (c.move_to(36.5, 31), c.curve_to(39, 30.5, 43, 31.5, 46, 34), c.curve_to(42.5, 35, 39, 34, 36.5, 31), c.close_path(),
                            c.move_to(63.5, 31), c.curve_to(61, 30.5, 57, 31.5, 54, 34), c.curve_to(57.5, 35, 61, 34, 63.5, 31), c.close_path(), c.fill(),
                            c.move_to(36, 41), c.curve_to(42, 50, 58, 50, 64, 41), c.curve_to(60, 45.6, 55, 47, 50, 47), c.curve_to(45, 47, 40, 45.6, 36, 41), c.close_path(), c.fill()))
    teeth = draw(lambda c: [(poly(c, [(x, 44.6 + abs(x - 50) * -0.06), (x + 0.9, 46.6), (x + 1.8, 44.6 + abs(x - 50) * -0.06)]), c.fill()) for x in (40.5, 43, 45.5, 48, 50.5, 53, 55.5)]) * holes
    cv.put(shade(horns, 'ebony', bevel=1.0, dome=0.3, tint=(1.2, 0.95, 0.85)))
    cv.put(shade(ears, 'gold', bevel=0.8, tint=(0.85, 0.75, 0.6)))
    cv.glow(holes, (255, 140, 40), 3, 0.9)
    cv.put(shade(sub(mask, holes), 'gold', bevel=2.8, dome=0.75, hammer=0.2, seed=42))
    cv.light(holes * 0.9, (255, 150, 50), 0.8)
    cv.put(shade(teeth, 'bone', bevel=0.4), shadow=False)
    brows = draw(lambda c: (c.move_to(35, 28.6), c.curve_to(39, 27, 43, 28, 47.6, 32.6), stroke(c, 1.1), c.move_to(65, 28.6), c.curve_to(61, 27, 57, 28, 52.4, 32.6), stroke(c, 1.1),
                            c.move_to(50, 34), c.curve_to(49, 37, 48.6, 39, 50, 40.2), stroke(c, 0.6)))
    cv.put(shade(brows, 'gold', bevel=0.5, tint=(0.75, 0.62, 0.48)), shadow=False)
    beard = draw(lambda c: (c.move_to(46.5, 56), c.curve_to(48, 62, 49.5, 66, 50, 68), c.curve_to(50.5, 66, 52, 62, 53.5, 56), c.close_path(), c.fill()))
    cv.put(shade(beard, 'gold', bevel=0.8, tint=(0.85, 0.72, 0.55)))
    return 'gold', orn_dots(32), (255, 150, 60)


@god('hermaeus_mora')
def hermaeus_mora(cv):
    """Hermaeus Mora, Prince of forbidden knowledge and fate: the great eye ringed by lesser eyes, tentacles about a book."""
    pages = draw(lambda c: (c.move_to(50, 64), c.curve_to(40, 60, 28, 60, 20, 63), c.line_to(22, 80), c.curve_to(30, 77, 42, 77, 50, 81), c.curve_to(58, 77, 70, 77, 78, 80), c.line_to(80, 63), c.curve_to(72, 60, 60, 60, 50, 64), c.close_path(), c.fill()))
    cv.put(shade(pages, 'vellum', bevel=1.6, dome=0.3, tint=(0.75, 0.85, 0.7)))
    glyphs = draw(lambda c: [(c.move_to(x, y), c.line_to(x + 1.6, y + 0.3), stroke(c, 0.4)) for x in range(26, 74, 4) for y in (67, 70, 73, 76) if x != 50])
    cv.light(glyphs * pages * 0.7, (120, 255, 150), 0.7)
    for i in range(8):
        a = i / 8 * 2 * math.pi + 0.2
        p0 = (50 + math.cos(a) * 9, 46 + math.sin(a) * 9)
        p3 = (50 + math.cos(a + 0.5) * 38, 46 + math.sin(a + 0.5) * 36)
        pts = bez(p0, (50 + math.cos(a - 0.2) * 22, 46 + math.sin(a - 0.2) * 22), (50 + math.cos(a + 0.9) * 32, 46 + math.sin(a + 0.9) * 30), p3, 50)
        curl = spiral(p3[0], p3[1], 2.6, 0.3, 0.9, a + 0.5 + math.pi / 2, 24)
        t = draw(lambda c, pts=pts, curl=curl: (tapered(c, pts + curl, 7.0, 0.7), c.fill()))
        suck = draw(lambda c, pts=pts: [(circle(c, pts[k][0] + (pts[k + 1][1] - pts[k][1]) * 1.1, pts[k][1] - (pts[k + 1][0] - pts[k][0]) * 1.1, 0.7 * (1 - k / 50)), c.fill()) for k in range(4, 46, 4)])
        bands = draw(lambda c, pts=pts: [(circle(c, pts[k][0], pts[k][1], 2.6 * (1 - k / 60)), stroke(c, 0.25)) for k in range(3, 44, 3)])
        cv.put(shade(t, 'verdigris', bevel=2.2, dome=0.6, hammer=0.4, seed=50 + i, tint=(0.62, 0.72, 0.6)))
        cv.put(shade(bands * t, 'verdigris', bevel=0.3, tint=(0.42, 0.5, 0.42)), shadow=False)
        cv.put(shade(suck * t, 'bone', bevel=0.4, dome=1, tint=(0.8, 0.9, 0.75)), shadow=False)
    for i in range(6):
        a = i / 6 * 2 * math.pi - math.pi / 2
        o, ir, pu = eye_masks(50 + math.cos(a) * 21, 46 + math.sin(a) * 19, 3.4, 1.8, a + math.pi / 2)
        cv.put(shade(o, 'bone', bevel=0.8, tint=(0.95, 0.95, 0.8)), sh_strength=0.4)
        cv.light(ir, (120, 255, 140), 0.9); cv.put(shade(pu, 'ebony', bevel=0.3), shadow=False)
    lid = draw(lambda c: (c.move_to(33, 46), c.curve_to(40, 33, 60, 33, 67, 46), c.curve_to(60, 59, 40, 59, 33, 46), c.close_path(), c.fill()))
    cv.put(shade(lid, 'verdigris', bevel=2.4, dome=0.4, hammer=0.3, seed=59, tint=(0.5, 0.58, 0.5)))
    o, ir, pu = eye_masks(50, 46, 14, 7.4, 0, iris=0.62, slit=True)
    cv.put(shade(o, 'bone', bevel=2.0, dome=0.6, tint=(0.95, 0.9, 0.66)), sh_strength=0.5)
    veins = draw(lambda c: [(poly(c, bez((50 + d * 13 * math.cos(a), 46 + 6 * math.sin(a)), (50 + d * 10 * math.cos(a + 0.2), 46 + 4 * math.sin(a + 0.3)), (50 + d * 9 * math.cos(a), 46 + 3 * math.sin(a)), (50 + d * 7.5 * math.cos(a), 46 + 2.4 * math.sin(a)), 10), close=False), stroke(c, 0.22)) for d in (-1, 1) for a in (-0.6, -0.2, 0.25, 0.6)]) * o
    cv.put(shade(veins, 'crimson', bevel=0.2, tint=(0.7, 0.4, 0.3)), shadow=False)
    cv.glow(ir, (90, 255, 120), 4, 0.7)
    iris_col, iris_a = shade(ir, 'jade', bevel=1.2, dome=0.5, tint=(0.8, 1.2, 0.85))
    cv.put((iris_col, iris_a), shadow=False)
    cv.light(ir * 0.45, (110, 255, 140), 0.8)
    rings = draw(lambda c: [(circle(c, 50, 46, r), stroke(c, 0.3)) for r in (5.2, 6.8, 8.4)]) * ir
    cv.light(rings, (210, 255, 200), 0.6)
    cv.put(shade(pu, 'ebony', bevel=0.8), shadow=False)
    cv.light(draw(lambda c: (circle(c, 46.6, 42.6, 1.0), c.fill())), (255, 255, 255), 1.0)
    return 'verdigris', orn_eyes(12), (110, 255, 140)


@god('hircine')
def hircine(cv):
    """Hircine, Prince of the hunt: a great stag's skull before the blood moon, the hunter's spears crossed behind."""
    moon = draw(lambda c: (circle(c, 50, 44, 22), c.fill()))
    cv.glow(moon, (255, 60, 40), 9, 1.0)
    cv.put(shade(moon, 'crimson', bevel=5, dome=0.8, seed=61, tint=(0.9, 0.72, 0.68)), shadow=False)
    craters = draw(lambda c: [(circle(c, x, y, r), c.fill()) for x, y, r in ((40, 36, 2.6), (58, 52, 3.2), (44, 56, 1.8), (62, 34, 1.6), (36, 48, 1.4))]) * moon
    cv.put(shade(craters, 'crimson', bevel=1.0, tint=(0.6, 0.45, 0.42)), shadow=False)
    for s in (-1, 1):
        sp = draw(lambda c, s=s: (c.save(), c.translate(50, 50), c.rotate(s * 0.7), c.rectangle(-0.9, -38, 1.8, 76), c.restore(), c.fill()))
        tip = draw(lambda c, s=s: (c.save(), c.translate(50, 50), c.rotate(s * 0.7), poly(c, [(0, -46), (2.8, -38), (0, -35), (-2.8, -38)]), c.restore(), c.fill()))
        cv.put(shade(sp, 'wood', bevel=0.7)); cv.put(shade(tip, 'iron', bevel=0.8))
    def antler(c, s):
        base = (50 + s * 6, 34)
        main = bez(base, (50 + s * 14, 26), (50 + s * 20, 18), (50 + s * 22, 6), 40)
        tapered(c, main, 3.4, 0.8); c.fill()
        for k, (t, l, d) in enumerate(((0.18, 9, -0.4), (0.4, 11, -0.2), (0.62, 9, 0.1), (0.8, 7, 0.35))):
            px, py = main[int(t * 40)]
            ang = -math.pi / 2 + s * (0.9 - k * 0.15) + d * s
            tine = bez((px, py), (px + math.cos(ang) * l * 0.4, py + math.sin(ang) * l * 0.4), (px + math.cos(ang - s * 0.3) * l * 0.8, py + math.sin(ang - s * 0.3) * l * 0.8), (px + math.cos(ang - s * 0.4) * l, py + math.sin(ang - s * 0.4) * l), 16)
            tapered(c, tine, 2.0, 0.4); c.fill()
        brow = bez(base, (50 + s * 12, 36), (50 + s * 16, 34), (50 + s * 18, 28), 16)
        tapered(c, brow, 2.2, 0.4); c.fill()
    ant = draw(lambda c: (antler(c, -1), antler(c, 1)))
    cv.put(shade(ant, 'bone', bevel=1.2, dome=0.3, hammer=0.4, seed=62))
    skull = draw(lambda c: (c.move_to(50, 30), c.curve_to(60, 30, 62, 38, 60, 46), c.curve_to(58, 56, 55, 66, 52, 74), c.line_to(48, 74), c.curve_to(45, 66, 42, 56, 40, 46), c.curve_to(38, 38, 40, 30, 50, 30), c.close_path(), c.fill()))
    holes = draw(lambda c: (ellipse(c, 45, 42, 3.2, 2.4, 0.4), ellipse(c, 55, 42, 3.2, 2.4, -0.4), c.fill(), poly(c, [(50, 54), (48, 64), (52, 64)]), c.fill(),
                            c.move_to(48.6, 66), c.line_to(48, 71), stroke(c, 0.4), c.move_to(51.4, 66), c.line_to(52, 71), stroke(c, 0.4)))
    cv.put(shade(sub(skull, holes), 'bone', bevel=2.2, dome=0.6, hammer=0.3, seed=63))
    cv.light(draw(lambda c: (circle(c, 45, 42, 1.0), circle(c, 55, 42, 1.0), c.fill())), (255, 70, 40), 1.0)
    return 'bone', orn_thorns(26), (255, 60, 40)


@god('jyggalag')
def jyggalag(cv):
    """Jyggalag, Prince of order: a flawless crystal in a lattice of perfect circles and lines."""
    lattice = draw(lambda c: ([(circle(c, 50, 50, r), stroke(c, 0.4)) for r in (12, 18, 24, 30, 36)],
                              [(c.move_to(50 + math.cos(a) * 8, 50 + math.sin(a) * 8), c.line_to(50 + math.cos(a) * 38, 50 + math.sin(a) * 38), stroke(c, 0.35)) for a in [i / 16 * 2 * math.pi for i in range(16)]],
                              [(c.rectangle(50 - h, 50 - h, 2 * h, 2 * h), stroke(c, 0.5)) for h in (21, 27)]))
    cv.light(lattice * 0.85, (220, 230, 255), 0.7)
    top, mid, bot = (50, 20), (50, 50), (50, 80)
    facets = [((50, 20), (34, 50), (50, 56), 0.7), ((50, 20), (66, 50), (50, 56), 1.0), ((50, 80), (34, 50), (50, 56), 0.45), ((50, 80), (66, 50), (50, 56), 0.62),
              ((50, 20), (34, 50), (40, 44), 0.85), ((50, 20), (66, 50), (60, 44), 1.15)]
    whole = draw(lambda c: (poly(c, [(50, 20), (66, 50), (50, 80), (34, 50)]), c.fill()))
    cv.glow(whole, (210, 225, 255), 7, 1.0)
    cv.shadow(whole, strength=0.6)
    for p0, p1, p2, br in facets:
        f = draw(lambda c, p0=p0, p1=p1, p2=p2: (poly(c, [p0, p1, p2]), c.fill()))
        col, a = shade(f, 'crystal', bevel=0.5, flat=True, tint=(br, br, br * 1.05))
        cv.put((col, a), shadow=False)
    edges = draw(lambda c: (poly(c, [(50, 20), (66, 50), (50, 80), (34, 50)]), stroke(c, 0.5), c.move_to(50, 20), c.line_to(50, 56), c.line_to(50, 80), stroke(c, 0.35), c.move_to(34, 50), c.line_to(50, 56), c.line_to(66, 50), stroke(c, 0.35)))
    cv.light(edges, (255, 255, 255), 0.6)
    return 'silver', orn_grid(64), (230, 236, 255)


@god('malacath')
def malacath(cv):
    """Malacath, Prince of the spurned and god of the Orcs: a great war hammer before a cracked shield, embers in the ash."""
    shield = draw(lambda c: (circle(c, 50, 52, 28), c.fill()))
    rim = draw(lambda c: (ring(c, 50, 52, 24.6, 28), c.fill()))
    crack = draw(lambda c: (poly(c, [(40, 27), (44, 36), (39, 44), (45, 52), (40, 62), (46, 79)], close=False), stroke(c, 1.3), poly(c, [(45, 52), (56, 57), (66, 54), (74, 58)], close=False), stroke(c, 0.9)))
    cv.put(shade(sub(shield, crack), 'iron', bevel=2.6, dome=0.5, hammer=0.3, seed=71, tint=(1.0, 0.95, 0.9)))
    cv.put(shade(sub(rim, crack), 'iron', bevel=1.0, tint=(1.2, 1.1, 1.0)), sh_strength=0.3)
    cv.light(crack * shield, (255, 110, 30), 1.0)
    cv.glow(crack * shield, (255, 90, 20), 2.5, 0.9)
    bosses = draw(lambda c: [(circle(c, 50 + math.cos(a) * 26.3, 52 + math.sin(a) * 26.3, 1.1), c.fill()) for a in [i / 14 * 2 * math.pi for i in range(14)]])
    cv.put(shade(bosses, 'iron', bevel=0.5, dome=1, tint=(1.3, 1.2, 1.1)))
    haft = draw(lambda c: (c.rectangle(48.2, 38, 3.6, 44), c.fill()))
    wraps = draw(lambda c: [(c.save(), c.translate(50, y), c.rotate(-0.25), c.rectangle(-2.2, -0.6, 4.4, 1.2), c.restore(), c.fill()) for y in range(62, 80, 3)])
    head = draw(lambda c: (c.move_to(29, 30), c.line_to(35, 26), c.line_to(65, 26), c.line_to(71, 30), c.line_to(71, 42), c.line_to(65, 46), c.line_to(35, 46), c.line_to(29, 42), c.close_path(), c.fill()))
    bevel = draw(lambda c: (c.rectangle(36, 29, 28, 14), c.fill()))
    spike = draw(lambda c: (poly(c, [(46, 26), (50, 15), (54, 26)]), c.fill()))
    tusks = draw(lambda c: (tapered(c, bez((33, 46), (32, 51), (34, 55), (38, 57), 14), 2.8, 0.3), c.fill(), tapered(c, bez((67, 46), (68, 51), (66, 55), (62, 57), 14), 2.8, 0.3), c.fill()))
    cv.put(shade(haft, 'wood', bevel=1.0, tint=(0.8, 0.72, 0.65)))
    cv.put(shade(wraps, 'wood', bevel=0.4, tint=(0.55, 0.4, 0.3)), sh_strength=0.3)
    cv.put(shade(spike, 'ash', bevel=0.8))
    cv.put(shade(head, 'ash', bevel=1.6, hammer=0.4, seed=72, tint=(1.2, 1.15, 1.1)))
    cv.put(shade(bevel, 'iron', bevel=1.2, dome=0.3, hammer=0.4, seed=73), sh_strength=0.2)
    glyph = draw(lambda c: (c.move_to(44, 33), c.line_to(50, 39), c.line_to(56, 33), stroke(c, 1.0)))
    cv.light(glyph, (255, 120, 40), 0.9)
    cv.put(shade(tusks, 'bone', bevel=0.8, dome=0.4))
    return 'iron', orn_flames(22), (255, 100, 30)


@god('mehrunes_dagon')
def mehrunes_dagon(cv):
    """Mehrunes Dagon, Prince of destruction: his curved razor wreathed in fire, chains broken about it."""
    fl = draw(lambda c: [(teardrop(c, 50 + math.cos(a) * 12, 52 + math.sin(a) * 12, 18 + (i % 3) * 5, 3.2, a - 0.2), c.fill()) for i, a in enumerate([j / 14 * 2 * math.pi for j in range(14)])])
    cv.glow(fl, (255, 90, 20), 8, 1.2)
    cv.light(fl * 0.85, (255, 120, 30), 1.0)
    core = draw(lambda c: [(teardrop(c, 50 + math.cos(a) * 10, 52 + math.sin(a) * 10, 10 + (i % 2) * 4, 1.6, a - 0.2), c.fill()) for i, a in enumerate([j / 14 * 2 * math.pi for j in range(14)])])
    cv.light(core, (255, 220, 120), 0.9)
    for p0, p1 in (((22, 70), (36, 60)), ((78, 70), (64, 60))):
        a, b = chain_masks(path_along(p0, p1, 6), 2.6, 0.6)
        cv.put(shade(a, 'iron', bevel=0.5)); cv.put(shade(b, 'iron', bevel=0.4))
    blade = draw(lambda c: (c.move_to(44, 22), c.curve_to(64, 22, 72, 42, 66, 58), c.curve_to(64, 50, 58, 40, 50, 36), c.curve_to(48, 32, 46, 27, 44, 22), c.close_path(), c.fill()))
    edge = draw(lambda c: (c.move_to(44, 22), c.curve_to(64, 22, 72, 42, 66, 58), c.curve_to(66, 44, 60, 30, 48, 25), c.close_path(), c.fill())) * blade
    cv.put(shade(blade, 'daedric', bevel=1.4, hammer=0.4, seed=81))
    cv.put(shade(edge, 'steel', bevel=0.6, tint=(1.1, 0.8, 0.7)), shadow=False)
    shaft = draw(lambda c: (tapered(c, bez((50, 36), (48, 50), (46, 64), (42, 78), 20), 3.0, 2.4), c.fill()))
    spikes = draw(lambda c: [(poly(c, [(x - 1.2, y), (x - 4.4, y - 1.6), (x - 1.2, y + 1.8)]), c.fill()) for x, y in ((48.6, 46), (47.4, 56), (45.8, 66))])
    cv.put(shade(shaft, 'daedric', bevel=1.0, hammer=0.3, seed=82)); cv.put(shade(spikes, 'daedric', bevel=0.5))
    cv.light(draw(lambda c: (circle(c, 51, 34, 1.6), c.fill())), (255, 160, 60), 1.0)
    return 'daedric', orn_flames(26), (255, 90, 20)


@god('mephala')
def mephala(cv):
    """Mephala, the Webspinner, Prince of lies, secrets and murder: a spider at the heart of her web."""
    web = draw(lambda c: ([(c.move_to(50, 48), c.line_to(50 + math.cos(a) * 42, 48 + math.sin(a) * 42), stroke(c, 0.32)) for a in [i / 16 * 2 * math.pi for i in range(16)]],
                          [(c.move_to(50 + math.cos(i / 16 * 2 * math.pi) * r, 48 + math.sin(i / 16 * 2 * math.pi) * r), c.curve_to(*(50 + math.cos((i + 0.5) / 16 * 2 * math.pi) * (r - 1.6), 48 + math.sin((i + 0.5) / 16 * 2 * math.pi) * (r - 1.6)), *(50 + math.cos((i + 0.5) / 16 * 2 * math.pi) * (r - 1.6), 48 + math.sin((i + 0.5) / 16 * 2 * math.pi) * (r - 1.6)), *(50 + math.cos((i + 1) / 16 * 2 * math.pi) * r, 48 + math.sin((i + 1) / 16 * 2 * math.pi) * r)), stroke(c, 0.28)) for r in range(8, 42, 4) for i in range(16)]))
    cv.light(web * 0.9, (230, 210, 220), 0.55)
    dew = draw(lambda c: [(circle(c, 50 + math.cos(i * 2.3) * (10 + (i * 7) % 30), 48 + math.sin(i * 2.3) * (10 + (i * 7) % 30), 0.5), c.fill()) for i in range(22)])
    cv.light(dew, (255, 120, 140), 1.0)
    def legs(c):
        for s in (-1, 1):
            for k, (a1, a2, l1, l2) in enumerate(((-1.15, -0.25, 13, 14), (-0.55, 0.15, 14, 15), (0.25, 0.85, 14, 14), (0.75, 1.45, 12, 15))):
                bx, by = 50 + s * 3, 40 + k * 2.6
                kx, ky = bx + s * math.cos(a1) * l1, by + math.sin(a1) * l1 - 6
                fx, fy = kx + s * math.cos(a2) * l2 * 0.6, ky + math.sin(a2) * l2 + 4
                tapered(c, [(bx, by), (kx, ky)], 1.6, 1.1); c.fill()
                tapered(c, bez((kx, ky), (kx + s * 2, ky + 2), (fx - s * 1, fy - 4), (fx, fy), 14), 1.1, 0.3); c.fill()
                circle(c, kx, ky, 0.9); c.fill()
    lg = draw(legs)
    cv.put(shade(lg, 'ebony', bevel=0.7, tint=(1.1, 1.0, 1.1)), sh_strength=0.7)
    abdomen = draw(lambda c: (ellipse(c, 50, 58, 8.5, 11), c.fill()))
    thorax = draw(lambda c: (ellipse(c, 50, 42, 5.6, 6.2), c.fill()))
    head = draw(lambda c: (circle(c, 50, 35, 3.4), c.fill()))
    mark = draw(lambda c: (poly(c, [(47, 52), (53, 52), (50.6, 58), (53, 64), (47, 64), (49.4, 58)]), c.fill()))
    cv.put(shade(abdomen, 'ebony', bevel=3, dome=0.7))
    cv.light(mark, (230, 20, 40), 1.0)
    cv.put(shade(thorax, 'ebony', bevel=2.4, dome=0.6)); cv.put(shade(head, 'ebony', bevel=1.6, dome=0.6))
    eyes = draw(lambda c: [(circle(c, x, y, r), c.fill()) for x, y, r in ((48.6, 34, 0.7), (51.4, 34, 0.7), (47.6, 35.4, 0.45), (52.4, 35.4, 0.45))])
    cv.light(eyes, (255, 40, 60), 1.0)
    fangs = draw(lambda c: (tapered(c, bez((48.8, 37.4), (48.4, 39), (48.6, 40), (49.4, 40.6), 8), 1.0, 0.2), c.fill(), tapered(c, bez((51.2, 37.4), (51.6, 39), (51.4, 40), (50.6, 40.6), 8), 1.0, 0.2), c.fill()))
    cv.put(shade(fangs, 'crimson', bevel=0.4), sh_strength=0.3)
    return 'ebony', orn_web(24), (220, 30, 50)


@god('meridia')
def meridia(cv):
    """Meridia, Prince of life and light, foe of the undead: a radiant star of many beams around a prism of living light."""
    beams = draw(lambda c: [(teardrop(c, 50, 50, 42 if i % 2 == 0 else 30, 2.2 if i % 2 == 0 else 1.2, i / 24 * 2 * math.pi - math.pi / 2), c.fill()) for i in range(24)])
    cv.glow(beams, (255, 236, 170), 6, 1.0)
    cv.put(shade(beams, 'paleGold', bevel=0.8, tint=(1.05, 1.0, 0.9)), sh_strength=0.35)
    disc = draw(lambda c: (circle(c, 50, 50, 15), c.fill()))
    cv.put(shade(disc, 'gold', bevel=1.6, hammer=0.3, seed=91))
    sun = draw(lambda c: (star(c, 50, 50, 14, 6, 12), c.fill()))
    cv.put(shade(sun, 'paleGold', bevel=1.0), sh_strength=0.3)
    prism = draw(lambda c: (poly(c, [(50, 39), (58, 50), (50, 61), (42, 50)]), c.fill()))
    cv.glow(prism, (255, 255, 230), 5, 1.4)
    cv.put(shade(prism, 'crystal', bevel=1.6, tint=(1.1, 1.08, 1.0)), sh_strength=0.2)
    cv.light(draw(lambda c: (star(c, 50, 50, 5, 1.2, 4, 0), c.fill())), (255, 255, 255), 1.2)
    return 'paleGold', orn_stars(24), (255, 240, 190)


@god('molag_bal')
def molag_bal(cv):
    """Molag Bal, Prince of domination: a spiked mace bound in chains beneath an arch of iron spikes."""
    arc = draw(lambda c: (c.arc(50, 54, 29, math.pi * 1.1, math.pi * 1.9), stroke(c, 3.2)))
    spikes = draw(lambda c: [(poly(c, [(50 + math.cos(a - 0.05) * 30, 54 + math.sin(a - 0.05) * 30), (50 + math.cos(a) * (38 if i % 2 == 0 else 34), 54 + math.sin(a) * (38 if i % 2 == 0 else 34)), (50 + math.cos(a + 0.05) * 30, 54 + math.sin(a + 0.05) * 30)]), c.fill()) for i, a in enumerate([math.pi * (1.12 + k / 12 * 0.76) for k in range(13)])])
    cv.put(shade(spikes, 'iron', bevel=0.7, tint=(1.1, 1.1, 1.1)))
    cv.put(shade(arc, 'iron', bevel=1.0, hammer=0.4, seed=101))
    gems = draw(lambda c: [(circle(c, 50 + math.cos(a) * 29, 54 + math.sin(a) * 29, 1.1), c.fill()) for a in [math.pi * (1.25 + k / 4 * 0.5) for k in range(5)]])
    cv.light(gems, (90, 255, 120), 0.9)
    haft = draw(lambda c: (c.rectangle(48.4, 48, 3.2, 32), c.fill(), circle(c, 50, 81, 2.6), c.fill()))
    grip = draw(lambda c: [(c.save(), c.translate(50, y), c.rotate(0.3), c.rectangle(-2, -0.5, 4, 1), c.restore(), c.fill()) for y in range(66, 79, 2)])
    cv.put(shade(haft, 'iron', bevel=1.0, hammer=0.3, seed=102))
    cv.put(shade(grip, 'wood', bevel=0.3, tint=(0.5, 0.4, 0.35)), sh_strength=0.2)
    headm = draw(lambda c: (circle(c, 50, 44, 10), c.fill()))
    flanges = draw(lambda c: [(poly(c, [(50 + math.cos(a - 0.2) * 9, 44 + math.sin(a - 0.2) * 9), (50 + math.cos(a) * 17, 44 + math.sin(a) * 17), (50 + math.cos(a + 0.2) * 9, 44 + math.sin(a + 0.2) * 9)]), c.fill()) for a in [i / 10 * 2 * math.pi for i in range(10)]])
    cv.put(shade(flanges, 'iron', bevel=0.9, tint=(1.1, 1.1, 1.1)))
    cv.put(shade(headm, 'iron', bevel=2.8, dome=0.6, hammer=0.4, seed=103))
    cv.light(draw(lambda c: (circle(c, 50, 44, 2.2), c.fill())), (90, 255, 120), 1.0)
    for pts in (bez((20, 60), (40, 50), (60, 72), (80, 58), 16), bez((22, 74), (42, 62), (58, 80), (78, 70), 16)):
        a, b = chain_masks(pts, 2.8, 0.7)
        cv.put(shade(a, 'steel', bevel=0.5, tint=(0.75, 0.82, 0.75))); cv.put(shade(b, 'steel', bevel=0.4, tint=(0.75, 0.82, 0.75)))
    return 'iron', orn_links(22), (80, 220, 110)


@god('namira')
def namira(cv):
    """Namira, Prince of decay and of all things spurned: a lily wilting on its stem, a spider and a slug upon it."""
    stem = draw(lambda c: (poly(c, bez((52, 82), (54, 66), (46, 50), (56, 36), 30), close=False), stroke(c, 2.0)))
    cv.put(shade(stem, 'leaf', bevel=0.8, tint=(0.6, 0.55, 0.42)))
    leaves = draw(lambda c: (leaf(c, 52, 68, 20, 4.6, math.pi + 0.7), leaf(c, 52, 72, 18, 4.0, 0.45), c.fill()))
    rot = draw(lambda c: [(circle(c, x, y, r), c.fill()) for x, y, r in ((40, 60, 1.6), (44, 63, 1.0), (36, 58, 0.8), (62, 67, 1.3), (66, 69, 0.9))])
    cv.put(shade(sub(leaves, rot), 'leaf', bevel=1.2, dome=0.3, tint=(0.62, 0.55, 0.4)))
    curled = draw(lambda c: (leaf(c, 44, 63, 6, 1.4, math.pi + 1.4), c.fill()))
    cv.put(shade(curled, 'leaf', bevel=0.6, tint=(0.45, 0.4, 0.3)))
    petals = [(math.pi * 0.05, 19), (math.pi * 0.35, 22), (math.pi * 0.62, 21), (math.pi * 0.9, 18), (math.pi * 1.15, 14), (math.pi * 0.78, 12)]
    for k, (a, l) in enumerate(petals):
        p = draw(lambda c, a=a, l=l: (teardrop(c, 56, 34, l, 4.2, a), c.fill()))
        cv.put(shade(p, 'bone', bevel=1.6, dome=0.45, tint=(0.84 - k * 0.05, 0.74 - k * 0.05, 0.6 - k * 0.03)), sh_strength=0.5)
    spots = draw(lambda c: [(circle(c, 56 + math.cos(a) * d, 34 + math.sin(a) * d, r), c.fill()) for a, d, r in ((0.3, 10, 0.9), (1.2, 13, 0.7), (2.0, 11, 1.0), (1.7, 17, 0.6), (0.8, 15, 0.8), (2.6, 8, 0.6))])
    cv.put(shade(spots, 'wood', bevel=0.3, tint=(0.45, 0.35, 0.28)), shadow=False)
    pist = draw(lambda c: [(c.move_to(56, 34), c.curve_to(56 + math.cos(a) * 3, 34 + math.sin(a) * 3, 56 + math.cos(a) * 5, 34 + math.sin(a) * 6, 56 + math.cos(a) * 6, 34 + math.sin(a) * 8), stroke(c, 0.4)) for a in (0.9, 1.3, 1.7)])
    cv.put(shade(pist, 'wood', bevel=0.2, tint=(0.6, 0.45, 0.3)), shadow=False)
    slug = draw(lambda c: (tapered(c, bez((32, 80), (38, 76), (46, 76), (58, 79), 24), 1.2, 4.8), c.fill()))
    cv.put(shade(slug, 'flesh', bevel=1.6, dome=0.7, tint=(0.62, 0.56, 0.5)))
    cv.put(shade(draw(lambda c: (c.move_to(57.2, 77.6), c.line_to(59.8, 73.6), c.move_to(58.4, 78.2), c.line_to(62, 75.4), stroke(c, 0.45))), 'flesh', bevel=0.2, tint=(0.62, 0.56, 0.5)), shadow=False)
    trail = draw(lambda c: (poly(c, bez((20, 81), (24, 80), (28, 81), (32, 80.6), 10), close=False), stroke(c, 1.0)))
    cv.light(trail * 0.5, (200, 190, 220), 0.6)
    def legs(c):
        for s in (-1, 1):
            for k in range(4):
                bx, by = 30 + s * 2.0, 44 + k * 1.6
                kx, ky = bx + s * (5 + k * 0.6), by - 4.5 + k * 2.2
                fx, fy = kx + s * 3.4, ky + 5.2
                poly(c, [(bx, by), (kx, ky), (fx, fy)], close=False); stroke(c, 0.75)
    cv.put(shade(draw(legs), 'ebony', bevel=0.35, tint=(1.1, 1.0, 1.2)), sh_strength=0.5)
    sp = draw(lambda c: (ellipse(c, 30, 49, 3.8, 5.0), c.fill(), circle(c, 30, 42.6, 2.6), c.fill()))
    cv.put(shade(sp, 'ebony', bevel=1.4, dome=0.7, tint=(1.0, 0.85, 1.15)))
    cv.light(draw(lambda c: (poly(c, [(30, 46.5), (31.4, 49), (30, 51.5), (28.6, 49)]), c.fill())), (170, 90, 210), 0.9)
    cv.light(draw(lambda c: (circle(c, 29.1, 42, 0.5), circle(c, 30.9, 42, 0.5), c.fill())), (220, 120, 255), 1.0)
    thread = draw(lambda c: (c.move_to(30, 40), c.curve_to(31, 30, 38, 26, 44, 30), stroke(c, 0.25)))
    cv.light(thread, (230, 220, 240), 0.6)
    return 'ash', orn_thorns(30), (170, 90, 210)


@god('nocturnal')
def nocturnal(cv):
    """Nocturnal, Prince of night, shadow and luck: a raven with wings half raised, perched on the key to every lock."""
    moon = draw(lambda c: (circle(c, 70, 26, 8.5), c.fill()))
    cv.glow(moon, (150, 170, 255), 6, 0.8)
    cv.put(shade(sub(moon, draw(lambda c: (circle(c, 74, 23, 7.6), c.fill()))), 'moon', bevel=1.2, dome=0.4), sh_strength=0.2)
    for s in (-1, 1):
        prim, sec, cov, edge = bird_wing(s, 50 + s * 3.5, 42, 40, 0.75, droop=0.25)
        cv.put(shade(prim, 'ebony', bevel=0.8, dome=0.15, tint=(0.9, 0.95, 1.25)))
        cv.put(shade(sec, 'ebony', bevel=0.9, dome=0.2, tint=(0.95, 1.0, 1.3)))
        cv.put(shade(cov, 'ebony', bevel=0.9, dome=0.3, tint=(1.05, 1.1, 1.4)), sh_strength=0.45)
        cv.put(shade(edge, 'ebony', bevel=1.0, dome=0.4, tint=(1.1, 1.15, 1.45)), sh_strength=0.4)
    keym = draw(lambda c: (c.rectangle(28, 66, 40, 3.2), c.fill(), ring(c, 23, 67.6, 3.6, 6.8), c.fill(),
                           poly(c, [(61, 69), (61, 75), (63, 75), (63, 72), (65.4, 72), (65.4, 75.6), (67.6, 75.6), (67.6, 69)]), c.fill()))
    cv.put(shade(keym, 'silver', bevel=0.9, hammer=0.3, seed=111, tint=(0.85, 0.9, 1.0)))
    cv.light(draw(lambda c: (circle(c, 23, 67.6, 1.8), c.fill())), (120, 150, 255), 1.0)
    tail = draw(lambda c: [(feather(c, 49, 58, 14, 1.9, math.pi / 2 + d), c.fill()) for d in (-0.2, 0.0, 0.2)])
    cv.put(shade(tail, 'ebony', bevel=0.8, tint=(0.9, 0.95, 1.25)))
    body = draw(lambda c: (teardrop(c, 49.5, 40, 25, 6.4, math.pi / 2 + 0.05), c.fill()))
    head = draw(lambda c: (c.move_to(44, 34), c.curve_to(43, 28, 48, 25, 52, 26.5), c.curve_to(55.5, 28, 56, 33, 54, 36), c.curve_to(51, 38.5, 46, 38, 44, 34), c.close_path(), c.fill()))
    beak = draw(lambda c: (c.move_to(53.6, 29), c.curve_to(58.4, 28.6, 62, 30, 63.4, 32.2), c.curve_to(60, 32.4, 56.6, 32.6, 54.4, 33.4), c.close_path(), c.fill()))
    talons = draw(lambda c: [(c.move_to(x, 61.6), c.curve_to(x, 64, x + 1, 65.4, x + 2.2, 65.8), stroke(c, 0.8)) for x in (45.6, 48.6, 51.6)])
    cv.put(shade(body, 'ebony', bevel=2.6, dome=0.5, hammer=0.2, seed=112, tint=(0.95, 1.0, 1.3)))
    breast = draw(lambda c: [(c.move_to(45 + k * 2.2, 46 + r * 4), c.curve_to(46 + k * 2.2, 48 + r * 4, 47 + k * 2.2, 48 + r * 4, 48 + k * 2.2, 46 + r * 4), stroke(c, 0.3)) for k in range(4) for r in range(3)]) * body
    cv.put(shade(breast, 'ebony', bevel=0.3, tint=(1.6, 1.7, 2.2)), shadow=False)
    cv.put(shade(head, 'ebony', bevel=1.8, dome=0.6, tint=(0.95, 1.0, 1.3)))
    cv.put(shade(beak, 'ebony', bevel=0.8, dome=0.3, tint=(1.5, 1.5, 1.8)))
    cv.put(shade(talons, 'silver', bevel=0.4, tint=(0.55, 0.55, 0.65)))
    cv.light(draw(lambda c: (circle(c, 51.6, 30.6, 0.95), c.fill())), (140, 170, 255), 1.0)
    return 'ebony', orn_stars(20), (110, 140, 255)


@god('peryite')
def peryite(cv):
    """Peryite, Prince of pestilence and of order in the lowest planes: a coiled serpent-dragon amid drifting plague."""
    coil = spiral(50, 54, 6, 24, 1.6, 0.0, 200)
    neck = bez(coil[-1], (74, 30), (62, 18), (52, 22), 40)
    body = coil[::-1] + neck[1:]
    m = draw(lambda c: (tapered(c, body, 0.6, 7.0), c.fill()))
    cv.put(shade(m, 'verdigris', bevel=2.2, dome=0.5, hammer=0.6, seed=121, tint=(0.78, 0.95, 0.6)))
    scales = draw(lambda c: [(circle(c, body[k][0], body[k][1], 0.5 + 2.4 * k / len(body)), stroke(c, 0.25)) for k in range(6, len(body) - 8, 5)]) * m
    cv.put(shade(scales, 'verdigris', bevel=0.3, tint=(0.5, 0.65, 0.4)), shadow=False)
    spines = draw(lambda c: [(teardrop(c, body[k][0], body[k][1], 2 + 3 * k / len(body), 0.5 + 0.6 * k / len(body), math.atan2(body[k + 1][1] - body[k][1], body[k + 1][0] - body[k][0]) - math.pi / 2), c.fill()) for k in range(10, len(body) - 12, 7)])
    cv.put(shade(spines, 'bone', bevel=0.4, tint=(0.8, 0.85, 0.6)), sh_strength=0.4)
    head = draw(lambda c: (c.move_to(54, 19), c.curve_to(48, 16, 42, 18, 37, 22), c.curve_to(40, 24, 46, 25.5, 52, 26), c.curve_to(55, 24, 56, 21, 54, 19), c.close_path(), c.fill()))
    horns = draw(lambda c: (tapered(c, bez((52, 19), (55, 14), (58, 12), (61, 11), 10), 1.6, 0.3), c.fill(), tapered(c, bez((50, 18.5), (51, 13), (53, 10), (55, 8), 10), 1.4, 0.3), c.fill()))
    cv.put(shade(horns, 'bone', bevel=0.5))
    cv.put(shade(head, 'verdigris', bevel=1.4, dome=0.5, hammer=0.4, seed=122, tint=(0.8, 0.95, 0.6)))
    cv.light(draw(lambda c: (ellipse(c, 47, 20.6, 1.1, 0.6), c.fill())), (200, 255, 80), 1.0)
    return 'verdigris', orn_dots(30), (170, 255, 80)


@god('sanguine')
def sanguine(cv):
    """Sanguine, Prince of debauchery and revelry: a goblet brimming over with wine, a rose laid across it."""
    cup = draw(lambda c: (c.move_to(34, 26), c.line_to(66, 26), c.curve_to(66, 40, 60, 48, 52, 50), c.line_to(52, 64), c.curve_to(52, 66, 58, 68, 62, 72), c.line_to(38, 72), c.curve_to(42, 68, 48, 66, 48, 64), c.line_to(48, 50), c.curve_to(40, 48, 34, 40, 34, 26), c.close_path(), c.fill()))
    cv.put(shade(cup, 'gold', bevel=1.8, dome=0.4, hammer=0.35, seed=131))
    band = draw(lambda c: (c.rectangle(34, 32, 32, 3), c.fill())) * cup
    cv.put(shade(band, 'gold', bevel=0.5, tint=(0.8, 0.7, 0.55)), shadow=False)
    gems = draw(lambda c: [(circle(c, x, 33.5, 1.2), c.fill()) for x in (40, 50, 60)])
    cv.put(shade(gems, 'crimson', bevel=0.6, dome=0.9))
    wine = draw(lambda c: (ellipse(c, 50, 26, 16, 3.2), c.fill()))
    spill = draw(lambda c: (c.move_to(62, 26), c.curve_to(66, 30, 67, 36, 65.5, 42), c.curve_to(64.4, 44, 63, 43, 63.4, 40), c.curve_to(64, 35, 62, 30, 58, 28), c.close_path(), c.fill(), circle(c, 65, 47.5, 1.3), c.fill()))
    cv.put(shade(add(wine, spill), 'wine', bevel=1.0, dome=0.5))
    stem = draw(lambda c: (poly(c, bez((24, 44), (34, 40), (46, 38), (58, 30), 30), close=False), stroke(c, 1.1)))
    cv.put(shade(stem, 'leaf', bevel=0.5))
    cv.put(shade(draw(lambda c: (leaf(c, 36, 41, 8, 2.4, 2.4), c.fill())), 'leaf', bevel=0.8, dome=0.4))
    for k, m in enumerate(rose_petals(24, 44, 7, 3)):
        cv.put(shade(m, 'rose', bevel=0.9, dome=0.3, tint=(0.7 + k * 0.1, 0.6 + k * 0.08, 0.65 + k * 0.08)), sh_strength=0.45)
    return 'gold', orn_leaves(28), None


@god('sheogorath')
def sheogorath(cv):
    """Sheogorath, Prince of madness: one mask of two halves, Mania's gold and Dementia's dusk, butterflies and cheese."""
    whole = draw(lambda c: (c.move_to(50, 18), c.curve_to(68, 18, 72, 32, 70, 44), c.curve_to(68, 56, 60, 64, 50, 66), c.curve_to(40, 64, 32, 56, 30, 44), c.curve_to(28, 32, 32, 18, 50, 18), c.close_path(), c.fill()))
    left = whole * draw(lambda c: (c.rectangle(0, 0, 50, 100), c.fill()))
    right = whole * draw(lambda c: (c.rectangle(50, 0, 50, 100), c.fill()))
    holes = draw(lambda c: (c.move_to(36, 36), c.curve_to(39, 31, 44, 31, 46.5, 37), c.curve_to(43, 38.5, 39, 38.5, 36, 36), c.close_path(), c.fill(),
                            c.move_to(64, 38), c.curve_to(61, 34, 56, 35, 53.5, 40), c.curve_to(57, 41, 61, 41, 64, 38), c.close_path(), c.fill(),
                            c.move_to(37, 48), c.curve_to(41, 56, 46, 56, 50, 53), c.curve_to(54, 50, 58, 52, 63, 56), c.curve_to(58, 54, 54, 54, 50, 56), c.curve_to(45, 59, 40, 55, 37, 48), c.close_path(), c.fill()))
    cv.glow(whole, (240, 200, 255), 6, 0.6)
    cv.put(shade(sub(left, holes), 'gold', bevel=2.6, dome=0.7, hammer=0.3, seed=141))
    cv.put(shade(sub(right, holes), 'amethyst', bevel=2.6, dome=0.7, hammer=0.3, seed=142, tint=(0.7, 0.7, 0.85)))
    seam = draw(lambda c: (poly(c, [(50, 18), (51.2, 26), (49, 34), (51, 44), (49.2, 54), (50, 66)], close=False), stroke(c, 0.7)))
    cv.put(shade(seam * whole, 'silver', bevel=0.4), shadow=False)
    cv.light(holes * 0.4, (255, 220, 255), 0.5)
    hat = draw(lambda c: (c.move_to(33, 22), c.curve_to(30, 12, 22, 10, 18, 14), c.curve_to(24, 15, 28, 20, 38, 24), c.close_path(), c.move_to(67, 22), c.curve_to(70, 12, 78, 10, 82, 14), c.curve_to(76, 15, 72, 20, 62, 24), c.close_path(), c.fill()))
    cv.put(shade(hat * draw(lambda c: (c.rectangle(0, 0, 50, 100), c.fill())), 'crimson', bevel=1.0, dome=0.4))
    cv.put(shade(hat * draw(lambda c: (c.rectangle(50, 0, 50, 100), c.fill())), 'amethyst', bevel=1.0, dome=0.4, tint=(0.7, 0.7, 0.8)))
    cv.put(shade(draw(lambda c: (circle(c, 18, 14, 1.8), circle(c, 82, 14, 1.8), c.fill())), 'gold', bevel=0.8, dome=1))
    cheese = draw(lambda c: (poly(c, [(36, 78), (64, 78), (64, 70), (36, 74)]), c.fill()))
    top = draw(lambda c: (poly(c, [(36, 74), (64, 70), (58, 67)]), c.fill()))
    holes2 = draw(lambda c: [(circle(c, x, y, r), c.fill()) for x, y, r in ((42, 76, 1.1), (50, 75.4, 1.4), (58, 74.6, 1.0), (55, 76.8, 0.6))])
    cv.put(shade(sub(cheese, holes2), 'paleGold', bevel=1.0, tint=(1.05, 0.95, 0.6)))
    cv.put(shade(top, 'paleGold', bevel=0.8, tint=(1.15, 1.05, 0.7)))
    for x, y, a, col in ((24, 46, -0.3, (255, 200, 80)), (77, 52, 0.4, (190, 120, 255)), (70, 74, 0.2, (255, 160, 220))):
        b = draw(lambda c, x=x, y=y, a=a: (c.save(), c.translate(x, y), c.rotate(a), ellipse(c, -2.6, -2, 2.8, 2.0, -0.5), ellipse(c, 2.6, -2, 2.8, 2.0, 0.5), ellipse(c, -1.8, 1.6, 1.8, 1.4, 0.6), ellipse(c, 1.8, 1.6, 1.8, 1.4, -0.6), c.restore(), c.fill()))
        cv.light(b, col, 0.8)
        cv.put(shade(draw(lambda c, x=x, y=y, a=a: (c.save(), c.translate(x, y), c.rotate(a), ellipse(c, 0, 0, 0.5, 2.6), c.restore(), c.fill())), 'ebony', bevel=0.3), shadow=False)
    return 'gold', orn_waves(24), None


@god('vaermina')
def vaermina(cv):
    """Vaermina, Prince of dreams and nightmares: a dreaming orb in a clawed setting, a closed eye upon it, mist rising."""
    mist = draw(lambda c: [(poly(c, bez((x, 70), (x - 8, 56), (x + 10, 44), (x + d, 24), 30), close=False), stroke(c, 2.6)) for x, d in ((30, -6), (42, 4), (58, -4), (70, 6))])
    cv.glow(mist, (170, 110, 255), 4, 0.9)
    cv.light(blur_u(mist, 0.8) * 0.6, (190, 140, 255), 0.6)
    orb = draw(lambda c: (circle(c, 50, 44, 15), c.fill()))
    cv.glow(orb, (170, 100, 255), 8, 1.2)
    cv.put(shade(orb, 'amethyst', bevel=6, dome=0.9, tint=(0.9, 0.85, 1.05)), sh_strength=0.3)
    swirl = draw(lambda c: (poly(c, spiral(50, 44, 1, 12, 2.2, 0.5), close=False), stroke(c, 0.7))) * orb
    cv.light(swirl, (230, 200, 255), 0.6)
    eye = draw(lambda c: (c.move_to(42, 45), c.curve_to(46, 49, 54, 49, 58, 45), stroke(c, 1.0), [(c.move_to(x, 47.8), c.line_to(x + (x - 50) * 0.15, 50.4), stroke(c, 0.5)) for x in (44, 47, 50, 53, 56)]))
    cv.put(shade(eye, 'ebony', bevel=0.4, tint=(1.2, 1.1, 1.4)), shadow=False)
    claws = draw(lambda c: [(tapered(c, bez((50 + s * 5, 66), (50 + s * 14, 62), (50 + s * 17, 52), (50 + s * k, 40), 20), 2.8, 0.4), c.fill()) for s in (-1, 1) for k in (13, 16)])
    base = draw(lambda c: (c.move_to(38, 64), c.curve_to(44, 60, 56, 60, 62, 64), c.line_to(58, 74), c.line_to(42, 74), c.close_path(), c.fill()))
    cv.put(shade(base, 'silver', bevel=1.4, hammer=0.4, seed=151, tint=(0.75, 0.72, 0.85)))
    cv.put(shade(claws, 'silver', bevel=0.9, tint=(0.8, 0.76, 0.9)))
    skull = draw(lambda c: (ellipse(c, 50, 69, 3.4, 3.2), c.fill()))
    cv.put(shade(sub(skull, draw(lambda c: (circle(c, 48.8, 68.6, 0.8), circle(c, 51.2, 68.6, 0.8), c.fill()))), 'bone', bevel=0.8, dome=0.5))
    return 'silver', orn_waves(14), (170, 110, 255)


# =====================================================================================================================
# Emblems for creatures whose picture cannot be taken
# =====================================================================================================================
@god('emblem_dragon')
def emblem_dragon(cv):
    """A dragon's head in profile, horned and scaled."""
    head = draw(lambda c: (c.move_to(70, 30), c.curve_to(62, 24, 52, 26, 44, 32), c.curve_to(36, 36, 28, 40, 22, 46), c.curve_to(26, 50, 34, 50, 40, 50), c.curve_to(34, 54, 28, 58, 24, 62), c.curve_to(34, 64, 46, 60, 54, 56), c.curve_to(62, 60, 66, 70, 68, 80), c.line_to(80, 78), c.curve_to(78, 60, 76, 42, 70, 30), c.close_path(), c.fill()))
    jawgap = draw(lambda c: (c.move_to(28, 52), c.curve_to(34, 52, 42, 51, 50, 52), c.curve_to(42, 54, 34, 56, 30, 57), c.close_path(), c.fill()))
    teeth = draw(lambda c: [(poly(c, [(x, 50.6), (x + 0.8, 53), (x + 1.6, 50.8)]), c.fill()) for x in (30, 33, 36, 39, 42, 45)])
    horns = draw(lambda c: (tapered(c, bez((66, 30), (72, 20), (78, 14), (86, 12), 20), 4.0, 0.4), c.fill(), tapered(c, bez((60, 28), (62, 18), (66, 12), (70, 6), 20), 3.0, 0.4), c.fill(),
                            tapered(c, bez((72, 44), (78, 44), (82, 46), (86, 50), 12), 2.4, 0.3), c.fill(), tapered(c, bez((72, 54), (78, 56), (81, 60), (84, 64), 12), 2.2, 0.3), c.fill()))
    cv.put(shade(horns, 'bone', bevel=0.9, dome=0.3))
    cv.put(shade(sub(head, jawgap), 'bronze', bevel=2.4, dome=0.5, hammer=0.8, seed=161, tint=(0.8, 0.75, 0.65)))
    cv.light(jawgap * 0.8, (255, 120, 40), 0.9)
    cv.put(shade(teeth, 'bone', bevel=0.3), shadow=False)
    cv.light(draw(lambda c: (ellipse(c, 55, 37, 2.2, 1.2, -0.3), c.fill())), (255, 200, 60), 1.0)
    ridges = draw(lambda c: [(c.move_to(x, y), c.curve_to(x + 2, y - 1, x + 4, y - 1, x + 6, y), stroke(c, 0.4)) for x, y in ((40, 40), (46, 36), (52, 33), (58, 31), (60, 46), (64, 52))]) * head
    cv.put(shade(ridges, 'bronze', bevel=0.3, tint=(0.5, 0.45, 0.4)), shadow=False)
    return 'bronze', orn_flames(24), None


@god('emblem_hound')
def emblem_hound(cv):
    """A hound's head in profile, ears up, collar on."""
    head = draw(lambda c: (c.move_to(64, 30), c.curve_to(58, 26, 50, 27, 44, 32), c.curve_to(38, 36, 30, 40, 24, 44), c.curve_to(22, 46, 23, 49, 26, 50), c.curve_to(32, 51, 38, 52, 44, 54), c.curve_to(46, 62, 52, 70, 54, 78), c.line_to(74, 78), c.curve_to(76, 60, 72, 40, 64, 30), c.close_path(), c.fill()))
    ear = draw(lambda c: (c.move_to(60, 30), c.curve_to(62, 20, 66, 12, 70, 10), c.curve_to(72, 18, 71, 26, 68, 34), c.close_path(), c.fill()))
    nose = draw(lambda c: (ellipse(c, 25, 45.6, 2.2, 1.6), c.fill()))
    collar = draw(lambda c: (c.move_to(46, 62), c.curve_to(54, 66, 66, 66, 74, 62), c.line_to(75, 67), c.curve_to(66, 71, 54, 71, 47, 67), c.close_path(), c.fill()))
    tag = draw(lambda c: (circle(c, 60, 71.5, 2.2), c.fill()))
    cv.put(shade(ear, 'wood', bevel=1.2, dome=0.4, tint=(0.8, 0.65, 0.5)))
    cv.put(shade(head, 'wood', bevel=2.6, dome=0.6, hammer=0.4, seed=171, tint=(1.0, 0.85, 0.7)))
    cv.put(shade(nose, 'ebony', bevel=0.8, dome=0.6))
    cv.light(draw(lambda c: (ellipse(c, 44, 37, 1.6, 1.1, -0.2), c.fill())), (255, 210, 120), 1.0)
    cv.put(shade(collar, 'crimson', bevel=0.8, tint=(0.8, 0.7, 0.7)))
    cv.put(shade(tag, 'gold', bevel=0.8, dome=0.8))
    return 'silver', orn_dots(30), None



@god('emblem_news')
def emblem_news(cv):
    """The Network's news (2.1.3): a mudcrab with the news, shouting it through a brass megaphone, rings of blue light
    glowing in the bell. A mudcrab's build: a broad, flat, rough grey shell, short pointed legs, and two great
    claws on thick jointed arms, each claw as long as the shell is wide, toothed inside. One is raised with its jaws
    wide; the other holds the megaphone. Read small: a grey crab, a big raised claw, a big gold megaphone."""
    def claw_curves(gap):
        """A claw's outline in its own frame (the wrist at 0, 0, pointing along +x, about 20 units long): the palm, and
        each finger as its outer and inner edge; the inner edges face the jaw."""
        upper_out = bez((10.5, -5.8), (14.5, -7.2 - gap), (19.0, -6.6 - gap), (21.5, -3.4 - gap), 24)
        upper_in = bez((21.5, -3.4 - gap), (19.5, -3.0 - gap * 0.8), (15.5, -2.2 - gap * 0.4), (11.0, -0.4), 24)
        lower_in = bez((10.5, 1.2), (14.5, 2.4 + gap * 0.9), (18.0, 3.2 + gap), (20.0, 3.4 + gap), 24)
        lower_out = bez((20.0, 3.4 + gap), (18.0, 6.6 + gap), (13.5, 6.4 + gap * 0.6), (10.5, 5.6), 24)
        return upper_out, upper_in, lower_in, lower_out

    def tooth_points(edge, into, t0=0.2, t1=0.8, n=5, size=1.0):
        """Small teeth standing on an inner edge (points along it), pointing into the jaw (into: +1 toward +y)."""
        out = []
        for i in range(n):
            t = t0 + (t1 - t0) * i / (n - 1)
            j = int(t * (len(edge) - 1))
            (x0, y0), (x1, y1) = edge[max(j - 1, 0)], edge[min(j + 1, len(edge) - 1)]
            tx, ty = x1 - x0, y1 - y0
            l = math.hypot(tx, ty) or 1.0
            tx, ty = tx / l, ty / l
            nxx, nyy = -ty, tx
            if nyy * into < 0: nxx, nyy = -nxx, -nyy
            px, py = edge[j]
            s_ = size * (0.75 + 0.25 * math.sin(i * 2.1))
            out.append([(px - tx * 0.55 * s_, py - ty * 0.55 * s_), (px + nxx * 1.05 * s_ + tx * 0.15 * s_, py + nyy * 1.05 * s_ + ty * 0.15 * s_),
                        (px + tx * 0.55 * s_, py + ty * 0.55 * s_)])
        return out

    def claw(c, x, y, ang, k, gap, part):
        """part 'front': the palm and the upper (fixed) finger; 'back': the lower (moving) finger; 'all': both. The
        teeth are part of the fingers, so they are lit as the claw is."""
        upper_out, upper_in, lower_in, lower_out = claw_curves(gap)
        c.save(); c.translate(x, y); c.rotate(ang); c.scale(k, k)
        if part in ('front', 'all'):
            c.move_to(0, -4.2)                                                 # the palm
            c.curve_to(4, -6.4, 9, -6.8, 11.5, -5.6)
            c.line_to(11.5, 5.4)
            c.curve_to(9, 6.6, 4, 6.2, 0, 4.0)
            c.curve_to(-1.2, 2, -1.2, -2, 0, -4.2); c.close_path(); c.fill()
            poly(c, upper_out + upper_in[1:]); c.fill()
            for tri in tooth_points(upper_in[::-1], +1): poly(c, tri); c.fill()
        if part in ('back', 'all'):
            poly(c, lower_in + lower_out[1:]); c.fill()
            for tri in tooth_points(lower_in, -1): poly(c, tri); c.fill()
        c.restore()

    # ---- the megaphone: big, from the crab's mouth out to the upper right, the bell wide open (no rings: the space is
    # the megaphone's)
    ux, uy = 0.927, -0.375                # out to the right and a little up, clear of the right eye
    nx, ny = 0.375, 0.927
    sx, sy = 48.8, 59.4                   # the mouthpiece, at the crab's mouth (the maxillipeds)
    L = 36.0
    P = lambda d, w: (sx + ux * d + nx * w, sy + uy * d + ny * w)
    bx, by = P(L, 0)
    def cone_path(c):
        c.move_to(*P(0, -2.0))
        c.curve_to(*P(L * 0.45, -3.2), *P(L * 0.78, -6.6), *P(L, -14.5))
        c.line_to(*P(L, 14.5))
        c.curve_to(*P(L * 0.78, 6.6), *P(L * 0.45, 3.2), *P(0, 2.0))
        c.close_path()
    cone = draw(lambda c: (cone_path(c), c.fill()))
    rim = draw(lambda c: (ellipse(c, bx, by, 3.6, 15.0, math.atan2(uy, ux)), c.fill()))
    mouth = draw(lambda c: (ellipse(c, bx + ux * 0.6, by + uy * 0.6, 2.5, 12.8, math.atan2(uy, ux)), c.fill()))
    piece = draw(lambda c: (ellipse(c, sx, sy, 1.8, 2.7, math.atan2(uy, ux)), c.fill()))
    bands = draw(lambda c: [(c.save(), c.translate(*P(d, 0)), c.rotate(math.atan2(uy, ux)), c.rectangle(-0.7, -w, 1.4, 2 * w), c.fill(), c.restore())
                            for d, w in ((5.0, 2.5), (23.0, 4.3))])

    # ---- the mudcrab
    cxs, cys = 47.0, 66.0
    # the carapace as a crab's is built, seen from the front and a little above: wider than long; the front margin with a
    # two-lobed rostrum in the middle, an eye socket either side (each eye on a short stalk in its socket, an outer
    # orbital tooth beyond it), then the front-side margins toothed with spines down to the widest point; the back
    # margin smooth. Under the front margin in the middle, the plated field of the mouthparts, in tiles.
    def shell_points():
        pts = []
        def side_margin(sd):   # from the outer orbital tooth down to the widest point, spines pointing out and forward
            o = (cxs + sd * 9.0, cys - 10.6)
            w = (cxs + sd * 19.5, cys + 1.5)
            ctl = (cxs + sd * 18.6, cys - 8.8)
            out = []
            n = 11
            for i in range(n + 1):
                t = i / n
                x = (1 - t) ** 2 * o[0] + 2 * (1 - t) * t * ctl[0] + t * t * w[0]
                y = (1 - t) ** 2 * o[1] + 2 * (1 - t) * t * ctl[1] + t * t * w[1]
                if i % 2 == 1 and 0.08 < t < 0.9:   # a spine: out from the margin, leaning forward
                    tx = 2 * (1 - t) * (ctl[0] - o[0]) + 2 * t * (w[0] - ctl[0])
                    ty = 2 * (1 - t) * (ctl[1] - o[1]) + 2 * t * (w[1] - ctl[1])
                    l = math.hypot(tx, ty) or 1.0
                    nx_, ny_ = ty / l * sd, -tx / l * sd
                    if nx_ * sd < 0: nx_, ny_ = -nx_, -ny_
                    x, y = x + nx_ * 1.9 - tx / l * 0.7, y + ny_ * 1.9 - ty / l * 0.7
                out.append((x, y))
            return out
        left = side_margin(-1)[::-1]            # from the widest point up to the left orbital tooth
        pts += left
        pts += [(cxs - 9.4, cys - 11.8),        # the outer orbital tooth
                (cxs - 7.6, cys - 9.8), (cxs - 6.0, cys - 9.3), (cxs - 4.4, cys - 9.8),   # the left eye socket
                (cxs - 3.2, cys - 11.2), (cxs - 1.7, cys - 12.5), (cxs - 0.5, cys - 11.9),   # the rostrum's two lobes
                (cxs, cys - 11.2), (cxs + 0.5, cys - 11.9), (cxs + 1.7, cys - 12.5), (cxs + 3.2, cys - 11.2),
                (cxs + 4.4, cys - 9.8), (cxs + 6.0, cys - 9.3), (cxs + 7.6, cys - 9.8),   # the right eye socket
                (cxs + 9.4, cys - 11.8)]
        pts += side_margin(1)                   # down the right front-side margin
        pts += bez((cxs + 19.5, cys + 1.5), (cxs + 19.0, cys + 7.0), (cxs + 9.0, cys + 10.8), (cxs, cys + 10.8), 16)[1:]
        pts += bez((cxs, cys + 10.8), (cxs - 9.0, cys + 10.8), (cxs - 19.0, cys + 7.0), (cxs - 19.5, cys + 1.5), 16)[1:-1]
        return pts
    shell = draw(lambda c: (poly(c, shell_points()), c.fill()))
    ridges = draw(lambda c: (c.move_to(cxs - 17, cys + 3.5), c.curve_to(cxs - 8, cys + 7.5, cxs + 8, cys + 7.5, cxs + 17, cys + 3.5), stroke(c, 0.7),   # the lower margin
                             c.move_to(cxs - 4.6, cys - 2.2), c.curve_to(cxs - 3.0, cys - 1.0, cxs - 2.6, cys + 0.2, cxs - 2.8, cys + 1.6), stroke(c, 0.35),   # the faint H-shaped grooves
                             c.move_to(cxs + 4.6, cys - 2.2), c.curve_to(cxs + 3.0, cys - 1.0, cxs + 2.6, cys + 0.2, cxs + 2.8, cys + 1.6), stroke(c, 0.35))) * shell
    bumps = draw(lambda c: [(circle(c, x, y, r), c.fill()) for x, y, r in (
        (cxs - 10, cys - 5.5, 1.1), (cxs + 10, cys - 5.5, 1.1), (cxs - 14, cys - 1.0, 0.9), (cxs + 14, cys - 1.0, 0.9),
        (cxs - 6.5, cys - 1.5, 0.8), (cxs + 6.5, cys - 1.5, 0.8), (cxs - 12, cys + 3.6, 0.8), (cxs + 12, cys + 3.6, 0.8))]) * shell
    # under the front margin, between the claws: the mouth's cover, as a crab's third maxillipeds are built: two plates
    # meeting down the middle and parting a little at the bottom, each in two segments (an upper one with a rounded lobe
    # at its outer corner, a long lower one with a groove down it), the seam between them slanting, a few tubercles, and
    # the small folded palp segments at the top by the midline. The body's own rough grey; only the recess round the
    # plates is dark.
    def plate_paths(c, sd):
        c.move_to(cxs + sd * 0.4, cys - 8.3)                                    # the upper segment
        c.curve_to(cxs + sd * 2.2, cys - 8.7, cxs + sd * 4.2, cys - 8.9, cxs + sd * 5.4, cys - 8.5)
        c.curve_to(cxs + sd * 6.9, cys - 8.0, cxs + sd * 7.1, cys - 6.0, cxs + sd * 6.2, cys - 4.8)   # its outer lobe
        c.curve_to(cxs + sd * 4.6, cys - 4.0, cxs + sd * 2.4, cys - 3.6, cxs + sd * 0.4, cys - 3.4)   # the slanting seam
        c.close_path()
        c.move_to(cxs + sd * 0.4, cys - 2.8)                                    # the lower segment
        c.curve_to(cxs + sd * 2.4, cys - 3.0, cxs + sd * 4.4, cys - 3.4, cxs + sd * 6.0, cys - 4.1)
        c.curve_to(cxs + sd * 6.8, cys - 1.6, cxs + sd * 6.0, cys + 2.2, cxs + sd * 4.4, cys + 4.2)
        c.curve_to(cxs + sd * 3.4, cys + 5.6, cxs + sd * 2.4, cys + 6.4, cxs + sd * 1.4, cys + 6.2)
        c.curve_to(cxs + sd * 0.9, cys + 4.0, cxs + sd * 0.4, cys + 0.6, cxs + sd * 0.4, cys - 2.8)   # parting from the other at the bottom
        c.close_path()
    plates = draw(lambda c: [(plate_paths(c, sd), c.fill()) for sd in (-1, 1)])
    recess = draw(lambda c: [(plate_paths(c, sd), c.fill(), plate_paths(c, sd), stroke(c, 0.7)) for sd in (-1, 1)])
    palps = draw(lambda c: [(ellipse(c, cxs + sd * x, cys + y, 0.62, 1.0, sd * r), c.fill()) for sd in (-1, 1) for x, y, r in ((0.95, -8.6, 0.2), (1.25, -7.4, 0.3), (1.45, -6.2, 0.35))])
    tubercles = draw(lambda c: [(circle(c, cxs + sd * x, cys + y, r_), c.fill()) for sd in (-1, 1)
                                for x, y, r_ in ((3.3, -6.6, 0.45), (4.9, -6.4, 0.4), (3.9, -1.4, 0.45), (4.4, 1.2, 0.4), (3.1, 3.4, 0.36))]) * plates
    grooves_f = draw(lambda c: [(c.move_to(cxs + sd * 2.1, cys - 2.3), c.curve_to(cxs + sd * 2.4, cys + 0.4, cxs + sd * 2.2, cys + 2.8, cxs + sd * 1.9, cys + 5.0), stroke(c, 0.4))
                               for sd in (-1, 1)]) * plates
    # the legs: four a side, all the same length (a long upper segment to the knee, a shorter one to the ankle, a pointed
    # foot), fanned at different angles as a crab's walking legs are: the front pair out and a little down, each pair
    # behind it raised further, the lower segments always reaching down to the ground. Each leg is its own layer,
    # painted back to front, so a nearer leg covers and shadows the one behind it.
    L1, L2, L3 = 10.0, 6.0, 4.2
    LEG = {0: ((13.0, 4.0), 12.0, 72.0, 88.0), 1: ((14.6, 2.6), -8.0, 62.0, 80.0),
           2: ((15.8, 1.0), -28.0, 50.0, 68.0), 3: ((16.6, -0.6), -48.0, 38.0, 56.0)}   # base, then the three segments' angles
    def leg_at(side, k):
        (bx_, by_), th, ph, ps = LEG[k]
        r = math.radians
        base = (cxs + side * bx_, cys + by_)
        knee = (base[0] + side * L1 * math.cos(r(th)), base[1] + L1 * math.sin(r(th)))
        ankle = (knee[0] + side * L2 * math.cos(r(ph)), knee[1] + L2 * math.sin(r(ph)))
        foot = (ankle[0] + side * L3 * math.cos(r(ps)), ankle[1] + L3 * math.sin(r(ps)))
        return base, knee, ankle, foot
    def one_leg(side, k):
        base, knee, ankle, foot = leg_at(side, k)
        lerp = lambda p, q, t, lift=0.0: (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t - lift)
        up = bez(base, lerp(base, knee, 0.33, 0.8), lerp(base, knee, 0.67, 0.8), knee, 16)   # the upper segment arched a little
        low = bez(knee, lerp(knee, ankle, 0.33), lerp(knee, ankle, 0.67), ankle, 10)
        tip = bez(ankle, lerp(ankle, foot, 0.33), lerp(ankle, foot, 0.67), foot, 10)
        return draw(lambda c: (tapered(c, up, 3.7, 3.0), c.fill(), circle(c, *knee, 1.65), c.fill(),
                               tapered(c, low, 2.8, 2.2), c.fill(), circle(c, *ankle, 1.15), c.fill(),
                               tapered(c, tip, 2.0, 0.25), c.fill()))
    def leg_joints(side, k):   # the dark seams across the leg at its joints
        base, knee, ankle, foot = leg_at(side, k)
        def seam(c, p, q, w):
            dx, dy = q[0] - p[0], q[1] - p[1]
            l = math.hypot(dx, dy) or 1.0
            nx_, ny_ = -dy / l, dx / l
            c.move_to(p[0] + nx_ * w, p[1] + ny_ * w); c.line_to(p[0] - nx_ * w, p[1] - ny_ * w); stroke(c, 0.45)
        return draw(lambda c: (seam(c, knee, ankle, 1.5), seam(c, ankle, foot, 1.1)))
    E1, E2 = (cxs - 6.0, cys - 11.4), (cxs + 6.0, cys - 11.4)   # each in its socket on a short stalk
    stalks = draw(lambda c: (tapered(c, [(cxs - 6.0, cys - 9.6), (cxs - 6.0, cys - 10.6), E1], 1.5, 1.2), c.fill(),
                             tapered(c, [(cxs + 6.0, cys - 9.6), (cxs + 6.0, cys - 10.6), E2], 1.5, 1.2), c.fill()))
    eyes = draw(lambda c: (circle(c, *E1, 1.4), c.fill(), circle(c, *E2, 1.4), c.fill()))
    feelers = draw(lambda c: (c.move_to(cxs - 2.6, cys - 11.4), c.curve_to(cxs - 4, cys - 18, cxs - 8, cys - 23, cxs - 12, cys - 26), stroke(c, 0.35),
                              c.move_to(cxs + 2.6, cys - 11.4), c.curve_to(cxs + 3, cys - 17, cxs + 1, cys - 22, cxs - 2, cys - 26), stroke(c, 0.35),
                              c.move_to(cxs - 1.0, cys - 12.0), c.curve_to(cxs - 1.4, cys - 13.6, cxs - 2.0, cys - 14.4, cxs - 2.6, cys - 14.8), stroke(c, 0.5),   # the short antennules
                              c.move_to(cxs + 1.0, cys - 12.0), c.curve_to(cxs + 1.4, cys - 13.6, cxs + 2.0, cys - 14.4, cxs + 2.6, cys - 14.8), stroke(c, 0.5)))
    # the arms (2.1.3): each segment a hard shell, swelling a little in its middle and flaring at its far end, where the
    # next segment comes out from inside it (that flare painted over the next one's root, which it shadows); a seam
    # rings the flare. No ball joints.
    def limb_pts(p, q, w0, w1, bow):
        dx, dy = q[0] - p[0], q[1] - p[1]
        l = math.hypot(dx, dy) or 1.0
        tx, ty = dx / l, dy / l
        nx_, ny_ = -ty, tx
        left, right = [], []
        n = 24
        for i in range(n + 1):
            t = i / n
            cx_ = p[0] + dx * t + nx_ * bow * math.sin(math.pi * t)
            cy_ = p[1] + dy * t + ny_ * bow * math.sin(math.pi * t)
            w = (w0 + (w1 - w0) * t) * (1 + 0.10 * math.sin(math.pi * t)) * (1 + (0.26 * (t - 0.8) / 0.2 if t > 0.8 else 0.0))
            left.append((cx_ + nx_ * w / 2, cy_ + ny_ * w / 2))
            right.append((cx_ - nx_ * w / 2, cy_ - ny_ * w / 2))
        we = w1 * 1.26 / 2   # the far end: a rounded rim
        cap = [(q[0] + tx * we * 0.55 * math.sin(a_) + nx_ * we * math.cos(a_), q[1] + ty * we * 0.55 * math.sin(a_) + ny_ * we * math.cos(a_))
               for a_ in (i * math.pi / 10 for i in range(11))]
        return left + cap + right[::-1]
    def limb(p, q, w0, w1, bow=0.0):
        return draw(lambda c: (poly(c, limb_pts(p, q, w0, w1, bow)), c.fill(), circle(c, *p, w0 / 2), c.fill()))
    def limb_seam(p, q, w1):
        dx, dy = q[0] - p[0], q[1] - p[1]
        l = math.hypot(dx, dy) or 1.0
        tx, ty = dx / l, dy / l
        nx_, ny_ = -ty, tx
        mx, my = p[0] + dx * 0.8, p[1] + dy * 0.8
        h = w1 * 0.56
        return draw(lambda c: (c.move_to(mx + nx_ * h, my + ny_ * h), c.curve_to(mx + nx_ * h * 0.4 + tx * 0.6, my + ny_ * h * 0.4 + ty * 0.6,
                                                                             mx - nx_ * h * 0.4 + tx * 0.6, my - ny_ * h * 0.4 + ty * 0.6, mx - nx_ * h, my - ny_ * h), stroke(c, 0.45)))
    # the raised claw (left): the arm in two segments, the claw high, its jaws wide open
    sh_l, el_l, wr_l = (cxs - 13.0, cys - 4.0), (cxs - 23.0, cys - 12.5), (cxs - 20.5, cys - 25.5)
    merus_l = limb(sh_l, el_l, 5.8, 5.0, 0.8)
    carpus_l = limb(el_l, wr_l, 4.6, 4.3, -0.5)
    seams_l = add(limb_seam(sh_l, el_l, 5.0) * merus_l, limb_seam(el_l, wr_l, 4.3) * carpus_l)
    wl = (cxs - 20.0, cys - 26.0, -1.3, 1.22, 3.0)        # wrist x, y, angle, size (about 26 units: the shell's width), gap
    claw_l = draw(lambda c: claw(c, *wl, 'all'))
    # the claw on the megaphone (right): the arm out to the side and up, the claw closed round the cone below its middle
    # the claw holding the megaphone through: square across the tube, the tube through its jaw (the jaw opens about the
    # tube's width there), the palm and the upper finger in front of it, the lower finger behind
    k_r = 1.1
    ax, ay = -nx, -ny                                     # the claw points up and left, across the tube
    bxx, byy = -ay, ax
    cgx, cgy = P(20.0, 0)                                # well out along the tube, clear of the right eye
    wr_x, wr_y = cgx - k_r * (15.0 * ax + 0.38 * bxx), cgy - k_r * (15.0 * ay + 0.38 * byy)
    wr = (wr_x, wr_y, math.atan2(ay, ax), k_r, 3.2)
    sh_r, el_r, wr_rr = (cxs + 13.0, cys - 4.0), (cxs + 21.5, cys - 2.5), (wr_x + 0.3, wr_y + 0.6)
    merus_r = limb(sh_r, el_r, 5.6, 4.9, -0.6)
    carpus_r = limb(el_r, wr_rr, 4.5, 4.2, 0.4)
    seams_r = add(limb_seam(sh_r, el_r, 4.9) * merus_r, limb_seam(el_r, wr_rr, 4.2) * carpus_r)
    claw_rf = draw(lambda c: claw(c, *wr, 'front'))
    claw_rb = draw(lambda c: claw(c, *wr, 'back'))
    # ---- paint, back to front
    stone = dict(bevel=1.5, dome=0.5, hammer=0.9, tint=(0.80, 0.84, 0.88))
    for k in (3, 2, 1, 0):                 # back to front, both sides
        for side in (-1, 1):
            leg = one_leg(side, k)
            depth = 1.0 - 0.06 * k             # the further legs a little darker
            cv.put(shade(leg, 'steel', seed=191 + k * 2 + (side > 0), bevel=1.8, dome=0.8, hammer=1.0,
                         tint=(0.86 * depth, 0.89 * depth, 0.93 * depth)), sh_strength=0.8)
            cv.put(shade(leg_joints(side, k) * leg, 'steel', bevel=0.2, tint=(0.30, 0.32, 0.36)), shadow=False)
    cv.put(shade(feelers, 'steel', bevel=0.2, tint=(0.6, 0.62, 0.66)), shadow=False)
    cv.put(shade(claw_l, 'steel', seed=193, bevel=2.2, dome=0.8, hammer=0.9, tint=(0.84, 0.87, 0.9)), sh_strength=0.7)
    cv.put(shade(carpus_l, 'steel', seed=192, **stone), sh_strength=0.75)   # its flare over the claw's root
    cv.put(shade(merus_l, 'steel', seed=190, **stone), sh_strength=0.75)    # its flare over the carpus's root
    cv.put(shade(seams_l, 'steel', bevel=0.2, tint=(0.30, 0.32, 0.36)), shadow=False)
    cv.put(shade(shell, 'steel', seed=194, bevel=2.6, dome=0.8, hammer=1.0, tint=(0.80, 0.84, 0.88)), sh_strength=0.75)
    cv.put(shade(bumps, 'steel', bevel=0.7, dome=0.9, tint=(0.92, 0.94, 0.96)), shadow=False)
    cv.put(shade(ridges, 'steel', bevel=0.3, tint=(0.36, 0.38, 0.42)), shadow=False)
    cv.put(shade(recess, 'steel', bevel=0.5, tint=(0.46, 0.48, 0.52)), shadow=False)                          # the recess round the plates
    cv.put(shade(plates, 'steel', seed=199, bevel=1.2, dome=0.45, hammer=1.0, tint=(0.82, 0.86, 0.90)), sh_strength=0.5)   # the body's grey
    cv.put(shade(grooves_f, 'steel', bevel=0.2, tint=(0.40, 0.42, 0.46)), shadow=False)
    cv.put(shade(tubercles, 'steel', bevel=0.4, dome=0.9, tint=(0.92, 0.94, 0.96)), shadow=False)
    cv.put(shade(palps, 'steel', seed=198, bevel=0.5, dome=0.6, hammer=0.6, tint=(0.78, 0.81, 0.85)), sh_strength=0.4)
    cv.put(shade(stalks, 'steel', bevel=0.6, dome=0.5, tint=(0.7, 0.72, 0.76)), sh_strength=0.4)
    cv.put(shade(eyes, 'ebony', bevel=0.6, dome=0.9))
    cv.light(draw(lambda c: (circle(c, E1[0] - 0.45, E1[1] - 0.5, 0.45), c.fill(), circle(c, E2[0] - 0.45, E2[1] - 0.5, 0.45), c.fill())), (255, 255, 255), 1.0)
    cv.put(shade(carpus_r, 'steel', seed=195, **stone), sh_strength=0.75)
    cv.put(shade(merus_r, 'steel', seed=189, **stone), sh_strength=0.75)
    cv.put(shade(seams_r, 'steel', bevel=0.2, tint=(0.30, 0.32, 0.36)), shadow=False)
    cv.put(shade(claw_rb, 'steel', seed=197, bevel=2.0, dome=0.8, hammer=0.9, tint=(0.76, 0.79, 0.83)), sh_strength=0.6)   # behind the tube
    body = cone
    cv.glow(body, (255, 200, 110), 4, 0.45)
    cv.put(shade(body, 'gold', bevel=1.6, dome=0.5, hammer=0.2, seed=183), sh_strength=0.7)
    cv.put(shade(rim, 'gold', bevel=1.1, dome=0.4, tint=(1.08, 1.05, 1.0)), sh_strength=0.5)
    cv.put(shade(mouth, 'bronze', bevel=1.4, dome=0.1, tint=(0.38, 0.34, 0.32)), shadow=False)
    cv.light(draw(lambda c: (ellipse(c, bx + ux * 0.8, by + uy * 0.8, 1.4, 8.6, math.atan2(uy, ux)), c.fill())), (150, 235, 255), 1.0)
    cv.put(shade(bands, 'bronze', bevel=0.5, dome=0.4), sh_strength=0.4)
    cv.put(shade(piece, 'bronze', bevel=0.8, dome=0.6))
    cv.put(shade(claw_rf, 'steel', seed=196, bevel=2.2, dome=0.8, hammer=0.9, tint=(0.84, 0.87, 0.9)), sh_strength=0.7)   # in front of it
    return 'gold', orn_ticks(60, 5), None


GROUND = {
    'akatosh': dict(inner=(170, 104, 38), outer=(34, 14, 4), cloud=(255, 196, 110), motes=('ember', (255, 190, 90), 40), brush=30),
    'arkay': dict(inner=(70, 80, 70), outer=(14, 16, 18), cloud=(170, 190, 160), motes=('star', (230, 236, 220), 30)),
    'dibella': dict(inner=(170, 90, 120), outer=(40, 14, 30), cloud=(255, 190, 210), motes=('star', (255, 220, 230), 40)),
    'julianos': dict(inner=(44, 70, 130), outer=(8, 12, 30), cloud=(130, 170, 255), motes=('star', (210, 225, 255), 50)),
    'kynareth': dict(inner=(90, 140, 190), outer=(16, 30, 54), cloud=(220, 240, 255), cloudAmt=0.65, motes=('star', (240, 248, 255), 20), brush=10),
    'mara': dict(inner=(160, 70, 80), outer=(40, 12, 18), cloud=(255, 170, 170), motes=('star', (255, 220, 210), 30)),
    'stendarr': dict(inner=(120, 120, 130), outer=(22, 24, 34), cloud=(240, 236, 220), motes=('star', (255, 250, 230), 24)),
    'talos': dict(inner=(130, 30, 30), outer=(28, 6, 8), cloud=(255, 160, 100), motes=('ember', (255, 200, 120), 26)),
    'zenithar': dict(inner=(120, 78, 40), outer=(26, 14, 8), cloud=(255, 190, 120), motes=('ember', (255, 190, 90), 30)),
    'azura': dict(inner=(84, 58, 130), outer=(16, 10, 36), cloud=(210, 160, 255), band=((255, 150, 120), 82, 10), motes=('star', (255, 240, 255), 70)),
    'boethiah': dict(inner=(56, 24, 74), outer=(8, 4, 12), cloud=(140, 70, 190), motes=('spore', (170, 100, 240), 18)),
    'clavicus_vile': dict(inner=(120, 60, 24), outer=(24, 10, 6), cloud=(255, 160, 70), motes=('ember', (255, 170, 80), 24)),
    'hermaeus_mora': dict(inner=(26, 56, 36), outer=(3, 9, 6), cloud=(80, 160, 90), cloudAmt=0.6, motes=('spore', (120, 255, 140), 30)),
    'hircine': dict(inner=(50, 60, 34), outer=(8, 10, 6), cloud=(120, 40, 30), motes=('ember', (255, 80, 50), 14), brush=60),
    'jyggalag': dict(inner=(110, 114, 126), outer=(20, 22, 28), cloud=(220, 226, 240), cloudAmt=0.2, motes=('star', (240, 244, 255), 16), brush=0),
    'malacath': dict(inner=(60, 40, 30), outer=(12, 8, 6), cloud=(140, 60, 30), motes=('ember', (255, 120, 40), 50)),
    'mehrunes_dagon': dict(inner=(120, 30, 10), outer=(24, 4, 2), cloud=(255, 100, 30), cloudAmt=0.6, motes=('ember', (255, 150, 60), 60)),
    'mephala': dict(inner=(70, 10, 22), outer=(8, 2, 4), cloud=(150, 20, 50), motes=None),
    'meridia': dict(inner=(200, 160, 90), outer=(40, 26, 10), cloud=(255, 240, 200), cloudAmt=0.5, motes=('star', (255, 250, 220), 40)),
    'molag_bal': dict(inner=(30, 50, 34), outer=(4, 8, 5), cloud=(70, 140, 80), motes=('spore', (90, 220, 110), 16)),
    'namira': dict(inner=(56, 40, 54), outer=(10, 6, 10), cloud=(110, 80, 110), motes=('spore', (180, 120, 200), 24)),
    'nocturnal': dict(inner=(28, 34, 74), outer=(4, 5, 14), cloud=(90, 110, 200), motes=('star', (200, 215, 255), 80)),
    'peryite': dict(inner=(60, 80, 30), outer=(8, 12, 4), cloud=(170, 220, 80), cloudAmt=0.55, motes=('spore', (190, 255, 90), 40)),
    'sanguine': dict(inner=(120, 20, 40), outer=(24, 2, 8), cloud=(255, 90, 120), motes=('star', (255, 200, 210), 30)),
    'sheogorath': dict(inner=(90, 60, 90), outer=(14, 8, 16), cloud=(220, 180, 255), split=((150, 110, 30), (60, 30, 90)), motes=('star', (255, 230, 255), 40)),
    'vaermina': dict(inner=(50, 30, 80), outer=(8, 4, 16), cloud=(150, 90, 220), cloudAmt=0.6, motes=('spore', (180, 130, 255), 24)),
    'emblem_dragon': dict(inner=(90, 50, 30), outer=(16, 8, 4), cloud=(220, 120, 60), motes=('ember', (255, 160, 70), 30)),
    'emblem_hound': dict(inner=(70, 70, 64), outer=(14, 14, 12), cloud=(180, 170, 150), motes=None),
    'emblem_news': dict(inner=(28, 70, 96), outer=(4, 10, 18), cloud=(90, 190, 240), cloudAmt=0.5, motes=('star', (170, 230, 255), 46), brush=15),
}


def paint(slug, seed):
    g = dict(GROUND[slug])
    if g.get('motes') is None: g.pop('motes', None)
    cv = Canvas(g, seed)
    ring_mat, orn, ring_glow = GODS[slug](cv)
    name = slug if slug.startswith('emblem_') else 'divine_' + slug
    return cv.save(OUT / f'{name}.png', ring_mat, orn, ring_glow)


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    sheet = sys.argv[sys.argv.index('--sheet') + 1] if '--sheet' in sys.argv else None
    if sheet in args: args.remove(sheet)
    OUT.mkdir(parents=True, exist_ok=True)
    done = []
    for i, slug in enumerate(GODS):
        if args and slug not in args: continue
        img = paint(slug, 1000 + i * 17)
        done.append((slug, img)); print('painted', slug)
    if sheet and done:
        cols = 6; size = 256
        rows = (len(done) + cols - 1) // cols
        board = np.full((rows * (size + 30), cols * size, 3), 24, np.uint8)
        for k, (slug, img) in enumerate(done):
            r, c = divmod(k, cols)
            small = cv2.resize(img, (size, size), interpolation=cv2.INTER_AREA).astype(np.float32)
            a = small[..., 3:4] / 255
            tile = (small[..., :3] * a + 24 * (1 - a)).astype(np.uint8)
            board[r * (size + 30):r * (size + 30) + size, c * size:(c + 1) * size] = tile
            cv2.putText(board, slug, (c * size + 6, r * (size + 30) + size + 20), cv2.FONT_HERSHEY_SIMPLEX, 0.5, (220, 220, 220), 1, cv2.LINE_AA)
        cv2.imwrite(sheet, cv2.cvtColor(board, cv2.COLOR_RGB2BGR))
        print('sheet', sheet)
