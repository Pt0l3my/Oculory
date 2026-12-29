"""The mudcrab's moods (2.2.1): Oculory's own little character, one drawing for each :crab...: code, built from the same
parts (shell, eyes on stalks, claws, legs) with another face and gesture each. Filled shapes only, so make_emoji.py can
turn them into SVGs for the pages and into glyphs for the device screens. The box is 16 by 16.
"""
import math

SHELL, DARK, LIGHT, EDGE, INK, WHITE = "#cf6f3d", "#a04f28", "#e9955c", "#5a2814", "#1c1210", "#fff8ee"
RED = {SHELL: "#d8402c", DARK: "#9c2418", LIGHT: "#f0705a"}
PALE = {SHELL: "#a98f7c", DARK: "#7d6757", LIGHT: "#c6ae9b"}


def poly(pts): return "M" + "L".join(f"{x:.2f} {y:.2f}" for x, y in pts) + "Z"
def ell(x, y, rx, ry=None, n=18, turn=0):
    ry = ry or rx
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    p = [(rx * math.cos(2 * math.pi * k / n), ry * math.sin(2 * math.pi * k / n)) for k in range(n)]
    return poly([(x + a * c - b * s, y + a * s + b * c) for a, b in p])
def curve(p0, p1, p2, n=9): return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0], (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1]) for t in (k / (n - 1) for k in range(n))]
def band(pts, w):   # a line as a shape
    a, b = [], []
    for i, (x, y) in enumerate(pts):
        x0, y0 = pts[max(0, i - 1)]; x1, y1 = pts[min(len(pts) - 1, i + 1)]
        d = math.hypot(x1 - x0, y1 - y0) or 1
        nx, ny = -(y1 - y0) / d * w / 2, (x1 - x0) / d * w / 2
        a.append((x + nx, y + ny)); b.append((x - nx, y - ny))
    return poly(a + b[::-1])
def line(x0, y0, x1, y1, w): return band([(x0, y0), (x1, y1)], w)
def bow(x0, x1, y, dip, w): return band(curve((x0, y), ((x0 + x1) / 2, y + dip * 2), (x1, y)), w)
def heart(x, y, r): return poly([(x + r * .0625 * 16 * math.sin(t) ** 3, y - r * .0625 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t))) for t in (2 * math.pi * k / 24 for k in range(24))])


def claw(x, y, turn, size=1.0, flip=False):
    """An open pincer at (x, y), pointing up at turn 0: the big part, the thumb, and the gap between them."""
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn)); m = -1 if flip else 1
    at = lambda p: [(x + (a * m * c - b * s) * size, y + (a * m * s + b * c) * size) for a, b in p]
    big = curve((-.7, 1.1), (-2.2, -.9), (-.3, -2.5)) + curve((-.3, -2.5), (-.5, -1.1), (.25, -.35)) + curve((.25, -.35), (1.3, -.9), (1.25, -2.0)) + curve((1.25, -2.0), (2.2, .1), (.7, 1.1))
    c0 = [(a * 1.22, b * 1.17) for a, b in big]
    return [(EDGE, poly(at(c0))), (SHELL, poly(at(big))), (LIGHT, poly(at(curve((-.75, .3), (-1.4, -.9), (-.6, -1.7)) + curve((-.6, -1.7), (-.9, -.8), (-.35, .2)))))]


