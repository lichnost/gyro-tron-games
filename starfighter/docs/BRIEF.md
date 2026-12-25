# STARFIGHTER: game brief

A silent arcade space run, ported from the Porthole firmware's starfighter (the
original sources are kept under `reference/`, non-building): bank an upright watch
like a steering wheel through four fighter waves, a turret-lined trench and a
targeting pass, and torpedo the space station. Three lives, one tap to fire, no
pauses for breath. The port keeps the original's pure fixed-step simulation and
pixel-art rendering, retargeted to the round 466x466 screen. Pack:
`cli.py build starfighter`. API: [docs/reference/GAME_API.md](../../../docs/reference/GAME_API.md);
this brief follows [the per-game brief standard](../../../docs/reference/GAME_BRIEF.md).

## Product contract

- **The watch is a steering wheel.** Hold it upright (glass toward you, top up),
  hold steady for 350 ms, tap CONTINUE, and the grip is calibrated: banking the
  watch clockwise banks the ship right. Calibration stores the player's neutral
  screen-plane gravity; a 3-degree dead zone rejects wobble, 20 degrees gives full
  steering, larger banks are capped, and a 100 ms filter smooths changes. Flat,
  upside-down or implausible gravity (far from 1 g) never steers - it reads as zero,
  never as an unstable angle. Direction comes from gravity alone; the gyro is not
  used (the original is accelerometer-only, and the platform's rate input carries
  no direction reference).
- **One short tap fires one paired volley.** A press on release, never held-fire;
  a hand resting on the glass during play does not fire. Two beams leave the
  cannon tips and converge, then fly straight - their spread is the aimed part.
- **Tilt sensitivity scales the steering range.** The console's SENSITIVITY
  setting widens (or narrows) what a full bank is; the dead zone stays fixed.
- **Everything else is the console's.** Swipe left opens the pause menu (sound,
  RESTART GAME, HOW TO PLAY, RECORD - best and wins/runs merged into one row
  to keep the console's four-row cap - and HOME); a restart begins a complete
  fresh run straight into flight - the grip is already calibrated and
  re-teaching it would be friction. HOW TO PLAY opens the welcome wizard over
  the frozen page and returns where it came from. There is no in-game exit
  button: leaving is the pause menu's HOME.
  The original's tap/hold EXIT and HOLD signs are not ported - the shared menu
  replaces them.
- **The welcome wizard.** A career that has not started (and has not read it)
  detours the title's START tap through two pages - HOW TO FLY: bank to
  steer, tap to fire, swipe left to pause; three lives, good luck - and the
  last FLY tap carries on to the grip lesson. The "seen it" flag is the
  `help1` int save key, and the wizard holds the watch awake while it is up
  (`keep_awake` covers it; the grip-lesson gap below stays as it is).
- **Fresh state at every page.** Carried touches and rapid double taps do not
  leak across a page or stage change; taps are consumed by the simulation step
  that saw them.
- **Four waves, then the trench, then the target.** A missed final shot offers
  another pass. The torpedo and explosion lead to Victory; zero lives leads to
  Game Over. PLAY AGAIN / TRY AGAIN returns to the grip page with a complete
  fresh run.
- **Silent, like the original.** No tones: the Porthole game ships no sound and
  the port keeps that contract (the pause menu's sound row stays - it is the
  console's).
- **No demo mode.** The Porthole launcher's attract-mode entry (skip title, the
  grip page continues by itself) has no Gyro-Tron counterpart and is not ported.

## Module map

- `tune.h` - every difficulty and layout number, one header: the fixed 20 ms
  simulation step, speeds, hit boxes, wave/trench/target timings.
- `rules.h` / `rules.c` - the pure, bounded, deterministic simulation: seeded
  `sf_restart`, normalized-bank/tap `sf_step`, stage progression, collisions.
  Native screen pixels in a 480x480 frame of reference (as in the original; the
  renderer maps them to the canvas), +y down, no input or drawing dependencies.
  Covered by the `dbg "checks"` suite and the scenario goldens.
