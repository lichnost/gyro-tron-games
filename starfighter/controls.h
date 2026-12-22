// Accelerometer-only steering wheel, from the original's controls.h: the screen-plane
// gravity rotates when an upright watch banks, and the angle from the calibrated neutral
// is the bank. The platform's own convention holds - direction comes from gravity and
// signs are never re-derived - so the same rotation of the wrist reads the same on both
// machines. Gravity arrives in g (the api's float axes); the thresholds below are the
// original's milli-g numbers, converted.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SF_BANK_FULL_DEG 20.0f   // a full steering bank, before tilt_sensitivity scales it
#define SF_STEADY_MS 350         // how long an upright, settled grip must hold to calibrate

typedef struct {
    float x, y, z;   // gravity in g, screen-aligned: +x right, +y down
} SfGrav;

// Plausible gravity: a 1 g reading (a jolt or a shake is not a way of holding it).
bool sf_plausible(SfGrav g);
// Upright for the wheel grip: gravity in the screen plane, pointing down the glass.
bool sf_upright(SfGrav g);
// The bank from the neutral: the angle between the two screen-plane gravity vectors,
// with a 3-degree dead zone and full steering at 20 degrees (larger banks capped at 1).
// Not calibrated, or a grip the maths cannot trust, steers zero.
float sf_bank(SfGrav g, SfGrav neutral, float full_deg);

// The grip lesson: a steady-window average the calibration is read from. The anchor
// resets on any implausible sample, a gap over 100 ms, or a sample that moved further
// than the window's agreement radius - so a moving grip or an isolated sample never
// calibrates.
typedef struct {
    SfGrav steady[24];
    uint32_t steady_ms[24];
    int steady_at, steady_n;
    SfGrav anchor;
    uint32_t last_ms, duration;
    bool started;
} SfCalibration;

void sf_calibration_reset(SfCalibration *c);
void sf_calibration_add(SfCalibration *c, SfGrav g, uint32_t ms);
bool sf_calibration_get(const SfCalibration *c, SfGrav *neutral);
uint16_t sf_calibration_progress(const SfCalibration *c);
