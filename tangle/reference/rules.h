// Tangle's rules, apart from input and drawing: up to four trails on a disc, each turning at its own steer; a trail
// that runs into any line or the wall is out, and the last one left takes the round. Deterministic from a seed with a
// fixed step (tune.h), so the bots and the tests replay exactly. Panel px, y down, heading in radians (0 = right,
// growing clockwise on the glass).
#pragma once
#include <stdint.h>
#include "tune.h"

namespace tangle {
struct Player {
  float x, y, a;          // where the head is and where it heads
  float steer;            // -1..1: the turn this step, + clockwise
  float skill;            // a bot's steadiness, BOT_SKILL_MIN..1
  float way;              // a bot's last pick of its seven ways, kept unless another is clearly better
  bool alive, bot, hopped;   // hopped: this round's one hop is used
  bool remote;            // a puppet: another board moves it (place, putOut), step() leaves it alone
  uint32_t airMs, gapMs, nextGapMs, thinkMs;   // in a hop; in a hole; until the next hole; until a bot looks again
  int cell;               // the grid cell the head is in (-1 before the first)
  uint32_t outMs;         // when it went out, round ms
  uint8_t end;            // what put it out (End)
  float gx, gy;           // where its trail last stopped for a hole: the hole's first end
  float vel;              // px a second when its own (the Lab's TILT SPEED and ROLL), 0 at the round's speed
};
enum End : uint8_t { END_ALIVE, END_OWN, END_OTHER, END_WALL };   // the arena's wall; the Lab's walls are OTHER
inline const char* endName(const Player& p) {   // telemetry, the trace
  static const char* const N[] = {"alive", "own", "other", "wall"};
  return p.alive ? N[END_ALIVE] : N[p.end ? p.end : (uint8_t)END_OTHER];   // put out by its board (a puppet): another's line
}
// A line on the arena: a hole's line between the two trail ends round it, or one of the Lab's walls.
struct Seg { float x0, y0, x1, y1; };
constexpr int HOLES = 96;       // a round's holes: the Lab's walls' first (fixed), then a ring of the trails' newest
constexpr int LAB_WALLS = 32;   // four pieces of each of eight chords
constexpr int8_t WALL_OWNER = MAX_PLAYERS;   // own[] of a Lab wall's cell: everyone's line, nobody's trail
// A point a trail went through, for drawing: inked unless the head was hopping or in a hole there.
struct Ink { float x, y; bool pen; };
constexpr int INK_RING = 32;                    // a renderer reads them every frame, at most MAX_STEPS steps apart
enum FxKind : uint8_t { FX_CRASH, FX_HOP };
struct Fx { uint8_t kind, who; int16_t x, y; uint32_t ms; };
constexpr int FX_RING = 8;

struct Round {
  Player p[MAX_PLAYERS];
  float speed, turn;          // px a second and rad a second at full steer (Pace): the bots' too
  uint32_t gapMs;             // a hole's time
  bool practice;              // the Lab's: the wall stands, and it runs on until nobody is left
  uint8_t walls, fixed;       // the Lab's wall pieces, and the holes in them (hole[0..fixed))
  uint32_t trailHoles;        // holes the trails left so far (the ring after the fixed ones holds the newest)
  Seg wall[LAB_WALLS];
  Seg hole[HOLES];
  int8_t own[GRID * GRID];    // who inked each cell, -1 none
  uint16_t at[GRID * GRID];   // when, in 10 ms ticks of the round
  uint32_t ms, rng;
  int winner;                 // the last one left once over(), -1 when nobody is
  Ink ink[MAX_PLAYERS][INK_RING];
  uint32_t inked[MAX_PLAYERS];   // points pushed so far, per player (the ring holds the last INK_RING)
  Fx fx[FX_RING];
  uint32_t fxCount;
};

// A new round: player i is a bot unless human[i]. The seed decides where everyone starts and how the bots play.
void start(Round& r, uint32_t seed, const bool human[MAX_PLAYERS], const Pace& pace = {});
// The Lab's practice: player 0 and `bots` bots, the arena crossed by four chords each way 100 px apart with a hole of
// the pace's length between every two crossings, a wall that never closes, and no end until nobody is left.
void practice(Round& r, uint32_t seed, int bots, const Pace& pace);
void setPace(Round& r, const Pace& pace);   // from the next step on (a hole already open keeps its length)
// One STEP_MS: the humans' steer (-1..1) and hop taps; bots steer themselves. Nothing moves once over().
void step(Round& r, const float steer[MAX_PLAYERS], const bool hop[MAX_PLAYERS]);
int alive(const Round& r);
inline bool over(const Round& r) { return alive(r) <= (r.practice ? 0 : 1); }
float wall(const Round& r);                     // the wall's radius now
// What a round pays player i once over(): one point for each player out before it (a draw pays nothing between them).
int points(const Round& r, int i);
// A puppet's next point, from the board that moves it: the grid is marked all the way from where it was, so a gap of
// lost frames is bridged by a straight line, and the point is inked. Nothing moves once over().
void place(Round& r, int i, float x, float y, bool pen);
// Player i out now, at outMs on its own board's round clock (a puppet its board says is out, or whose board went).
void putOut(Round& r, int i, uint32_t outMs);
// Would a head at (x, y) be stopped there? The wall, or a line that is not `who`'s own newest.
bool blocked(const Round& r, float x, float y, int who);
int leader(const uint8_t* score);   // the one player with the most points, -1 on a tie
inline int holeCount(const Round& r) { return r.fixed + (int)(r.trailHoles < (uint32_t)(HOLES - r.fixed) ? r.trailHoles : HOLES - r.fixed); }

// One head's holes (telemetry, the trace, the Lab's counter): a hole is tried when the head comes within HOLE_NEAR of
// its line, and passed when it then crosses that line through the hole. Each approach counts once; a hole the head was
// near when it appeared (its own, just left) counts only once the head has been away. watch() after every step.
struct Watch { uint8_t st[HOLES]; uint32_t seen; int tried, passed; float x, y; bool set; };
enum Mark : uint8_t { MARK_TRIED = 1, MARK_PASSED = 2 };
uint8_t watch(Watch& w, const Round& r, int who);   // this step's marks
}  // namespace tangle
