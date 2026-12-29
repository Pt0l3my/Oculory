"""Oculory's own emojis (2.2.1): the salt shaker, tipped over and pouring, where the system's one stands idle, and the
mudcrab's moods (crabs.py). Each drawing goes to the pages as an SVG (OcCos.emojiArt in web/cosmetics.js) and to the live device
screens as a small colour font (src/live/OwnEmoji.h). Run it from the repository's root; needs fontTools.
"""
import io, math, random, re
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.svgLib.path import parse_path
from fontTools.colorLib.builder import buildCOLR, buildCPAL
from crabs import CRABS

SIZE = 16   # the drawing's box


def dot(x, y, r):
    k = r * 0.5523
    return (f"M{x - r:.2f} {y:.2f}C{x - r:.2f} {y - k:.2f} {x - k:.2f} {y - r:.2f} {x:.2f} {y - r:.2f}C{x + k:.2f} {y - r:.2f} {x + r:.2f} {y - k:.2f} {x + r:.2f} {y:.2f}"
            f"C{x + r:.2f} {y + k:.2f} {x + k:.2f} {y + r:.2f} {x:.2f} {y + r:.2f}C{x - k:.2f} {y + r:.2f} {x - r:.2f} {y + k:.2f} {x - r:.2f} {y:.2f}Z")


def grain(x, y, r, corners, grow=0.0):
    """A crystal of its own shape: 6 to 20 corners, unevenly spaced and cut, a little longer one way."""
    dice = random.Random(round(x * 1000 + y * 10 + corners))   # the same crystal every time
    turn, long, pts = math.radians(dice.uniform(0, 360)), dice.uniform(1.0, 1.4), []
    for k in range(corners):
        a, out = math.radians((k + dice.uniform(-.32, .32)) * 360 / corners), r * dice.uniform(.7, 1.15) + grow
        u, v = math.cos(a) * out * long, math.sin(a) * out / long
        pts.append((x + u * math.cos(turn) - v * math.sin(turn), y + u * math.sin(turn) + v * math.cos(turn)))
    return "M" + "L".join(f"{px:.2f} {py:.2f}" for px, py in pts) + "Z"


# the shaker standing upright round (0, 0), its lid up
OUTLINE = "M-2.9 -2.6C-3 -5.1 -1.7 -6.2 0 -6.2C1.7 -6.2 3 -5.1 2.9 -2.6L3.9 4.4C4 5.5 3.3 6.2 2.3 6.2L-2.3 6.2C-3.3 6.2 -4 5.5 -3.9 4.4Z"
GLASS = "M-2.4 -2.2L2.4 -2.2L3.35 4.4C3.4 5.2 3 5.6 2.2 5.6L-2.2 5.6C-3 5.6 -3.4 5.2 -3.35 4.4Z"
SALT = "M-2.4 -2.2L2.4 -2.2L2.95 1.6C1.6 2.9 -0.9 1.2 -3.1 2.8Z"          # run down to the lid
SHINE = "M1.5 -1.5L2.05 -1.5L2.75 4.3L2 4.6Z"
LID = "M-2.4 -2.6C-2.4 -4.7 -1.4 -5.6 0 -5.6C1.4 -5.6 2.4 -4.7 2.4 -2.6Z"
RIM = "M-2.9 -3L2.9 -3L2.95 -1.9L-2.95 -1.9Z"
HOLES = [dot(-1.05, -4.3, 0.36), dot(0, -4.85, 0.36), dot(1.05, -4.3, 0.36)]
TILT, AT, GROW = 222, (10.35, 5.6), 0.84
# x, y, size, corners
GRAINS = [(5.7, 9.3, .44, 7), (4.4, 8.7, .27, 11), (6.3, 10.9, .33, 9), (4.7, 10.4, .50, 13), (3.0, 9.4, .36, 6), (5.3, 12.2, .28, 16), (3.6, 11.6, .42, 8),
          (1.7, 10.6, .24, 10), (6.7, 12.9, .38, 12), (4.3, 13.5, .30, 20), (2.4, 13.0, .47, 9), (.9, 12.1, .22, 6), (5.7, 14.6, .34, 7), (3.2, 14.9, .26, 14), (1.4, 14.4, .35, 11)]

c, s = math.cos(math.radians(TILT)) * GROW, math.sin(math.radians(TILT)) * GROW
SHAKER = (c, s, -s, c, AT[0], AT[1])
STILL = (1, 0, 0, 1, 0, 0)
LAYERS = [("#33414d", [OUTLINE], SHAKER), ("#a9d3e6", [GLASS], SHAKER), ("#ffffff", [SALT], SHAKER), ("#dff3fb", [SHINE], SHAKER), ("#aab4be", [LID], SHAKER),
          ("#dfe5ea", [RIM], SHAKER), ("#33414d", HOLES, SHAKER), ("#7f94a3", [grain(*g, grow=.13) for g in GRAINS], STILL),
          ("#ffffff", [grain(*g) for g in GRAINS], STILL)]


