#!/usr/bin/env python
"""The launcher icon: the chase view - desert road, guardrail posts, the kid's red car and
a rival's blue one ahead, the gold speed arc over the top - drawn in flat layers."""
import math
import os
import struct
import zlib

S = 210
CX = CY = S // 2

PAL = [
    (0, 0, 0), (156, 200, 232), (228, 238, 242), (217, 178, 124), (205, 164, 111), (140, 140, 148),
    (132, 132, 140), (232, 226, 208), (184, 74, 58), (239, 231, 210), (216, 74, 56), (58, 106, 216),
    (24, 26, 35), (7, 8, 12), (180, 188, 198), (255, 210, 58),
]
# 0 transp, 1 sky, 2 sky low, 3 sand a, 4 sand b, 5 road a, 6 road b, 7 rumble, 8 rumble red,
# 9 cream, 10 kid red, 11 rival blue, 12 ink, 13 rim, 14 steel, 15 gold

img = bytearray(S * S)


def inside(x, y, r=103):
    return (x - CX) ** 2 + (y - CY) ** 2 <= r * r


# the rim, then the country: sky above the horizon, sand below
for y in range(S):
    for x in range(S):
        d2 = (x - CX) ** 2 + (y - CY) ** 2
        if d2 > 120 * 120:
            continue
        img[y * S + x] = 13
        if d2 <= 103 * 103:
            if y < 74:
                img[y * S + x] = 1
            elif y < 88:
                img[y * S + x] = 2
            else:
                img[y * S + x] = 3 if (y // 11) % 2 == 0 else 4
# the road: a wedge from the horizon to the bottom, with rumbles and dashes
for y in range(88, S):
    half = 5 + int((y - 88) * 60.0 / (S - 88))
    lo, hi = CX - half, CX + half
    for x in range(lo, hi + 1):
        if inside(x, y):
            img[y * S + x] = 5 if (y // 9) % 2 == 0 else 6
    for x in list(range(lo - 4, lo)) + list(range(hi + 1, hi + 5)):
        if inside(x, y):
            img[y * S + x] = 8 if (y // 6) % 2 == 0 else 7
    if y % 14 < 6:
        for x in range(CX - 2, CX + 3):
            if inside(x, y):
                img[y * S + x] = 9
# guardrail posts on the right shoulder, far to near
for k in range(4):
    y = 96 + k * 22
    half = 5 + int((y - 88) * 60.0 / (S - 88))
    x = CX + half + 8
    for dy in range(-6 - k, 2):
        for dx in range(-1, 3):
            if inside(x + dx, y + dy):
                img[(y + dy) * S + x + dx] = 14


def disc(cx, cy, r, c):
    for y in range(max(0, cy - r - 1), min(S, cy + r + 2)):
        for x in range(max(0, cx - r - 1), min(S, cx + r + 2)):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r * r + r and inside(x, y):
                img[y * S + x] = c


# the rival, ahead, blue; the kid's car, near, red
disc(CX - 16, 122, 11, 13)
disc(CX - 16, 116, 5, 12)
disc(CX + 5, 160, 15, 13)
disc(CX + 5, 160, 14, 10)
disc(CX + 5, 151, 6, 12)
disc(CX - 2, 165, 2, 9)
disc(CX + 12, 165, 2, 9)
# the speed arc, gold, over the top with its gap at 12 o'clock
for i in range(-11, 12):
    if abs(i) < 3:
        continue
    a = i * 0.075
    x = CX + int(95 * math.sin(a))
    y = CY - int(95 * math.cos(a))
    disc(x, y, 4, 15)

raw = b"".join(b"\x00" + bytes(img[y * S:(y + 1) * S]) for y in range(S))


def chunk(tag, data):
    c = struct.pack(">I", len(data)) + tag + data
    return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


png = (b"\x89PNG\r\n\x1a\n"
       + chunk(b"IHDR", struct.pack(">IIBBBBB", S, S, 8, 3, 0, 0, 0))
       + chunk(b"PLTE", b"".join(bytes(p) for p in PAL))
       + chunk(b"tRNS", bytes([0] + [255] * 15))
       + chunk(b"IDAT", zlib.compress(raw, 9))
       + chunk(b"IEND", b""))

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "icon.png")
with open(out, "wb") as f:
    f.write(png)
print(f"icon.png: {len(png)} bytes")
