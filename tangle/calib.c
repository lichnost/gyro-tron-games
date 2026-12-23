#include "calib.h"

#include <math.h>
#include <string.h>

#define TG_DEG (180.0f / 3.14159265f)
#define TG_TURN_DEG 15.0f
#define TG_WINDOW_MS 300
#define TG_MIN_MG 800.0f
#define TG_MAX_MG 1200.0f
#define TG_AGREE_MG 90.0f
#define TG_SAMPLES 24
#define TG_RING_MS 1200
#define TG_WOBBLE_MS 4000
#define TG_CALM_MS 200
#define TG_MOVE_MS 150
#define TG_TIP_DEG 12.0f

TgTilt tg_from(TgGrav g, TgGrav neutral) {
    const float n = sqrtf(neutral.x * neutral.x + neutral.y * neutral.y + neutral.z * neutral.z);
    if (n < 1) {
        TgTilt t = {g.x, g.y};
        return t;   // no reading to be level with: lying flat
    }
    const float ax = neutral.x / n, ay = neutral.y / n, az = neutral.z / n;
    if (az < -0.9999f) {
        TgTilt t = {g.x, -g.y};
        return t;   // face down: half a turn about x (the rotation below is undefined there)
    }
    // Rodrigues, from a (the neutral) to (0, 0, +1) - the Gyro-Tron's face-up, where Porthole's was (0, 0, -1):
    // v = a x b = (ay, -ax, 0), cos = az; g' = g + v x g + v x (v x g) / (1 + cos). Only x and y are needed.
    const float vx = ay, vy = -ax, k = 1 / (1 + az);
    const float cx = vy * g.z, cy = -vx * g.z, cz = vx * g.y - vy * g.x;
    TgTilt t = {g.x + cx + vy * cz * k, g.y + cy - vx * cz * k};
    return t;
}

bool tg_plausible(TgGrav g) {
    const float m = g.x * g.x + g.y * g.y + g.z * g.z;
    return m >= TG_MIN_MG * TG_MIN_MG && m <= TG_MAX_MG * TG_MAX_MG;
}

