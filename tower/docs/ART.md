# ART: TOWER

The art concept, written before anything is drawn. A person, a script or an external
tool produces from it alone, so it must be enough on its own. All sizes are targets in
canvas pixels at scale 2 (233x233 canvas, one canvas pixel is two panel pixels); the
production log at the bottom records actuals.

## Style statement
Warm rust tide on cool steel green, chunky top-down swarm silhouettes - flies,
beetles and one steel robot - one dark ink
outline, flat noon light, a held calm. The eye lands on the cool teal of the barrel's
core and the warm rust of the swarm, and the meadow between them stays quiet. It is
not realistic; it is not busy.

## References
- Kingdom Rush's clean units - silhouette-first shapes, small palettes; the calm of a
  battlefield that reads at a glance.
- DawnBringer's 16-colour retro palettes - the value order and the discipline of few
  colours doing all the work, here on the wider 256-entry master of `docs/palette.png`.
- The watch's own Duck Hunt - hand-blitted palette-index sprites, white hit-flash
  remap; the immediacy of a hit that answers on the same frame.
- A steel kettle on a campfire - the temperature contrast this game is staged on: the
  cold metal of the frontier against the hot rust of the swarm.

## Constraints that drive the style
Round 466x466 AMOLED read at a glance and outdoors; everything stays inside the safe
radius 111 around canvas centre (116, 116) - at the bottom rim (y > 200) the visible
chord narrows fast, so the weapon windows sit at (83, 197) and (122, 197), inside the
bracket's waist baked into the background. The canvas is 233x233 palette-indexed; the whole 256-colour master palette (`docs/palette.png`) is
installed with one `canvas_set_palette` call before any `sheet_load`, so sprite indices are the
master palette's own entries and the palette never changes for the life of the game. Sprites are never rotated on screen (the API rotates nothing;
flip_x only) - the world rotation moves positions, not sprites, and every enemy is drawn
head-down toward the base. Readability beats detail: the foe/own split is warm vs cool,
so the eye separates them by temperature before it reads a shape. Flat noon light: no
gradients, nothing softer than a hard edge; daylight must not wash the meadow away.

## Order of reads
- Aim cursor: the small chevron on the rim where the shot will land, white and
  jumped onto the enemy while a target is in the window - the eye finds it first.
- Enemies: silhouette (insect, legs, wings), then the warm carapace block, then the
  yellow-black hazard band (bomber) or the cyan visor and steel plates (brute).
- Tower: the steel disc with the teal core ring, then the barrels, then nothing.
- Base/rack: the bracket baked into the background, then the weapon icon in its
  window and the ammo shapes in the slot above - the gun's bullets, the bomb's
  flames, both counts running down (selected window framed white).
- Background: one low-contrast texture; nothing sharp, nothing under the HUD.

## Shape, line and detail rules
One dark outline (`I_INK`, master index 152) around every sprite, 1 px. Line weight 1 px inside
sprites; the tower's barrels are code-drawn 2 px lines. Detail ceiling: a sprite may
carry at most three material blocks plus one accent (band/visor/fuse); anything finer
is left out below 24 px (the runner keeps the one-pixel floor of its 16 px sheet). The
brute is a robot in the tower's own steel - the one cool piece in the warm swarm - and
reads by
its plates and visor, not by its size alone.

## Palette
Master palette `docs/palette.png` - 256 entries, the whole palette installed with one
`canvas_set_palette` call before any sheet and never changed afterwards: the same
palette holds for the whole game. Slot 0 is the transparency slot (alpha 0 in the
file; the console keeps index 0 black and transparent whatever is passed). Every
colour in the file is exactly representable in the console's RGB565 `tat_color_t`, and
no two entries share an RGB565 value, so every sheet pixel lands on its own entry on
the device.

The palette has three kinds of entry:

- **The code colours** - the `I_*` constants of `tower.c` (HUD, particles, rings, the
  hit flash), each on the index the constant names. The table below is this set.
