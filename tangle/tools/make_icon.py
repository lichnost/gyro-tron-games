#!/usr/bin/env python
"""The launcher icon: the Phosphor arena - neon trails curling on black, a head with its
ring - drawn once, packed small. The glow bands bake in as flat outlines."""
import math
import os
import struct
import zlib

S = 210
CX = CY = S // 2

PAL = [
    (0, 0, 0), (3, 4, 10), (13, 32, 40), (64, 240, 255), (255, 79, 216), (196, 255, 58),
    (255, 176, 46), (217, 251, 255), (32, 120, 130), (130, 40, 108), (98, 128, 29), (128, 88, 23),
]
# 0 transp, 1 bg, 2 grid, 3 cyan, 4 pink, 5 lime, 6 amber, 7 ink white, 8-11 dim glows

img = bytearray(S * S)


def disc(cx, cy, r, c):
    for y in range(max(0, cy - r - 1), min(S, cy + r + 2)):
        for x in range(max(0, cx - r - 1), min(S, cx + r + 2)):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r * r + r:
                img[y * S + x] = c


def beam(x0, y0, x1, y1, r, c):
    steps = max(2, int(math.hypot(x1 - x0, y1 - y0)))
    for k in range(steps + 1):
        x = x0 + (x1 - x0) * k / steps
        y = y0 + (y1 - y0) * k / steps
        disc(int(round(x)), int(round(y)), r, c)


for y in range(S):
    for x in range(S):
        d2 = (x - CX) ** 2 + (y - CY) ** 2
        if d2 <= 120 * 120:
            img[y * S + x] = 13 if d2 > 103 * 103 else 1
            if d2 <= 103 * 103 and (x // 5) % 3 == 0 and (y // 5) % 3 == 0 and (x + y) % 2 == 0:
                img[y * S + x] = 2

# the cyan trail, curling in from the top left with its glow
beam(30, 70, 52, 58, 6, 8)
beam(52, 58, 66, 96, 6, 8)
beam(66, 96, 58, 132, 6, 8)
beam(30, 70, 52, 58, 3, 3)
beam(52, 58, 66, 96, 3, 3)
beam(66, 96, 58, 132, 3, 3)
# the pink one from the top right
beam(178, 62, 150, 92, 6, 9)
beam(150, 92, 156, 128, 6, 9)
beam(178, 62, 150, 92, 3, 4)
beam(150, 92, 156, 128, 3, 4)
# the lime one, low
beam(56, 160, 92, 148, 6, 10)
beam(92, 148, 128, 158, 6, 10)
beam(56, 160, 92, 148, 3, 5)
beam(92, 148, 128, 158, 3, 5)
# the head: white dot, cyan glow, its ring
disc(CX + 6, CY - 6, 10, 8)
disc(CX + 6, CY - 6, 7, 3)
for k in range(16):
    a = k * math.pi / 8
    disc(CX + 6 + int(20 * math.cos(a)), CY - 6 + int(20 * math.sin(a)), 2, 7)

raw = b"".join(b"\x00" + bytes(img[y * S:(y + 1) * S]) for y in range(S))


def chunk(tag, data):
    c = struct.pack(">I", len(data)) + tag + data
    return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


png = (b"\x89PNG\r\n\x1a\n"
       + chunk(b"IHDR", struct.pack(">IIBBBBB", S, S, 8, 3, 0, 0, 0))
       + chunk(b"PLTE", b"".join(bytes(p) for p in PAL))
       + chunk(b"tRNS", bytes([0] + [255] * 11))
       + chunk(b"IDAT", zlib.compress(raw, 9))
       + chunk(b"IEND", b""))

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "icon.png")
with open(out, "wb") as f:
    f.write(png)
print(f"icon.png: {len(png)} bytes")
