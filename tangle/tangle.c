// TANGLE - up to four light trails on a round arena, each steered by tilting the watch. A trail that runs
// into any line or the wall is out. A round pays a point for each trail you outlast (the last one left gets
// 3), and the first to 10 alone takes the match, so a player who never wins a round still sees the score
// move. Solo against three bots.
//
// A port of the Porthole game Tangle (games/tangle). The rules (rules.c) are the original's, verbatim: same
// grid, same seeded bots, same fixed 20 ms step, same closing wall - so a round replays exactly. The look is
// the original's Phosphor: neon vector lines, each a core and two flat glow bands written only where
// brighter, on black. What changed is the frame:
//
//   - the drawing scales the 480-px glass onto the round 233x233 canvas; the trail layer is a canvas of its
//     own painted incrementally (the holes are the ink the trail never laid), composed each frame under the
//     heads, the effects and the words;
//   - the steering is the original's rate control (os/steer.h ported here): the tilt in degrees from how the
//     board was held at the round's start sets the turn rate, through the dead zone and the expo curve; a
//     wheel grip turns about the glass, a hand grip points the trail the way the board is tipped;
//   - Porthole's shell becomes the platform's own: swipe left opens the console pause menu, and the how-to
//     card's WHEEL pose (calib.c) settles the first round's neutral;
//   - gravity reads (0, 0, +1) g face up, where Porthole's read (0, 0, -1). Everything else travels.
//
//   tilt          - steer the trail (rate control)
//   tap / PWR     - hop, once a round: over any line, leaving no trail
//   swipe left    - pause menu
//
// Silent, like the original.
//
// Written against tat_api.h alone. Built as a package with tools/mktat.py.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "tat/tat_api.h"

#include "calib.h"
#include "rules.h"
#include "tune.h"

static const tat_api_t *T;

#define SCALE 2
#define CW ((TAT_SCREEN + SCALE - 1) / SCALE)   /* 233 */
#define CC (CW / 2)

// Panel px onto the canvas: the arena's 480-px disc, edge to edge, on the round glass (224 px panel -> 109).
#define TG_K (109.0f / TG_ARENA_R)

// Telemetry: -D TG_DEBUG logs the round a few times a second; -D TG_AUTOPLAY plays matches with a scripted
// you (and skips the card). Neither ships.
// #define TG_DEBUG 1
// #define TG_AUTOPLAY 1

enum { SC_CARD, SC_COUNT, SC_PLAY, SC_OVER, SC_WIN };
static const char *const SCREEN_NAME[] = {"card", "count", "play", "over", "win"};

// The look's colors, the original's palette.
#define TG_RGB_BG 0x03040a
#define TG_RGB_GRID 0x0d2028
#define TG_RGB_INK 0xd9fbff
#define TG_RGB_LIME 0xc4ff3a
#define TG_RGB_ALARM 0xff3b5c
static const uint32_t RGB_COLS[4] = {0x40f0ff, 0xff4fd8, 0xc4ff3a, 0xffb02e};
static const char *const NAMES[4] = {"CYAN", "PINK", "LIME", "AMBER"};
#define TG_RGB_HUD 0x8090a0
#define TG_RGB_HUD_DIM 0x4a5a64
#define TG_RGB_WALL 0xb59cff

static uint32_t mix_rgb(uint32_t a, uint32_t b, int pct) {
    uint32_t o = 0;
    for (int s = 0; s < 24; s += 8) {
        const int ca = (a >> s) & 255, cb = (b >> s) & 255;
        o |= (uint32_t)(ca + (cb - ca) * pct / 100) << s;
    }
    return o;
}

static struct {
    tat_canvas_t *cv;
    TgCard card;
    TgRound *round;      // the grid cells live in PSRAM (rules.h)
    int screen;
    uint8_t score[4], match_winner;
    int you;
    bool dirty, hopped_out, card_next;
    uint32_t ms, page_ms, step_ms, debug_ms, seed, rounds, over_hold;
    int8_t *lum;         // every palette index's brightness, for the pens' where-brighter rule
    uint8_t *layer;      // the trail layer, painted incrementally (canvas px)
    // the trail layer's reading: what each trail has been drawn to
    uint32_t read[4], round_drawn;
    float last_x[4], last_y[4];
} g;

// ---------------------------------------------------------------- the palette and its brightness

static int idx_lum(uint8_t i) { return g.lum ? g.lum[i] : 0; }

static uint8_t col_of[3 * 4 + 8];   // the pens' bands, by player, then the shared inks
static uint8_t col_bg, col_grid, col_ink, col_lime, col_hud, col_hud_dim, col_card;

// The canvas takes the trail layer: the trails live on it, the heads and words go over.
static void paint_layer(void) {
    memcpy(T->canvas_pixels(g.cv), g.layer, (size_t)(CW * CW));
}

