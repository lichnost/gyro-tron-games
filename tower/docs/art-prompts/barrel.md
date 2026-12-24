# Prompt template: barrel

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call. The sheet is a pivoting part: it is drawn with its pivot at
the canvas centre and never cropped or centred by the finishing.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 32 | the sheet's canvas; the pivot (16, 16) is the breech the game turns the barrel about |
| height | 32 |  |
| cell | 32 |  |
| frames | 1 |  |
| no_background | true |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | `init/barrel.png` | the local pass's picked picture on the sheet's canvas |
| seed | seed_base + 16 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6116 | the local pass, quality `fast` |
| kokon route | `edit_image` of the zone sketch | the sketch route from the first call (`mvp.sketch_route: always` in the manifest) |

## Prompt body
Top-down cannon barrel game sprite for a pixel-art tower defence game, seen from directly above and pointing north, centred on a transparent 32x32 canvas with its round breech at the canvas centre. One straight steel barrel with a light left edge, a dark right edge and a wide dark muzzle brake with two slots at the tip, a round dark steel breech at the bottom. Steel mid #52718B, steel light #6A9DC5, steel shadow #395573, outline ink #290818. Clean 16-bit pixel art, crisp pixel grid, flat color fills, hard edges, no anti-aliasing, no gradients.

## Sketch
`art/mvp/sketches/barrel.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`), flat colour blocks
on the game's geometry. The barrel's zones: the barrel with its lit edge, the muzzle brake with its two slots, the
breech on the canvas centre. Its legend, a line a colour - the colour, the zone, what it becomes - is `mvp.legend`
of this sheet in `sheets.json`; every sentence of the prompt body that says what a zone becomes has a line there.

## Kokon prompt
Call: `edit_image` of the zone sketch `art/mvp/sketches/barrel.png`, quality `fast`, aspect 1:1, seed 6116.

    Turn this flat layout sketch into a top-down cannon barrel sprite for a pixel-art game: a round dark steel breech and one straight steel barrel pointing up out of it, with a light left edge, a dark right edge and a dark muzzle brake with two slots at the tip. Keep the magenta background flat and unchanged, and keep every shape exactly where the sketch has it and the same size, the barrel perfectly straight and centred on the vertical line through the middle. Clean 16-bit pixel art on a crisp square pixel grid, flat colour fills, hard edges, a crisp dark ink outline around every shape, no text. Keep the composition and the subjects unchanged.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body> --size 32x32 --init init/barrel.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8016 --out variants/barrel/v0.png --raw variants/barrel/v0.json

    # -> variants/barrel/v0.png

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| - | not generated | - | - | current body |
