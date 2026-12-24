# TOWER — documents

Read in this order; together they are enough to build the game from nothing:

- [GDD.md](GDD.md) — the design: pitch and Feel, pillars, loop, controls, win/lose, MVP, cut list, decisions, milestones.
- [TECH_DESIGN.md](TECH_DESIGN.md) — geometry, the aim filter, both steer modes, waves, memory, autoplay.
- [ART.md](ART.md) — style, the palette, every sheet's spec, the registry of asset prompt files, the concept art prompt, the production log.
- [SOUND.md](SOUND.md) — every event's tone table.
- [art-prompts/](art-prompts/) — one file per sheet: the prompt template with its parameters, the prompt body, the calls of the local and the render pass and its generation log, plus PIXELLAB.md (the routes and the set folder), KOKON.md (the local pass), sheets.json (the manifest `tools/art/` checks a set against) and layout.json (one layout for a forge route). ART.md's Asset prompts section lists them.

[concept.png](concept.png) beside the documents is the concept art - the picture
the concept art prompt in ART.md produced. It is documentation, never packed.

Player-facing README (how to play) is [../README.md](../README.md) beside `tower.c`.
