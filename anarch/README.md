# ANARCH for Gyro-Tron

A port of **ANARCH**, drummyfish's public-domain (CC0) Doom-style shooter, to
the Gyro-Tron 466×466 round watch.

**Ported from:** [szymor/anarch](https://github.com/szymor/anarch) — the
GitHub mirror of ANARCH by drummyfish (website:
https://drummyfish.gitlab.io/anarch). The game is completely
public-domain under CC0; the original sources are kept unmodified in
`reference/` (its platform frontends are stored as `.c.txt` so they never
build). The game core (`game.h`, `raycastlib.h` and the asset headers) is the
original, with two small round-screen patches marked `/* Gyro-Tron: ... */`;
the port proper is the platform frontend, `anarch.c`, against
`tat/tat_api.h`. The full product contract, module map and test hooks live in
`docs/BRIEF.md`.

## Controls

- **Turn the watch** (yaw) — look around
- **Hold the 3/5 below the top strip** — walk forward; **hold the bottom 1/5**
  — walk backward
- **Tap the top 1/5** — switch weapon
- **Roll the watch like a wheel** — sidestep left/right (hysteresis keeps
  casual wrist tilts out)
- **Tap a walk zone, then a second touch held in the same zone** — jump
- **PWR** — fire / confirm; **swipe left** — pause menu

## Build and test

From the project root:

```bash
python cli.py compile anarch                        # fastest honest check
python cli.py shot anarch "wait 1; shot intro.png"  # deterministic screenshots
python cli.py build anarch                          # -> build/anarch.tat
python anarch/tests/run_scenarios.py                # the golden suite
```
