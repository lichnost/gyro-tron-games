// Steering a trail by tilting the board (docs/tangle/steering.md): rate control, the tilt from the round's neutral
// sets how fast the trail turns. Held like a wheel (os/steer.h's WHEEL grip, upright or in the puck), turning it about
// the glass steers, right of the trail's nose; held in the hands, the trail turns toward the way the board is tipped,
// on the screen. The filter and the axes are os/steer.h's, shared with every game steered by tilt; the numbers are
// Tangle's own (tune.h).
#pragma once
#include <math.h>
#include <stdint.h>
#include <algorithm>
#include "steer.h"
#include "tune.h"

namespace tangle::controls {
constexpr int FLAT_MG = 350;
constexpr int HELD_MG = 50;   // about 3 degrees: the board now is where the count's hold was
constexpr int REGRIP_HAND_MG = 350, REGRIP_WHEEL_MG = 940;   // held there mid-round, the board changed grips
inline int64_t plane(tilt::Grav g) { return (int64_t)g.x * g.x + (int64_t)g.y * g.y; }   // a wheel laid down: too little gravity in the glass's plane to read a turn from

// The wheel's roll in degrees, + to turn clockwise.
inline float turnDeg(tilt::Grav g, tilt::Grav neutral) {
  if (plane(g) < (int64_t)FLAT_MG * FLAT_MG) return 0;
  return steer::roll(g, neutral);
}
// Held in the hands or flat, the trail goes the way the board is tipped, on the screen (as a marble would roll), not
// left and right of its own nose: two playtests found that backwards whenever the trail came toward them. The tip's
// size sets how fast it turns there, and the turn eases off within POINT_EASE_DEG of that way, so it settles on it.
inline float pointTo(steer::Tip t, float heading, const steer::Feel& feel = FEEL) {
  const float s = steer::curve(sqrtf(t.x * t.x + t.y * t.y), feel);
  if (s <= 0) return 0;
  float d = atan2f(t.y, t.x) - heading;
  while (d > 3.14159265f) d -= 6.2831853f;
  while (d < -3.14159265f) d += 6.2831853f;
  return std::clamp(d * steer::DEG / POINT_EASE_DEG, -1.0f, 1.0f) * s;
}
// Straight ahead is the count's hold when it is within NEUTRAL_MAX_DEG of level on the steering axis (a crooked grip is
// taken as it is); a board tilted further at GO is steering, not a grip, so straight ahead is level (playtest: a wheel
// wrenched through the count and then held upright curled the whole round).
inline tilt::Grav nearLevel(tilt::Grav n) {
  const float lim = NEUTRAL_MAX_DEG / steer::DEG;
  if (steer::grip(n) == steer::WHEEL) {   // the roll from upright, about the glass
    const float m = sqrtf((float)plane(n)), a = atan2f((float)n.x, (float)n.y);
    if (fabsf(a) > 1.5708f) return n;   // upside down: no level to keep to
    const float c = fabsf(a) > lim ? 0 : a;
    return {(int)lroundf(m * sinf(c)), (int)lroundf(m * cosf(c)), n.z};
  }
  const float m = sqrtf((float)n.x * n.x + (float)n.y * n.y + (float)n.z * n.z);   // the hand: the right edge's tip
  if (m < 1) return n;
  const float a = asinf(std::clamp(n.x / m, -1.0f, 1.0f)), c = fabsf(a) > lim ? 0 : a;
  if (c == a) return n;
  const float x = m * sinf(c), rest = sqrtf((float)n.y * n.y + (float)n.z * n.z);
  const float k = rest < 1 ? 0 : sqrtf(m * m - x * x) / rest;
  return {(int)lroundf(x), (int)lroundf(n.y * k), (int)lroundf(n.z * k)};
}
// The steer, -1..1 (+ clockwise), for a trail heading `heading` (radians, screen: 0 right, y down). By the grip, the
// hand's tip or the wheel's roll (Control; TOUCH is the game's, from the finger).
inline float steerOf(tilt::Grav g, tilt::Grav neutral, float heading, const steer::Feel& feel = FEEL, uint8_t control = BY_GRIP) {
  const bool hand = control == TILT_POINT || control == TILT_SPEED || control == TILT_ROLL || (control != TILT_WHEEL && steer::grip(neutral) == steer::HAND);
  if (hand) return pointTo(steer::hand(g, neutral), heading, feel);
  return steer::curve(turnDeg(g, neutral), feel);
}
// TILT SPEED and TILT ROLL: how much of full tilt the tip is, 0..1, whichever way.
inline float tipSize(steer::Tip t, const steer::Feel& f) { return steer::curve(sqrtf(t.x * t.x + t.y * t.y), f); }
// TILT SPEED: CRAWL held level, the pace's speed at full tilt.
inline float speedOf(steer::Tip t, float top, const steer::Feel& f) { return CRAWL + (top - CRAWL) * tipSize(t, f); }
// TILT ROLL, one step: the tip pushes the marble ROLL_ACC at full tilt, and friction slows it so that full tilt rolls at
// the pace's speed. Its velocity may pass through nought (it turns back); the trail then crawls on (Game).
struct Roll { float vx, vy; };
inline void roll(Roll& v, steer::Tip t, float top, const steer::Feel& f) {
  const float m = sqrtf(t.x * t.x + t.y * t.y), push = m > 0 ? ROLL_ACC * tipSize(t, f) / m : 0, k = ROLL_ACC / top;
  v.vx += (push * t.x - k * v.vx) * DT;
  v.vy += (push * t.y - k * v.vy) * DT;
}

// One player's stick: the shared filter over the raw gravity, the neutral taken while the countdown runs (the way the
// board is held then is straight ahead), and the steer it gives.
class Stick {
 public:
  void arm() { neutral_.reset(); regrip_.reset(); set_ = false; }   // a new round: hold it as you'll play it
  // The feel and the control the steer reads with, from the next reading on (the Lab's knobs).
  void tune(const steer::Feel& feel, uint8_t control) { feel_ = feel; control_ = control; }
  void feed(tilt::Grav g, uint32_t ms, uint32_t dt) {
    filter_.add(g, dt, feel_.smooth());
    if (!set_) { neutral_.add(g, ms); return; }
    follow(dt);
    // The grip changed mid-round (a wheel laid flat, a flat board stood up) and is held there: that hold is straight
    // ahead now, as at the count, so the other grip's axis never reads as a stuck turn or none. Only well past the
    // grips' line, so a hand's deep tip or a wheel's lean is still a steer.
    regrip_.add(g, ms);
    tilt::Grav n;
    if (!regrip_.get(&n)) return;
    const int64_t p = plane(n);
    if (steer::grip(n_) == steer::WHEEL ? p < (int64_t)REGRIP_HAND_MG * REGRIP_HAND_MG : p > (int64_t)REGRIP_WHEEL_MG * REGRIP_WHEEL_MG) put(nearLevel(n));
  }
  // The countdown is over: the neutral the board was held still at, or, if it never was, where it is now.
  void settle() {
    if (set_) return;
    if (!held(&n_)) n_ = filter_.ready() ? filter_.get() : tilt::Grav{0, 0, -1000};
    put(nearLevel(n_));
    set_ = true;
  }
  void settleOn(tilt::Grav n) { put(nearLevel(n)); set_ = true; }   // the how-to card's ring settled it instead
  bool steady() const { tilt::Grav n; return set_ || held(&n); }
  float holding() const { return set_ ? 1 : neutral_.progress(); }   // the "hold still" ring, 0..1
  float steer(float heading) const { return set_ && filter_.ready() ? steerOf(filter_.get(), n_, heading, feel_, control_) : 0; }
  steer::Tip tip() const { return set_ && filter_.ready() ? steer::hand(filter_.get(), n_) : steer::Tip{0, 0}; }
  tilt::Grav filtered() const { return filter_.ready() ? filter_.get() : tilt::Grav{0, 0, 0}; }
  tilt::Grav neutral() const { return n_; }
  steer::Grip grip() const { return steer::grip(n_); }