- `controls.h` / `controls.c` - validated upright calibration (`Calibration`,
  a steady-window average with an agreement test) and direct gravity-angle
  banking (`sf_bank`). Covered by `dbg "checks"`'s bank cases and the calibrate
  scenario.
- `starfighter.c` - the `tat_game` table, the four pages and their stage
  rendering, the custom 5x7 instrument font and 3x5 rim digits, sprites, the
  `tat_dbg` fixtures, and the save writes.

## Pages

Screen names are the `screen=starfighter_<page>` lines a transition logs
([GAME_API](../../../docs/reference/GAME_API.md#screen-names-and-debug-hooks-the-conventions-that-make-a-game-testable)):

| Page | Shows | Goes to |
| --- | --- | --- |
| Title (`starfighter_title`) | the fighter, BANK TAP FLY, START | Calibrate (a tap on START); a first visit first detours through Help |
| Help (`starfighter_help`) | the welcome wizard, two pages over the drifting stars, MORE then FLY | Calibrate (a tap on FLY; the pause menu's visit returns where it came from) |
| Calibrate (`starfighter_calibrate`) | the grip lesson: hands, arrows, a banking preview, the steady progress bar, CONTINUE when ready | Brief (a tap on CONTINUE with a steady grip) |
| Brief (`starfighter_brief`) | the pilot, YOUR MISSION, FLY | Flight (a tap on FLY) |
| Flight, squadron (`starfighter_squadron`) | space, fighters, turrets never, HUD (lives, score, wave pips) | WaveClear (all waves' groups destroyed) |
| Flight, wave clear (`starfighter_waveclear`) | WAVE CLEAR / THE TRENCH plaque | Squadron of the next wave, or TrenchEntry |
| Flight, trench entry (`starfighter_entry`) | THE TRENCH, DODGE AND FIRE | Trench |
| Flight, trench (`starfighter_trench`) | the trench floor and ribs, turrets, HUD | Target (45 s survived) |
| Flight, target (`starfighter_target`) | the station's eye, aim brackets, LINE UP / TAP NOW! | Torpedo (tap while aligned) or another pass |
| Flight, torpedo (`starfighter_torpedo`) | TORPEDO AWAY, the torpedo away | Explosion |
| Flight, explosion (`starfighter_explosion`) | the station's death burst, GREAT SHOT!, the fighter retreating | Victory |
| Flight, victory (`starfighter_victory`) | VICTORY!, score, PLAY AGAIN | Calibrate (a tap) |
| Flight, defeat (`starfighter_defeat`) | GAME OVER, score, TRY AGAIN | Calibrate (a tap) |

Flight content is drawn from the simulation stage; the flight page is one screen
whose stage changes log their names. Swipe left is the console's pause menu;
BOOT is home.

## Save layout

Namespace `starfighter` (the descriptor's id). Both keys are written only when a
run ends - never during flight.

- Int key `best` - the best final score, 0..999999. Read at begin; written when a
  run ends with a higher score. Shown on the pause menu and the title.
- Blob key `career` - format version 1, exactly 14 bytes:

  | offset | size | field |
  | --- | --- | --- |
  | 0 | 1 | format version, always 1 |
  | 1 | 4 | `runs` - runs finished (victory or defeat), little-endian u32 |
  | 5 | 4 | `wins` - victories, little-endian u32 |
  | 9 | 4 | `last_score` - the last finished run's score, little-endian u32 |
  | 13 | 1 | `last_stage` - the stage the last run reached (`sf_stage` enum value) |

  A read-back of the wrong length, a version byte other than 1, or a write
  failure is refused whole: the game plays with zeroed career counters and
  overwrites the blob at the next run end - it never interprets unknown bytes.
  A newer format's blob is left alone the same way. The committed fixture
  `tests/fixtures/starfighter_career_v1.bin` pins the bytes; the title shows
  BEST from it and the pause menu's RECORD row carries best, wins and runs.

## Tuning knobs

`tune.h` holds every number, as in the original: `SF_STEP_MS` 20 (the fixed
simulation step; the frame gap fed to update is clamped to `SF_MAX_FRAME_MS`
100, so a hitch never fast-forwards and a slow frame still catches up), speeds
and hit boxes (player, bolts, enemies, turrets), the difficulty ramp
(`SF_WAVE_SPEED_GAIN`, `SF_WAVE_FIRE_GAIN_MS`), and stage timings (`SF_TRENCH_MS`
45 s is the frame-budget trade: longer reads emptier, shorter no longer fits
three lives for a novice). The 480x480 frame of reference is a knob like the
rest: the rules run in it and the renderer maps it onto the canvas at draw time
(`MM` in `starfighter.c`). Steering feel is `controls.h`: `SF_BANK_DEAD` 3
degrees of dead zone, `SF_BANK_FULL_DEG` 20, `SF_STEADY_MS` 350.

## Test hooks

- Screens log `screen=starfighter_<page>` (table above); flight stages log on
  every stage change.
- `tat_dbg` fixture commands, all deterministic, all through the game's own
  code paths: `title` / `calibrate` / `brief` open their pages; `start` begins a
  run at Squadron; `squadron|waveclear|entry|trench|target|torpedo|explosion|victory|defeat`
  begin a fresh fixture placed at that stage (seed 1; `waveclear` with the last
  wave, `trench-end` 100 ms before the target); `hit` applies one life loss
  outside invulnerability; `stats` logs the run's state
  (`sf_stats stage=... lives=... score=... wave=... x=... bank=...`); `grip`
  logs the calibration state; `save <best>` seeds the best score and the career
  blob for the save tests; `checks` runs the pure-rules suite
  (`sf_check <name> ok|FAIL` per case, then `sf_checks done n=<cases> fail=<n>`);
  `soak` runs the seeded pilot sweeps (natural runs, novice runs) and logs their
  outcome lines.
- Tests live in `tests/`: `scenarios/` (numbered, `expect_log`-asserted, goldens
  in `scenarios/goldens/`), `tests/fixtures/starfighter_career_v1.bin`, and
  `run_scenarios.py`, which runs every scenario through the emulator's
  deterministic shot mode (`emu.py shot` / `cli.py shot --golden`) - the same
  shape `tools/playtest.py` gives the firmware's own games, without needing it.
  `dbg "checks"` carries the C-level rule cases the script grammar cannot reach
  (seeded collisions, capacity, determinism, winnability pilots).

## Known gaps

- The grip lesson does not hold the watch awake: `keep_awake` is true only mid-
  flight, so a player who holds the watch steady for the console's whole idle
  timeout (~120 s) without touching the glass can straddle an idle sleep. The
  original never slept; the console's 120 s default leaves the lesson minutes of
  slack, and a hardware pass should confirm it.
- The steering feel is host-proven (geometry, dead zone, caps) but not yet tuned
  against the watch in a hand; the original's numbers are kept until a hardware
  pass says otherwise.
- The emulator's tilt scripts cover the grip maths; the IMU's real noise floor
  on the watch is not measured - `plausible()`'s 0.8-1.2 g window is the
  original's.
- The original's daylight tint and demo mode have no Gyro-Tron counterpart and
  are not ported.
- Sound: intentionally none (see the product contract).
- The rim HUD is the original's compact layout: three one-pixel ship icons, a
  five-digit score and four wave pips around the top rim. A hardware legibility
  pass should confirm a child reads them; the port does not enlarge them without
  a tuning reason.
- A tap during the target pass is silent until the aim brackets turn green - the
  original ignores unaligned taps the same way; the plaque tells the player what
  to wait for.
- The wave-clear plaque and the rim's WAVE label overlap by a few pixels, exactly
  as in the original's draw order; faithful, not ideal.
