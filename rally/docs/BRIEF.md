# Rally for Gyro-Tron

A short, silent arcade race on the round watch (466×466 AMOLED): hold the watch upright
like a steering wheel, collect Boost and Rocket charges, jump ramps and race three rivals
for three laps. First entry opens on the ring page; later entries start at the track
cards - Desert Canyon, Industrial Ruins, Snow Track, Night Run.

**This is a port.** The original is Rally (`games/racing`, launcher name Rally, namespace
`racing`) in the [Porthole](https://github.com/dreamiurg/porthole) tree. The original
sources are kept unmodified under `reference/` for provenance.

## What travels unchanged

- **The race** (`race.c/h` ← `race.cpp/h` + `tune.h`): the whole engine verbatim - the
  normalized speeds, the lateral slide and grip, terrain caps, ramps and airtime, the
  swept gates, obstacles and their push, car contacts, the rockets and their hits, rival
  lines with wobble and courtesy, the adaptive ladder (charges, pace, refills, Pro
  hazards), lap timing with interpolated crossings - at the fixed 20 ms step, with the
  original's seeded rng.
- **The circuits** (`track.c/h` ← `track.cpp/h`): all four, sections and features
  identical, one curvature table driving both the physics and the drawing.
- **The wheel** (`rc_steer` ← `controls.h`): dead 3 degrees, full at 20, the same maths
  Starfighter's banking ported; the ring page is the shared how-to card's WHEEL pose
  (`calib.c`): held upright, the ring fills while steady, and a turn of the wheel starts
  the race - the grip the race steers by.

One sign travels with the hardware: face-up gravity reads (0, 0, +1) g here, (0, 0, −1)
on Porthole, so the tilt rotation in `calib.c` aims at the other pole.

## What the platform changed

- **The drawing** is the original's: `tools/mksheets.py` extracts the Porthole sprites
  verbatim from its art headers (`pictures.h`, `skyline0-3.h`) into the sprite sheets in
  `assets/` (four cars × three lean frames, obstacles, pickups, missile and puff, the
  roadside props, the clouds and the four skylines), and `rally.c` draws them with the
  original's theme colours, its speed arc (green-gold-orange slots, cyan past top speed),
  its outlined HUD numerals and its news banners - everything scaled from the 480-px panel
  onto the round 233×233 canvas. The place numeral sits at 12 o'clock in the Home sign's
  stead, the lap and the speed flanking it under the arc; PWR is Boost.
- **The shell**: Porthole's pause page becomes the console pause menu (swipe left: sound,
  quit race, HOW TO PLAY, the lap). The garage, the shop, the purse and the nearby-kids
  leaderboard are not ported: the watch races stock, and the records are the kid's own
  (best race and lap per track, saved). PWR is Boost; the Rocket button is tapped on
  screen.
- **The welcome wizard** fronts a first visit (no saved best, never read it), in the
  ring page's style: the quiet plate with the two pages - hold it like a wheel, turn to
  steer, grab the charges; left boosts, right fires the rocket, PWR boosts too - then
  the grip lesson's ring. A tap moves on, a swipe right steps back. The pause menu's
  HOW TO PLAY row opens it over the frozen screen; the flag is the `help1` int save
  key.
- **A race together** (the party over the radio) is not ported - the Gyro-Tron has no
  radio; the port races solo against the original's rivals.

## Testing

`python tests/run_scenarios.py` drives the toolkit's emulator: the ring page and the
race flow, the countdown and the grid, a scripted bot racing a whole three-lap race end
to end (`-D RL_AUTOPLAY`, seeded and deterministic - the regression is the race) with its
finish, the ladder step it earned, and the save contract. `-D RL_DEBUG` logs the race a
few times a second; neither define ships.
