# Marble Kick for Gyro-Tron

A wooden labyrinth toy on the round watch (466×466 AMOLED): hold the watch flat like a
tray, tilt it, and the cream marble rolls across the striped felt - past red lacquered
pegs, round wooden rails and brass goalposts, over three brass stars, into the goal cut
into the rim. Twelve levels ramp up: 1-2 teach tilting, 3-4 walls and detours (and the
first hole), 5-6 moving defenders, 7-8 the keeper and a goal that swings, 9-12 all of it
together. Nothing punishes: no timer, no lives; a hole only sends the ball back to the
start; a level is only not finished yet. Silent, like the wooden toy it ports.

**This is a port.** The original ships as `games/marble-kick` in the
[Porthole](https://github.com/dreamiurg/porthole) tree (a round 480×480 watch). The
original sources are kept unmodified under `reference/` for provenance.

## What travels unchanged

- **The physics** (`physics.c` ← `physics.cpp`): the ball, the tilt curve, the
  substep (`MK_STEP_MS`, 5 ms), the felt drag, the peg/rail/rim/knob bounces, the
  holes, the stars, the moving goal - verbatim, in the original's panel-px world.
- **The levels** (`levels.h` ← `levels.h`): all twelve, tables and recorded solutions
  identical.
- **The tilt feel** (`calib.c` ← `os/tilt.h` + `os/howto.h`, its TRAY pose): the
  steady-window neutral, the calibrate ring's calm/wobble rules, the elbows line, the
  tip-to-start move. The thresholds travel as milli-g.

One sign travels with the hardware: Porthole's face-up gravity reads (0, 0, −1) g, the
Gyro-Tron api's reads (0, 0, +1) g, so the rotation that lays the neutral flat aims at
the other pole (`mk_from` in `calib.c`).

## What the platform changed

- **The drawing** scales the original's 480-px glass onto the round 233×233 canvas
  (`MK_K`, 0.48): the tray's outer edge lands at 113 canvas px, inside the 116.5 the
  round screen shows. The level keeps its half-turn on the glass, so the goal sits at
  the bottom of the watch, clear of the crown. Everything is drawn with the canvas
  primitives (rings per row, bars per segment, a small polygon fill for the stars,
  pentagon, pennants and play arrow) - no sprite sheets, like the original, which
  computes the tray row by row.
- **Porthole's shell becomes the platform's**: the home knob stays as a bumper, and
  leaving is the console's pause menu (swipe left: sound, restart level, level info,
  the console's RESUME/HOME). Progress is `save_get`/`save_set` (`level`, `stars0..11`).
- **The calibrate page** is the how-to card's TRAY pose drawn with the canvas: the
  ring fills while the watch is held still, then the two lines and the brass
  TIP TO START pill (a tap starts too). The original's hands-and-board picture has no
  room on the watch; the words carry the pose.
- **The Done page** re-centres its twelve coins and the play button for the round
  screen; the confetti, the coins' best stars and the level coin on the play page
  (upper-left rim, where no goal ever turns) are the original's.

## The game directory

| Path | What |
|---|---|
| `marblekick.c` | the game: screens, the tray renderer, saves, the pause menu |
| `physics.c/h` | the ball: tilt curve, substeps, bounces, holes, the goal |
| `calib.c/h` | the grip: `mk_from`, the steady window, the calibrate card |
| `levels.h` | the twelve levels and their recorded solutions |
| `tune.h` | every number a playtest might retune |
| `icon.png`, `tools/make_icon.py` | the launcher icon and the script that draws it |
| `tests/run_scenarios.py`, `tests/scenarios/` | the scenario suite and its goldens |
| `reference/` | the original Porthole sources, kept as shipped |

## Testing

`python tests/run_scenarios.py` drives the toolkit's emulator: the calibrate page's
ring and flow, a tilt roll into the goal, a hole drop with its respawn, the pause
menu, the save contract, and - with `-D MK_AUTOPLAY`, the game's own test build - the
recorded solutions scoring all twelve levels against the ported physics (the
strongest check there is: every recording was made against the original's simulator,
and replays here unchanged). Telemetry builds: `-D MK_DEBUG` logs the ball a few
times a second; neither define ships.
