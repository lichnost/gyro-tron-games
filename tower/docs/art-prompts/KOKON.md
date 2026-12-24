# KOKON — the local pass on this game's sheets

**Status:** reference

The local pass makes a draft of every sheet with the local image model (the `kokon`
MCP: `generate_image`, `edit_image`, `inpaint_image`), judges each picture by eye and
keeps the best of every sheet. Its drafts are the init pictures of the render pass
(`PIXELLAB.md`) and, for a sheet the render does not improve, the picture the
finishing takes. The general route is the gyro-tron-dev toolkit's art route (`plugins/gyro-tron-dev/skills/gyrotron-design/references/art-pass-local.md` and on); this document
is what is frozen for this game. Every prompt of every call is in the set folder's
`kokon-log.json` (written by `tools/art/passlog.py`); the call a sheet starts from is
the `## Kokon prompt` of its template.

## Call

- `quality: fast` on every call (the picture comes back at about 1 MP and is
  downscaled).
- Parallel calls queue on the server; they are sent one after another.
- Seeds: the iteration seed is `6000 + offset` for the text route, `6100 + offset`
  for the sketch route, `7100 + offset` and `7200 + offset` for the first and second
  inpaint of a sheet (the offsets are the sheet map of `PIXELLAB.md`). One sheet's
  iterations share a seed: the brief changes, not the noise.
- A picture is looked at through `tools/art/review.py preview` over the meadow, never
  the raw return.
- At most 4 iterations a sheet, each one recorded with `tools/art/passlog.py
  <set>/kokon-log.json add`; a corrective inpaint with `... edit`.

## Routes of this game's sheets

| Route | Call | Sheets |
|---|---|---|
| text | `generate_image` from a brief with the Object or the Strip wrapper | `tower`, `icons`, every enemy pose, the explosion seed and the flash-and-shell strip of `fx` |
| layout sketch | `edit_image` of the sheet's zone sketch of the MVP set (`art/mvp/sketches/`) | every `bg_*`, `barrel`, `base`, `icon` - from the first call (`mvp.sketch_route: always`) |
| inpaint | `inpaint_image` over a mask, on a picture that is right except in one place | a correction: a thing at the wrong place, an empty place that should carry something |

A text-route sheet falls back to its zone sketch when the text route keeps breaking
the layout (`mvp.sketch_route: fallback` in `sheets.json`).

## Wrappers, as frozen by the probes

Object (sprites, the explosion seed):

> Bold and simple shapes, flat colour fills: `<subject>`, drawn on a plain flat magenta
> background, a single object, centred, filling the frame with a narrow even margin,
> every shape a flat colour with hard edges and a crisp dark ink outline. Clean 16-bit
> pixel art on a crisp square pixel grid, no text.

Strip (`icons`, the flash-and-shell strip): the same, with

> `<N>` separate items in one horizontal row, evenly spaced, all the same size, each
> centred in its own square slot, on a plain flat magenta background.

