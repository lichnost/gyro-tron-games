# Prompt template: bg_volcano

A template: the Parameters table is filled per asset set from `PIXELLAB.md`, every
`{name}` in the body takes its row's value, and the result is the `description` of the
call under Pixellab call.

## Parameters
| Name | Value | Notes |
|---|---|---|
| tool | the call below | one attempt per sheet, retries on a failed check |
| width | 236 | 233 is not divisible by 4; the crop takes it to 233 |
| height | 236 |  |
| frames | 1 | 1x233x233 after the crop |
| no_background | false |  |
| palette | none | a forced palette returns black pictures (`PIXELLAB.md`); the finishing snap puts the pixels on the master palette |
| init | `init/bg_volcano.png` | the local pass's draft; the call sends a JPEG copy of the source at quality 80, which keeps the rim's detail within the request budget |
| seed | seed_base + 4 | the render pass, base 8000; the local pass has its own line above |
| kokon seed | 6404 | the local pass, quality `fast` |
| kokon route | `edit_image` of the zone sketch | the sketch route from the first call (`mvp.sketch_route: always` in the manifest) |

## Prompt body
The brief of the sketch route, in the words of the sketch's legend:

Turn this flat colour layout sketch into a 16-bit pixel art game ground, a volcano slope seen directly from above, filling the whole square frame. The green disc in the middle becomes the calm disc, where the sprites walk: cooled basalt dressed laconic - faint cinder patches and thin dark cooled cracks, low contrast, nothing tall, sharp or glowing, kept clear of the footing; taller dressing - bushes, stones, trunks - may also stand right at the disc's outer edge, which the round watch display does not show. The area around the disc, out to every corner, becomes the same basalt ground, dressed laconic with jagged lava rock and thin glowing cracks out to every corner; the ground runs to every edge of the picture, no frame or border ring. jagged lava rock with glowing cracks, out to every corner. The brown disc low inside the green disc becomes the turret's footing: a round patch of scorched ash where the turret stands. The grey strip at the bottom centre, and the dark outline, the grey plate and the grey windows of the weapon rack drawn in them, become plain flat ground - the rack is not drawn into this zone. Keep the composition and the subjects unchanged.

## MOSS-Image layout - local forge route only
Layout prompt for 1024x1024 generation (coordinates scaled from 233x233 canvas, origin at canvas center, bbox order yxyx):

```json
{
  "summary": {
    "meta": ["background", "game"],
    "canvas": "single",
    "caption": "Top-down static volcanic basalt terrain for a pixel-art tower defence field. Seen from directly above at flat noon light. A circular playfield with subtle ground detail concentrated along the outer rim and grounded encampment wear around the bottom turret base (heat-blasted footing, glowing heat-scorch arc, slag cooling ruts, spent brass specks). Clean flat fills, hard pixel edges, low-contrast cinder mottling. The center field, top HUD band, and bottom bracket area remain flat and clear."
  },
  "items": [
    {
      "label": "object",
      "caption": "Uniform dark basalt ground base in #414441 with subtle #4A2831 cinder mottling, covering the canvas.",
      "bbox": [-512, -512, 512, 512]
    },
    {
      "label": "object",
      "caption": "Top HUD band: completely flat base ground fill without distinct strokes.",
      "bbox": [-512, -512, -433, 512]
    },
    {
      "label": "object",
      "caption": "Bottom-centre ammo-rack area: completely flat base ground fill without distinct strokes.",
      "bbox": [297, -204, 472, 200]
    },
    {
      "label": "object",
      "caption": "Circular heat-tempered basalt foundation in scorched dark #290818 and cinder #4A2831 directly under the turret pivot.",
      "bbox": [121, -81, 297, 77]
    },
    {
      "label": "object",
      "caption": "Faint curved defense perimeter arc: heat-exhaust blast scoring in #A44800 and thin orange hairline fissure in #FF7D00 curving forward of the turret defense ring.",
      "bbox": [15, -178, 138, 178]
    },
    {
      "label": "object",
      "caption": "Left base flank: cooled black slag rut in #290818, heat conduit seam in #A44800, and tiny scattered heat-tarnished brass flecks in #FFEA4A and #FF7D00.",
      "bbox": [121, -327, 314, -187]
    },
    {
      "label": "object",
      "caption": "Right base flank: compacted cinder footing in #4A2831, vent seam, and sparse spent shell glints in #FFEA4A.",
      "bbox": [121, 187, 314, 327]
    },
    {
      "label": "object",
      "caption": "Top rim band: sparse thin lava cracks in #FF7D00 and #A44800 with faint #FFA539 ember specks, cinder patches in #4A2831.",
      "bbox": [-398, -319, -222, 314]
    },
    {
      "label": "object",
      "caption": "Left rim band: sparse thin lava cracks, ember specks, and cinder patches matching top rim.",
      "bbox": [-222, -433, 138, -319]
    },
    {
      "label": "object",
      "caption": "Right rim band: sparse thin lava cracks, ember specks, and cinder patches matching top rim.",
      "bbox": [-222, 323, 138, 437]
    },
    {
      "label": "object",
      "caption": "Bottom-left rim band: sparse ground texture thinning towards bottom centre.",
      "bbox": [138, -433, 385, -204]
    },
    {
      "label": "object",
      "caption": "Bottom-right rim band: sparse ground texture thinning towards bottom centre.",
      "bbox": [138, 204, 385, 433]
    },
    {
      "label": "object",
      "caption": "Soft circular vignette in #4A2831 darkening outward towards canvas edges.",
      "bbox": [-512, -512, 512, 512]
    }
  ],
  "bbox_coord_space": "abs_centralized",
  "bbox_format": "yxyx",
  "width": 1024,
  "height": 1024
}
```