def crab(eyes, mouth, claws="rest", tint=None, extra_back=(), extra=(), brow=None, legs=True):
    s = list(extra_back)
    if legs:
        for m in (-1, 1):
            for x, y, dx in ((3.6, 12.2, 2.4), (2.6, 13.1, 1.5), (1.4, 13.6, .6)): s.append((EDGE, line(8 + m * x, y - .6, 8 + m * (x + dx), y + 1.9, .85)))
    eye_y = 4.3
    for m in (-1, 1): s.append((EDGE, line(8 + m * 2.3, 7.6, 8 + m * 2.5, 4.6, 1.35)))
    for m in (-1, 1): s.append((SHELL, line(8 + m * 2.3, 7.8, 8 + m * 2.5, 4.6, .7)))
    s += [(EDGE, ell(8, 10.1, 5.9, 4.25)), (SHELL, ell(8, 10.0, 5.4, 3.75)), (DARK, poly(curve((3.0, 11.4), (8, 15.6), (13.0, 11.4)) + curve((13.0, 11.4), (8, 13.6), (3.0, 11.4)))),
          (LIGHT, ell(5.6, 7.9, 1.0, .5, turn=-24)), (LIGHT, ell(8.2, 7.1, .55, .28)), (LIGHT, ell(10.6, 7.8, .5, .27, turn=22))]
    for m in (-1, 1):
        x = 8 + m * 2.5
        if eyes in ("shut", "laugh", "sleep"):
            s += [(EDGE, ell(x, eye_y, 1.75)), (SHELL, ell(x, eye_y, 1.35))]
            s.append((INK, bow(x - 1.0, x + 1.0, eye_y + (.35 if eyes != "sleep" else -.1), -.55 if eyes != "sleep" else .5, .5)))
            continue
        s += [(EDGE, ell(x, eye_y, 1.95)), (WHITE, ell(x, eye_y, 1.55))]
        if eyes == "open": s += [(INK, ell(x + .1, eye_y + .1, .85)), (WHITE, ell(x + .4, eye_y - .25, .28))]
        elif eyes == "wide": s.append((INK, ell(x, eye_y, .42)))
        elif eyes == "sad": s += [(INK, ell(x, eye_y + .35, .85)), (WHITE, ell(x + .3, eye_y, .3)), ("#8fd0f0", ell(x - .5, eye_y + 1.0, .5, .3))]
        elif eyes == "side": s.append((INK, ell(x + .65, eye_y + .15, .75)))
        elif eyes == "up": s.append((INK, ell(x + .3, eye_y - .6, .75)))
        elif eyes == "mad": s += [(INK, ell(x - m * .3, eye_y + .3, .6))]
        elif eyes == "heart": s.append(("#e23a55", heart(x, eye_y + .1, 1.45)))
        elif eyes == "gold": s += [("#c98a1c", ell(x, eye_y, 1.35)), ("#ffd75e", ell(x, eye_y, 1.05)), ("#c98a1c", line(x, eye_y - .6, x, eye_y + .6, .4))]
        elif eyes == "cross": s += [(INK, line(x - .8, eye_y - .8, x + .8, eye_y + .8, .5)), (INK, line(x - .8, eye_y + .8, x + .8, eye_y - .8, .5))]
    if brow == "mad": s += [(EDGE, line(3.5, 1.9, 7.0, 3.7, .9)), (EDGE, line(12.5, 1.9, 9.0, 3.7, .9))]
    if brow == "sad": s += [(EDGE, line(3.7, 2.9, 6.6, 1.5, .6)), (EDGE, line(12.3, 2.9, 9.4, 1.5, .6))]
    if brow == "one": s += [(EDGE, bow(8.8, 12.4, 1.7, -.7, .7)), (EDGE, line(3.6, 3.0, 7.3, 3.3, .8))]
    y = 10.4
    if mouth == "smile": s.append((INK, bow(6.2, 9.8, y, .75, .55)))
    elif mouth == "grin": s += [(INK, poly([(5.7, y - .5), (10.3, y - .5)] + curve((10.3, y - .5), (8, y + 4.2), (5.7, y - .5)))), ("#e0566a", ell(8, y + 1.15, 1.2, .55)), (WHITE, poly([(6.1, y - .5), (9.9, y - .5), (9.6, y + .1), (6.4, y + .1)]))]
    elif mouth == "frown": s.append((INK, bow(6.3, 9.7, y + 1.0, -.75, .55)))
    elif mouth == "wail": s += [(INK, poly([(6.0, y + 1.7), (10.0, y + 1.7)] + curve((10.0, y + 1.7), (8, y - 2.4), (6.0, y + 1.7)))), ("#e0566a", ell(8, y + 1.3, 1.0, .4))]
    elif mouth == "teeth": s += [(INK, poly([(5.5, y - .5), (10.5, y - .5), (10.2, y + 1.5), (5.8, y + 1.5)])), (WHITE, poly([(5.9, y - .15), (10.1, y - .15), (9.9, y + 1.15), (6.1, y + 1.15)]))] + [(INK, line(x, y - .2, x, y + 1.2, .22)) for x in (6.9, 8.0, 9.1)] + [(INK, line(6, y + .5, 10, y + .5, .2))]
    elif mouth == "smirk": s.append((INK, band(curve((6.2, y + .5), (8.8, y + 1.5), (10.4, y - .5)), .55)))
    elif mouth == "o": s.append((INK, ell(8, y + .6, .85, 1.15)))
    elif mouth == "flat": s.append((INK, line(6.4, y + .5, 9.6, y + .3, .5)))
    elif mouth == "wavy": s.append((INK, band([(5.9 + k * .35, y + .5 + (.35 if k % 4 in (1, 2) else -.25)) for k in range(13)], .5)))
    s += list(extra)
    pose = {"rest": [(1.9, 9.0, -28, .8, False), (14.1, 9.0, 28, .8, True)], "up": [(1.9, 5.8, -14, .92, False), (14.1, 5.8, 14, .92, True)],
            "fists": [(2.0, 6.0, 16, 1.0, False), (14.0, 6.0, -16, 1.0, True)], "one": [(1.9, 9.2, -28, .8, False), (13.8, 4.6, 6, 1.12, True)],
            "clap": [(6.6, 14.2, 34, .85, False), (9.4, 14.2, -34, .85, True)], "think": [(1.9, 9.2, -28, .8, False), (10.3, 13.1, -30, .95, True)],
            "face": [(3.6, 8.6, 30, .85, False), (12.4, 8.6, -30, .85, True)], "cross": [(11.7, 8.7, 32, .82, True), (4.3, 8.7, -32, .82, False)], "none": []}[claws]
    arms = {"up": ((3.4, 9.0, 1.9, 6.6), (12.6, 9.0, 14.1, 6.6)), "fists": ((3.4, 9.0, 2.0, 7.0), (12.6, 9.0, 14.0, 7.0)), "one": ((12.6, 9.2, 13.8, 6.0),)}.get(claws, ())
    for x0, y0, x1, y1 in arms: s.append((EDGE, line(x0, y0, x1, y1, 1.0)))
    if claws == "cross":
        for m in (-1, 1): s += [(EDGE, line(8 - m * 3.6, 14.2, 8 + m * 3.3, 9.3, 1.9)), (SHELL, line(8 - m * 3.5, 14.1, 8 + m * 3.3, 9.3, 1.1))]
    for a in pose: s += claw(*a)
    return [((tint or {}).get(c, c), p) for c, p in s]


