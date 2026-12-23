#!/usr/bin/env python
"""The launcher icon: the tray seen from above - walnut rim, maple band, striped felt,
the cream marble and the brass goalposts - drawn once, packed small (the launcher
caps an icon at 4096 bytes)."""
import math
import os
import struct
import sys
import zlib

S = 210
CX = CY = S // 2


def px(x, y):
    return 0 <= x < S and 0 <= y < S


img = bytearray(S * S)  # palette indices

# palette: 0 transparent, 1 walnut edge, 2 walnut, 3 maple, 4 maple dark, 5 felt a, 6 felt b,
# 7 chalk, 8 brass, 9 brass dark, 10 ball, 11 ball shade, 12 pentagon, 13 net dark, 14 star brass
PAL = [
    (0, 0, 0), (62, 38, 21), (90, 58, 34), (227, 189, 131), (201, 158, 98),
    (47, 125, 79), (58, 142, 92), (239, 231, 210), (217, 164, 65), (166, 122, 36),
    (247, 242, 230), (214, 205, 184), (42, 36, 32), (28, 46, 34), (242, 207, 122),
]


def disc(cx, cy, r, c):
    for y in range(max(0, cy - r - 1), min(S, cy + r + 2)):
        for x in range(max(0, cx - r - 1), min(S, cx + r + 2)):
            d2 = (x - cx) ** 2 + (y - cy) ** 2
            if d2 <= r * r + r:
                img[y * S + x] = c


def ring(cx, cy, r_out, r_in, c):
    for y in range(max(0, cy - r_out - 1), min(S, cy + r_out + 2)):
        for x in range(max(0, cx - r_out - 1), min(S, cx + r_out + 2)):
            d2 = (x - cx) ** 2 + (y - cy) ** 2
            if r_in * r_in <= d2 <= r_out * r_out + r_out:
                img[y * S + x] = c


disc(CX, CY, 103, 1)          # walnut edge
disc(CX, CY, 100, 2)          # walnut
ring(CX, CY, 90, 82, 3)       # maple band
ring(CX, CY, 82, 80, 4)       # band shade
disc(CX, CY, 80, 5)           # felt
for y in range(S):            # the felt's stripes
    if ((y // 19) % 2) and px(0, y):
        for x in range(S):
            d2 = (x - CX) ** 2 + (y - CY) ** 2
            if d2 <= 78 * 78:
                img[y * S + x] = 6
ring(CX, CY, 78, 76, 7)       # the touchline
disc(CX, CY + 8, 34, 7)       # the centre circle
disc(CX, CY + 8, 32, 5 if ((CY + 8) // 19) % 2 == 0 else 6)
disc(CX, CY + 8, 3, 7)        # the kick-off spot
disc(CX - 55, CY - 38, 9, 8)  # a star pad
# the goal: a net block at the top rim, between the posts
net_x0, net_x1, net_y0, net_y1 = CX - 34, CX + 34, CY - 100, CY - 68
for y in range(net_y0, net_y1):
    for x in range(net_x0, net_x1):
        if (x - CX) ** 2 + (y - CY) ** 2 <= 100 * 100:
            img[y * S + x] = 13
            if (x - net_x0) % 8 == 0 or (y - net_y0) % 8 == 0:
                img[y * S + x] = 3
disc(CX - 36, net_y1 - 2, 6, 9)   # the posts
disc(CX + 36, net_y1 - 2, 6, 9)
disc(CX - 36, net_y1 - 2, 4, 8)
disc(CX + 36, net_y1 - 2, 4, 8)
disc(CX, CY + 52, 13, 11)         # the marble, shade then face
disc(CX - 1, CY + 51, 12, 10)
for i in range(5):                # its pentagon
    a = -math.pi / 2 + i * 2 * math.pi / 5
    x = CX + int(round(math.cos(a) * 5))
    y = CY + 52 + int(round(math.sin(a) * 5))
    disc(x, y, 2, 12)
disc(CX - 5, CY + 46, 2, 0)       # its shine (punch back out)
disc(CX - 5, CY + 46, 2, 10)

# --- pack: 8-bit palette PNG, deflate level 9 ---
raw = b"".join(b"\x00" + bytes(img[y * S:(y + 1) * S]) for y in range(S))


def chunk(tag, data):
    c = struct.pack(">I", len(data)) + tag + data
    return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


png = (b"\x89PNG\r\n\x1a\n"
       + chunk(b"IHDR", struct.pack(">IIBBBBB", S, S, 8, 3, 0, 0, 0))
       + chunk(b"PLTE", b"".join(bytes(p) for p in PAL))
       + chunk(b"tRNS", bytes([0] + [255] * 14))
       + chunk(b"IDAT", zlib.compress(raw, 9))
       + chunk(b"IEND", b""))

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "icon.png")
with open(out, "wb") as f:
    f.write(png)
print(f"icon.png: {len(png)} bytes")
