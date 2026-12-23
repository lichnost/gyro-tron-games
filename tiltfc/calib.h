// Tilt from however the kid holds the watch, ported from the original's shared os/tilt.h and the how-to
// card's state machine (os/howto.h, its TRAY pose). One sign travels: Porthole's face-up gravity reads
// (0, 0, -1) g, the Gyro-Tron api's reads (0, 0, +1) g, so the rotation that lays the neutral flat aims at
// (0, 0, +1) here. Everything else - the steady window, the ring's calm and wobble rules, the start move -
// is the original's, thresholds and all. Gravity is carried in MILLI-g floats (the api's g scaled by 1000),
// so the original's milli-g thresholds port verbatim.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { float x, y, z; } FcGrav;   // gravity, milli-g, screen frame (+x right, +y down, +z into the glass)
typedef struct { float x, y; } FcTilt;      // a tilt in the screen's plane, milli-g

// The tilt away from the kid's neutral: gravity turned by the rotation that lays the neutral flat (face up,
// (0, 0, +1000) here), then its x/y. So every grip gets the same range both ways: from upright, leaning back
// tilts up and leaning forward tilts down, as far as from lying flat.
FcTilt fc_from(FcGrav g, FcGrav neutral);

// About 1 g: not a jolt, a shake or a dead sensor.
bool fc_plausible(FcGrav g);

// The neutral: the average gravity of the last WINDOW_MS, as long as every reading in it is a plausible 1 g.
// A reading more than AGREE_MG from the window's median is a spike and left out, and it takes two that agree.
typedef struct {
    FcGrav s[24];
    uint32_t ms[24];
    int at, n;
} FcSteady;

void fc_steady_add(FcSteady *st, FcGrav g, uint32_t ms);
bool fc_steady_get(const FcSteady *st, uint32_t ms, FcGrav *neutral);

// The Calibrate page's card, its TRAY pose: held flat, a ring fills only while the watch is still (a wobble
// pauses it, never back to zero; after WOBBLE_MS of wobble it asks to rest the elbows), then the two lines
// show and a tip away from the neutral held MOVE_MS - or a tap on the glass - starts the level. The grip the
// ring settled on is the level's neutral. A visit that is not teaching skips the lines: a full ring starts it.
enum { FC_CARD_HOLD, FC_CARD_SHOW, FC_CARD_GO };

typedef struct {
    FcSteady steady;
    FcGrav neutral, avg;
    int avg_n;
    uint32_t still_ms, wobble_ms, calm_ms, move_ms, last_ms, shown_ms;
    uint8_t phase;
    bool teach, started;
} FcCard;

void fc_card_begin(FcCard *c, bool teach);
void fc_card_step(FcCard *c, FcGrav g, uint32_t ms, bool tapped);
float fc_card_ring(const FcCard *c);      // 0..1 while HOLD, 1 after
bool fc_card_elbows(const FcCard *c);     // wobbling long enough: the second line asks to rest the elbows