TEAR = "#7cc8f2"
def drop(x, y, r): return poly(curve((x, y - 1.9 * r), (x + 1.5 * r, y), (x, y + r)) + curve((x, y + r), (x - 1.5 * r, y), (x, y - 1.9 * r)))
def zed(x, y, r): return [("#bfe6ff", line(x - r, y - r, x + r, y - r, r * .5)), ("#bfe6ff", line(x + r, y - r, x - r, y + r, r * .5)), ("#bfe6ff", line(x - r, y + r, x + r, y + r, r * .5))]
STREAM = [(TEAR, poly([(4.4, 5.4), (5.7, 5.8), (5.3, 9.5), (4.9, 12.6), (3.5, 12.2), (3.9, 9.0)])), (TEAR, poly([(11.6, 5.4), (10.3, 5.8), (10.7, 9.5), (11.1, 12.6), (12.5, 12.2), (12.1, 9.0)]))]
MUG = [("#6a4a22", ell(8, 13.6, 2.3, 1.5)), ("#b98a4a", poly([(6.1, 11.4), (9.9, 11.4), (9.6, 15.0), (6.4, 15.0)])), ("#fff2d4", ell(8, 11.4, 1.95, .75)), ("#d9e6ee", band(curve((7.4, 10.4), (6.8, 9.6), (7.5, 8.9)), .35)), ("#d9e6ee", band(curve((8.8, 10.3), (9.4, 9.5), (8.7, 8.7)), .35))]
BLANKET = [("#2c4a63", poly(curve((1.2, 14.9), (2.2, 6.6), (6.4, 8.4)) + curve((6.4, 8.4), (8, 9.2), (9.6, 8.4)) + curve((9.6, 8.4), (13.8, 6.6), (14.8, 14.9)))), ("#3f6b8d", poly(curve((1.9, 14.7), (2.9, 7.7), (6.2, 9.2)) + curve((6.2, 9.2), (6.0, 12), (7.0, 14.7)))), ("#3f6b8d", poly(curve((14.1, 14.7), (13.1, 7.7), (9.8, 9.2)) + curve((9.8, 9.2), (10.0, 12), (9.0, 14.7))))]
HAT = [("#3c1f57", poly([(5.7, 2.2), (10.3, 2.2), (8.3, -.1 + .3)])), ("#8a4fc7", poly([(6.1, 2.0), (9.9, 2.0), (8.2, .5)])), ("#ffd75e", ell(8.2, .5, .55))]
BITS = [(c, line(x, y, x + dx, y + dy, .55)) for c, x, y, dx, dy in (("#ffd75e", 1.2, 1.6, .7, .7), ("#6fe0ff", 14.2, 1.3, -.7, .7), ("#ff7a9a", 3.1, .6, .2, .9), ("#9cf08a", 12.6, .5, .5, .8))]

