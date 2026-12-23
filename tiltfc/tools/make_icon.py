#!/usr/bin/env python
"""The launcher icon: the street court seen from above - sandstone, curb, asphalt with
the centre circle, the teal shirt's kid on the ball - drawn once, packed small."""
import math
import os
import struct
import zlib

S = 210
CX = CY = S // 2

PAL = [
    (0, 0, 0), (232, 199, 145), (205, 166, 108), (217, 211, 197), (79, 91, 103), (241, 237, 226),
    (127, 220, 207), (46, 138, 128), (30, 58, 54), (59, 42, 32), (251, 251, 247), (60, 60, 56),
    (242, 182, 50), (156, 116, 18), (240, 115, 94),
]
# 0 transp, 1 pave, 2 joint, 3 curb, 4 asphalt, 5 chalk, 6 teal shirt, 7 teal edge, 8 teal ink,
# 9 hair, 10 ball, 11 ball edge, 12 sun, 13 sun edge, 14 coral

img = bytearray(S * S)


def disc(cx, cy, r, c):
    for y in range(max(0, cy - r - 1), min(S, cy + r + 2)):
        for x in range(max(0, cx - r - 1), min(S, cx + r + 2)):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r * r + r:
                img[y * S + x] = c


def ring(cx, cy, r_out, r_in, c):
    for y in range(max(0, cy - r_out - 1), min(S, cy + r_out + 2)):
        for x in range(max(0, cx - r_out - 1), min(S, cx + r_out + 2)):
            d2 = (x - cx) ** 2 + (y - cy) ** 2
            if r_in * r_in <= d2 <= r_out * r_out + r_out:
                img[y * S + x] = c


disc(CX, CY, 103, 1)          # the sandstone
for y in range(S):            # its joints, a running bond
    if (y // 18) % 2 == 0 and (y % 18) < 1:
        for x in range(S):
            if img[y * S + x] == 1:
                img[y * S + x] = 2
for y in range(S):
    for x in range(S):
        if img[y * S + x] == 1 and ((x + (24 if (y // 18) % 2 else 0)) % 24) < 1:
            img[y * S + x] = 2
ring(CX, CY, 88, 82, 3)       # the curb
disc(CX, CY, 82, 4)           # the asphalt
ring(CX, CY, 80, 77, 5)       # the touchline
ring(CX, CY, 34, 31, 5)       # the centre circle
disc(CX, CY, 2, 5)            # the spot
# the kid, top view, just below the circle, on the ball
disc(CX, CY + 44, 17, 7)      # shirt edge
disc(CX, CY + 44, 15, 6)
disc(CX, CY + 30, 9, 7)       # the head's edge
disc(CX, CY + 30, 7, 9)       # hair
disc(CX, CY + 60, 8, 11)      # the ball
disc(CX - 2, CY + 58, 2, 12)  # its patch
# the sun's ring round the kid
ring(CX, CY + 44, 24, 21, 13)
ring(CX, CY + 44, 20, 19, 12)
# a coral shirt at the top right, pressing
disc(CX + 52, CY - 40, 16, 14)
disc(CX + 52, CY - 55, 9, 7)
disc(CX + 52, CY - 55, 7, 9)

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
