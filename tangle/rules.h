// Tangle's rules, apart from input and drawing: up to four trails on a disc, each turning at its own steer; a
// trail that runs into any line or the wall is out, and the last one left takes the round. A verbatim port of
// the original's rules.h/rules.cpp (the Lab's practice rounds and the together puppets are not ported).
// Deterministic from a seed with a fixed step, so the bots and the tests replay exactly. Panel px, y down,
// heading in radians (0 = right, growing clockwise on the glass).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "tune.h"

enum { TG_END_ALIVE, TG_END_OWN, TG_END_OTHER, TG_END_WALL };

typedef struct {
    float x, y, a;      // where the head is and where it heads
    float steer;        // -1..1: the turn this step, + clockwise
    float skill;        // a bot's steadiness, BOT_SKILL_MIN..1
    float way;          // a bot's last pick of its seven ways, kept unless another is clearly better
    bool alive, bot, hopped;
    uint32_t airMs, gapMs, nextGapMs, thinkMs;
    int cell;
    uint32_t outMs;
    uint8_t end;
    float gx, gy;      // where its trail last stopped for a hole: the hole's first end
} TgPlayer;

#define TG_HOLES 96
#define TG_INK_RING 32
#define TG_FX_RING 8
enum { TG_FX_CRASH, TG_FX_HOP };

typedef struct { float x0, y0, x1, y1; } TgSeg;
typedef struct { float x, y; bool pen; } TgInk;
typedef struct { uint8_t kind, who; int16_t x, y; uint32_t ms; } TgFx;

typedef struct {
    TgPlayer p[TG_MAX_PLAYERS];
    float speed, turn;
    uint32_t gapMs;
    uint32_t trailHoles;
    TgSeg hole[TG_HOLES];
    int8_t own[TG_GRID * TG_GRID];   // who inked each cell, -1 none
    uint16_t at[TG_GRID * TG_GRID];  // when, in 10 ms ticks of the round
    uint32_t ms, rng;
    int winner;              // the last one left once over(), -1 when nobody is
    TgInk ink[TG_MAX_PLAYERS][TG_INK_RING];
    uint32_t inked[TG_MAX_PLAYERS];
    TgFx fx[TG_FX_RING];
    uint32_t fxCount;
} TgRound;

// A new round: player i is a bot unless human[i]. The seed decides where everyone starts and how the bots play.
void tg_start(TgRound *r, uint32_t seed, const bool *human);
// One STEP_MS: the humans' steer (-1..1) and hop taps; bots steer themselves. Nothing moves once over().
void tg_step(TgRound *r, const float *steer, const bool *hop_tap);
int tg_alive(const TgRound *r);
static inline bool tg_over(const TgRound *r) { return tg_alive(r) <= 1; }
float tg_wall(const TgRound *r);   // the wall's radius now
// What a round pays player i once over(): one point for each player out before it.
int tg_points(const TgRound *r, int i);
// Would a head at (x, y) be stopped there? The wall, or a line that is not `who`'s own newest.
bool tg_blocked(const TgRound *r, float x, float y, int who);
int tg_leader(const uint8_t *score);   // the one player with the most points, -1 on a tie
