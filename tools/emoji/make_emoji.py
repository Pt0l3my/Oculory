"""Oculory's own drawing of an ordinary emoji (2.2.1): the salt shaker, tipped over and pouring, where the system's one
stands idle. The one drawing goes to the pages as an SVG (OcCos.emojiArt in web/cosmetics.js) and to the live device
screens as a small colour font (src/live/OwnEmoji.h). Run it from the repository's root; needs fontTools.
"""
import io, math, re
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.svgLib.path import parse_path
from fontTools.colorLib.builder import buildCOLR, buildCPAL

SIZE = 16   # the drawing's box


def dot(x, y, r):
    k = r * 0.5523
    return (f"M{x - r:.2f} {y:.2f}C{x - r:.2f} {y - k:.2f} {x - k:.2f} {y - r:.2f} {x:.2f} {y - r:.2f}C{x + k:.2f} {y - r:.2f} {x + r:.2f} {y - k:.2f} {x + r:.2f} {y:.2f}"
            f"C{x + r:.2f} {y + k:.2f} {x + k:.2f} {y + r:.2f} {x:.2f} {y + r:.2f}C{x - k:.2f} {y + r:.2f} {x - r:.2f} {y + k:.2f} {x - r:.2f} {y:.2f}Z")


def grain(x, y, r, turn):   # a crystal: a small square on edge
    pts = [(x + r * math.cos(math.radians(turn + a)), y + r * math.sin(math.radians(turn + a))) for a in (0, 90, 180, 270)]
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
GRAINS = [(5.7, 9.3, .36, 10), (4.4, 8.7, .3, 40), (6.3, 10.9, .34, 70), (4.7, 10.4, .38, 25), (3.0, 9.4, .32, 60), (5.3, 12.2, .34, 5), (3.6, 11.6, .38, 50),
          (1.7, 10.6, .3, 20), (6.7, 12.9, .3, 35), (4.3, 13.5, .34, 65), (2.4, 13.0, .36, 15), (.9, 12.1, .3, 45), (5.7, 14.6, .3, 30), (3.2, 14.9, .32, 55), (1.4, 14.4, .3, 10)]

c, s = math.cos(math.radians(TILT)) * GROW, math.sin(math.radians(TILT)) * GROW
SHAKER = (c, s, -s, c, AT[0], AT[1])
STILL = (1, 0, 0, 1, 0, 0)
LAYERS = [("#33414d", [OUTLINE], SHAKER), ("#a9d3e6", [GLASS], SHAKER), ("#ffffff", [SALT], SHAKER), ("#dff3fb", [SHINE], SHAKER), ("#aab4be", [LID], SHAKER),
          ("#dfe5ea", [RIM], SHAKER), ("#33414d", HOLES, SHAKER), ("#7f94a3", [grain(x, y, r + .14, t) for x, y, r, t in GRAINS], STILL),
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


def svg():
    parts = []
    for color, paths, m in LAYERS:
        pen = SvgPen()
        for p in paths: parse_path(p, TransformPen(pen, m))
        parts.append(f'<path d="{"".join(pen.out)}" fill="{color}"/>')
    return f'<svg viewBox="0 0 {SIZE} {SIZE}">' + "".join(parts) + "</svg>"


def font():
    em, up = 1024, 820
    k = 1.16 * em / SIZE   # as big as the system font's emojis
    names, glyphs = [".notdef", "salt"], {".notdef": TTGlyphPen(None).glyph()}
    layers = []
    for i, (color, paths, m) in enumerate(LAYERS):
        pen = TTGlyphPen(None)
        quads = Cu2QuPen(pen, 1.0)
        for p in paths: parse_path(p, TransformPen(TransformPen(quads, (k, 0, 0, -k, 60, up + 40)), m))
        name = f"salt{i}"
        names.append(name)
        glyphs[name] = pen.glyph()
        layers.append((name, i))
    glyphs["salt"] = glyphs["salt0"]
    fb = FontBuilder(em, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap({0x1F9C2: "salt"})
    fb.setupGlyf(glyphs)
    fb.setupHorizontalMetrics({n: (1290, 0) for n in names})
    fb.setupHorizontalHeader(ascent=1100, descent=-260)
    fb.setupNameTable({"familyName": "Oculory Emoji", "styleName": "Regular"})
    fb.setupOS2()
    fb.setupPost(keepGlyphNames=False)
    fb.font["COLR"] = buildCOLR({"salt": layers}, version=0)
    fb.font["CPAL"] = buildCPAL([[tuple(int(c[j:j + 2], 16) / 255 for j in (1, 3, 5)) + (1.0,) for c, _, _ in LAYERS]])
    for t in ("created", "modified"): setattr(fb.font["head"], t, 0)   # the same bytes every time
    fb.font.recalcTimestamp = False
    out = io.BytesIO()
    fb.save(out)
    return out.getvalue()


if __name__ == "__main__":
    art = svg()
    path = "web/cosmetics.js"
    text = open(path, encoding="utf-8").read()
    new, n = re.subn(r"(var SALT = ')[^']*(';)", lambda m: m.group(1) + art + m.group(2), text)
    assert n == 1, "web/cosmetics.js: no SALT"
    open(path, "w", encoding="utf-8").write(new)
    data = font()
    rows = "\n".join("        " + " ".join(f"0x{b:02X}," for b in data[i:i + 24]) for i in range(0, len(data), 24))
    open("src/live/OwnEmoji.h", "w").write(
        "#pragma once\n\n// Made by tools/emoji/make_emoji.py: Oculory's own colour emojis (the pouring salt shaker), looked up before the system's.\n"
        f"namespace OwnEmoji\n{{\n    inline constexpr unsigned char kFont[] = {{\n{rows}\n    }};\n}}\n")
    print("salt shaker:", len(art), "characters of SVG,", len(data), "bytes of font")
