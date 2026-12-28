"""Textures of the resonance slate (Oculory 1.14.0), drawn from scratch: Dwemer bronze for the body, a dark glass
screen with glowing message rows. Writes uncompressed 32-bit DDS files with a full mip chain, plus PNG previews.

Usage: python3 make_textures.py OUT_TEXTURE_FOLDER [PREVIEW_FOLDER]"""
import math, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = sys.argv[1]
PREV = sys.argv[2] if len(sys.argv) > 2 else None
os.makedirs(OUT, exist_ok=True)
if PREV:
    os.makedirs(PREV, exist_ok=True)
rng = np.random.default_rng(1401)
N = 512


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


def blur(a, r):
    im = Image.fromarray(np.clip(a * 255, 0, 255).astype(np.uint8))
    return np.asarray(im.filter(ImageFilter.GaussianBlur(r)), dtype=np.float32) / 255.0


# 2.1.3: the body's texture has the slab's proportions (512 x 1024: the slate is a phone's shape now, 8 x 16.6)
BW, BH = 512, 1024
# ---------------------------------------------------------------- bronze body: height map of the engraving
height = Image.new('L', (BW, BH), 128)
d = ImageDraw.Draw(height)
m = BW * 0.06
# a raised frame, a sunken channel inside it, then the field
d.rounded_rectangle([m, m, BW - m, BH - m], radius=int(BW * 0.12), outline=200, width=int(BW * 0.02))
d.rounded_rectangle([m * 1.9, m * 1.9, BW - m * 1.9, BH - m * 1.9], radius=int(BW * 0.09), outline=70, width=int(BW * 0.012))
cx, cy = BW / 2, BH * 0.56   # below the rear camera
# the resonance seal: rings and spokes, Dwemer-like angular cuts
for r, v, wdt in ((BW * 0.30, 190, 7), (BW * 0.24, 70, 5), (BW * 0.16, 200, 9), (BW * 0.08, 60, 6)):
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=v, width=wdt)
for k in range(12):
    a = k * math.pi / 6
    r0, r1 = BW * 0.165, BW * 0.235
    d.line([cx + math.cos(a) * r0, cy + math.sin(a) * r0, cx + math.cos(a) * r1, cy + math.sin(a) * r1], fill=60, width=6)
for k in range(4):   # chevrons pointing at the seal
    a = k * math.pi / 2 + math.pi / 4
    for s in (0.36, 0.40):
        p = [(cx + math.cos(a) * BW * s, cy + math.sin(a) * BW * s),
             (cx + math.cos(a + 0.18) * BW * (s + 0.05), cy + math.sin(a + 0.18) * BW * (s + 0.05)),
             (cx + math.cos(a - 0.18) * BW * (s + 0.05), cy + math.sin(a - 0.18) * BW * (s + 0.05))]
        d.line([p[1], p[0], p[2]], fill=65, width=5)
for (px, py) in ((m * 1.35, m * 1.35), (BW - m * 1.35, m * 1.35), (m * 1.35, BH - m * 1.35), (BW - m * 1.35, BH - m * 1.35)):
    r = BW * 0.018   # rivets
    d.ellipse([px - r, py - r, px + r, py + r], fill=230)
# a band of glyph marks along the top (the sides' texture rows)
for i in range(18):
    x0 = BW * 0.12 + i * BW * 0.042
    h = (i * 7) % 5
    d.rectangle([x0, BH * 0.0075, x0 + BW * 0.018, BH * 0.015 + h], fill=70)
hmap = np.asarray(height, dtype=np.float32) / 255.0
hmap = blur(hmap, 1.2)

# brushed metal noise and wear
noise = rng.random((BH, BW)).astype(np.float32)
brushed = np.asarray(Image.fromarray((noise * 255).astype(np.uint8)).filter(ImageFilter.BoxBlur(1)), dtype=np.float32) / 255.0
streak = np.repeat(rng.random((BH, 1)).astype(np.float32), BW, axis=1)
streak = blur(streak, 0.8)
wear = blur(rng.random((BH, BW)).astype(np.float32), 12)

groove = np.clip((0.5 - hmap) * 4.0, 0, 1)   # sunken parts
raised = np.clip((hmap - 0.5) * 4.0, 0, 1)
# 2.1.3: polished metal shows its colour mostly in what it reflects (slate_env_e, slate_m), so its own base is darker
base_dark = np.array([0.12, 0.075, 0.035])
base_light = np.array([0.52, 0.36, 0.18])
tarnish = blur(rng.random((BH, BW)).astype(np.float32), 40)
scratch = Image.new('L', (BW, BH), 0)   # fine scratches catch the light
sd = ImageDraw.Draw(scratch)
for _ in range(140):
    x0, y0 = rng.random() * BW, rng.random() * BH
    a = rng.random() * math.pi
    ln_ = 10 + rng.random() * 60
    sd.line([x0, y0, x0 + math.cos(a) * ln_, y0 + math.sin(a) * ln_], fill=int(60 + rng.random() * 120), width=1)
