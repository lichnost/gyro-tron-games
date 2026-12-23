# Tilt FC: game brief

Top-down street football on the round glass: tilt steers the kid's player, a tap anywhere passes or shoots. Two a side
plus a keeper each, first to three goals or three minutes. Built for a 6-year-old who loves football; the first build
of Marble Kick taught that tilting straight at the goal must not be enough, so the opponents defend from the first
match. Design, decisions and slices: `docs/superpowers/specs/2026-09-27-tilt-fc-design.md` (slice 1 is what exists).

The shared app brief (`apps/porthole/AGENTS.md`) covers what every game shares. This file has Tilt FC's product
contract, module map and Save layout.

## Product contract

- **Tilt and tap, nothing else.** Tilt sets the controlled player's direction, never his speed (one run speed past a ~5
  degree dead zone, `DEAD_MG`). A press anywhere on the Match page is the one button: with the ball it passes to the
  teammate (outfield or keeper) nearest the aim within +-30 degrees, shoots when the goal's middle is within
  `SHOOT_RANGE` and in that cone (at the spot where the aim crosses the goal line, shown as a sun-yellow dot in the
  net), or rolls the ball on ahead; held level (inside the dead zone) with nobody that way, it passes to his teammate
  instead (`kidKick`: at a teal kickoff the roll ahead went to coral's #8). In the teaching round, on the rungs and at level 0 a tilted tap that
  would only roll the ball is a punt instead (`Kick::PUNT`): at shot speed at the goal's mouth, from anywhere, up to `PUNT_MISS` beside its middle (straight at the
  middle the keeper had every one), because
  a new player reads the roll as "it doesn't kick"; levels 1-4 keep the roll. Without the ball, the player slides for it,
  and a slide that wins nothing costs half a second. The aim is the tilt, or where the player faces inside the dead
  zone; the aim spot and the pass marker show only while he can kick (Kickoff, Match). The kid always steers one teal
  outfield player: the one with the ball, the one a teal pass is heading to (he runs to meet it by himself), or else the
  one nearer the ball.
- **Neutral is how the kid holds it.** Every match starts on the how-to card (`os/howto.h`, pose `TRAY`): its ring
  fills while the board is held still and stores that grip as level (a jolt pauses it). Until the kid finishes a first
  match (and again after two weeks away, and on every open in demo mode) the card then says "Tip to run. / Tap
  anywhere: kick." and a tip starts the match; afterwards a full ring starts it.
- **A game, not a demo.** Coral press the carrier and stand in the passing lane; touching the ball someone carries
  knocks it loose (nobody falls, no fouls). Keepers cover the shot with a new random reaction every kick. Greedy play
  (straight at the goal, shoot in range) scores well under half what passing and aiming do and does not win reliably;
  `host/test_tiltfc.cpp` plays thirty seeded matches per way of playing per level and holds those bounds.
- **Nothing punishes.** Losing just shows the score; a loss by two or more makes the next match easier, a win harder
  (`settle`, `save.h`: rung 1, rung 2, levels 0-4, `tune.h`); the result goes into the save the moment the match is decided (the third goal or the whistle),
  so leaving while GOAL! shows keeps it, and a leave hold that completes on the very frame of the deciding goal or
  the whistle plays that frame first. At every kickoff the side not on the ball waits outside the centre circle until
  the ball leaves the spot (3 s at most, `Match::kickoffOn`): a kid still finding his grip is not robbed. A dead ball
  (nobody has moved it more than `STILL_PX` for `DEAD_BALL_MS`, 3 s; a carrier tilting into a wall pins it in a corner
  where coral cannot reach it) is whistled: the kid's player takes it at the nearest spot within `DROP_X`/`DROP_Y`
  (out of shooting range: a restart, not a chance), coral waiting as at a kickoff (`Match::spot`). At the whistle
  a teal attack plays on (up to 10 s). A keeper holding the ball gets room to throw it, and throws only up the court.