Background, text route (the fallback of a sketch whose picture keeps breaking the
layout): a fixed layout in the brief - the middle of the canvas, a circle about two
thirds of the width across, is open ground where game sprites walk (described as
colour mottling, never by a name of a thing); around it, out to every corner, a richly
drawn band of the biome's scenery; at half the width and seven tenths of the height a
round patch of worn earth (the turret's pivot); a strip along the top edge and a small
patch at the bottom centre plain (the HUD band and the bracket); "even flat lighting,
no dark border, no vignette, no text".

Background, sketch route:

> Turn this flat colour layout sketch into a 16-bit pixel art game ground, `<biome>`
> seen directly from above, filling the whole square frame. The green disc in the
> middle becomes `<open ground>`. The blue area around it, out to every corner, becomes
> `<the dressed rim>`. The brown disc low inside the green disc becomes `<the worn
> footing>`. The grey strips at the top edge and at the bottom centre become plain
> flat ground. Keep the composition and the subjects unchanged.

The sketch (`art/mvp/sketches/background.png`, drawn by `games/tower/art/mvp/draw.py`)
is flat colour blocks on the game's geometry: the calm disc of the manifest's
`calm_radius` around the canvas centre, the footing disc of the anchor's radius on the
pivot (116, 164) of the 233 canvas, the HUD band, the bracket. The three `<...>` of the
wrapper are the lines of the sheet's `mvp.legend` in `sheets.json`.

UI sketch route (the plate, the pivoting barrel, the launcher icon):

> Turn this flat layout sketch into `<the thing>` in 16-bit pixel art: `<its parts>`.
> Keep the magenta background flat and unchanged, and keep every shape exactly where
> the sketch has it and the same size. Clean 16-bit pixel art on a crisp square pixel
> grid, flat colour fills, hard edges, a crisp dark ink outline around every shape,
> no text. Keep the composition and the subjects unchanged.

Weapon icons are sprites, not UI: they take the Object/Strip wrapper.

## Downscale of a returned picture

| Sheet | Aspect | `tools/art/downscale.py` | Looked at (longest side) |
|---|---|---|---|
| backgrounds | 1:1 | `--mode opaque --width 236 --height 236` | 236 over the canvas |
| `tower`, `barrel`, every enemy pose, the explosion seed | 1:1 | `--mode sprite` to 32x32 (48x48 for the brute) | 14-38 |
| `icon` | 1:1 | `--mode sprite --width 70 --height 70` | 70 |
| `icons` | 2:1 | `--mode strip --cells 2 --width 64 --height 32` | 16 |
| the flash-and-shell strip of `fx` | 3:1 | `--mode strip --cells 3 --width 60 --height 20` | 10 |
| `base` | 23:10 | `--mode sprite --width 92 --height 40` | 92 |

The return is whatever size it is; the downscale takes any.

## The verdict

A vision model looks at the picture and scores five eye criteria 0-5 (identity,
orientation, composition, palette, detail). A picture passes when no defect is named
and every score is at least 4. `tools/art/validate.py` runs next to it on the draft
and its checks are recorded as measurements; they do not make the verdict.

## What the pass leaves

All of it under the set folder `games/tower/art/<set>/`, the game's instance of the
set folder of the art route's set folder (`plugins/gyro-tron-dev/skills/gyrotron-design/references/art-set.md`) (the render-pass side of the structure
is in `PIXELLAB.md`):

- `kokon/<sheet>.png` — the picked picture of every sheet, the downscale, never the
  raw return;
- `kokon/iterations/` — every other state of the pass, per iteration: the raw model
  return `<sheet>_i<N>_raw.png` and, when kept, its downscale `<sheet>_i<N>.png`;
  the pick's own raw return lives here too, as `<sheet>_i<pick>_raw.png`;
- `kokon/sketches/` — a zone sketch made or corrected during the pass: a picture the
  MVP set does not have. A plain MVP sketch or a mechanical resize of one stays out
  - the MVP sketch is the call's input, it lives once in `art/mvp/sketches/`, and
  the log's remedy records when a call ran on a resize of it;
- `kokon-log.json` (at the set folder's root) — every call: the probes and, per
  sheet, one record an iteration; every file a record names is referenced by path.

A regeneration never touches the states already in `iterations/`: the new iteration
lands there under its number, and only a picked picture is copied to `kokon/`.

## What was met, and the remedy

| Defect | Remedy that worked here |
|---|---|
| The footing came back at the canvas centre in text-route backgrounds (the pivot is below it) | an inpaint over the footing disc at the pivot; when the centre was left marked too, a second inpaint over the centre disc alone; when the inpaint failed, the sketch route |
| A meadow converged only after its brief changed | the rim named item by item (grass clumps, wildflowers, bushes, stones, dry patches) instead of "a richly drawn band" |
| A snowfield's inpaint removed its footing | the sketch route |
| A volcano's first inpaint lost the footing again | the second inpaint over the pivot disc alone |
| The launcher icon's barrels read as a crude shape | the sketch route with a single barrel, a muzzle brake with two slots and a lit edge |
| Small subjects came back too detailed for their cell | "filling the frame with a narrow even margin", "bold and simple shapes" |
| A sketch-route background came back as flat colour blocks - the model copied the sketch's grey and blue instead of drawing over them | the brief describes every zone's change explicitly: what each colour becomes, what appears in it and what must not be left anywhere |
| The stone edging followed the sketch's rounded square instead of the disc; the stones came too large | the ring named "a perfect circle with no straight sides and no corners", each stone "about a twentieth of the canvas width across" |
| The worn-earth footing drew below the pivot again | an inpaint over the pivot disc (failed here - the picture returned unchanged), then a hand overlay (`hand/<sheet>.png`) moving the disc onto the pivot |
| The plate's openings came back a pixel off the game's windows | the hand overlay cuts them on exact game pixels |

The launcher icon ends in this pass: `finish.py` cuts it to a 70x70 lattice on the
round mask and scales it x3 (`icon.png`, under the packer's byte budget).
