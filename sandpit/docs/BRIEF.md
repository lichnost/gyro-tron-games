# SANDPIT: game brief

A jar of sand and water on a round screen: tip the watch and whatever is in the jar
obeys the pull; touch the glass to pour more of whatever tool is chosen; click PWR to
shake the jar. It was built to be the small toy the console did not have - no score,
no clock, nothing saved - and to carry a real cellular-physics rulebook (sand heaps
and sinks, water levels, nothing moves uphill) in one small C file against
`tat/tat_api.h` alone. Pack: `python tools/mktat.py games/sandpit`. API:
[docs/reference/GAME_API.md](../../../docs/reference/GAME_API.md); this brief follows
[the per-game brief standard](../../../docs/reference/GAME_BRIEF.md).

## Product contract

- **Tilt is the only control that moves the jar; touch only pours.** The pull comes
  from the sensor's in-plane gravity, clamped to 1 g: a jolt reads as a shake, not as
  stronger gravity.
- **Lying flat is a dead zone.** A watch on a table reads in-plane residue, and none
  of it may move the sand; nor may a turn of direction wake a flat jar - on a table,
  direction is noise.
- **A sleeping jar answers a real turn of the pull** (about six degrees or more,
  `SAND_WAKE_DOT`): the heaps were shaped for the pull they slept under, and a tilt
  that means something wakes them. A trembling hand does not.
- **Flipping the jar jostles it, honestly.** A fast flip reads as a jolt and kicks
  the grains - a flipped jar sloshes; so does a jar shaken by hand or by a PWR click.
- **Nothing is ever lost.** Grains conserve: pouring, sinking through water, tilting,
  shaking - the counts only change when the finger pours or erases. One grain per
  cell, every grain inside the glass, forever (`check` fixture).
- **The finger is not part of the jar.** The tools row is not glass: a finger resting
  on a chip pours nothing into the jar.
- **Nothing is saved.** The toy is the jar while it is open; closing it empties the
  jar, and the next open pours a fresh stream from the top. No snapshot, no keys, no
  clock, no score.
- **The look is the jar.** The glass is the biggest circle of cells that stays inside
  the screen's own circle, with a rim and an upper-left shine built from the same
  grid the sand lives on; every grain is a four-screen-pixel cell, two shades per
  material as texture.

## Pages

