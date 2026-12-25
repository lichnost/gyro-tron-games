# GDD: TOWER

One page. Decisions, not a wishlist - anything not written here is not in the game.

## Pitch
Turn the watch like a wheel to swing the barrel of a fixed turret across a round field,
and tap to cut down the insect machines marching from the rim before they reach the
base. One run is a calm barrel against a field that keeps filling.

## Feel
Warm swarm, cold steel - one run is a calm barrel sweeping a field that keeps filling.
This is the MOOD line of the concept art prompt in ART.md.

## Pillars
1. **I aim it** - every miss is explainable: the target was off the barrel. If the
   player cannot tell why a shot missed, the hit-window marker is drawn wrong. Test: a
   shot with no enemy in the weapon's window never kills.
2. **One tap, one effect** - a shot always produces a flash, a tracer, a sound and a
   reaction on the target. A frame with no visible result of a shot is a bug.
3. **Two weapons, two answers** - the gun is universal, the cannon is scarce but beats
   armour. If one weapon is always right, the balance is broken. Test: a brute survives
   the gun long enough to punish not switching, and the cannon's 6 shells never cover a
   whole wave.
4. **A run is four minutes** - one level is five waves; a break longer than three
   minutes is a loss.

## Core loop (30 s)
The arc of one wave: the calm of reading where the swarm comes from, the tension of the
turn and the hold - the gun chatters, tracers cut, sparks fly - the release when a
shell lands and the ring blooms; then "WAVE CLEAR", the reload, the score, and the next
wave's breath.

## Controls
- **Wheel, anchored** - the verb is *aim*: roll steers the barrel, counted from an
  anchor captured at level start, at each wave start and after wake (never from real
  down - wherever the watch sits is "straight ahead"), clamped to the 160 degree
  sector; `T->tilt_sensitivity()` scales it. The anchor re-captures at every level
  start, wave start and wake, and on a tap to the top fifth of the screen. A cross on
  the field edge marks
  where the shot lands - the aiming point, white on a locked target; no line is drawn
  to it.
- **tap or hold anywhere below the top fifth** (the base panel included) - fire the
  selected weapon; the gun fires automatically while held.
- **PWR** - cycle the weapon (gun / cannon); no shot goes out with it.
- **swipe left** - the console pause menu (sound, RESTART GAME, BEST).
- **BOOT** - home; never handled by the game.

## Win, lose, scoring
Lose when the base HP (20) reaches 0. A run is six levels (Meadow, Waste, Forest,
Snow, Volcano, Night), five waves each; clearing Night wins the run. The score, the gun
and the shells carry across a level switch and the base repairs 10 HP. Score: runner 10,
walker 25, bomber 40, brute 60, plus 100 x wave number for each cleared wave. The best
score and the deepest level reached are kept in the game's saves.

## Session length
One level is 3.5-4.5 minutes; a sitting is two or three runs.

## Comparable games
Fieldrunners / Kingdom Rush (waves, enemy types, weapon counters); GeoDefense (one
turret, ration the expensive shots); this console's Racer (the wheel steering, the roll
from gravity, the re-centre) and Duck Hunt / High Noon (the aim signs, PWR as
re-centre).

## MVP
- [x] Six levels (Meadow, Waste, Forest, Snow, Volcano, Night), five waves each of the
      four enemy types, one shared wave shape scaled harder per level
- [x] Two weapons (gun, cannon) with heat and shells, cycled with PWR
- [x] The racer's still picture: the frame turns by the watch's roll, so steering
      never spins the image
- [x] The full effect set: muzzle flash, tracer, sparks, shell + trail, explosion, ring,
      debris, smoke, death particles, spawn ripple, craters, score popups, recoil, shake,
      aim cross, dashed sector edges, base-damage flash
- [x] Full sound set through `tone()`
- [x] Banners, keeps awake outside ATTRACT, deep-sleep snapshot

## Not doing
- Building towers and an economy - one fixed tower, the whole game is the aim.
- Flyers, boss, tesla, missiles - full-design scope, outside the MVP.
- Pickups - the rack refills by wave, nothing to pick up.
- Online scores - saves are local.
- Vibration and battery - not in the game API.

## Decisions

| Choice | Alternative | Chosen by |
|---|---|---|
| Top-down view, base at the bottom | side view | owner |
| Action sector 160 degrees (+/-80) | 360 field | owner |
| Weapon switch cycled with PWR; the whole screen fires | tap the rack panel | owner |
| MVP = 1 level, 2 weapons, 4 enemy types | full design first | owner |
| Gun heat (12 shots) instead of ammo | discrete ammo for both weapons | plan |
| Cannon shells refill per wave, +1 per brute kill | shells buyable | plan |
| Sprites never rotate on screen, positions rotate | rotated blits | plan (console convention, flip_x only) |
| The Feel "warm swarm, cold steel" - the swarm is the heat, the turret the cool | a colder, lonelier defence mood | agent (from the established frontier identity) |
| `en_*.png` asset names (15-byte packer limit) | `enemy_*.png` | packer limit |
| Aim is a cross on the field edge, no line to it | a full aim ray from the muzzle | owner |
| Craters left by some kills, fading out | no ground scars | owner |
| Enemies and turret drawn large (24-40 px sprites) | the first shipped sizes | owner |
| One background sheet per level, six biomes in the full design | a single shared background | owner |

## Milestones
One line per milestone: its done condition, then the verdict when it is met.

- M1 First playable - the loop runs end to end in the emulator with placeholder art.
  **Met:** the level plays to a win and to a loss in the emulator (`TOWER_AUTOPLAY`).
- M2 Feature complete - all screens, save, best score, the end of a run exist; nothing
  new after this. **Met:** every line of the MVP above exists in `tower.c`.
- M3 Release candidate - goldens, `build_package`, `validate_package`, and on a real
  watch. **Open:** the goldens in `tests/golden/` and the package exist; the art log
  in ART.md carries the pending size-up (24-40 px enemies, a 26 px tower - the sheets in
  `assets/` are still the first sizes) and no real-watch pass is recorded.
- M4 Ship - the **gyrotron-ship** skill. **Open:** `"status"` is already
  `"production"` in `game.json`; the release candidate above comes first.