- **The first match teaches, and cannot be lost before it is understood.** A match started while the card teaches
  (`AppEnter::teach` due, no teach, every match in demo mode; `Game::teaching`, `Match::teach`) is the teaching round,
  `tune.h`'s `TEACH_*`; every other match plays by the save's step. For its first 45 s of play nothing goes into the kid's goal
  (coral's carrier dribbles and passes, a ball over the line is the kid's keeper's); after it coral shoot only from the
  last third, slower than at level 0 (`TEACH_CORAL`). Own goals do not exist: the keeper has the ball. The
  kid's first shot on target scores, from anywhere in coral's half: any aim that meets the goal's mouth shoots, to the
  side the keeper is not on, and nobody touches it (`giftShot`, `Match::gift`). A tip within 30 degrees of straight up
  the court with the ball leads to the goal's mouth, coral's two standing aside, and until the first goal the kid's
  player slows in front of it, time to tap. The result moves no level (a win still counts in `wins`), and after a loss
  Full time says TAP TO KICK. Telemetry sends `teach` = 1.
- **Two rungs lead from the teaching round to level 0.** A kid with no save plays rung 1 after it, then moves by results
  like on any level, down to rung 1 at most, never back into the teaching round; a kid whose save has a level stays there
  until losses bring him down. On a rung (`Match::rung`, `RUNG_CORAL`) coral's keeper is slow across the goal and late to
  a shot, coral run and turn a little slower, and own goals do not count (the keeper has the ball); everything else is
  an ordinary match. Own goals, and OOPS! / OTHER WAY, start at level 0. Telemetry sends rung 1 and 2 as `level` -2
  and -1.
- **Nothing is skipped by mashing.** Kickoff, Match and Goal are one court: no fresh-page pause between them, so the
  first tap of a match plays. The 3-2-1 takes 0.8 s a digit. The Goal page ignores taps and moves on after 2 s. Full
  time moves on only by the go sign, and only by a press that begins once the result has shown for 1.5 s
  (`FT_READY_MS`; the sign stays unlit, bare concrete, until then, and a press that went down on it unlit never
  counts). Stepping onto the court or off it, touches wait out the fresh-page pause.
- **Leaving:** the shell's orange home sign at 12 o'clock (`ui::sign565`). In a match (Kickoff, Match, Goal pages) it takes a 0.6 s hold
  (`ui::Hold`: a white ring fills around it; a brush of the glass does nothing). The hold counts from when the finger
  is on the sign: one that drifts off and back starts over, one that went down on the court never counts, and a hold
  carries on from one of those pages to the next. On the card and Full time pages the sign takes a tap or a long
  press let go on it.
- **Its own look** (root rule 7): a sunny street court from above, blue-grey asphalt with chalk lines in a concrete
  curb, sandstone paving, goals with a diamond net in the colour of the team that scores there (teal's the top one,
  coral's the bottom, all match long: no words say which way to go), a light teal kit (the kid's team, #10 and #9, dark numbers)
  against coral, the two sides at least 15 L* apart in grayscale and both well off the asphalt, a low sun
  throwing long shadows to the lower right, sun-yellow for everything the kid acts on. Rubik Mono One for the few words
  and digits. Colors live in `render.cpp` only.
- **No sound** in slice 1 (`soundOn()` is always false).

Pages (screen names are prefixed `fc_`):

| Page | Shows | Goes to |
| --- | --- | --- |
| Calibrate (`fc_calibrate`) | the how-to card over the court: hands holding the board flat and a ring that fills while it is still, then the two lines and "Tip to start" | Kickoff (the tip, or the full ring once taught: neutral stored) |
| Kickoff (`fc_kickoff`) | everyone in place, a 3-2-1 on a street-name plate over the kid's own goal, and at every kickoff three chevrons in the kid's teal pointing at the top goal, a place further each digit: from the centre circle; when coral has the ball, one more each digit above the circle, clear of the player on the spot and the keeper (`paint::chevrons`) | Match (2.4 s) |
| Match (`fc_match`) | the court, the scoreboard (coral above, teal below, the clock dial between) | Goal (a goal), Full time (the whistle) |
| Goal (`fc_goal`) | whose goal it was, the ball in the net and the scoreboard digit that changed blinking (`BLINK_MS`): the kid's goal (or coral's own goal) GOAL! on a teal plate; coral's by its own play THEY / SCORED on a coral plate, small, no cheer; an own goal by the kid's side (in off its last touch, `Match::ownGoal`) OOPS! / OTHER WAY on the street-name plate under a chalk arrow up the court. `dbg goalteal`, `goalcoral` and `goalown` open each | Kickoff, the side that conceded on the ball (2 s); Full time at three goals or after the whistle |
| Full time (`fc_fulltime`) | the court cleared: a cup for a win, the score on the two teams' tiles, the go sign (unlit for 1.5 s), TAP TO KICK over it after a lost teaching round | Calibrate (the go sign, once lit) |

## Module map

Everything is in `namespace fc` (Pets Club owns the global `Game`).

- `tune.h`: every feel and difficulty knob: dead zone, speeds, shot and pass speeds, ranges, the cone, slides, the
  per-level coral speed and turning, keeper speed and reaction, the match length. Retune here after playing on the
  device, then `make test` (the challenge bounds).
- `match.h` / `match.cpp`: the rules, no drawing: a fixed `STEP_MS` step and a seeded random source, so the host test
  plays whole matches. The kid's player (`pickControl`, `steerKid`, `kidTap`), everyone else (`think`: keepers, a
  carrier, off-ball spots), the world (`move`, `room`, `roll`, `pickUp`, `tackle`, `whistle`). `aim()` is the one rule
  for what a tap does (the render shows it). Positions are panel px from the middle of the court (`paint::COURT_Y`), +y down.
