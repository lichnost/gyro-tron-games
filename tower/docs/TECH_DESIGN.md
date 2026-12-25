# TECH_DESIGN: TOWER

How the game is built: geometry, the aim filter, the still-picture presentation, memory. The GDD owns
what the game is, ART.md owns what it looks like, this owns how it works.

## Files

`games/tower/tower.c` - one file, sections: api and state, aim filter, world geometry,
enemies, weapons, waves and levels, particles, render, HUD, menu and saves, sfx, the
`tat_game` descriptor. If it grows past ~2000 lines the aim filter moves to `aim.c`
(the precedent of `games/highnoon/ambush_kit.c`). `game.json` carries
`"api_major": 1, "api_minor": 9`, `"status": "production"`, accent [70,200,90].

## Geometry

`T->canvas_create(2, 0)` gives a 233x233 palette canvas; one canvas pixel is two panel
pixels. Everything stays inside the safe radius 111 around the canvas centre (116, 116).

| Element | Value (canvas px) |
|---|---|
| Tower pivot P | (116, 164) |
| Muzzle | `P + 20*dir(barrel)` - the end of the barrel sprite, drawn turned to the bearing |
| Defence ring | radius 24 around P; an enemy reaching it damages the base |
| Sector | +/-80 degrees from "up"; spawn radius = the safe circle's boundary along the enemy's bearing, minus 8 px |
| Weapon rack | the bracket baked into the background; two windows 27x19 at (83, 197) and (122, 197); indicator slots above: the gun's bullets (12 x 2 px, colour tracks heat/jam), the bomb's flames (6, one per shell) |
| HUD | y 8-16: wave left, HP bar 60 px centred, score right |

Base coordinates are polar around P: an enemy is `(r, theta)`, theta in degrees,
0 = up (away from the rack), positive clockwise. `dir(a) = (sin a, -cos a)`.

The scene is drawn upright and presented through `canvas_present_rotated(cv, roll)` -
the racer's presentation: a world point at bearing `w` draws at screen bearing `w` from
P, and the whole frame turns by the watch's gravity roll, so turning the watch steers
the barrel while the picture itself stays level with the world instead of spinning with
the hand. Every enemy sprite turns about its centre to its bearing, so the head leads
the motion. The hit test is `|wrap180(theta_enemy - aim)| <= window`. The aim cursor sits on
the field edge at the spawn radius along the barrel's bearing - the point a shot from
the barrel reaches - and jumps onto the locked enemy's position; nothing is drawn
between the muzzle and it.

## Background world layout

The six biome sheets share one ground layout: the same zones in every biome, filled
with that biome's material, so every level reads as the same field in different
weather. Zones are given in canvas pixels (233x233, centre (116, 116), x right,
y down) and respect the fixed geometry of the table above: the HUD band and the
rack area are the flat ground under the HUD and the bracket, the tower pad is the
worn footprint under the turret pivot P, the defense perimeter arc and apron frame
the firing stance, the base flanks carry grounded environmental storytelling
(spent brass, cable trenches, packed maintenance paths, slag vents, or supply ruts),
and the rim bands ring the playfield just inside the vignette. Each biome prompt
in `docs/art-prompts/bg_*.md` carries the same zones as a MOSS-Image-Base layout JSON
for the 1024x1024 generation canvas, scaled by `bbox = round((coord - 116.5) * 1024 / 233)`
about the 1024 centre (512, 512); bbox order yxyx, origin at the canvas centre.
The sheet is downscaled to 233x233 after generation and blitted whole; if the
generation resolution changes, every bbox must be rescaled with the same formula -
the boxes do not resize themselves.

| Zone | Box (x, y, w, h) | Carries |
|---|---|---|
| ground | (0, 0, 233, 233) | the base mid-tone field in the biome's ground fill |
| rack area | (70, 184, 92, 40) | flat base fill - the bracket sheet bakes in here (`bake` in `picks.json`); the HUD row draws straight over the ground |
| tower pad | (98, 144, 36, 40) | circular worn ground footprint directly under pivot P - the dome sheet bakes in here (103, 151) |
| defense arc | (76, 120, 81, 28) | faint scorched / compressed arc just forward of the turret defense ring (r=24) |
| base flank left | (42, 144, 32, 44) | environmental detail left of turret: spent shell brass, cables, worn ruts |
| base flank right | (159, 144, 32, 44) | environmental detail right of turret: spent shell brass, supply ruts, tool wear |
| rim top | (44, 26, 144, 40) | the biome's natural ground detail |
| rim left | (18, 66, 26, 82) | the biome's natural ground detail |
| rim right | (190, 66, 26, 82) | the biome's natural ground detail |
| rim bottom-left | (18, 148, 52, 56) | outer perimeter detail beside the base flank |
| rim bottom-right | (163, 148, 52, 56) | outer perimeter detail beside the base flank |
| vignette | (0, 0, 233, 233) | darkening toward the round rim, strongest in the outer ~20 px |