- **The finishing's own roles** - the colours `finish.py` paints with: the roles of
  the `fx` sheet and the `fills` of a baked plate (`sheets.json`, `roles`).
- **The sheets' colours** - every colour the set's sheets carry in RGB565, the most
  frequent first, on the free slots. A finished sheet is therefore on the palette
  exactly; a colour of a draft that found no slot is snapped to the nearest entry by
  the finishing, as the console would snap it.

Every sheet may carry any colour of the master palette - nothing is pinned to a
per-sheet subset - and the finishing snaps every pixel to the master palette itself.
The art is held by the prompts and the value structure, not by a colour ration; the
ramps below the table are the shared vocabulary the prompts name. The table is sorted
by Gray (the grayscale luminance `0.299R + 0.587G + 0.114B`, the value order looked at
before the hues).

| Constant | Idx | Hex | Gray | Used for |
|---|---|---|---|---|
| `I_CLEAR` | 0 | #000000 (alpha 0) | 0 | transparent (sprites) |
| `I_INK` | 152 | #290818 | 20 | outlines, darkest detail |
| `I_COOL_D` | 122 | #181C39 | 30 | vignette, night shade |
| `I_WARM_D` | 150 | #4A2831 | 51 | warm dark, a plate opening |
| `I_EN_D` | 167 | #5A3010 | 57 | carapace shadow |
| `I_SMOKE_D` | 4 | #414441 | 67 | smoke dark, stone |
| `I_GND_D` | 90 | #415031 | 72 | meadow ground dark |
| `I_EN` | 35 | #7B3C00 | 72 | carapace |
| `I_RED` | 31 | #FF0000 | 76 | the palette's pure red |
| `I_METAL_D` | 120 | #395573 | 80 | steel shadow |
| `I_GRASS_D` | 181 | #396D10 | 83 | meadow grass dark |
| `I_RUST` | 166 | #A44800 | 91 | enemy mid, rust |
| `I_GND` | 89 | #5A7D39 | 107 | meadow ground |
| `I_METAL` | 119 | #52718B | 107 | steel plates |
| `I_BLUE` | 49 | #4A7DCD | 119 | cool accent, snow shade |
| `I_GND_L` | 88 | #738D52 | 126 | meadow ground light |
| `I_KHAKI` | 79 | #8B8D52 | 134 | dry grass, soil mid |
| `I_EN_L` | 36 | #BD7D39 | 136 | carapace light |
| `I_ALARM` | 160 | #FF6162 | 144 | base damage, HP danger, gun muzzle tip |
| `I_METAL_L` | 213 | #6A9DC5 | 146 | steel |
| `I_ORANGE` | 37 | #FF7D00 | 150 | fire mid, rust light |
| `I_GLOW` | 17 | #39BEBD | 150 | teal core ring, aim cross |
| `I_LEAF` | 87 | #8BBE52 | 162 | grass light |
| `I_STEEL_L` | 117 | #8BAAC5 | 164 | metal light |
| `I_SAND` | 51 | #CDAA8B | 177 | meadow light, shells |
| `I_CYAN` | 18 | #00FFFF | 179 | tower glow, brute visor |
| `I_FIRE` | 162 | #FFA539 | 180 | muzzle flash, blast core, fuse |
| `I_METAL_P` | 115 | #ACC6E6 | 194 | steel shine |
| `I_EN_P` | 38 | #FFBE83 | 203 | carapace highlight, bomber belly, soil patch, fly wings |
| `I_YELLOW` | 175 | #FFEA4A | 222 | hazard band, tracer |
| `I_PALE` | 101 | #E6FAFF | 245 | sprite highlights |
| `I_WHITE` | 15 | #FFFFFF | 255 | hit flash, lock, sparks, eyes |