- `save.h`: the Save (below), `seal`, `loadBlob`. Header-only.
- `render.h` / `render.cpp`: the look, on the runtime's clipped span writer (`os/canvas.h`, which sets `font::clip` for
  text), so any rectangle can be repainted alone; the court is painted row by row from match.h's geometry, centred
  `COURT_Y` (30 px) below the glass's middle so the home sign at 12 o'clock never covers the top goal, and shadows
  are the ground in shade (baked, 62%). Big words sit on a street-name plate (white rim, dark blue face, sun-yellow
  letters, 6.5:1) so they read over any player, a closing "!" set up close (the font is monospace). Also the strings
  the game draws (`NUMBERS`, `GOAL_WORD`), checked against the font.
- `game.h` / `game.cpp`: the App: the five pages, the launcher icon (a 32x32 sprite in the shell's indexed palette), and
  `render()`'s buffer bookkeeping (`canvas::Frames`, os/canvas.h, shared with Marble Kick): each of the panel's two
  buffers gets the whole page after a page change or a change of `look` (score, countdown, a pressed sign, the hold),
  otherwise each mover (six players keyed by facing, control and pass target; the ball; the aim dot; the clock dial; the
  the card's ring) that changed gets its old and new boxes repainted. `debugCmd`: `kickoff` (calibrate as held now and
  start a match, seeded by its number alone as the playtests recorded it; a kid's match also mixes in when the game
  opened), `score<T>-<C>`, `clock<S>` (seconds left; negative: that far into the extra time); `debugPrint` reports `wins
  level rung teal coral clock control owner x y bx by teach neutralX/Y/Z card ring elbows`.
- `fonts/`: Rubik Mono One (`RubikMonoOne-Regular.ttf`, from github.com/google/fonts `ofl/rubikmonoone`) and its
  `OFL.txt`. `generated/fonts.h`: 18, 26, 36 and 64 px, converted by `tools/fontconv.py --game tiltfc`
  (commands in its docstring), bitmaps only for `GLYPHS` (" !0123456789AGLO").
- `host/test_tiltfc.cpp`: the rules (dead zone from three grips, the pass cone, control switching, goals, kickoff,
  tackles and slides, keeper room, the teaching round and the rungs (their rules, scripted first-timers, which matches teach, twelve matches in a row), the whistle, the kickoff wait, a tap held level), the challenge (each level no easier
  than the last within seed noise, the top level harder than the first), the save, the full-time save and level, the
  result saved once the moment the match is decided (a leave on that very frame included), the court's pages without a
  fresh-page pause and the leave hold, the way to go (`wayToGo`: the chevrons at every kickoff, clear of coral's taker, each goal its
  attackers' colour), taps that cannot skip the Goal or Full time page (a press begun on the unlit go
  sign included), the strings, every incrementally drawn frame equal to a full repaint (Full time included, tilting),
  and the playtests' `# match from X Y Z` blocks (the passing bot's recorded moves to a goal) in step with the rules:
  `build/host/test_tiltfc --write-playtests` rewrites them after a rules or tuning change.
