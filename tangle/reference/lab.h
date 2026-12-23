// Tangle's Lab: the knobs a grown-up turns on the board to tune the game with the player (Tune, tune.h), three to a
// page, and how each is shown. The Lab's pages and practice are game.cpp's and lab.cpp's; docs/tangle/steering.md
// says how each knob maps.
#pragma once
#include <math.h>
#include <stdio.h>
#include <algorithm>
#include "tune.h"

namespace tangle::lab {
enum Knob : uint8_t { K_CONTROL, K_SPEED, K_HOLE, K_TURN, K_FULL, K_DEAD, K_EXPO, K_SMOOTH, K_BOTS, KNOBS };
constexpr int ROWS = 3, PAGES = KNOBS / ROWS;
static_assert(KNOBS % ROWS == 0, "whole pages");
struct Range { const char* label; float lo, hi, step; const char* fmt; };
inline const Range& range(int k) {
  static const Range R[KNOBS] = {
      {"CONTROL", 0, CONTROLS - 1, 1, nullptr},        {"SPEED", 30, 80, 2, "%.0f PX/S"},
      {"HOLE LENGTH", 12, 60, 2, "%.0f PX"},           {"TURN AT FULL", 1.5f, 4, 0.1f, "%.1f RAD/S"},
      {"FULL TILT", 10, 35, 1, "%.0f DEG"},            {"DEAD ZONE", 0, 6, 0.5f, "%.1f DEG"},
      {"EXPO", 0, 0.7f, 0.05f, "%.2f"},                {"SMOOTHING", 0.5f, 6, 0.5f, "%.1f HZ"},
      {"BOTS", 0, 1, 1, nullptr}};
  return R[k];
}
inline const char* const CONTROL_WORDS[CONTROLS] = {"BY GRIP", "TILT POINT", "TILT WHEEL", "TILT SPEED", "TILT ROLL", "TOUCH"};
inline const char* const CONTROL_NAMES[CONTROLS] = {"grip", "point", "wheel", "speed", "roll", "touch"};   // telemetry, the trace

struct Knobs { Tune tune; bool bots = false; };
inline float get(const Knobs& n, int k) {
  const Tune& t = n.tune;
  const float v[KNOBS] = {(float)t.control, t.pace.speed, t.pace.hole, t.pace.turn, t.feel.full, t.feel.dead, t.feel.expo, t.feel.minHz, (float)n.bots};
  return v[k];
}
inline void set(Knobs& n, int k, float v) {
  Tune& t = n.tune;
  float* f[KNOBS] = {nullptr, &t.pace.speed, &t.pace.hole, &t.pace.turn, &t.feel.full, &t.feel.dead, &t.feel.expo, &t.feel.minHz, nullptr};
  if (k == K_CONTROL) t.control = (uint8_t)v;
  else if (k == K_BOTS) n.bots = v > 0.5f;
  else *f[k] = v;
}
// One step down (-1) or up (+1): the control goes round, the rest stop at their ends, always on the step's grid.
inline void nudge(Knobs& n, int k, int dir) {
  const Range& r = range(k);
  float v = get(n, k) + dir * r.step;
  if (k == K_CONTROL) v = (float)(((int)v + CONTROLS) % CONTROLS);
  else v = std::clamp(roundf(v / r.step) * r.step, r.lo, r.hi);
  set(n, k, v);
}
inline void text(const Knobs& n, int k, char* out, size_t cap) {
  if (k == K_CONTROL) snprintf(out, cap, "%s", CONTROL_WORDS[n.tune.control]);
  else if (k == K_BOTS) snprintf(out, cap, "%s", n.bots ? "3 BOTS" : "NONE");
  else snprintf(out, cap, range(k).fmt, get(n, k));
}
inline bool same(const Tune& a, const Tune& b) {
  return a.control == b.control && a.pace.speed == b.pace.speed && a.pace.hole == b.pace.hole && a.pace.turn == b.pace.turn &&
         a.feel.full == b.feel.full && a.feel.dead == b.feel.dead && a.feel.expo == b.feel.expo && a.feel.minHz == b.feel.minHz;
}
// The knobs on one line, at most 23 letters (telemetry's text): speed/hole/turn/full/dead/expo x100/smoothing.
inline void line(const Tune& t, char out[24]) {
  snprintf(out, 24, "%.0f/%.0f/%.1f/%.0f/%.1f/%.0f/%.1f", t.pace.speed, t.pace.hole, t.pace.turn, t.feel.full, t.feel.dead,
           t.feel.expo * 100, t.feel.minHz);
}
}  // namespace tangle::lab
