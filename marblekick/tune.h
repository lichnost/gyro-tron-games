// Marble Kick's feel: how tilt becomes rolling. Every number a playtest on the device might retune lives here,
// ported as is from the original's tune.h. Distances are PANEL px (480 across the original's glass): the physics
// runs in that world unchanged, and only the drawing scales it onto the round 233x233 canvas (MK_K in marblekick.c).
#pragma once

#define MK_DEAD_MG 87.0f    // ~5 degrees: a resting hand's wobble moves nothing
#define MK_FULL_MG 423.0f   // ~25 degrees: full acceleration, and no more past it
#define MK_ACCEL_FULL 700.0f   // panel px/s^2 at full tilt: the ball crosses the pitch in about a second
#define MK_DAMPING 1.6f     // 1/s: the felt's drag, so the ball settles instead of skating
#define MK_ROLL_DECEL 40.0f    // panel px/s^2: rolling friction, so a ball in the dead zone comes to a stop
#define MK_V_MAX 600.0f     // panel px/s: 3 px per substep, far under the smallest peg
#define MK_RIM_BOUNCE 0.4f  // restitution off the tray's wall
#define MK_PEG_BOUNCE 0.5f  // off a peg, a goalpost or the back knob
#define MK_STEP_MS 5        // fixed physics substep: frame rate never changes the rolling
#define MK_MAX_FRAME_MS 100 // a stalled frame catches up at most this much (no burst of substeps)
#define MK_GOAL_MS 2000     // the Goal page moves on by itself after this
// Holes: a ball slower than this drops in (faster, it skims over); it sinks for SINK_MS and is back at the level's
// start, still, at RESPAWN_MS. Nothing else changes: stars stay picked up, the clock runs on.
#define MK_HOLE_SKIM 380.0f // panel px/s
#define MK_SINK_MS 500
#define MK_RESPAWN_MS 1000
