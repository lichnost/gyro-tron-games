"""The MVP set of this game's art: a placeholder and a zone sketch for every sheet the
manifest gives an `mvp` block.

    python games/tower/art/mvp/draw.py            # every sheet
    python games/tower/art/mvp/draw.py barrel fx  # some of them

A sheet is one set of shapes, drawn twice: at scale 1 in the palette roles of `mvp.fill`
(the placeholder: the finished sheet's format, size and file name, the picture the game
loads until the final sheet exists) and at a larger scale in the colours of `mvp.legend`
(the sketch: flat colour zones on magenta, the layout picture the generation is given).
The shapes are this game's; the sizes, the frame counts, the pivots and the geometry come
from `docs/art-prompts/sheets.json`, so a change there moves the placeholder and the
final sheet together.
"""
import json
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = os.path.dirname(os.path.dirname(HERE))
MANIFEST = os.path.join(GAME, "docs", "art-prompts", "sheets.json")
OUT = {"placeholder": os.path.join(HERE, "placeholders"), "sketch": os.path.join(HERE, "sketches")}
SKETCH_SIDE = 932     # a sketch's long side, the size the local model was probed at
MAX_SKETCH_SCALE = 8
MAGENTA = "#FF00FF"   # what stays transparent in the finished sheet


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


class Pen:
    """Flat shapes on a base grid, every unit a block of `scale` pixels."""

    def __init__(self, width, height, scale, colours, ox=0, oy=0, a=None):
        if a is None:
            a = np.zeros((height * scale, width * scale, 4), dtype=np.uint8)
        self.a, self.s, self.colours = a, scale, colours
        x = (np.arange(a.shape[1]) + 0.5) / scale + ox
        y = (np.arange(a.shape[0]) + 0.5) / scale + oy
        self.X, self.Y = np.meshgrid(x, y)

    def at(self, ox, oy):
        """The same canvas with its origin moved: shapes are given in the moved frame."""
        return Pen(0, 0, self.s, self.colours, ox, oy, self.a)

    def _paint(self, mask, part):
        self.a[mask] = self.colours[part]

    def rect(self, x, y, w, h, part):
        m = (self.X >= x) & (self.X < x + w) & (self.Y >= y) & (self.Y < y + h)
        self._paint(m, part)

    def disc(self, cx, cy, r, part):
        self._paint((self.X - cx) ** 2 + (self.Y - cy) ** 2 <= r * r, part)

    def ellipse(self, cx, cy, rx, ry, part):
        self._paint(((self.X - cx) / rx) ** 2 + ((self.Y - cy) / ry) ** 2 <= 1, part)

    def ring(self, cx, cy, r_out, r_in, part):
        d = (self.X - cx) ** 2 + (self.Y - cy) ** 2
        self._paint((d <= r_out * r_out) & (d > r_in * r_in), part)

    def cut_corners(self, x, y, w, h, part="background"):
        """A rectangle that reads as a plate: its four corner units taken off."""
        for cx, cy in ((x, y), (x + w - 1, y), (x, y + h - 1), (x + w - 1, y + h - 1)):
            self.rect(cx, cy, 1, 1, part)


# --- the shapes, in base-grid units of the cell -----------------------------------------------

def bracket(p):
    """The weapon rack: drawn into `base` and into every background at the same place."""
    p.rect(0, 0, 92, 40, "ink")
    p.rect(1, 1, 90, 38, "plate")
    p.rect(13, 5, 26, 5, "ink")      # the two indicator slots: 5 rows, one spare over the
    p.rect(52, 5, 26, 5, "ink")      # 4 rows the game's pips take, 4 rows off the top edge
    p.rect(13, 13, 27, 19, "window")  # the two weapon windows: openings, the game draws into them
    p.rect(52, 13, 27, 19, "window")


def bracket_area(p):
    """The rack as the background sketch marks it: one plain plate, no slots or windows - the
    generation must not draw the rack, the finishing bakes it in."""
    p.rect(0, 0, 92, 40, "plate")


