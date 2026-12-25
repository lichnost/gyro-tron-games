# TOWER

A fixed turret against a swarm of insect machines, on the round screen. The tower never
moves: turn the watch like a wheel to swing its barrel across the 160-degree field, tap or hold
anywhere to fire, press PWR to switch between the machine gun (hot but
endless) and the cannon (six shells a wave, beats armour). When an enemy crosses the ring
around the tower the base takes damage; at 0 the run ends. Six biomes - Meadow, Waste,
Forest, Snow, Volcano, Night - five waves each, every level harder than the last; the
best score and the deepest level reached are saved.

## Controls

Motion words are those of the [motion glossary](../../plugins/gyro-tron-dev/skills/gyrotron-design/references/motion-glossary.md).

- **Control: wheel, anchored.** Roll steers the barrel: **turn the watch** like a wheel (a
  cross on the field edge shows where the shot lands, white on a locked target). Aim is counted from an **anchor**,
  not from real down - wherever the watch sits when a wave starts is "straight ahead",
  and it re-anchors at every wave and level start and after wake; **a tap on the top
  fifth of the screen** re-centres right away - the current turn becomes the anchor
- **tap or hold anywhere else** - fire · **PWR** - select gun / cannon
- **swipe left** - menu (sound, restart game, best) · **BOOT** - home

The picture is drawn upright and turned onto the screen by the watch's own roll (the
racer's presentation): steering with the wrist keeps the picture still - level with
the world, never spinning with the hand.

The gun overheats after 12 quick shots (heat bar on its panel) and cools on its own. The
cannon refills at every wave start and +1 per brute kill. Score: runner 10, walker 25,
bomber 40, brute 60, +100 x wave per cleared wave. Heavy kills scar the ground - a
crater fades where a brute or a bomber fell.

---

Part of **Gyro-Tron** — [the console](../../README.md) ·
Pack: `python tools/mktat.py games/tower` ·
Game API: [docs/reference/GAME_API.md](../../docs/reference/GAME_API.md)
