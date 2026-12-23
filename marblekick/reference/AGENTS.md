# Marble Kick: game brief

A wooden labyrinth toy seen from above, with a felt pitch inside: tilt the device and the ball rolls like a marble,
round wooden walls, past pegs and holes, into the goal cut into the rim. Twelve levels ramp up: 1-2 teach tilting,
3-4 walls and detours (and the first hole), 5-6 moving defenders, 7-8 the keeper and a goal that swings, 9-12 all of
it together. Built to answer whether tilt feels good for a 6-year-old holding the device in its case; Tilt FC reuses
the shared tilt input, not this game's code or look. Design and slices:
`docs/superpowers/specs/2026-09-27-marble-kick-design.md` (slice 1, "Roll", is what exists).

The shared app brief (`apps/porthole/AGENTS.md`) covers what every game shares. This file has Marble Kick's product
contract, module map and Save layout.

## Product contract

- **Tilt is the only control.** During play every tap is ignored: a hand holding the case may brush the glass.
  The way home is the shell's orange sign at 12 o'clock (`ui::sign565`, the same on every page, over the bumper on
  the rim; the tray is drawn turned half round, so every goal sits at the bottom, clear of the sign). Leaving the Play page takes holding it for 0.6 s (`ui::Hold`, os/ui.h: a white ring fills around it;
  letting go early does nothing, a finger that drifts on the sign still counts, and one that drifts off and back
  starts over); on the other pages it is a plain tap. Taps move on from the Goal and Done pages only.
- **Neutral is how the kid holds it, any way.** Every visit starts on the Calibrate page, the how-to card
  (`os/howto.h`, pose `TRAY`): its ring fills while the board is held still and stores that grip as level (a jolt
  pauses it). Until the kid scores a first goal (and again after two weeks away, and on every open in demo mode) the
  card then says "Hold flat, tip gently. / Roll it in the goal." and a tip starts play (the tip rolls the ball: that
  is the lesson); afterwards a full ring starts it. Such a teaching visit is the first level straight away: the
  level coin and the Goal page's stars wait until its goal; demo mode always plays level 1. Tilt is gravity turned by the rotation that lays that neutral flat:
  from upright, leaning back rolls the ball up and leaning forward rolls it down (toward the goal), as far as from
  lying flat.
- **A puzzle, not a funnel.** Tilting straight at the goal wins levels 1-2 only: from level 3 on, a greedy player
  (full tilt at the goal's mouth wherever it is, from each of three grips) must not score in 20 s (`greedyFails` in
  the test). Walls and cups catch it, holes swallow it, the keeper and a moving goal want timing. Three optional stars
  per level reward the long way round; the best count per level is kept.