The enemy carapaces ride the warm rust ramp #5A3010 -> #7B3C00 -> #BD7D39 -> #FFBE83
with #A44800 and #FF7D00 as hot mid notes; the brute's plates ride the cool steel ramp
#081829 -> #395573 -> #52718B -> #6A9DC5 -> #ACC6E6 with a #00FFFF visor and a #39BEBD
glow dot; the tower and the bracket share the steel ramp. The meadow rides the green
ramp #204408 -> #396D10 -> #5A7D39 -> #738D52 -> #8BBE52 -> #ACC68B with the olive
#737139/#8B8D52/#A4A152 straws, the soil browns #523839/#734039/#8B5552 and a #181C39
vignette. Effects use the white #FFFFFF, the yellows #FFEA4A/#FFD610, the fires
#FFA539/#FF7D00/#FF3C08 and the smoke grays #414441/#737573/#9C999C. The full named
vocabulary lives in `sheets.json` (`roles`); the roles the finishing paints with are
entries of the master palette.

## Scenes

| Scene | On screen | The one thing to understand | What carries it | Timing | Sound cue |
|---|---|---|---|---|---|
| ATTRACT | the quiet before the first shot: title, controls line, best, TAP TO START | tap starts | text on the meadow | static | none |
| WAVE_INTRO | the breath before the wave breaks: "WAVE n" banner over the field | which wave | canvas_banner | 1.4 s | spawn triangle |
| PLAY | the rhythm of aim, fire, hit: field, enemies, tower, rack, HUD | where the shot lands | cross pointer + lock | live | gun/cannon |
| WAVE_CLEAR | the exhale, one wave shorter: "WAVE CLEAR" banner + bonus | reload moment | canvas_banner | 1.4 s | arpeggio |
| LEVEL_CLEAR | the shout: "LEVEL CLEAR" + score | the run is won | canvas_banner | until tap | arpeggio up |
| GAME_OVER | the silence after the line broke: "GAME OVER" + score/best | the run is lost | canvas_banner | until tap | three down notes |
| Pause | the held breath: console menu | it is paused | menu_draw | - | none |

## Layer order
Background (the ground and the bracket baked in) -> spawn ripples -> craters ->
enemies -> projectiles and particles -> tower + barrel -> rack (icons, selection
frame, indicator bars) -> aim cursor -> HUD -> banner. One `canvas_present()`.

## Safe area
Tower pivot P = (116, 164); the defence ring is radius 24 around P; the HUD row is y 8-16;
the bracket spans x 70-162, y 184-224 and is shaped to the bottom chord. The aim cursor
rides the field edge along the barrel's bearing, never under the HUD row or the bracket.
Nothing interactive outside the two weapon windows and the field.

## HUD
| Element | Place | Size | Colour | States | Overlay or in-world | Console widget or own drawing |
|---|---|---|---|---|---|---|
| Wave "W2/5" | x 12, y 8 (left) | text scale 1 | 16, label dim | static | overlay | own drawing |
| HP bar | centred, x 85-147, y 8 | 60x6 px | leaf 87 full / yellow 175 mid / alarm 160 low | 3 zones | overlay | own drawing |
| Score | right, x 221- | text scale 1 | 16 | static | overlay | own drawing |

## Objects

*enemies* - four files, one per type:
- Files: `en_walk.png` (walker), `en_run.png` (runner), `en_brute.png` (brute),
  `en_bomb.png` (bomber). `enemy_walker.png`-style names exceed the packer's 15-byte
  asset-name limit; the short names are the spec.
- Facing: every sprite is authored head-down (toward the base) and the game turns it
  about its centre to the enemy's bearing, so the head always leads the motion; no
  flip, no extra frames.
- Frame sizes / counts: walker 24x24 x4 walk frames (mandibles close, legs in
  counter-phase); runner 16x16 x3 run frames (wings in counter-phase); brute 40x40 x4
  stomp frames (body lifts);
  bomber 24x24 x4 (2 walk + 2 with the fuse lit - fuse blink alternates 2<->3). The
  swarm reads at a glance: these are the biggest sprites on the field, sized for the
  233x233 canvas, never shrunk to fit it.
