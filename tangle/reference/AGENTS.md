# Tangle: agent brief

Up to four light trails on a round arena, each steered by tilting the board. A trail that runs
into any line or the wall is out. A round pays a point for each trail you outlast (the last one left gets 3), and the
first to 10 alone takes the match, so a player who never wins a round still sees the score move.
Solo against three bots, or two to four boards nearby in one match (Together, below). Namespace (store) `tangle`, game id 15.
On every profile's launcher, like every game; a grown-up can switch it off in Settings > Games.

Look: Phosphor, neon vector lines on black (`render.*`). It is the flat vector exception in `docs/pixel-art.md`: no
pixel grid, no sprites, no bitmap font. Each line is a core and two flat glow bands written only where brighter
(no runtime blending); text is a stroke font on a 4x6 grid drawn with the same pens.

## Player contract

- The how-to card (`tangle_card`, `os/howto.h`): while a kid is being taught (`AppEnter::teach`: until a profile
  finishes its first match, again after two weeks away, every open in demo mode) Tangle opens straight into a solo
  match whose first round starts from the card instead of the count (the title waits until after). Held like a wheel
  (pose `WHEEL`), the ring fills while the board is still, then "Turn to turn." / "Tap to hop." and "Turn to start";
  the turn starts the round at once from the grip the ring settled on (`Stick::settleOn`, through `nearLevel` like the
  count's). With touch steering kept from the Lab the card is a finger's (`TAP`: "Drag to steer.", a tap starts). The
  first match played to its end (`win()`) is `teach->done()`. Drawn in Phosphor: stroke capitals, a dim lime ring and
  pill. Together never shows it. `host/test_tangle.cpp` `howtoCard`.
- The way out is the shell's orange sign at 12 o'clock (`ui::sign565`) on every page: the house (a tap off a round, a
  hold in one) leaves the game; on the lobby and the Lab's knobs it is the back arrow, to the title.
- Title: four bots play a round behind the name; PLAY starts a match. PLAY sits a little higher, and under it sit
  TOGETHER, which opens the lobby (Together, below), and LAB, which opens the Lab (below); never gated. A build with no
  radio (the browser) has no TOGETHER.
  With touch steering kept from the Lab, the title and the count say "DRAG A FINGER" and "THE WAY TO GO".
- Count (1.5 s, `COUNT_MS`): "hold it like you play, then keep still", a ring, and an arrow on your head for the way
  you will go (players start on the diagonals, clear of the score row and the home sign), and "YOU" in your trail's
  colour beside your head (above it in the lower half, below in the upper), there through the count and the round's
  first 1.5 s, together too, each board its own (playtest: a young player could not tell which trail was theirs). Straight ahead for the round
  is the hold of the count's last half second, still held at GO, if it is within 18 degrees of level on the steering
  axis (`controls::Stick`, `nearLevel`): a crooked hold is taken as it is; a board tilted further at GO is steering, so
  level is straight ahead. A board never held still starts at 3 s from where it is. A grip changed mid-round and held
  there (a wheel laid flat) becomes the new straight ahead. A still hold within 4 degrees of straight ahead is
  followed over 6 s (`FOLLOW_DEG`, `FOLLOW_SEC`), so a hand held still never turns the trail by itself.
- Play: tilt steers (rate control: the tilt sets how fast the trail turns), a tap anywhere but the home sign is the
  round's one hop (500 ms over any line, no trail). Your head's ring is white while the hop is yours and grey once it is
  used; a tap then says "HOP USED". "TAP TO HOP" shows for the first 6 s of a match's first round.
  The wall starts closing at 15 s ("WALL IN N") and stops at 70 px at 35 s, so no round stalls. Once you are out the
  bots finish three times faster, and a tap plays the rest at twelve times ("OUT   TAP TO SKIP"). The home sign needs a hold here (a hand on the case may brush it; a tap says
  "HOLD TO LEAVE"), and it lies under the trails, so nothing on the arena is hidden by it.
- The hints and the score row lie under the heads, in a dim grey every trail's core outshines, so a line is never
  hidden by words. Once you are out the hint ("OUT ...") is bright instead: no line of yours is left to hide, and a
  young player missed the dim one.
- Over (2.6 s: the crash alone for 0.6 s, then a card with "+N FOR YOU" and "FIRST TO 10", "TIED ON TOP" once a tie at 10 or more plays on, or "PINK HAS 10" on the round that ends the match), then the
  next round; Win: every player's points, tap to play again (together, the party's: Together, below).