static uint8_t make_col(uint32_t rgb) {
    const uint8_t i = T->canvas_color(g.cv, T->rgb((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255));
    g.lum[i] = (uint8_t)(((rgb >> 16) & 255) * 2 + ((rgb >> 8) & 255) + ((rgb & 255) >> 1));
    return i;
}

// A line's look: its core and two glow bands, each a flat colour, and how far out each reaches.
typedef struct { uint8_t c[3]; float r[3], r2[3]; int lumv[3]; } TgPen;

static TgPen pen_of(uint32_t core, uint32_t glow, float half) {
    TgPen p;
    const uint32_t rgb[3] = {core, mix_rgb(TG_RGB_BG, glow, 50), mix_rgb(TG_RGB_BG, glow, 20)};
    const float r[3] = {half, half + 1, half + 2.2f};   // the canvas's half scale, the bands with it
    for (int i = 0; i < 3; i++) {
        p.c[i] = make_col(rgb[i]);
        p.r[i] = r[i];
        p.r2[i] = r[i] * r[i];
        p.lumv[i] = g.lum[p.c[i]];
    }
    return p;
}

static TgPen pen_player(int i, int you) {
    if (i == you) return pen_of(mix_rgb(RGB_COLS[i], 0xffffff, 70), RGB_COLS[i], TG_TRAIL_HALF * TG_K * 2);
    return pen_of(RGB_COLS[i], RGB_COLS[i], TG_TRAIL_HALF * TG_K * 2);
}

// Writes a band's colour where it is brighter than what is there: the crossing of two lines keeps the brighter.
static void put(int x, int y, uint8_t c) {
    if (x < 0 || y < 0 || x >= CW || y >= CW) return;
    const int at = y * CW + x;
    if (g.lum[c] > g.lum[g.layer[at]]) g.layer[at] = c;
}

// A segment with round ends, over the layer.
static void beam(float x0, float y0, float x1, float y1, const TgPen *p) {
    const float R = p->r[2];
    int bx0 = (int)floorf(fminf(x0, x1) - R), by0 = (int)floorf(fminf(y0, y1) - R);
    int bx1 = (int)ceilf(fmaxf(x0, x1) + R) + 1, by1 = (int)ceilf(fmaxf(y0, y1) + R) + 1;
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 > CW) bx1 = CW;
    if (by1 > CW) by1 = CW;
    const float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy, inv = len2 > 0 ? 1 / len2 : 0;
    for (int y = by0; y < by1; y++)
        for (int x = bx0; x < bx1; x++) {
            float px = x + 0.5f - x0, py = y + 0.5f - y0;
            if (len2 > 0) {
                float t = (px * dx + py * dy) * inv;
                t = t < 0 ? 0 : t > 1 ? 1 : t;
                px -= t * dx;
                py -= t * dy;
            }
            const float d2 = px * px + py * py;
            for (int i = 0; i < 3; i++)
                if (d2 <= p->r2[i]) {
                    put(x, y, p->c[i]);
                    break;
                }
        }
}

static void pen_dot(float cx, float cy, const TgPen *p) { beam(cx, cy, cx, cy, p); }

// A circle's outline of radius r: each pixel takes the band its distance from the centre falls in.
static void pen_ring(float cx, float cy, float r, const TgPen *p) {
    const float R = p->r[2], ro = r + R;
    const int y0 = (int)floorf(cy - ro), y1 = (int)ceilf(cy + ro) + 1;
    for (int y = y0; y < y1; y++) {
        const float dy = y + 0.5f - cy, o2 = ro * ro - dy * dy;
        if (o2 < 0) continue;
        const float xo = sqrtf(o2), ri = r - p->r[0] > 0 ? r - p->r[0] : 0;
        const float i2 = ri * ri - dy * dy, xi = i2 > 0 ? sqrtf(i2) : -1;
        const int spans[2][2] = {{(int)floorf(cx - xo), xi < 0 ? (int)ceilf(cx + xo) + 1 : (int)ceilf(cx - xi) + 1},
                                 {xi < 0 ? 0 : (int)floorf(cx + xi), xi < 0 ? 0 : (int)ceilf(cx + xo) + 1}};
        for (int s = 0; s < 2; s++)
            for (int x = spans[s][0]; x < spans[s][1]; x++) {
                const float dx = x + 0.5f - cx, d2 = dx * dx + dy * dy;
                for (int i = 0; i < 3; i++)
                    if (d2 >= (r - p->r[i]) * (r - p->r[i]) && d2 <= (r + p->r[i]) * (r + p->r[i])) {
                        put(x, y, p->c[i]);
                        break;
                    }
            }
    }
}

// ---------------------------------------------------------------- steering (os/steer.h ported)

static float steer_curve(float deg, float dead, float full, float expo) {
    const float a = (fabsf(deg) - dead) / (full - dead);
    if (a <= 0) return 0;
    const float t = a >= 1 ? 1 : a;
    float s = (1 - expo) * t + expo * t * t * t;
    return copysignf(s, deg);
}

static float steer_roll(TgGrav g, TgGrav neutral) {   // degrees, + clockwise as the player sees the glass
    const float cross = g.x * neutral.y - g.y * neutral.x, dot = g.x * neutral.x + g.y * neutral.y;
    if (fabsf(cross) < 1 && fabsf(dot) < 1) return 0;
    return atan2f(cross, dot) * (180.0f / 3.14159265f);
}

typedef struct { float x, y; } TgTip;

static TgTip steer_hand(TgGrav g, TgGrav neutral) {   // the tip from the neutral, in degrees on each axis
    const TgTilt v = tg_from(g, neutral);
    const float n = sqrtf(g.x * g.x + g.y * g.y + g.z * g.z);
    TgTip t = {0, 0};
    if (n < 1) return t;
    t.x = asinf(v.x / n) * (180.0f / 3.14159265f);
    t.y = asinf(v.y / n) * (180.0f / 3.14159265f);
    return t;
}

// The smoother after the spike median (a One Euro filter per axis).
typedef struct {
    TgGrav last[3];
    uint32_t n;
    float s[3], d[3];
    bool set;
} TgFilter;

