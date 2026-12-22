// The pure, bounded, deterministic simulation - the Porthole original's rules, translated
// by hand to C. Coordinates are absolute native 480x480 screen pixels; +y points down.
// No input or drawing dependencies: the same bytes the watch runs, testable on the host.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "tune.h"

enum { SF_SQUADRON = 0, SF_WAVECLEAR, SF_TRENCHENTRY, SF_TRENCH, SF_TARGET, SF_TORPEDO,
       SF_EXPLOSION, SF_VICTORY, SF_DEFEAT };
enum { SF_FORMATION_V = 0, SF_FORMATION_SWOOP, SF_FORMATION_HEAVY };

typedef struct {
    float x, y, bank;
    uint32_t invulnerable_ms;
} SfPlayer;

typedef struct {
    float x, y, home_x, phase;
    uint32_t fire_ms, last_volley;
    uint8_t hp, group;
    uint8_t formation;
    bool active, heavy;
} SfEnemy;

typedef struct {
    float x, y, vx, vy;
    uint32_t volley;
    bool enemy, active;
    float aim_x;   // player beams converge from wide cannon tips, then continue straight
} SfBolt;

typedef struct {
    float x, y;
    uint32_t ms;
    bool large, active;
} SfEffect;

typedef struct {
    float x, y;
    bool active;
} SfObstacle;

typedef struct {
    uint8_t stage;
    SfPlayer player;
    SfEnemy enemies[SF_MAX_ENEMIES];
    SfBolt bolts[SF_MAX_BOLTS];
    SfEffect effects[SF_MAX_EFFECTS];
    SfObstacle obstacles[SF_MAX_OBSTACLES];
    uint32_t ms, stage_ms, score, seed, volleys;
    uint32_t obstacle_ms, target_passes, group_clear_ms;
    uint8_t lives, wave, groups_spawned;
    float target_x;
} SfRun;

// Restart is a complete reset with a deterministic, local PRNG; no persisted progress.
void sf_restart(SfRun *run, uint32_t seed);
// bank is normalized after grip calibration; tap is a single press edge, never a held finger.
void sf_step(SfRun *run, float bank, bool tap);
bool sf_playing(uint8_t stage);
bool sf_aligned(const SfRun *run);
const char *sf_stage_name(uint8_t stage);
