# PIXELLAB — how the prompt templates become an asset set

**Status:** reference

The prompt files in this folder are templates. This document holds what a template
cannot: the values one asset set shares, the tool each sheet is made with, and the
steps from a template to a finished sheet. One asset set is one instantiation of all
the templates with one `seed_base` and one folder of init drafts; a different set is
the same templates with a different `seed_base` or different drafts.

The render pass is the second of three: the local pass (`KOKON.md`) makes a draft of
every sheet and judges it by eye, the render pass turns the drafts into crisp pixel
pictures over the REST API, the finishing (`tools/art/finish.py`) makes the sheets.
The general route is the gyro-tron-dev toolkit's art route (`plugins/gyro-tron-dev/skills/gyrotron-design/references/art-pass-local.md` and on); this document is its instance
on this game.

## Instantiation

1. Take the route of the sheet's `## Pixellab call` and the `seed_base` of the
   manifest (`sheets.json`: 8000). A set's `seed` for a sheet is `seed_base + offset`
   from the sheet map; a retry adds 100, a clip runs on `seed_base + 40 + offset`.
2. Put the body of the template's `## Prompt body` in a text file; it is the call's
   `--description-file`.
3. Call the tool the template's `## Pixellab call` names, with the sheet's draft from
   `init/` as `--init` (sprites) or `--image` (backgrounds).
4. Save every image the call returns under the set folder's `variants/`.
5. Record the call: a row in the template's Generation log, and the full parameters
   in the set folder's `generations.json` (through `tools/art/passlog.py gen`).
6. Pick (`picks.json`), finish, lint, validate; `tools/art/review.py` makes the
   pictures the pick is looked at in.

Calls go through `.zcode/skills/pixellab-render/scripts/pixlab.py` (the
`pixellab-render` and `pixellab-touchup` skills). The MCP server of the service is
not used: it hides the job ids and the receipts the log needs.

## Routes

Current routes (the December 2026 trial run, briefs in `briefs/`, its log in
`briefs/log.json`); pixflux is legacy and stays only as a fallback:

| Route | Command | Cost per call | Returns | Picture anchor |
|---|---|---|---|---|
| sprite, strip | `edit-pixen`: the kokon draft as `--image` + a brief <= 500 chars | 1 generation | one image | the draft + the brief |
| background | `v2`: the draft as `--reference` + a brief <= 2000 chars, `--size 256x256`, `--with-background` | 10 generations | one image | the reference + the brief |
| background, faithful fallback | `to-pixelart` on the draft, `--fixer` (no text field on this endpoint) | 1 generation | one image | the draft itself |
| cycle | `edit-pixen` pose, then `animate` | 1 + 1 generations | the pose, then the input + 8 frames | the pose |

Route rules learned on the trial run (each verified by a charged generation):

- **`edit-pixen` keeps the pose and the layout of the draft reliably**, but it
  does not keep alpha holes: a cut-out shown as a key colour comes back filled
  (three attempts on the windowed rack plate). Holes through a sheet are punched
  by the finishing from the manifest geometry; never asked of the model.
- **A tiny sprite is generated at its cell's own size, not shrunk by the
  finishing**: the finishing's content shrink is a BOX average, and over a
  16 px cell it smears a sprite into salt and pepper (the runner's first clip
  was halved 32 -> 16 that way and lost its wings). `edit-pixen` takes a
  16x16 input and answers at the same size; the cycle is then animated from
  that pose, and the frames come back at 16x16 too.
- **`v2` reads the reference as the composition to keep** - "Keep the
  composition and the subjects unchanged" in the brief works. Round-screen
  dressing that held on all six grounds: dress the rim of the central calm disc,
  keep the frame corners almost empty (the circular mask crops them).