static void filter_add(TgFilter *f, TgGrav g, uint32_t dtMs) {
    if (g.x * g.x + g.y * g.y + g.z * g.z < 640000 || g.x * g.x + g.y * g.y + g.z * g.z > 1440000) return;
    f->last[f->n % 3] = g;
    f->n++;
    TgGrav m = g;
    if (f->n >= 3) {   // the median of the last three, so one spike never reaches the game
        int a = 0;
        for (int i = 0; i < 3; i++) {
            float lo = 1e9f, hi = -1e9f;
            float v[3] = {f->last[0].x, f->last[1].x, f->last[2].x};
            float w[3] = {f->last[0].y, f->last[1].y, f->last[2].y};
            float u[3] = {f->last[0].z, f->last[1].z, f->last[2].z};
            lo = fminf(fminf(v[0], v[1]), v[2]), hi = fmaxf(fmaxf(v[0], v[1]), v[2]);
            (void)lo;
            (void)hi;
            // the middle of three: sum minus extremes
            m.x = v[0] + v[1] + v[2] - fminf(fminf(v[0], v[1]), v[2]) - fmaxf(fmaxf(v[0], v[1]), v[2]);
            m.y = w[0] + w[1] + w[2] - fminf(fminf(w[0], w[1]), w[2]) - fmaxf(fmaxf(w[0], w[1]), w[2]);
            m.z = u[0] + u[1] + u[2] - fminf(fminf(u[0], u[1]), u[2]) - fmaxf(fmaxf(u[0], u[1]), u[2]);
            a++;
        }
    }
    const float v[3] = {m.x, m.y, m.z};
    if (!f->set || !dtMs) {
        for (int i = 0; i < 3; i++) {
            f->s[i] = v[i];
            f->d[i] = 0;
        }
        f->set = true;
        return;
    }
    const float dt = dtMs / 1000.0f;
    float speed2 = 0;
    for (int i = 0; i < 3; i++) {
        f->d[i] += ((v[i] - f->s[i]) / dt - f->d[i]) * (dt / (dt + 1 / (2 * 3.14159265f * 5)));
        speed2 += f->d[i] * f->d[i];
    }
    const float hz = TG_STEER_MIN_HZ + TG_STEER_BETA * sqrtf(speed2);
    const float a = dt / (dt + 1 / (2 * 3.14159265f * hz));
    for (int i = 0; i < 3; i++) f->s[i] += (v[i] - f->s[i]) * a;
}

// The neutral: the average gravity of the last 300 ms, as long as every reading in it is a plausible 1 g.
typedef struct {
    TgGrav s[24];
    uint32_t ms[24];
    int at, n;
} TgNeutral;

static void neutral_add(TgNeutral *st, TgGrav g, uint32_t ms) {
    st->s[st->at] = g;
    st->ms[st->at] = ms;
    st->at = (st->at + 1) % 24;
    if (st->n < 24) st->n++;
}

static bool neutral_get(const TgNeutral *st, uint32_t ms, TgGrav *out) {
    float v[3][24];
    int n = 0;
    for (int i = 0; i < st->n; i++) {
        if (ms - st->ms[i] > 300) continue;
        const TgGrav s = st->s[i];
        const float m2 = s.x * s.x + s.y * s.y + s.z * s.z;
        if (m2 < 640000 || m2 > 1440000) return false;
        v[0][n] = s.x;
        v[1][n] = s.y;
        v[2][n] = s.z;
        n++;
    }
    if (n < 2) return false;
    float med[3];
    for (int a = 0; a < 3; a++) {
        float c[24];
        memcpy(c, v[a], n * sizeof(float));
        for (int i = 1; i < n; i++) {
            const float key = c[i];
            int j = i - 1;
            while (j >= 0 && c[j] > key) {
                c[j + 1] = c[j];
                j--;
            }
            c[j + 1] = key;
        }
        med[a] = c[n / 2];
    }
    float sum[3] = {0, 0, 0};
    int k = 0;
    for (int i = 0; i < n; i++) {
        const float dx = v[0][i] - med[0], dy = v[1][i] - med[1], dz = v[2][i] - med[2];
        if (dx * dx + dy * dy + dz * dz > 90.0f * 90.0f) continue;
        sum[0] += v[0][i];
        sum[1] += v[1][i];
        sum[2] += v[2][i];
        k++;
    }
    if (k < 2) return false;
    out->x = sum[0] / k;
    out->y = sum[1] / k;
    out->z = sum[2] / k;
    return true;
}

// One player's stick: the shared filter over the raw gravity, the neutral taken while the countdown runs, and
// the steer it gives (BY_GRIP, the game's way: a wheel's roll or a hand's point, by the grip at the count).
typedef struct {
    TgFilter filter;
    TgNeutral neutral, regrip;
    TgGrav n;            // face up: what an unset stick stands for here (Porthole's was (0, 0, -1000))
    float fx, fy, fz;
    bool set;
} TgStick;

static TgStick stick;

static bool stick_grip_wheel(TgGrav n) {
    return n.x * n.x + n.y * n.y >= TG_WHEEL_GRIP_MG * TG_WHEEL_GRIP_MG;
}