- States: loop while walking; death has no frames (particles, sometimes a crater).
- Facing: none - drawn head-down, symmetric enough; no flip.
- Anchor: frame centre at the enemy's (r, theta) position.
- Colours: 21-24 carapace ramp + 2 shading for walk/run/bomb, the runner's wings on
  24 (enemy-pale); the brute wears the
  tower's own 17-20 steel with a 14 visor and 29 glow dot; 15/1 hazard band (bomber);
  28 eye dots where needed.
- Silhouettes: walker = ant machine, mandibles + segmented abdomen; runner = fly -
  round thorax, two pale wings spread wide sideways, thin legs tucked under; brute =
  wide plated robot, cyan visor - the swarm's one
  piece of the frontier's cool steel, striding on two heavy legs; bomber = round tick
  with a pulsing sac, yellow-black band.

*tower*:
- File: `tower.png` - 26x26 x1. The steel disc; the sheet carries the teal core ring.
  The finished sheet is baked into every background at the pivot (103, 151) by the
  finishing (`bake` in `picks.json`): the dome does not move, only the barrel over it
  turns, so the game does not load or draw the disc itself. The sheet stays in the set
  folder; `assets/` does not carry it.
- File: `barrel.png` - 32x32 x1, the barrel authored muzzle-down, pivot at the canvas
  centre. The game draws it turned to the aim, pulled 2 px back while the recoil
  lasts; its muzzle ends at r=20 from P, where the muzzle flash lands.
- Anchor: the barrel centred at P, the baked disc under it.
- Colours: 17-20 metal, 29 core ring (the lock lights the ring white with a code ring
  drawn over it), 30 tip/heat.

*base bracket*:
- File: `base.png` - 92x40 x1, top-left at (70, 184). The plate with two weapon
  windows (27x19 at (83, 197) and (122, 197)) and two indicator slots (26x4 at
  (83, 188) and (122, 188)) above them. The finished sheet is baked into every
  background at (70, 184) by the finishing (`bake` in `picks.json`); the game draws
  only what goes into the windows - the icons, the white selection frame and the
  indicator bars - so the plate never scrolls apart from the ground. The sheet itself
  stays in the set folder; `assets/` does not carry it.

*weapon icons*:
- File: `icons.png` - 16x16 x2: gun, bomb. One block each, readable at 16 px:
  gun = barrel + grip; bomb = dark sphere with a pale glint, a fuse and a burning spark.
- Colours: 17-20 metal, 31 muzzle tip, 1 outline.

*backgrounds*:
- Files: `bg_meadow.png` (level 1, MVP), `bg_waste.png` (level 2), `bg_forest.png`
  (level 3), `bg_snow.png` (level 4), `bg_volcano.png` (level 5), `bg_night.png`
  (level 6) - all 233x233 x1, opaque, blitted whole into `canvas_pixels` with memcpy
  every frame. One sheet per level; the level table in TECH_DESIGN names the file for
  each. The meadow gets the full spec; the other five are one keyword line plus their
  palette roles here, and a self-contained prompt each in Asset prompts (a prompt is a
  promise to draw, so the full design's backgrounds carry their own).
- bg_meadow: top-down meadow: ground ramp 25-27 with 6/8/12 grass strokes, 8/13 soil
  patches, low contrast, vignette toward the rim (3 at the outer 20 px blended in),
  nothing sharp under the HUD row or the bracket. Static ground only - no enemies, no
  craters, no gameplay elements. Colours: 25-27 + 6/8/12/13 + 3 vignette + 2/5
  accents.
- bg_waste: sand and dry grass, rust wreck studs, cool vignette. Colours: 13/8/24/5/11
  + 3 vignette.
- bg_forest: dark needles and moss, warm soil and roots. Colours: 6/25/26/12/2/24 + 3
  vignette.
- bg_snow: pale drifts, blue shade, steel-grey trunks. Colours: 16/11/9 + 3 vignette
  + 4 shadow.
- bg_volcano: basalt and orange lava cracks, warm-dark rim. Colours: 4/2/10/30/5 + 1
  cracks.
- bg_night: indigo ground, steel ruins, lightning glints. Colours: 3/9/11/19/16 + 1
  vignette.

*effects*:
- File: `fx.png` - one sheet, 15 frames in 20x20 cells (sheet_load grid 20x20): 0-5
  explosion (white core -> orange-yellow fire x3 -> grey-lavender smoke x2), 6-7
  muzzle flash (2 frames), 14 shell (dark, drawn small - the orange trail is code).
  Cells 8-13 are spare: sparks and smoke puffs are code-drawn particles, not sheet
  frames. Art inside the used cells is sized 20/8/8 respectively.
- Colours: 28 core, 30 fire, 10 fire mid, 4/11 smoke, 1 shell body, 30 trail.

## MVP art
`games/tower/art/mvp/` is the MVP set, the picture the game runs on before a final
set exists: a placeholder and a zone sketch for every sheet the manifest
(`docs/art-prompts/sheets.json`) gives an `mvp` block. `draw.py` makes both from one
set of shapes - at the game's scale in the palette roles of `mvp.fill` (the placeholder:
the finished sheet's file name, format and size, so `assets/` swaps it for the final
sheet without a line of code), and larger, one flat colour a zone, on magenta (the
sketch: the layout picture the generation is given, its `mvp.legend` saying what each
colour becomes). `placeholders/` and `sketches/` are its output; a change to a size, a
pivot or the geometry in the manifest moves the placeholder and the final sheet
together.

