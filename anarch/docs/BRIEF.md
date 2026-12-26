# ANARCH — Gyro-Tron brief

**Status:** port, playable end to end in the emulator.

ANARCH is drummyfish's completely public-domain (CC0), no-dependency Doom-style
shooter, here on the 466px round watch. Ten levels of corridors, doors, keys,
monsters and one finish elevator each, rendered by the original's raycaster
(`raycastlib.h`) at 240x240 with every second column raycast. The game core
(`game.h`) is the original except one place: the HUD numbers and access cards
move out of the corners the round screen cuts into its visible chord (a patch
marked `/* Gyro-Tron: ... */` inside `SFG_draw`); everything else is
upstream's. The port proper is the platform frontend, `anarch.c`, against
`tat/tat_api.h`. The full original tree lives in `reference/`.

Pack and test from the project root:

```bash
python cli.py compile anarch                        # fastest honest check
python cli.py shot anarch "wait 1; shot intro.png"  # deterministic screenshots
python cli.py build anarch                          # -> build/anarch.tat
python anarch/tests/run_scenarios.py                # the golden suite
```

## Product contract

- **Look to turn** (the motion glossary's look control, yaw only). The watch is
  a back camera: turning it about the vertical (yaw) swings the view, analog,
  the way a mouse does in the original. The turn reads the frame's yaw
  integral (`tilt.ry`, degrees - never `gy*rdt`), with the delivery
  contract's pinned sign: a rightward yaw lowers the heading (`ry < 0`) and
  the view swings right. The gain is 2.6 look px per degree (466 px of wrist
  turn is about 180 degrees), divided by the console's `tilt_sensitivity()`.
  Pitch is ignored for turning - vertical look stays off - and roll belongs to
  the wheel-steer strafe below, not to turning. The turn is relative (the
  game keeps its own view angle), so no anchor is captured and there is
  nothing to re-centre.
  Accumulation pauses with the game (menu open, non-playing states), so a
  swing made under the pause menu never dumps into the first frame of play.
  Touch drag no longer turns; drag only picks LEFT/RIGHT on screens.
- **Hold the next 3/5 of the glass to walk forward, the bottom 1/5 to walk
  backward.** Movement continues while the finger stays. A hold's release
  counts as a tap where it landed, so it also arms the jump (below). The
  swipe that opens the pause menu is itself a touch in the walk zone and may
  take a step or two before the menu opens - the price of one glass.
- **Tap the top 1/5 of the glass to switch weapons** (the core's NEXT_WEAPON,
  rotating over the owned weapons).
- **Jump is tap-then-hold, in the same walk zone.** A quick tap in a walk
  zone arms the jump for 350 ms; a second touch in the SAME zone within that
  window, held for at least 200 ms, is the jump. The hold tells it apart from
  another tap; the same-zone rule keeps a quick forward-to-backward switch
  from jumping. A tap under the pause menu belongs to the menu, and the tap
  that only leaves the map screen does not arm anything.
- **Roll the watch like a wheel to sidestep** - the original's keyboard A/D.
  Roll right (gravity to screen right, `ax > 0`), sidestep right; roll left,
  sidestep left. It is the wheel control's steer, read from gravity so it is
  absolute and never drifts, armed past 0.28 g (about 16 degrees of wheel) and
  released below 0.16 g - the hysteresis that keeps a casual wrist tilt from
  strafing. Both thresholds divide by the console's `tilt_sensitivity()`.
- **PWR fires and confirms.** It is `SFG_KEY_A`, so it is also "yes" on every
  screen the core has: the story text, the death screen, the win screen.
- **Tap anywhere confirms on screens** (the platform's tap-as-primary-input;
  in play a tap is the jump's arming stroke or the weapon tap, above).
- **The pause menu is the console's.** Swipe left opens it; it freezes the
  virtual clock, so nothing moves under it and no steps are replayed on
  resume. Its rows depend on where it opened from: while playing they are
  NEW GAME, RESTART LEVEL and MAP beside the console's SOUND row (the console
  draws at most four rows; that is all there is room for); on the story
  screens and the map the NEW GAME/MAP slots give way to HOW TO PLAY (the
  welcome wizard) and RESTART LEVEL. RESUME is the console's own button;
  swipe right or PWR also resume.
- **The welcome wizard.** A first player's story ends in four pages - MOVE,
  LOOK, FIRE, JUMP - drawn with the core's own font over the frozen core, one
  tap per page; the last tap drops the player into the level start. A
  `dbg`-started or menu-restarted level is not the story's hand-off, so it
  never interrupts a fixture. The "seen it" flag is the `help1` int save
  key, beside the core's `save` blob.
- **No exit item and no in-game pixel menu.** `SFG_CAN_EXIT` is 0 - BOOT is
  home and the console owns leaving. ANARCH's own menu state is unreachable;
  the outro's tap lands there and is redirected to the story text, because the
  pause menu does everything that menu did (the original's SAVE prompt is
  replaced by saving at every level advance, below).
- **Weapon switching is the top-of-glass tap** (above): the core's
  NEXT_WEAPON rotating over the owned weapons. The first ammo pickup still
  equips its weapon (the core's `addAmmo` does that when the player has only
  the knife), which is the normal path through a level.
  No free look, no cheat-code entry - the touch glass has no B key.
- **A tap in the map state returns to play** (swipe-right would too, but the
  map is drawn inside the game canvas, so a plain tap is simpler).

## Module map

- `anarch.c` - the whole port: the platform functions the core calls
  (`SFG_keyPressed`, `SFG_getMouseOffset`, `SFG_setPixel`, `SFG_playSound`,
  `SFG_setMusic`, `SFG_save`/`SFG_load`, ...), input synthesis from touch and
  PWR, the console pause menu, the bytebeat/SFX mixer over the PCM stream, and
  the virtual clock. Covered by `tests/`.
- `game.h` - the original game core with two Gyro-Tron patches, marked in
  place, both retargets for the round screen (the square canvas's corners are
  cut off by the circle): the HUD numbers moved into the visible bottom chord
  and the access cards draw above the bar, over the view's edge; the
  intro/outro story text starts a third of the way down, where the circle
  still shows the full canvas width, instead of the clipped top-left corner.
  Owns states, physics, AI, rendering, story screens. Everything else is
  upstream's, and `reference/` is the receipt. Its globals (`SFG_game`,
  `SFG_player`, `SFG_currentLevel`, the monster table) stay statics on
  purpose: upstream runs with no heap at all, and the ~3 KB of internal RAM
  they take is what the original spends on any platform.