The layout balances atmosphere with gameplay clarity: details around the gun
and base provide grounded environmental storytelling (faint spent brass specks,
crushed soil, cable tracks, scorched exhaust arcs) while strictly avoiding shapes
that could be mistaken for active targets or HUD elements. Details remain flat
ground texture, low-contrast, with no high-frequency clutter under the HUD row
or directly inside the weapon cards. Centre playfield stays open and readable.

## Aim steering

The anchored wheel (the racer's), kept to the roll: the gravity vector is low-passed
(0.12 s EMA) to take out hand tremor, and the wheel angle is `atan2f(gravity_x,
gravity_y)` while the vector's horizontal part is big enough to have a reference
(lying flat, the last angle holds). A rightward turn raises the aim; nothing here
reads pitch or the gyro.

- `roll0` is captured at level start, at each wave start and after wake (the hand does
  not sit at neutral).
- `s = (roll - roll0) / (FULL_AIM / T->tilt_sensitivity())`, with `FULL_AIM` 0.70 rad
  (the racer's `FULL_LOCK`); dead zone 0.06, then `0.65*s + 0.35*s*|s|` (gentle in the
  middle, full authority at the ends).
- `aim` eases toward `s * 80` with an 0.08 s EMA - the wheel does not snap.
- PWR: the weapon toggles (gun / cannon); no shot goes out with the press.
- A touch press with the finger in the top fifth of the screen (`y < TAT_SCREEN / 5`)
  sets the re-anchor flag instead of firing; anywhere else the touch is the trigger.

## State machine

`ATTRACT -> WAVE_INTRO (1.4 s, "WAVE n") -> PLAY -> WAVE_CLEAR (1.4 s, banner) -> next
WAVE_INTRO | LEVEL_CLEAR`; `GAME_OVER` when base HP reaches 0. `keep_awake()` returns
true outside ATTRACT. The frame is repainted whole every frame (one
`canvas_present()`); no dirty flags - the field is never static.

## Waves and spawning

A wave is a table of `{kind, count}` plus a spawn pause. The schedule is generated from
`T->random()` at wave start: the kinds are shuffled into one queue, each spawn's bearing
is uniform in +/-78 degrees. One enemy spawns per pause tick (0.9-1.8 s by wave). The
emulator's seed makes a run deterministic.

Level 1 "Meadow":

| Wave | Composition | Spawn pause |
|---|---|---|
| 1 | 6 walkers | 1.8 s |
| 2 | 8 walkers + 3 runners | 1.4 s |
| 3 | 6 walkers + 6 runners + 1 brute | 1.2 s |
| 4 | 8 runners + 3 brutes + 2 bombers | 1.1 s |
| 5 | 10 walkers + 6 runners + 4 brutes + 3 bombers | 1.1 s |

A `level_t` holds `{bg, name, waves[], n_waves}`. The six levels (Meadow, Waste,
Forest, Snow, Volcano, Night) share this wave table and one scaling rule, applied when
the wave is built: each kind's count grows by 20% of the base per level
(x1.0 at Meadow .. x2.0 at Night) and the spawn pause shrinks by 10% per level
(x1.0 .. x0.5). The score, the gun and the shells carry across a level switch; the base
repairs 10 HP. Clearing Night ends the run with `VICTORY`. The deepest level reached is
saved as `level` (1-based), the best score as `best`.

## Enemies

`enemy_t[32]` pool, fields: kind, `(r, theta)`, hp, state (SPAWN 0.3 s ground ripple ->
MOVE -> HIT_BASE), state timer, anim timer, flash timer. Stats per kind:

| Kind | HP | Speed (px/s of r) | Base damage | Score | Frames |
|---|---|---|---|---|---|
| Walker | 3 | 14 | 2 | 25 | 4x24x24 |
| Runner | 1 | 26 | 1 | 10 | 3x16x16 |
| Brute | 9 | 8 | 4 | 60 | 4x40x40 |
| Bomber | 4 | 12 | 6 | 40 | 4x24x24 |

The Frames column is the ART.md target; `begin` loads every sheet at its cell size,
and `blit` centres each frame on the sprite's position, so a bigger sheet only makes
the same enemy draw bigger.

The brute takes half gun damage; the bomber speeds up (x1.75) inside r < 48. Removal is
swap-with-last. On death the enemy turns into particles and sometimes leaves a crater
(see Effects pools).

Hit test for the gun: the enemy with the smallest `|wrap180(theta - aim)|` that is
within the weapon's window and inside the field; the cannon aims at the enemy nearest
`aim` within +/-8 degrees, else the shell flies to max range.

## Weapons

| Weapon | Rate | Damage | Ammo |
|---|---|---|---|
| Gun | 6/s, automatic while held | 1 (0.5 vs brute) | heat: 12 shots then a 1 s pause; recovers 3/s while not firing |
| Cannon | 1 per shell flight (0.45 s) | 6 at the blast centre falling to 2 at 14 px, AoE 14 px | 6 shells per wave, +1 per brute kill, cap 6 |

An empty cannon dry-clicks. Firing is blocked while the pause menu is open; the whole
screen is the trigger - a touch anywhere, the base panel included, fires.

## Effects pools

Static pools, nothing allocated in `update`/`draw`: 64 particles (kind, pos, vel, age,
colour, size), 8 projectiles (shell flight + trail), 6 popups, 8 craters. A crater is a
ground scar left where an enemy died - a dark ring that fades by shrinking and
lightening over ~5 s; a brute or a bomber always leaves one, a gun kill leaves one on a
chance (~1 in 3). Shake and recoil are two scalars with decay. The white hit flash is a
one-frame palette remap applied while blitting (every nonzero index -> `I_WHITE`), the duckhunt
`sprite_centre(..., rem)` approach.

## Memory

Background 6 x 54 KB + sheets ~20 KB in PSRAM via `sheet_load` (loaded once in `begin` -
the API has no `sheet_free`); a ~217 KB transient decode buffer for a background
during `sheet_load`, inside the console. All six biome sheets (one per level, see
ART.md) load in `begin` and stay resident: a level switch must not stall on I/O, and
the memory budget carries them from the start. The game's own state (enemy pool,
particles, projectiles, popups, craters, filter) is a few KB in a static struct; nothing measured
in tens of KB is static - that is what `T->alloc()` is for, and nothing here needs it.

