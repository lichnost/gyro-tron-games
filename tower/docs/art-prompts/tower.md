# Prompt template: tower

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 32 | 26 is under the 1024 px area floor; placed centred in 26x26 |
| height | 32 |  |
| no_background | true |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | `init/tower.png` | the local pass's picked picture on the sheet's canvas |
| seed | seed_base + 6 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6006 | the local pass, quality `fast` |
| kokon route | `generate_image` from the text | the text route first; the zone sketch when it keeps breaking the layout (`mvp.sketch_route: fallback`) |

## Prompt body
Top-down circular turret base sprite for a pixel-art tower defence game. Static steel disc seen directly from above, centered on transparent background.

SILHOUETTE & ANATOMY:
- Circular steel disc base with concentric glowing teal core ring inset at the center.
- Clear bullseye / coin read: outer disc rim, flat metal plate, and glowing inner ring.
- Symmetrical, clean 1px dark ink outline #290818 around the outer disc.
- Top plate remains flat and clear (twin gun barrels are drawn dynamically over it in code).

STYLE: Top-down 16-bit pixel art, crisp pixel grid, flat color fills, hard edges, no anti-aliasing, no gradients, no drop shadows.

PALETTE:
- Outer disc & metal plates: steel mid #52718B, steel light #6A9DC5, steel shadow #395573, subtle steel shine highlight #ACC6E6
- Central core ring: glowing teal #39BEBD
- Outline: ink #290818

FORMAT: {width}x{height} pixels, 1 static frame, centered on transparent background.

## Sketch
`art/mvp/sketches/tower.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`),
the silhouette's parts in flat colour on magenta: the outline, the body, its lit top, its accent.
The sheet takes the sketch route when the text route keeps breaking the layout. Its legend, a
line a colour - the colour, the part, what it becomes - is `mvp.legend` of this sheet in
`sheets.json`.

## Kokon prompt
Call: `generate_image` from the text, quality `fast`, aspect 1:1, seed 6006.

    Bold and simple shapes, flat colour fills: a top-down circular turret base sprite, a static steel disc seen directly from above, filling the frame with a narrow even margin, drawn on a plain flat magenta background. The disc is a clear bullseye: a flat steel grey plate in exactly two flat grey tones, a thin dark ink outline around the outer rim, and a glowing teal ring inset at the centre. Symmetrical, no shading gradients, every shape a flat colour with hard edges. Clean 16-bit pixel art on a crisp square pixel grid, no text.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body> --size 32x32 --init init/tower.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8006 --out variants/tower/v0.png --raw variants/tower/v0.json

    # -> variants/tower/v0.png

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| - | not generated | - | - | current body |
