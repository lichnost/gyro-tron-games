#include "calib.h"

#include <math.h>
#include <string.h>

#define FC_DEG (180.0f / 3.14159265f)
#define FC_WINDOW_MS 300
#define FC_MIN_MG 800.0f
#define FC_MAX_MG 1200.0f
#define FC_AGREE_MG 90.0f
#define FC_SAMPLES 24
#define FC_RING_MS 1200
#define FC_WOBBLE_MS 4000
#define FC_CALM_MS 200
#define FC_MOVE_MS 150
#define FC_TIP_DEG 12.0f

FcTilt fc_from(FcGrav g, FcGrav neutral) {
    const float n = sqrtf(neutral.x * neutral.x + neutral.y * neutral.y + neutral.z * neutral.z);
    if (n < 1) {
        FcTilt t = {g.x, g.y};
        return t;   // no reading to be level with: lying flat
    }
    const float ax = neutral.x / n, ay = neutral.y / n, az = neutral.z / n;
    if (az < -0.9999f) {
        FcTilt t = {g.x, -g.y};
        return t;   // face down: half a turn about x (the rotation below is undefined there)
    }
    // Rodrigues, from a (the neutral) to (0, 0, +1) - the Gyro-Tron's face-up, where Porthole's was (0, 0, -1):
    // v = a x b = (ay, -ax, 0), cos = az; g' = g + v x g + v x (v x g) / (1 + cos). Only x and y are needed.
    const float vx = ay, vy = -ax, k = 1 / (1 + az);
    const float cx = vy * g.z, cy = -vx * g.z, cz = vx * g.y - vy * g.x;
    FcTilt t = {g.x + cx + vy * cz * k, g.y + cy - vx * cz * k};
    return t;
}

bool fc_plausible(FcGrav g) {
    const float m = g.x * g.x + g.y * g.y + g.z * g.z;
    return m >= FC_MIN_MG * FC_MIN_MG && m <= FC_MAX_MG * FC_MAX_MG;
}

void fc_steady_add(FcSteady *st, FcGrav g, uint32_t ms) {
    st->s[st->at] = g;
    st->ms[st->at] = ms;
    st->at = (st->at + 1) % FC_SAMPLES;
    if (st->n < FC_SAMPLES) st->n++;
}

static float medianf(float *v, int n) {
    // the middle of n > 0 (the upper one of an even n)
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

bool fc_steady_get(const FcSteady *st, uint32_t ms, FcGrav *neutral) {
    float v[3][FC_SAMPLES];
    int n = 0;
    for (int i = 0; i < st->n; i++) {
        if (ms - st->ms[i] > FC_WINDOW_MS) continue;
        const FcGrav s = st->s[i];
        const float m2 = s.x * s.x + s.y * s.y + s.z * s.z;
        if (m2 < FC_MIN_MG * FC_MIN_MG || m2 > FC_MAX_MG * FC_MAX_MG) return false;
        v[0][n] = s.x;
        v[1][n] = s.y;
        v[2][n] = s.z;
        n++;
    }
    if (n < 2) return false;
    float med[3];
    for (int a = 0; a < 3; a++) {
        float c[FC_SAMPLES];
        memcpy(c, v[a], n * sizeof(float));
        med[a] = medianf(c, n);
    }
    float sum[3] = {0, 0, 0};
    int k = 0;
    for (int i = 0; i < n; i++) {
        const float dx = v[0][i] - med[0], dy = v[1][i] - med[1], dz = v[2][i] - med[2];
        if (dx * dx + dy * dy + dz * dz > FC_AGREE_MG * FC_AGREE_MG) continue;
        sum[0] += v[0][i];
        sum[1] += v[1][i];
        sum[2] += v[2][i];
        k++;
    }
    if (k < 2) return false;
    neutral->x = sum[0] / k;
    neutral->y = sum[1] / k;
    neutral->z = sum[2] / k;
    return true;
}

// ---------------------------------------------------------------- the card

static bool fc_near(FcGrav g, FcGrav n, float a) {
    const float dx = g.x - n.x, dy = g.y - n.y, dz = g.z - n.z;
    return dx * dx + dy * dy + dz * dz <= a * a;
}

void fc_card_begin(FcCard *c, bool teach) {
    memset(c, 0, sizeof(*c));
    c->neutral = (FcGrav){0, 0, 1000};   // face up: what a card not yet settled on stands for here
    c->avg = c->neutral;
    c->teach = teach;
}

static FcGrav fc_card_avg(const FcCard *c) {
    // a slow running average of the grip (about the last second); an unset one is face up
    if (!c->avg_n) {
        FcGrav g = {0, 0, 1000};
        return g;
    }
    FcGrav g = {c->avg.x, c->avg.y, c->avg.z};
    return g;
}

// How far the board is tipped from the neutral, in degrees on each axis.
static bool fc_tipped(FcGrav g, FcGrav neutral) {
    const FcTilt v = fc_from(g, neutral);
    const float n = sqrtf(g.x * g.x + g.y * g.y + g.z * g.z);
    if (n < 1) return false;
    const float tx = asinf(v.x / n) * FC_DEG, ty = asinf(v.y / n) * FC_DEG;
    return sqrtf(tx * tx + ty * ty) >= FC_TIP_DEG;
}

void fc_card_step(FcCard *c, FcGrav g, uint32_t ms, bool tapped) {
    const uint32_t dt = c->started ? ms - c->last_ms : 0;
    c->last_ms = ms;
    c->started = true;
    if (fc_plausible(g)) {
        // a slow running average of the grip, for hands that cannot hold still
        const float k = c->avg_n < 30 ? 1.0f / (float)(++c->avg_n) : 1.0f / 30;
        c->avg.x += (g.x - c->avg.x) * k;
        c->avg.y += (g.y - c->avg.y) * k;
        c->avg.z += (g.z - c->avg.z) * k;
    }
    if (c->phase == FC_CARD_GO) return;
    fc_steady_add(&c->steady, g, ms);
    if (c->phase == FC_CARD_HOLD) {
        FcGrav n;
        const bool on = fc_steady_get(&c->steady, ms, &n) && fc_near(g, n, FC_AGREE_MG);
        c->calm_ms = on ? c->calm_ms + dt : 0;
        // Hands that cannot hold still (asked to rest their elbows already) fill it near their average
        // grip instead: a shaky kid still gets to play, on the grip they hold on average.
        const bool shaky = !on && fc_card_elbows(c) && c->avg_n && fc_plausible(g) &&
                           fc_near(g, fc_card_avg(c), 3 * FC_AGREE_MG);
        if (shaky) n = fc_card_avg(c);
        if (c->calm_ms < FC_CALM_MS && !shaky) {
            c->wobble_ms += dt;   // paused, never back to zero
            return;
        }
        c->still_ms += dt;
        if (c->still_ms < FC_RING_MS) return;
        c->neutral = n;
        c->phase = c->teach ? FC_CARD_SHOW : FC_CARD_GO;
    } else {
        if (tapped) {
            c->phase = FC_CARD_GO;   // the start line looks like a button: a tap starts it too
            return;
        }
        c->move_ms = fc_tipped(g, c->neutral) ? c->move_ms + dt : 0;
        if (c->move_ms >= FC_MOVE_MS) c->phase = FC_CARD_GO;
        c->shown_ms += dt;
    }
}

float fc_card_ring(const FcCard *c) { return c->phase == FC_CARD_HOLD ? (float)c->still_ms / FC_RING_MS : 1; }

bool fc_card_elbows(const FcCard *c) { return c->wobble_ms >= FC_WOBBLE_MS; }