def tower(p):
    p.disc(13, 13, 12.5, "ink")
    p.disc(13, 13, 11.5, "plate")
    p.disc(13, 13, 7, "core")
    p.ring(13, 13, 4.5, 2.5, "glow")


def barrel(p):
    """A pivoting sheet: the breech sits on the canvas centre, the pivot the game turns about.
    The barrel is 4 units wide and symmetric about x = 16: a lit left edge, a shaded right edge."""
    p.rect(13, 0, 6, 4, "ink")           # the muzzle brake block
    p.rect(14, 1, 4, 2, "steel")
    p.rect(14, 1, 1, 2, "background")    # the muzzle brake's two slots
    p.rect(17, 1, 1, 2, "background")
    p.rect(13, 4, 6, 10, "ink")          # the barrel, out of the breech
    p.rect(14, 4, 4, 10, "steel")
    p.rect(14, 4, 1, 10, "light")
    p.rect(17, 4, 1, 10, "breech")       # the shaded right edge
    p.disc(16, 16, 7, "ink")
    p.disc(16, 16, 6, "breech")
    p.disc(15, 14.5, 2.5, "light")       # the breech's lit cap, upper left


def en_walk(p, f):
    """The walker, head-down: an ant machine, mandibles and a segmented abdomen."""
    lift = f % 2
    for i, x in enumerate((1, 20)):
        for j, y in enumerate((5, 9)):
            p.rect(x, y + 2 * ((i + j + lift) % 2), 3, 5, "ink")
    p.disc(12, 9, 8, "ink")
    p.disc(12, 9, 7, "shell")
    p.disc(12, 6, 2, "shell_light")
    p.disc(12, 15, 3.5, "ink")
    p.disc(12, 15, 2.5, "head")
    p.rect(10, 17, 2, 2, "ink")       # the mandibles, hanging from the head
    p.rect(13, 17, 2, 2, "ink")
    p.rect(10, 15, 1, 2, "light")
    p.rect(13, 15, 1, 2, "light")


def en_run(p, f):
    """The runner, a fly: a round thorax, two pale wings, thin legs tucked under."""
    flap = f % 2
    p.rect(1, 4 + flap, 5, 3, "ink")
    p.rect(10, 4 + flap, 5, 3, "ink")
    p.rect(2, 5 + flap, 3, 1, "wing")
    p.rect(11, 5 + flap, 3, 1, "wing")
    p.rect(5, 10, 1, 3, "ink")
    p.rect(10, 10, 1, 3, "ink")
    p.disc(8, 7, 4.5, "ink")
    p.disc(8, 7, 3.5, "shell")
    p.disc(8, 11, 2.5, "ink")
    p.disc(8, 11, 1.5, "head")


def en_brute(p, f):
    """The brute, a plated robot with a cyan visor, striding on two heavy legs."""
    step = f % 2
    p.rect(12, 23, 6, 13 - 2 * step, "ink")    # the legs alternate: one stands, one strides
    p.rect(22, 23, 6, 13 - 2 * (1 - step), "ink")
    p.rect(13, 24, 4, 11 - 2 * step, "leg")
    p.rect(23, 24, 4, 11 - 2 * (1 - step), "leg")
    p.rect(11, 8, 18, 17, "ink")
    p.cut_corners(11, 8, 18, 17)
    p.rect(12, 9, 16, 15, "plate")
    p.rect(12, 9, 16, 2, "shell_light")
    p.rect(15, 13, 10, 4, "ink")
    p.rect(16, 14, 8, 2, "visor")
    p.disc(20, 6, 4.5, "ink")
    p.disc(20, 6, 3.5, "shell_light")