// Straight ahead is the count's hold when it is within NEUTRAL_MAX_DEG of level on the steering axis; a board
// tilted further at GO is steering, not a grip, so straight ahead is level.
static TgGrav near_level(TgGrav n) {
    const float lim = TG_NEUTRAL_MAX_DEG / (180.0f / 3.14159265f);
    if (stick_grip_wheel(n)) {   // the roll from upright, about the glass
        const float m = sqrtf(n.x * n.x + n.y * n.y), a = atan2f(n.x, n.y);
        TgGrav r = n;
        if (fabsf(a) > 1.5708f) return r;   // upside down: no level to keep to
        const float c = fabsf(a) > lim ? 0 : a;
        r.x = lroundf(m * sinf(c));
        r.y = lroundf(m * cosf(c));
        r.z = n.z;
        return r;
    }
    const float m = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);   // the hand: the right edge's tip
    TgGrav r = n;
    if (m < 1) return r;
    const float a = asinf(n.x / m), c = fabsf(a) > lim ? 0 : a;
    if (c == a) return r;
    const float x = m * sinf(c), rest = sqrtf(n.y * n.y + n.z * n.z);
    const float k = rest < 1 ? 0 : sqrtf(m * m - x * x) / rest;
    r.x = lroundf(x);
    r.y = lroundf(n.y * k);
    r.z = lroundf(n.z * k);
    return r;
}

static void stick_put(TgGrav n) {
    stick.n = n;
    stick.fx = n.x;
    stick.fy = n.y;
    stick.fz = n.z;
}

// A still hand a few degrees off straight ahead: straight ahead creeps onto it, so it never turns the trail by
// itself. A real steer is further off and is left alone.
static void stick_follow(uint32_t dt) {
    if (!stick.filter.set) return;
    const TgGrav f = {stick.filter.s[0], stick.filter.s[1], stick.filter.s[2]};
    const float fm = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
    const float nm = sqrtf(stick.fx * stick.fx + stick.fy * stick.fy + stick.fz * stick.fz);
    if (fm < 1 || nm < 1) return;
    const float c = (f.x * stick.fx + f.y * stick.fy + f.z * stick.fz) / (fm * nm);
    if (c < cosf(TG_FOLLOW_DEG / (180.0f / 3.14159265f))) return;
    const float k = fminf(1.0f, dt / (TG_FOLLOW_SEC * 1000));
    stick.fx += (f.x - stick.fx) * k;
    stick.fy += (f.y - stick.fy) * k;
    stick.fz += (f.z - stick.fz) * k;
    stick.n.x = lroundf(stick.fx);
    stick.n.y = lroundf(stick.fy);
    stick.n.z = lroundf(stick.fz);
}

static void stick_arm(void) {
    memset(&stick.filter, 0, sizeof(stick.filter));
    memset(&stick.neutral, 0, sizeof(stick.neutral));
    memset(&stick.regrip, 0, sizeof(stick.regrip));
    stick.set = false;
    stick.n = (TgGrav){0, 0, 1000};
    stick.fx = 0;
    stick.fy = 0;
    stick.fz = 1000;
}

static void stick_feed(TgGrav gv, uint32_t ms, uint32_t dt) {
    filter_add(&stick.filter, gv, dt);
    if (!stick.set) {
        neutral_add(&stick.neutral, gv, ms);
        return;
    }
    stick_follow(dt);
    // The grip changed mid-round and is held there: that hold is straight ahead now, as at the count.
    neutral_add(&stick.regrip, gv, ms);
    TgGrav n;
    if (!neutral_get(&stick.regrip, ms, &n)) return;
    const float p = n.x * n.x + n.y * n.y;
    if (stick_grip_wheel(stick.n) ? p < TG_REGRIP_HAND_MG * TG_REGRIP_HAND_MG
                                  : p > TG_REGRIP_WHEEL_MG * TG_REGRIP_WHEEL_MG)
        stick_put(near_level(n));
}

// The countdown is over: the neutral the board was held still at, or, if it never was, where it is now.
static void stick_settle(void) {
    if (stick.set) return;
    TgGrav n;
    bool held = neutral_get(&stick.neutral, g.ms, &n) && stick.filter.set;
    if (held) {
        const TgGrav f = {stick.filter.s[0], stick.filter.s[1], stick.filter.s[2]};
        const float dx = f.x - n.x, dy = f.y - n.y, dz = f.z - n.z;
        held = dx * dx + dy * dy + dz * dz < TG_HELD_MG * TG_HELD_MG;
    }
    if (!held) n = stick.filter.set ? (TgGrav){stick.filter.s[0], stick.filter.s[1], stick.filter.s[2]}
                                   : (TgGrav){0, 0, 1000};
    stick_put(near_level(n));
    stick.set = true;
}

static void stick_settle_on(TgGrav n) {
    stick_put(near_level(n));
    stick.set = true;
}

static float stick_holding(void) { return stick.set ? 1 : 0; }

static float stick_steer(float heading) {
    if (!stick.set || !stick.filter.set) return 0;
    const TgGrav f = {stick.filter.s[0], stick.filter.s[1], stick.filter.s[2]};
    if (stick_grip_wheel(stick.n)) return steer_curve(steer_roll(f, stick.n), TG_STEER_DEAD_DEG, TG_STEER_FULL_DEG, TG_STEER_EXPO);
    // a hand tips: the trail goes the way the board is tipped, on the screen, easing off near that way
    const TgTip t = steer_hand(f, stick.n);
    const float s = steer_curve(sqrtf(t.x * t.x + t.y * t.y), TG_STEER_DEAD_DEG, TG_STEER_FULL_DEG, TG_STEER_EXPO);
    if (s <= 0) return 0;
    float d = atan2f(t.y, t.x) - heading;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    float e = d * (180.0f / 3.14159265f) / TG_POINT_EASE_DEG;
    if (e > 1) e = 1;
    if (e < -1) e = -1;
    return e * s;
}


static float fx_radius(const TgFx *f, uint32_t ms) {
    const float u = (float)(ms - f->ms) / 1200;
    return f->kind == TG_FX_CRASH ? 4 + u * 40 + 12 : 8 + u * 2 * 50;
}

