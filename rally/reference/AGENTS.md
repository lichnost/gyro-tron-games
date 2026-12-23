# Rally: agent brief

A short, silent arcade race for the round 480x480 Porthole: hold the puck like a steering wheel, collect Boost and
Rocket charges, jump ramps and race three rivals for three laps. Launcher name **Rally**, namespace `racing`; the save
holds each kid's best times for the leaderboard, the rivals' level for that kid on each track and the kid's difficulty
setting. Design package: `docs/superpowers/specs/porthole-racing/` at the repository root (gameplay brief, the four
tracks, platform contract, and the two approved reference boards the look follows).

## Player contract

- A kid's first race starts with no taps (approved 2026-12-21). When the game teaches itself (`AppEnter::teach`, the
  shell's rule in `shell/teach.h`: every demo-mode entry, a profile until it finishes a Rally race, and again after two
  weeks away; off the shell, a profile that never finished one), Rally opens on the ring page on Desert Canyon: the
  how-to card (`os/howto.h`, in Rally's colors and font). Its ring fills while the puck is held still like a wheel
  (`howto::Card::RING_MS`, 1.2 s); a wobble pauses it, and so does a flat or implausible pose
  (the card says "Hold it up"). Full, the card shows "Turn to steer." / "It drives itself." and "Turn to start"; the first turn of the wheel
  (15 degrees, 150 ms) starts the countdown, so the kid's first move is the one that steers; a tap on the card while
  it is held like a wheel starts it too (the "Turn to start" pill looks like a button; laid flat, a tap waits). No Go, no "How to race". The card is upright-only
  (`Card::begin(WHEEL, teach, true)`): held flat its ring waits and it says "Hold it up".
  The ring's settled grip is the race's straight ahead. For its first `LISTEN_MS` (1 s) the page listens for a board
  near with its cards open (the party's lobby); if one is heard, the cards open instead, with Race! (so a demo table
  with two boards races together). A stranger's (demo) or a kid's very first race starts with no charges and no Rocket
  or Boost buttons: each button shows at its first pickup (a kid taught again after two weeks keeps them). While the
  game teaches, each button gets the shared callout (`howto::Callout`, `os/howto.h`) the first time it can be used in a
  solo race: a ring pulsing round it and "Tap to boost!" / "Tap to fire!" toward the middle (a press on the bubble is a
  press of its button: it looks like one; a press on a hidden button never uses a callout up), until it is pressed or
  `howto::Callout::SHOW_MS` (4 s) passes, once a visit, Rocket's only after Boost's is gone. A taught race's Results offer a big "Race
  again" and "Tracks" (the leaderboard as usual); its finish calls `Teach::done()`, so later entries open on the
  cards and later races keep their start charges and both buttons from GO.
- Every other launcher entry starts at the four track cards (Desert Canyon, Industrial Ruins, Snow Track, Night Run), all
  open, with Times and Car (the garage, below) under them. A card opens the ring page for that track (the same card,
  not teaching: a full ring starts the race), so a later race is one tap from the launcher. The difficulty chip is on the garage page ("Rivals" over Auto / Easy /
  Normal / Hard, a user request of
  2026-10-31; a tap cycles it and checkpoints it at once (`saveUrgent`), per kid, Auto by default; a quick double tap
  skips a setting, by design: it cycles). Easy races at level -8, Normal at level 0 on every track (each track's
  `LEVEL_SHIFT` sets how strong that is: a competent driver wins 45-73%), Hard at `HARD_LEVEL` (by track: 3 on Desert
  Canyon, 2 on Snow Track, 1 on Industrial Ruins, 4 on Night Run; a competent driver wins 33-43% there, and both the
  competent and the kid driver win Hard less often than Normal, `modeBands`); a fixed setting never moves the
  adaptive levels. Times count the same in every setting. A finish in a fixed setting on a never-raced track still
  makes it raced, so its seeded level stays as it was and is no longer derived from the other tracks.
- Grip: hold the puck upright like a wheel and still, and the ring fills (the how-to card's rule). Flat or implausible
  gravity never passes.
  Clockwise steers right; 3-degree dead zone, full lock at 20 degrees, about 100 ms smoothing (Starfighter's
  validated math, kept local in `controls.h`). During a race the puck may lean back up to about 75 degrees from upright
  or turn hard and keep racing (`controls::held`: at least 250 mg of gravity in the screen plane, a user decision of
  2026-10-31: pausing at 49 degrees caught kids mid-race). Only a nearly flat or implausible pose for 300 ms stops it
  on the Pause page ("Hold like a wheel"); Resume works once it is held again.
- Countdown 3-2-1-GO: nothing moves and no press spends a charge before GO. The car accelerates by itself.
- The speed: an arc of 24 slots along the top rim lights left to right (green to gold to orange up to the dry-road top
  speed, cyan in the boost range past it), with mph digits under it (top speed reads 90, a boost about 121). Held back
  by a slow patch, off-road or a hit, the lit slots and digits turn red-orange, so a kid sees what a trap costs (a user
  decision of 2026-10-31, after round-watch arc gauges and arcade tachometers; the design brief had no speed readout).
  The slot of every arc pixel is computed once into the heap scratch; a frame only looks it up.
- Two drawn gameplay buttons, Rocket at 9 o'clock and Boost at 3 o'clock on the rim (moved off the road view at the
  user's request, 2026-10-31). Each shows its icon and a 0-3 count; spent buttons stay visible, dotted (a first race
  hides a button until its first charge, above). One fresh
  press spends one charge; holding, dragging in from the road or a carried touch never fires. Boost: 1.35 speed cap
  for 1.5 s; a press during a boost is ignored. Rocket: 0.45 s cooldown, flies straight down the road, can miss.
- Road pickups (cyan bolt = Boost, orange rocket = Rocket) add one, capped at three; at three the gate stays for a
  later lap and "Full" shows by the button. Raised pickups over a ramp are only reachable in the air.
- A rival a rocket hits (the kid's own, or another kid's in a race together) shakes side to side and slews one way and
  the other for `STRUCK_MS` (0.8 s), flashing cream for the first half, beside the "Hit!" banner, so the hit shows on
  the car it slowed (a playtest finding of 2026-12-21: "Hit!" with no visible effect).
- Rocks, crates, barriers, rivals and rockets cost speed once per contact (floor rule:
  `min(before, max(0.25, before * factor))`) with 0.8 s protection, never damage, lives or removal. A rock, crate,
  snow block or barrier hits only where it is drawn: its picture is exactly as wide as its hit box (Industrial's
  narrow crate stack drawn twice side by side), and it hits only while drawn level with the car (`CAR_REACH`;
  `obstaclesHitWhereDrawn` in `host/test_racing.cpp`), a fix of 2026-10-31 after a dodged hazard still hit. Two cars
  touch the same way, only when their pictures overlap (dists under `CAR_REACH` apart and closer than both
  half-widths; `carsTouchWhereDrawn`): a car following a rival with road showing between them is never bumped. Mud, oil, slush,
  puddles and off-road cap speed; ice softens steering. Ramps give a fixed 0.7 s hop over continuous road.
- One way home (`ui::sign565`, approved 2026-12-21): an orange sign at 12 o'clock on every page and nothing else
  there. A house where it leaves for the launcher (the cards, Results, Pause: a tap; during a race held `ui::HOLD_MS`,
  600 ms, its ring filling, it pauses), an arrow back one page elsewhere (the ring page and Times to the cards, the
  garage to the cards, an item to the garage, Buy and the confirm page to the page before). Sliding off cancels a
  hold, a press elsewhere (the "1/3" lap chip included, which only shows the lap) never pauses, and the opening touch
  never presses a menu button. The speed arc leaves a gap round the sign, and the mph digits sit just under it. Pause:
  Resume (1 s "Ready" cue, then the exact same race), Tracks and the house; the last two ask "Pick a new track?" /
  "Go home?" Yes/No.
- Finishing three laps locks place and time once, after a 1.5 s "Finish!" on the line. Results show the place, the
  kid's time ("New best!" when it beat their best race or best lap on this track) and the track's **leaderboard
  across every profile on the device**: each kid's best race time and best lap, fastest race first, this kid's row in
  gold (a user decision of 2026-10-31: no medals, no ghost mode). The same board opens without a race from Times on
  the track cards (a user request of 2026-11-01): "Best times", the track between two arrows that go round all four
  (starting on the last one picked), the fastest race and the fastest lap across every kid in green, then the rows;
  "No times yet" on a track nobody has finished; the sign's arrow back to the cards. Looking saves nothing. Two boards (the garage,
  2026-11-21): Tuned, every time with the Power it was set with ("1 Oki 1:29.8  P7"), and Stock, races run with Power 0
  only; chips switch them on Times, and Results shows the class just raced. Rows carry no lap (it would not fit with
  the badge); the Tuned board names the fastest lap on top. Laps run line to line, the first from the flying
  crossing just after GO. The countdown shows the time to beat ("To beat: Oki 1:31.2", or "Your record ..."). Fourth
  place is a finish like any other. Replay (Race again after a first race) starts a fresh race on the same track and
  grip.
- In Auto, rivals adapt to each kid on each track, never shown (a user decision of 2026-10-31): a hidden `level`
  from -16 up to the track's top (14 on Desert Canyon, 15 on Industrial Ruins, 19 on Snow Track, 16 on Night Run:
  `LEVEL_MAX` 21 less the track's `LEVEL_SHIFT`). A win adds one, two after a runaway
  (the kid led for 3/5 of the race). A loss at 0 or below takes two; from 1..3 it drops to 0; above that, while the
  level's rung (below) is 9 or less, straight to -2 (there rivals only boost to pass a kid who leads, so a kid stuck
  behind would get the same race again; at -2 they are slower); from a higher rung it takes three. So a losing streak
  from the top goes 14, 11, 8, 5, 2, 0 on Desert Canyon; 15, 12, 9, 6, 3, 0 on Industrial Ruins; 19, 16, 13, 10, 7,
  -2 on Snow Track; 16, 13, 10, 7, 4, -2 on Night Run. A competent driver settles at 55-70% wins (the staircase's last
  40 races: Desert Canyon 55%, Industrial Ruins 60%, Night Run 65%, Snow Track 70%). Only a finish counts;
  Tracks, Home or leaving mid-race never move it. A track never finished starts one level below the kid's highest
  level elsewhere, inside 0..3 (a level, so a higher rung by the track's shift).
- What a level does. Below 0, on every track, the rivals' top speed drops, gently first and faster deeper down (to
  0.87 of their pace on Desert Canyon at -16, 0.80 elsewhere: Desert's straights let a kid who never steers finish
  within 18%), and from -7 a rival with the kid close behind it (2 m at -7, up to 16 m) moves out of the kid's lane.
  Separately each level is a rung of a charge-and-pace ladder: rungs 1-9 each give one rival one Boost charge (the
  slower two first, three at most each, like the kid's); rungs 10-15 raise the slower two by 0.01 (rival 2 stops at
  0.99: level with the pace-setter they form a wall); rungs 16-18 let a rival take its three charges back at each lap
  line, as the kid does from pickups. A track's rung is its level plus its `LEVEL_SHIFT` (7 on Desert Canyon, 6 on
  Industrial Ruins, 2 on Snow Track, 5 on Night Run), one rung a level all the way down (a rung at or below 0 gives
  nothing): the track's base strength, so level 0 (Normal) is a race a competent driver wins 45-73% of everywhere. A
  level just below 0 has both slower rivals and boosts. Neighbouring levels differ by at most 25 points of a competent
  driver's wins except at two known cliffs of 42-45 (`neighbourLevels`): -1 to 0, where even 0.35% off the
  pace-setter's top hands it the race, and Industrial Ruins' level 1 (rung 7, the pace-setter's first charge). A rival
  avoids an obstacle until level with it and a patch until past its end. A rival fires a charge only while the kid is 3-40 m ahead of it, never
  within 2.5 s of another rival's boost, with the kid's 1.35 cap and 1.5 s, and shows cyan exhaust flames half as big
  again as the kid's orange ones. No rival's dry-road top exceeds the kid's; the slower two stay below 1.0. The
  ladder was ordered by a simulated sweep (`staircase` in `host/test_racing_rules.cpp`). The race stays a pure
  function of track, seed, level and inputs.
- Pro: rungs 19-21, the top three levels of each track (12-14 on Desert Canyon, 13-15 on Industrial Ruins, 17-19 on
  Snow Track, 14-16 on Night Run; kids asked that a mastered track get harder, 2026-10-31), leave the rivals as at 18
  and can each switch on one more Pro hazard (`Feature::rung`): two rocks on Desert Canyon (both from rung 19: the
  first alone made races easier for the competent driver once rivals varied) and a barrier on Night Run (rung 19; 20 and 21 repeat it); none on Industrial Ruins or Snow Track. Each is
  drawn in the track's own art, sits on the road 1% of a lap clear of every gate and ramp, out of their lane within 3%,
  and 1% clear of any hazard in an overlapping lane (a `static_assert` in `track.cpp`). One is kept only while the
  competent driver and a late, wobbly kid driver each place no better on its rung than on the one below
  (`proNoEasier`: 30 races each, within 2 places; the sweeps are in `docs/racing/pro-playtest/README.md`). A crate and
  an oil patch on Industrial Ruins, a second barrier on Night Run, a third rock on Desert Canyon and a snow block on
  Snow Track made a race easier for one of the drivers and were dropped. The bots rarely win at rung 18 on Desert Canyon
  and Night Run (a few percent in the sweeps), so Pro is for kids beyond them (accepted). A loss at the top drops below the Pro rungs,
  so the hazards stay off until the kid climbs back (by design). In simulation a narrower road made races easier
  (rivals jam) and sharper bends changed nothing, so neither is used.
- Every race is a new field (a user request of 2026-11-01: each color used to finish in the same place every time).
  The three colors are dealt to the three parts (slowest, middle, pace-setter: pace, grid slot, lane, ladder rungs)
  in a seeded shuffle drawn from its own mixed stream (consecutive runs' seeds would otherwise rotate the colors in a
  fixed cycle; the entry seed mixes in the clock, so a power cycle does not repeat the first race). The parts keep
  their car slots, so the shuffle never touches the balance. Each rival also gets its day: the slower two's pace
  within +-0.035 of their part's (capped at 0.99; below level 0 never under the track's floor, so a kid who never
  steers still finishes fourth), how much it cuts a bend (0.2-0.5 of the road), how often it drifts off line (one new
  line in 2-6), and whether it steers round slow patches (three in four; the slowest part never does). The
  pace-setter keeps the kid's pace: its form could only ever slow it, which made Normal easier everywhere. So the
  slower two often swap, and the middle rival beats the pace-setter in about 5-15% of races on Desert Canyon and Snow
  Track, 35-60% on Industrial Ruins and Night Run (`tune.h` `RIVAL_*`, `variety` in `host/test_racing_rules.cpp`).
