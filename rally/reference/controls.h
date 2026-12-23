// Accelerometer-only steering wheel: screen-plane gravity rotates when the upright puck turns. The same
// validated math as Starfighter's banking (a precedent, kept local: games never include each other).
#pragma once
#include <math.h>
#include <stdint.h>
#include "steer.h"
#include "tilt.h"

namespace racing::controls {
constexpr float DEAD_DEGREES = 3, FULL_DEGREES = 20;
using steer::plausible;
using steer::upright;
// Still held like a wheel during a race: anything but nearly flat. Leaning back up to about 75 degrees from upright,
// or turning hard, keeps racing; only a puck laid on a table (under FLAT_MG in the screen plane) stops it.
constexpr int FLAT_MG = 250;
inline bool held(tilt::Grav g) {
  return plausible(g) && (int64_t)g.x * g.x + (int64_t)g.y * g.y >= (int64_t)FLAT_MG * FLAT_MG;
}
inline float steer(tilt::Grav g, tilt::Grav neutral) {
  if (!plausible(g) || !upright(neutral)) return 0;
  if (!held(g)) return 0;
  const float cross = (float)g.x * neutral.y - (float)g.y * neutral.x;
  const float dot = (float)g.x * neutral.x + (float)g.y * neutral.y;
  const float angle = atan2f(cross, dot) * (180 / 3.14159265f);
  const float amount = (fabsf(angle) - DEAD_DEGREES) / (FULL_DEGREES - DEAD_DEGREES);
  if (amount <= 0) return 0;
  return copysignf(amount > 1 ? 1 : amount, angle);
}

}  // namespace racing::controls