static bool fx_live(const TgRound *r, const TgFx *f) { return r->ms - f->ms < (f->kind == TG_FX_CRASH ? 1200 : 600); }

static float lift_of(const TgPlayer *p) {
    return p->airMs ? sinf((1 - (float)p->airMs / TG_HOP_MS) * 3.14159265f) : 0;
}

// The backdrop: black, and the arena's faint grid.
static void backdrop(void) {
    const uint8_t bg = make_col(TG_RGB_BG), grid = make_col(TG_RGB_GRID);
    memset(g.layer, bg, (size_t)(CW * CW));
    for (int y = 0; y < CW; y++)
        for (int x = 0; x < CW; x++)
            if ((x / 2) % 6 == 0 && (y / 2) % 6 == 0) g.layer[y * CW + x] = grid;
}

// The wall ring, cyan while it stands, alarm as it closes.
static void arena_wall(void) {
    const TgRound *r = g.round;
    const bool closing = r->ms > TG_WALL_AT_MS;
    const TgPen p = pen_of(closing ? TG_RGB_ALARM : mix_rgb(RGB_COLS[0], 0xffffff, 40),
                           closing ? TG_RGB_ALARM : RGB_COLS[0], 0.65f);
    pen_ring((float)CC, (float)CC, tg_wall(r) * TG_K, &p);
}

// Panel x on the canvas: the arena's centre sits at the canvas's.
#define TG_PX(v) ((v)*TG_K + (CC - TG_CX * TG_K))
#define TG_PY(v) ((v)*TG_K + (CC - TG_CY * TG_K))

// The trails the ink ring has gained since the last frame; the holes are the ink never laid.
static void catch_up(void) {
    const TgRound *r = g.round;
    for (int i = 0; i < 4; i++) {
        uint32_t n = g.read[i];
        const uint32_t from = r->inked[i] - n > TG_INK_RING ? r->inked[i] - TG_INK_RING : n;
        const bool behind = from != n;
        n = from;
        const TgPen p = pen_player(i, g.you);
        for (; n < r->inked[i]; n++) {
            const TgInk *b = &r->ink[i][n % TG_INK_RING];
            if (!b->pen) continue;
            if (n == 0 || (behind && n == from)) {
                pen_dot(TG_PX(b->x), TG_PY(b->y), &p);
                continue;
            }
            const TgInk *a = &r->ink[i][(n - 1) % TG_INK_RING];
            if (a->pen) beam(TG_PX(a->x), TG_PY(a->y), TG_PX(b->x), TG_PY(b->y), &p);
            else pen_dot(TG_PX(b->x), TG_PY(b->y), &p);
        }
        g.read[i] = r->inked[i];
    }
}

// Heads, your ring, the count's direction arrows; the words lie under them.
static void heads(bool count_show) {
    const TgRound *r = g.round;
    for (int i = 0; i < 4; i++) {
        const TgPlayer *p = &r->p[i];
        if (!p->alive) continue;
        const float l = lift_of(p), y = TG_PY(p->y) - l * 5;
        const float x = TG_PX(p->x);
        const TgPen h = pen_of(0xffffff, RGB_COLS[i], (3 + l * 3) * TG_K * 2);
        pen_dot(x, y, &h);
        if (i == g.you) {
            const bool hop_left = !r->p[g.you].hopped;
            const TgPen rp = hop_left ? pen_of(0xffffff, TG_RGB_INK, 0.6f) : pen_of(0x6a7a80, 0x6a7a80, 0.4f);
            pen_ring(x, y, (10 + l * 4) * TG_K * 2, &rp);
            if (count_show) {   // which way you will go
                const float ax = x + cosf(p->a) * 15, ay = y + sinf(p->a) * 15;
                const TgPen a = pen_of(TG_RGB_INK, RGB_COLS[i], 0.6f);
                beam(x + cosf(p->a) * 7, y + sinf(p->a) * 7, ax, ay, &a);
                beam(ax, ay, ax - cosf(p->a - 0.5f) * 4, ay - sinf(p->a - 0.5f) * 4, &a);
                beam(ax, ay, ax - cosf(p->a + 0.5f) * 4, ay - sinf(p->a + 0.5f) * 4, &a);
            }
        }
    }
}

static void effects(void) {
    const TgRound *r = g.round;
    for (int k = 0; k < TG_FX_RING; k++) {
        const TgFx *f = &r->fx[k];
        if (!f->ms || !fx_live(r, f)) continue;
        const float u = (float)(r->ms - f->ms) / 1200;
        const float x = TG_PX((float)f->x), y = TG_PY((float)f->y);
        if (f->kind == TG_FX_CRASH) {
            const float r1 = 3 + u * 20, kk = 1 - u;
            const TgPen p = pen_of(mix_rgb(TG_RGB_BG, RGB_COLS[f->who], (int)(100 * kk)),
                                   mix_rgb(TG_RGB_BG, RGB_COLS[f->who], (int)(100 * kk)), 0.6f);
            for (int i = 0; i < 10; i++) {
                const float a = i * 0.628f + f->who;
                beam(x + cosf(a) * r1, y + sinf(a) * r1, x + cosf(a) * (r1 + 4), y + sinf(a) * (r1 + 4), &p);
            }
            pen_ring(x, y, 2 + u * 15, &p);
        } else {
            const TgPen p = pen_of(mix_rgb(TG_RGB_BG, RGB_COLS[f->who], (int)(100 * (1 - 2 * u))), TG_RGB_BG, 0.5f);
            pen_ring(x, y, 4 + u * 50, &p);
        }
    }
}


