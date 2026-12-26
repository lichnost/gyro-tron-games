// Rally's tuning, ported as is from the original's tune.h: speeds are normalized (1.0 = dry-road maximum =
// V_MAX m/s); distances in track meters; lateral position in road half-widths (the road edges are -1 and +1).
// The race runs in that world unchanged; only the drawing scales it onto the round 233x233 canvas.
#pragma once

#define RL_STEP_MS 20
#define RL_MAX_FRAME_MS 100
#define RL_DT (RL_STEP_MS / 1000.0f)
#define RL_LAPS 3
#define RL_CARS 4
#define RL_PLAYER 0
#define RL_MAX_ROCKETS 4
#define RL_MAX_PUFFS 6
#define RL_MAX_INVENTORY 3
#define RL_V_MAX 30.0f
#define RL_ACCEL (1 / 2.5f)
#define RL_DECEL 1.5f
#define RL_BOOST_CAP 1.35f
#define RL_BOOST_MS 1500u
#define RL_CONTACT_LOSS 0.65f
#define RL_OBSTACLE_LOSS 0.55f
#define RL_ROCKET_LOSS 0.60f
#define RL_HIT_FLOOR 0.25f
#define RL_SLOW_CAP 0.65f
#define RL_OFFROAD_CAP 0.55f
#define RL_PROTECT_MS 800u
#define RL_AIR_MS 700u
#define RL_ROCKET_COOLDOWN_MS 450u
#define RL_ROCKET_LIFE_MS 1200u
#define RL_STRUCK_MS 800u
#define RL_ROCKET_SPEED 2.5f
#define RL_COUNTDOWN_MS 3000u
#define RL_STEER_RATE 1.5f
#define RL_DRIFT 0.85f
#define RL_GRIP_TAU 0.06f
#define RL_ICE_TAU 0.25f
#define RL_ICE_RESPONSE 0.75f
#define RL_RAIL 1.35f
#define RL_CAR_HALF_W 0.16f
#define RL_CAR_LEN 4.5f
#define RL_CAR_REACH 2.85f
#define RL_OBSTACLE_PUSH 4.0f
#define RL_PICKUP_HALF_W 0.26f
#define RL_GRID_SPACING 7

// The garage's Power parts (handling(); the shell's garage buys the tiers, race.c applies them).
enum { RL_ENGINE, RL_TURBO, RL_TIRES, RL_SUSPENSION, RL_NITRO, RL_PARTS };
#define RL_TIERS 3
#define RL_KIT_SCALE 0.0425f

// The adaptive ladder (race.h nextLevel): rungs 1-9 one rival one more Boost charge, 10-15 a rival one step
// faster, 16-18 a rival recharged each lap, 19-21 the track's Pro hazards.
#define RL_LEVEL_PRO 3
#define RL_LEVEL_MIN (-16)
#define RL_LEVEL_MAX (18 + RL_LEVEL_PRO)
#define RL_LEVEL_COURTESY (-7)
#define RL_LEVEL_SEED_MAX 3
#define RL_LEVEL_GENTLE 3
#define RL_LEVEL_EASY 9
#define RL_LEVEL_HIGH_LOSS 3
#define RL_LEVEL_SLOW_STEP 0.0035f
#define RL_LEVEL_TOP_STEP 0.01f
#define RL_CHASE_MIN 3.0f
#define RL_CHASE_MAX 40.0f
#define RL_RUNAWAY_LED 3u
#define RL_RUNAWAY_OF 5u
#define RL_RIVAL_BOOST_GAP_MS 2500u
#define RL_RIVAL_CUT_MIN 0.2f
#define RL_RIVAL_CUT_MAX 0.5f
#define RL_RIVAL_WOBBLE_MIN 2
#define RL_RIVAL_WOBBLE_MAX 6
#define RL_RIVAL_CAREFUL_OF 4u
#define RL_EASY_LEVEL (-8)

// For level < 0 only: LEVEL_SLOW_STEP a level near 0 (gentle where small steps matter), bending down to the
// track's floor.
// The ladder data (RL_LADDER_CHARGE 1,2,1,2,1,2,3,3,3; RL_LADDER_TOP 2,2,1,1,1,1;
// RL_LADDER_REFILL 3,1,2; shifts 7,6,2,5; floors 0.87,0.80,0.80,0.80) lives in race.c.

static inline float rl_slowdown(int level, float floor) {
    return 1 + RL_LEVEL_SLOW_STEP * level -
           (1 + RL_LEVEL_SLOW_STEP * RL_LEVEL_MIN - floor) * level * level / (RL_LEVEL_MIN * RL_LEVEL_MIN);
}
