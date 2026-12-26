# AGENTS.md — Porthole games for Gyro-Tron

Ports of [Porthole](https://github.com/lichnost) watch games to the
[Gyro-Tron](https://github.com/lichnost/gyro-tron-dev) platform (466×466 round AMOLED watch).
Built with the **gyro-tron-dev** plugin/toolkit — use its skills (`gyrotron-core`,
`gyrotron-build-test`, `gyrotron-ship`, …) for any build/test/package task; they carry
the canonical workflow.

## Layout

- `starfighter/`, `marblekick/`, `tiltfc/`, `rally/`, `tangle/` — one directory per game,
  fully self-contained (source, `game.json` manifest, `assets/`, `icon.png`,
  `docs/BRIEF.md`, `tests/`, `reference/`).
- `reference/` inside each game holds the original Porthole sources, **kept unmodified
  and non-building** — do not edit or try to compile them; they are for provenance.
- `build/` — output `.tat` packages. **Rule: all temporary files, artifacts and game
  builds go here** (it is gitignored). Never leave temp/build files elsewhere in the repo.

## Building & testing

The games build **inside a gyro-tron-dev clone** (copied to its `sdk/games/<id>/`),
not in this repo directly. From the clone:

```bash
python cli.py compile <id>                                  # fastest honest check
python cli.py shot <id> "wait 1; shot title.png"            # deterministic screenshot
python cli.py build <id>                                    # -> build/<id>.tat, validated
python sdk/games/<id>/tests/run_scenarios.py                # full golden suite
python cli.py install build/<id>.tat                        # to a watch over USB
```

## Conventions & gotchas

- Games are plain C against the platform's single header contract (`tat/tat_api.h`);
  fixed 20 ms simulation step.
- **Welcome/onboarding screens are always required**: every game fronts the first run
  with a HOW TO PLAY wizard (tap/swipe pages, in the game's own style) and keeps a row
  back to it in the pause menu, so the rules are reachable at any time. No exceptions,
  ports and new games alike.
- The emulator is **deterministic**: scenario goldens must match byte for byte. Commit
  updated goldens only when a visual change is intended.
- Each game's `docs/BRIEF.md` is the product contract and module map — read it before
  changing that game. Test scenarios live in `tests/scenarios/*.txt` with `goldens/`.
- Ports keep the original's simulation/rendering structure; retarget only what the
  Gyro-Tron screen/platform requires (e.g. round 466×466 vs Porthole's 480×480).
- Platform shared UI: swipe-left pause menu, single tap as primary input.
