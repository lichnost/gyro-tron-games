// The grip maths, translated from the original's controls.h and the shared tilt::Steady
// it leans on. The original worked in milli-g ints; the api hands floats in g, so the
// thresholds travel as their g equivalents (800 mg -> 0.8 g etc.) and the arithmetic
// keeps 64-bit squares where the original did.
#include "controls.h"

#include <math.h>
#include <string.h>

// The steady window: the average of the last 300 ms of samples, skipping any sample
// further than 90 mg (0.09 g) from the window's median. 24 samples is the window at
// up to 80 frames a second.
#define SF_STEADY_WINDOW_MS 300
#define SF_STEADY_AGREE_G 0.09f
#define SF_STEADY_SAMPLES 24
#define SF_SAMPLE_GAP_MS 100
#define SF_DEAD_DEG 3.0f

bool sf_plausible(SfGrav g) {
    const float m = g.x * g.x + g.y * g.y + g.z * g.z;
    return m >= 0.8f * 0.8f && m <= 1.2f * 1.2f;
}

bool sf_upright(SfGrav g) {
    return sf_plausible(g) && g.y >= 0.4f && g.x * g.x + g.y * g.y >= 0.65f * 0.65f;
}

float sf_bank(SfGrav g, SfGrav neutral, float full_deg) {
    // The original checked only the neutral, so upside-down gravity still steered at
    // full bank; the wheel grip is broken in any pose that is not upright, and the
    // brief promises zero there - the current reading has to be upright too.
    if (!sf_plausible(g) || !sf_upright(g) || !sf_upright(neutral)) return 0;
    if (g.x * g.x + g.y * g.y < 0.35f * 0.35f) return 0;
    const float cross = g.x * neutral.y - g.y * neutral.x;
    const float dot = g.x * neutral.x + g.y * neutral.y;
    const float angle = atan2f(cross, dot) * (180.0f / 3.14159265f);
    const float amount = (fabsf(angle) - SF_DEAD_DEG) / (full_deg - SF_DEAD_DEG);
    if (amount <= 0) return 0;
    return copysignf(amount > 1 ? 1 : amount, angle);
}

void sf_calibration_reset(SfCalibration *c) {
    memset(c, 0, sizeof(*c));
}

// The reset a moving or lifted grip takes mid-lesson: the window's progress drops, but
// the sample clock survives - the original's reset cleared steady_, duration_ and
// started_ and left lastMs_ alone, and wiping it here would make every dt read as a
// long gap and the lesson would never settle.
static void calibration_drop(SfCalibration *c) {
    c->steady_n = 0;
    c->steady_at = 0;
    c->duration = 0;
    c->started = false;
}

void sf_calibration_add(SfCalibration *c, SfGrav g, uint32_t ms) {
    const uint32_t dt = ms - c->last_ms;
    c->last_ms = ms;
    if (!sf_upright(g)) {
        calibration_drop(c);
        return;
    }
    const float dx = g.x - c->anchor.x, dy = g.y - c->anchor.y, dz = g.z - c->anchor.z;
    const float drift = dx * dx + dy * dy + dz * dz;
    if (!c->started || dt > SF_SAMPLE_GAP_MS || drift > SF_STEADY_AGREE_G * SF_STEADY_AGREE_G) {
        calibration_drop(c);
        c->anchor = g;
        c->started = true;
        c->steady[c->steady_at] = g;
        c->steady_ms[c->steady_at] = ms;
        c->steady_at = (c->steady_at + 1) % SF_STEADY_SAMPLES;
        c->steady_n = 1;
        return;
    }
    c->duration = c->duration + dt > SF_STEADY_MS ? SF_STEADY_MS : c->duration + dt;
    c->steady[c->steady_at] = g;
    c->steady_ms[c->steady_at] = ms;
    c->steady_at = (c->steady_at + 1) % SF_STEADY_SAMPLES;
    if (c->steady_n < SF_STEADY_SAMPLES) c->steady_n++;
}

static float median(float *v, int n) {
    // The middle of n > 0 (the upper one of an even n), as the original's median took.
    for (int i = 1; i < n; i++) {
        const float key = v[i];
        int j = i - 1;
        while (j >= 0 && v[j] > key) {
            v[j + 1] = v[j];
            j--;
        }
        v[j + 1] = key;
    }
    return v[n / 2];
}

// The neutral: the window's agreeing samples averaged, or nothing when the window does
// not yet hold a settled upright grip. The median guards against one wild sample.
bool sf_calibration_get(const SfCalibration *c, SfGrav *neutral) {
    if (c->duration < SF_STEADY_MS || c->steady_n < 2) return false;
    float xs[SF_STEADY_SAMPLES], ys[SF_STEADY_SAMPLES], zs[SF_STEADY_SAMPLES];
    int n = 0;
    for (int i = 0; i < c->steady_n; i++) {
        SfGrav s = c->steady[i];
        if (c->last_ms - c->steady_ms[i] > SF_STEADY_WINDOW_MS) continue;
        if (!sf_plausible(s)) return false;
        xs[n] = s.x;
        ys[n] = s.y;
        zs[n] = s.z;
        n++;
    }
    if (n < 2) return false;
    float mxs[SF_STEADY_SAMPLES], mys[SF_STEADY_SAMPLES], mzs[SF_STEADY_SAMPLES];
    memcpy(mxs, xs, n * sizeof(float));
    memcpy(mys, ys, n * sizeof(float));
    memcpy(mzs, zs, n * sizeof(float));
    const float mx = median(mxs, n), my = median(mys, n), mz = median(mzs, n);
    float sum_x = 0, sum_y = 0, sum_z = 0;
    int k = 0;
    for (int i = 0; i < n; i++) {
        const float dx = xs[i] - mx, dy = ys[i] - my, dz = zs[i] - mz;
        if (dx * dx + dy * dy + dz * dz > SF_STEADY_AGREE_G * SF_STEADY_AGREE_G) continue;
        sum_x += xs[i];
        sum_y += ys[i];
        sum_z += zs[i];
        k++;
    }
    if (k < 2) return false;
    neutral->x = sum_x / k;
    neutral->y = sum_y / k;
    neutral->z = sum_z / k;
    return sf_upright(*neutral);
}

uint16_t sf_calibration_progress(const SfCalibration *c) {
    return (uint16_t)(c->duration * 1000 / SF_STEADY_MS);
}