- **A `v2` answer may carry a white frame a few pixels wide around the
  picture** (seen on two of six grounds). The finishing's area resize shrinks
  it into a visible white ring on the sheet, so the frame is cropped off the
  variant before the finishing: take the bounding box of the pixels that are
  not near-white and cut to it (`finish.py` then takes its own crop from the
  manifest - the cropped size should be the manifest's background canvas).
- **Pixel art is resampled NEAREST at an integer ratio, never LANCZOS/BOX**:
  an interpolating filter blends neighbouring colours into pixels that are on
  no palette entry, and the snap scatters them as dithering mush (the icon went
  210 -> 70 through LANCZOS and came back speckled; the same pass at NEAREST
  3:1 is crisp). BOX stays right in the finishing where the ratio is not
  integer and `clean_orphans` runs after it as part of the pass.
- **The icon route: `pixen` at 208x208, then a 1px transparent border to 210 -
  no resampling anywhere.** If the model draws the emblem on an opaque field
  of any flat colour: flood-clear it from the frame's edges, then quantize. The console wants a 210x210 PNG with alpha under
  4096 bytes; 208 is pixen's multiple-of-4 canvas one pixel short on each
  side, the padding completes the size without touching a pixel, and a
  <=16-colour indexed encoding (one transparency entry) brings the file under
  the byte limit. Downsampling a 210 picture to a 70 lattice and scaling it
  back loses the drawn grid for nothing.
- **A reference image drags its palette, not only its composition**: an emblem
  regenerated with the old dull icon as the reference came back muted despite a
  brief full of bright hex codes. For a recolour, go text-only.
- **`to-pixelart` takes no text** - its only textual knob is
  `text_guidance_scale`, the strength of the pixel-art style, not a prompt.
- The `edit-pixen` brief shape that worked: silhouette, palette hex codes,
  format, style line, "keep the reference pose/layout". Steel comes out lighter
  than named (the finishing snap corrects); rust and fire hold.

Frozen parameters:

| Sheet | Init | `--init-strength` | Other options |
|---|---|---|---|
| sprites, strips (`tower`, `base`, `icons`, `barrel`, the explosion seed and the flash-and-shell strip of `fx`) | the picked draft on the sheet's canvas | 300 | `--no-background`, `--view "high top-down"`, `--outline "single color outline"`, `--shading "basic shading"`, `--detail "low detail"` |
| backgrounds | the source picture downscaled to 236x236 | 200-400 | `--fixer`; in and out size the sheet's canvas |
| cycles | the pose the sprite route returned | - | `--frames 8`, `--direction south`, `--view "high top-down"`, the subject and the stance |

- **Strength.** 150 keeps the draft so closely that a hollow shape stays hollow (the
  turret disc came back without its core ring); 300 keeps the drawing and re-renders
  the detail.
- **No forced palette.** With `--color` every opaque pixel of the answer is pure
  black under a correct silhouette alpha. Seen on a 32x32 turret at strength 150 and
  300, on a 72x16 strip at 300, with a 31x1 strip and with a 48x48 block palette; the
  same calls without it return coloured pictures. The master palette is applied by
  the finishing snap instead.
- **Backgrounds.** `to-pixelart` with `--fixer` reproduces the draft on a crisp pixel
  grid: no reinterpretation, and a rich draft comes back rich. The same faithfulness
  carries the draft's tone - the draft must sit in its luminance band before the call;
  when it cannot, `edit-pixen` reinterprets and can lift the tone on the render.
  `edit-pixen` follows its input: a draft blurred and snapped to a palette of 31
  colours to fit the request budget loses the rim's small objects before the call, and
  the answer is a cruder copy of that loss (a ring of trees came back as plain dots).
  A JPEG of the plain downscale at quality 80 keeps them and fits: the service accepts
  `image/jpeg` in the data URL. Its brief states what to keep, and for a rim that a
  role palette of few tones will flatten, the value contrast the rim must carry
  ("every crown has a light lit top and a dark shadow side, near-black gaps between
  the trees").
- **A retry changes one thing**: the seed by 100, the strength by 100, or the brief's
  one weak point.
- **Cycles.** `animate` returns the input and eight frames. A clip of a small runner
  alternates a stance and a wide stride; the stride frames change more pixels than the
  cycle check allows (112-143 % against a band of 5-60), and a second clip does the
  same. The frame is then drawn in the lint pass from the stance (the legs moved by
  hand).
- **What the edit route is not for.** On a 32x32 draft `edit-pixen` only re-encodes
  the soft draft; it is the background route, not a sprite route.
- **Line limits.** On this machine a request body of 32 KB or more is reset at about
  20 s and Python's `urllib` stops reading an answer after 16 KB. Inits stay under
  about 24 KB of base64, answers are taken by job id (`GET /background-jobs/<id>`,
  retried) and POSTs are never repeated. `edit-pixen` and `animate` answer as a job;
  the script polls it.

## Set identity

### Palette

The master palette is `games/tower/docs/palette.png`: 256 entries, every one exactly
representable in the console's RGB565 `tat_color_t`; slot 0 is the transparency slot
(alpha 0 in the file, black on the device). A sheet carries any colour of the master
palette - no per-sheet role subsets - and the finishing snaps every pixel to the
whole master palette (`palette` in `sheets.json`); the geometry the backgrounds are
held to is in the same file (`field`, `calm_radius`, `anchor` at the barrel's pivot,
`flat_zones`). The named colour vocabulary the prompts use (`roles` in `sheets.json`)
is the vocabulary of the finishing's snap.

### Init drafts

`init/<sheet>.png` is the picked picture of the local pass brought to the sheet's
canvas (`tools/art/downscale.py`): sprites on their cell grid with the key colour
kept, backgrounds area-averaged to 236x236. A background's `edit-pixen` call sends a
JPEG copy of the source (a `build/` scratch file, not kept in the set).

### Canvas rules

The sprite route needs both sides at least 16 px, an area of at least 1024 px (so
26x26 and 16x16 alone are refused), both sides even, and multiples of 4 above
150x150 of area, up to 400 px a side. Where the game's size breaks the rules, the
canvas is the next legal size and the finishing takes the extra pixels off:

| Sheet | Game size | Canvas | Finishing |
|---|---|---|---|
| `bg_*` | 233x233 | 236x236 | keep x 1-233, y 1-233 |
| `tower` | 26x26 | 32x32 | content placed centred in 26x26 |
| `barrel` | 32x32 | 32x32 | the whole canvas, never cropped (a `pivot` sheet) |
| `icons` | 2x16x16 | 64x32 | each half's content placed in its 16x16 cell |
| enemies | cell sizes | the cell size per pose (32 or 48) | frames placed centred in the sheet's cells |
| `fx` | 15x20x20 | 32x32 seed + a 60x20 strip | 6 explosion cells, 2 flash cells, 6 empty, the shell |
| `icon` | 210x210 | - | finished in the local pass (`grid` 70, `scale` 3) |

## Sheet map

| Sheet | Offset | Cells | Canvas |
|---|---|---|---|
| `bg_meadow` | 0 | 1x233x233 | 236x236 |
| `bg_waste` | 1 | 1x233x233 | 236x236 |
| `bg_forest` | 2 | 1x233x233 | 236x236 |
| `bg_snow` | 3 | 1x233x233 | 236x236 |
| `bg_volcano` | 4 | 1x233x233 | 236x236 |
| `bg_night` | 5 | 1x233x233 | 236x236 |
| `tower` | 6 | 1x26x26 | 32x32 |
| `base` | 7 | 1x92x40 | 92x40 |
| `icons` | 8 | 2x16x16 | 64x32 |
| `en_walk` | 10 | 4x24x24 | 32x32 pose + 8 frames |
| `en_run` | 11 | 3x16x16 | 32x32 pose + 8 frames |
| `en_brute` | 12 | 4x40x40 | 48x48 pose + 8 frames |
| `en_bomb` | 13 | 4x24x24 | 32x32 pose + 8 frames |
| `fx` | 14 | 15x20x20 | 32x32 seed + a 60x20 strip |
| `icon` | 15 | 1x210x210 | - |
| `barrel` | 16 | 1x32x32 | 32x32 |

`barrel` is the pivoting part the game turns over the turret disc; its manifest entry
carries `pivot` and the finishing keeps the whole canvas. `base` is baked into every
background by the finishing (`bake` in `picks.json`), so the game does not load it.

`icon.md` is the launcher icon: an opaque disc on a transparent square, and the packed
file must stay under 4096 bytes.

## Set folder

A set lives in `games/tower/art/<set>/` - outside `assets/`, because the packer and
the emulator take every entry of `assets/` as a file to ship:

- the sheets at the root, in the format the game loads;
- `generations.json` — every render call: sheet, tool, canvas, init, strength,
  description, seed, job id or usage receipt, cost, note, `picked`; the totals
  `generations_charged`, `picked_variants` and the two `balance` readings;
- `kokon-log.json` — every local-pass call: the probes and, per sheet, one record an
  iteration (prompt, seed, route, checks, eye scores, defects, remedy, verdict,
  pick) with its corrective `edits`; every file a record names is referenced by path;
- `picks.json` — per sheet the source of the finished sheet: `file` (with `crop`,
  `fill`, `rendered`), `frames` for a cycle, and for `fx` the `explosion`, `flash`
  and `shell` sources; a background's `heal` and `bake`;
- `hand/` — the lint pass's fixes as overlays (`hand/<sheet>.png`: alpha 255 sets a
  pixel, alpha 1 erases one); `finish.py` applies them after making a sheet, so a
  rerun gives the same sheet;
- `variants/<sheet>/` — every image every call returned, in call order, the frames of
  a clip in `clip<N>/`;
- `init/` — the draft of every sheet the render pass started from;
- `kokon/` — the local pass: `<sheet>.png` is the picked picture of every sheet;
  `iterations/` holds every other state of the pass, the raw model return
  `<sheet>_i<N>_raw.png` and, when kept, its downscale `<sheet>_i<N>.png`;
  `sketches/` holds a zone sketch made or corrected during the pass - a picture the
  MVP set does not have; a plain MVP sketch or a mechanical resize of one stays out
  (the MVP sketch is the call's input, it lives once in `art/mvp/sketches/`);
- `review/` — the acceptance pictures: the sprites at x4 on black and in grayscale,
  every sheet over every background inside the round mask at x1, x2 and a quarter,
  and a GIF per cycle and for the explosion.

The local pass itself is `KOKON.md`; this structure is the game's instance of the set
folder of the art route's set folder (`plugins/gyro-tron-dev/skills/gyrotron-design/references/art-set.md`).
