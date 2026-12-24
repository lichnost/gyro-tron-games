# SOUND: TOWER

The sound concept. The device has `tone()` with square, triangle and noise waves, six
voices mixing - no audio files - so every sound here is described, not recorded. A
`tone1()` wrapper (the duckhunt pattern) builds the `tat_tone_t`.

## Identity
Dry, chattery, warm - a typewriter's keys, a dropped crate, a kettle's hiss. A
frontier outpost radio, not an arcade cabinet.

## Rules
The explosion is the loudest event. At most two combat sounds at once (the mixer takes
six, but more reads as mush). ATTRACT, the pause menu and banners are silent - the
silence is what makes the next shot land. No music; the wave-clear arpeggio is the
only melody.

## Sound list

| Event | Object | Character in words | Duration | Priority | Variations | Paired visual | Starting tone | State |
|---|---|---|---|---|---|---|---|---|
| Gun shot | gun | a dry chatter that dies in a blink | 50 ms | 2 | none | muzzle flash + tracer | square 520->180 Hz, 0.5 vol | PLAY, per shot |
| Cannon shot | cannon | a deep thump with a gravel tail | 180 ms | 1 | none | shell + recoil | triangle 110->40 Hz, 0.8 vol + noise 0.3 | PLAY, per shell |
| Explosion | cannon hit / bomber death | a fat boom with a low rumble underneath | 220 ms | 1 | none | blast frames + ring | noise 400->80 Hz, 0.9 vol + triangle 100->45 Hz, 0.75 vol | PLAY |
| Enemy hit | any | a short dry tick | 30 ms | 3 | pitch 900/700 (brute) | white flash on target | square 900 Hz, 0.3 vol | PLAY |
| Base damage | base | a harsh buzz that sags | 300 ms | 1 | none | red ring + shake | square 150->70 Hz, 0.5 vol | PLAY |
| Spawn | enemy | a quiet blip that climbs | 120 ms | 4 | none | spawn ripple | triangle 200->600 Hz, 0.25 vol | PLAY |
| Wave clear | banner | three notes climbing, like a question answered | 3x120 ms | 1 | none | banner | triangle C5-E5-G5, 0.5 vol, delay_ms chaining | WAVE_CLEAR |
| Level clear | banner | four notes that ring out, the last one held | 4x140 ms | 1 | none | banner | triangle C5-E5-G5-C6 | LEVEL_CLEAR |
| Game over | banner | three notes falling, each heavier | 3x200 ms | 1 | none | banner | square 392->262->196, 0.45 vol | GAME_OVER |
| Weapon select | rack | a clean click | 25 ms | 2 | none | white panel frame | square 1000 Hz, 0.35 vol | PLAY |
| Cannon empty | cannon | a dry click, lower - the latch of an empty box | 30 ms | 3 | none | panel dim flash | square 200 Hz, 0.3 vol | PLAY, empty rack |
| Gun overheat | gun | a tired steam hiss | 250 ms | 3 | none | heat bar full, red | noise 500->200 Hz, 0.4 vol | PLAY |

The arpeggios chain three (four) `tone1()` calls with `delay_ms` offsets, the duckhunt
way. All combat sounds gate on `T->volume()` returning > 0 implicitly - tone() already
follows the console setting.

Balance was checked by rendering this table procedurally (square/triangle/noise sweeps,
the console's own math) and comparing RMS: squares read louder than noise at the same
peak volume, which is why the explosion carries a triangle body under its noise burst
and the square-wave alarms sit below it.
