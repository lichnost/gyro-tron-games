# Tilt FC for Gyro-Tron

Top-down street football on the round watch (466×466 AMOLED): tilt steers the kid's
player (direction only, never speed); a tap anywhere passes or shoots with the ball and
slides for it without. Two a side plus keepers, first to three or three minutes.
Nothing punishes: a lost match just shows the score, and the next one is gentler.

**This is a port.** The original ships as `games/tilt-fc` in the
[Porthole](https://github.com/dreamiurg/porthole) tree. The original sources are kept
unmodified under `reference/` for provenance.

## What travels unchanged

- **The rules** (`match.c/h` ← `match.cpp/h` + `tune.h`): the whole engine verbatim -
  control picking, the AI pair and keepers, passes with lead, the shot cone, slides and
  tackles, kickoffs with the circle wait, dead balls, the whistle's extra time, the
  teaching round and the difficulty rungs - in the original's panel-px world, with its
  seeded rng, at its fixed 10 ms step.
- **The tilt feel** (`calib.c` ← the shared how-to card's TRAY pose): the same port
  Marble Kick uses; the tilt threshold (DEAD_MG, direction only) is the original's.
- **The difficulty ladder** (`settle` in the port of `save.h`): rungs 1-2, then levels
  0-4, moved by wins and losses-by-two.

One sign travels with the hardware: face-up gravity reads (0, 0, +1) g here, (0, 0, −1)
on Porthole, so the tilt rotation in `calib.c` aims at the other pole.

## What the platform changed

- **The drawing** scales the 480-px glass onto the round 233×233 canvas (`FC_K`, 0.48)
  and is the original's `render.cpp`, ported element for element: the sunny street
  court computed row by row (sandstone in a running bond, the curb, the chalk, the
  diamond nets in the two teams' colours), the low sun's long shadows, the players from
  above with keeper gloves and the sun-yellow ring on the kid, the scoreboard tiles and
  the chalk clock. The original's Rubik Mono One ships as generated glyph bitmaps
  (`fonts.h`, made by `tools/make_fonts.py` from `fonts/RubikMonoOne-Regular.ttf`,
  OFL) at the canvas's scale, blended over what is under them like the original's
  os/font.cpp - shirt numbers, the scoreboard, the street-name plates under GOAL! /
  THEY SCORED / OOPS! and the kickoff's count, the TAP TO KICK hint strip, the Full
  time tiles and the how-to card's words.
- **The shell**: Porthole's leave sign becomes the console pause menu (swipe left:
  sound, new match, HOW TO PLAY, the score). The Full time page's diamond go sign
  stays, its shadow with it, as do the chalk chevrons and the own goal's chalk arrow.
- **The welcome wizard** fronts a first visit (never finished a match, never read it):
  two pages in the how-to card's language over the shaded court - tilt steers, a tap
  passes or shoots; the slide and first-to-three - then the card's grip lesson. A tap
  moves on, a swipe right steps back; the pause menu's HOW TO PLAY row opens it over
  the frozen screen and returns where it came from. The flag is the `help1` int save
  key.
- **The seed** of a match is the time the game opened plus the match number (the
  original used the same), so the emulator replays matches deterministically.

## Testing

`python tests/run_scenarios.py` drives the toolkit's emulator: the calibrate → kickoff
→ match flow, a run and a kick, the pause menu, a scripted bot playing a whole match
end to end (`-D FC_AUTOPLAY`, seeded and deterministic - the regression is the match
itself) and the save contract. `-D FC_DEBUG` logs the match a few times a second;
neither define ships.
