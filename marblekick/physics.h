// The marble: tilt to acceleration, rolling on felt, bouncing off pegs (still or moving), rails, the home
// knob and the rim (open in the goal's mouth, wherever the goal is on the rim), dropping into holes, picking
// up stars, and the goal. A verbatim port of the original's physics.cpp - same constants, same order of work,
// same fixed MK_STEP_MS substep - so the recorded level solutions replay against it unchanged. No drawing,
// and no tilt source of its own: the caller hands in the acceleration.
//
// Floats in PANEL px from the tray's center (+y down): the original's world, which the drawing scales onto
// the round canvas. At MK_V_MAX the ball moves 3 px a substep, and the thinnest thing it can hit, a rail or
// a 7 px peg, is 27 px from the ball's center at contact, so it cannot pass through anything.
//
// Everything that moves (defenders, the keeper, the goal) follows the level's own clock, ms: it starts at the
// first substep with a real tilt (past the dead zone) and then runs on, through a drop into a hole too. So
// nothing moves until the kid starts.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "calib.h"
#include "levels.h"
#include "tune.h"

#define MK_PITCH_R 188   // the felt's edge: the inside of the tray's wall
#define MK_BALL_R 20     // 40 px: about 4.5 mm on the original's glass, big enough to follow
#define MK_POST_R 7      // the brass goalposts, either side of the gap, set into the wall just clear of the felt
#define MK_POST_RING (MK_PITCH_R + MK_POST_R + 1)   // they mark the mouth; nothing bumps into them
#define MK_KNOB_Y 195
#define MK_KNOB_R 30     // the home knob sits on the wall at the bottom, and the ball bumps it
#define MK_RAIL_R 8      // a rail's half thickness
#define MK_STAR_R 12     // a star is picked up when the ball's center comes this close plus BALL_R
#define MK_HOLE_IN 4     // the ball drops in when its center is this far inside a hole's rim (and slow enough)

typedef struct { float x, y; } MkVec;

typedef struct {
    const MkLevel *level;
    MkVec p, v;
    bool goal;        // crossed the rim inside the mouth: nothing moves any more
    bool started;     // the level's clock is running (the first real tilt)
    uint32_t ms;      // the level's clock
    uint8_t stars;    // bit i: the level's star i picked up
    uint16_t sinkMs;  // in a hole for this long (0: not); back at the start after RESPAWN_MS
    MkVec hole;       // where it dropped in
} MkBall;

// The tilt away from the kid's neutral (mk_from) through the dead zone and the clamp (tune.h): panel px/s^2.
MkVec mk_tilt_accel(MkTilt t);

float mk_goal_angle(const MkLevel *l, uint32_t ms);        // radians clockwise from the top
MkVec mk_peg_at(const MkLevel *l, const MkPeg *p, uint32_t ms);   // a peg's center now
MkVec mk_post_at(const MkLevel *l, int side, uint32_t ms); // side -1 left, +1 right, seen from inside facing the goal
MkVec mk_mouth_at(const MkLevel *l, uint32_t ms);          // the middle of the goal's mouth, on the rim
bool mk_in_gap(const MkLevel *l, MkVec p, uint32_t ms);    // in the goal's mouth: toward it, the center clear of each post
MkBall mk_start(const MkLevel *l);
void mk_step(MkBall *b, MkVec accel);                      // one MK_STEP_MS substep
static inline bool mk_sinking(const MkBall *b) { return b->sinkMs > 0; }
int mk_star_count(uint8_t bits);
