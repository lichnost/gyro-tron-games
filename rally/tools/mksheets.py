#!/usr/bin/env python3
"""Build rally's sprite sheets out of the Porthole Rally sources.

Parses the auto-generated art headers of apps/porthole/games/racing (pictures.h,
skyline0-3.h): every pic is an index array into one shared RGB565 palette. The
named pics are repacked into the sheets the Gyro-Tron port loads from assets/,
one RGBA PNG per sheet, frames side by side, every frame bottom-centre aligned
(the way the game anchors things on the road).

Usage: python mksheets.py <porthole>/apps/porthole/games/racing <rally>/assets
"""
import re
import struct
import sys
import zlib
from pathlib import Path


def parse_headers(game_dir: Path):
    arrays, palettes, pics = {}, {}, {}
    for name in ["pictures.h", "skyline0.h", "skyline1.h", "skyline2.h", "skyline3.h"]:
        text = (game_dir / name).read_text()
        for m in re.finditer(r"uint16_t (PAL_\w+)\[\]\s*=\s*\{([^}]*)\}", text):
            palettes[m.group(1)] = [int(v, 0) for v in m.group(2).split(",")]
        for m in re.finditer(r"uint8_t (\w+)\[\]\s*=\s*\{([^}]*)\}", text):
            arrays[m.group(1)] = [int(v, 0) for v in m.group(2).split(",")]
        for m in re.finditer(r"Pic (\w+)\{(\d+),\s*(\d+),(\w+),(PAL_\w+)\}", text):
            pics[m.group(1)] = (int(m.group(2)), int(m.group(3)), m.group(4), m.group(5))
    return arrays, palettes, pics


def to_rgb(c565: int):
    r = ((c565 >> 11) & 31) * 255 // 31
    g = ((c565 >> 5) & 63) * 255 // 63
    b = (c565 & 31) * 255 // 31
    return r, g, b


def frame(pic, arrays, palettes):
    w, h, px_name, pal_name = pic
    px, pal = arrays[px_name], palettes[pal_name]
    out = [(0, 0, 0, 0)] * (w * h)
    for i, c in enumerate(px[: w * h]):
        if c:
            out[i] = (*to_rgb(pal[c]), 255)
    return w, h, out


def compose(frames, fw, fh):
    """frames: list of (w, h, pixels); bottom-centre aligned into fw x fh slots."""
    stride = fw * len(frames)   # the sheet's own row width: a frame is a column block of it
    sheet = [(0, 0, 0, 0)] * (stride * fh)
    for n, (w, h, px) in enumerate(frames):
        x0 = (fw - w) // 2
        y0 = fh - h
        for y in range(h):
            for x in range(w):
                sheet[(y0 + y) * stride + n * fw + x0 + x] = px[y * w + x]
    return sheet


def write_png(path: Path, w, h, pixels):
    raw = b"".join(b"\x00" + bytes(v for px in pixels[y * w:(y + 1) * w] for v in px) for y in range(h))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    )


def emit(path, frames, fw=None, fh=None, remap=None):
    if fw is None:
        fw = max(w for w, _, _ in frames)
    if fh is None:
        fh = max(h for _, h, _ in frames)
    px = compose(frames, fw, fh)
    if remap is not None:
        px = [remap[p] if p[3] else (0, 0, 0, 0) for p in px]
    write_png(path, fw * len(frames), fh, px)
    print(f"{path.name}: {len(frames)} frames {fw}x{fh}")


def build_remap(sheets, limit=170):
    """One shared palette for every sheet: the canvas holds 256 entries and the
    game needs a few of its own. Keep the most frequent colours verbatim, fold the
    long tail of near-duplicates into the nearest survivor."""
    counts = {}
    for _name, frames, _fw, _fh in sheets:
        for _w, _h, px in frames:
            for p in px:
                if p[3]:
                    counts[p] = counts.get(p, 0) + 1
    keep = sorted(counts, key=counts.get, reverse=True)[:limit]
    print(f"palette: {len(counts)} colours -> {len(keep)}")
    return {p: (min(keep, key=lambda k: sum((a - b) ** 2 for a, b in zip(p[:3], k[:3])))) for p in counts}


def main():
    game_dir, out_dir = Path(sys.argv[1]), Path(sys.argv[2])
    out_dir.mkdir(parents=True, exist_ok=True)
    arrays, palettes, pics = parse_headers(game_dir)

    # Cars: CAR[frame][paint], frames straight/left/right, paints 0..3 (stock red, then the rivals).
    car_frames = [[f"CAR{n}", f"CAR{n}_L", f"CAR{n}_R"] for n in range(4)]
    car_order = [car_frames[p][f] for f in range(3) for p in range(4)]
    sheets = [
        ("cars.png", [frame(pics[n], arrays, palettes) for n in car_order], None, None),
        # Bottom-centre aligned so the anchor survives padding.
        ("obstacles.png", [frame(pics[n], arrays, palettes) for n in ["ROCK", "CRATES", "SNOWBLOCK", "BARRIER"]], 30, 24),
        ("props.png", [frame(pics[n], arrays, palettes) for n in
                       ["CACTUS", "SPIRE", "PYLON", "DRUMS", "PINE", "CHEVRON", "LAMP", "NEON"]], 32, 64),
        ("pickups.png", [frame(pics[n], arrays, palettes) for n in ["BOOST", "ROCKET"]], 16, 20),
        ("fx.png", [frame(pics[n], arrays, palettes) for n in ["MISSILE", "PUFF"]], 18, 14),
        ("clouds.png", [frame(pics["CLOUDS"], arrays, palettes)], None, None),
        ("sky.png", [frame(pics[f"BG{t}"], arrays, palettes) for t in range(4)], 320, 99),
    ]
    remap = build_remap(sheets)
    for name, frames, fw, fh in sheets:
        emit(out_dir / name, frames, fw, fh, remap)


if __name__ == "__main__":
    main()
