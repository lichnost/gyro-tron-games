// Every number that sets how Tangle plays and steers, in one place. Panel px, seconds and milliseconds. Why each
// steering value is what it is: docs/tangle/steering.md.
#pragma once
#include <stdint.h>
#include "steer.h"

namespace tangle {
// The arena: a disc on the round glass. Trails are drawn and collide on a grid of CELL px squares.
constexpr int CX = 240, CY = 240;
constexpr float ARENA_R = 224;                  // the wall before it starts closing
constexpr int CELL = 4, GRID = 480 / CELL;      // 120 x 120 cells
constexpr int MAX_PLAYERS = 4;

// The race: a fixed 20 ms step, so a round plays the same on any frame rate and the seeded bots replay exactly.
constexpr uint32_t STEP_MS = 20, MAX_FRAME_MS = 100;
constexpr float DT = STEP_MS / 1000.0f;
constexpr float SPEED = 50;                     // px a second: the arena's width in about 9 s
constexpr float TURN = 2.1f;                    // rad a second at full steer: a circle about 48 px across (2 SPEED / TURN)
constexpr float TRAIL_HALF = 2;                 // a trail's core is 4 px wide, one cell
constexpr uint32_t SELF_GRACE_MS = 350;         // your own newest trail behind your head does not stop you
constexpr uint32_t HOP_MS = 500;                // one hop a round: over any line, leaving no trail
constexpr uint32_t GAP_MS = 640, GAP_EVERY_MS = 2400, GAP_SPREAD_MS = 1200;   // holes in every trail, now and then: 32 px long
constexpr float HOLE_PX = 32;                   // GAP_MS at SPEED: the Lab sets the length, the hole's time follows
static_assert(HOLE_PX * 1000 / SPEED == GAP_MS, "the hole's time is its length at the speed");
constexpr float HOLE_NEAR = 20;                 // a head this close to a hole's line has tried it (telemetry, the Lab)
constexpr float SPAWN_R = 150;                  // where the players start, a quarter turn apart

// The wall closes from WALL_AT_MS to WALL_END_MS, down to WALL_MIN, so no round stalls.
constexpr uint32_t WALL_AT_MS = 15000, WALL_END_MS = 35000;
constexpr float WALL_MIN = 70;

// A match: rounds until one player alone has WIN_POINTS. A round pays a point for each player you outlast (the last
// one left gets 3), so a player who never wins a round still sees the score move.
constexpr int WIN_POINTS = 10;
constexpr uint32_t COUNT_MS = 1500;             // 3, 2, 1 before a round: hold the board as you'll play it
constexpr uint32_t COUNT_MAX_MS = 3000;         // a board that never holds still starts anyway after this
constexpr uint32_t NEUTRAL_FROM_END_MS = 500;   // straight ahead is taken from the count's last half second
constexpr float NEUTRAL_MAX_DEG = 18;           // and stays this close to level on the steering axis
constexpr uint32_t HINT_MS = 1500;              // "HOP USED", "HOLD TO LEAVE" after a tap that did nothing
constexpr uint32_t OVER_MS = 2600;              // the round's result, then the next round
constexpr uint32_t OVER_CARD_MS = 600;          // the crash shows on its own first, then the result card over it
constexpr int FAST_FORWARD = 3;                 // once you are out, the bots finish the round this many times faster
constexpr int SKIP_FORWARD = 12;                // and this many after a tap
// Touch steering (the Lab's control, then solo rounds if kept): a drag from where the finger went down is a
// tip of the board, in degrees; no hop.
constexpr float TOUCH_PX_PER_DEG = 0.5f;        // logical px a degree: a drag of FULL TILT / 2 px (11 px, 4 mm) is full
// The Lab: a practice crash starts over this soon; a knob's button held repeats; USE THESE's card shows this long.
constexpr uint32_t LAB_RESTART_MS = 900, REPEAT_AFTER_MS = 450, REPEAT_MS = 110, NOTE_MS = 4000;
// A practice round never closes its wall: it starts over before rules.cpp's tick (10 ms in 16 bits) wraps at 655 s.
constexpr uint32_t LAB_ROUND_MAX_MS = 600000;
constexpr int MAX_STEPS = 24;                   // steps a frame at most: under INK_RING, so every line gets drawn

// Bots: every THINK_MS each looks down seven ways for the longest clear run.
constexpr uint32_t BOT_THINK_MS = 80;
constexpr float BOT_LOOK = 130, BOT_STEP = 5;
constexpr float BOT_SKILL_MIN = 0.85f;

// Steering by tilt (docs/tangle/steering.md): the tilt in degrees from how the board was held at the round's start
// sets the turn rate (rate control), through a dead zone and an expo curve. A wheel turns about the screen's normal;
// a hand tips the right edge down to turn right.
constexpr float STEER_DEAD_DEG = 2.5f;          // filtered tremor stays under it
constexpr float STEER_FULL_DEG = 22;            // full turn: a comfortable wrist
constexpr float STEER_EXPO = 0.35f;             // fine near the middle, quick near full
// A hold within FOLLOW_DEG of straight ahead is drifting, not steering: straight ahead follows it over FOLLOW_SEC
// (the count's half second can catch the hand's sway and the sensor's slow bias a few degrees off; chaos "hand" room).
constexpr float FOLLOW_DEG = 4, FOLLOW_SEC = 6;
constexpr float POINT_EASE_DEG = 25;            // hand grip: within this of the way tipped, the turn eases off
// The smoother after the spike median (os/steer.h, a One Euro filter): its cutoff while still, and how fast it opens
// for a quick turn.
constexpr float STEER_MIN_HZ = 1.5f;            // Hz: tremor and noise gone while the board is still
constexpr float STEER_BETA = 0.006f;            // Hz per mg/s: a flick gets through at once
constexpr steer::Feel FEEL{STEER_DEAD_DEG, STEER_FULL_DEG, STEER_EXPO, STEER_MIN_HZ, STEER_BETA};

// What a round runs at. Every round carries its own (rules.h's Round), so the bots and a replay use the same: the
// defaults on the title, in demo mode and in every round together (every board alike); the board's Lab choice in solo.
struct Pace {
  float speed = SPEED, hole = HOLE_PX, turn = TURN;
  uint32_t gapMs() const { return (uint32_t)(hole * 1000 / speed / STEP_MS + 0.5f) * STEP_MS; }   // whole steps
};
// How a player steers: by the grip at the count (the game's way), always the hand's tip toward a way on the screen,
// always the wheel's roll, or a finger held on the left or right of the glass (the hop then a tap in the middle).
// Two trials in the Lab (a board playtest: "the tilt should set the speed, as with a marble"): TILT SPEED turns as TILT
// POINT and the tip's size sets the speed too; TILT ROLL is a marble, the tip pushes and friction slows it.
enum Control : uint8_t { BY_GRIP, TILT_POINT, TILT_WHEEL, TILT_SPEED, TILT_ROLL, TOUCH, CONTROLS };
constexpr float CRAWL = 12;                     // px a second: TILT SPEED and ROLL held level still grow the trail
constexpr float ROLL_ACC = 120;                 // px a second squared: TILT ROLL's push at full tilt
// The board's choice (the Lab), for solo rounds: kept in RAM until RESET or a restart, never saved.
struct Tune {
  Pace pace;
  steer::Feel feel = FEEL;
  uint8_t control = BY_GRIP;
};
}  // namespace tangle