 private:
  // Held still, and still held there now: the hold's window can outlast a hold that just ended (it leaves out the
  // newest readings as outliers), so the board must also be there now.
  void put(tilt::Grav n) { n_ = n; fx_ = n.x; fy_ = n.y; fz_ = n.z; }
  // A still hand a few degrees off straight ahead (the count caught its sway, the sensor's bias wandered): straight
  // ahead creeps onto it, so it never turns the trail by itself. A real steer is further off and is left alone.
  void follow(uint32_t dt) {
    if (!filter_.ready()) return;
    const tilt::Grav f = filter_.get();
    const float fm = sqrtf((float)f.x * f.x + (float)f.y * f.y + (float)f.z * f.z);
    const float nm = sqrtf(fx_ * fx_ + fy_ * fy_ + fz_ * fz_);
    if (fm < 1 || nm < 1) return;
    const float c = (f.x * fx_ + f.y * fy_ + f.z * fz_) / (fm * nm);
    if (c < cosf(FOLLOW_DEG / steer::DEG)) return;
    const float k = std::min(1.0f, dt / (FOLLOW_SEC * 1000));
    fx_ += (f.x - fx_) * k; fy_ += (f.y - fy_) * k; fz_ += (f.z - fz_) * k;
    n_ = {(int)lroundf(fx_), (int)lroundf(fy_), (int)lroundf(fz_)};
  }
  bool held(tilt::Grav* n) const {
    if (!neutral_.get(n) || !filter_.ready()) return false;
    const tilt::Grav f = filter_.get();
    const int64_t dx = f.x - n->x, dy = f.y - n->y, dz = f.z - n->z;
    return dx * dx + dy * dy + dz * dz < (int64_t)HELD_MG * HELD_MG;
  }
  steer::Filter filter_;
  steer::Neutral neutral_, regrip_;
  tilt::Grav n_ = {0, 0, -1000};
  float fx_ = 0, fy_ = 0, fz_ = -1000;   // n_ unrounded, so the follow's small steps add up
  steer::Feel feel_ = FEEL;
  uint8_t control_ = BY_GRIP;
  bool set_ = false;
};
}  // namespace tangle::controls
