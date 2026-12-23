#include "track.h"

#include "tune.h"

static const RlSection RL_DESERT_S[] = {{0, 0}, {20, 70}, {40, -20}, {55, 0}, {72, -50}, {81, 50}, {90, 0}};
// Desert Canyon: broad bends, one mud patch, a dirt ramp on the left with a flat bypass, two isolated rocks.
// Pro (the top three levels): from rung 19 a rock mid-road before the ramp and one on the left shoulder.
static const RlFeature RL_DESERT_F[] = {
    {RL_PICKUP, 80, 0, 0, 0, RL_BOOST, 0, 0},       {RL_SLOW, 450, 40, -45, 35, 0, 0, 0},
    {RL_PICKUP, 470, 0, 50, 0, RL_ROCKET, 0, 0},    {RL_RAMP, 600, 0, -50, 35, 0, 0, 0},
    {RL_PICKUP, 611, 0, -50, 0, RL_BOOST, 1, 0},    {RL_OBSTACLE, 760, 6, 75, 16, 0, 0, 0},
    {RL_OBSTACLE, 850, 6, -75, 16, 0, 0, 0},        {RL_PICKUP, 940, 0, 30, 0, RL_ROCKET, 0, 0},
    {RL_OBSTACLE, 540, 6, 0, 16, 0, 0, 19},         {RL_OBSTACLE, 500, 6, -70, 16, 0, 0, 19},
};
// Industrial Ruins: a left bend with crates on the inside shoulder, a yard of two oil patches, a loading-dock
// ramp over rough ground, a gantry chicane with crates on alternate shoulders. No Pro hazard.
static const RlSection RL_INDUSTRIAL_S[] = {{0, 0}, {18, -60}, {38, 0}, {54, 0}, {70, 55}, {79, -55}, {88, 0}};
static const RlFeature RL_INDUSTRIAL_F[] = {
    {RL_PICKUP, 90, 0, 0, 0, RL_ROCKET, 0, 0},      {RL_OBSTACLE, 280, 6, -80, 18, 0, 0, 0},
    {RL_PICKUP, 330, 0, 40, 0, RL_ROCKET, 0, 0},    {RL_SLOW, 420, 30, -55, 30, 0, 0, 0},
    {RL_SLOW, 460, 30, 55, 30, 0, 0, 0},            {RL_PICKUP, 510, 0, 0, 0, RL_BOOST, 0, 0},
    {RL_RAMP, 600, 0, 50, 35, 0, 0, 0},             {RL_SLOW, 612, 8, 50, 30, 0, 0, 0},
    {RL_PICKUP, 611, 0, 50, 0, RL_BOOST, 1, 0},     {RL_OBSTACLE, 750, 6, -80, 18, 0, 0, 0},
    {RL_OBSTACLE, 840, 6, 80, 18, 0, 0, 0},         {RL_PICKUP, 930, 0, -30, 0, RL_BOOST, 0, 0},
};
// Snow Track: dark grippy asphalt, marked ice patches on the outside of the long bends, slush outside the
// S-bend, a snow-bank ramp with a wide dry landing. No Pro hazard.
static const RlSection RL_SNOW_S[] = {{0, 0}, {20, 60}, {40, -50}, {49, 50}, {58, 0}, {74, -55}, {90, 0}};
static const RlFeature RL_SNOW_F[] = {
    {RL_PICKUP, 80, 0, 0, 0, RL_BOOST, 0, 0},       {RL_ICE, 280, 40, -45, 35, 0, 0, 0},
    {RL_SLOW, 430, 30, 75, 25, 0, 0, 0},            {RL_PICKUP, 470, 0, 0, 0, RL_ROCKET, 0, 0},
    {RL_SLOW, 520, 30, -75, 25, 0, 0, 0},           {RL_RAMP, 630, 0, 45, 35, 0, 0, 0},
    {RL_PICKUP, 641, 0, 45, 0, RL_BOOST, 1, 0},     {RL_ICE, 800, 40, 45, 35, 0, 0, 0},
    {RL_PICKUP, 940, 0, -30, 0, RL_ROCKET, 0, 0},
};
// Night Run: lit bends, puddles on alternating sides of the plaza, an overpass ramp, two marked barriers.
// Pro: a barrier right of center after the overpass.
static const RlSection RL_NIGHT_S[] = {{0, 0}, {18, 60}, {38, 0}, {54, 0}, {72, -55}, {81, 55}, {90, 0}};
static const RlFeature RL_NIGHT_F[] = {
    {RL_PICKUP, 80, 0, 0, 0, RL_BOOST, 0, 0},       {RL_PICKUP, 300, 0, -30, 0, RL_ROCKET, 0, 0},
    {RL_SLOW, 410, 30, -55, 30, 0, 0, 0},           {RL_PICKUP, 455, 0, 0, 0, RL_ROCKET, 0, 0},
    {RL_SLOW, 470, 30, 55, 30, 0, 0, 0},            {RL_RAMP, 610, 0, -50, 35, 0, 0, 0},
    {RL_PICKUP, 621, 0, -50, 0, RL_BOOST, 1, 0},    {RL_OBSTACLE, 770, 6, 80, 18, 0, 0, 0},
    {RL_OBSTACLE, 860, 6, -80, 18, 0, 0, 0},        {RL_PICKUP, 940, 0, 30, 0, RL_BOOST, 0, 0},
    {RL_OBSTACLE, 660, 6, 40, 18, 0, 0, 19},
};

#define RL_N(f) (int)(sizeof f / sizeof f[0])

const RlTrack RL_TRACK[RL_TRACKS] = {
    {"Desert Canyon", "Desert", "Canyon", 900, RL_DESERT_S, RL_N(RL_DESERT_S), RL_DESERT_F, RL_N(RL_DESERT_F)},
    {"Industrial Ruins", "Industrial", "Ruins", 1050, RL_INDUSTRIAL_S, RL_N(RL_INDUSTRIAL_S), RL_INDUSTRIAL_F,
     RL_N(RL_INDUSTRIAL_F)},
    {"Snow Track", "Snow", "Track", 1140, RL_SNOW_S, RL_N(RL_SNOW_S), RL_SNOW_F, RL_N(RL_SNOW_F)},
    {"Night Run", "Night", "Run", 1050, RL_NIGHT_S, RL_N(RL_NIGHT_S), RL_NIGHT_F, RL_N(RL_NIGHT_F)},
};

float rl_curve(const RlTrack *t, float dist) {
    const float pct = rl_lap_pos(t, dist) * 100 / t->length;
    int i = 0;
    while (i + 1 < t->nSections && pct >= t->sections[i + 1].from) i++;
    const float to = t->sections[i].curve / 100.0f;
    const float from = t->sections[i == 0 ? t->nSections - 1 : i - 1].curve / 100.0f;
    const float blend = (pct - t->sections[i].from) / 4;   // ease in over 4% of the lap
    if (blend >= 1) return to;
    const float s = blend * blend * (3 - 2 * blend);
    return from + (to - from) * s;
}