- Grips: held upright or in the wheel puck (os/steer.h's WHEEL), turning the board about the glass steers like a car,
  right of the nose; held in the hands or lying flatter, the trail turns toward the way the board is tipped, on the
  screen (`controls::pointTo`), as a marble would roll. Why each number:
  `docs/tangle/steering.md`.
- Nothing saved (the device's `nvs` partition is nearly full and `nvs2` is not yet board-checked), no sound, no stars.
  Telemetry: one `round_finished` per match (won/lost, seconds, your points, `rounds` played; together adds
  `together` 1 and `boards`, the boards in the party, and is not a warm-up's cue), and one `tangle_round` per round
  played, solo, together and in the Lab (`docs/telemetry-events.md`: the control, grip and knobs, time alive, what put
  you out, holes tried and passed, full-steer share, reversals, frame rate).
- Holes, counted for telemetry, the trace and the Lab: a hole is the line between the two trail ends round it; it is
  tried when your head comes within 20 px of that line (`HOLE_NEAR`) and passed when it then crosses it through the
  hole. Each approach counts once; your own hole just left counts only once you have been away from it.

## The Lab

For tuning the tilt on a board with the player watching (a grown-up found Tangle almost unplayable by tilt on a real
board): live knobs, a practice arena that asks for a hole every two seconds, touch steering to compare, and a record of
every round (`tangle_round`, and the serial trace below). On every profile's title and in demo mode (a product rule:
no feature is gated by a profile's age). `debugCmd` `lab` opens it.

- Knobs (`tangle_lab`, `lab.h`): three pages of three, each a minus and a plus round its name and value with its unit
  (pressed acts at once; held, repeats every 110 ms after 450 ms), the page's arrows at the sides. Page 1: CONTROL
  (BY GRIP, the game's way; TILT POINT, always the hand's tip toward a way on the screen; TILT WHEEL, always the
  wheel's roll; TILT SPEED; TILT ROLL; TOUCH), SPEED 30-80 px/s, HOLE LENGTH 12-60 px (the hole's time is its length over the speed). Page 2:
  TURN AT FULL 1.5-4 rad/s, FULL TILT 10-35 degrees, DEAD ZONE 0-6 degrees. Page 3: EXPO 0-0.7, SMOOTHING (the One Euro
  filter's still cutoff) 0.5-6 Hz, BOTS (none or three, the practice's). Defaults are `tune.h`'s.
- PLAY: practice. USE THESE: the knobs become this board's for every profile's solo rounds (a card says "KEPT FOR SOLO
  ROUNDS ON THIS BOARD UNTIL RESET OR A RESTART"; the button reads IN USE while the knobs are the board's). RAM only: a
  reboot forgets it. RESET takes
  a hold (`ui::HOLD_MS`, a fill along its foot; a tap makes it say HOLD), so a slip wipes nothing: the defaults, in
  the knobs and for the board. The sign's arrow: the title.
- Practice (`tangle_lab_count`, `tangle_lab_play`; `rules.h` `practice()`): the arena crossed by four chords each way,
  100 px apart, with a hole of the set length midway between every two crossings (24 holes; at 50 px/s a head going
  on meets one every 2 s), drawn and colliding like trails, in a violet no player has. No bots unless BOTS is on; the
  wall never closes; no scores. "HOLES n/m" (passed of tried) at the bottom, KNOBS under it back to the knobs, by a
  hold like the home sign's (a tap makes it say HOLD). A crash starts the next practice round after 0.9 s, straight
  into play with the same straight ahead; one still going starts over at 600 s (`LAB_ROUND_MAX_MS`), before the
  trail's 10 ms ticks (16 bits) wrap.
- Touch control (the Lab, and solo rounds once kept): a stick under the finger. A drag from where the
  finger went down is read as a tip of the board (`tune.h` `TOUCH_PX_PER_DEG`, 0.5 logical px a degree, so FULL TILT's
  22 degrees is an 11 px drag) and the trail turns toward the way dragged, on the screen, as TILT POINT does
  (`controls::pointTo`); held there it settles on that way, lifted it goes straight. No hop (board playtest: halves
  that turned and a middle band that hopped were not how a finger thinks). The home sign and KNOBS steer nothing. The
  count goes at 1.5 s, the tilt never waited for. A finger held through GO steers at once. In the tilt controls a tap
  anywhere is the hop.
- TILT SPEED and TILT ROLL, the Lab's trials (board playtest: "the tilt should set the speed, as a marble's"): TILT
  SPEED turns as TILT POINT and the tip's size sets the speed too, `CRAWL` (12 px/s) held level up to SPEED at FULL
  TILT. TILT ROLL is a marble (`controls::roll`): the tip pushes it `ROLL_ACC` (120 px/s^2) at full tilt, friction
  slows it so full tilt rolls at SPEED, its heading is where it rolls, and the trail never goes under `CRAWL`; tipped
  back it slows, turns round and runs into its own line. Both set your head's own speed (`Player::vel`); a hole keeps
  its length (its time runs at that speed). Bots and every round together keep the round's speed.
- Rounds carry their pace (`Round::speed`, `turn`, `gapMs`, from `Pace`), so the bots and the rules use the same. Solo
  rounds run at the board's choice, the Lab at its knobs; the title's bots and every round together run at the defaults
  on every board, so every board's rules agree. A knob's change takes effect at the next step.
- Serial trace (`os/trace.h`, serial `V` on the board, `dbg trace` in the sim to stderr): while on, every frame of play
  prints `TT t=<ms> dt=<frame ms> a=<raw mg x,y,z> f=<filtered mg> s=<steer x1000> h=<heading mrad> x=<px> y=<px>
  ev=<events>`, the events joined by `|` (`-` none): `start:<control>:<grip>:<knobs>:lab<0|1>:bots<n>`, `tried`,
  `passed`, `crash:<own|other|wall>`, `end:<own|other|wall|alive>`. `tools/tangle_trace.py record PORT OUT.txt` keeps
  them and prints each round as it ends; `draw OUT.txt DIR` writes a picture a round (the path on the arena coloured by
  the steer, holes and the crash marked; steer and tilt in time). Off by default, never in telemetry.

## Together

Always on where the build has a radio (`lan::radio()` non-null at enter; demo mode never); with none, Tangle is the
solo game and never touches the radio. Code: `together.*` (the payload), `game_together.cpp` (the Game's side).

- Lobby (`tangle_lobby`): TOGETHER starts the radio (once a visit) and opens `os/party.h`'s lobby for game id
  `together::GAME`. It lists "YOU" and the boards on Tangle's lobby (their profile names, lime once in), then the
  gather's seconds. The board taps in by itself after `LOOK_MS` (1 s): a board whose radio just started must hear the
  others unlocked first, or a party of four, which locks at once, would be one it never saw gathering and would not take
  (found by `test_tangle_together`). The sign's arrow leaves for the title (the party hears it went, locked or not).
- Seats: party slot i plays seat i (colour COLS[i]); `you_` is the slot. Seats past the party, and a board gone, are
  bots the host runs (a gone board's seat from the next round).
- Who is authoritative: each board moves and collides only its own trail (its tilt, its hop); the host also runs the
  bots. Every other trail is a puppet (`Player::remote`: `step()` leaves it alone): `place()` marks the grid all the way
  from its last point, so a gap of lost frames is a straight line, and `putOut()` takes it out when its board says so
  (with the crash). A head that runs into a puppet's line goes out on its own board, which then says so.
- What is sent (`together::Wire`, 164 bytes, `party::PAYLOAD` 180; magic `TNG1`, version 2 (2 added the stage `Again`), `valid()` registered with
  `setCheck`, every field held by `held()`): seq, stage, the host's round id and seed, the bots' seats, the host's
  scores, and up to three tracks this board moves: seat, alive/hopped/air, when it went out (its own round clock), the
  index of its newest point and its last `TAIL` (10) points as int16 x*8 (pen in the low bit) and y*8. Sent every 50 ms,
  so each point goes about four times. Nothing else about the player (root `AGENTS.md` rule 4).
- Rounds: the host starts each (`hostRound`: a new id and seed); a guest starts it on hearing the id (`followHost`), so
  every board has the same starts. Together the count is always `COUNT_MS`, held still or not, so the trails start
  together. A board's Over comes when its own view has one or none left; its "+N FOR YOU" is its own count, the score
  row the host's (`endRound` scores only on the host). The host moves on after `OVER_MS` and ends the match at
  `WIN_POINTS` alone; every board follows it to the Win page, whose scores are the host's.
- Again keeps the party (as Rally's): the host's AGAIN starts the next match for every board still in it (all go to the
  count together, scores from 0); a guest's AGAIN marks the button and sends the stage `Again`, and its Win page says
  "WAITING FOR <HOST>" while the others' say "<NAME> WANTS AGAIN". The host gone on the Win page, the next host's AGAIN
  starts it (one tapped while waiting starts it at once). Home leaves the party, as anywhere.
- Names: each seat's player's profile name beside its colour (`paint::label`): the Win rows (YOU for yours, bots their
  colour word), the Over card ("BRISA TAKES IT", "BRISA HAS 10", shrunk to fit), and the first three letters under
  each score in the score row. A name with any letter the stroke font has no glyph for (Ukrainian, a symbol) is its
  colour word; lowercase is drawn as capitals.
- Left: a member gone (quit or dropped) makes every board left say "<NAME> LEFT  A BOT PLAYS" for `LEFT_MS` (3 s),
  dim, under the trails above the centre (on the Win page in the line under AGAIN).
- Shared time: no fast-forward or skip while together; out, a board watches ("OUT" without "TAP TO SKIP").
- Drops: a member gone (`party::Member::gone`) is out at once on every board, and its seat is a bot from the next round.
  A puppet nobody has spoken of for `QUIET_MS` (3 s) in play is out here, so no round waits on a board in another round.
  The host gone mid-round: its bots go out with it (they are its trails); the next-lowest address hosts, scores the
  round if the old host never did, and runs the bots from the next round.
- Splits heal (`os/party.h`, Heals): a board that lost the rest for `party::DROP_MS` plays on as its own host with
  bots; when the two sides hear each other again, the side whose host has the lower address is the party and the other
  gives way (`Party::gaveWay`). A board that gave way drops what it played alone (`takeParty`): it takes the host's
  scores, seats and round at once, and sends no trail of its own until the party's next round. Back in a count whose
  seats the host dealt while this board was gone, it joins that round and watches the bot the host gave its seat play
  its colour ("A BOT PLAYS YOU  BACK NEXT ROUND"; the round card is the party's, the bot's points this seat's).
  Back mid-round, in a count it would play (it could only start late), or on its own Win page while the party plays
  on, it waits on the round card ("BACK NEXT ROUND", no points of its own) for the next. The party's Win takes it to
  the Win page, which names every board still there. A board that never hears the party again finishes its own match. Two heads crossing within a frame's
  latency can both pass.
- Sim: `tools/together.py OUT --game tangle --players N [--chaos ROOM]` (to the Win page, then with three or more one
  goes Home, the guests tap AGAIN and the host's starts the next count).

## Code

- `tune.h`: every number, steering included; `Pace` (a round's speed, hole and turn), `Control`, `Tune` (the board's
  choice: pace, `steer::Feel`, control).
- `lab.h`, `lab.cpp`: the Lab's knobs (ranges, steps, text), its pages and practice, and each round's record
  (`tangle_round`, the trace).
- `rules.*`: the simulation, a fixed 20 ms step, deterministic from a seed and the round's pace: a 4 px cell grid for
  collisions (`own`, `at`), a grace for your own newest line, random holes in every trail (each kept as a `Seg` for
  `watch()`), what put each player out (`End`), the closing wall, the bots (every 80 ms each looks seven ways for the
  longest clear run), and the Lab's practice arena. Ink and effect rings feed the renderer.
- `controls.h`: the steer from gravity (grip, axis or way on the screen, dead zone, curve; the feel and control a round
  runs at) and `Stick` (filter plus the round's neutral).
- `render.*`: a 480x480 layer holds the backdrop and every trail drawn so far; `canvas::Frames` repaints only the heads
  and effects that moved, and a `look` hash the rest. `host/test_tangle.cpp` checks every incremental frame equals a
  full repaint.
- `game.*`: the pages. `debugCmd`: `title`, `play`, `out`, `win`, `lose`, `won`, `wall`, `lab`, `trace` (together only
  `title`, `out` and `trace`). `debug` prints `[tangle ... seat= joint= party_host=]`, the neutral and grip, and
  `[tangle_lab lab= lab_page= control= knobs= speed= hole= gap_ms= bots= board_control= tried= passed= trace=]`
  (`knobs`: the knob page's on it, else the round's).
- `together.*`, `game_together.cpp`: playing together (above).

## Tests

`host/test_tangle.cpp`: the rules; the steering from IMU traces (a still hand on noisy sensors from the chaos rooms,
spikes, slow drift, a flick); a tilt bot that plays through the same input path with a human's reaction lag, on both
grips; and the renderer. The Lab: the defaults are the old numbers, speed, turn and hole length each take effect, holes
tried and passed on hand-built lines, the practice arena's walls collide and have holes of the set length, LAB on every
title, the knobs' ranges, repeat and wrap, USE THESE and RESET, touch steering and the double-tap hop in an
ordinary round, `tangle_round`'s properties, every target and text inside the glass, and every incremental frame of the
Lab's pages and practice equal to a full repaint. `test_tangle_together` holds a round together to the defaults on a
board whose Lab choice is touch and faster. `tools/tangle_trace.py selftest` (in `make lint`) reads and draws a
synthetic trace. `host/test_chaos_imu.cpp` holds Tangle to zero twitches of a still hand and plays it seeded.
`host/test_tangle_together.cpp`: two, three and four Games on an in-memory radio (`host/tangle_room.h`) through the
lobby, the lock and whole matches (same scores and winner everywhere, no round past the wall's end plus slack, heads out
on another board's trail), a board gone silent mid-round, the host gone mid-match, the payload check, and the radio
untouched before the lobby opens; names (eight letters and a Ukrainian one) on every page inside the glass, the left
notice on every board, Again's rematch with two and three boards, a guest's AGAIN waiting, and the host gone on Win.
`host/test_chaos_tangle.cpp`: the same room in `host/chaos.h`'s air (`make test` a fast set, `make chaos` the sweep). `host/fuzz.h`'s `tangle` target tampers with the frames of a session.
Playtests: `tests/playtests/e*_tangle_*.txt`.