- `raycastlib.h` - the original raycaster with two Gyro-Tron patches, both
  marked `/* Gyro-Tron: ... */` in place: a fixed bound replacing two VLAs
  (`RCL_FIXED_MAX_HITS`) and an identity fallback for `__builtin_expect`,
  because the emulator's PC build is MSVC. The xtensa build never hits either
  path differently than upstream would.
- `constants.h`, `levels.h`, `sounds.h`, `texts.h`, `palette.h` -
  original data, unmodified. All of it is `static const`, which the packer
  keeps as DATA (used in place), so the ~200 KB of levels and sprites do not
  cost play RAM. The `settings.h` knobs are picked in `anarch.c` before the
  include, upstream's intended way.
- `images.h` - the HD asset set: the same RCL 4-bit palette format as
  upstream, but with every wall texture, sprite, background and weapon
  manually upscaled from 32×32 to 64×64 (`SFG_TEXTURE_SIZE 64`, texel mask
  `0x3f`), taken from the `mods/hd` mod of the szymor/anarch fork the
  reference tree is cloned from (its `hd.diff`, images.h + one menu-layout
  line in game.h applied verbatim). The 240×240 canvas upscales each
  near-wall texel to ~15 device px with 32×32 art; the 64×64 set halves
  that, which the 466 px round screen shows as real extra detail for ~90 KB
  more package size. Rendering cost is unchanged: the raycast and sprite
  loops step over screen pixels, not texels.
- `reference/` - the cloned `szymor/anarch` tree, kept for provenance. Its
  `.c` frontends are stored as `.c.txt`: the toolkit globs every `*.c` under
  the game directory recursively, and unmodified platform frontends must not
  build. Contents are byte-identical to the clone.

## Pages

Screens log `screen=anarch_<page>` per transition (states of the core):

| page | what it shows | moves on by |
|---|---|---|
| `intro` | the story text typing out, a monster blinking below | tap or PWR: level 0 |
| `help` | the welcome wizard, four pages over the frozen core (first story hand-off, or the pause menu's HOW TO PLAY row) | tap: next page; swipe right: back; last tap: where it came from |
| `level_start` | fade through black into the level | automatic, 1.5 s |
| `playing` | first-person view, HUD, weapon | finish tile -> `win`; hp 0 -> `lose` |
| `win` | the view with a "level done" overlay | drag right: next level (saves); drag left: next (no save); on the last level tap/PWR: `outro` |
| `lose` | the death fall animation, then the view | tap or PWR: restart the level |
| `map` | the revealed level map | tap: back to `playing` |
| `outro` | the ending text | tap or PWR: `intro` again |

`menu` never appears on the watch: the pause menu is the console's (no
`screen=` line for it - it is not the game's screen).

## Save layout

One blob, key `save`, 12 bytes, exactly the core's `SFG_game.save` array
(`SFG_SAVE_SIZE`):

| byte | meaning |
|---|---|
| 0 hi nibble | level of the saved position, 0 = no position saved |
| 0 lo nibble | highest level unlocked |
| 1 | settings (bit0 SFX, bit1 music, bit2/3 shear) |
| 2 | health at the saved position |
| 3-5 | bullets / rockets / plasma ammo |
| 6-9 | total play time, little endian, 10ths of a second |
| 10-11 | total kills, little endian |

Written when a level is won and the player advances (`win` + drag right), the
way the original saves. `SFG_load` accepts only exactly 12 bytes back and
refuses anything else (returns "can't save", the core then plays fresh);
`save_blob_get == 0` means a fresh watch and leaves the defaults standing -
saving stays possible. Boot continues a saved position automatically (health
and ammo restored, best covered weapon picked); there is no continue prompt.

A sleep snapshot is not kept: `state_save`/`state_load` are NULL, so the watch
going down mid-level resumes from the last level advance, as ANARCH without an
explicit save would on real hardware.

## Tuning knobs

The port's knobs are the `#define` block at the top of `anarch.c` (upstream's
settings mechanism, no upstream file touched):

