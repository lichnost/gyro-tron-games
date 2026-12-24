// SANDPIT's feel: how fast the sand falls, when water levels, what the finger and a
// shake do. Every number a playtest on the watch might retune lives here, with what it
// does and why this value. Velocities are in cells per physics step, gravity in g;
// seconds unless named otherwise.
#pragma once

// The physics clock: whole-cell steps at a fixed 16 ms - the toy's time is the step,
// not the frame, so a slow frame can never make the sand jump. A frame runs up to
// MAX_STEPS of them; a frame that arrives over LATE_MS late means the machine cannot
// keep two steps up, so it drops to one step a frame for SLOW_MS (slow motion, not a
// backlog: the sand slows down honestly instead of teleporting).
#define SAND_STEP_MS 16
#define SAND_MAX_STEPS 2
#define SAND_LATE_MS 45
#define SAND_SLOW_MS 500

// Gravity as the toy sees it: the in-plane pull (what tilting the watch does), clamped
// to 1 g because a jolt must read as a shake, not as stronger gravity. FLAT_G is the
// dead zone - a watch lying on the table reads a little residue in the plane, and none
// of it may move the sand.
#define SAND_FLAT_G 0.05f
#define SAND_G_CLAMP 1.0f

// The fall. SAND_ACC is what one step of gravity adds to a grain's speed, SAND_VMAX
// where it stops accelerating: at VMAX 9 a grain crosses the jar in under two seconds,
// and the 9-cell move still lands it cell by cell, so nothing tunnels. SAND_DRAG is
// what a grain keeps of its speed each step: air is thin, but not free.
#define SAND_ACC 0.35f
#define SAND_VMAX 9.0f
#define SAND_DRAG 0.98f
// Water is heavier to move: more drag, less top speed, so it pours lazily.
#define WATER_ACC 0.30f
#define WATER_VMAX 7.0f
#define WATER_DRAG 0.90f

// A sleeping jar wakes when the pull has turned this far from the direction it slept
// under (the dot product of the two unit directions): 0.995 is about six degrees, so
// a deliberate tilt rouses the heap and a trembling hand does not.
#define SAND_WAKE_DOT 0.995f

// Nothing moves uphill. A grain blocked along its path may slide along one screen axis
// only if that axis carries enough of the pull (MINDOT, the share of a unit gravity the
// axis must point downhill with), and it keeps SAND_FRIC of that axis's speed - the
// blocked part is lost, because grains do not bounce.
#define SAND_MINDOT 0.30f
#define SAND_FRIC 0.60f

// The angle of repose: a resting sand grain rolls off its heap with this chance per
// step (scaled by the pull, so at 0 g nothing avalanches). 0.20 keeps a heap heaped
// while letting it creep flat over a couple of seconds.
#define SAND_REPOSE 0.20f
// Sand sinking through water: a blocked grain swaps with the water below it with this
// chance per attempt - heavy stuff ends up under light, but takes its time there.
#define SAND_SINK 0.30f
// Water levels itself along the true level line, walking up to WATER_SPREAD cells a
// step, with this chance per step (scaled by the pull like the repose).
#define WATER_SPREAD 6
#define WATER_LEVEL_CHANCE 0.45f

// The finger: a disc SAND_FINGER_R cells across that pours (or erases) into empty
// cells, at most SAND_POUR_RATE grains a step - a steady stream, not an explosion.
#define SAND_FINGER_R 7
#define SAND_POUR_RATE 3
#define SAND_ERASE_RATE 24

// A shake: the reading leaving 1 g by SHAKE_OFF_G, or jumping SHAKE_JOLT_G between
// frames, kicks every grain with up to SHAKE_KICK cells/step of random speed. The
// cooldown keeps a long shake from re-triggering every frame.
#define SAND_SHAKE_OFF_G 0.60f
#define SAND_SHAKE_JOLT_G 1.20f
#define SAND_SHAKE_KICK 3.0f
#define SAND_SHAKE_COOLDOWN_S 0.25f

// The jar the watch opens with: a stream of this many grains falls in from the top
// while the toy is first drawn, so it opens full of something already moving.
#define SAND_START_POUR 900
