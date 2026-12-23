// Tilt FC's feel and difficulty: every number a playtest on the device might retune, in the same spirit as Marble
// Kick's tune.h. Distances are panel px (480 across the glass), speeds px/s, times ms unless named otherwise.
// host/test_tiltfc.cpp holds the balance to account: a greedy player must score clearly less than one who passes, a
// player who does nothing must not be scored on in a hurry. Retune, then run `make test`.
#pragma once
#include <stdint.h>

namespace fc {
// Tilt, milli-g away from the kid's own neutral (tilt::from). Past the dead zone it sets the direction only: players
// run at one fixed speed, so there is no "full tilt".
constexpr int DEAD_MG = 87;   // ~5 degrees: a resting hand's wobble moves nothing

// The match.
constexpr int GOALS_TO_WIN = 3;          // first to three...
constexpr uint32_t MATCH_MS = 180000;    // ...or three minutes of play, whichever comes first
constexpr uint32_t EXTRA_MS = 10000;     // at the whistle, a teal attack still on plays on this long at most
constexpr int STEP_MS = 10;              // fixed rules step: the frame rate never changes the game
constexpr int MAX_FRAME_MS = 100;        // a stalled frame catches up at most this much
constexpr uint32_t KICKOFF_MS = 2400;    // the Kickoff page's 3-2-1: 0.8 s a digit, time for a 6-year-old to read it
constexpr uint32_t KICKOFF_WAIT_MS = 3000;   // at a teal kickoff coral wait outside the circle until the ball moves, this long at most
constexpr float CIRCLE_R = 50;           // the centre circle
constexpr uint32_t DEAD_BALL_MS = 3000;  // a ball nobody has moved more than STILL_PX for this long is a dead ball:
constexpr float STILL_PX = 20;           // the kid's side restarts with it at the nearest open spot (match.cpp `deadBall`)
constexpr float DROP_X = 60, DROP_Y = 80;   // that spot is no further out than this: coral's circle round it stays on the
                                            // court, and the goal out of the kid's SHOOT_RANGE (a restart, not a chance)
constexpr uint32_t GOAL_MS = 2000;       // the Goal page moves on by itself after this
constexpr uint32_t FT_READY_MS = 1500;   // the Full time page shows the result this long before its go sign works

// Your team. The kid's player turns on the spot (direction is the tilt); the others steer with some weight.
constexpr float RUN_SPEED = 140;         // the controlled player, with or without the ball
constexpr float MATE_SPEED = 125;        // teal players the kid is not steering
constexpr float PASS_SPEED = 300, SHOT_SPEED = 400, ROLL_SPEED = 190;
constexpr float SHOOT_RANGE = 125;       // the goal's middle this close and in the cone: a tap shoots
constexpr float CONE_DEG = 30;           // a tap passes to a teammate within this many degrees of the aim
constexpr float SLIDE_SPEED = 250;       // a tap without the ball: a slide this fast...
constexpr uint32_t SLIDE_MS = 300;       // ...this long, and if it wins nothing,
constexpr uint32_t SLOW_MS = 500;        // half a second at SLOW_SPEED to get up again: a missed tackle's only cost
constexpr float SLOW_SPEED = 40;
constexpr float SWITCH_MARGIN = 30;      // control moves to the other player only when he is this much nearer the ball

// Them, by difficulty level (0 = the first above the rungs below; save.h `settle` moves it).
constexpr int LEVELS = 5;
struct Coral {
  float speed, accel;       // outfield players, under RUN_SPEED: outrun them; how fast they turn: a sidestep beats a slow one
  float keeperSpeed;        // their keeper, across the goal
  uint32_t keeperReactMs;   // before he moves for a shot, plus...
  float shotSpeed, shotMiss;   // their shots, slower than the kid's; px of random aim error
};
constexpr Coral CORAL_AT[LEVELS] = {
    {93, 329, 97, 57, 285, 37},
    {98, 428, 102, 43, 295, 18},
    {103, 527, 107, 29, 305, 14},
    {109, 626, 112, 15, 314, 11},
    {113, 680, 116, 1, 324, 10},
};
constexpr uint32_t REACT_SPREAD_MS = 220;   // ...up to this much more, a new draw every shot: a save is a chance
constexpr float TEAL_KEEPER_SPEED = 100;  // the kid's keeper does not get better with the level: they do
constexpr uint32_t TEAL_KEEPER_REACT_MS = 40;
constexpr float KEEPER_REACH = 0;       // px a keeper's catch reaches past touching (less: he has to be right there)
constexpr float AI_SHOOT_RANGE = 105;    // coral shoot once this close to the goal's middle...
constexpr uint32_t AI_HOLD_MS = 6000;    // ...or after holding the ball this long: their attacks end

// The teaching round (AppEnter::teach due, and every match in demo mode): the match cannot be lost in its first
// TEACH_SAFE_MS and coral play below level 0. Never a level of its own: the save's `level` stays 0..LEVELS-1.
constexpr Coral TEACH_CORAL = {88, 230, 92, 71, 260, 28};   // about a step under level 0; its shots a little softer still
constexpr uint32_t TEACH_SAFE_MS = 45000;   // coral do not shoot before this much of the clock has gone
constexpr float TEACH_ZONE_Y = 176 / 3.0f;  // after it they shoot only from past here: the last third of the court
constexpr uint32_t TEACH_PASS_MS = 1500;    // a coral carrier who may not shoot passes after about this long
constexpr float TEACH_UP_DEG = 30;          // a tip this near straight up the court leads to the goal's mouth
constexpr float TEACH_NEAR = 120;           // this close to the goal line it slows to SLOW_SPEED until the first goal
constexpr float TEACH_ASIDE_X = 100;        // and coral's two stand this far out to let him through

// The two rungs between the teaching round and level 0: a kid without a save starts on the first, and losses by two or
// more lead back down to them. Own goals do not count here either. Never levels of their own: the save's
// `level` stays 0 on them, `rung` says which. Their keeper is the steep knob: slow across the goal and late to a shot, he lets
// in a kid who aims at its middle; at level 0 he lets in almost nothing.
constexpr int RUNGS = 2;
constexpr Coral RUNG_CORAL[RUNGS] = {
    {89, 230, 25, 650, 268, 28},
    {91, 280, 25, 450, 282, 24},
};
constexpr float PUNT_MISS = 20;   // a punt (up to level 0) lands this far beside the goal's middle at most: always
                                  // at the middle, it always went to the keeper

// The ball.
constexpr float BALL_DRAG = 0.9f;        // 1/s
constexpr float BALL_FRICTION = 25;      // px/s^2: a slow ball comes to rest
constexpr float BALL_BOUNCE = 0.55f;     // off the court's walls
constexpr float KNOCK_SPEED = 100;       // a tackled ball squirts away this fast
constexpr uint32_t KICK_COOL_MS = 250;   // the kicker cannot touch his own kick for this long
constexpr uint32_t LOSE_MS = 500;        // nor can a player who was just tackled
constexpr uint32_t PASS_MS = 1500;       // a pass's receiver runs to meet it for at most this long
constexpr uint32_t KEEPER_HOLD_MS = 900; // a keeper holds a caught ball this long, then throws it out
constexpr float KEEPER_ROOM = 80;        // and nobody from the other team comes closer to him meanwhile
}  // namespace fc