| Sheet | The placeholder, by palette role | Takes a sketch |
|---|---|---|
| `bg_*` | the rim dark, the calm disc and the HUD band in the ground's tone, the footing in soil, the rack in steel with open windows | always; one sketch for the six biomes |
| `tower` | a steel disc with a dark core and the teal ring | if the text route fails |
| `barrel` | a steel barrel with a lit edge and its muzzle brake, the breech on the pivot | always |
| `base` | the steel plate, two indicator slots, two open windows | always |
| `icons` | a gun and a bomb, each one block of steel | if the text route fails |
| `en_walk`, `en_run`, `en_brute`, `en_bomb` | the silhouette of each: abdomen, thorax with wings, a plated body with a visor, a body with a sac; the legs move by two units a frame, the sac blinks | if the text route fails |
| `fx` | a fire disc that grows into smoke, two flash frames, the shell | if the text route fails |
| `icon` | the emblem on its 70-unit lattice: a green disc, a white ring, the teal core, one barrel | always |

The placeholder set is held to the manifest's structural checks only: size, colours on
the palette, hard alpha, one piece a frame, a cycle's drift. Red by design on a
placeholder: a background is not opaque (the rack's windows are holes the game draws
into), the bomber's sac changes two colours between frames.

## Asset prompts
One prompt template per sheet, kept under `docs/art-prompts/` beside this document and
listed here as the registry - the file is the only copy of a prompt, hand-edited in the
file, never duplicated into this document so the two cannot drift. Each file carries a
Parameters table (tool, canvas, cell, frames, palette, init, the seeds of both passes,
the local route), the prompt body with a `{name}` placeholder per parameter (style,
palette with hex, silhouette, states, facing, anchor, format, feel), the sheet's zone
sketch of the MVP set, the `## Kokon prompt` of the local pass and the pixellab call
of the render pass - both ready to send - and a generation log: date, sheet,
generator, seed and the prompt that fed it. Iterations are not kept in the file: they
are in the set folder's `kokon-log.json`. `docs/art-prompts/PIXELLAB.md` holds what a
template cannot: the routes, the palette, the init drafts, the canvas rules, the seed
offsets and the steps from a template to a finished sheet;
`docs/art-prompts/KOKON.md` holds the local pass on this game (the wrappers as frozen,
the routes, the remedies met); `docs/art-prompts/layout.json` is one layout as regions
with captions, for a forge route; `docs/art-prompts/sheets.json` is the
manifest the tools of `tools/art/` check a set against. The general route is
the gyro-tron-dev toolkit's art route (`plugins/gyro-tron-dev/skills/gyrotron-design/references/art-pass-local.md` and on).

