# Tangle for Gyro-Tron

Up to four light trails on a round arena, each steered by tilting the watch. A trail that
runs into any line or the wall is out. A round pays a point for each trail you outlast
(the last one left gets 3), and the first to 10 alone takes the match, so a player who
never wins a round still sees the score move. Solo against three bots.

**This is a port.** The original is Tangle (`games/tangle`, store `tangle`) in the
[Porthole](https://github.com/dreamiurg/porthole) tree. The original sources are kept
unmodified under `reference/` for provenance.

## What travels unchanged

- **The rules** (`rules.c` ← `rules.cpp` + `tune.h`): the whole engine verbatim - the
  ink grid, the swept cells and the diagonal corner rule, self-grace, the seeded bots'
  seven-way look with their skill and wobble, the hops, the holes in every trail, the
  closing wall, the point economy - at the fixed 20 ms step, deterministic from a seed.
- **The look**: the original's Phosphor - neon vector lines on black, each a core and two
  flat glow bands written only where brighter (the port keeps the rule with a brightness
  table over its own palette), the faint grid, the closing wall, the crash bursts. The
  holes are the ink the trail never laid, exactly as there.
- **The steering** (in `tangle.c`, ← `os/steer.h` + `controls.h`): rate control - the
  tilt in degrees from how the board was held at the round's start sets the turn rate,
  through the dead zone (2.5°) and the expo curve (full at 22°); a wheel grip turns about
  the glass, a hand grip points the trail the way the board is tipped; the One Euro
  filter, the spike median, the creeping straight-ahead, the mid-round grip change.

One sign travels with the hardware: face-up gravity reads (0, 0, +1) g here, (0, 0, −1)
on Porthole, so the tilt rotation and every "face up" default aim the other way.

## What the platform changed

- **The drawing** scales the 480-px glass onto the round 233x233 canvas and is the
  original's `render.cpp`, ported element for element: the trails as a layer painted
  incrementally (the holes are the ink the trail never laid) composed each frame under
  the closing wall, the heads, the crash bursts and the words; the faint polar grid;
  the YOU label and the hop ring; the original's 4x6 stroke font draws every line - the
  title's TANGLE, the count's plate, the hints, the score row, the round card and the
  Win page's lime AGAIN button. The title page is back: a visit that has finished the
  card opens on it, PLAY starts the match; a first visit teaches instead.
- **The shell**: the first visit opens on the welcome wizard - two pages in the how-to
  card's language over the shaded arena (tilt steers, crossing means out; outlast the
  three bots, a tap hops once, ten wins) - and then on the how-to card's WHEEL pose
  (calib.c - the port Marble Kick and Rally share) over the round about to start; its
  settled neutral is the count's hold, and finishing it marks the game taught. Swipe
  left opens the console pause menu (sound, new match, HOW TO PLAY, the score - the
  wizard row opens the pages over the frozen screen). Porthole's exit sign, Together
  (the party over the radio) and the Lab (the tuning playground) are not ported - the
  watch plays solo against the bots. The wizard's flag is the `help1` int save key.
- A tap or PWR hops; while out, a tap skips the bots' finishing at speed, as there.

## Testing

`python tests/run_scenarios.py` drives the toolkit's emulator: the card's ring and the
count's hold, a steered round with a hop, the round-over plate and the point economy,
a scripted bot playing a whole match to the Win page (`-D TG_AUTOPLAY`, seeded and
deterministic - the regression is the match), and the pause menu. `-D TG_DEBUG` logs the
round a few times a second; neither define ships.
