# TILTMAN

Tilt to steer the man around a round maze, eating dots while three ghosts hunt
him. The classic rules, scaled to a watch: power pellets turn the ghosts blue
and edible for a few seconds, three lives, and the levels tighten the screws -
the third ghost joins, hunters speed up, scatter shrinks, the fright shortens.

## Controls

Motion words are those of the [motion glossary](../../plugins/gyro-tron-dev/skills/gyrotron-design/references/motion-glossary.md).

- **Control: lean.** Gravity is the joystick: lean past a dead zone and the stronger of the
  two axes names the direction. No level is captured - the real floor is the reference. The
  turn happens at the next crossing, like the arcade
- **PWR** or **swipe left** pauses · **BOOT** home

## The maze

The board is a 15x15 grid of 14px tiles, centred on the canvas; the round screen
cuts the diagonal corners (only void corner cells land in the cut). Every level's
maze is generated fresh: recursive backtracking carves a perfect maze per
quadrant, dead ends open into loops, and only a board that passes the quality
rules is kept - the rest are redrawn. Each level draws a fresh maze from its own
seed, which rides along in the sleep snapshot.

The man and the ghosts are drawn per pixel rather than from a sprite sheet: at
this size the shapes are a circle with a wedge cut and a dome with a scalloped
skirt, which a few lines of maths draw more cleanly than a diffusion model can -
and the mouth and skirt then animate for free.

---

Part of **Gyro-Tron** — [the console](../../README.md) ·
Pack: `python tools/mktat.py games/tiltman` ·
Game API: [docs/reference/GAME_API.md](../../docs/reference/GAME_API.md)