scratch = np.asarray(scratch, dtype=np.float32) / 255.0
t = 0.30 + 0.22 * brushed + 0.12 * streak + 0.25 * wear - 0.35 * tarnish + 0.35 * raised - 0.55 * groove + 0.25 * scratch
t = np.clip(t, 0, 1)[..., None]
color = base_dark * (1 - t) + base_light * t
patina = np.array([0.20, 0.42, 0.36])
color = color * (1 - 0.45 * groove[..., None]) + patina * (0.45 * groove[..., None]) * (0.6 + 0.4 * wear[..., None])
diffuse = Image.fromarray(np.clip(np.dstack([color, np.ones((BH, BW))]) * 255, 0, 255).astype(np.uint8), 'RGBA')

# normal map from the height (DirectX convention, green down), specular in alpha
gx = np.zeros_like(hmap)
gy = np.zeros_like(hmap)
gx[:, 1:-1] = hmap[:, 2:] - hmap[:, :-2]
gy[1:-1, :] = hmap[2:, :] - hmap[:-2, :]
strength = 6.0
nx, ny, nz = -gx * strength, gy * strength, np.ones_like(hmap)
ln = np.sqrt(nx * nx + ny * ny + nz * nz)
nx, ny, nz = nx / ln, ny / ln, nz / ln
spec = np.clip(0.55 + 0.25 * raised - 0.35 * groove + 0.1 * brushed, 0, 1)
normal = Image.fromarray(np.clip(np.dstack([(nx + 1) / 2, (ny + 1) / 2, (nz + 1) / 2, spec]) * 255, 0, 255).astype(np.uint8), 'RGBA')
# 2.1.3: the environment mask: how much each part reflects (polished where raised and handled, dull in the grooves and tarnish)
envm = np.clip(0.62 + 0.30 * raised - 0.50 * groove + 0.12 * brushed - 0.30 * tarnish + 0.15 * scratch, 0.05, 1.0)
envmask = Image.fromarray(np.clip(np.dstack([envm, envm, envm, np.ones_like(envm)]) * 255, 0, 255).astype(np.uint8), 'RGBA')

# ---------------------------------------------------------------- screen: dark glass and glowing rows
SW, SH = 236, 512   # 2.1.3: the glass's shape (7.28 x 15.88)
glass = np.zeros((SH, SW, 3), dtype=np.float32)
gy2, gx2 = np.mgrid[0:SH, 0:SW].astype(np.float32)
v = 1.0 - 0.5 * (((gx2 / SW - 0.5) ** 2) * 2 + ((gy2 / SH - 0.5) ** 2) * 2)
glass[..., 0] = 0.015 * v
glass[..., 1] = 0.05 * v
glass[..., 2] = 0.08 * v
screen_d = Image.fromarray(np.clip(np.dstack([glass, np.ones((SH, SW))]) * 255, 0, 255).astype(np.uint8), 'RGBA')

glow = Image.new('RGB', (SW, SH), (0, 0, 0))
g = ImageDraw.Draw(glow)
cyan, soft, amber = (90, 220, 255), (40, 120, 170), (255, 190, 90)
TOP = 30   # 2.1.3: below the front camera's island
g.rounded_rectangle([14, 14 + TOP, SW - 14, 52 + TOP], radius=10, outline=soft, width=2)   # header with a cog
cxg, cyg = 36, 33 + TOP
for k in range(8):
    a = k * math.pi / 4
    g.line([cxg + math.cos(a) * 7, cyg + math.sin(a) * 7, cxg + math.cos(a) * 11, cyg + math.sin(a) * 11], fill=cyan, width=3)
g.ellipse([cxg - 6, cyg - 6, cxg + 6, cyg + 6], outline=cyan, width=2)
g.rounded_rectangle([56, 27 + TOP, 150, 39 + TOP], radius=5, fill=cyan)
rows = [(0, 140), (1, 110), (0, 180), (0, 90), (1, 150), (0, 120), (1, 70), (0, 165)]
y = 70 + TOP
for side, length in rows:   # message bubbles: theirs on the left, a reply on the right
    hgt = 30
    if side == 0:
        g.rounded_rectangle([18, y, 18 + length, y + hgt], radius=11, outline=cyan, width=2)
        g.rounded_rectangle([28, y + 9, 28 + length * 0.7, y + 15], radius=3, fill=soft)
        g.rounded_rectangle([28, y + 18, 28 + length * 0.45, y + 22], radius=2, fill=soft)
        g.ellipse([20, y - 8, 30, y + 2], fill=amber)
    else:
        g.rounded_rectangle([SW - 18 - length, y, SW - 18, y + hgt], radius=11, fill=(30, 90, 130), outline=cyan, width=2)
        g.rounded_rectangle([SW - 8 - length, y + 11, SW - 30, y + 17], radius=3, fill=cyan)
    y += hgt + 16