## Sound

All through `T->tone()` via `tone1()`; the list is in SOUND.md.

## Saves and snapshots

Saves are ints under string keys: `best` (score), `wave` (best wave reached), `steer`
(0 TOWER / 1 WORLD, limit 2). `save_get` leaves the value alone when nothing is stored,
so the initialiser is the default.

The deep-sleep snapshot (`state_save`/`state_load`, versioned blob): wave index, score,
base HP, shells, heat, steer mode. Enemies in flight are not kept - the wave restarts
at its schedule's beginning. Anything older than the format knows is refused, not
guessed at.

## Menu

Swipe left opens the console menu; rows: sound (the console's row), `AIM ASSIST:
MIN/LOW/MID/MAX` (cycles and saves), `RESTART GAME`, `HOW TO PLAY` (the two-page
welcome wizard; it replaced the BEST row, which the attract screen already shows).
RESUME and HOME are the
console's.

## Aim assist

While playing, the enemy nearest the barrel line takes the wheel over inside the
level's window of degrees, and the aim eases toward its bearing on the level's time
constant - MIN is a nudge (3 degrees, slow), MAX snaps hard (25 degrees, fast). The
steering still speaks first each frame, so a deliberate wrist turn wins over the pull.

## Autoplay (test only)

`TOWER_AUTOPLAY` (passed through the screenshot tool's `defines`) scripts a full level:
the aim tracks the nearest live enemy, the gun fires while any enemy is in window and
the cannon is used on brutes (and on the last enemy of a wave when shells remain). It
logs through `T->log` per wave: `autoplay: wave N clear score=.. hp=.. shells=..` and
`autoplay: LEVEL CLEAR score=..` / `autoplay: GAME OVER wave=..`. `TOWER_AUTOPLAY_NOFIRE`
is the same autopilot minus firing, for the loss path. Compiled out otherwise.

## Verification

- After every change: `compile_game` for `tower`; `screenshot` with a script such as
  `wait 1; shot title.png; tap 233 233; wait 0.5; shot help1.png; tap 233 233; wait 0.5; shot help2.png; tap 233 233; wait 2; shot play.png; pitch 25; wait 0.5; shot aimed.png; swipe 400 233 60 233 0.25; wait 0.6; shot menu.png`
  (run fresh: a first launch detours the attract tap through the two-page HOW TO PLAY
  wizard, `screen=tower_help`, before the level starts);
  `golden=true` for regressions (same seed, same pixels), goldens in
  `games/tower/tests/golden/` (title, help1, help2, play, aimed, menu). Forge jobs
  (disposable candidates) live under `build/forge/tower*/` per the repo rule that everything disposable is under `build/`.
- `defines: ["TOWER_AUTOPLAY"]` with `wait_log` scripts a whole level, win and loss.
- `EMU_PSRAM_MB=2` and `EMU_HEAP_MB` for the memory budget; the presenter's fps shows
  no missed frames.
- On hardware: steer feel in the turn, the PWR weapon switch, readability of panels and pips.
