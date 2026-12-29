#!/usr/bin/env python3
"""The curses' textures (Oculory 2.4.0): the palette every solid part takes its colours from, a soft puff (smoke) and a soft
glow. Run from the repository: python3 tools/curses/make_textures.py dist/textures/Oculory/curses"""
import pathlib, struct, sys
import numpy as np
from PIL import Image

def save_dds(img, path):
    """RGBA PIL image -> DDS (A8R8G8B8, mipmapped)."""
    img = img.convert('RGBA')
    w, h = img.size
    mips = []
    cur = img
    while True:
        a = np.asarray(cur, dtype=np.uint8)
        mips.append(a[:, :, [2, 1, 0, 3]].tobytes())   # BGRA
        if cur.size == (1, 1):
            break
        cur = cur.resize((max(1, cur.size[0] // 2), max(1, cur.size[1] // 2)), Image.LANCZOS)
    flags = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x20000   # caps, height, width, pitch, pixelformat, mipmapcount
    header = struct.pack('<4sIIIIIII44x', b'DDS ', 124, flags, h, w, w * 4, 0, len(mips))
    pf = struct.pack('<IIIIIIII', 32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)   # RGB | alpha
    caps = struct.pack('<IIII12x', 0x1000 | 0x400000 | 0x8, 0, 0, 0)   # texture, mipmap, complex
    with open(path, 'wb') as f:
        f.write(header + pf + caps)
        for m in mips:
            f.write(m)

# in the order of make_curses.cpp's Swatch
COLOURS = dict(Yellow='#f0bf3c', Wax='#b8431d', Pale='#f7dc86', Steel='#9aa3ab', Leather='#5a3219', Gold='#d2a03a', Bone='#dccfae', Black='#17130f', Red='#b3202a', Green='#4f8f3a', Purple='#6a3fa0', Page='#e9dcb8', Fur='#5b4330', Cloud='#8c939c',
               Rain='#9cc2e6', Twig='#6f4f2b', Egg='#b9d8dc', Cream='#efe6cf', Navy='#243a68', Card='#f3ecd9', Shell='#7a5236', ShellDark='#4d3a2c', Belly='#b99a6b', Eye='#efeadb', Iron='#3b3e42', Hole='#c48a1e', Pink='#f29ab8', Dark='#2b2019')
def palette():
    img = Image.new('RGBA', (256, 128), '#808080')
    for i, c in enumerate(COLOURS.values()): img.paste(Image.new('RGBA', (32, 32), c), (i % 8 * 32, i // 8 * 32))
    return img
def soft(n, power, noise=0.0):
    y, x = np.mgrid[0:n, 0:n] / (n - 1) * 2 - 1
    a = np.clip(1 - np.sqrt(x * x + y * y), 0, 1) ** power
    if noise:
        rng = np.random.default_rng(4)
        k = np.array(Image.fromarray((rng.random((9, 9)) * 255).astype(np.uint8)).resize((n, n), Image.BICUBIC)) / 255
        a = np.clip(a * (1 - noise + 2 * noise * k), 0, 1)
    return a
def main(out):
    out = pathlib.Path(out); out.mkdir(parents=True, exist_ok=True)
    save_dds(palette(), out / 'palette_d.dds')
    a = soft(128, 1.3, 0.45) * 0.62
    save_dds(Image.fromarray(np.dstack([np.full_like(a, v) for v in (62, 58, 56)] + [a * 255]).astype(np.uint8)), out / 'puff_d.dds')
    g = soft(128, 1.6)
    save_dds(Image.fromarray(np.dstack([g * 0, g * 0, g * 0, g * 255]).astype(np.uint8)), out / 'glow_d.dds')   # black, so the scene's light adds nothing
    save_dds(Image.fromarray(np.dstack([g * 255] * 3 + [np.full_like(g, 255)]).astype(np.uint8)), out / 'glow_g.dds')
    print('palette, puff and glow written')
if __name__ == '__main__': main(sys.argv[1])