g.rounded_rectangle([14, SH - 46, SW - 14, SH - 16], radius=12, outline=cyan, width=2)   # the line being typed
g.rectangle([28, SH - 36, 30, SH - 26], fill=cyan)
glow = glow.filter(ImageFilter.GaussianBlur(0.6))
halo = glow.filter(ImageFilter.GaussianBlur(5))
glow = Image.fromarray(np.clip(np.asarray(glow, dtype=np.float32) + 0.6 * np.asarray(halo, dtype=np.float32), 0, 255).astype(np.uint8)).convert('RGBA')
flat = Image.new('RGBA', (64, 64), (128, 128, 255, 200))   # the glass is flat and shiny

save_dds(diffuse, os.path.join(OUT, 'slate_d.dds'))
save_dds(normal, os.path.join(OUT, 'slate_n.dds'))
save_dds(screen_d, os.path.join(OUT, 'slate_screen_d.dds'))
save_dds(flat, os.path.join(OUT, 'slate_screen_n.dds'))
save_dds(glow, os.path.join(OUT, 'slate_screen_g.dds'))
if PREV:
    diffuse.save(os.path.join(PREV, 'slate_d.png'))
    normal.save(os.path.join(PREV, 'slate_n.png'))
    screen_d.save(os.path.join(PREV, 'slate_screen_d.png'))
    glow.save(os.path.join(PREV, 'slate_screen_g.png'))

# ---------------------------------------------------------------- 2.1.3: camera lens and light
def lens_texture(S=128):
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    r = np.sqrt((xx - S / 2 + 0.5) ** 2 + (yy - S / 2 + 0.5) ** 2) / (S / 2)
    col = np.zeros((S, S, 3), dtype=np.float32)
    ring = (r > 0.80)
    col[ring] = [0.42, 0.30, 0.17]                                 # the bronze rim
    col[(r > 0.80) & (r < 0.86)] = [0.12, 0.08, 0.05]              # its inner edge
    glass = r <= 0.80
    depth = np.clip(r / 0.80, 0, 1)
    col[glass] = np.stack([0.02 + 0.03 * depth, 0.02 + 0.03 * depth, 0.04 + 0.06 * depth], axis=-1)[glass]
    for rr, c in ((0.62, (0.10, 0.06, 0.16)), (0.42, (0.05, 0.12, 0.16)), (0.24, (0.02, 0.02, 0.03))):   # coated elements
        band = glass & (np.abs(r - rr) < 0.035)
        col[band] = col[band] * 0.4 + np.array(c) * 1.4
    hl = np.exp(-(((xx - S * 0.36) ** 2 + (yy - S * 0.34) ** 2) / (2 * (S * 0.06) ** 2)))   # a glint
    col += hl[..., None] * 0.55 * glass[..., None]
    a = np.where(r <= 1.0, 1.0, 0.0)
    return Image.fromarray(np.clip(np.dstack([col, a]) * 255, 0, 255).astype(np.uint8), 'RGBA')


def flash_textures(S=64):
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    r = np.sqrt((xx - S / 2 + 0.5) ** 2 + (yy - S / 2 + 0.5) ** 2) / (S / 2)
    dots = (np.sin(xx * 1.3) * np.sin(yy * 1.3) > 0.6).astype(np.float32)   # a frosted cover's fine pattern
    off = np.stack([0.70 - 0.08 * dots, 0.66 - 0.08 * dots, 0.55 - 0.08 * dots], axis=-1) * (1 - 0.25 * r[..., None])
    on = np.stack([np.ones_like(r), 0.94 * np.ones_like(r), 0.82 * np.ones_like(r)], axis=-1) * np.clip(1.15 - r * 0.5, 0, 1)[..., None]
    rim = (r > 0.85)[..., None]
    off = np.where(rim, np.array([0.36, 0.26, 0.15]), off)
    on = np.where(rim, 0.0, on)
    a = np.where(r <= 1.0, 1.0, 0.0)
    return (Image.fromarray(np.clip(np.dstack([off, a]) * 255, 0, 255).astype(np.uint8), 'RGBA'),
            Image.fromarray(np.clip(np.dstack([on, a]) * 255, 0, 255).astype(np.uint8), 'RGBA'))


