# Prompt template: en_brute

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 48 | a strip of 160 does not align to the 48px cells; one posed 48x48 sprite, then the frames are placed into the cells |
| height | 48 | the pose canvas; the frames come back on the same canvas |
| cell | 40 |  |
| frames | 4 |  |
| no_background | true |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | `init/en_brute.png` | the local pass's picked picture on the sheet's canvas |
| seed | seed_base + 12 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6012 | the local pass, quality `fast` |
| kokon route | `generate_image` from the text | the text route first; the zone sketch when it keeps breaking the layout (`mvp.sketch_route: fallback`) |

## Prompt body
Top-down heavy armored robot sprite ("brute") for a pixel-art tower defence game.
Massive broad striding robot in overlapping steel armor plates, facing downwards,
centered on transparent background.

SILHOUETTE & ANATOMY:
- Wide, bulky round-shouldered hull facing downward (south), a squat armored head
  merged into the shoulders.
- Heavy overlapping steel armor plates across the hull, dark narrow seams between
  plates, one pale worn plate edge per shoulder.
- Horizontal glowing cyan visor slit across the head.
- Two short thick piston legs peeking out beneath the hull rim, feet splayed.
- Clean 1px dark ink outline around outer perimeter.

ANIMATION ({frames}-frame stomp cycle, horizontal sprite sheet):
- Heavy stamping walk loop: hull heaves upward slightly on passing frames (frames 1 & 3)
  and settles with weight on even frames (0 & 2); the legs alternate a short stride.

STYLE: Top-down 16-bit pixel art, crisp pixel grid, flat color fills, hard edges, no anti-aliasing, no gradients.

PALETTE:
- Armor plates: steel night #081829, steel dark #395573, steel mid #52718B, steel light #6A9DC5, worn edges #ACC6E6
- Plate seams & shadow: warm dark #4A2831
- Visor: cyan bar #00FFFF, central visor glow dot #39BEBD
- Outline: ink #290818

FORMAT: Sprite sheet of {frames} equal {cell}x{cell} frames in a single row ({width}x{height} total sheet), transparent background.

## Sketch
`art/mvp/sketches/en_brute.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`),
the silhouette's parts in flat colour on magenta: the outline, the body, its lit top, its accent.
The sheet takes the sketch route when the text route keeps breaking the layout. Its legend, a
line a colour - the colour, the part, what it becomes - is `mvp.legend` of this sheet in
`sheets.json`.

## Kokon prompt
Call: `generate_image` from the text, quality `fast`, aspect 1:1, seed 6012.

    Bold and simple shapes, flat colour fills: a top-down heavy armoured robot enemy seen from directly above, head pointing down, a massive broad round-shouldered machine hull covered in overlapping steel armour plates in steel grey with light worn plate edges and dark narrow seams, a horizontal glowing cyan visor slit across the head, two short thick piston legs peeking out from under the hull, drawn on a plain flat magenta background, a single object, centred, filling the frame with a narrow even margin, every shape a flat colour with hard edges and a crisp dark ink outline. Clean 16-bit pixel art on a crisp square pixel grid, no text.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body> --size 48x48 --init init/en_brute.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8012 --out variants/en_brute/v0.png --raw variants/en_brute/v0.json

    # -> variants/en_brute/v0.png: the pose, the sprite route


    python .zcode/skills/pixellab-render/scripts/pixlab.py animate --first-frame variants/en_brute/v0.png --description-file <the body's motion>
        --frames 8 --direction south --view "high top-down" --subject <the body's subject>
        --pose <the body's stance> --seed 8052 --out-dir variants/en_brute/clip0 --wait 480
    # -> variants/en_brute/clip0/: the input and eight frames; the finishing keeps the ones that pass
    #    the cycle checks

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| - | not generated | - | - | current body |
