# Prompt template: en_walk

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
| init | `init/en_walk.png` | the local pass's picked picture on the sheet's canvas |
| seed | seed_base + 10 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6010 | the local pass, quality `fast` |
| kokon route | `generate_image` from the text | the text route first; the zone sketch when it keeps breaking the layout (`mvp.sketch_route: fallback`) |

## Prompt body
Top-down mechanical ant enemy sprite ("walker") for a pixel-art tower defence game. Six-legged mechanical insect facing downwards, centered on transparent background.

SILHOUETTE & ANATOMY:
- Head facing directly downward (south): prominent pincer mandibles.
- Thorax and segmented pointed abdomen.
- 6 thin jointed mechanical insect legs spread symmetrically at sides.
- Clean 1px dark ink outline around all limbs and body sections.

ANIMATION ({frames}-frame walk cycle, horizontal sprite sheet):
- Looping walk sequence: legs alternate stepping in counter-phase across frames; mandibles close inward on passing frames and open on step frames.

STYLE: Top-down 16-bit pixel art, crisp pixel grid, flat color fills, hard edges, no anti-aliasing, no gradients, no glow.

PALETTE:
- Rusty carapace: mid rust #7B3C00, light carapace #BD7D39, highlight accents #FFBE83, shadow #5A3010
- Shading & joints: warm dark #4A2831
- Eyes: tiny white dots #FFFFFF
- Outline: ink #290818

FORMAT: Sprite sheet of {frames} equal {cell}x{cell} frames in a single row ({width}x{height} total sheet), transparent background.

## Sketch
`art/mvp/sketches/en_walk.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`),
the silhouette's parts in flat colour on magenta: the outline, the body, its lit top, its accent.
The sheet takes the sketch route when the text route keeps breaking the layout. Its legend, a
line a colour - the colour, the part, what it becomes - is `mvp.legend` of this sheet in
`sheets.json`.

## Kokon prompt
Call: `generate_image` from the text, quality `fast`, aspect 1:1, seed 6010.

    Bold and simple shapes, flat colour fills: a top-down mechanical ant enemy seen from directly above, head pointing down, with pincer mandibles, a thorax and a segmented pointed abdomen, rusty carapace in mid rust with light rust highlights and dark rust shadows, six thin jointed mechanical legs spread symmetrically at the sides, two tiny white eye dots, drawn on a plain flat magenta background, a single object, centred, filling the frame with a narrow even margin, every shape a flat colour with hard edges and a crisp dark ink outline. Clean 16-bit pixel art on a crisp square pixel grid, no text.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body> --size 32x32 --init init/en_walk.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8010 --out variants/en_walk/v0.png --raw variants/en_walk/v0.json

    # -> variants/en_walk/v0.png: the pose, the sprite route


    python .zcode/skills/pixellab-render/scripts/pixlab.py animate --first-frame variants/en_walk/v0.png --description-file <the body's motion>
        --frames 8 --direction south --view "high top-down" --subject <the body's subject>
        --pose <the body's stance> --seed 8050 --out-dir variants/en_walk/clip0 --wait 480
    # -> variants/en_walk/clip0/: the input and eight frames; the finishing keeps the ones that pass
    #    the cycle checks

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| - | not generated | - | - | current body |
