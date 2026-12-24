# Prompt template: en_run

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 32 | a strip of 48 does not align to the 16px cells; one posed 32x32 sprite, then the frames are placed into the cells |
| height | 32 | the pose canvas; the frames come back on the same canvas |
| cell | 16 |  |
| frames | 3 |  |
| no_background | true |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | `init/en_run.png` | the local pass's picked picture on the sheet's canvas |
| seed | seed_base + 11 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6011 | the local pass, quality `fast` |
| kokon route | `generate_image` from the text | the text route first; the zone sketch when it keeps breaking the layout (`mvp.sketch_route: fallback`) |

## Prompt body
Top-down fast runner fly sprite ("runner") for a pixel-art tower defence game. Small
streamlined fly facing downwards, centered on transparent background.

SILHOUETTE & ANATOMY:
- Round plump thorax with a compact head, facing directly downward (south).
- Two broad pale wings spread wide to the sides, angled back for speed.
- Thin dark legs tucked beneath the body.
- Large pale compound eyes touching at the front (top of the sprite).
- Clean 1px dark ink outline around body, wings and limbs.

ANIMATION ({frames}-frame run cycle, horizontal sprite sheet):
- Rapid buzzing loop: body holds steady and aligned downward while the two wings
  alternate through blurred sweep poses (up-swept, flat, down-swept).

STYLE: Top-down 16-bit pixel art, crisp pixel grid, flat color fills, hard edges, no anti-aliasing, no gradients, no glow.

PALETTE:
- Thorax: black-gray, a dark gray #414441 body with a charcoal #313131 under-shadow, a lighter gray #737573 back plate and a pale gray #BDBABD sheen stripe along the spine
- Wings: translucent pale #E6FAFF with a pale-blue sheen and a #BDFFFF glint
- Eyes: tiny white dots #FFFFFF
- Outline: ink #290818

FORMAT: Sprite sheet of {frames} equal {cell}x{cell} frames in a single row ({width}x{height} total sheet), transparent background.

## Sketch
`art/mvp/sketches/en_run.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`),
the silhouette's parts in flat colour on magenta: the outline, the body, its lit top, its accent.
The sheet takes the sketch route when the text route keeps breaking the layout. Its legend, a
line a colour - the colour, the part, what it becomes - is `mvp.legend` of this sheet in
`sheets.json`.

## Kokon prompt
Call: `generate_image` from the text, quality `fast`, aspect 1:1, seed 6011.

    Bold and simple shapes, flat colour fills: a top-down fast fly enemy seen from directly above, head pointing down, a small streamlined fly in black and gray tones, a round plump dark-gray thorax with a lighter gray back plate and a pale gray sheen stripe along the spine, a compact head with two large pale compound eyes touching at the front, two broad pale wings spread wide to the sides angled backwards for speed, thin dark legs tucked beneath the body, drawn on a plain flat magenta background, a single object, centred, filling the frame with a narrow even margin, every shape a flat colour with hard edges and a crisp dark ink outline. Clean 16-bit pixel art on a crisp square pixel grid, no text.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body> --size 32x32 --init init/en_run.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8011 --out variants/en_run/v0.png --raw variants/en_run/v0.json

    # -> variants/en_run/v0.png: the pose, the sprite route


    python .zcode/skills/pixellab-render/scripts/pixlab.py animate --first-frame variants/en_run/v0.png --description-file <the body's motion>
        --frames 8 --direction south --view "high top-down" --subject <the body's subject>
        --pose <the body's stance> --seed 8051 --out-dir variants/en_run/clip0 --wait 480
    # -> variants/en_run/clip0/: the input and eight frames; the finishing keeps the ones that pass
    #    the cycle checks

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| - | not generated | - | - | current body |