The local pass comes first: a draft of every sheet is made with the local image model
and judged by eye (a picture passes when no defect is named and every eye score is at
least 4), its picked picture is the init of the render pass, and the finishing
(`tools/art/finish.py`) snaps the pixels to the palette roles and makes the sheets.
The production log records what landed in the shipped root sheets.

The shipped sheets in `assets/` are the set-px-5 sheets (`games/tower/art/set-px-5/`),
every sheet but `base.png` and `tower.png` (the bake rule keeps the plate and the dome
out of `assets/`; they are drawn into every background). `icon.png` is the emblem. All
six backgrounds ship because the level table loads one per biome. Its render pass ran on
the pixen routes: sprites through `edit-pixen` (the kokon draft as the init plus a brief
of up to 500 characters, `docs/art-prompts/briefs/`), backgrounds through
`generate-image-v2` with the draft as the reference image; the cycles were animated by
`animate-pixminimax` from the approved poses. The routes and the rules of the pass live
in `docs/art-prompts/PIXELLAB.md`, the run's log in `docs/art-prompts/briefs/log.json`.

- `docs/art-prompts/en_walk.md`
- `docs/art-prompts/en_run.md`
- `docs/art-prompts/en_brute.md`
- `docs/art-prompts/en_ember.md`
- `docs/art-prompts/tower.md`
- `docs/art-prompts/barrel.md`
- `docs/art-prompts/base.md`
- `docs/art-prompts/icons.md`
- `docs/art-prompts/fx.md`
- `docs/art-prompts/bg_meadow.md`
- `docs/art-prompts/icon.md`
- `docs/art-prompts/PIXELLAB.md` - the routes, the palette and the set-folder contract
- `docs/art-prompts/KOKON.md` - the local pass on this game
- `docs/art-prompts/layout.json` - one background layout as regions with captions, for
  a forge route
- `docs/art-prompts/sheets.json` - the manifest the tools check a set against; its `mvp`
  block a sheet names the placeholder, the sketch and the legend of the MVP set

Outside the MVP - the full design's backgrounds, one file each, with the bracket baked
in at (70, 184) by the finishing. None is generated yet; each is the promise of its
prompt file:

- `docs/art-prompts/bg_waste.md`
- `docs/art-prompts/bg_forest.md`
- `docs/art-prompts/bg_snow.md`
- `docs/art-prompts/bg_volcano.md`
- `docs/art-prompts/bg_night.md`

## Tiles and backgrounds
One opaque 233x233 background per level, no tiling; the full design has six biomes,
one sheet each (bg_meadow, bg_waste, bg_forest, bg_snow, bg_volcano, bg_night), the
MVP ships the meadow. Contrast ceiling: background luminance stays within the middle
band so sprites (which carry ink outlines) pop. Nothing sharp under the HUD row
(y < 18) or the bracket area (y > 184, x 70-162). A background carries no gameplay
elements - no enemies, no craters, no projectiles, no tower, no HUD; it is the static
ground with the bracket baked in at (70, 184), so the rack and the ground are one
picture, and everything that acts draws over it. The rim is dressed
laconic and static - the meadow's border is a ring of stones - and the calm disc stays
clear: no scattered objects, nothing under the sprites.

## Effects (code-drawn shapes and frames)
- Muzzle flash: fx frames 6-7 at the muzzle, 0.09 s, one per shot - a sharp pop of
  white-yellow.
- Gun tracer: a 1 px line muzzle -> hit point, yellow 175, 0.08 s - a yellow thread that pulls
  the eye to the hit.
- Hit sparks: 4-6 particles of white 15 / yellow 175, 0.3 s - the flinch of a hit.
- Cannon shell: fx frame 14, 0.22 s flight, 1 px smoke trail dots (4) - a heavy lob.
- Explosion: fx frames 0-5 (0.30 s) + expanding ring (code circle, 0.25 s) + 6 debris
  particles + 3 smoke puffs; AoE 14 px - a bloom with a bite.