## Sketch
`art/mvp/sketches/background_volcano.png` - the zone sketch of the MVP set (`games/tower/art/mvp/draw.py`), flat colour
blocks on the game's geometry. The ground's zones: the calm disc, the rim out to every corner, the footing, the HUD
band and the rack. Its legend, a line a colour - the colour, the zone, what it becomes - is `mvp.legend` of this
sheet in `sheets.json`; every sentence of the prompt body that says what a zone becomes has a line there.

## Kokon prompt
Call: `edit_image` of the zone sketch `art/mvp/sketches/background_volcano.png`, quality `fast`, aspect 1:1, seed 6404.

    Turn this flat colour layout sketch into a 16-bit pixel art game ground, a volcano slope seen directly from above, filling the whole square frame. The green disc in the middle becomes the calm disc, where the sprites walk: cooled basalt dressed laconic - faint cinder patches and thin dark cooled cracks, low contrast, nothing tall, sharp or glowing, kept clear of the footing; taller dressing - bushes, stones, trunks - may also stand right at the disc's outer edge, which the round watch display does not show. The area around the disc, out to every corner, becomes the same basalt ground, dressed laconic with jagged lava rock and thin glowing cracks out to every corner; the ground runs to every edge of the picture, no frame or border ring. jagged lava rock with glowing cracks, out to every corner. The brown disc low inside the green disc becomes the turret's footing: a round patch of scorched ash where the turret stands. The grey strip at the bottom centre, and the dark outline, the grey plate and the grey windows of the weapon rack drawn in them, become plain flat ground - the rack is not drawn into this zone. Keep the composition and the subjects unchanged.

## Pixellab call
Over the REST API (`.zcode/skills/pixellab-render/scripts/pixlab.py`); the init goes in the call as a data URL. No forced palette
(`--color`): the finishing snap puts the pixels on the master palette.

    python .zcode/skills/pixellab-render/scripts/pixlab.py to-pixelart --image init/bg_volcano.png --size 236x236 --out-size 236x236 --fixer
        --init-strength 300 --seed 8404 --out variants/bg_volcano/v0.png --raw variants/bg_volcano/v0.json
    # -> variants/bg_volcano/v0.png: the faithful conversion, the background route

A retry changes one thing: the strength by 100 (200 or 400) or the seed by 100. A draft whose
field sits outside its luminance band and must not keep its tone takes the fallback route, on a
JPEG copy of the draft at quality 80:

    python .zcode/skills/pixellab-render/scripts/pixlab.py edit-pixen --image init/bg_volcano.jpg --description "<a short brief saying what to keep>"
        --with-background --seed 8404 --out variants/bg_volcano/vF0.png --raw variants/bg_volcano/vF0.json
    # -> variants/bg_volcano/vF0.png: the reinterpretation route

## Generation log
| Date | Sheet | Generator | Seed | Prompt used |
|---|---|---|---|---|
| 2026-12-14 | bg_volcano | kokon `edit_image` of the sketch | 6404 | the body (picked i5) |
| 2026-12-14 | bg_volcano | to-pixelart | 8404 | the body, from `init/bg_volcano.png` |

