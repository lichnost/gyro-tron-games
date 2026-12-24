# SANDPIT

![Sandpit: the settled jar, a pool poured into it, the tools row with water chosen, the shake](docs/preview.png)

A jar of sand and water on the round screen. Tip the watch and the jar obeys the
pull; touch the glass to pour; click PWR to shake it up. Nothing to win, nothing
saved - the toy is the jar while it is open. A real cellular-physics rulebook in one
small C file (`sandpit.c`): sand heaps at its angle of repose and sinks under water,
water levels along the true level line, nothing moves uphill, and a settled jar
sleeps until the pull turns. Its
[brief](docs/BRIEF.md) - the rulebook, save contract ("nothing"), tuning knobs, test
hooks - follows [the per-game brief standard](../../docs/reference/GAME_BRIEF.md).

## Controls

Motion words are those of the [motion glossary](../../plugins/gyro-tron-dev/skills/gyrotron-design/references/motion-glossary.md).

- **Tilt** pours nothing and moves everything: gravity in the glass's plane drives
  the grains. Laid flat, the jar is dead - nothing may move
- **Touch the glass** pours the chosen tool: **SAND / WATER / STONE / ERASE** in the
  row at the bottom (a tap on a chip switches). STONE draws rock in the air, where it
  stands forever; ERASE takes grains away
- **PWR click** - shake the jar; so does shaking the watch itself
- **Swipe left** menu (sound, RESTART GAME empties the jar) · **BOOT** home
- Nothing is saved: closing the toy empties the jar

---

Part of **Gyro-Tron** — [the console](../../README.md) ·
Pack: `python tools/mktat.py games/sandpit` ·
Game API: [docs/reference/GAME_API.md](../../docs/reference/GAME_API.md)