def save_cube_dds(faces, path):
    """Six RGBA PIL images (+X, -X, +Y, -Y, +Z, -Z) -> a cube map DDS (A8R8G8B8, mipmapped)."""
    w, h = faces[0].size
    chains = []
    for f in faces:
        mips, cur = [], f.convert('RGBA')
        while True:
            a = np.asarray(cur, dtype=np.uint8)
            mips.append(a[:, :, [2, 1, 0, 3]].tobytes())
            if cur.size == (1, 1):
                break
            cur = cur.resize((max(1, cur.size[0] // 2), max(1, cur.size[1] // 2)), Image.LANCZOS)
        chains.append(mips)
    flags = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x20000
    header = struct.pack('<4sIIIIIII44x', b'DDS ', 124, flags, h, w, w * 4, 0, len(chains[0]))
    pf = struct.pack('<IIIIIIII', 32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    caps = struct.pack('<IIII12x', 0x1000 | 0x400000 | 0x8, 0x200 | 0xFC00, 0, 0)   # texture, mipmap, complex; cube map, all faces
    with open(path, 'wb') as fo:
        fo.write(header + pf + caps)
        for mips in chains:
            for m in mips:
                fo.write(m)


def env_cube(S=128):
    """A warm room to reflect: a bright ceiling and a lit window strip, warm walls, a dark floor. Soft, so it reads as
    polish on any face, whichever way the slate is turned."""
    faces = []
    # face directions (D3D): +X, -X, +Y, -Y, +Z, -Z; (u, v) on a face -> a direction
    axes = [((0, 0, -1), (0, -1, 0), (1, 0, 0)), ((0, 0, 1), (0, -1, 0), (-1, 0, 0)), ((1, 0, 0), (0, 0, 1), (0, 1, 0)),
            ((1, 0, 0), (0, 0, -1), (0, -1, 0)), ((1, 0, 0), (0, -1, 0), (0, 0, 1)), ((-1, 0, 0), (0, -1, 0), (0, 0, -1))]
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    u = (xx + 0.5) / S * 2 - 1
    v = (yy + 0.5) / S * 2 - 1
    for right, down, out in axes:
        d = np.stack([out[i] + u * right[i] + v * down[i] for i in range(3)], axis=-1)
        d /= np.linalg.norm(d, axis=-1, keepdims=True)
        up = d[..., 1]
        col = np.zeros((S, S, 3), np.float32)
        wall = np.array([0.36, 0.25, 0.15])
        ceiling = np.array([1.0, 0.92, 0.78])
        floor = np.array([0.05, 0.04, 0.03])
        t = np.clip((up + 1) / 2, 0, 1)[..., None]
        col = floor * (1 - t) ** 2 + wall * 2 * t * (1 - t) + ceiling * t ** 2
        win = np.exp(-((d[..., 0] - 0.55) ** 2) / 0.02) * np.exp(-((up - 0.25) ** 2) / 0.05)   # a window to one side
        col += win[..., None] * np.array([1.2, 1.15, 1.05])
        lamp = np.exp(-((d[..., 2] + 0.6) ** 2 + (up - 0.4) ** 2) / 0.03)   # a warm lamp behind
        col += lamp[..., None] * np.array([1.3, 0.8, 0.35])
        faces.append(Image.fromarray(np.clip(np.dstack([col, np.ones((S, S))]) * 255, 0, 255).astype(np.uint8), 'RGBA'))
    return faces


cube = env_cube()
save_cube_dds(cube, os.path.join(OUT, 'slate_env_e.dds'))
save_dds(envmask, os.path.join(OUT, 'slate_m.dds'))
island = Image.new('RGBA', (64, 64), (8, 8, 10, 255))
id_ = ImageDraw.Draw(island)
for k in range(64):   # a faint sheen across the dark glass
    shade_ = int(8 + 10 * math.exp(-((k - 20) ** 2) / 120.0))
    id_.line([(k, 0), (k, 63)], fill=(shade_, shade_, shade_ + 3, 255))
save_dds(island, os.path.join(OUT, 'slate_island_d.dds'))
save_dds(Image.new('RGBA', (16, 16), (90, 90, 90, 255)), os.path.join(OUT, 'slate_island_m.dds'))
if PREV:
    envmask.save(os.path.join(PREV, 'slate_m.png'))
    island.save(os.path.join(PREV, 'slate_island_d.png'))
    for name, f in zip(('px', 'nx', 'py', 'ny', 'pz', 'nz'), cube):
        f.save(os.path.join(PREV, f'slate_env_{name}.png'))

lens = lens_texture()
flash_off, flash_on = flash_textures()
save_dds(lens, os.path.join(OUT, 'slate_lens_d.dds'))
save_dds(flash_off, os.path.join(OUT, 'slate_flash_d.dds'))
save_dds(flash_on, os.path.join(OUT, 'slate_flash_g.dds'))
if PREV:
    lens.save(os.path.join(PREV, 'slate_lens_d.png'))
    flash_off.save(os.path.join(PREV, 'slate_flash_d.png'))
    flash_on.save(os.path.join(PREV, 'slate_flash_g.png'))
print('textures written to', OUT)