- No sounds. The only network is Together (below). Leaving and coming back starts at the cards.

## Garage

A user decision of 2026-11-21 (design: `docs/superpowers/specs/porthole-racing/garage.md`): stars buy the kid's own car.
- Car on the track cards opens Garage: the star balance, the car on a podium, Power N with a 15-step bar, the Stock
  switch, the Rivals chip (above), Looks and Power. A gold dot on Car when something is affordable now. English only; never the word "Level".
- Power: Engine, Turbo, Tires, Suspension, Nitro tank, three tiers each bought in order at 10 / 25 / 50 stars, +1 Power
  a tier (0-15). Tier 2 needs the rank Racer, tier 3 Champion. Effects are `tune.h` `KIT_*`, the kid's car only:
  rivals, boost strength, rocket damage and the post-hit floor never change, and the race stays a pure function of the
  inputs and the five tiers. Engine, Turbo and Nitro are the brief's steps times `KIT_SCALE` (4.25%, `fairKit` below).
- Looks: paint (Red free; Blue, Lime, Purple 5; Pink, White, Black 10; Gold 20; Chrome 30), recolored from the stock
  car like the rivals, and stripes (Racing stripe 10, Flames 15, Lightning 15) as one-bit masks. A rival whose color a
  paint looks like (Blue, Lime, Gold: `RIVAL_LOOKALIKE`) drives stock red that race. A look is worn when bought; Equip
  puts an owned one back on.