- **Nothing punishes.** No timer, no lives, no score. A peg only nudges the ball; a hole only sends it back to the
  level's start after a short sink (its stars stay picked up, the level's clock runs on); a level is only not finished
  yet. The ball is never stuck for good: wherever it comes to rest under a tilt, some other tilt frees it
  (`neverStuck` samples resting spots on every level), no gap is ball-sized (`noBallSizedGaps`: narrower, or a ball's
  width plus 8 px), the goal's mouth has no corner to park in, and every level can be played to its goal:
  `host/test_marble_bot.cpp` steers a closed-loop bot along the ball's path from the level's recorded solution,
  reading the ball each frame and tilting through a seeded noisy sensor (`host/chaos_imu.h`'s calm rooms `table`,
  `hand`, `drift`) and a neutral its own calibration settled, from three grips, and it must score on every level
  within 3x the recording's time (at most 30 s) on a fixed set of 50 seeds a room (`make test` runs 10 a room, `make
  chaos` and the nightly sweep all 50). The same test plays a kid's hands (240 ms late, 5 corrections a second, at
  most 350 mg, aim a few degrees off; knocked back twice by one defender or the keeper, it parks clear of that mover's
  track for 0.5-1.5 of its periods, then goes on), with 30 s a level, and prints a per-level table (share solved,
  median time, hole gap, bumps, stars) for judging difficulty; over the fixed set every level must be solved in at
  least 80 % of its 450 runs (make test's subset only reports it). The recorded solutions themselves are a physics
  regression and the playtests' input, not a proof of solvability: `host/test_marble.cpp` replays them open loop,
  exactly, from a perfect sensor and three grips, each tilt turned into a real 1 g reading by the test's own inverse
  of the tilt mapping, so any change to the physics or a level shows; under any sensor noise an open-loop replay can
  miss, which says nothing about the level. That the mapping itself tilts the right way is checked separately, against
  plain rotations.
- **Its own look** (root rule 7): walnut rim, maple tray with turned grain, striped felt with pale grass lines (so the
  ball and the rails are the only cream things on it), maple rails with a lit top edge and a dark side (light from
  the top left; joined rails read as one), red lacquer pegs and defenders (with a groove pressed into the felt along
  a defender's track), a brass keeper in a red band, dark holes with a maple lip, brass stars each on a dark felt pad
  in a dark brass ring, brass posts, a brass bumper on the wall under the home sign and coins, a cream ball, wooden letter
  blocks. Rails
  and grooves are drawn from their segments row by row, not as rounded outlines, so a slanted one keeps even
  edges. Colors live in `render.cpp` only. No font: the glyphs (digits, `GOAL!`, and the capitals
  and `,.` of the how-to card's words) are 5x7 cells drawn in code and logged to `gfx::textLog` for the UI audit; the
  card draws its words in capitals, chalk and brass over the darkened tray (`paint::card`, `canSpell` checks them).
- **No sound** in slice 1 (`soundOn()` is always false).

Pages (screen names are prefixed `mk_`; the home sign at 12 o'clock leaves from every one):

| Page | Shows | Goes to |
| --- | --- | --- |
| Calibrate (`mk_calibrate`) | the how-to card over the tray: hands holding the board flat and a ring that fills while it is still, then the two lines and "Tip to start" | Play (the tip, or the full ring once taught: neutral stored) |
| Play (`mk_play`) | the level (rails, pegs, holes, stars), the ball, the level on a brass coin | Goal (the ball's center crosses the rim in the mouth) |
| Goal (`mk_goal`) | pennants on the posts, `GOAL!` blocks, this run's three stars | the next level's Play (a tap or 2 s), or Done after the last |
| Done (`mk_done`) | pennants, 3 s of confetti, twelve level coins with their best stars (the top row clear of the sign), the red button | Play on a coin's level, or level 1 (button) |

After all twelve, the next visit queues level 1.

## Module map

Everything is in `namespace marble` (Pets Club owns the global `Game`).

- `tune.h`: the feel knobs: dead zone (87 mg), full tilt (423 mg), acceleration, felt drag, rolling friction, top
  speed, rim and peg restitution, the 5 ms substep, the Goal page's 2 s. Retune here after playing on the device.
- `physics.h` / `physics.cpp`: tilt from the 3D neutral (`tilt::from` in `os/tilt.h`, Rodrigues onto face-up; the
  Calibrate page's neutral is the how-to card's ring, `howto::Card::neutral()`) to acceleration, one
  substep (roll, move, bump off pegs (a moving one hits back with its own velocity: a nudge), rails (capsules
  `RAIL_R` thick) and the bumper (`KNOB_Y`, `KNOB_R`), then the rim; drop into a slow-enough hole, pick up stars), goal detection. The
  ball's center may be on the felt or in the goal's mouth, a channel `goalHalf - POST_R - BALL_R` either side of the
  goal's line; outside, it goes back to the nearer of the two edges, so a ball rolling along the rim flows into the
  mouth. The mouth is worked out in the goal's own frame at `goalAngle(t)`, so a moving goal is the same channel,
  turned; the keeper and the posts ride with it. Everything that moves follows the level's clock (`Ball::ms`), which
  starts at the first real tilt and runs on through holes, so solutions replay exactly. Floats in panel px from the
  tray's center, +y down, in the level's frame (goal at the top); game.cpp turns that frame half round onto the
  glass (`sx`, `sy`, the net's angle plus `TURN`) and the screen's tilt half round into it, so every goal is drawn
  at the bottom and the bumper sits under the home sign. Geometry: `PITCH_R` 188 (the felt's edge), `BALL_R` 20, the bumper at (0, 195) r 30. At
  `V_MAX` the ball moves 3 px a substep against a 27 px contact distance at a rail or a 7 px peg: no tunneling. No
  drawing. Holes: `HOLE_SKIM`, `SINK_MS`, `RESPAWN_MS` in `tune.h`.
- `levels.h`: `LEVELS[]` (`inline constexpr`: one copy in the image): per level a start, the goal's width and how it
  moves (`GoalMove`: `FIXED`, `SPIN` degrees a second turning back every period, or `SWING` between two angles),
  pegs (`peg`, `defender` on a line, `keeper` across the mouth), rails, holes, three stars, and its solution
  (`Step{tx, ty, ms}`: milli-g from neutral, whole 40 ms frames). The index is persisted (the save holds an index
  and per-index stars): append levels, never reorder or remove; a level's content may change. A changed level must
  keep the rules above (`build/host/test_marble --levels` prints greedy, stuck, gap and solution results for every
  level without stopping at the first), its solution must still score when replayed from lying flat, 45 degrees and
  upright (a physics regression: see the Nothing punishes point above), and the bot must still score it. The
  playtests replay the same solutions: each `# solution N from X Y Z` block in `tests/playtests/` must match what
  `levels.h` gives for that grip, turned half round onto the screen, and `build/host/test_marble --write-playtests` rewrites them. The recorder that made the solutions was a
  throwaway waypoint-following controller, not kept: it steered toward hand-placed waypoints round the walls and
  holes, the last one the mouth wherever it was, and kept a run that scored from all three grips.