- Enemy death: 8-12 particles in the type's colours, 0.4 s - the swarm thinning.
- Spawn ripple: an expanding 1 px circle on the ground at the spawn point, 0.4 s - a
  breath at the rim before the walk begins.
- "+n" popups: text scale 1 in white 15, rise 10 px, 0.7 s; 6-slot pool - the score landing.
- Recoil: the barrels pull back 2 px for 0.1 s on each shot - the gun's flinch.
- Shake: +/-2 px for 0.15 s on base damage, plus a red ring flash (alarm 160) around the
  tower - the base wincing.
- Aim cursor: a small chevron at the field edge on the barrel's bearing, pointing
  inward at where the shot lands; dim glow 17, white and jumped onto the locked enemy's
  position while a target is inside the weapon's window - the aiming point, not the
  route to it. No line is drawn from the muzzle to the marker.
- Crater: a dark scorched ring left on the ground where a heavy enemy died; a short
  flash of it on some kills (brute and bomber always, others sometimes), fades by
  shrinking and lightening over ~5 s - the meadow keeps the scar a while.
- Sector edges: dashed 1 px lines along +/-80 degrees; a faint dashed frontier arc.

## Icon concept
The game's emblem: the turret core close up - a teal disc with a white ring, both
barrels up, on the meadow green. One shape that is also its mood: the cold core
against the warm swarm. Legible at a glance and alive at thumbnail size; composed
inside the circle, high contrast, square corners show (the launcher does not mask the
PNG). 210x210, at most 4096 bytes, PNG with alpha. Its prompt file is
`docs/art-prompts/icon.md`, in the Asset prompts registry.