// ---------------------------------------------------------------- the pages

static void start_match(void);
static void new_round(void);

static void go(int s) {
    g.screen = s;
    g.page_ms = g.ms;
    T->log("screen=tangle_%s", SCREEN_NAME[s]);
}

static void paint_scores(int y) {
    for (int i = 0; i < 4; i++) {
        const int cx = CC - 48 + i * 32;
        T->canvas_fill_circle(g.cv, cx - 8, y + 4, 2, col_of[i]);
        char s[4];
        snprintf(s, sizeof(s), "%u", g.score[i]);
        const uint8_t ink = g.screen != SC_PLAY ? col_ink : g.round->p[i].alive ? col_hud : col_hud_dim;
        T->canvas_text_centered(g.cv, cx + 6, y - 2, s, ink, 2, true);
    }
}

static void paint_hint(void) {
    const TgRound *r = g.round;
    if (g.you < 0) return;
    const char *h = NULL;
    if (!r->p[g.you].alive) h = "OUT   TAP TO SKIP";
    else if (r->p[g.you].hopped) h = "HOP USED";
    else if (r->ms > TG_WALL_AT_MS - 5000 && r->ms < TG_WALL_AT_MS) {
        static char s[] = "WALL IN 5";
        s[8] = (char)('0' + (TG_WALL_AT_MS - r->ms + 999) / 1000);
        h = s;
    }
    if (h) {
        const uint8_t ink = r->p[g.you].alive ? col_hud : col_ink;
        T->canvas_text_centered(g.cv, CC, 158, h, ink, 1, true);
    }
}

static void paint_card_page(void) {
    // the how-to card over a dark plate: lime ring, the two lines, the pill
    T->canvas_fill_rect(g.cv, 0, 0, CW, CW, col_bg);
    T->canvas_fill_circle(g.cv, CC, CC, 66, col_grid);
    T->canvas_fill_circle(g.cv, CC, CC, 64, col_card);
    const int ring_r = 44;
    const int dots = (int)(tg_card_ring(&g.card) * 72);
    for (int i = 0; i < 72; i++) {
        const float a = -1.5708f + i * 0.0872665f;
        const int x = CC + (int)lroundf(cosf(a) * ring_r), y = CC + 2 + (int)lroundf(sinf(a) * ring_r);
        T->canvas_fill_circle(g.cv, x, y, 1, i < dots ? col_lime : col_grid);
    }
    if (g.card.phase == TG_CARD_HOLD) {
        T->canvas_text_centered(g.cv, CC, CC - 58, "HOLD IT LIKE THIS", col_ink, 1, true);
        T->canvas_text_centered(g.cv, CC, CC + 52, tg_card_elbows(&g.card) ? "REST YOUR ELBOWS" : "KEEP STILL",
                                col_hud, 1, true);
    } else {
        T->canvas_text_centered(g.cv, CC, CC - 58, "TILT TO STEER.", col_ink, 1, true);
        T->canvas_text_centered(g.cv, CC, CC + 46, "TAP TO HOP ONCE.", col_ink, 1, true);
        const char *go_line = "TURN TO START";
        const int w = T->text_width(go_line, 1, true) + 14;
        T->canvas_fill_rect(g.cv, CC - w / 2, CC - 40, w, 15, col_lime);
        T->canvas_text_centered(g.cv, CC, CC - 37, go_line, col_bg, 1, true);
    }
}

static void paint_over_page(void) {
    paint_scores(CW - 18);
    if (g.ms - g.page_ms >= TG_OVER_CARD_MS) {
        // the result card: who took the round, in their colour
        const int w = g.round->winner;
        char s[28];
        if (w < 0) snprintf(s, sizeof(s), "NOBODY TAKES IT");
        else if (w == g.you) snprintf(s, sizeof(s), "ROUND TO YOU");
        else snprintf(s, sizeof(s), "%s TAKES IT", NAMES[w]);
        const uint32_t c = w < 0 ? TG_RGB_INK : RGB_COLS[w];
        T->canvas_text_centered(g.cv, CC, 96, s, make_col(mix_rgb(c, 0xffffff, 30)), 2, true);
        char f[40];
        const int got = g.you >= 0 ? tg_points(g.round, g.you) : 0;
        int top = 0, at_top = 0;
        for (int i = 0; i < 4; i++) top = top > g.score[i] ? top : g.score[i];
        for (int i = 0; i < 4; i++) at_top += g.score[i] == top;
        if (got) snprintf(f, sizeof(f), "+%d FOR YOU", got);
        else if (top >= TG_WIN_POINTS && at_top > 1) snprintf(f, sizeof(f), "TIED ON TOP");
        else if (top >= TG_WIN_POINTS)
            snprintf(f, sizeof(f), "%s HAS %d", g.match_winner == g.you ? "YOU" : NAMES[g.match_winner], top);
        else snprintf(f, sizeof(f), "FIRST TO %d", TG_WIN_POINTS);
        T->canvas_text_centered(g.cv, CC, 114, f, col_ink, 1, true);
    }
}

