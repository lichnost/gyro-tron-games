// Tilt FC's rules: two a side plus a keeper each on a street court, first to three or three minutes. A
// verbatim port of the original's match.cpp/match.h - no drawing, a fixed FC_STEP_MS step and a seeded
// random source, so whole matches play as they happen on the glass, and a scripted bot (FC_AUTOPLAY in
// tiltfc.c) replays them deterministically.
//
// Teal (the kid's team) defends the bottom goal and attacks the top one; coral the other way round. The kid
// always steers one teal outfield player (`control`): the one with the ball, the one a teal pass is heading
// to, or else the one nearer the ball. Tilt sets his direction (never his speed); a tap passes or shoots
// with the ball (aim: the tilt, or where he faces) and slides for it without. Everyone else plays
// themselves: the other teal player gets open or marks, the coral pair press the ball and stand in the
// passing lane, the keepers cover the shot. Touching the ball an opponent is carrying knocks it loose;
// nobody falls, there are no fouls.
//
// Positions are PANEL px from the middle of the court, +y down (tiltfc.c draws them where they are).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "tune.h"

typedef struct { float x, y; } FcVec;
enum { FC_TEAL, FC_CORAL };
#define FC_PLAYERS 6     // 0-1 teal outfield, 2 teal keeper, 3-4 coral outfield, 5 coral keeper
#define FC_TEAL_KEEPER 2
#define FC_CORAL_KEEPER 5

static inline int fc_team_of(int i) { return i < 3 ? FC_TEAL : FC_CORAL; }
static inline bool fc_is_keeper(int i) { return i == FC_TEAL_KEEPER || i == FC_CORAL_KEEPER; }

// The court: a rectangle with round corners that fits the round glass, a goal in the middle of each end. It
// sits a little below the canvas's middle, so the crown at 12 o'clock stays clear of the top net.
#define FC_HALF_W 150.0f
#define FC_HALF_H 176.0f
#define FC_CORNER_R 56.0f
#define FC_GOAL_HALF 50.0f
#define FC_NET_DEPTH 22.0f
#define FC_PLAYER_R 16.0f
#define FC_BALL_R 7.0f
#define FC_KEEPER_Y (FC_HALF_H - FC_PLAYER_R - 2)
#define FC_FOOT (FC_PLAYER_R + FC_BALL_R - 2)

typedef struct {
    FcVec p, v, face;      // where, how fast, and which way he looks (a unit vector)
    uint16_t coolMs;       // cannot touch the ball (just kicked it, or just lost it)
    uint16_t slideMs, slowMs;   // sliding for the ball; getting up after a slide that won nothing
} FcPlayer;

typedef struct {
    FcVec p, v;
    int8_t owner;      // carried by this player, or -1: loose
    int8_t passTo;     // loose and on its way to this player, or -1
    int8_t kicker;     // who touched it last
    uint32_t heldMs;   // how long its owner has had it, or how long it has been loose
} FcBall;

enum { FC_GIFT_WAITING, FC_GIFT_FLYING, FC_GIFT_USED };

typedef struct {
    FcPlayer pl[FC_PLAYERS];
    FcBall ball;
    uint8_t score[2];   // by Team
    int8_t control;     // the teal outfield player the kid steers
    int8_t scored;      // the team that just scored (the match waits for fc_kickoff), or -1
    bool ownGoal;       // that goal went into teal's own goal off a teal touch: no cheer for it
    uint8_t level;      // difficulty, 0..FC_LEVELS-1 (tune.h)
    uint8_t rung;       // 1..FC_RUNGS: a step below level 0 (tune.h), or 0
    bool over;          // the clock ran out
    bool kickoffOn;     // a kickoff still on: the ball not yet off the spot (nor KICKOFF_WAIT_MS gone by)
    FcVec spot;         // where the last kickoff or dead-ball drop put the ball (the centre for a kickoff)
    FcVec stillAt;      // where the ball has stayed (within STILL_PX)...
    uint32_t stillMs;   // ...for this long, kickoffs not counted: DEAD_BALL_MS makes it a dead ball
    uint32_t ms;        // time played (the clock)
    uint32_t rng;       // the coral players' coin flips and aim errors, and each shot's keeper reaction
    bool teach;         // the teaching round (tune.h): gentler coral, no goal against before TEACH_SAFE_MS
    uint8_t gift;       // teach: the kid's first shot on target goes in
    bool leading;       // teach: the kid's player carries the ball on a tip up the court, so coral give way
    uint16_t reactMs;   // how much slower than his best the keeper is to react to the ball in the air
} FcMatch;

// What a kick along a direction would do: shoot at a spot in the goal, pass to a teammate, roll the ball
// ahead, or (the kid's, up to level 0) punt it at the goal's middle when none of the others fits.
enum { FC_KICK_ROLL, FC_KICK_PASS, FC_KICK_SHOOT, FC_KICK_PUNT };
typedef struct {
    uint8_t kind;
    int8_t to;    // PASS: the teammate
    FcVec at;     // where the ball is sent (SHOOT: on the goal line, inside the posts)
    bool gift;    // the teaching round's first shot on target: it goes in
} FcKick;

FcMatch fc_start(uint8_t level, uint32_t seed, bool teach, uint8_t rung);   // 0-0, teal to kick off
void fc_kickoff(FcMatch *m, int team);      // everyone back in place, `team` on the ball; clears `scored`
FcVec fc_heading(FcVec tilt);               // the tilt's direction (a unit vector) past the dead zone, else (0, 0)
FcVec fc_aim_dir(const FcMatch *m, FcVec tilt);   // the kid's aim: the tilt past the dead zone, else where he faces
FcKick fc_aim(const FcMatch *m, int who, FcVec dir);   // a kick from `who` along the unit vector `dir`
FcKick fc_kid_kick(const FcMatch *m, FcVec tilt);      // what a tap by the kid's player would do now (with the ball)
void fc_step(FcMatch *m, FcVec tilt, bool tap);   // one FC_STEP_MS; tilt from fc_from (milli-g), tap: pressed this step

static inline bool fc_time_up(const FcMatch *m) { return m->ms >= FC_MATCH_MS; }
static inline bool fc_finished(const FcMatch *m) {
    return m->over || m->score[FC_TEAL] >= FC_GOALS_TO_WIN || m->score[FC_CORAL] >= FC_GOALS_TO_WIN || fc_time_up(m);
}
