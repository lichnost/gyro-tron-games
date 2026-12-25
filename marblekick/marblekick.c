// MARBLE KICK - a wooden labyrinth toy seen from above, a felt pitch inside. Tilt the watch and the ball
// rolls; roll it past the pegs into the goal cut into the rim. Twelve levels ramp up: 1-2 teach tilting,
// 3-4 walls and detours (and the first hole), 5-6 moving defenders, 7-8 the keeper and a goal that swings,
// 9-12 all of it together.
//
// A port of the Porthole game of the same name (games/marble-kick in the Porthole tree). The physics
// (physics.c) and the levels (levels.h) are the original's, verbatim: same panel-px world, same constants,
// same fixed 5 ms substep - so the original's recorded level solutions replay against this port unchanged
// (MK_AUTOPLAY below). What changed is the frame around them:
//
//   - the drawing scales the original's 480-px glass onto the round 233x233 canvas (MK_K below); the level
//     keeps its half-turn on the glass, so the goal sits at the bottom of the watch, clear of the crown;
//   - Porthole's shell becomes the platform's own: swipe left opens the console pause menu, progress is
//     save_get/save_set, and the calibrate page is a port of the how-to card's TRAY pose (calib.c) drawn
//     with the canvas primitives;
//   - the watch lies flat, face up, like the tray it is: gravity reads (0, 0, +1) g where Porthole's read
//     (0, 0, -1), so the tilt rotation in calib.c aims at the other pole. Everything else travels.
//
//   tilt          - roll the ball
//   tap           - start from the calibrate page's lines, advance the goal page, play a coin
//   swipe left    - pause menu
//
// Nothing punishes: no timer, no lives; a hole only sends the ball back to the start; a level is only not
// finished yet. Silent, like the wooden toy it ports.
//
// Written against tat_api.h alone. Built as a package with tools/mktat.py.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tat/tat_api.h"

#include "calib.h"
#include "levels.h"
#include "physics.h"
#include "tune.h"

static const tat_api_t *T;

#define SCALE 2
#define CW ((TAT_SCREEN + SCALE - 1) / SCALE)   /* 233 */
#define CC (CW / 2)

// Panel px (the original's world) onto the canvas. The tray's outer edge, 236 panel px, lands at 113 canvas
// px - inside the 116.5 px the round screen shows, with about the margin the original's rim kept.
#define MK_K 0.48f

// Telemetry: -D MK_DEBUG logs the ball a few times a second; -D MK_AUTOPLAY plays the recorded solutions
// level by level instead of waiting for a kid (and skips the calibrate page). Neither ships.
// #define MK_DEBUG 1
// #define MK_AUTOPLAY 1

// The goal: where its mouth is now, and the screen box its net can reach. `half` is the physics mouth's
// width, in panel px, so the per-pixel net check agrees with what the ball can roll into.
typedef struct { int half; float c, s; int x0, y0, x1, y1; } MkMouth;

enum { SC_HELP, SC_CALIBRATE, SC_PLAY, SC_GOAL, SC_DONE };
static const char *const SCREEN_NAME[] = {"help", "calibrate", "play", "goal", "done"};
#define MK_HELP_PAGES 2

static struct {
    tat_canvas_t *cv;
    MkCard card;
    MkBall ball;
    MkGrav neutral;
    int screen, level;
    int help_page, help_prev;   // the welcome wizard's page, and the screen it returns to
    int save_level, save_stars[12], help_seen;
    uint8_t got_stars;
    bool first_run, dirty;
    uint32_t ms, page_ms, step_ms, debug_ms;
    MkMouth m_now;   // where the goal is now, for the tray's net and the shadows drawn under things
} g;

// ---------------------------------------------------------------- colors

// The tray's materials, lit and in shade (render.cpp's table, baked 70% shade and all).
enum { M_WALNUT_EDGE, M_WALNUT, M_MAPLE, M_GRAIN, M_LIP, M_FELT_A, M_FELT_B, M_CHALK, M_NET, M_NET_LINE, M_LINE };
static uint8_t C_MAT[11][2];
static uint8_t C_BRASS, C_BRASS_DARK, C_BRASS_HI, C_RAIL_SIDE, C_STAR_RING;
static uint8_t C_PEG, C_PEG_HI, C_PEG_DARK, C_SHINE, C_BALL, C_PENT, C_WHITE, C_HOLE_DARK, C_HOLE_DEEP;
static uint8_t C_SUNK_EDGE[3], C_SUNK_BODY[3];
static uint8_t C_FACE, C_SIDE, C_INK[3], C_TEXT, C_DIM, C_CARD_BG, C_SKIN;
static const uint32_t MAT_RGB[11] = {0x3E2615, 0x5A3A22, 0xE3BD83, 0xC99E62, 0xB8915C,
                                     0x2F7D4F, 0x3A8E5C, 0xEFE7D2, 0x1C2E22, 0x8FA08E, 0x7DB88E};

// ---------------------------------------------------------------- small helpers

// Palette bookkeeping: every colour the game makes is remembered, so the how-to card's shade (which halves
// each channel of everything under it) can find the dimmed palette entry of any pixel's index.
static uint32_t pal_rgb[256];
static bool pal_dim_done[256];
static uint8_t pal_dim[256];

