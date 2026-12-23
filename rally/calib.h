// Tilt from however the kid holds the watch, ported from the original's shared os/tilt.h and the how-to
// card's state machine (os/howto.h, its TRAY pose). One sign travels: Porthole's face-up gravity reads
// (0, 0, -1) g, the Gyro-Tron api's reads (0, 0, +1) g, so the rotation that lays the neutral flat aims at
// (0, 0, +1) here. Everything else - the steady window, the ring's calm and wobble rules, the start move -
// is the original's, thresholds and all. Gravity is carried in MILLI-g floats (the api's g scaled by 1000),
// so the original's milli-g thresholds port verbatim.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { float x, y, z; } RcGrav;   // gravity, milli-g, screen frame (+x right, +y down, +z into the glass)
typedef struct { float x, y; } RcTilt;      // a tilt in the screen's plane, milli-g

// The tilt away from the kid's neutral: gravity turned by the rotation that lays the neutral flat (face up,
// (0, 0, +1000) here), then its x/y. So every grip gets the same range both ways: from upright, leaning back
// tilts up and leaning forward tilts down, as far as from lying flat.
RcTilt fc_from(RcGrav g, RcGrav neutral);

// About 1 g: not a jolt, a shake or a dead sensor.
bool fc_plausible(RcGrav g);

// The neutral: the average gravity of the last WINDOW_MS, as long as every reading in it is a plausible 1 g.
// A reading more than AGREE_MG from the window's median is a spike and left out, and it takes two that agree.
typedef struct {
    RcGrav s[24];
    uint32_t ms[24];
    int at, n;
} RcSteady;

void fc_steady_add(RcSteady *st, RcGrav g, uint32_t ms);
bool fc_steady_get(const RcSteady *st, uint32_t ms, RcGrav *neutral);

// The Calibrate page's card, its TRAY pose: held flat, a ring fills only while the watch is still (a wobble
// pauses it, never back to zero; after WOBBLE_MS of wobble it asks to rest the elbows), then the two lines
// show and a tip away from the neutral held MOVE_MS - or a tap on the glass - starts the level. The grip the
// ring settled on is the level's neutral. A visit that is not teaching skips the lines: a full ring starts it.
enum { RC_CARD_HOLD, RC_CARD_SHOW, RC_CARD_GO };

typedef struct {
    RcSteady steady;
    RcGrav neutral, avg;
    int avg_n;
    uint32_t still_ms, wobble_ms, calm_ms, move_ms, last_ms, shown_ms;
    uint8_t phase;
    uint8_t pose;   // RC_TRAY: tipped flat, a tip starts; RC_WHEEL: held upright, a turn starts
    bool teach, started;
} RcCard;

enum { RC_TRAY, RC_WHEEL };
void rc_card_begin(RcCard *c, int pose, bool teach);
void rc_card_step(RcCard *c, RcGrav g, uint32_t ms, bool tapped);
float rc_card_ring(const RcCard *c);      // 0..1 while HOLD, 1 after
bool rc_card_elbows(const RcCard *c);     // wobbling long enough: the second line asks to rest the elbows
