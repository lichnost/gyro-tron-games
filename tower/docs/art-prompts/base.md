# Prompt template: base

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

The bracket is baked into every background at (70, 184) by the finishing (`bake` in
`picks.json`); the game draws only the window contents over it. The sheet carries two
weapon windows (27x19 at (83, 197) and (122, 197) on the 233 canvas) and two indicator
slots (26x4 at (83, 188) and (122, 188)); the finishing's `fills` paint the openings
flat so the bake leaves holes the game draws into, and the hand overlay
(`hand/base.png`) cuts them on exact game pixels.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 92 | `{frames}` x `{cell}`, one row |
| height | 40 |  |
| no_background | true |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | `init/base.png` | the local pass's picked picture on the sheet's canvas |
| seed | seed_base + 7 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6107 | the local pass, quality `fast` |
| kokon route | `edit_image` of the zone sketch | the sketch route from the first call (`mvp.sketch_route: always` in the manifest) |

## Prompt body
Top-down steel weapon-rack plate for a gun turret in 16-bit pixel art: one wide low
plate of mid steel grey with a light steel bevel along its top edge and a dark shadow
along its bottom edge, a few dark rivets on the middle column and at both ends, two
rectangular window holes (27x19 game px at x 83 and x 122, y 197) and two thin
horizontal indicator slots (26x4 game px at y 188) above them, all four left empty.
SILHOUETTE: a single flat plate rounded at the corners, shaped to the bottom chord of
the round screen; the openings are cut clean through.

STYLE: Top-down 16-bit pixel art, crisp pixel grid, flat color fills, hard edges, no
anti-aliasing, no gradients, no ambient drop shadows.

PALETTE: steel mid #52718B, steel light bevels #6A9DC5, steel shadow #395573, dark
plate accents #414441, warm dark recesses #4A2831, outline #290818.

FORMAT: {width}x{height} pixels, 1 static frame, centred on transparent background.

## Sketch
`art/mvp/sketches/base.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`), flat colour blocks on
the game's geometry. The rack's zones: the plate, its outline, the two indicator slots, the two open windows. Its
legend, a line a colour - the colour, the zone, what it becomes - is `mvp.legend` of this sheet in `sheets.json`;
every sentence of the prompt body that says what a zone becomes has a line there.

## Kokon prompt
Call: `edit_image` of the zone sketch `art/mvp/sketches/base.png`, quality `fast`, aspect 1:1, seed 6107.

    Turn this flat layout sketch into a top-down steel weapon-rack plate for a gun turret in 16-bit pixel art: one wide low plate of mid steel grey with a light steel bevel along its top edge and a dark shadow along its bottom edge, a few dark rivets on the middle column and at both ends, two rectangular window holes shown as magenta and two thin horizontal slots above them shown as magenta, all four left empty. Keep the magenta background flat and unchanged, and keep every shape exactly where the sketch has it and the same size. Clean 16-bit pixel art on a crisp square pixel grid, flat colour fills, hard edges, a crisp dark ink outline around every shape, no text. Keep the composition and the subjects unchanged.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body> --size 92x40 --init init/base.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8007 --out variants/base/v0.png --raw variants/base/v0.json

    # -> variants/base/v0.png

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| - | not generated | - | - | current body |