void tg_steady_add(TgSteady *st, TgGrav g, uint32_t ms) {
    st->s[st->at] = g;
    st->ms[st->at] = ms;
    st->at = (st->at + 1) % TG_SAMPLES;
    if (st->n < TG_SAMPLES) st->n++;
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

bool tg_steady_get(const TgSteady *st, uint32_t ms, TgGrav *neutral) {
    float v[3][TG_SAMPLES];
    int n = 0;
    for (int i = 0; i < st->n; i++) {
        if (ms - st->ms[i] > TG_WINDOW_MS) continue;
        const TgGrav s = st->s[i];
        const float m2 = s.x * s.x + s.y * s.y + s.z * s.z;
        if (m2 < TG_MIN_MG * TG_MIN_MG || m2 > TG_MAX_MG * TG_MAX_MG) return false;
        v[0][n] = s.x;
        v[1][n] = s.y;
        v[2][n] = s.z;
        n++;
    }
    if (n < 2) return false;
    float med[3];
    for (int a = 0; a < 3; a++) {
        float c[TG_SAMPLES];
        memcpy(c, v[a], n * sizeof(float));
        med[a] = medianf(c, n);
    }
    float sum[3] = {0, 0, 0};
    int k = 0;
    for (int i = 0; i < n; i++) {
        const float dx = v[0][i] - med[0], dy = v[1][i] - med[1], dz = v[2][i] - med[2];
        if (dx * dx + dy * dy + dz * dz > TG_AGREE_MG * TG_AGREE_MG) continue;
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

static bool tg_near(TgGrav g, TgGrav n, float a) {
    const float dx = g.x - n.x, dy = g.y - n.y, dz = g.z - n.z;
    return dx * dx + dy * dy + dz * dz <= a * a;
}

void tg_card_begin(TgCard *c, int pose, bool teach) {
    c->pose = (uint8_t)pose;
    memset(c, 0, sizeof(*c));
    c->neutral = (TgGrav){0, 0, 1000};   // face up: what a card not yet settled on stands for here
    c->avg = c->neutral;
    c->teach = teach;
}

static TgGrav tg_card_avg(const TgCard *c) {
    // a slow running average of the grip (about the last second); an unset one is face up
    if (!c->avg_n) {
        TgGrav g = {0, 0, 1000};
        return g;
    }
    TgGrav g = {c->avg.x, c->avg.y, c->avg.z};
    return g;
}

// Held up like a wheel: screen-plane gravity pointing down the glass.
static bool tg_upright(TgGrav g) {
    const float m = g.x * g.x + g.y * g.y + g.z * g.z;
    if (m < TG_MIN_MG * TG_MIN_MG || m > TG_MAX_MG * TG_MAX_MG) return false;
    return g.y >= 400 && g.x * g.x + g.y * g.y >= 650.0f * 650.0f;
}

// Degrees the board has turned in the screen's plane from the neutral.
static float tg_roll(TgGrav g, TgGrav neutral) {
    const float cross = g.x * neutral.y - g.y * neutral.x, dot = g.x * neutral.x + g.y * neutral.y;
    if (fabsf(cross) < 1 && fabsf(dot) < 1) return 0;
    return atan2f(cross, dot) * TG_DEG;
}

// How far the board is tipped from the neutral, in degrees on each axis.
static bool tg_tipped(TgGrav g, TgGrav neutral) {
    const TgTilt v = tg_from(g, neutral);
    const float n = sqrtf(g.x * g.x + g.y * g.y + g.z * g.z);
    if (n < 1) return false;
    const float tx = asinf(v.x / n) * TG_DEG, ty = asinf(v.y / n) * TG_DEG;
    return sqrtf(tx * tx + ty * ty) >= TG_TIP_DEG;
}

void tg_card_step(TgCard *c, TgGrav g, uint32_t ms, bool tapped) {
    const uint32_t dt = c->started ? ms - c->last_ms : 0;
    c->last_ms = ms;
    c->started = true;
    if (tg_plausible(g)) {
        // a slow running average of the grip, for hands that cannot hold still
        const float k = c->avg_n < 30 ? 1.0f / (float)(++c->avg_n) : 1.0f / 30;
        c->avg.x += (g.x - c->avg.x) * k;
        c->avg.y += (g.y - c->avg.y) * k;
        c->avg.z += (g.z - c->avg.z) * k;
    }
    if (c->phase == TG_CARD_GO) return;
    const bool down = c->pose == TG_WHEEL && !tg_upright(g);
    if (down) return;   // held flat: nothing counts, toward the ring or as the start move
    tg_steady_add(&c->steady, g, ms);
    if (c->phase == TG_CARD_HOLD) {
        TgGrav n;
        const bool on = tg_steady_get(&c->steady, ms, &n) && tg_near(g, n, TG_AGREE_MG) &&
                        (c->pose == TG_TRAY || tg_upright(g));
        c->calm_ms = on ? c->calm_ms + dt : 0;
        // Hands that cannot hold still (asked to rest their elbows already) fill it near their average
        // grip instead: a shaky kid still gets to play, on the grip they hold on average.
        const bool shaky = !on && tg_card_elbows(c) && c->avg_n && tg_plausible(g) &&
                           tg_near(g, tg_card_avg(c), 3 * TG_AGREE_MG);
        if (shaky) n = tg_card_avg(c);
        if (c->calm_ms < TG_CALM_MS && !shaky) {
            c->wobble_ms += dt;   // paused, never back to zero
            return;
        }
        c->still_ms += dt;
        if (c->still_ms < TG_RING_MS) return;
        c->neutral = n;
        c->phase = c->teach ? TG_CARD_SHOW : TG_CARD_GO;
    } else {
        if (tapped) {
            c->phase = TG_CARD_GO;   // the start line looks like a button: a tap starts it too
            return;
        }
        const bool moved = c->pose == TG_WHEEL ? fabsf(tg_roll(g, c->neutral)) >= TG_TURN_DEG
                                               : tg_tipped(g, c->neutral);
        c->move_ms = moved ? c->move_ms + dt : 0;
        if (c->move_ms >= TG_MOVE_MS) c->phase = TG_CARD_GO;
        c->shown_ms += dt;
    }
}

float tg_card_ring(const TgCard *c) { return c->phase == TG_CARD_HOLD ? (float)c->still_ms / TG_RING_MS : 1; }

bool tg_card_elbows(const TgCard *c) { return c->wobble_ms >= TG_WOBBLE_MS; }