def en_ember(p, f):
    """The ember, a smouldering coal beetle: a dark shell with hot cracks and six
    scuttling legs. The last two frames are charged: the cracks flare, the core goes white."""
    charged = f >= 2
    step = f % 2
    for i, x in enumerate((4, 17)):
        for j, y in enumerate((6, 12)):
            p.rect(x, y + 2 * ((i + j + step) % 2), 3, 2, "leg")
    p.disc(12, 11.5, 7.5, "ink")
    p.disc(12, 11.5, 6.5, "body")
    for x, y, w, h in ((11, 5, 1, 3), (11, 15, 1, 3), (6, 11, 3, 1), (15, 11, 3, 1)):
        p.rect(x, y, w, h, "flare" if charged else "crack")   # the four cracks
    p.disc(12, 11.5, 2.5, "core")
    if charged:
        p.disc(12, 11.5, 1, "eye")                      # the white-hot centre
    p.rect(10, 16, 1, 1, "eye")                         # the two eye dots at the front, south
    p.rect(14, 16, 1, 1, "eye")


def icon_gun(p):
    p.rect(1, 6, 14, 4, "ink")
    p.rect(2, 7, 12, 2, "steel")
    p.rect(2, 7, 10, 1, "light")
    p.rect(13, 7, 1, 2, "tip")
    p.rect(8, 10, 4, 5, "ink")
    p.rect(9, 10, 2, 4, "breech")


def icon_bomb(p):
    p.disc(7, 10, 5.5, "ink")
    p.disc(7, 10, 4.5, "breech")
    p.rect(5, 8, 2, 1, "light")
    p.rect(9, 4, 2, 2, "ink")
    p.rect(9, 3, 2, 1, "tip")


def fx(p, cell):
    """The frame sheet: an explosion that grows into smoke, two flash frames, the shell."""
    if cell <= 5:
        r = (2.5, 4.5, 6.5, 8.5, 8.5, 8)[cell]
        core = (4, 4, 3, 2, 0, 0)[cell]
        p.disc(10, 10, r, "smoke" if cell >= 4 else "fire")
        if cell == 5:
            p.disc(10, 10, 5, "ash")
        if core:
            p.disc(10, 10, core, "white")
    elif cell <= 7:
        if cell == 6:
            p.rect(6, 9, 8, 2, "white")
            p.rect(9, 6, 2, 8, "white")
        p.disc(10, 10, 3.5 if cell == 6 else 3, "white")
        p.disc(10, 10, 2 if cell == 6 else 1.5, "fire")
    elif cell == 14:
        p.rect(7, 8, 6, 5, "ink")
        p.rect(8, 9, 4, 3, "steel")
        p.rect(12, 9, 1, 3, "tip")


def launcher(p):
    """The game's emblem on its 70-unit lattice: a teal core with a white ring, one barrel up."""
    p.disc(35, 35, 34, "ink")
    p.disc(35, 35, 33, "meadow")
    p.ring(35, 35, 21, 17, "pale")
    p.disc(35, 35, 15, "ink")
    p.disc(35, 35, 14, "glow")
    p.rect(31, 4, 8, 32, "ink")
    p.rect(32, 5, 6, 30, "breech")
    p.rect(32, 5, 1, 30, "light")
    p.disc(35, 35, 8, "ink")
    p.disc(35, 35, 7, "breech")


def background(p, m, sketch=False):
    """The ground as its zones: the calm disc, the rim out to every corner, the footing - and
    the rack, marked as one plain area in the sketch, drawn in full into the placeholder."""
    sheet = m["sheets"][p.sheet]
    p.rect(0, 0, p.a.shape[1] / p.s, p.a.shape[0] / p.s, "rim")
    for zone in sheet["flat_zones"]:
        p.rect(*zone, "flat")
    cx, cy = sheet["field"]["centre"]
    p.disc(cx, cy, sheet["calm_radius"], "calm")
    ax, ay, ar = sheet["anchor"]["centre"][0], sheet["anchor"]["centre"][1], sheet["anchor"]["radius"]
    p.disc(ax, ay, ar, "anchor")
    bx, by = m["review"]["base"]
    (bracket_area if sketch else bracket)(p.at(-bx, -by))


