# Prompt template: en_ember

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 32 | a strip of 96 does not align to the 24px cells; one posed 32x32 sprite, then the frames are placed into the cells |
| height | 32 | the pose canvas; the frames come back on the same canvas |
| cell | 24 |  |
| frames | 4 |  |
| no_background | true |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | `init/en_ember.png` | the local pass's picked picture on the sheet's canvas |
| seed | seed_base + 13 | the render pass, base 8200 on this set; the local pass has its own line above |
| kokon seed | 6213 | the local pass, quality `fast` |
| kokon route | `generate_image` from the text | the text route first; the zone sketch when it keeps breaking the layout (`mvp.sketch_route: fallback`) |

## Prompt body
Top-down ember beetle enemy sprite for a pixel-art tower defence game. A smouldering
coal bug seen directly from above, facing downwards, centred on transparent background.

SILHOUETTE & ANATOMY:
- A dark round coal shell, near-black, with a smooth ink outline.
- Four short hot cracks in the shell, radiating from the centre like spokes: north,
  south, east and west.
- A hot glowing core at the shell's centre, the brightest spot.
- Six thin jointed legs, three a side, spread from under the shell.
- Two tiny white eye dots at the body's front edge (south).
- Clean 1px dark ink outline around the shell.

ANIMATION ({frames}-frame scuttle cycle, horizontal sprite sheet):
- Frames 0-1 (scuttle loop): the six legs step in counter-phase, alternating; the shell
  holds steady; the cracks stay dim orange.
- Frames 2-3 (charged state): the cracks flare bright hot yellow-orange, the core
  goes white-hot at its centre, about to burst.

STYLE: Top-down 16-bit pixel art, crisp pixel grid, flat color fills, hard edges, no anti-aliasing, no gradients, no glow bloom.

PALETTE:
- Shell: near-black coal #414441, legs warm dark #4A2831
- Cracks: smouldering orange #FF7D00, flaring fire #FFA539
- Core: hot yellow #FFEA4A, white-hot centre #FFFFFF
- Eyes: white dots #FFFFFF
- Outline: ink #290818

FORMAT: Sprite sheet of {frames} equal {cell}x{cell} frames in a single row ({width}x{height} total sheet), transparent background.

## Sketch
`art/mvp/sketches/en_ember.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`),
the silhouette's parts in flat colour on magenta: the outline, the shell, the cracks,
the core, the legs, the eyes. The sheet takes the sketch route when the text route
keeps breaking the layout. Its legend, a line a colour - the colour, the part, what it
becomes - is `mvp.legend` of this sheet in `sheets.json`.

## Kokon prompt
Call: `generate_image` from the text, quality `fast`, aspect 1:1, seed 6213.

    Bold and simple shapes, flat colour fills: a top-down smouldering coal beetle, a dark round shell seen directly from above with six thin legs sticking out at the sides, filling the frame with a narrow even margin, drawn on a plain flat magenta background. Four short hot orange cracks radiate from the shell's centre like spokes, a glowing hot yellow core sits at the centre, two tiny white eye dots sit side by side at the shell's front edge at the bottom of the picture, a thin dark ink outline wraps the shell. Symmetrical, no shading gradients, every shape a flat colour with hard edges. Clean 16-bit pixel art on a crisp square pixel grid, no text.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body> --size 32x32 --init init/en_ember.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8213 --out variants/en_ember/v0.png --raw variants/en_ember/v0.json

    # -> variants/en_ember/v0.png: the pose, the sprite route


    python .zcode/skills/pixellab-render/scripts/pixlab.py animate --first-frame variants/en_ember/v0.png --description-file <the body's motion>
        --frames 8 --direction south --view "high top-down" --subject <the body's subject>
        --pose <the body's stance> --seed 8253 --out-dir variants/en_ember/clip0 --wait 480
    # -> variants/en_ember/clip0/: the input and eight frames; the finishing keeps the ones that pass
    #    the cycle checks

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| 2026-12-14 | en_ember | kokon `generate_image` | 6213 | the Kokon prompt below (i1, pick) |
| 2026-12-14 | en_ember | pixflux | 8213 | the body above, from `init/en_ember.png` |
| 2026-12-14 | en_ember | animate | 8253 | the body's motion, south, 8 frames (clip0: the shell bounced) |
| 2026-12-14 | en_ember | animate | 8353 | the body's motion, south, 8 frames - retry clip, frames 0/1/3/4 |
