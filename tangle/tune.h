// Every number that sets how Tangle plays and steers, in one place, ported as is from the original's tune.h.
// Panel px (480 across the original's glass), seconds and milliseconds: the rules run in that world unchanged,
// and the drawing scales it onto the round 233x233 canvas.
#pragma once

// The arena: a disc. Trails are drawn and collide on a grid of CELL px squares.
#define TG_CX 240.0f
#define TG_CY 240.0f
#define TG_ARENA_R 224.0f      // the wall before it starts closing
#define TG_CELL 4
#define TG_GRID (480 / TG_CELL)   // 120 x 120 cells
#define TG_MAX_PLAYERS 4

// The race: a fixed 20 ms step, so a round plays the same on any frame rate and the seeded bots replay exactly.
#define TG_STEP_MS 20u
#define TG_MAX_FRAME_MS 100u
#define TG_DT (TG_STEP_MS / 1000.0f)
#define TG_SPEED 50.0f         // px a second: the arena's width in about 9 s
#define TG_TURN 2.1f           // rad a second at full steer: a circle about 48 px across
#define TG_TRAIL_HALF 2.0f     // a trail's core is 4 px wide, one cell
#define TG_SELF_GRACE_MS 350u  // your own newest trail behind your head does not stop you
#define TG_HOP_MS 500u         // one hop a round: over any line, leaving no trail
#define TG_GAP_EVERY_MS 2400u
#define TG_GAP_SPREAD_MS 1200u
#define TG_HOLE_PX 32.0f
#define TG_HOLE_NEAR 20.0f
#define TG_SPAWN_R 150.0f

// The wall closes from WALL_AT_MS to WALL_END_MS, down to WALL_MIN, so no round stalls.
#define TG_WALL_AT_MS 15000u
#define TG_WALL_END_MS 35000u
#define TG_WALL_MIN 70.0f

// A match: rounds until one player alone has WIN_POINTS. A round pays a point for each player you outlast
// (the last one left gets 3), so a player who never wins a round still sees the score move.
#define TG_WIN_POINTS 10
#define TG_COUNT_MS 1500u          // 3, 2, 1 before a round: hold the board as you'll play it
#define TG_COUNT_MAX_MS 3000u      // a board that never holds still starts anyway after this
#define TG_NEUTRAL_FROM_END_MS 500u
#define TG_NEUTRAL_MAX_DEG 18.0f
#define TG_HINT_MS 1500u
#define TG_OVER_MS 2600u           // the round's result, then the next round
#define TG_OVER_CARD_MS 600u       // the crash shows on its own first, then the result card over it
#define TG_FAST_FORWARD 3          // once you are out, the bots finish the round this many times faster
#define TG_SKIP_FORWARD 12         // and this many after a tap
#define TG_MAX_STEPS 24            // steps a frame at most: under the ink ring, so every line gets drawn

// Bots: every THINK_MS each looks down seven ways for the longest clear run.
#define TG_BOT_THINK_MS 80u
#define TG_BOT_LOOK 130.0f
#define TG_BOT_STEP 5.0f
#define TG_BOT_SKILL_MIN 0.85f

// Steering by tilt: the tilt in degrees from how the board was held at the round's start sets the turn rate
// (rate control), through a dead zone and an expo curve. A wheel turns about the screen's normal; a hand tips
// the right edge down to turn right.
#define TG_STEER_DEAD_DEG 2.5f
#define TG_STEER_FULL_DEG 22.0f
#define TG_STEER_EXPO 0.35f
#define TG_FOLLOW_DEG 4.0f
#define TG_FOLLOW_SEC 6.0f
#define TG_POINT_EASE_DEG 25.0f
#define TG_STEER_MIN_HZ 1.5f
#define TG_STEER_BETA 0.006f
#define TG_FLAT_MG 350.0f
#define TG_HELD_MG 50.0f
#define TG_REGRIP_HAND_MG 350.0f
#define TG_REGRIP_WHEEL_MG 940.0f
#define TG_WHEEL_GRIP_MG 650.0f   // steer::grip: a neutral with this much in-plane gravity is a wheel
#define TG_HOLD_MS 300u           // steer::Neutral: the hold the count's ring reads