static void paint_win_page(void) {
    const int w = g.match_winner;
    char s[24];
    if (w == g.you) snprintf(s, sizeof(s), "YOU WIN");
    else snprintf(s, sizeof(s), "%s WINS", w < 0 ? NAMES[0] : NAMES[w]);
    T->canvas_text_centered(g.cv, CC, 52, s, make_col(mix_rgb(RGB_COLS[w < 0 ? 0 : w], 0xffffff, 40)), 3, true);
    for (int i = 0; i < 4; i++) {
        const int y = 84 + i * 18;
        T->canvas_fill_circle(g.cv, CC - 52, y + 4, 2, col_of[i]);
        char n[4];
        snprintf(n, sizeof(n), "%u", g.score[i]);
        const uint8_t ink = make_col(i == w ? 0xffffff : TG_RGB_INK);
        T->canvas_text_centered(g.cv, CC - 22, y, i == g.you ? "YOU" : NAMES[i], ink, 1, true);
        T->canvas_text_centered(g.cv, CC + 34, y, n, ink, 1, true);
    }
    T->canvas_text_centered(g.cv, CC, CW - 30, "TAP TO PLAY AGAIN", col_lime, 1, true);
}

static void draw_page(void) {
    if (g.screen == SC_WIN || g.screen == SC_CARD) {
        // pages of their own: no arena under them
        T->canvas_fill_rect(g.cv, 0, 0, CW, CW, col_bg);
    } else {
        paint_layer();
        arena_wall();
    }
    if (g.screen == SC_COUNT || g.screen == SC_PLAY) paint_hint();
    if (g.screen == SC_PLAY) paint_scores(CW - 18);
    heads(g.screen == SC_COUNT);
    effects();
    if (g.screen == SC_COUNT) {
        const int left = (int)((TG_COUNT_MS - (g.ms - g.page_ms) + 499) / 500);
        char d[2] = {(char)('0' + (left < 1 ? 1 : left > 3 ? 3 : left)), 0};
        T->canvas_text_centered(g.cv, CC, CC - 15, d, make_col(0xffffff), 4, true);
        // the hold ring: lime once settled, cyan filling
        const float holding = stick_holding();
        const TgPen rp = pen_of(holding >= 1 ? TG_RGB_LIME : RGB_COLS[0], RGB_COLS[0], 0.8f);
        for (int i = 0; i < (int)(holding * 48); i++) {
            const float a = -1.5708f + i * 6.2832f / 48;
            pen_dot(CC + cosf(a) * 28, CC + sinf(a) * 28, &rp);
        }
        T->canvas_text_centered(g.cv, CC, CW - 34, "HOLD IT LIKE YOU PLAY", col_ink, 1, true);
        T->canvas_text_centered(g.cv, CC, CW - 24, "THEN KEEP STILL", col_ink, 1, true);
    }
    if (g.screen == SC_OVER) paint_over_page();
    if (g.screen == SC_WIN) paint_win_page();
    if (g.screen == SC_CARD) paint_card_page();
    T->canvas_present(g.cv);
}

// ---------------------------------------------------------------- the game

static void start_match(void) {
    memset(g.score, 0, sizeof(g.score));
    g.rounds = 0;
    g.match_winner = 255;
    g.card_next = true;
    new_round();
}

static void new_round(void) {
    const bool human[4] = {true, false, false, false};
    tg_start(g.round, g.seed++, human);
    g.rounds++;
    g.read[0] = g.read[1] = g.read[2] = g.read[3] = 0;
    stick_arm();
    backdrop();
    if (g.card_next) {
        g.card_next = false;
        tg_card_begin(&g.card, TG_WHEEL, true);
        go(SC_CARD);
        return;
    }
    go(SC_COUNT);
}

static TgGrav grav_now(void) {
    const tat_input_t *in = T->input();
    const TgGrav grav = {in->tilt.ax * 1000, in->tilt.ay * 1000, in->tilt.az * 1000};
    return grav;
}

#if TG_AUTOPLAY
// A scripted you: hold the middle of the free space, like a bot. Deterministic from the round seed.
static float bot_steer(void) {
    const TgRound *r = g.round;
    const TgPlayer *p = &r->p[0];
    float best = -1, pick = 0;
    static const float WAYS[7] = {-1, -0.6f, -0.25f, 0, 0.25f, 0.6f, 1};
    for (int w = 0; w < 7; w++) {
        const float s = WAYS[w];
        float x = p->x, y = p->y, a = p->a, d = 0;
        for (; d < TG_BOT_LOOK; d += TG_BOT_STEP) {
            a += s * r->turn * TG_BOT_STEP / r->speed;
            x += cosf(a) * TG_BOT_STEP;
            y += sinf(a) * TG_BOT_STEP;
            if (tg_blocked(r, x, y, 0)) break;
        }
        if (d > best) {
            best = d;
            pick = s;
        }
    }
    return pick;
}
#endif

static void update_count(void) {
    const uint32_t in_round = g.ms - g.page_ms;
    stick_feed(grav_now(), g.ms, 16);
    if (in_round >= TG_COUNT_MS || in_round >= TG_COUNT_MAX_MS) {
        stick_settle();
        go(SC_PLAY);
    }
}

