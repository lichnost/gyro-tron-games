# Prompt template: fx

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 20 | a 15-cell strip does not align; the explosion is animated from a hand-drawn 20x20 seed core, the shell comes from a 300x20 strip call |
| height | 20 |  |
| cell | 20 |  |
| frames | 15 |  |
| no_background | true |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | `init/fx_seed.png` | the local pass's picked picture on the sheet's canvas |
| seed | seed_base + 14 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6014 | the local pass, quality `fast` |
| kokon route | `generate_image` from the text | the text route first; the zone sketch when it keeps breaking the layout (`mvp.sketch_route: fallback`) |

## Prompt body
Effects sprite sheet for a pixel-art tower defence game. Sequence of hit explosion, muzzle flashes, and cannon projectile, each element centered in its grid cell on transparent background.

FRAMES & CELLS ({cell}x{cell} cell grid, {frames} frames total in a single row):
- Frames 0-5 (Explosion sequence):
  - 0: small white-hot detonation core #FFFFFF with thin flame rim #FFA539.
  - 1-3: expanding fireball flame cloud #FFA539 and #FF7D00, bursting outward.
  - 4-5: dissipating grey smoke puffs #8BAAC5 and #414441 breaking up.
- Frames 6-7 (Muzzle flash): compact 2-frame starburst flash in white #FFFFFF and gold flame #FFA539 (approx 8-10px size).
- Frames 8-13 (Reserved empty cells): left blank/transparent.
- Frame 14 (Cannon shell): small dark rounded artillery shell body (ink #290818) with hot flame nose tip #FFA539 (approx 6-8px size).

STYLE: 16-bit pixel art, crisp pixel grid, flat color fills, hard edges, no anti-aliasing, no blur, no gradients.

PALETTE:
- Hot flash & core: white #FFFFFF, fire gold #FFA539, fire mid #FF7D00, tracer yellow #FFEA4A
- Smoke: smoke light #8BAAC5, smoke dark #414441
- Projectile body: ink #290818

FORMAT: Sprite sheet of {frames} equal {cell}x{cell} cells in a single row ({width}x{height} total sheet), transparent background.

## Sketch
`art/mvp/sketches/fx.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`),
the silhouette's parts in flat colour on magenta: the outline, the body, its lit top, its accent.
The sheet takes the sketch route when the text route keeps breaking the layout. Its legend, a
line a colour - the colour, the part, what it becomes - is `mvp.legend` of this sheet in
`sheets.json`.

## Kokon prompt
### `fx_seed`

Call: `generate_image` from the text, quality `fast`, aspect 1:1, seed 6014.

    Bold and simple shapes, flat colour fills: the first frame of a pixel-art explosion, a small round white-hot core with a thin orange flame rim and a few short flame sparks, drawn on a plain flat magenta background, a single object, centred, filling the frame with a narrow even margin, every shape a flat colour with hard edges and a crisp dark ink outline. Clean 16-bit pixel art on a crisp square pixel grid, no text.

### `fx`

Call: `generate_image` from the text, quality `fast`, aspect 3:1, seed 6014.

    Three small game effect sprites for a pixel-art game: a muzzle flash as a compact four-point starburst in white with gold flame tips; a larger muzzle flash burst in white and gold; a small cannon shell, a dark rounded projectile with a hot orange flame tail. A crisp dark ink outline where it helps the shape. 3 separate items in one horizontal row, evenly spaced, all the same size, each centred in its own square slot, on a plain flat magenta background. Clean 16-bit pixel art on a crisp square pixel grid, flat colour fills, hard edges, no text.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body of `fx_seed`> --size 32x32 --init init/fx_seed.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8014 --out variants/fx/seed_v0.png
    # -> variants/fx/seed_v0.png: the explosion's seed frame, the sprite route


    python .zcode/skills/pixellab-render/scripts/pixlab.py pixflux --description-file <the body of `fx`> --size 60x20 --init init/fx.png
        --init-strength 300 --no-background --view "high top-down" --outline "single color outline"
        --shading "basic shading" --detail "low detail" --seed 8014 --out variants/fx/strip_v0.png
    # -> variants/fx/strip_v0.png: the two flash frames and the shell, the strip route

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| - | not generated | - | - | current body |
