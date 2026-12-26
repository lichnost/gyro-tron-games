# Porthole games for Gyro-Tron

Four more ports from the same source follow the pattern below: [Marble
Kick](marblekick/) (the wooden tilt labyrinth), [Tilt FC](tiltfc/) (top-down street
football), [Rally](rally/) (the steering-wheel arcade race) and [Tangle](tangle/) (the
neon light-trail arena). Each ships its own BRIEF.md, icon and golden scenario suite,
kept passing in the toolkit's emulator (17 scenarios, 34 goldens byte for byte), and
packs into a validated .tat. Every game also fronts the first run with
welcome/onboarding screens - a HOW TO PLAY wizard and a pause-menu row back to it:
that is a house rule, no exceptions (see AGENTS.md).

---

# Starfighter for Gyro-Tron

A silent arcade space run for the Gyro-Tron watch (466×466 round AMOLED): bank the
upright watch like a steering wheel through four fighter waves, a turret-lined trench
and a targeting pass, and torpedo the space station. Three lives, one tap to fire,
no pauses for breath.

**This is a port.** The original game ships with the
[Porthole](https://github.com/lichnost) firmware project (a round 480×480 watch) —
the port keeps the original's pure fixed-step simulation and pixel-art rendering,
retargeted to the round 466×466 screen and the Gyro-Tron platform's shared console
UI (swipe-left pause menu, one tap to fire, the watch itself as the steering wheel).
The original sources are kept unmodified and non-building under
[`starfighter/reference/`](starfighter/reference/) for provenance.

**Built with the [gyro-tron-dev](https://github.com/lichnost/gyro-tron-dev) toolkit** —
the agent toolkit that carries a Gyro-Tron game from design through compile,
deterministic screenshot testing in its emulator, packaging and install to a real
watch over USB. The game is plain C against the platform's one-header contract
(`tat/tat_api.h`), packed into a `.tat` package by the toolkit.

## The game directory

Everything about the game lives in [`starfighter/`](starfighter/):

| Path | What |
|---|---|
| `starfighter.c`, `rules.c/h`, `controls.c/h`, `rules_checks.c`, `tune.h` | the game: the fixed 20 ms simulation step, stages, steering and input |
| `game.json` | the package manifest (id, launcher name, API version) |
| `assets/`, `icon.png` | the pixel art and the launcher icon |
| `docs/BRIEF.md` | the game brief: the product contract and the module map |
| `tests/scenarios/` | six numbered scenario scripts with 18 golden screenshots |
| `tests/fixtures/` | the seeded career-save image the save-contract scenario uses |
| `tests/run_scenarios.py` | the scenario runner (drives the toolkit's emulator) |
| `reference/` | the original Porthole sources, kept as shipped |

## Building and testing

Clone [gyro-tron-dev](https://github.com/lichnost/gyro-tron-dev), set it up with its
`setup.ps1` / `setup.sh`, then copy this repository's `starfighter/` directory into
the clone's `sdk/games/starfighter/` (in a full firmware checkout: its `games/starfighter/`).
From there the toolkit drives everything, run from the clone:

```bash
python cli.py compile starfighter        # the emulator build - the fastest honest check
python cli.py shot starfighter "wait 1; shot title.png"   # a deterministic screenshot
python cli.py build starfighter          # -> build/starfighter.tat, validated
python sdk/games/starfighter/tests/run_scenarios.py       # the full golden suite
```

Installing the built package to a watch: `python cli.py install build/starfighter.tat`
(a watch over USB; see the toolkit's README).

## Quality record

The port ships with the toolkit's full quality pass: six scenario suites covering the
title flow, fixture seeding, rules unit checks, the pause menu, bank steering and the
career save contract, all passing against 18 committed goldens byte for byte (the
emulator is deterministic), plus an independent black-box playtester pass and a
read-only code review.

MIT licensed — see [LICENSE](LICENSE).
