// Tilt FC's feel and difficulty: every number a playtest on the device might retune, ported as is from the
// original's tune.h. Distances are PANEL px (480 across the original's glass), speeds px/s, times ms unless
// named otherwise: the rules run in that world unchanged, and only the drawing scales it onto the round
// 233x233 canvas (FC_K in tiltfc.c).
#pragma once

#define FC_DEAD_MG 87   // ~5 degrees: a resting hand's wobble moves nothing

// The match.
#define FC_GOALS_TO_WIN 3          // first to three...
#define FC_MATCH_MS 180000u        // ...or three minutes of play, whichever comes first
#define FC_EXTRA_MS 10000u         // at the whistle, a teal attack still on plays on this long at most
#define FC_STEP_MS 10              // fixed rules step: the frame rate never changes the game
#define FC_MAX_FRAME_MS 100        // a stalled frame catches up at most this much
#define FC_KICKOFF_MS 2400u        // the Kickoff page's 3-2-1: 0.8 s a digit, time for a 6-year-old to read it
#define FC_KICKOFF_WAIT_MS 3000u   // at a teal kickoff coral wait outside the circle until the ball moves
#define FC_CIRCLE_R 50.0f          // the centre circle
#define FC_DEAD_BALL_MS 3000u      // a ball nobody has moved more than STILL_PX for this long is a dead ball
#define FC_STILL_PX 20.0f
#define FC_DROP_X 60.0f
#define FC_DROP_Y 80.0f            // that spot is no further out than this
#define FC_GOAL_MS 2000u           // the Goal page moves on by itself after this
#define FC_FT_READY_MS 1500u       // the Full time page shows the result this long before its go sign works

// Your team. The kid's player turns on the spot (direction is the tilt); the others steer with some weight.
#define FC_RUN_SPEED 140.0f
#define FC_MATE_SPEED 125.0f
#define FC_PASS_SPEED 300.0f
#define FC_SHOT_SPEED 400.0f
#define FC_ROLL_SPEED 190.0f
#define FC_SHOOT_RANGE 125.0f
#define FC_CONE_DEG 30.0f
#define FC_SLIDE_SPEED 250.0f
#define FC_SLIDE_MS 300u
#define FC_SLOW_MS 500u
#define FC_SLOW_SPEED 40.0f
#define FC_SWITCH_MARGIN 30.0f

// Them, by difficulty level (0 = the first above the rungs below; save.h `settle` moves it).
#define FC_LEVELS 5
static const struct FcCoral {
    float speed, accel;
    float keeperSpeed;
    uint32_t keeperReactMs;
    float shotSpeed, shotMiss;
} FC_CORAL_AT[FC_LEVELS] = {
    {93, 329, 97, 57, 285, 37},
    {98, 428, 102, 43, 295, 18},
    {103, 527, 107, 29, 305, 14},
    {109, 626, 112, 15, 314, 11},
    {113, 680, 116, 1, 324, 10},
};
#define FC_REACT_SPREAD_MS 220u
#define FC_TEAL_KEEPER_SPEED 100.0f
#define FC_TEAL_KEEPER_REACT_MS 40u
#define FC_KEEPER_REACH 0.0f
#define FC_AI_SHOOT_RANGE 105.0f
#define FC_AI_HOLD_MS 6000u

// The teaching round: the match cannot be lost in its first TEACH_SAFE_MS and coral play below level 0.
static const struct FcCoral FC_TEACH_CORAL = {88, 230, 92, 71, 260, 28};
#define FC_TEACH_SAFE_MS 45000u
#define FC_TEACH_ZONE_Y (176 / 3.0f)
#define FC_TEACH_PASS_MS 1500u
#define FC_TEACH_UP_DEG 30.0f
#define FC_TEACH_NEAR 120.0f
#define FC_TEACH_ASIDE_X 100.0f

// The two rungs between the teaching round and level 0: a kid without a save starts on the first, and losses
// by two or more lead back down to them.
#define FC_RUNGS 2
static const struct FcCoral FC_RUNG_CORAL[FC_RUNGS] = {
    {89, 230, 25, 650, 268, 28},
    {91, 280, 25, 450, 282, 24},
};
#define FC_PUNT_MISS 20.0f

// The ball.
#define FC_BALL_DRAG 0.9f
#define FC_BALL_FRICTION 25.0f
#define FC_BALL_BOUNCE 0.55f
#define FC_KNOCK_SPEED 100.0f
#define FC_KICK_COOL_MS 250u
#define FC_LOSE_MS 500u
#define FC_PASS_MS 1500u
#define FC_KEEPER_HOLD_MS 900u
#define FC_KEEPER_ROOM 80.0f
