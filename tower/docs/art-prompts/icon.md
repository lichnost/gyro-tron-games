# Prompt template: icon

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 212 | 210 after the finishing crop |
| height | 212 |  |
| no_background | true |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | none | no render call |
| seed | none | no render call: the icon is finished in the local pass |
| kokon seed | 6115 | the local pass, quality `fast` |
| kokon route | `edit_image` of the zone sketch | the sketch route from the first call (`mvp.sketch_route: always` in the manifest) |

## Prompt body
The final local prompt, as sent to the local model:

Turn this flat layout sketch into a polished launcher icon in 16-bit pixel art: an opaque deep green circular badge with a soft lighter crescent on its upper left and a thin dark outline, a white ring, a teal disc inside it, and on the disc a single cannon turret seen from above pointing up: a round dark steel body and one long steel barrel with a lighter left edge, a darker right edge and a wide dark muzzle brake with two slots at the top. Refined and clean, bold, readable at a glance. Keep every shape exactly where the sketch has it and the same size; the magenta corners stay flat magenta. Crisp square pixel grid, flat colour fills, hard edges, a crisp dark ink outline around every shape, high contrast, no text. Keep the composition and the subjects unchanged.

## Sketch
`art/mvp/sketches/icon.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`), flat colour blocks on
the game's geometry. The emblem's zones: the disc, the white ring, the teal core, the barrel with its lit edge. Its
legend, a line a colour - the colour, the zone, what it becomes - is `mvp.legend` of this sheet in `sheets.json`;
every sentence of the prompt body that says what a zone becomes has a line there.

## Kokon prompt
Call: `edit_image` of the zone sketch `art/mvp/sketches/icon.png`, quality `fast`, aspect 1:1, seed 6115.

    Turn this flat layout sketch into a polished launcher icon in 16-bit pixel art: an opaque deep green circular badge with a soft lighter crescent on its upper left and a thin dark outline, a white ring, a teal disc inside it, and on the disc a single cannon turret seen from above pointing up: a round dark steel body and one long steel barrel with a lighter left edge, a darker right edge and a wide dark muzzle brake with two slots at the top. Refined and clean, bold, readable at a glance. Keep every shape exactly where the sketch has it and the same size; the magenta corners stay flat magenta. Crisp square pixel grid, flat colour fills, hard edges, a crisp dark ink outline around every shape, high contrast, no text. Keep the composition and the subjects unchanged.

The sheet is finished in the local pass: `finish.py` cuts the picked picture to its 70-unit lattice on the round mask and scales it x3.

## Pixellab call
None: the icon is finished in the local pass. `finish.py` cuts the picked picture to its 70-unit
lattice on the round mask and scales it x3, under the packer's byte budget.

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| - | not generated | - | - | current body |