- `save.h`: the Save (below), `seal`, `loadBlob`. Header-only.
- `render.h` / `render.cpp`: the look, on the runtime's clipped span writer (`os/canvas.h`, shared with Tilt FC); the
  tray is painted row by row from the distance to the center (rings of wood, grain, felt and chalk; the net cut into the
  rim at the goal), so any rectangle can be repainted without a cached image. Shadows are the tray's own colors at
  70%, baked, never blended. Also rails, grooves, holes, stars, the ball (sinking: smaller and darker in baked steps),
  pegs, the keeper, the bumper, coins, the red button, pennants, the how-to card and the Done page's confetti. The net is
  cut into the rim at the goal's angle, drawn at the nearest quarter degree (`Mouth::key`), so a buffer's net is named
  by that key.
- `game.h` / `game.cpp`: the App: the four pages, the launcher icon (a 32x32 sprite in the shell's indexed palette, as
  ASCII art converted at compile time), and `render()`'s buffer bookkeeping (`canvas::Frames`, os/canvas.h): each of the
  panel's two buffers (`os/app.h`) gets the whole page after a page change or when the page's `look` changed (a pressed
  sign, the hold ring's dots, the card's phase, a star picked up, a confetti frame); otherwise each mover (the ball,
  keyed by its sink time; every moving peg; a moving goal, keyed by its drawn angle; the card's ring) that changed gets its old
  and new boxes repainted, and nothing when none did. `host/test_marble.cpp` checks every such frame against a full
  repaint, over solution replays, greedy runs into holes, and moving goals. `debugCmd("level<N>")` calibrates as held
  now and plays level N; `debugPrint` also reports `card=` (0 hold, 1 the lines, 2 go), `ring=` and `elbows=`.

## Save layout

`Save` (`save.h`), 48 bytes, NVS namespace `"marblekick"` (`STORE`, never renamed once shipped), key
`s<profile id>`, written by the shell. Magic `0x4B524D4D` ("MMRK"), `version` 2 (`SAVE_VERSION`), `size`, then
`level` (uint8: levels finished in a row from the first, the index of the level to play next; `NUM_LEVELS` means all
done, and a value past this build's levels, from a newer firmware, is kept as is; either way the next visit plays
level 1), `reserved[3]` (zero), `stars[32]` (v2: the most stars picked up in one run of each level, 0-3, by level
index), `crc` last. Version 1 (16 bytes, before `stars`) still loads: its level kept, no stars (`saveMigration` in the
test). Append-only like every other game's: a new field goes right before `crc` with a version bump, and `loadBlob`
zero-fills the tail of an older, shorter blob; a blob must be exactly its version's size (`SAVE_SIZES`). A blob with a
wrong magic, size, version or crc is ignored (the kid starts from level 1); it is never half-loaded. So a firmware
downgrade after a Save change resets progress (see `save.h`): a v1 firmware ignores a v2 save.

## Known gaps (slice 1)

- Measured on the board (2026-09-27, levels driven through the serial gravity override `G`): 55 fps while the ball
  rolls, render ~2 ms, present ~16 ms (vsync); levels 1 and 2 scored. So `V_MAX` (600 px/s) moves the ball ~11 px a
  frame and stays as it is.
- How hard the levels are was judged in the sim: the recorded solutions take 3-10 s, a few coarse hand tilts solve
  levels 3, 7 and 8 in 3-7 s, and a greedy tilt never solves 3-12. Whether a 6-year-old finds them fun rather than
  frustrating is for slice 2, on the device. `build/host/test_marble_bot --seeds 1-150` prints the kid's-hands table
  (2026-12-09, with the kid's wait and 30 s: 12 84 %, 11 91 %, the rest 99-100 %; level 6 was 76-82 % until its upper
  defender slowed from 2.8 to 3.4 s).
- The QMI8658's axes were measured by hand on the board (2026-09-27, `SCREEN_FROM_CHIP` in `firmware/board.cpp`), so
  a tilt rolls the ball the way the device leans. The knobs in `tune.h` were set in the sim;
  slice 2 tunes them with the kid playing on the device.
- Left as they are on purpose after the first review, to revisit: the launcher and shell text spacing, and the night
  tint (`tint()` follows the clock, but the RGB565 page draws its own daylight colors).
- Held within about 10-20 degrees of face down (lying on your back, the device overhead), which way a tilt rolls the
  ball depends on the exact grip it was calibrated in: the rotation that lays that grip flat turns sharply there (it
  is undefined at exactly face down, where `tilt::from` falls back to half a turn about x). No fix for now.
