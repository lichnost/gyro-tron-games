# Prompt template: bg_meadow

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

The layout the template draws to is the baked-bracket one: the bracket sheet is baked
in at (70, 184) by the finishing (`bake` in `picks.json`), the footing sits on the
pivot (116, 164) - moved there by the `hand/bg_meadow.png` overlay when a draft drew
it low - and the rim is dressed laconic: the meadow's border is a ring of stones, the
calm disc is dressed laconic, low contrast.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 236 | 233 is not divisible by 4; the crop takes it to 233 |
| height | 236 |  |
| frames | 1 | 1x233x233 after the crop |
| no_background | false |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | the local pass's picked picture on the sheet's canvas | a render call sends a JPEG copy at quality 80, which keeps the rim's detail within the request budget |
| seed | seed_base + 0 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6400 | the local pass, quality `fast` |
| kokon route | `edit_image` of the zone sketch | the sketch route from the first call (`mvp.sketch_route: always` in the manifest) |

## Prompt body
The brief of the sketch route, in the words of the sketch's legend:

Turn this flat colour layout sketch into a 16-bit pixel art game ground, a meadow seen directly from above, filling the whole square frame. Turn this flat colour layout sketch into a 16-bit pixel art game ground, a meadow seen directly from above, filling the whole square frame. The dark green disc in the middle becomes the calm disc, where the sprites walk: open lawn dressed laconic - sparse faint grass tufts and a few tiny pale wildflower dots, low contrast, kept clear of the footing; taller dressing - bushes, stones - may also stand right at the disc's outer edge, which the round watch display does not show, but never as a continuous hedge ring around the disc. The lighter green area around it, out to every corner, becomes the same green meadow ground, dressed laconic with grass clumps, wildflowers, bushes and stones out to every corner; the green ground runs to every edge of the picture, no frame or border ring. The brown disc low inside the green disc becomes the turret's footing: a round patch of worn earth where the turret stands. The grey strip at the bottom centre becomes plain flat meadow ground - the weapon rack is drawn there later by the game, it is not drawn into this picture. Keep the composition and the subjects unchanged.

## Sketch
`art/mvp/sketches/background.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`), flat colour
blocks on the game's geometry. The ground's zones: the calm disc, the rim out to every corner, the footing, the HUD
band and the rack. Its legend, a line a colour - the colour, the zone, what it becomes - is `mvp.legend` of this
sheet in `sheets.json`; every sentence of the prompt body that says what a zone becomes has a line there.

## Kokon prompt
Call: `edit_image` of the zone sketch `art/mvp/sketches/background.png`, quality `fast`, aspect 1:1, seed 6400 (picked i5).

    Turn this flat colour layout sketch into a 16-bit pixel art game ground, a meadow seen directly from above, filling the whole square frame. Turn this flat colour layout sketch into a 16-bit pixel art game ground, a meadow seen directly from above, filling the whole square frame. The dark green disc in the middle becomes the calm disc, where the sprites walk: open lawn dressed laconic - sparse faint grass tufts and a few tiny pale wildflower dots, low contrast, kept clear of the footing; taller dressing - bushes, stones - may also stand right at the disc's outer edge, which the round watch display does not show, but never as a continuous hedge ring around the disc. The lighter green area around it, out to every corner, becomes the same green meadow ground, dressed laconic with grass clumps, wildflowers, bushes and stones out to every corner; the green ground runs to every edge of the picture, no frame or border ring. The brown disc low inside the green disc becomes the turret's footing: a round patch of worn earth where the turret stands. The grey strip at the bottom centre becomes plain flat meadow ground - the weapon rack is drawn there later by the game, it is not drawn into this picture. Keep the composition and the subjects unchanged.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py to-pixelart --image init/bg_meadow.png --size 236x236 --out-size 236x236 --fixer
        --init-strength 300 --seed 8400 --out variants/bg_meadow/v0.png --raw variants/bg_meadow/v0.json
    # -> variants/bg_meadow/v0.png: the faithful conversion, the background route

A retry changes one thing: the strength by 100 (200 or 400) or the seed by 100. A draft whose
field sits outside its luminance band and must not keep its tone takes the fallback route, on a
JPEG copy of the draft at quality 80:

    python .zcode/skills/pixellab-render/scripts/pixlab.py edit-pixen --image init/bg_meadow.jpg --description "<a short brief saying what to keep>"
        --with-background --seed 8400 --out variants/bg_meadow/vF0.png --raw variants/bg_meadow/vF0.json
    # -> variants/bg_meadow/vF0.png: the reinterpretation route

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| 2026-12-14 | bg_meadow | kokon `edit_image` of the sketch | 6400 | the body (picked i5) |
| 2026-12-14 | bg_meadow | to-pixelart | 8400 | the body, from `init/bg_meadow.png` |