Screen names are the `screen=sandpit_jar` line the game logs on entry
([GAME_API](../../../docs/reference/GAME_API.md#screen-names-and-debug-hooks-the-conventions-that-make-a-game-testable)),
plus `screen=sandpit_welcome` while the how-to card is up:

| Page | Shows | Goes to |
| --- | --- | --- |
| Welcome (`sandpit_welcome`) | the how-to card over the living jar: tip it, touch pours, PWR or a jolt stirs | Jar (a tap; its press pours nothing) |
| Jar (`sandpit_jar`) | the jar, the tools row, whatever is in it | - (the only page; the pause menu and the power menu live over it) |

Every launch opens on the welcome card - the toy saves nothing, so it greets every
open - and the pause menu's HOW TO PLAY row brings it back over the running jar. Touch
the glass pours the chosen tool; the tools row (SAND / WATER / STONE / ERASE) switches
on a tap; a PWR click shakes; swipe left opens the console's pause menu (sound,
RESTART GAME - which empties the jar and pours the opening stream again - and HOW TO
PLAY); BOOT is home. While the card is up the glass takes no finger: the dismissing
tap pours nothing, and the jar keeps falling behind the panel.

## Module map

- `sandpit.c` - the whole game: the cell grid and its occupancy map, the grain pool,
  the physics step (buckets downhill-first, travel, slide-or-stop, sink, dip, level
  walk, wake-on-write), the finger, the shake, the glass renderer, the tools row, the
  fixtures. No file is pure logic: the physics is exercised through the emulator,
  where the real code runs.
- `tune.h` - every feel number, with its why (the tuning knobs below).
- `tests/test_physics.py` - the rules as tests: conservation and invariants, the dead
  zone, water levels where sand does not, downhill flow where a nudge does nothing,
  the sink, the shake, stone's indifference, determinism.
- `tests/test_content.py` - the tools row's labels through the content-fit lint.

## Physics rules (the rulebook)

The rules the tests hold the game to, in the order they matter:

1. **The clock is the step, not the frame.** Whole-cell moves at a fixed 16 ms
   (`SAND_STEP_MS`), up to two a frame; a late frame drops to one step a frame for a
   while (`SAND_LATE_MS`, `SAND_SLOW_MS`) - slow motion, not a backlog.
2. **Gravity is the in-plane pull**, clamped to 1 g, dead under `SAND_FLAT_G`. At
   flat the step still runs - earned speed drains, grains settle - but nothing
   accelerates and no roll is worth trying.
3. **Nothing moves uphill.** A blocked grain slides along a screen axis only when
   that axis carries enough of the pull (`SAND_MINDOT`), and keeps only part of its
   speed along that axis (`SAND_FRIC`) - the blocked part is lost; grains do not
   bounce.
4. **Sand holds a heap.** A resting grain rolls off its heap with a chance per step
   (`SAND_REPOSE`, scaled by the pull, so at 0 g nothing avalanches) onto a downhill
   diagonal - the angle of repose. Sand also **sinks through water**: standing on
   water is not rest; the grain swaps with the water below it with a chance per step
   (`SAND_SINK`) until it is under.
5. **Water levels.** It settles into dips (a downhill diagonal, like the repose) and
   walks along the true level line - the direction perpendicular to the pull - for a
   hole to fall into (`WATER_SPREAD`, `WATER_LEVEL_CHANCE`). Both moves are
   monotonically down.
6. **A surface grain does not shuttle.** The dip and level moves refuse a cell the
   grain has just been in (a four-cell memory): a surface may offer two equally good
   spots, and taking turns between them is perpetual motion, not water.
7. **A grain whose eight neighbours are all taken is asleep** - for sand, water
   neighbours do not count as taking (water is the room it sinks through). A write
   beside a sleeping grain wakes it: an undermined column falls. Nowhere to go is
   sleep too, so a settled jar sleeps entirely (`awake=0`).
8. **Grains are processed downhill-first**: buckets along the pull in quarter cells,
   walked from the deepest, so the ones above fall into the room the ones below
   leave. A grain woken by this step's writes waits for the next one - one step per
   layer of a collapse.
9. **A sleeping grain wakes when the pull turns** (`SAND_WAKE_DOT`, about six
   degrees) against the direction it recorded when it fell asleep. At flat nothing
   wakes for direction, and a grain that slept at flat wakes at the first real pull.
10. **A shake is a jolt or a lost gram**: the reading leaving 1 g by `SAND_SHAKE_OFF_G`
    or jumping `SAND_SHAKE_JOLT_G` between frames kicks every grain (`SAND_SHAKE_KICK`),
    with a cooldown. A PWR click is the same kick by hand.

## Save layout

Nothing. The game takes no namespace keys, writes no blob, keeps no snapshot:
`state_save` returns 0 and `state_load` refuses - the API's "nothing to keep". The
descriptor's id `sandpit` is the namespace name nothing uses; never rename it. A
future save (say, a kept jar) appends to this section here before any code ships.

## Tuning knobs

All in `tune.h`, each with its why beside it. The ones a playtest reaches for first:

- `SAND_ACC` / `SAND_VMAX` / `SAND_DRAG` (and the water triple) - the fall: how fast
  a grain reaches full speed, the 9-cells-a-step ceiling (a grain crosses the jar in
  under two seconds; the move still lands cell by cell, so nothing tunnels), and the
  air drag.
- `SAND_REPOSE` / `WATER_LEVEL_CHANCE` - how fast heaps creep flat and pools level:
  the toy's pacing when nothing is being poured.
- `SAND_SINK` - how eagerly sand goes under water.
- `SAND_WAKE_DOT` - the six degrees that separate a deliberate tilt from a trembling
  hand.
- `SAND_FINGER_R` / `SAND_POUR_RATE` / `SAND_ERASE_RATE` - the finger: a disc seven
  cells across, three grains a step, two dozen erased a step.
- `SAND_STEP_MS` / `SAND_MAX_STEPS` / `SAND_LATE_MS` / `SAND_SLOW_MS` - the frame
  budget: this is the knob that trades against it (two steps a frame, slow motion
  when the machine cannot keep up).

## Test hooks

Screen name: `sandpit_jar`. Fixture commands, through `tat_dbg` (the emulator's
`dbg "<command>"` script word; every command goes through the game's own paths, so
what a scripted run sees afterwards is a state play could have reached):

- `stats` - `sandpit_state grains=<n> sand=<n> water=<n> stone=<n> awake=<n> mode=<m>
  tilt=<mx>,<my>`: the jar as key=value, assertable with `expect_log`. Mode switches
  (chip tap or fixture) log the same line.
- `check` - `sandpit_check ok cells=<n>` or `bad <what>`: one grain per cell, every
  grain inside the glass.
- `pour <mat> <n> [half]` - n grains of sand|water|stone rain in from above; a
  half-width in cells narrows the stream.
- `mode <m>` - the tool becomes sand|water|stone|erase.
- `settle <steps>` - up to n physics steps, or fewer if everything sleeps first.
- `shake` - the shake kick, the way a PWR click gives it.
- `clear` - an empty jar.
- `com` - `sandpit_com sand=<x>,<y>,<n> water=<x>,<y>,<n>`: each material's centre
  of mass, cells from the glass centre.
- `level [mat]` - `sandpit_level worst=<n>` (or `dry`/`flat`): the material's worst
  surface deviation from level, in cells along the pull; defaults to water.
- `above` - `sandpit_above n=<k>`: sand grains resting above the water's surface -
  the sink's own claim is zero.
- `awake` - `sandpit_awake sand=<n> water=<n> at <x,y>:<m> ...`: who is still awake,
  and where (a diagnostic for physics work).
- `peek <x> <y>` - the 3x3 neighbourhood, as `.`/`#`/`s`/`w`/`t` (a diagnostic).

The tests (the [pyramid](../../../docs/reference/GAME_API.md#testing-a-game-the-pyramid-the-pattern),
from the repo root; each needs the emulator's compiler):

- `python games/sandpit/tests/test_physics.py` - the rulebook as tests (eight of
  them: conservation, the dead zone, leveling, downhill flow, the sink, the shake,
  stone, determinism). Seeded, so a failure replays.
- `python games/sandpit/tests/test_content.py` - every declared string fits its box:
  the tools row's labels their chips, the welcome card's lines their panel.
- `python tools/playtest.py sandpit` - the scenarios: the jar and a finger's pour,
  the tools row, the shake (each dismisses the welcome card first with its tap;
  goldens pin the settled jar, the tools row, the tipped jar).

The toy has no winnability layer: there is nothing to win, and the difficulty knobs
do not exist. The physics suite above is the pyramid's layers 1 and 4 in one file -
invariants and anti-funnel (a nudge must move nothing) are the same tests here.

## Known gaps

- Measured in the emulator (2026-12-20): the package is 28.0 KB of code, a settled
  900-grain jar sleeps entirely (awake=0), and the physics suite runs its ~40 000
  settle steps in a couple of seconds on a plain desktop build. No numbers from the
  watch yet - the first on-device session records them here (frame time while the
  rain is falling is the one that matters; the game presents only while something
  moves).
- The finger pours into empty cells only; it does not displace grains like a solid
  disc would (pushing a heap aside with the finger is not in the rulebook yet).
- Water does not percolate through sand: poured onto a sand heap it rides the slope
  (honest, and a deliberate limit - a wet-sand model is a different toy).
- The renderer redraws every cell each present and leans on the presenter's band
  diffing to keep the push small; a per-cell history like the console screens keep
  would cut the CPU side further if the watch ever needs it.
- Deliberately absent: bubbles, springs and other materials; any save; any score.
  The toy is the jar, the finger, the tilt and the shake.
