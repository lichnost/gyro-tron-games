#include "rules.h"
#include <math.h>
#include <string.h>
#include <algorithm>

namespace tangle {
namespace {
constexpr float PI = 3.14159265f;
float rnd(Round& r) { r.rng = r.rng * 1664525u + 1013904223u; return (r.rng >> 8) * (1.0f / 16777216.0f); }
int cellOf(float x, float y) {
  const int cx = (int)floorf(x / CELL), cy = (int)floorf(y / CELL);
  return cx < 0 || cy < 0 || cx >= GRID || cy >= GRID ? -1 : cy * GRID + cx;
}
uint16_t tick(const Round& r) { return (uint16_t)(r.ms / 10); }
void push(Round& r, int i, bool pen) {
  r.ink[i][r.inked[i]++ % INK_RING] = {r.p[i].x, r.p[i].y, pen};
}
void effect(Round& r, FxKind k, int who) {
  r.fx[r.fxCount++ % FX_RING] = {(uint8_t)k, (uint8_t)who, (int16_t)lroundf(r.p[who].x), (int16_t)lroundf(r.p[who].y), r.ms};
}
void hop(Round& r, int i) {
  Player& p = r.p[i];
  if (!p.alive || p.hopped || p.airMs) return;
  p.hopped = true; p.airMs = HOP_MS;
  effect(r, FX_HOP, i);
}
// The bot: the steer of seven whose path runs longest before anything stops it, a little noise, and a hop when
// every way is short.
void think(Round& r, int i) {
  Player& p = r.p[i];
  static const float WAYS[7] = {-1, -0.6f, -0.25f, 0, 0.25f, 0.6f, 1};
  float best = -1, pick = 0;
  for (float s : WAYS) {
    float x = p.x, y = p.y, a = p.a, d = 0;
    for (; d < BOT_LOOK; d += BOT_STEP) {
      a += s * r.turn * BOT_STEP / r.speed; x += cosf(a) * BOT_STEP; y += sinf(a) * BOT_STEP;
      if (blocked(r, x, y, i)) break;
    }
    const float score = d + (s == p.way ? 6 : 0) + rnd(r) * 8;
    if (score > best) { best = score; pick = s; }
  }
  p.way = pick;
  p.steer = pick * p.skill + (rnd(r) - 0.5f) * 0.3f * (1 - p.skill);
  if (best < 14 && !p.hopped && rnd(r) < 0.6f) hop(r, i);
}
void ink(Round& r, int i, int c, bool pen) {
  Player& p = r.p[i];
  if (pen && p.cell >= 0 && c != p.cell) {   // a diagonal step also takes a corner cell: no squeezing between two
    const int ox = p.cell % GRID, oy = p.cell / GRID, nx = c % GRID, ny = c / GRID;
    const int s = oy * GRID + nx;
    if (ox != nx && oy != ny && r.own[s] < 0) { r.own[s] = (int8_t)i; r.at[s] = tick(r); }
  }
  p.cell = c;
  if (pen) { r.own[c] = (int8_t)i; r.at[c] = tick(r); }
}
// The holes in a trail: a gap of the round's gapMs now and then, at a random spacing.
// A head at its own speed counts the time it would take at the round's, so a hole keeps its length.
void gapStep(Round& r, Player& p) {
  const uint32_t el = p.vel > 0 ? (uint32_t)lroundf(STEP_MS * p.vel / r.speed) : STEP_MS;
  if (p.gapMs) { p.gapMs = p.gapMs > el ? p.gapMs - el : 0; if (!p.gapMs) p.nextGapMs = GAP_EVERY_MS + (uint32_t)(rnd(r) * GAP_SPREAD_MS); }
  else if (p.nextGapMs > el) p.nextGapMs -= el;
  else p.gapMs = r.gapMs;
}
void addHole(Round& r, Seg h) { r.hole[r.fixed + r.trailHoles++ % (HOLES - r.fixed)] = h; }
// shortcut: a hole that opens or closes in a hop takes the hop's end for its own, rare enough for the counts.
void holes(Round& r, Player& p, bool was, float x0, float y0) {
  if (!was && p.gapMs) { p.gx = x0; p.gy = y0; }
  else if (was && !p.gapMs) addHole(r, {p.gx, p.gy, p.x, p.y});
}
void move(Round& r, int i, float steer, bool tapped) {
  Player& p = r.p[i];
  if (tapped) hop(r, i);
  p.steer = steer;
  const float x0 = p.x, y0 = p.y;
  p.a += std::clamp(steer, -1.0f, 1.0f) * r.turn * DT;
  const float v = p.vel > 0 ? p.vel : r.speed;
  p.x += cosf(p.a) * v * DT; p.y += sinf(p.a) * v * DT;
  const bool landed = p.airMs && p.airMs <= STEP_MS;   // a hop ends on this step: where it lands counts, same cell or not
  if (p.airMs) p.airMs = p.airMs > STEP_MS ? p.airMs - STEP_MS : 0;
  const bool gap = p.gapMs != 0;
  gapStep(r, p);
  const int c = cellOf(p.x, p.y);
  const float dx = p.x - CX, dy = p.y - CY, w = wall(r) - TRAIL_HALF;
  const bool out = c < 0 || dx * dx + dy * dy > w * w;
  if (out || ((c != p.cell || landed) && !p.airMs && blocked(r, p.x, p.y, i))) {
    p.alive = false; p.outMs = r.ms;
    p.end = out ? END_WALL : r.own[c] == i ? END_OWN : END_OTHER;
    effect(r, FX_CRASH, i);
    return;
  }
  holes(r, p, gap, x0, y0);
  const bool pen = !p.airMs && !p.gapMs;
  ink(r, i, c, pen);
  push(r, i, pen);
}
void decide(Round& r) {   // over: the last one left takes the round
  r.winner = -1;
  for (int i = 0; i < MAX_PLAYERS; i++) if (r.p[i].alive) r.winner = i;
}
}  // namespace

float wall(const Round& r) {
  if (r.ms <= WALL_AT_MS || r.practice) return ARENA_R;
  if (r.ms >= WALL_END_MS) return WALL_MIN;
  return ARENA_R - (ARENA_R - WALL_MIN) * (float)(r.ms - WALL_AT_MS) / (WALL_END_MS - WALL_AT_MS);
}
bool blocked(const Round& r, float x, float y, int who) {
  const float dx = x - CX, dy = y - CY, w = wall(r) - TRAIL_HALF;
  if (dx * dx + dy * dy > w * w) return true;
  const int c = cellOf(x, y);
  if (c < 0) return true;
  const int o = r.own[c];
  return o >= 0 && (o != who || (uint32_t)(tick(r) - r.at[c]) * 10 > SELF_GRACE_MS);
}
int alive(const Round& r) {
  int n = 0;
  for (const Player& p : r.p) n += p.alive;
  return n;
}
void setPace(Round& r, const Pace& pace) { r.speed = pace.speed; r.turn = pace.turn; r.gapMs = pace.gapMs(); }
void start(Round& r, uint32_t seed, const bool human[MAX_PLAYERS], const Pace& pace) {
  memset(&r, 0, sizeof r);
  memset(r.own, -1, sizeof r.own);
  r.rng = seed ? seed : 1;
  r.winner = -1;
  setPace(r, pace);
  // On the diagonals, so no start sits under the score row or the home sign; who starts where is the seed's.
  const float a0 = PI / 4 + (float)(int)(rnd(r) * 4) * PI / 2;
  for (int i = 0; i < MAX_PLAYERS; i++) {
    Player& p = r.p[i];
    const float a = a0 + i * PI / 2;
    p.x = CX + cosf(a) * SPAWN_R; p.y = CY + sinf(a) * SPAWN_R;
    p.a = a + PI * 0.62f + (rnd(r) - 0.5f) * 0.4f;   // mostly along the circle, a little inward
    p.alive = true; p.bot = !human[i]; p.cell = -1; p.way = 0;
    p.skill = BOT_SKILL_MIN + rnd(r) * (1 - BOT_SKILL_MIN);
    p.nextGapMs = GAP_EVERY_MS / 2 + (uint32_t)(rnd(r) * GAP_SPREAD_MS);
    ink(r, i, cellOf(p.x, p.y), true);
    push(r, i, true);
  }
}
void step(Round& r, const float steer[MAX_PLAYERS], const bool hopTap[MAX_PLAYERS]) {
  if (over(r)) return;
  r.ms += STEP_MS;
  for (int i = 0; i < MAX_PLAYERS; i++) {
    Player& p = r.p[i];
    if (!p.alive || p.remote) continue;
    if (p.bot) {
      p.thinkMs = p.thinkMs > STEP_MS ? p.thinkMs - STEP_MS : 0;
      if (!p.thinkMs) { p.thinkMs = BOT_THINK_MS; think(r, i); }
      move(r, i, p.steer, false);
    } else move(r, i, steer ? steer[i] : 0, hopTap && hopTap[i]);
  }
  if (over(r)) decide(r);
}
void place(Round& r, int i, float x, float y, bool pen) {
  Player& p = r.p[i];
  if (!p.alive || over(r)) return;
  const float dx = x - p.x, dy = y - p.y;
  const int n = std::max(1, (int)ceilf(sqrtf(dx * dx + dy * dy) * 2 / CELL));   // half a cell a step: none skipped
  for (int k = 1; k <= n; k++) {
    const int c = cellOf(p.x + dx * k / n, p.y + dy * k / n);
    if (c < 0) break;
    if (pen) ink(r, i, c, true); else p.cell = c;
  }
  const bool was = p.gapMs != 0;
  const float x0 = p.x, y0 = p.y;
  p.x = x; p.y = y;
  // A puppet's gapMs only says it is in a hole now (its board times it), for the holes others try.
  // shortcut: a hop's pen-off run reads as a hole when the airMs heard lags its points; rare, and only counts.
  p.gapMs = !pen && !p.airMs;
  holes(r, p, was, x0, y0);
  push(r, i, pen);
}
void putOut(Round& r, int i, uint32_t outMs) {
  Player& p = r.p[i];
  if (!p.alive || over(r)) return;
  p.alive = false; p.outMs = outMs;
  effect(r, FX_CRASH, i);
  if (over(r)) decide(r);
}
int points(const Round& r, int i) {
  int n = 0;
  for (int j = 0; j < MAX_PLAYERS; j++)
    if (j != i && !r.p[j].alive && (r.p[i].alive || r.p[j].outMs < r.p[i].outMs)) n++;
  return n;
}
namespace {
// One of the Lab's wall pieces, t0..t1 along chord o (px from the centre; vertical or not): drawn, and every cell it
// crosses taken, as a trail's would be.
Seg chord(bool vertical, float o, float t0, float t1) {
  return vertical ? Seg{CX + o, CY + t0, CX + o, CY + t1} : Seg{CX + t0, CY + o, CX + t1, CY + o};
}
void lay(Round& r, Seg s) {
  r.wall[r.walls++] = s;
  const float len = fabsf(s.x1 - s.x0) + fabsf(s.y1 - s.y0);
  for (float t = 0; t <= len; t += 1) {
    const float k = len > 0 ? t / len : 0;
    const int c = cellOf(s.x0 + (s.x1 - s.x0) * k, s.y0 + (s.y1 - s.y0) * k);
    if (c >= 0) { r.own[c] = WALL_OWNER; r.at[c] = 0; }
  }
}
}  // namespace
void practice(Round& r, uint32_t seed, int bots, const Pace& pace) {
  const bool human[MAX_PLAYERS] = {true};
  start(r, seed, human, pace);
  r.practice = true;
  for (int i = 1 + bots; i < MAX_PLAYERS; i++) {   // the seats nobody plays
    Player& p = r.p[i];
    if (p.cell >= 0) r.own[p.cell] = -1;
    p.alive = false; r.inked[i] = 0;
  }
  // Your start (mid-cell, on a diagonal) heads for the door nearer the middle: the first hole is a straight one.
  Player& you = r.p[0];
  const float sx = you.x > CX ? 1.0f : -1.0f, sy = you.y > CY ? 1.0f : -1.0f;
  you.a = atan2f(CY + sy * 50 - you.y, CX + sx * 100 - you.x);
  // Chords 100 px apart, so a head going on meets one every 2 s at 50 px/s; a hole midway between each two crossings,
  // so every cell of the grid they make has a door in each side. The starts on the diagonals sit mid-cell.
  static const float AT[4] = {-150, -50, 50, 150}, DOORS[3] = {-100, 0, 100};
  const float h = pace.hole / 2;
  for (bool vertical : {true, false})
    for (float o : AT) {
      const float l = sqrtf(ARENA_R * ARENA_R - o * o);
      float from = -l;
      for (float d : DOORS) {
        lay(r, chord(vertical, o, from, d - h));
        r.hole[r.fixed++] = chord(vertical, o, d - h, d + h);
        from = d + h;
      }
      lay(r, chord(vertical, o, from, l));
    }
}
namespace {
float toSeg(float x, float y, const Seg& s) {   // a point's distance to a segment
  const float dx = s.x1 - s.x0, dy = s.y1 - s.y0, l2 = dx * dx + dy * dy;
  const float t = l2 > 0 ? std::clamp(((x - s.x0) * dx + (y - s.y0) * dy) / l2, 0.0f, 1.0f) : 0;
  const float ex = x - s.x0 - t * dx, ey = y - s.y0 - t * dy;
  return sqrtf(ex * ex + ey * ey);
}
float side(const Seg& l, float px, float py) { return (l.x1 - l.x0) * (py - l.y0) - (l.y1 - l.y0) * (px - l.x0); }
bool crosses(const Seg& m, const Seg& s) {   // the move m goes through s
  return (side(s, m.x0, m.y0) < 0) != (side(s, m.x1, m.y1) < 0) && (side(m, s.x0, s.y0) < 0) != (side(m, s.x1, s.y1) < 0);
}
}  // namespace
uint8_t watch(Watch& w, const Round& r, int who) {
  const Player& p = r.p[who];
  for (; w.seen < r.trailHoles; w.seen++) w.st[r.fixed + w.seen % (HOLES - r.fixed)] = 0;   // a new hole: not near yet
  if (!p.alive) return 0;
  uint8_t m = 0;
  for (int k = 0, n = holeCount(r); k < n; k++) {
    const float d = toSeg(p.x, p.y, r.hole[k]);
    uint8_t& s = w.st[k];   // 0 never away from it, 1 away, 2 near (tried), 3 near and through
    if (s == 0) { s = d > HOLE_NEAR; continue; }
    if (s == 1 && d <= HOLE_NEAR) { s = 2; w.tried++; m |= MARK_TRIED; }
    if (s == 2 && w.set && crosses({w.x, w.y, p.x, p.y}, r.hole[k])) { s = 3; w.passed++; m |= MARK_PASSED; }
    if (s >= 2 && d > HOLE_NEAR) s = 1;
  }
  w.x = p.x; w.y = p.y; w.set = true;
  return m;
}
int leader(const uint8_t* score) {
  int best = 0, ties = 0;
  for (int i = 1; i < MAX_PLAYERS; i++) {
    if (score[i] > score[best]) { best = i; ties = 0; }
    else if (score[i] == score[best]) ties++;
  }
  return ties ? -1 : best;
}
}  // namespace tangle
