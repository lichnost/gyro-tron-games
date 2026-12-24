# Prompt template: icons

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 32 | per icon; the 64x16 two-icon strip does not split into halves, so each icon is its own call, downscaled to the 16x16 cell |
| height | 32 | 16x16 alone is under the 1024 px area floor |
| cell | 16 |  |
| frames | 2 |  |
| no_background | true |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | `init/icons.png` | the local pass's picked picture on the sheet's canvas |
| seed | seed_base + 8 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6008 | the local pass, quality `fast` |
| kokon route | `generate_image` from the text | the text route first; the zone sketch when it keeps breaking the layout (`mvp.sketch_route: fallback`) |

## Prompt body
Weapon selection panel icons sprite for a pixel-art tower defence game. Two distinct mechanical weapon silhouettes in steel plates, centered on transparent backgrounds.

FRAMES & SILHOUETTES:
- Frame 0 (Machine Gun): compact barrel with dark body, red heat muzzle tip, grip, and two cooling heat slits.
- Frame 1 (Cannon): heavy fat artillery tube, wide breech block, and reinforced muzzle ring.
- Clean 1px dark ink outline around each weapon shape, readable at 16x16 size.

STYLE: 16-bit pixel art, crisp pixel grid, flat color fills, hard edges, no anti-aliasing, no gradients, no drop shadows.

PALETTE:
- Metal body: steel mid #52718B, steel shadow #395573, steel light #6A9DC5, steel shine #ACC6E6
- Machine gun muzzle tip: alarm red #FF6162
- Outline: ink #290818

FORMAT: Sprite sheet of {frames} equal {cell}x{cell} frames in a single row ({width}x{height} total sheet), transparent background.

## Sketch
`art/mvp/sketches/icons.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`),
the silhouette's parts in flat colour on magenta: the outline, the body, its lit top, its accent.
The sheet takes the sketch route when the text route keeps breaking the layout. Its legend, a
line a colour - the colour, the part, what it becomes - is `mvp.legend` of this sheet in
`sheets.json`.

## Kokon prompt
Call: `generate_image` from the text, quality `fast`, aspect 2:1, seed 6008.

    Two distinct mechanical weapon icons for a pixel-art game, seen from above: a compact machine gun with a dark steel body, a red-hot muzzle tip, a grip and two cooling slits; a heavy cannon with a fat barrel, a wide breech block and a reinforced muzzle ring. Steel grey with light steel edges, a crisp dark ink outline around each. 2 separate items in one horizontal row, evenly spaced, all the same size, each centred in its own square slot, on a plain flat magenta background. Clean 16-bit pixel art on a crisp square pixel grid, flat colour fills, hard edges, no text.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body> --size 64x32 --init init/icons.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8008 --out variants/icons/v0.png --raw variants/icons/v0.json

    # -> variants/icons/v0.png

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| - | not generated | - | - | current body |
