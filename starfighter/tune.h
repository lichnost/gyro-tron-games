// STARFIGHTER's feel, exactly as the Porthole original tuned it. The port keeps the
// original's 480x480 frame of reference - every rule coordinate below is a native panel
// pixel, +y down - and maps it onto the 233x233 canvas at draw time, so a retune of any
// number here behaves exactly as it did on the original hardware.
#pragma once

// The fixed simulation step; the frame gap fed to update() is clamped to MAX_FRAME_MS
// before the accumulator sees it, so a hitch cannot fast-forward the run.
#define SF_STEP_MS 20
#define SF_MAX_FRAME_MS 100
#define SF_DT (SF_STEP_MS / 1000.0f)

// The player: a lane along the lower screen, speed in px/s, hit radius in px.
#define SF_PLAYER_Y 360
#define SF_PLAYER_MIN_X 132
#define SF_PLAYER_MAX_X 348
#define SF_PLAYER_SPEED 190
#define SF_PLAYER_RADIUS 10
// Bank dead zone (a wrist wobble is not a steer) and the invulnerability after a hit.
#define SF_BANK_DEAD 0.08f
#define SF_INVULNERABLE_MS 1600

// Bolts. Player beams leave the cannon tips and converge on the aim point, then fly straight.
#define SF_PLAYER_BOLT_SPEED 440
#define SF_ENEMY_BOLT_SPEED 96
#define SF_CANNON_X 34
#define SF_CANNON_Y 22
#define SF_LASER_CONVERGE_SPEED 280

// Hit boxes (half extents) and the radii a ram counts from.
#define SF_ENEMY_MIN_Y 156   // heavy sprite top clears the compact rim HUD
#define SF_ENEMY_HALF_W 26
#define SF_ENEMY_HALF_H 20
#define SF_HEAVY_HALF_W 34
#define SF_HEAVY_HALF_H 24
#define SF_TURRET_HALF_W 20
#define SF_TURRET_HALF_H 21
#define SF_ENEMY_RAM_RADIUS 18
#define SF_TURRET_RAM_RADIUS 24

// Difficulty: waves come faster and enemies sink quicker as the wave number grows.
#define SF_WAVE_SPEED_GAIN 0.04f
#define SF_WAVE_FIRE_GAIN_MS 350

// Capacity of the fixed arrays (swap-with-last removal; nothing allocates mid-run).
#define SF_MAX_ENEMIES 16
#define SF_MAX_BOLTS 64
#define SF_MAX_EFFECTS 16
#define SF_MAX_OBSTACLES 8

// Run shape: four fighter waves, then the trench, then the target. GROUP_GAP_MS is how
// long a cleared sky lingers before the next squadron arrives; WAVE_CLEAR_MS is the
// wave-clear plaque's hold.
#define SF_WAVES 4
#define SF_GROUPS_PER_WAVE 7
#define SF_SHIPS_PER_GROUP 4
#define SF_GROUP_GAP_MS 1200
#define SF_WAVE_CLEAR_MS 1600

// Stage timings (ms). TRENCH_MS is the frame-budget trade: the trench runs 45 s of
// continuous full-canvas repaints, the longest single stage.
#define SF_TRENCH_ENTRY_MS 2400
#define SF_TRENCH_MS 45000
#define SF_OBSTACLE_MS 3200
#define SF_TARGET_PASS_MS 7000
#define SF_TORPEDO_MS 1800
#define SF_EXPLOSION_MS 2600
// How close the aim must sit to the station's eye for a tap to fire the torpedo.
#define SF_TARGET_TOLERANCE 36
