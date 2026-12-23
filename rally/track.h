// The four authored circuits, ported as is from the original's track.h/track.cpp. A lap is `length` meters;
// positions are percent of a lap so the tables read like the design. One curvature table drives both the car
// physics and the road drawing, so what the kid sees bending is what pushes the car.
#pragma once
#include <stdint.h>

enum { RL_PICKUP, RL_RAMP, RL_SLOW, RL_ICE, RL_OBSTACLE };
enum { RL_BOOST, RL_ROCKET };

typedef struct { uint8_t from; int8_t curve; } RlSection;   // curve in hundredths: +100 = the sharpest right bend
typedef struct {
    uint8_t kind;
    uint16_t at, len;   // tenths of a percent of the lap: start and length (0 for gates)
    int8_t x, w;        // lateral center and half-width, hundredths of a road half-width
    uint8_t item;       // Pickup: BOOST/ROCKET
    uint8_t raised;     // Pickup: only while airborne
    uint8_t rung;       // 0: always there; else a Pro hazard, on only from this ladder rung up
} RlFeature;

typedef struct {
    const char *name;
    const char *line1;   // the track card's two lines
    const char *line2;
    float length;        // m per lap
    const RlSection *sections;
    int nSections;
    const RlFeature *features;
    int nFeatures;
} RlTrack;

#define RL_TRACKS 4
#define RL_MAX_FEATURES 16   // bits in the race's taken and solid masks
extern const RlTrack RL_TRACK[RL_TRACKS];

static inline float rl_lap_pos(const RlTrack *t, float dist) {   // 0 .. length
    float p = dist - (float)(int)(dist / t->length) * t->length;
    if (p < 0) p += t->length;
    return p;
}
static inline int rl_active(const RlFeature *f, int rung) { return !f->rung || f->rung <= rung; }
static inline float rl_feature_at(const RlTrack *t, const RlFeature *f) { return f->at * t->length / 1000; }
static inline float rl_feature_len(const RlTrack *t, const RlFeature *f) { return f->len * t->length / 1000; }

// m from dist to the middle of f (where an obstacle is drawn), wrapped to within half a lap either way.
static inline float rl_middle_ahead(const RlTrack *t, const RlFeature *f, float dist) {
    const float ahead = rl_feature_at(t, f) + rl_feature_len(t, f) / 2 - rl_lap_pos(t, dist);
    return ahead < -t->length / 2 ? ahead + t->length : ahead > t->length / 2 ? ahead - t->length : ahead;
}

float rl_curve(const RlTrack *t, float dist);   // -1..1, blended across the first 4% of each section
