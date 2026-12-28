#!/usr/bin/env python3
"""Live screens (2.1.4): the placeholder textures textures/Oculory/live/screen0..7.dds.

Each slot's path is put on the slate's glass as its glow; once the game has loaded it, Oculory swaps the texture behind
it for its own (src/live/LiveScreens.cpp). The placeholders only show for the moment before the first frame: 8 x 16,
uncompressed B8G8R8A8, the feed's dark background.
Usage: make_placeholders.py OUT_DIR
"""
import struct
import sys
from pathlib import Path

W, H = 8, 16
BG = (0x0A, 0x11, 0x17)   # the feed's background (ScreenCore.h, Theme::bg)


def dds(w, h, rgb):
    header = [0] * 31
    header[0] = 124                                   # dwSize
    header[1] = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000        # caps, height, width, pitch, pixel format
    header[2] = h
    header[3] = w
    header[4] = w * 4                                 # pitch
    header[18] = 32                                   # the pixel format's size (it starts at byte 72)
    header[19] = 0x40 | 0x1                           # RGB with alpha
    header[21] = 32
    header[22] = 0x00FF0000
    header[23] = 0x0000FF00
    header[24] = 0x000000FF
    header[25] = 0xFF000000
    header[26] = 0x1000                               # a texture
    r, g, b = rgb
    pixels = bytes([b, g, r, 255]) * (w * h)
    return b"DDS " + struct.pack("<31I", *header) + pixels


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "dist/textures/Oculory/live")
    out.mkdir(parents=True, exist_ok=True)
    for i in range(8):
        (out / f"screen{i}.dds").write_bytes(dds(W, H, BG))
    print(f"wrote 8 placeholders to {out}")


if __name__ == "__main__":
    main()
