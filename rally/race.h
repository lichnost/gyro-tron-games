// One race: four cars on one circuit, a fixed 20 ms step, no input or drawing dependencies. A verbatim port
// of the original's race.h/race.cpp - cars only move forward along the course, so the unwrapped distance is
// the validated progress: a lap counts only once the whole circuit has been driven, and every gate, ramp and
// hazard is found by sweeping from the last step's distance to this one's.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "track.h"
#include "tune.h"

enum { RL_COUNTDOWN, RL_RACING, RL_FINISHED };

typedef struct {
    float dist, x, vx, speed, top;   // top: dry-road pace (rivals below 1)
    uint32_t boostMs, protectMs, airMs, wobbleMs, lineMs, finishMs;
    uint16_t solid;          // obstacles this car is inside (bit per feature)
    uint8_t grid;
    uint8_t paint;           // which car picture: a rival's color is shuffled every race
    uint8_t wobbleOdds;      // a rival's line error: one new line in this many
    bool careful;            // a rival that steers around slow patches, not only obstacles
    float cut;               // how much a rival cuts a bend
    uint8_t boosts;          // a rival's Boost charges (the player's are the race's inventory)
    bool refill;             // a rival taking its charges back at every lap line
    bool finished;
    bool out;                // not in this race
    uint32_t struckMs;       // a rocket just hit this car: it shakes and flashes
} RlCar;

typedef struct { float dist, x; uint32_t ageMs; bool live; } RlRocket;
typedef struct { float dist, x; uint32_t ms; } RlPuff;

// The kid's car as the garage tuned it; stock is all tier 0, and every rival drives stock (the shell
// passes the garage's tiers to rl_start).
typedef struct {
    float top, accel, steer, iceTau, iceResponse;
    float offroad, slow;
    uint32_t boostMs;
} RlHandling;

typedef struct { float steer; bool boost, rocket; } RlControls;   // steer -1..1; presses are fresh edges

typedef struct {
    const RlTrack *track;
    uint8_t phase;   // RL_COUNTDOWN / RL_RACING / RL_FINISHED
    RlCar car[RL_CARS];
    RlRocket rocket[RL_MAX_ROCKETS];
    RlPuff puff[RL_MAX_PUFFS];
    uint32_t ms, raceMs, cooldownMs, calloutMs, fullMs[2], seed;
    uint32_t hitMs;      // "Hit!" after the player's rocket finds a rival
    uint32_t firstMs;    // race time the player has led, no rival ahead
    uint32_t rivalBoostMs;   // a rival boosted lately: the next one waits
    uint32_t lapStartMs, lapMs[RL_LAPS];   // the player's laps, line to line (0 until driven)
    uint16_t taken;      // pickup gates collected on the player's current lap (bit per feature)
    uint8_t contact;     // car pairs touching last step (bit per pair)
    uint8_t inventory[2];   // BOOST, ROCKET
    uint8_t place, finishedCount, playerLap;
    int8_t level;        // the kid's level on this track (clampLevel): below 0 the rivals are slower
    int8_t rung;         // the ladder rung it puts the rivals on; past LADDER_RUNGS, Pro hazards switch on
    uint16_t rocketsFired, rocketHits, pickups, jumps, impacts;
    uint8_t struck[RL_CARS];   // the player's rocket hits on each rival
    uint8_t tier[RL_PARTS];    // the kid's parts this race (0: stock), and what they make of the car
    RlHandling kit;
} RlRace;

RlHandling rl_handling(const uint8_t *tier);   // NULL: stock
void rl_start(RlRace *r, const RlTrack *t, uint32_t seed, int level, const uint8_t *tier);
int rl_clamp_level(int level, int track);
int rl_rung_of(int level, int track);
int rl_next_level(int level, int track, int place, bool runaway);
bool rl_runaway(const RlRace *r);
void rl_step(RlRace *r, const RlControls *in);
int rl_lap_of(const RlRace *r, int car);
int rl_place_of(const RlRace *r, int car);
void rl_order(const RlRace *r, uint8_t *out);
uint32_t rl_best_lap(const RlRace *r);
float rl_hit_speed(float before, float factor);
bool rl_airborne(const RlCar *c);
float rl_terrain_cap(const RlTrack *t, int rung, float dist, float x, bool *onIce);

static inline float rl_tuned(float cap, const RlHandling *h) {
    return cap == RL_OFFROAD_CAP ? h->offroad : cap == RL_SLOW_CAP ? h->slow : cap;
}