static void update_play(float dt) {
    const tat_gestures_t *ges = T->gestures();
    const tat_input_t *in = T->input();
    stick_feed(grav_now(), g.ms, 16);
    // a hop: the tap, or PWR; while out, a tap skips the bots' finishing
    const bool tap = ges->tap || (in->pressed & TAT_BTN_B) != 0;
    float steer[4] = {0, 0, 0, 0};
    bool hops[4] = {false, false, false, false};
#if TG_AUTOPLAY
    steer[0] = bot_steer();
    hops[0] = g.round->ms % 2400 < TG_STEP_MS;
#else
    if (stick.set) steer[0] = stick_steer(g.round->p[0].a);
    hops[0] = tap && g.round->p[0].alive;
#endif
    // once you are out, the bots finish the round faster; a tap skips it outright
    const int steps = !g.round->p[0].alive ? (tap ? TG_SKIP_FORWARD : TG_FAST_FORWARD) : 1;
    for (int n = 0; n < steps && !tg_over(g.round); n++) {
        tg_step(g.round, steer, hops);
        hops[0] = false;
    }
    (void)dt;
    if (!tg_over(g.round)) {
#if TG_DEBUG
        if (g.ms - g.debug_ms >= 200) {
            g.debug_ms = g.ms;
            const TgPlayer *p = &g.round->p[0];
            T->log("tg ms=%u you=%s steer=%d x=%d y=%d alive=%d", g.round->ms, p->alive ? "in" : "out",
                   (int)(stick_steer(p->a) * 100), (int)p->x, (int)p->y, tg_alive(g.round));
        }
#endif
        return;
    }
    // the round is over: the score moves, and a match may end
    for (int i = 0; i < 4; i++) {
        const int pts = tg_points(g.round, i);
        g.score[i] = (uint8_t)(g.score[i] + pts > 255 ? 255 : g.score[i] + pts);
    }
    const int leader = tg_leader(g.score);
    g.match_winner = leader >= 0 && g.score[leader] >= TG_WIN_POINTS ? (uint8_t)leader : 255;
    go(SC_OVER);
}

static void tg_update(float dt) {
    if (!g.cv) return;
    if (dt > 1.0f / 20) dt = 1.0f / 20;
    g.ms += (uint32_t)(dt * 1000 + 0.5f);
    const tat_input_t *in = T->input();
    const tat_gestures_t *ges = T->gestures();

    if (T->menu_is_open()) {
        switch (T->menu_update()) {
        case 0: T->menu_toggle_sound(); break;
        case 1:   // quit the match
            start_match();
            T->menu_close();
            break;
        }
        if (!T->menu_is_open()) g.dirty = true;
        return;
    }
    if (ges->swipe_left) {
        T->menu_open();
        return;
    }
    (void)in;

    switch (g.screen) {
    case SC_CARD: {
#if TG_AUTOPLAY
        stick_settle_on((TgGrav){0, 1000, 0});
        go(SC_COUNT);
        break;
#endif
        tg_card_step(&g.card, grav_now(), g.ms, ges->tap);
        if (g.card.phase == TG_CARD_GO) {
            stick_settle_on(g.card.neutral);
            go(SC_COUNT);
        }
        break;
    }
    case SC_COUNT: update_count(); break;
    case SC_PLAY: update_play(dt); break;
    case SC_OVER:
        if (g.ms - g.page_ms >= TG_OVER_MS) {
            if (g.match_winner != 255) go(SC_WIN);
            else new_round();
        }
        break;
    default:
        if (ges->tap) start_match();
        break;
    }
}

static void tg_draw(void) {
    if (!g.cv) return;

    if (T->menu_is_open()) {
        char score[16];
        snprintf(score, sizeof(score), "%d - %d", g.score[g.you], g.score[g.you == 0 ? 1 : 0]);
        const tat_menu_row_t rows[] = {
            T->menu_sound_row(),
            {"NEW MATCH", "GO", T->ui_color(TAT_UI_ACCENT)},
            {"YOU - THEM", score, T->ui_color(TAT_UI_LABEL)},
        };
        T->menu_draw(rows, 3, "PAUSED");
        return;
    }

    draw_page();
}

static void tg_enter(void) { g.dirty = true; }

static void tg_redraw(void) { g.dirty = true; }

static bool tg_keep_awake(void) { return !T->menu_is_open(); }

static void tg_begin(const tat_api_t *api) {
    T = api;
    memset(&g, 0, sizeof(g));
    g.cv = T->canvas_create(SCALE, 0);
    g.lum = T->alloc(256);
    g.layer = T->alloc((size_t)(CW * CW));
    g.round = T->alloc(sizeof(TgRound));
    if (!g.cv || !g.lum || !g.layer || !g.round) {
        T->log("no memory for the arena");
        return;
    }
    g.you = 0;
    memset(g.lum, 0, 256);
    col_bg = make_col(TG_RGB_BG);
    col_grid = make_col(TG_RGB_GRID);
    col_ink = make_col(TG_RGB_INK);
    col_lime = make_col(TG_RGB_LIME);
    col_hud = make_col(TG_RGB_HUD);
    col_hud_dim = make_col(TG_RGB_HUD_DIM);
    col_card = make_col(mix_rgb(TG_RGB_BG, RGB_COLS[0], 45));
    for (int i = 0; i < 4; i++) col_of[i] = make_col(RGB_COLS[i]);
    g.seed = (uint32_t)(T->now_us() / 1000) | 1;
    stick_arm();
    T->log("tangle ready");
    start_match();
}

static void tg_unload(void) {
    if (g.cv) T->canvas_destroy(g.cv);
    g.cv = NULL;
}

const tat_game_t tat_game = {
    .magic = TAT_GAME_MAGIC,
    .api_major = TAT_API_MAJOR,
    .api_minor = TAT_API_MINOR,
    .id = "tangle",
    .name = "TANGLE",
    .accent_r = 64,
    .accent_g = 240,
    .accent_b = 255,
    .assets = NULL,
    .asset_count = 0,
    .begin = tg_begin,
    .enter = tg_enter,
    .update = tg_update,
    .draw = tg_draw,
    .leave = NULL,
    .unload = tg_unload,
    .redraw = tg_redraw,
    .keep_awake = tg_keep_awake,
    .state_save = NULL,
    .state_load = NULL,
};