class SvgPen:
    """A path's commands with every point moved, as short text."""
    def __init__(self): self.out = []
    def _p(self, *pts): return " ".join(f"{round(x, 2):g} {round(y, 2):g}" for x, y in pts)
    def moveTo(self, p): self.out.append("M" + self._p(p))
    def lineTo(self, p): self.out.append("L" + self._p(p))
    def curveTo(self, *p): self.out.append("C" + self._p(*p))
    def closePath(self): self.out.append("z")
    def endPath(self): pass


def svg(layers):
    parts = []
    for color, paths, m in layers:
        pen = SvgPen()
        for p in paths: parse_path(p, TransformPen(pen, m))
        parts.append(f'<path d="{"".join(pen.out)}" fill="{color}"/>')
    return f'<svg viewBox="0 0 {SIZE} {SIZE}">' + "".join(parts) + "</svg>"


FIRST_CRAB = 0xE110   # private use: ":crabsad:" and the others on the device screens, in CRABS' order


def font(drawings):
    """One colour font (COLR 0) of all the drawings: {code point: layers}."""
    em, up = 1024, 820
    k = 1.16 * em / SIZE   # as big as the system font's emojis
    names, glyphs, cmap, colr, colors = [".notdef"], {".notdef": TTGlyphPen(None).glyph()}, {}, {}, []
    for cp, layers in drawings.items():
        base = f"e{cp:x}"
        names.append(base); cmap[cp] = base; colr[base] = []
        for i, (color, paths, m) in enumerate(layers):
            pen = TTGlyphPen(None)
            quads = Cu2QuPen(pen, 1.0)
            for p in paths: parse_path(p, TransformPen(TransformPen(quads, (k, 0, 0, -k, 60, up + 40)), m))
            name = f"{base}_{i}"
            names.append(name); glyphs[name] = pen.glyph()
            if color not in colors: colors.append(color)
            colr[base].append((name, colors.index(color)))
        glyphs[base] = glyphs[f"{base}_0"]
    fb = FontBuilder(em, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({n: (1290, 0) for n in names})
    fb.setupHorizontalHeader(ascent=1100, descent=-260)
    fb.setupNameTable({"familyName": "Oculory Emoji", "styleName": "Regular"})
    fb.setupOS2()
    fb.setupPost(keepGlyphNames=False)
    fb.font["COLR"] = buildCOLR(colr, version=0)
    fb.font["CPAL"] = buildCPAL([[tuple(int(c[j:j + 2], 16) / 255 for j in (1, 3, 5)) + (1.0,) for c in colors]])
    for t in ("created", "modified"): setattr(fb.font["head"], t, 0)   # the same bytes every time
    fb.font.recalcTimestamp = False
    out = io.BytesIO()
    fb.save(out)
    return out.getvalue()


if __name__ == "__main__":
    crabs = {code: [(c, [p], STILL) for c, p in shapes] for code, (_, shapes) in CRABS.items()}
    path = "web/cosmetics.js"
    text = open(path, encoding="utf-8").read()
    art = svg(LAYERS)
    text, n = re.subn(r"(var SALT = ')[^']*(';)", lambda m: m.group(1) + art + m.group(2), text)
    assert n == 1, "web/cosmetics.js: no SALT"
    rows = "".join(f"    {code}: '{svg(layers)}',\n" for code, layers in crabs.items())
    text, n = re.subn(r"(  // crabs:.*?\n).*?(  // :crabs\n)", lambda m: m.group(1) + rows + m.group(2), text, flags=re.S)
    assert n == 1, "web/cosmetics.js: no crabs"
    open(path, "w", encoding="utf-8").write(text)
    data = font({0x1F9C2: LAYERS} | {FIRST_CRAB + i: layers for i, layers in enumerate(crabs.values())})
    hexes = "\n".join("        " + " ".join(f"0x{b:02X}," for b in data[i:i + 24]) for i in range(0, len(data), 24))
    codes = "\n".join(f'        {{ "{code}", 0x{FIRST_CRAB + i:X} }},' for i, code in enumerate(crabs))
    open("src/live/OwnEmoji.h", "w").write(
        "#pragma once\n\n// Made by tools/emoji/make_emoji.py: Oculory's own colour emojis (the pouring salt shaker, the mudcrab's moods), looked up\n// before the system's.\n"
        f"namespace OwnEmoji\n{{\n    struct Code\n    {{\n        const char* code;\n        unsigned cp;\n    }};\n    inline constexpr Code kCodes[] = {{\n{codes}\n    }};\n    inline constexpr unsigned char kFont[] = {{\n{hexes}\n    }};\n}}\n")
    print("salt shaker:", len(art), "characters of SVG; mudcrabs:", len(rows), "; the font:", len(data), "bytes")