- `SFG_FPS 30` - logic and render rate; the trade that matters on the watch
  CPU. First knob to revisit if the watch runs fast.
- `SFG_RAYCASTING_SUBSAMPLE 2` - one ray per 2 columns, half the raycast work,
  4-device-px pixels after the canvas scale. The second knob.
- `SFG_SCREEN_RESOLUTION_X/Y 240` - the canvas; a 240x240 canvas at scale 2
  centred on the 466 ring covers the whole circle.
- `SFG_MOUSE_SENSITIVITY_HORIZONTAL 140` - look px to turn units; with
  `FG_LOOK_PX_PER_DEG 2.6` (both in `anarch.c`) one degree of wrist yaw is one
  degree of view turn, 466 px of turn is about 180 degrees.
- `FG_MUSIC_GAIN` / `FG_SFX_GAIN` in `anarch.c` - the PCM mix levels; the
  console's volume setting multiplies on top.

Pacing is upstream's own: `SFG_getTimeMs()` returns the console clock, and the
core's `SFG_MS_PER_FRAME` scheduler runs catch-up logic steps when rendering
cannot hold the rate, so the world never slows down - it drops frames instead,
exactly as ANARCH behaves on a slow PC. The pause menu pins the core's clock
while it is open, so resuming replays nothing.

## Test hooks

`tat_dbg` fixture commands (all through the game's own code paths):

- `stats` - `anarch_state state=<page> level=N hp=H weapon=W ammo=b,r,p kills=K unlocked=N dir=D steer=R|L|- jumps=J` (direction units, a full angle is 1024; steer is the wheel-strafe state; J counts jumps)
- `level <n>` - start level n fresh (the PLAY path)
- `godmode` - full health and ammo, all cards, the SOLUTION (the cheat code)
- `pan <px>` - feed pixels into the turn path, as a real wrist yaw would
- `walk <n>` - hold forward for the next n logic steps
- `hurt <n>` - take n base damage (the core halves it; repeated hits land it)
- `win` - step on the finish tile
- `save` / `load` - the save and load flows

`tests/run_scenarios.py` runs `tests/scenarios/*.txt` against
`tests/scenarios/goldens/`; `tests/test_save.py` proves the blob contract byte
for byte across a restart.

## Known gaps

- Watch frame rate is measured only once and coarsely: on the watch (USB,
  firmware 0.10.0), a level-start fade ran about 3.0 s wall for 1.5 s of game
  time on a build paced per-call - about 25 update+draw fps at 240x240 with
  SUBSAMPLE 2. Pacing is real time now, so the world holds its speed by
  catch-up steps; whether 25 fps feels right is an eyeball judgement.
- The intro/outro story text starts lower than upstream (round-screen
  retarget), and a story screen shows roughly six lines rather than the
  square screen's eleven.
- The map screen's revealed block can poke a corner past the bezel (a sliver
  of revealed floor at the block's lower-left is cut). Cosmetic.
- No free look, no jump helper besides
  double-tap, no cheat entry, no ANARCH menu, no per-level par times in any
  UI: each is an upstream control with no room on the glass, not a bug.
- The pause menu row set is capped by the console at four rows; the original's
  "look" (shear) setting has no row and stays at its default (off).
- Monsters wander during the win/lose animations exactly as upstream lets
  them; the pause freeze is the only place the port stops time.
- Sound is the original's 4-bit SFX and bytebeat music through the PCM stream;
  the console resamples 8 kHz. Levels (music tracks) were never checked for
  taste at `FG_MUSIC_GAIN` on a real speaker.
- Screenshots over the debug link are racy while the game renders every frame
  (some captures come back as noise); one clean capture pair verified the HUD
  and the view on the watch. Judge feel on the wrist, not over USB.