## Concept art prompt
Concept art of a top-down tower-defence game for a smartwatch with a 466x466 round
AMOLED screen, shown head-on: a perfect 466x466 circle filling the frame on a pure
black (#000000) square background, the corners cut away by the circular boundary.

RESOLUTION & CANVAS: Game runs on an internal 233x233 canvas scaled to the 466x466
circular screen (scale 2). Hard, blocky, integer pixel grid: every game pixel is a
crisp 2x2 square block. No sub-pixel smoothing, no anti-aliasing, no bilinear filtering.

STYLE: warm rust tide on cool steel green, chunky top-down swarm silhouettes - flies,
beetles and one steel robot - one dark
ink outline, flat noon light, a held calm. Chunky retro pixel art, crisp edges,
strictly flat fills, no gradients. It is not realistic; it is not busy.

PALETTE: the meadow a low-contrast green-khaki (#5A7D39 ground, #415031 shadow), the
turret and base bracket cool steel (#52718B, #6A9DC5) with a bright teal core ring
(#39BEBD), the swarm warm rust carapaces (#7B3C00, #FFBE83) with one steel-plated
robot brute (#52718B plates, #00FFFF visor), yellow tracers and hazard bands (#FFEA4A), hot
orange muzzle flashes and blast cores (#FFA539), white locks and sparks (#FFFFFF),
dark ink outlines (#290818). Strong value separation: the scene still reads in
grayscale. High contrast for gameplay objects, the background at the lowest contrast.

SCENE: play, mid-wave, the fifth minute - flat noon light on the green meadow, the
swarm's warm rust tide pouring in from the top and flank rim, the steel turret cool at
the bottom with its teal core the coldest light in the scene, the white aim cross on
the rim locked on a charging brute, a yellow tracer cutting across the field, an
orange explosion blooming mid-swarm with a pale ring and greying smoke. Layout: the
turret and its bracket anchored at bottom-centre; the swarm from the top and flank
rim; the HUD row across the top rim - wave "W2/5" on the left, the HP bar at the
centre, the score on the right. Nothing important in the bottom 45 pixels of the
circle - the rim narrows there.

MOOD: warm swarm, cold steel - the calm barrel arcs, the field keeps filling.

Do not show: watch hardware, bezel, lugs, wrist, strap, reflections, glass glare,
UI outside the circular display, text other than what the 5x7 font may show (wave,
score, HP numbers), photorealism, 3D rendering, high-resolution smooth curves,
dense detail, more than the listed colours.

The picture this prompt produced is `games/tower/docs/concept.png` - documentation, never
packed into the game.

## Production log

Actual values as sheets are made, next to the targets. Final prompt names the file in
`docs/art-prompts/` whose body generated the sheet. Status
is `mvp` while a placeholder of the sheet is what ships and `final` once the finished
sheet of a set folder is the one in `assets/`.

| File | Target frames | Actual frames | Status | Final prompt | Note |
|---|---|---|---|---|---|
| bg_meadow.png | 1x233x233 | 1x233x233 | final | set-px-5 render (generate-image-v2, seed 8600, briefs/bg_meadow.txt), rack and dome baked in | |
| bg_waste.png | 1x233x233 | 1x233x233 | final | set-px-5 render (generate-image-v2, seed 8701, briefs/bg_waste.txt), rack and dome baked in | the rim of the calm disc is dressed |
| bg_forest.png | 1x233x233 | 1x233x233 | final | set-px-5 render (generate-image-v2, seed 8602, briefs/bg_forest.txt), rack and dome baked in | |
| bg_snow.png | 1x233x233 | 1x233x233 | final | set-px-5 render (generate-image-v2, seed 8703, briefs/bg_snow.txt), rack and dome baked in | snowmen and snow forts on the rim |
| bg_volcano.png | 1x233x233 | 1x233x233 | final | set-px-5 render (generate-image-v2, seed 8604, briefs/bg_volcano.txt), rack and dome baked in | the lava ring kept by decision |
| bg_night.png | 1x233x233 | 1x233x233 | final | set-px-5 render (generate-image-v2, seed 8605, briefs/bg_night.txt), rack and dome baked in | |
| base.png | 1x92x40 | 1x92x40 | final | set-px-5 render (edit-pixen, seed 8607, briefs/base.txt) | baked into the backgrounds, not shipped |
| tower.png | 1x26x26 | 1x26x26 | final | set-px-5 render (edit-pixen, seed 8506, briefs/tower.txt) | baked into the backgrounds, not shipped |
| barrel.png | 1x32x32 | 1x32x32 | final | set-px-5 render (edit-pixen, seed 8516, briefs/barrel.txt) | pivot canvas kept |
| icons.png | 2x16x16 | 2x16x16 | final | set-px-5 render (edit-pixen, seed 8508, briefs/icons.txt) | |
| en_walk.png | 4x24x24 | 4x24x24 | final | set-px-5 clip (animate-pixminimax, seed 8550), frames 0/1/6/7 | |
| en_run.png | 3x16x16 | 3x16x16 | final | set-px-5 clip (animate-pixminimax, seed 8562) of the 16x16 pose (edit-pixen, seed 8561), frames 0/1/2 | generated at the cell's own size |
| en_brute.png | 4x40x40 | 4x40x40 | final | set-px-5 clip (animate-pixminimax, seed 8553), frames 0/2/5/7 | the arms swing in counter-phase |
| en_ember.png | 4x24x24 | 4x24x24 | final | set-px-5 clip (animate-pixminimax, seed 8554), frames 3/0/5/6 - dim and charged states | |
| fx.png | 15x20x20 | 15x20x20 | final | set-px-5 (edit-pixen seeds 8514/8515, briefs/fx_*.txt): the seed fireball scaled per cell, the flash pair and the shell | |
| icon.png | 1x210x210 | 1x210x210 | final | set-px-5 (pixen, seed 8950, briefs/icon_pixen.txt): 208x208, a 1px transparent border to 210, a 16-colour indexed PNG | 3516 bytes; the white field around the badge flood-cleared to alpha 0; made outside the finishing (the manifest entry is `draft_only`) |