# --- from a manifest entry to two pictures ----------------------------------------------------

SHAPES = {
    "tower": lambda p, f, m: tower(p),
    "barrel": lambda p, f, m: barrel(p),
    "base": lambda p, f, m: bracket(p),
    "icons": lambda p, f, m: (icon_gun if f == 0 else icon_bomb)(p),
    "en_walk": lambda p, f, m: en_walk(p, f),
    "en_run": lambda p, f, m: en_run(p, f),
    "en_brute": lambda p, f, m: en_brute(p, f),
    "en_ember": lambda p, f, m: en_ember(p, f),
    "fx": lambda p, f, m: fx(p, f),
    "icon": lambda p, f, m: launcher(p),
}


def grid(name, sheet):
    """The cells of a sheet in base units: (width, height, frame origins)."""
    cls, (cw, ch) = sheet["class"], sheet["cell"]
    if cls == "background":
        return cw, ch, [(0, 0)]
    if cls == "icon":
        return sheet["grid"], sheet["grid"], [(0, 0)]
    return cw * sheet["frames"], ch, [(i * cw, 0) for i in range(sheet["frames"])]


def picture(name, m, scale, colours, kind=None):
    """A sheet as one picture: every cell in its place, the frames in their order. `scale` is
    the pixels a unit of the sheet's own grid takes - the game's for a placeholder, a larger
    one for a sketch."""
    sheet = m["sheets"][name]
    w, h, origins = grid(name, sheet)
    p = Pen(w, h, scale, colours)
    p.sheet = name
    if sheet["class"] == "background":
        background(p, m, sketch=kind == "sketch")
    else:
        for f, (ox, oy) in enumerate(origins):
            SHAPES[name](p.at(-ox, -oy), f, m)
    return Image.fromarray(p.a, "RGBA")


def run(only):
    m = json.load(open(MANIFEST, encoding="utf-8"))
    done = False
    for name, sheet in m["sheets"].items():
        mvp = sheet.get("mvp")
        if not mvp or (only and name not in only):
            continue
        done = True
        w, h, _ = grid(name, sheet)
        game_scale = sheet.get("scale", 1)     # an icon is finished on a lattice, scaled
        sketch_scale = max(1, min(MAX_SKETCH_SCALE, SKETCH_SIDE // max(w, h)))
        # a part with the role null is a hole: transparent in the sheet, magenta in the sketch
        # a fill value is a hex colour or a top-level role name, whichever pins it down
        role = {part: rgb(v if v.startswith("#") else m["roles"][v]) + (255,) if v else (0, 0, 0, 0)
                for part, v in mvp["fill"].items()}
        placeholder = picture(name, m, game_scale, role)
        legend = {e["zone"]: rgb(e["colour"]) + (255,) for e in mvp["legend"]}
        sketch = picture(name, m, sketch_scale, legend, kind="sketch")
        for kind, im, scale, rel in (("placeholder", placeholder, game_scale, mvp["placeholder"]),
                                     ("sketch", sketch, sketch_scale, mvp["sketch"])):
            path = os.path.join(GAME, rel.replace("/", os.sep))
            os.makedirs(os.path.dirname(path), exist_ok=True)
            im.save(path, optimize=True)
            if kind == "placeholder" and sheet.get("max_bytes"):
                size = os.path.getsize(path)
                if size > sheet["max_bytes"]:
                    sys.exit(f"{rel}: {size} bytes, over the sheet's {sheet['max_bytes']}")
            print(f"{name:10} {kind:11} x{scale:<2} "
                  f"{im.size[0]}x{im.size[1]} {rel}")
    if not done:
        sys.exit("no sheet of the manifest carries an mvp block" + (f" named {only}" if only else ""))


if __name__ == "__main__":
    run(sys.argv[1:])