- Playtests: `tests/playtests/60_tiltfc_calibrate.txt` (calibrate, jolt, leaving), `61_tiltfc_goal.txt` (a recorded
  goal, coral's kickoff), `62_tiltfc_fulltime.txt` (a win to Full time from a leaned grip, the whistle, the saved
  level), `63_tiltfc_monkey.txt` (chaos under ASan), `64_tiltfc_kid_taps.txt` (a 6-year-old's taps: through the
  3-2-1, the first tap of the match held level, drifting on and off the leave sign, mashing Full time, a hold from the
  3-2-1 into the match), `65_tiltfc_teaching.txt` (a first match from the card: the tip that leads to the goal, the
  first shot in, a loss's TAP TO KICK, then an ordinary match).

## Save layout

`Save` (`save.h`), 16 bytes, NVS namespace `"tiltfc"` (`STORE`, never renamed once shipped), key `s<profile id>`.
Magic `0x43464C54` ("TLFC"), `version` 1 (`SAVE_VERSION`), `size`, then `wins` (uint16: matches won), `level`
(uint8: the next match's difficulty, 0-4), `rung` (uint8: 1 or 2, the next match is on that step below level 0 and
`level` is 0; 0: none), `crc` last. `rung` was a zero `reserved` byte until 0.48.22: older firmware takes any value there
and drops it, so it needed no new version, an older save loads as "none", and a downgrade keeps wins and level. Append-only: a new field goes right before
`crc` with a version bump, and `loadBlob` zero-fills the tail of an older, shorter blob; a blob must be exactly its
version's size (`SAVE_SIZES`). A blob with a wrong magic, size, version or crc is ignored (rung 1, no wins); it is
never half-loaded. So a firmware downgrade after a Save change resets progress: an older firmware ignores a newer
version's save, and the kid starts again with no wins.

## Known gaps (slice 1)

- Not played on the board yet. The frame rate is estimated, not measured: on the host a full repaint costs about half
  of Marble Kick's and a playing frame about a quarter (Marble Kick runs at 55 fps on the board). Slice 3 measures it
  (`devctl.py metrics`) and tunes `DEAD_MG`, the speeds and the cone with the kid.
- The balance was set against bots in the host test, not a 6-year-old. At level 0 a greedy kid (straight at the goal,
  shooting at its middle) scores about once in six matches (wins 2 of 30) and concedes less than one a match,
  while one who aims for a corner or passes wins every time; whether that is gentle enough is for the first real
  playtest. Level 4 is on a knife edge in the bots' eyes (a few px/s of coral's speed or turning swings the passing
  bot between about 9 and 23 wins of 30; the shorter court that cleared the home sign took coral's turning there from
  725 to 680 and, with the corner whistle, its speed from 114 to 113, keeping 19 wins and the idle kid's first goal
  against after about 30 s): retune it in small steps.
- The first steps against `host/test_tiltfc.cpp`'s scripted first-timers, thirty seeds each: goals for-against a match,
  then matches scored in, won / drew (`firstSteps` holds the bounds). Still never moves; Random tilts and taps at random;
  Chaser runs at the ball, goes straight at the goal and shoots, looking four times a second; Forward holds a forward
  tip, taps once a second. In the teaching round nobody concedes in the first 45 s; own goals start at level 0. "Before" is level 0 up to
  0.48.21, which came right after the teaching round.

  | First-timer | Teaching round | Rung 1 | Rung 2 | Level 0 | Before |
  | --- | --- | --- | --- | --- | --- |
  | Still | 0.00-0.00, 0, 0 / 30 | 0.00-0.27, 0, 0 / 23 | 0.00-0.23, 0, 0 / 25 | 0.00-0.13, 0, 0 / 26 | 0.00-0.20, 0, 0 / 24 |
  | Random | 0.80-1.03, 24, 10 / 9 | 0.87-1.53, 15, 9 / 5 | 0.57-2.27, 12, 1 / 8 | 0.03-2.50, 1, 0 / 3 | 0.03-3.00, 1, 0 / 0 |
  | Chaser | 1.17-0.57, 30, 17 / 10 | 0.80-1.07, 18, 9 / 10 | 0.87-1.87, 17, 5 / 7 | 0.03-1.30, 1, 0 / 7 | 0.00-2.53, 0, 0 / 0 |
  | Forward | 1.00-1.60, 30, 3 / 10 | 1.13-2.00, 21, 5 / 5 | 0.80-2.80, 14, 4 / 1 | 0.20-2.40, 5, 2 / 1 | 0.30-2.63, 7, 1 / 2 |

  Level 0 changed by coral's shot error alone (21 to 37 px), so the step onto it is no bigger than the one between the
  rungs. Over twelve matches in a row (thirty times) Chaser always wins or draws at least four, but in 11 of the 30 he
  loses more than three running at some point (six at most): stepping down cannot rule out bad luck. Coral's shot speed
  is the steep knob: in the teaching round at 240 px/s the kid's keeper stops nearly everything, at 275 Chaser draws or wins only 18
  of 30. Bots, not hands: how it feels to a first-timer on the board is not checked.
- No keeper dive or save moment, no possession cap beyond coral's 6 s, no kits or real teams (slices 2 and 4).