CRABS = {   # code: (what it means, its shapes)
    "crabhappy": ("a happy mudcrab", crab("shut", "smile", "up")),
    "crablol": ("a mudcrab crying with laughter", crab("laugh", "grin", extra=[(TEAR, drop(2.9, 6.0, .75)), (TEAR, drop(13.1, 6.0, .75))])),
    "crabsad": ("a sad mudcrab", crab("sad", "frown", brow="sad")),
    "crabcry": ("a mudcrab in floods of tears", crab("shut", "wail", brow="sad", extra=STREAM)),
    "crabrage": ("a mudcrab in a rage", crab("mad", "teeth", "fists", RED, brow="mad")),
    "crabsmug": ("a smug mudcrab", crab("side", "smirk", brow="one")),
    "crabthink": ("a mudcrab thinking it over", crab("up", "flat", "think", brow="one")),
    "crablove": ("a mudcrab in love", crab("heart", "smile", "face")),
    "crabshock": ("a shocked mudcrab", crab("wide", "o", "face")),
    "crabdead": ("a mudcrab that has died of it", crab("cross", "wavy", "rest", PALE)),
    "crabcozy": ("a cosy mudcrab with a blanket and a hot drink", crab("shut", "smile", "none", extra=BLANKET + MUG, legs=False)),
    "crabclap": ("a clapping mudcrab", crab("shut", "smile", "clap", extra=[("#ffe08a", line(3.6, 14.9, 2.6, 15.6, .5)), ("#ffe08a", line(12.4, 14.9, 13.4, 15.6, .5))])),
    "crabparty": ("a partying mudcrab", crab("shut", "grin", "up", extra=HAT + BITS)),
    "crabyes": ("a mudcrab with a claw up: agreed, well done", crab("open", "smile", "one")),
    "crabno": ("a mudcrab with crossed claws: no", crab("mad", "none", "cross", brow="mad")),
    "crabgold": ("a mudcrab that sees gold", crab("gold", "grin", "up")),
    "crabsleep": ("a sleeping mudcrab", crab("sleep", "flat", extra=zed(13.9, 2.3, .95) + zed(12.0, .95, .55))),
    "crabsweat": ("a nervous mudcrab", crab("wide", "wavy", extra=[(TEAR, drop(13.0, 2.6, .8)), (TEAR, drop(2.6, 7.2, .55))])),
}