static uint8_t col(uint32_t rgb) {
    const uint8_t i = T->canvas_color(g.cv, T->rgb((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255));
    pal_rgb[i] = rgb;
    return i;
}

static int ds(float v) { return (int)lroundf(v * MK_K); }      // a panel-px distance on the canvas
static int sx(float x) { return CC - (int)lroundf(x * MK_K); } // the level's x and y on the screen
static int sy(float y) { return CC - (int)lroundf(y * MK_K); }

static int isqrt(int v) {
    if (v <= 0) return 0;   // a negative argument used to spin here: 0 > v stays true at bit 0
    int r = 0, bit = 1 << 30;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

// Even-odd scanline fill of a small polygon; the canvas has no polygon of its own and the star, the ball's
// pentagon, the pennants and the play arrow are all polys in the original.
static void poly_fill(const int *pts, int n, uint8_t col) {
    int y0 = CW, y1 = -1;
    for (int i = 0; i < n; i++) {
        if (pts[2 * i + 1] < y0) y0 = pts[2 * i + 1];
        if (pts[2 * i + 1] > y1) y1 = pts[2 * i + 1];
    }
    if (y0 < 0) y0 = 0;
    if (y1 >= CW) y1 = CW - 1;
    int xs[16];
    for (int y = y0; y <= y1; y++) {
        int nx = 0;
        for (int i = 0; i < n && nx < 15; i++) {
            const int j = (i + 1) % n, ya = pts[2 * i + 1], yb = pts[2 * j + 1];
            if ((ya <= y && yb > y) || (yb <= y && ya > y)) {
                const float t = (float)(y - ya) / (float)(yb - ya);
                int x = (int)floorf(pts[2 * i] + (pts[2 * j] - pts[2 * i]) * t);
                if (x < 0) x = 0;
                if (x > CW - 1) x = CW - 1;
                xs[nx++] = x;
            }
        }
        for (int i = 1; i < nx; i++) {   // the crossings, left to right
            const int key = xs[i];
            int j = i - 1;
            while (j >= 0 && xs[j] > key) {
                xs[j + 1] = xs[j];
                j--;
            }
            xs[j + 1] = key;
        }
        for (int k = 0; k + 1 < nx; k += 2) T->canvas_fill_rect(g.cv, xs[k], y, xs[k + 1] - xs[k] + 1, 1, col);
    }
}

// A filled rectangle with rounded corners (canvas::roundBox): the blocks, the card's pill and the card's
// hand grips are round boxes in the original.
static void round_box(int x0, int y0, int x1, int y1, int r, uint8_t col) {
    if (r > (x1 - x0) / 2) r = (x1 - x0) / 2;
    if (r > (y1 - y0) / 2) r = (y1 - y0) / 2;
    const int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hh = (y1 - y0) / 2, hw = (x1 - x0) / 2;
    for (int y = y0; y < y1; y++) {
        const int a = abs(y - cy);
        int half;
        if (a <= hh - r) half = hw;
        else {
            const int k = a - (hh - r);
            half = hw - r + isqrt(r * r - k * k);
        }
        int l = cx - half, rr = cx + half;
        if (l < 0) l = 0;
        if (rr > CW) rr = CW;
        if (rr > l) T->canvas_fill_rect(g.cv, l, y, rr - l, 1, col);
    }
}

// ---------------------------------------------------------------- the tray

// Rings of the tray from the outside in, the original's table: ring i covers radii from the next ring's r
// up to its own. mat < 0: the felt (striped, and the halfway line inside the touchline) or the wall's shade.
enum { FELT = -1, FELT_OUT = -2, WALL_SHADE = -3 };
static const struct { int r; int8_t mat; } RINGS_PANEL[] = {
    {2000, M_WALNUT_EDGE}, {236, M_WALNUT}, {217, M_WALNUT_EDGE}, {214, M_MAPLE}, {209, M_GRAIN}, {207, M_MAPLE},
    {201, M_GRAIN}, {199, M_MAPLE}, {195, M_GRAIN}, {194, M_MAPLE}, {191, M_LIP}, {MK_PITCH_R, WALL_SHADE},
    {181, FELT_OUT}, {174, M_LINE}, {171, FELT}, {60, M_LINE}, {57, FELT}, {6, M_LINE}};
#define NRINGS (int)(sizeof RINGS_PANEL / sizeof RINGS_PANEL[0])
static int RING_R[NRINGS];   // canvas px, kept one apart so no ring collapses at half scale

static MkMouth net_at(const MkLevel *l, uint32_t ms) {
    MkMouth m;
    // the level sits half round on the glass, so the goal the physics knows at the level's top is drawn at
    // the screen's bottom, clear of the crown: the net follows goalAngle + PI
    const float a = mk_goal_angle(l, ms) + 3.14159265f;
    m.half = l->goalHalf - MK_POST_R - MK_BALL_R;
    m.c = cosf(a);
    m.s = sinf(a);
    const float w = (float)(l->goalHalf + MK_POST_R + 8), ys[2] = {-248, -165};
    m.x0 = m.y0 = CW;
    m.x1 = m.y1 = -1;
    for (int i = 0; i < 4; i++) {   // the corners of its box in the goal's frame, turned onto the screen
        const float lx = i & 1 ? w : -w, ly = ys[i >> 1];
        const int x = CC + (int)floorf((lx * m.c - ly * m.s) * MK_K) - 8;
        const int y = CC + (int)floorf((lx * m.s + ly * m.c) * MK_K) - 8;
        if (x < m.x0) m.x0 = x;
        if (y < m.y0) m.y0 = y;
        if (x + 17 > m.x1) m.x1 = x + 17;
        if (y + 17 > m.y1) m.y1 = y + 17;
    }
    if (m.x0 < 0) m.x0 = 0;
    if (m.y0 < 0) m.y0 = 0;
    if (m.x1 > CW) m.x1 = CW;
    if (m.y1 > CW) m.y1 = CW;
    return m;
}

static uint8_t felt_at(int y, int ring, bool shade) {
    const bool line = ring == FELT && y >= CC - 1 && y <= CC + 1;   // the halfway line, inside the touchline only
    const int yp = (int)floorf((float)y / MK_K);                    // the stripes, the original's 40 px rhythm
    const int m = line ? M_LINE : (yp / 40) % 2 ? M_FELT_B : M_FELT_A;
    return C_MAT[m][shade || ring == WALL_SHADE];
}

// One run of one ring's material, x1 exclusive. In the rim across the goal, the goal's mouth shows the net.
static void tray_fill(int y, int x0, int x1, int ring, const MkMouth *m, bool shade) {
    if (x0 < 0) x0 = 0;
    if (x1 > CW) x1 = CW;
    if (x0 >= x1) return;
    const int mat = RINGS_PANEL[ring].mat;
    if (mat < 0) {
        T->canvas_fill_rect(g.cv, x0, y, x1 - x0, 1, felt_at(y, mat, shade));
        return;
    }
    const bool net_ring = RING_R[ring] > ds(MK_PITCH_R);   // the net is cut into the rim's wood only
    if (!net_ring || y < m->y0 || y >= m->y1 || x1 <= m->x0 || x0 >= m->x1) {
        T->canvas_fill_rect(g.cv, x0, y, x1 - x0, 1, C_MAT[mat][shade]);
        return;
    }
    if (x0 < m->x0) T->canvas_fill_rect(g.cv, x0, y, m->x0 - x0, 1, C_MAT[mat][shade]);
    if (x1 > m->x1) T->canvas_fill_rect(g.cv, m->x1, y, x1 - m->x1, 1, C_MAT[mat][shade]);
    const int lx0 = x0 > m->x0 ? x0 : m->x0, lx1 = x1 < m->x1 ? x1 : m->x1;
    const float dy = (float)(y - CC) / MK_K;   // back to panel px, where the goal's frame lives
    for (int x = lx0; x < lx1; x++) {
        const float dx = (float)(x - CC) / MK_K, px = dx * m->c + dy * m->s, py = -dx * m->s + dy * m->c;
        const bool in = py < 0 && fabsf(px) < (float)m->half;
        const bool line = (int)floorf(px + 900) % 9 == 0 || (int)floorf(py + 900) % 9 == 0;
        T->canvas_pixel(g.cv, x, y, C_MAT[!in ? mat : line ? M_NET_LINE : M_NET][shade]);
    }
}

static void tray_row(int y, int x0, int x1, const MkMouth *m, bool shade) {
    const int dy = y - CC;
    int h = CW + 2;
    for (int i = 0; i < NRINGS; i++) {
        if (i + 1 >= NRINGS) {
            tray_fill(y, x0 > CC - h ? x0 : CC - h, x1 < CC + 1 + h ? x1 : CC + 1 + h, i, m, shade);
            return;
        }
        const long long v = (long long)RING_R[i + 1] * RING_R[i + 1] - (long long)dy * dy - 1;
        const int in = v > 0 ? isqrt((int)v) : -1;
        if (in < 0) {
            tray_fill(y, x0 > CC - h ? x0 : CC - h, x1 < CC + 1 + h ? x1 : CC + 1 + h, i, m, shade);
            return;
        }
        tray_fill(y, x0 > CC - h ? x0 : CC - h, x1 < CC - in ? x1 : CC - in, i, m, shade);
        tray_fill(y, x0 > CC + 1 + in ? x0 : CC + 1 + in, x1 < CC + 1 + h ? x1 : CC + 1 + h, i, m, shade);
        h = in;
    }
}

static void paint_tray(const MkMouth *m) {
    for (int y = 0; y < CW; y++) tray_row(y, 0, CW, m, false);
}

static void paint_shadow(int x, int y, int r, const MkMouth *m) {
    // the tray in shade under a round thing: light from the upper left
    const int cx = x + 2, cy = y + 3;
    for (int yy = cy - r; yy <= cy + r; yy++) {
        if (yy < 0 || yy >= CW) continue;
        const int h = isqrt(r * r + r - (yy - cy) * (yy - cy));
        const int x0 = cx - h < 0 ? 0 : cx - h, x1 = cx + h + 1 > CW ? CW : cx + h + 1;
        tray_row(yy, x0, x1, m, true);
    }
}

// ---------------------------------------------------------------- a bar (rail, groove, their shadows)

typedef struct { float x0, y0, dx, dy, r; } MkBar;
typedef void (*BarFn)(int y, int l, int r);
static uint8_t bar_color;   // what bar_rows paints, for the callers that draw rather than shade

// Every px (its center) within r of the segment from (x0, y0) along (dx, dy), worked out per row from the
// segment itself, so a slanted bar's edges and its layers stay one even width.
static void bar_run(const MkBar *bar, int y, int *l, int *r) {
    const float ry = (float)y - bar->y0, r2 = bar->r * bar->r + bar->r, l2 = bar->dx * bar->dx + bar->dy * bar->dy;
    float lo = 1e9f, hi = -1e9f;
    for (int end = 0; end < 2; end++) {   // the round ends
        const float ey = ry - end * bar->dy, h2 = r2 - ey * ey;
        if (h2 >= 0) {
            const float h = sqrtf(h2), a = bar->x0 + end * bar->dx;
            if (a - h < lo) lo = a - h;
            if (a + h > hi) hi = a + h;
        }
    }
    // the straight part: along the segment within it, across it within r
    float s0 = -1e9f, s1 = 1e9f;
    for (int pass = 0; pass < 2; pass++) {
        const float k = pass == 0 ? bar->dx : -bar->dy;
        const float m = pass == 0 ? bar->dy * ry - bar->dx * bar->x0 : bar->dx * ry + bar->dy * bar->x0;
        const float a = pass == 0 ? 0 : -sqrtf(r2 * l2), b = pass == 0 ? l2 : sqrtf(r2 * l2);
        if (k == 0) {
            if (m < a || m > b) s1 = -1e9f;
            continue;
        }
        const float t0 = (a - m) / k, t1 = (b - m) / k;
        if (fminf(t0, t1) > s0) s0 = fminf(t0, t1);
        if (fmaxf(t0, t1) < s1) s1 = fmaxf(t0, t1);
    }
    if (l2 > 0 && s0 <= s1) {
        if (s0 < lo) lo = s0;
        if (s1 > hi) hi = s1;
    }
    if (lo > hi) {
        *l = 1;
        *r = 0;
        return;
    }
    *l = (int)ceilf(lo);
    *r = (int)floorf(hi) + 1;
}

static void bar_rows(const MkBar *bar, BarFn f) {
    const float ys0 = bar->y0, ys1 = bar->y0 + bar->dy;
    const int y0 = (int)floorf(ys0 < ys1 ? ys0 : ys1) - (int)bar->r,
              y1 = (int)ceilf(ys0 > ys1 ? ys0 : ys1) + (int)bar->r + 1;
    for (int y = y0; y <= y1; y++) {
        if (y < 0 || y >= CW) continue;
        int l, r;
        bar_run(bar, y, &l, &r);
        if (l < 0) l = 0;
        if (r > CW) r = CW;
        if (r > l) f(y, l, r);
    }
}

static void bar_paint(int y, int l, int r) { T->canvas_fill_rect(g.cv, l, y, r - l, 1, bar_color); }

static void bar_shade(int y, int l, int r) { tray_row(y, l, r, &g.m_now, true); }

static MkBar bar_of(const MkRail *r, float rad, float shx, float shy) {
    MkBar b = {(float)sx(r->x0) + shx, (float)sy(r->y0) + shy, (float)(sx(r->x1) - sx(r->x0)),
               (float)(sy(r->y1) - sy(r->y0)), rad};
    return b;
}

static void paint_rail_shadow(const MkRail *r) {
    const MkBar b = bar_of(r, (float)ds(MK_RAIL_R), 2, 3);
    bar_rows(&b, bar_shade);
}

static void paint_groove(const MkRail *r) {
    // a defender's track: a groove pressed into the felt along its line
    const MkBar b = bar_of(r, (float)ds(3), 0, 0);
    bar_rows(&b, bar_shade);
}

static void paint_rail(const MkRail *r, int layer) {
    // a wooden bar in three layers, each over every bar before the next so joined bars read as one: its
    // dark side, a lit top edge toward the top left, its maple top
    static const uint8_t *COL[3] = {&C_RAIL_SIDE, &C_SHINE, &C_MAT[M_MAPLE][0]};
    static const int INSET[3] = {0, 1, 2};
    const int rad = ds(MK_RAIL_R) - INSET[layer];
    if (rad < 1) return;
    const float sh = layer == 1 ? -1 : 0;
    const MkBar b = bar_of(r, (float)rad, sh, sh);
    bar_color = *COL[layer];
    bar_rows(&b, bar_paint);
}

// ---------------------------------------------------------------- wooden letter blocks

// 5x7 glyphs for the letter blocks, a row per byte, bit 4 the leftmost column - the original's table.
static const struct { char c; uint8_t rows[7]; } GLYPHS[] = {
    {' ', {0, 0, 0, 0, 0, 0, 0}},   // blank: what any other character draws
    {'0', {14, 17, 19, 21, 25, 17, 14}}, {'1', {4, 12, 4, 4, 4, 4, 14}},  {'2', {14, 17, 1, 2, 4, 8, 31}},
    {'3', {30, 1, 1, 14, 1, 1, 30}},     {'4', {2, 6, 10, 18, 31, 2, 2}}, {'5', {31, 16, 30, 1, 1, 17, 14}},
    {'6', {6, 8, 16, 30, 17, 17, 14}},   {'7', {31, 1, 2, 4, 8, 8, 8}},   {'8', {14, 17, 17, 14, 17, 17, 14}},
    {'9', {14, 17, 17, 15, 1, 2, 12}},   {'G', {14, 17, 16, 23, 17, 17, 15}}, {'O', {14, 17, 17, 17, 17, 17, 14}},
    {'A', {14, 17, 17, 31, 17, 17, 17}}, {'L', {16, 16, 16, 16, 16, 16, 31}}, {'!', {4, 4, 4, 4, 4, 0, 4}},
    // the how-to card's words
    {'B', {30, 17, 17, 30, 17, 17, 30}}, {'D', {30, 17, 17, 17, 17, 17, 30}}, {'E', {31, 16, 16, 30, 16, 16, 31}},
    {'F', {31, 16, 16, 30, 16, 16, 16}}, {'H', {17, 17, 17, 31, 17, 17, 17}}, {'I', {14, 4, 4, 4, 4, 4, 14}},
    {'K', {17, 18, 20, 24, 20, 18, 17}}, {'N', {17, 17, 25, 21, 19, 17, 17}}, {'P', {30, 17, 17, 30, 16, 16, 16}},
    {'R', {30, 17, 17, 30, 20, 18, 17}}, {'S', {15, 16, 16, 14, 1, 1, 30}},   {'T', {31, 4, 4, 4, 4, 4, 4}},
    {'U', {17, 17, 17, 17, 17, 17, 14}}, {'W', {17, 17, 17, 21, 21, 21, 10}}, {'Y', {17, 17, 10, 4, 4, 4, 4}},
    {',', {0, 0, 0, 0, 12, 4, 8}},       {'.', {0, 0, 0, 0, 0, 12, 12}},
};

static void glyph_cells(char ch, int x, int y, int s, uint8_t c) {
    const uint8_t *rows = GLYPHS[0].rows;
    for (unsigned i = 0; i < sizeof GLYPHS / sizeof GLYPHS[0]; i++)
        if (GLYPHS[i].c == ch) rows = GLYPHS[i].rows;
    for (int r = 0; r < 7; r++)
        for (int k = 0; k < 5; k++)
            if (rows[r] >> (4 - k) & 1) T->canvas_fill_rect(g.cv, x + k * s, y + r * s, s, s, c);
}

// ---------------------------------------------------------------- the things on the pitch

static void paint_hole(int x, int y, int r) {
    // a dark pocket in the felt with a turned maple lip
    T->canvas_fill_circle(g.cv, x, y, r + 2, C_MAT[M_LIP][0]);   // the original's r+3 lip, at half scale
    T->canvas_fill_circle(g.cv, x, y, r, C_HOLE_DARK);
    T->canvas_fill_circle(g.cv, x + 1, y + 1, r - 3, C_HOLE_DEEP);
}

static void paint_star_pad(int x, int y, int r) {
    // under a star on the felt: a flat dark brass ring round a pad of felt in shade
    T->canvas_fill_circle(g.cv, x, y, r + 4, C_STAR_RING);
    T->canvas_fill_circle(g.cv, x, y, r + 2, C_MAT[M_FELT_B][1]);
}

static void paint_star(int x, int y, int r, bool lit) {
    // five brass points round a middle; unlit, just its dark outline (an empty slot)
    int pts[10][2];
    for (int i = 0; i < 10; i++) {
        const float a = -1.5708f + i * 0.62832f, k = i & 1 ? 0.45f : 1;
        pts[i][0] = x + (int)lroundf(cosf(a) * r * k);
        pts[i][1] = y + (int)lroundf(sinf(a) * r * k);
    }
    const uint8_t fill = lit ? C_BRASS_HI : C_MAT[M_WALNUT][1], edge = lit ? C_BRASS_DARK : C_MAT[M_WALNUT_EDGE][0];
    for (int pass = 0; pass < 2; pass++) {   // the edge a px out, then the fill
        const int grow = pass ? 0 : 1;
        int middle[10];
        for (int i = 0; i < 5; i++) {
            const int *in0 = pts[(2 * i + 9) % 10], *tip = pts[2 * i], *in1 = pts[2 * i + 1];
            const int tri[6] = {in0[0], in0[1], tip[0], tip[1] - (i == 0 ? grow : 0), in1[0], in1[1]};
            poly_fill(tri, 3, pass ? fill : edge);
            middle[2 * i] = in1[0];
            middle[2 * i + 1] = in1[1];
        }
        poly_fill(middle, 5, pass ? fill : edge);
        if (!pass && grow) T->canvas_fill_circle(g.cv, x, y, r * 2 / 5 + grow, edge);
    }
}

static void paint_peg(int x, int y, int r) {
    T->canvas_fill_circle(g.cv, x, y, r, C_PEG_DARK);
    T->canvas_fill_circle(g.cv, x - 1, y - 1, r - 1, C_PEG);   // the original's r-3 body, at half scale
    T->canvas_fill_circle(g.cv, x - r / 4, y - r / 4, r / 2, C_PEG_HI);
    T->canvas_fill_circle(g.cv, x - r * 2 / 5, y - r * 2 / 5, r / 7 + 1, C_SHINE);
}

static void paint_keeper(int x, int y) {
    // a brass peg in a red lacquer band
    T->canvas_fill_circle(g.cv, x, y, ds(18), C_BRASS_DARK);
    T->canvas_fill_circle(g.cv, x - 1, y - 1, ds(16), C_PEG);
    T->canvas_fill_circle(g.cv, x - 1, y - 1, ds(11), C_BRASS);
    T->canvas_fill_circle(g.cv, x - 2, y - 2, 1, C_BRASS_HI);
}

static void paint_post(int x, int y) {
    T->canvas_fill_circle(g.cv, x, y, ds(MK_POST_R), C_BRASS_DARK);
    T->canvas_fill_circle(g.cv, x - 1, y - 1, ds(MK_POST_R) - 1, C_BRASS);
    T->canvas_fill_circle(g.cv, x - 1, y - 1, 1, C_BRASS_HI);
}

static void paint_ball(int x, int y, int r, int dark) {
    // the cream ball with its dark pentagon; dark 1-2: sinking into a hole
    T->canvas_fill_circle(g.cv, x, y, r, C_SUNK_EDGE[dark]);
    T->canvas_fill_circle(g.cv, x - 1, y - 1, r - 1, C_SUNK_BODY[dark]);   // the original's r-2, at half scale
    int p[10];
    for (int i = 0; i < 5; i++) {   // the dark pentagon, point up
        const float a = -1.5708f + i * 1.2566f;
        p[2 * i] = x + (int)lroundf(cosf(a) * r * 0.4f);
        p[2 * i + 1] = y + (int)lroundf(sinf(a) * r * 0.4f);
    }
    poly_fill(p, 5, C_PENT);
    if (!dark) T->canvas_fill_circle(g.cv, x - r * 2 / 5, y - r * 9 / 20, r / 7 + 1, C_WHITE);
}

static void paint_knob(int x, int y) {
    // a brass bumper on the wall at the bottom
    T->canvas_fill_circle(g.cv, x, y, ds(MK_KNOB_R), C_BRASS_DARK);
    T->canvas_fill_circle(g.cv, x - 1, y - 1, ds(MK_KNOB_R) - 1, C_BRASS);
    T->canvas_fill_circle(g.cv, x - 6, y - 6, 2, C_BRASS_HI);
}

static void paint_coin(int x, int y, int number, int r_panel) {
    // a level's number, carved in a brass coin - the original's 5x7 digits, cell by radius (render.cpp's coin)
    const int r = ds((float)r_panel);
    T->canvas_fill_circle(g.cv, x, y, r, C_BRASS_DARK);
    T->canvas_fill_circle(g.cv, x - 1, y - 1, r - 1, C_BRASS);
    const int digits = number >= 10 ? 2 : 1, cell_panel = (r_panel >= 30 ? 5 : 4) - (digits - 1),
              cell = ds((float)cell_panel) > 0 ? ds((float)cell_panel) : 1,
              w = digits * 5 * cell + (digits - 1) * cell;
    if (digits == 2) glyph_cells((char)('0' + number / 10 % 10), x - w / 2, y - 7 * cell / 2, cell, C_INK[0]);
    glyph_cells((char)('0' + number % 10), x + w / 2 - 5 * cell, y - 7 * cell / 2, cell, C_INK[0]);
}

static void paint_play_button(int x, int y, bool pressed) {
    // a red lacquer button with a cream arrow
    if (pressed) y += 1;
    T->canvas_fill_circle(g.cv, x, y, 19, C_PEG_DARK);
    T->canvas_fill_circle(g.cv, x - 1, y - 1, 18, C_PEG);
    T->canvas_fill_circle(g.cv, x - 6, y - 7, 4, C_PEG_HI);
    const int arrow[6] = {x - 5, y - 9, x + 10, y, x - 5, y + 9};
    poly_fill(arrow, 3, C_BALL);
}

static void paint_flag(int x, int y, float angle, int dir) {
    // a pennant on a goalpost, flying outward (dir -1 left, +1 right), turned with the goal about its post
    static const int CLOTH[6] = {0, -1, 27, -11, 0, -20}, STRIPE[6] = {0, -7, 11, -11, 0, -14};
    const float c = cosf(angle), s = sinf(angle);
    int cloth[6], stripe[6];
    for (int i = 0; i < 3; i++) {
        const float px = (float)(CLOTH[2 * i] * dir), py = (float)CLOTH[2 * i + 1];
        const float qx = (float)(STRIPE[2 * i] * dir), qy = (float)STRIPE[2 * i + 1];
        cloth[2 * i] = x + (int)lroundf(px * c - py * s);
        cloth[2 * i + 1] = y + (int)lroundf(px * s + py * c);
        stripe[2 * i] = x + (int)lroundf(qx * c - qy * s);
        stripe[2 * i + 1] = y + (int)lroundf(qx * s + qy * c);
    }
    poly_fill(cloth, 3, C_PEG);
    poly_fill(stripe, 3, C_BALL);
    paint_post(x, y);
}

// ---------------------------------------------------------------- the things on the pitch (words)

static void paint_blocks(const char *s, int x, int y, int cell) {
    int n = 0;
    while (s[n]) n++;
    const int w = 5 * cell + 2 * cell, gap = cell;
    int bx = x - (n * w + (n - 1) * gap) / 2;
    for (int i = 0; i < n; i++, bx += w + gap) {
        round_box(bx, y + cell, bx + w, y + 10 * cell, cell * 2, C_SIDE);   // the block's side, below its face
        round_box(bx, y, bx + w, y + 9 * cell, cell * 2, C_FACE);
        glyph_cells(s[i], bx + cell, y + cell, cell, C_INK[i % 3]);
    }
}

// ---------------------------------------------------------------- confetti

#define MK_CONFETTI_MS 3000

static void paint_confetti(uint32_t ms) {
    if (ms >= MK_CONFETTI_MS) return;
    const uint8_t col[4] = {C_PEG, C_BRASS, C_MAT[M_CHALK][0], C_PEG_HI};
    const float t = ms / 1000.0f;
    for (int i = 0; i < 28; i++) {
        const uint32_t h = (uint32_t)(i + 1) * 2654435761u;
        const int x = 30 + (int)(h % 180) + (int)lroundf(sinf(t * 4 + i) * (4 + (h >> 5) % 5));
        const int y = -10 - (int)((h >> 9) % 110) + (int)lroundf(t * (120 + (h >> 17) % 45));
        const int w = i & 1 ? 5 : 3, hgt = i & 1 ? 3 : 5;
        T->canvas_fill_rect(g.cv, x, y, w, hgt, col[i % 4]);
    }
}

// ---------------------------------------------------------------- touches and presses

// The Done page's coins, three rows of four at the original's grid (its physical px times MK_K), each with
// its best stars under it, and the button that starts the climb over.
static const int COIN_X[4] = {60, 98, 135, 173}, COIN_Y[3] = {61, 99, 137};
#define COIN_R 13
#define GO_X (CC)
#define GO_Y 176
#define GO_R 18

static int pressed_coin(const tat_input_t *in) {
    if (!in->touch.down) return -1;
    const int cx = in->touch.x / SCALE, cy = in->touch.y / SCALE;
    for (int i = 0; i < MK_NUM_LEVELS; i++) {
        const int dx = cx - COIN_X[i % 4], dy = cy - COIN_Y[i / 4];
        if (abs(dx) <= COIN_R + 1 && abs(dy) <= COIN_R + 1) return i;
    }
    return -1;
}

static bool go_pressed(const tat_input_t *in) {
    if (!in->touch.down) return false;
    const int dx = in->touch.x / SCALE - GO_X, dy = in->touch.y / SCALE - GO_Y;
    return dx * dx + dy * dy <= GO_R * GO_R;
}

// ---------------------------------------------------------------- the pages

// A goalpost where the goal is drawn: at the quarter degree its net is drawn at, so the posts never move
// without the net moving with them.
static void post_on_screen(const MkLevel *l, int side, const MkMouth *m, int *px, int *py) {
    const float lx = (float)(side * l->goalHalf),
                ly = -sqrtf((float)(MK_POST_RING * MK_POST_RING - l->goalHalf * l->goalHalf));
    *px = CC + (int)lroundf((lx * m->c - ly * m->s) * MK_K);
    *py = CC + (int)lroundf((lx * m->s + ly * m->c) * MK_K);
}

// Every shadow first, then what casts them, so a shadow never lies on top of a peg; holes and stars lie
// flat on the felt. `things`: the level's pegs, rails, holes and stars (the Done page shows a bare tray).
static void paint_pitch(bool things) {
    const MkLevel *l = &MK_LEVELS[g.level];
    const MkMouth *m = &g.m_now;
    paint_tray(m);   // the tray itself, the goal's net cut into the rim where the goal is
    if (things)
        for (int i = 0; i < l->pegCount; i++)
            if (l->pegs[i].kind == MK_DEFENDER) {
                const MkRail line = {l->pegs[i].x, l->pegs[i].y, l->pegs[i].bx, l->pegs[i].by};
                paint_groove(&line);
            }
    if (things) {
        for (int i = 0; i < l->pegCount; i++) {
            const MkVec c = mk_peg_at(l, &l->pegs[i], g.ball.ms);
            paint_shadow(sx(c.x), sy(c.y), ds((float)l->pegs[i].r), m);
        }
        for (int i = 0; i < l->railCount; i++) paint_rail_shadow(&l->rails[i]);
        for (int side = -1; side <= 1; side += 2) {
            int px, py;
            post_on_screen(l, side, m, &px, &py);
            paint_shadow(px, py, ds(MK_POST_R), m);
        }
        paint_shadow(CC, sy(MK_KNOB_Y), ds(MK_KNOB_R), m);
        if ((g.screen == SC_PLAY || g.screen == SC_GOAL) && !mk_sinking(&g.ball))
            paint_shadow(sx(g.ball.p.x), sy(g.ball.p.y), ds(MK_BALL_R), m);
        for (int i = 0; i < l->holeCount; i++)
            paint_hole(sx(l->holes[i].x), sy(l->holes[i].y), ds((float)l->holes[i].r));
        for (int i = 0; i < MK_STARS; i++) {
            if (g.ball.stars >> i & 1) continue;
            paint_star_pad(sx(l->stars[i].x), sy(l->stars[i].y), ds(MK_STAR_R));
            paint_star(sx(l->stars[i].x), sy(l->stars[i].y), ds(MK_STAR_R + 2), true);
        }
        for (int layer = 0; layer < 3; layer++)
            for (int i = 0; i < l->railCount; i++) paint_rail(&l->rails[i], layer);
        for (int i = 0; i < l->pegCount; i++) {
            const MkVec c = mk_peg_at(l, &l->pegs[i], g.ball.ms);
            if (l->pegs[i].kind == MK_KEEPER) paint_keeper(sx(c.x), sy(c.y));
            else paint_peg(sx(c.x), sy(c.y), ds((float)l->pegs[i].r));
        }
    }
    for (int side = -1; side <= 1; side += 2) {
        int px, py;
        post_on_screen(l, side, m, &px, &py);
        paint_post(px, py);
    }
    if (g.screen == SC_PLAY || g.screen == SC_GOAL) {
        // the ball; dropping into a hole, it shrinks and darkens for SINK_MS, then is gone until it comes
        // back at the start
        if (!mk_sinking(&g.ball)) paint_ball(sx(g.ball.p.x), sy(g.ball.p.y), ds(MK_BALL_R), 0);
        else if (g.ball.sinkMs < MK_SINK_MS) {
            const int r = ds(MK_BALL_R) - ds(MK_BALL_R) * 2 / 3 * (int)g.ball.sinkMs / MK_SINK_MS;
            const int dark = g.ball.sinkMs < 150 ? 0 : g.ball.sinkMs < 330 ? 1 : 2;
            paint_ball(sx(g.ball.p.x), sy(g.ball.p.y), r, dark);
        }
    }
    paint_knob(CC, sy(MK_KNOB_Y));
}

static void paint_flags(void) {
    const MkLevel *l = &MK_LEVELS[g.level];
    const MkMouth *m = &g.m_now;
    const float a = atan2f(m->s, m->c);
    for (int side = -1; side <= 1; side += 2) {
        int px, py;
        post_on_screen(l, side, m, &px, &py);
        paint_flag(px, py, a, side);
    }
}

// ---------------------------------------------------------------- the how-to card (os/howto.cpp ported)

// Everything under the card halves each channel (howto::shade): every pixel's palette index maps to its
// dimmed twin, made once on first use.
static uint8_t dim_color(uint8_t i) {
    if (!pal_dim_done[i]) {
        const uint32_t c = pal_rgb[i];
        pal_dim[i] = col(((c >> 16 & 255) / 2) << 16 | ((c >> 8 & 255) / 2) << 8 | (c & 255) / 2);
        pal_dim_done[i] = true;
    }
    return pal_dim[i];
}

static void card_shade(void) {
    uint8_t *px = T->canvas_pixels(g.cv);
    const int n = CW * CW;
    for (int i = 0; i < n; i++) px[i] = dim_color(px[i]);
}

// One card line, centred on cx with its top at y: the 5x7 glyphs, big at cell 2 and small at cell 1 (the
// original's 4 and 3, at half scale).
static void card_text(const char *s, int cx, int top, uint8_t c, bool big) {
    const int cell = big ? 2 : 1, n = (int)strlen(s), w = n * 6 * cell - cell;
    int x = cx - w / 2;
    for (int i = 0; i < n; i++, x += 6 * cell) {
        char ch = s[i];
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);   // the font has capitals only
        glyph_cells(ch, x, top, cell, c);
    }
}

// An ellipse turned by deg (clockwise), filled row by row - the card's tray board and its glass.
static void ellipse_turned(int cx, int cy, int rx, int ry, float deg, uint8_t c) {
    const float a = deg * 0.017453f, cs = cosf(a), sn = sinf(a);
    const float A = cs * cs / (rx * rx) + sn * sn / (ry * ry),
                B = 2 * cs * sn * (1.0f / (rx * rx) - 1.0f / (ry * ry)),
                C = sn * sn / (rx * rx) + cs * cs / (ry * ry);
    const int h = rx > ry ? rx : ry;
    for (int y = -h; y <= h; y++) {   // A x^2 + B x y + C y^2 <= 1, solved for x on each row
        const float b = B * y, d = b * b - 4 * A * (C * y * y - 1);
        if (d < 0) continue;
        const float r = sqrtf(d);
        int x0 = cx + (int)floorf((-b - r) / (2 * A)), x1 = cx + (int)ceilf((-b + r) / (2 * A)) + 1;
        if (x0 < 0) x0 = 0;
        if (x1 > CW) x1 = CW;
        if (cy + y >= 0 && cy + y < CW && x1 > x0) T->canvas_fill_rect(g.cv, x0, cy + y, x1 - x0, 1, c);
    }
}

// The board and hands in the card's TRAY pose, turned by deg (the lines' state rocks it to show the move).
static void card_picture(int cy, float deg) {
    ellipse_turned(CC, cy, ds(74), ds(28), deg, C_MAT[M_MAPLE][0]);      // the board
    ellipse_turned(CC, cy - 1, ds(62), ds(20), deg, C_MAT[M_FELT_A][0]); // its glass
    const float a = deg * 0.017453f, cs = cosf(a), sn = sinf(a);
    const int w = ds(30), h = ds(40);
    round_box(CC - (int)(cs * ds(77)) - w / 2, cy + ds(22) - (int)(sn * ds(77)) - h / 2,
              CC - (int)(cs * ds(77)) + w / 2, cy + ds(22) - (int)(sn * ds(77)) + h / 2, w / 2, C_SKIN);
    round_box(CC + (int)(cs * ds(77)) - w / 2, cy + ds(22) + (int)(sn * ds(77)) - h / 2,
              CC + (int)(cs * ds(77)) + w / 2, cy + ds(22) + (int)(sn * ds(77)) + h / 2, w / 2, C_SKIN);
}

// The ring round the picture: 72 dots, filling clockwise from the top while the watch holds still.
static void card_ring(float full) {
    const int ring_r = ds(104), dot_r = ds(8) > 0 ? ds(8) : 1;
    const int dots = (int)(full * 72 + 0.5f);
    for (int i = 0; i < 72; i++) {
        const float a = -1.5708f + i * 6.2832f / 72;
        const int x = CC + (int)(cosf(a) * ring_r), y = ds(178) + (int)(sinf(a) * ring_r);
        T->canvas_fill_circle(g.cv, x, y, dot_r, i < dots ? C_BRASS : C_MAT[M_WALNUT][0]);
    }
}

// The Calibrate page's card over the shaded tray: the ring fills while the watch is held still (the picture
// below it is the tray pose), then the two lines and the start pill, rocking the picture (os/howto.cpp).
static void paint_card(void) {
    card_shade();
    if (g.card.phase == MK_CARD_HOLD) {
        card_ring(mk_card_ring(&g.card));
        card_picture(ds(178), 0);
        card_text("HOLD IT FLAT", CC, ds(306), C_TEXT, true);
        card_text(mk_card_elbows(&g.card) ? "REST YOUR ELBOWS" : "KEEP STILL", CC, ds(352), C_BRASS, false);
    } else {
        const float rock =
            14.0f * sinf((float)(g.card.shown_ms / 60 * 60) * 6.2832f / 1600);   // in steps, as the original keys it
        card_picture(ds(168), rock);
        card_text("HOLD FLAT, TIP GENTLY.", CC, ds(276), C_TEXT, false);
        card_text("ROLL IT IN THE GOAL.", CC, ds(318), C_TEXT, false);
        round_box(CC - ds(144), ds(372), CC + ds(144), ds(428), ds(28), C_BRASS);
        card_text("TIP TO START", CC, ds(387), C_INK[0], false);
    }
}

// The welcome wizard, in the how-to card's language: the shaded tray, the chalk lines
// and the brass pill. A tap moves on, a swipe right steps back; the last tap rolls.
static void paint_help(void) {
    card_shade();
    char pg[32];
    snprintf(pg, sizeof(pg), "%d OF %d", g.help_page + 1, MK_HELP_PAGES);
    card_text(pg, CC, ds(120), C_BRASS, false);
    if (g.help_page == 0) {
        card_text("TIP THE TRAY GENTLY.", CC, ds(220), C_TEXT, false);
        card_text("ROLL THE BALL IN THE", CC, ds(262), C_TEXT, false);
        card_text("BRASS GOAL.", CC, ds(304), C_TEXT, false);
    } else {
        card_text("GRAB THE STARS. SWIPE", CC, ds(220), C_TEXT, false);
        card_text("LEFT TO PAUSE OR PLAY", CC, ds(262), C_TEXT, false);
        card_text("IT ALL AGAIN.", CC, ds(304), C_TEXT, false);
    }
    round_box(CC - ds(144), ds(372), CC + ds(144), ds(428), ds(28), C_BRASS);
    card_text(g.help_page == MK_HELP_PAGES - 1 ? "TIP TO ROLL" : "READ ON", CC, ds(387), C_INK[0], false);
}

static void draw_page(void) {
    switch (g.screen) {
    case SC_HELP:
        paint_pitch(true);
        paint_help();
        break;
    case SC_CALIBRATE:
        paint_pitch(true);
        paint_card();
        break;
    case SC_PLAY:
        paint_pitch(true);
        if (!g.first_run) paint_coin(43, 50, g.level + 1, 22);   // the rim at the upper left, as there
        break;
    case SC_GOAL:
        paint_pitch(true);
        paint_flags();
        paint_blocks("GOAL!", CC, 100, 3);
        if (!g.first_run)
            for (int i = 0; i < MK_STARS; i++) paint_star(CC - 27 + 27 * i, 148, 10, g.got_stars >> i & 1);
        break;
    default: {
        paint_pitch(false);   // the bare tray: the level's things are gone, only the posts stay dressed
        paint_flags();
        const tat_input_t *in = T->input();
        const int pressed = pressed_coin(in);
        for (int i = 0; i < MK_NUM_LEVELS; i++) {
            const int x = COIN_X[i % 4], y = COIN_Y[i / 4] + (i == pressed ? 1 : 0);
            paint_coin(x, y, i + 1, 27);
            for (int k = 0; k < MK_STARS; k++) paint_star(x - 7 + 7 * k, y + 16, 3, k < g.save_stars[i]);
        }
        paint_play_button(GO_X, GO_Y, go_pressed(in));
        paint_confetti(g.ms - g.page_ms);
        break;
    }
    }
}

// ---------------------------------------------------------------- what changed: redraw only that

// The pixels on show, named small enough to compare in one memcmp: the ball's spot, its sinking stage and
// stars, the goal's quarter degree, every mover's spot, and each page's own keys. When nothing in it moved,
// the frame is skipped - the screen is static between state changes.
static struct {
    int screen, level;
    int bx, by;
    int sink, stars;
    int goal_key;   // the net's quarter degree
    int peg_x[MK_MAX_PEGS], peg_y[MK_MAX_PEGS];
    int card_key;   // the ring's dots, the phase, the elbows
    int done_key;   // the pressed coin, the confetti's frame, the button
} sig, sig_last;

static int goal_key(const MkMouth *m) { return (int)lroundf(atan2f(m->s, m->c) * 720 / 3.14159265f); }

static bool sig_current(void) {
    const MkLevel *l = &MK_LEVELS[g.level];
    memset(&sig, 0, sizeof(sig));
    sig.screen = g.screen;
    sig.level = g.level;
    sig.bx = sx(g.ball.p.x);
    sig.by = sy(g.ball.p.y);
    sig.sink = !mk_sinking(&g.ball) ? 0 : g.ball.sinkMs >= MK_SINK_MS ? 3 : g.ball.sinkMs < 150 ? 1 : 2;
    sig.stars = g.ball.stars;
    sig.goal_key = goal_key(&g.m_now);
    for (int i = 0; i < l->pegCount; i++) {
        const MkVec c = mk_peg_at(l, &l->pegs[i], g.ball.ms);
        sig.peg_x[i] = sx(c.x);
        sig.peg_y[i] = sy(c.y);
    }
    if (g.screen == SC_CALIBRATE)
        sig.card_key = g.card.phase == MK_CARD_HOLD
                           ? (int)(mk_card_ring(&g.card) * 72) + (g.card.phase << 8) +
                                 (mk_card_elbows(&g.card) ? 1 << 16 : 0)
                           : 1000 + (int)(g.card.shown_ms / 60);   // the picture's rock, a step at a time
    if (g.screen == SC_DONE) {
        const tat_input_t *in = T->input();
        sig.done_key = (pressed_coin(in) + 1) + (go_pressed(in) ? 1 << 4 : 0) +
                       (int)((g.ms - g.page_ms < MK_CONFETTI_MS ? (g.ms - g.page_ms) / 50 + 1 : 0) << 5);
    }
    return memcmp(&sig, &sig_last, sizeof(sig)) == 0;
}

// ---------------------------------------------------------------- the game

static void go(int s) {
    g.screen = s;
    g.page_ms = g.ms;
    g.dirty = true;
    if (s == SC_CALIBRATE) mk_card_begin(&g.card, g.first_run);
    T->log("screen=marblekick_%s", SCREEN_NAME[s]);
}

static void play(int level) {
    g.level = level;
    g.ball = mk_start(&MK_LEVELS[level]);
    g.step_ms = 0;
    go(SC_PLAY);
}

#if MK_AUTOPLAY
// The recorded solutions, fed as tilt: the level plays itself, level after level, to prove the physics
// ported right - every recording was made against the original's simulator. A recording's tilt is the
// level's own (the original's test_marble.cpp replays it without the screen-frame negation the game
// applies to a real sensor reading), so it goes straight through the curve here.
static MkVec autoplay_accel(void) {
    const MkLevel *l = &MK_LEVELS[g.level];
    uint32_t t = g.ball.ms, acc = 0;
    int i = 0;
    while (i < l->steps && acc + l->solution[i].ms <= t) {
        acc += l->solution[i].ms;
        i++;
    }
    MkTilt tilt = {0, 0};
    if (i < l->steps) {
        tilt.x = (float)l->solution[i].tx;
        tilt.y = (float)l->solution[i].ty;
    }
    return mk_tilt_accel(tilt);
}
#endif

static MkGrav grav_now(void) {
    const tat_input_t *in = T->input();
    const MkGrav grav = {in->tilt.ax * 1000, in->tilt.ay * 1000, in->tilt.az * 1000};
    return grav;
}

static void advance(void) {
    g.first_run = false;
    if (g.level + 1 < MK_NUM_LEVELS) play(g.level + 1);
    else go(SC_DONE);
}

static void update_play(float dt) {
    MkVec a = {0, 0};
#if MK_AUTOPLAY
    a = autoplay_accel();
#else
    const MkTilt t = mk_from(grav_now(), g.neutral);
    const MkVec acc = mk_tilt_accel(t);
    a = (MkVec){-acc.x, -acc.y};   // the screen's tilt in the level, which sits half round on the glass
#endif
    float frame_ms = dt * 1000;
    if (frame_ms > MK_MAX_FRAME_MS) frame_ms = MK_MAX_FRAME_MS;
    g.step_ms += (uint32_t)frame_ms;
    for (; g.step_ms >= MK_STEP_MS && !g.ball.goal; g.step_ms -= MK_STEP_MS) mk_step(&g.ball, a);
    if (!g.ball.goal) {
#if MK_DEBUG
        if (g.ms - g.debug_ms >= 200) {
            g.debug_ms = g.ms;
            T->log("mk level=%d x=%d y=%d v=%d stars=%d sink=%u ms=%u", g.level + 1, (int)g.ball.p.x,
                   (int)g.ball.p.y, (int)sqrtf(g.ball.v.x * g.ball.v.x + g.ball.v.y * g.ball.v.y), g.ball.stars,
                   g.ball.sinkMs, g.ball.ms);
        }
#endif
        return;
    }
    if (g.save_level < g.level + 1) {
        g.save_level = g.level + 1;
        T->save_set("level", g.save_level);
    }
    const int got = mk_star_count(g.ball.stars);
    if (g.save_stars[g.level] < got) {
        g.save_stars[g.level] = got;
        char key[8];
        snprintf(key, sizeof(key), "stars%d", g.level);
        T->save_set(key, got);
    }
    g.got_stars = g.ball.stars;
    T->log("mk goal level=%d ms=%u stars=%d", g.level + 1, g.ball.ms, got);
    go(SC_GOAL);
}

static void update_goal(void) {
#if MK_AUTOPLAY
    if (g.ms - g.page_ms >= 300) advance();
    return;
#endif
    const tat_gestures_t *ges = T->gestures();
    if (!ges->tap && g.ms - g.page_ms < MK_GOAL_MS) return;
    advance();
}

// All done: any coin plays its level again, the button starts over from level 1.
static void update_done(void) {
#if MK_AUTOPLAY
    if (!g.first_run) {   // logged once, on the first frame of the page
        T->log("mk autoplay done, all %d levels", MK_NUM_LEVELS);
        g.first_run = true;
    }
    return;
#endif
    const tat_gestures_t *ges = T->gestures();
    if (!ges->tap) return;
    const int cx = ges->x / SCALE, cy = ges->y / SCALE;
    for (int i = 0; i < MK_NUM_LEVELS; i++) {
        const int dx = cx - COIN_X[i % 4], dy = cy - COIN_Y[i / 4];
        if (abs(dx) <= COIN_R + 1 && abs(dy) <= COIN_R + 1) {
            play(i);
            return;
        }
    }
    const int dx = cx - GO_X, dy = cy - GO_Y;
    if (dx * dx + dy * dy <= GO_R * GO_R) play(0);
}

static void update_calibrate(void) {
#if MK_AUTOPLAY
    g.neutral = (MkGrav){0, 0, 1000};
    T->log("mk autoplay level=%d start", g.level + 1);
    play(g.level);
    return;
#endif
    const tat_gestures_t *ges = T->gestures();
    mk_card_step(&g.card, grav_now(), g.ms, ges->tap);
    if (g.card.phase == MK_CARD_GO) {
        g.neutral = g.card.neutral;
        play(g.level);
    }
}

// The welcome wizard: shown once before the grip lesson (a visit that has never
// finished a level, and has not read it yet), always reachable from the pause menu.
// It returns to the screen it came from - the tray waits under it either way.
static void help_open(int from) {
    g.help_prev = from;
    g.help_page = 0;
    go(SC_HELP);
}

static void help_done(void) {
    if (!g.help_seen) {
        g.help_seen = 1;
        T->save_set("help1", 1);
    }
    go(g.help_prev);
}

static void update_help(void) {
    const tat_gestures_t *ges = T->gestures();
    if (ges->swipe_right) {
        if (g.help_page > 0) g.help_page--;
        g.dirty = true;
    } else if (ges->tap && g.ms - g.page_ms >= 250) {
        if (++g.help_page >= MK_HELP_PAGES) help_done();
        else g.dirty = true;
    }
}

static void mk_update(float dt) {
    if (!g.cv) return;
    if (dt > 1.0f / 20) dt = 1.0f / 20;
    g.ms += (uint32_t)(dt * 1000 + 0.5f);

    if (T->menu_is_open()) {
        switch (T->menu_update()) {
        case 0: T->menu_toggle_sound(); break;
        case 1:
            play(g.level);
            T->menu_close();
            break;
        case 2:
            T->menu_close();
            help_open(g.screen);
            break;
        }
        if (!T->menu_is_open()) g.dirty = true;
        return;
    }
    const tat_gestures_t *ges = T->gestures();
    if (ges->swipe_left) {
        T->menu_open();
        return;
    }

    switch (g.screen) {
    case SC_HELP: update_help(); break;
    case SC_CALIBRATE: update_calibrate(); break;
    case SC_PLAY: update_play(dt); break;
    case SC_GOAL: update_goal(); break;
    default: update_done(); break;
    }
}

static void mk_draw(void) {
    if (!g.cv) return;

    if (T->menu_is_open()) {
        char lvl[32];
        snprintf(lvl, sizeof(lvl), "%d OF %d", g.level + 1, MK_NUM_LEVELS);
        const tat_menu_row_t rows[] = {
            T->menu_sound_row(),
            {"RESTART LEVEL", "GO", T->ui_color(TAT_UI_ACCENT)},
            {"HOW TO PLAY", "SHOW", T->ui_color(TAT_UI_ACCENT)},
            {"LEVEL", lvl, T->ui_color(TAT_UI_LABEL)},
        };
        T->menu_draw(rows, 4, "PAUSED");
        return;
    }

    g.m_now = net_at(&MK_LEVELS[g.level], g.ball.ms);
    if (!g.dirty && sig_current()) return;
    sig_last = sig;
    g.dirty = false;

    draw_page();
    T->canvas_present(g.cv);
}

static void mk_enter(void) { g.dirty = true; }   // the screen may have gone dark while we were away

static void mk_redraw(void) { g.dirty = true; }

static bool mk_keep_awake(void) { return !T->menu_is_open() && g.screen != SC_DONE; }

static void mk_begin(const tat_api_t *api) {
    T = api;
    memset(&g, 0, sizeof(g));
    g.cv = T->canvas_create(SCALE, 0);
    if (!g.cv) {
        T->log("no memory for the tray");
        return;
    }
    for (int i = 0; i < NRINGS; i++) {   // the ring radii, scaled, kept one apart so none collapses
        int r = ds((float)RINGS_PANEL[i].r);
        if (i && r >= RING_R[i - 1]) r = RING_R[i - 1] - 1;
        if (r < 0) r = 0;
        RING_R[i] = r;
    }

    for (int i = 0; i < 11; i++)
        for (int k = 0; k < 2; k++) {
            const uint32_t c = k ? ((MAT_RGB[i] >> 16 & 255) * 7 / 10) << 16 | ((MAT_RGB[i] >> 8 & 255) * 7 / 10) << 8 |
                                        (MAT_RGB[i] & 255) * 7 / 10
                                 : MAT_RGB[i];
            C_MAT[i][k] = col(c);
        }

    C_BRASS = col(0xD9A441);
    C_BRASS_DARK = col(0xA67A24);
    C_BRASS_HI = col(0xF2CF7A);
    C_RAIL_SIDE = col(0x8C6A3A);
    C_STAR_RING = col(0x5C4210);
    C_PEG = col(0xB5452F);
    C_PEG_HI = col(0xD8664B);
    C_PEG_DARK = col(0x86301F);
    C_SHINE = col(0xF6E3C8);
    C_BALL = col(0xF7F2E6);
    C_PENT = col(0x2A2420);
    C_WHITE = col(0xFFFFFF);
    C_HOLE_DARK = col(0x16261C);
    C_HOLE_DEEP = col(0x0C150F);
    static const uint32_t SUNK_E[3] = {0xC9BFA8, 0x8C8575, 0x524D44}, SUNK_B[3] = {0xF7F2E6, 0xAAA496, 0x645F55};
    for (int i = 0; i < 3; i++) {
        C_SUNK_EDGE[i] = col(SUNK_E[i]);
        C_SUNK_BODY[i] = col(SUNK_B[i]);
    }
    C_FACE = col(0xF0D5A6);
    C_SIDE = C_MAT[M_LIP][0];   // the blocks' side is the tray's turned lip
    C_INK[0] = col(0x3E2615);
    C_INK[1] = col(0x7A2418);
    C_INK[2] = col(0x1E5234);
    C_TEXT = col(0xEFE7D2);   // chalk, the card's lines
    C_DIM = col(0x9AD1A8);
    C_CARD_BG = col(0x173E27);   // felt in deep shade
    C_SKIN = col(0xEDBE94);   // the card's hands

    T->save_get("level", &g.save_level, MK_NUM_LEVELS + 1);
    for (int i = 0; i < MK_NUM_LEVELS; i++) {
        char key[8];
        snprintf(key, sizeof(key), "stars%d", i);
        T->save_get(key, &g.save_stars[i], MK_STARS + 1);
    }
    T->save_get("help1", &g.help_seen, 0);
#if MK_AUTOPLAY
    g.help_seen = 1;   // the bot has read it
#endif
    g.level = g.save_level < MK_NUM_LEVELS ? g.save_level : 0;
    g.first_run = g.save_level == 0;   // a visit that has never finished a level teaches the grip
    g.ball = mk_start(&MK_LEVELS[g.level]);
    T->log("marblekick ready, level %d", g.level + 1);
    if (g.save_level == 0 && !g.help_seen) help_open(SC_CALIBRATE);
    else go(SC_CALIBRATE);
}

static void mk_unload(void) {
    if (g.cv) T->canvas_destroy(g.cv);
    g.cv = NULL;
}

const tat_game_t tat_game = {
    .magic = TAT_GAME_MAGIC,
    .api_major = TAT_API_MAJOR,
    .api_minor = TAT_API_MINOR,
    .id = "marblekick",
    .name = "MARBLE KICK",
    .accent_r = 217,
    .accent_g = 164,
    .accent_b = 65,
    .assets = NULL,
    .asset_count = 0,
    .begin = mk_begin,
    .enter = mk_enter,
    .update = mk_update,
    .draw = mk_draw,
    .leave = NULL,
    .unload = mk_unload,
    .redraw = mk_redraw,
    .keep_awake = mk_keep_awake,
    .state_save = NULL,
    .state_load = NULL,
};