- Buying: the item page's Buy opens a question page ("Buy Blue?", what the kid has and will have), whose Buy sits clear
  of every button the item page shows under the finger. Undo (beside the action) refunds in full until the kid leaves
  the garage (memory only); nothing is ever sold. Too few stars: a gold hint "Stars come from / races & other games"
  for 2 s, no red, no sound, nothing taken. A locked tier says "Racer: 3 / 5 races".
- Stock switch: every part off for racing; looks stay. Together ignores parts and looks: both cars race stock and red.
- Ranks: Rookie, Racer at 5 finishes, Champion at 15; any finish counts, any place or mode, together too. Shown as
  "3 / 5" progress and an orange banner on Results the race a rank is reached ("Racer! New parts in Garage").
- Stars: every balance, spend and refund and the pay rule are in `purse.h`, the one place to rewire. A solo finish
  pays 1 star for the first 5 a day, a finish together `together::STARS` for the first `STAR_RACES`; both pay through
  the skills engine (`skills::earnForPlay`, `AppEnter::book`), which stops play stars at `skills::PLAY_DAY` a day across
  every game that teaches nothing.

## Together

Up to four kids race one race on Portholes near each other (the multiplayer concept's "One track" variant; user
decisions of 2026-11-15: profile names are the player names, no sound; Rally for four, approved 2026-12-09:
`docs/specs/2026-12-09-rally-for-four/design.md` at the repository root, with its mockups). The boards find each other
through the party (`os/party.h`: the lobby, the lock, the host, drops) with no wifi network: on the board `net::Nearby`
(ESP-NOW broadcasts on channel 1, a radio job like Radar's, only while the screen is lit), in the sim `SimLan`.
Always on, no switch (a user decision of 2026-12-17; the old Device 3/3 "Race together" switch is gone, and a saved
`"sys"/"together"` is left in place and read by nothing). Rally keeps the radio on with the track cards and their menus
(the garage, Times) and through a race together, and stops it from a solo race's ring page to its results
(a first race's ring page listens for its first second, above)
(`Game::air`), so a solo kid's battery is not spent listening and a trip to the garage does not restart ESP-NOW. A build with no radio (the browser) takes the no-radio path (a solo
board's cards, no faces, no Race!). Kid news tells it once,
"Race your friends!" (2026-12-17); the two earlier Together entries stay `gone`. The
name and avatar go over the air to boards nearby (a user decision of 2026-12-09, root AGENTS.md rule 4).

- Like friends at an arcade ("easy, fun, in and out"): while the track cards are open the board says its kid is
  there. With other boards' cards open near it, the title gives way to their faces (up to three, nearest first) and
  "Race!" (green). A tap puts this kid in: their own face joins, lit with everyone in (the others dim), "In!" in gold
  and, once a second kid is in, "In! Go in N" (the party's gather window, `party::GATHER_MS`, at once at four); a tap
  again takes it back (from `UNTAP_MS`, 1 s, on: a double tap stays in). When the window ends everyone in goes to
  the ring page; a fifth board stays on its cards and can start another party. Race! sits under the sign. Nobody near:
  no button. The cards stay usable throughout.
- The ring page together: its own page (the ring round a wheel in two hands; the card does not teach together), the
  track the first kid in's last track, shown under the wheel with a row of everyone's
  faces, "ok" under each grip set. A full ring is this kid's ready (no Go: one tap, Race!, from the cards to the race);
  the start waits for all ("Waiting for <Name>..."), but once one grip is set, a kid not
  ready within `READY_WAIT_MS` (30 s) is left out when at least two are ready, with the seconds left shown to all
  ("Waiting for <Name> 25", and "Friends are ready! 25", or "<Name> is ready! 25" with one, to the kid not ready;
  with two kids, "<Name> is ready!" and no count): the others start ("<Name> is not
  ready") and that kid is back on the cards ("They started. Join the next race!"). Two kids wait for each other as
  long as it takes. A host not ready steps out the same way, and the next one starts the race. A race due (everyone
  ready, or two and the wait over) that hasn't started `START_BY_MS` (5 s) after it fell due: "Race is off", back
  to the cards (a lost host's lock, say: nobody waits on the ring page for good).
- The race: always five cars, the kids and rivals to fill (2 kids and 3 rivals, 3 and 2, 4 and 1: `field`, the slowest
  rivals' slots go first). The host (the party's lowest address still there) runs the rivals and sends them; the
  others show them (and carry them on between frames). Another kid is a car with their avatar on a flag, never
  touched: no contact between kids, and a rocket only ever hits a rival (each kid's hits go to the host, `Race::struck`,
  applied with `strike`). Places are 1st..5th among the kids and the rivals; under the place, the nearest kid ahead
  (their face and a green up arrow) and the nearest behind (orange, down). A kid's car not heard for `GUESS_MS`
  freezes in place. On the screen a friend's car is carried on at its speed and closes a `BLEND` share of the gap to
  where its frames put it, at most `FIX_M` (2 m) a frame: late, lost or out-of-order frames never make it jump (a
  chaos playtest finding in laggy air): a frame heard after a newer one (`Wire::seq`) is skipped, and the live place
  counts a friend where its car is drawn.
- Help for the kids behind, visible: a tailwind (streaks) of up to `TAILWIND` more top speed for any kid from 1 s
  behind the leading kid still racing, full at 5 s; the rivals race at the weakest kid's level on that track; the grid
  puts the kids weakest first, half a slot apart (ties: who joined first). Garage parts and looks are ignored: every
  car races stock and red.
- Pause: each kid gets `PAUSES` holds a race (losing the grip always pauses); a hold pauses everyone ("<Name> paused")
  for `HOLD_ALL_MS` (10 s) at most ("Go again in N"), then the others race on (a playtest finding: one kid on a
  menu froze three).
  No restart mid-race.
- The finish: no cutoff, those home wait ("<Name> racing..."); every kid's row in finishing order with places and
  times ("<Name> left" for one who went first), and a "Rival" row (its car for a face) for each rival home before
  every kid, so the list starts at 1st. Every board ranks from the same numbers: each board times its kid's finish
  on its race clock (ms since the host's GO reached it, pause holds included, so a kid who paused longer than the
  others is timed so), the host times its rivals' the same way, and every frame carries every finish its board has
  heard (`Wire::line`), so a finish heard by one board reaches all, even after its own board went. Ties go to the
  lower address, rivals after kids. `STARS` stars each for the first `STAR_RACES` races finished together
  a day. Again keeps the party: everyone back on the ring page ("<Name> wants again!" to those still on Results);
  Tracks or Home leaves it. Together times never enter Best times, and the adaptive level does not move.
- A drop (silent `party::DROP_MS`, or the kid left): mid-race the others race on ("Lost <Name>, keep racing!", or
  "<Name> left. Keep racing!"); if the host went, the next-lowest address takes the rivals on from its own copy (the
  race is a pure function of state and inputs). A kid who finishes after everyone else went gets a place among the
  rivals and no stars (a playtest finding: "no winner" told a kid who raced on that it failed). Before the race the
  rest carry on; a kid left alone goes back to the cards ("<Name> left", "Race is off": a gold pill across the cards
  for `NOTICE_MS`, 4 s). In the lobby a board is listed, and counted in, for `party::DROP_MS` (3 s) after its last
  frame, so a face and "In! Go in N" hold through a short drop.
- A split heals (`os/party.h`, Heals): a board that lost the rest for `party::DROP_MS` mid-race runs the rivals itself
  (the next-lowest address it still holds); when the sides hear each other again, the one whose host has the lower
  address keeps the rivals and the other gives way: its kid's car stays its own, its rivals glide to the host's at the
  usual `BLEND` (never a snap), the host's word on the rivals' finishes replaces its own, and rockets its kid fired
  while apart are not applied by the host. Finishes stay on each kid's race clock, so every board ranks from the same
  times; stars are paid once and pause holds stay per kid. A race the two sides started apart (the split before GO)
  stays two races: the one apart finishes among its own rivals, and Again brings everyone back together.
- Not built: cheering, titles, picking the track together, joining a race already started.
- Protocol (`together.h`): one 136-byte `Wire` as the party's payload, the board's whole state, every
  `party::SEND_MS` and at once on a change; magic "RLY3", version 4 (a board on version 3 or older is a stranger). The party's game id is `0x10 | VERSION`, so boards on
  other Rally versions never meet in the lobby (0.45.9 sent 1, 0.45.12 0x13), and a frame whose payload fails `together::valid()`
  is dropped (`Party::setCheck`); a member that sends no valid one for `party::DROP_MS` is gone like a silent one. Every board sends its rivals as it shows them, so a new host's first
  frame carries them on; a guest closes a `BLEND` share of the gap on each host frame (~0.5 s), never a snap. The host's
  frame carries the race (seed, level, track, race id, `racers`: the party slots in it) and its rivals. Numbers from
  the air are held to the track (`onMate`); a kid's race fields count only when its `raceId` is this race's
  (`racing`); a race id carries its host's slot in its low two bits, so two hosts that never heard each other (one
  board dark) never start races with the same id. Telemetry: `together_party` and `round_finished`'s together fields (`docs/telemetry-events.md`). In the
  sim, `SimLan` (127.0.0.1, ports 47800..47803) lets up to four sims race: `python3 tools/together.py OUTDIR
  --players 4`.

## Module map

- `tune.h`: every tuning number from the brief (normalized speed, meters, road half-widths), the 20 ms step.
- `track.h` / `track.cpp`: the four circuits as tables (curvature sections, pickup gates, ramps, slow/ice patches,
  obstacles) in percent of a lap; `curve()` feeds both physics and drawing. A Pro hazard carries the rung that
  switches it on; race and drawing skip it below that rung (`active`), never copying the table.
- `race.h` / `race.cpp`: the pure race: cars, rockets, pickups, swept gate/ramp/finish crossing, contacts, rival
  lines, ranking. No input or drawing dependencies.
- `controls.h`: the wheel (its calibration is the how-to card's ring, `os/howto.h`).
- `together.h` / `together.cpp`: Together's payload (`Wire`) on the party (`os/party.h`). `game_together.cpp`: the
  game's side (Race! on the cards, the ring page's wait, the joint race, results, drops, the host hand-over).
- `game.h` / `game.cpp`: the App and its pages, fresh-touch rules, pause/resume, grip loss.
- `render.h` / `render.cpp`: the pseudo-3D road, things on it, the HUD and menu pages; hit boxes in logical px.
- `pictures.h`, `skyline0-3.h`: generated by `tools/pictures.py` from `art/*.png` (Codex images made with both
  reference boards attached; prompts and provenance in `apps/porthole/docs/racing/art.md`). `pic.h`: their shared type,
  1-byte indices into a palette: one per track (its skyline, props and obstacle, 64 colours) and one for the cars,
  pickups and clouds every track shares (128). The car is drawn by hand on its 34x28 grid (`art/car.png`, and
  `car_left.png` / `car_right.png` leaning into a turn), its body in one five-step ramp that every paint and rival swaps
  for its own hue; its colours stay exact in the kit palette. `render.cpp` shows a lean frame while the kid's wheel is
  past 0.4 and straightens it under 0.25 (rivals the same, from the steering their sideways motion needs); steering
  itself is unchanged. Each other cell takes its most common source colour, never an average;
  skylines are baked toward their track's haze (28% on Desert Canyon and Night Run, less on Industrial Ruins and Snow Track, whose haze is a strong colour) so the far layer is paler than the road. The road is drawn on the
  skyline's 2x grid (`grid2`); the depth-scaled sprites and the Russo One HUD are the named exceptions in
  `apps/porthole/docs/pixel-art.md`.
- `fonts.h`: generated by `tools/font.py` from `art/fonts/RussoOne-Regular.ttf` (SIL OFL 1.1, license beside it): four
  sizes (22, 28, 44, 64 px) in the runtime's anti-aliased format (`os/font.h`), ASCII plus the Ukrainian alphabet for kids'
  names (`EXTRAS`). Rendering pins Pillow 12.3.0;
  `--check` (in `make lint`) catches a changed font file with any Pillow. It replaced a pixel face that read poorly
  (a user decision of 2026-10-31).
- `assets.h`: generated by `tools/art.py`: each track's road colors.
- `save.h`: the Save (below), `seal`, `loadBlob`, `record`. Header-only.
- `garage.h`: the garage's catalog, prices, ranks, item states, buy, wear and Undo (`Visit`). Header-only.
- `purse.h`: every star Rally touches (balance, spend, refund) and its pay rule. Header-only.

## Save layout

`Save` (`save.h`), 64 bytes (v3), NVS namespace `"racing"` (never renamed once shipped), key `s<profile id>`, written by
the shell. Magic `0x594C4C52` ("RLLY"), `version` 2, `size`, then `best[4]` by track index (`TRACK[]` order, never
reordered): `{raceMs, lapMs}`, 0 = not driven, each kept only when a finish beats it; v2 adds `int8_t level[4]`, the
adaptive level by track, then `uint8_t mode` (`Mode`: 0 Auto, 1 Easy, 2 Normal, 3 Hard; never renumbered; a value past Hard loads as Auto) and 3
pad bytes; a v1 44-byte blob loads with every level 0 and Auto. v3 (the garage) has to stay at 64 bytes, four NVS
entries (the `test_nvs_budget` ratchet), so it reuses v2's three pad bytes (always zero; zeroed again when a v1 or v2
blob loads): `uint8_t finishes` (saturating), `uint16_t stock[4]` (the Stock board's race times in tenths of a second,
0 none; a v1/v2 blob's times are copied in, since they were all run stock), `uint16_t power` (the Power each `best`
time was set with, a nibble a track), then two bit-packed words: `tiers:10` (two bits a `Part`), `paint:4`,
`stripe:2`; `looks:11` (owned looks, `paintBit`/`stripeBit`, numbering only appended), 4 spare bits, `stockOn:1`.
Zero is stock everywhere; a paint or stripe out of range or not owned loads as 0. A 48-byte blob from the unshipped first v2 is rejected. `crc` last. A finish that moves the level, or a
tap on the chip, is saved even without a new best. Append-only: a new
field goes right before `crc` with a version bump, and `loadBlob` must keep loading every older size. A blob with a
wrong magic, size, version or crc is ignored (no times shown for that kid), never half-loaded. On entry the game reads
every profile's save for the leaderboard and writes only the current kid's.

Host tests: `host/test_racing_together.cpp` (Together on an in-memory radio: Race! on the cards, a whole race of 2, 3
and 4 kids, the tailwind, pause, 10% and 30% loss with late frames, a kid not ready, the host pulled on every lap, a
kid left alone, backing out, a fifth board, the pages of four on the glass),
`host/test_racing_rules.cpp` (race rules, every track finishes for idle, steady and busy drivers, the
idle one last at every level, the level rules, rival boosts, the `competent` driver and the `kid` driver (300 ms late,
bends at 70%, a wobbly line), the competent-driver `staircase`, `modeBands`, `proHazards` (on from their rung only)
and `proNoEasier` (each Pro rung no easier than the one below for each driver), `neighbourLevels`, `variety`) and `host/test_racing.cpp` (wheel,
pages, touch rules, pause/resume, grip loss, frame-rate invariance, replay, text and targets on the glass, save and
levels, `obstaclesHitWhereDrawn`, `carsTouchWhereDrawn`, `proHazardsDrawn` and `firstTapAfterEntry`, and the garage:
`garageSave` (v2 load, out-of-range values, round trip), `partRules`/`lookRules`/`garageRules` (tiers in order, rank
gating, short stars, Undo refunds, Equip, Stock), `garageFlow` (the pages end to end), `pay` and `payCap` (the
engine's daily cap)). `test_racing_rules.cpp` `fairKit`: Power 15 against stock on every track (the competent driver
at most 1% quicker and at most 24/40 Hard wins; the kid driver at least 4 more Hard wins than stock and at most 24/40;
Auto still settles). Playtests:
`tests/playtests/a0_racing_flow.txt`, `a1_racing_monkey.txt`, `a4_racing_board.txt`, `a5_racing_level.txt`,
`a6_racing_mode_kids.txt`, `a7_racing_times.txt`, `a8_racing_field_variety.txt`, `a9_racing_times_fingers.txt`,
`a10_racing_top_losses.txt`, `a11_racing_short_top_losses.txt`, `a12_racing_garage.txt`; the black-box playthroughs
are `docs/racing/adaptive-playtest/` and `docs/racing/pro-playtest/`.

## Screens and test hooks

Screens: `race_tracks`, `race_calibrate` (the ring page), `race_countdown`, `race_play`, `race_pause`, `race_confirm`,
`race_results`, `race_board`, and the garage's `race_garage`, `race_shop`, `race_buy`. `debug` prints `screen track phase lap place boost rocket speed x dist`, then `race_ms finished
finish_ms cars_done jumps pickups fired hits impacts`, then `best_race best_lap new_best kids level mode race_level` (this track; `level` the stored adaptive
level, `race_level` the one the next race runs at), then `stars power race_power finishes rank paint stripe tiers stock looks item undo board_stock earned` (the
garage: `tiers` one digit a part, `item` group:index with 0 paint, 1 stripe, 2 part), then `steer grip_lost resume
card ring first buttons coach neutral` (`card` the how-to card's phase, 0 ring, 1 lines, 2 go; `ring` permille;
`first` a taught race, `buttons` Rocket
and Boost shown as bits, `coach` each one's callout showing). `dbg stars N` sets the wallet and `dbg finishes N` the rank's count (fixtures).
`dbg level N` sets this kid's adaptive level on the current track (clamped to the track's range) and saves it; on a track the
kid has never finished, the next entry or finish derives it again (one below the best elsewhere).
`dbg taught` marks the game learned (`Teach::done()`) and opens the cards.
`dbg track N|tracks|calibrate|go|lastlap|lastplace`: `go` starts a race past the countdown from the current grip,
`lastlap` puts the player 60 m from the finish, `lastplace` also brings every rival home first. Fixtures only, not
evidence of natural play.

## Hardware validation still required

Frame time and memory on the board (`M` over serial), wheel comfort in small hands and the 20-degree full lock have
not been measured on a device. The emulator proves layout, rules and flow only.
