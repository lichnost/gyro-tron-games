// TILT FC - top-down street football on the round watch. Tilt steers the kid's player (direction only,
// never speed); a tap anywhere passes or shoots with the ball and slides for it without. Two a side plus
// keepers, first to three or three minutes. Nothing punishes: a lost match just shows the score, and the
// next one is gentler.
//
// A port of the Porthole game of the same name (games/tilt-fc in the Porthole tree). The rules engine
// (match.c) is the original's, verbatim: same panel-px world, same constants, same fixed 10 ms step, same
// seeded rng - a scripted bot (FC_AUTOPLAY) plays whole matches deterministically against it. What changed
// is the frame around them:
//
//   - the drawing scales the original's 480-px glass onto the round 233x233 canvas (FC_K): the sunny street
//     court, its chalk, the diamond nets in the two teams' colours, the long shadows of the low sun;
//   - Porthole's shell becomes the platform's own: swipe left opens the console pause menu, and the save is
//     save_get/save_set (wins, the difficulty ladder, whether a match has been finished);
//   - the calibrate page is the shared how-to card's TRAY pose (calib.c, the port Marble Kick uses);
//   - Porthole's leave sign and go sign become the platform's: leaving is the pause menu, the Full time
//     page's go sign stays (a diamond sign with an arrow, unlit until the result has shown);
//   - gravity reads (0, 0, +1) g face up, where Porthole's read (0, 0, -1), so the tilt rotation in
//     calib.c aims at the other pole. Everything else travels.
//
//   tilt          - steer the kid's player
//   tap           - pass or shoot with the ball, slide for it without
//   swipe left    - pause menu
//
// Silent, like the original's first slice.
//
// Written against tat_api.h alone. Built as a package with tools/mktat.py.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tat/tat_api.h"

#include "calib.h"
#include "match.h"
#include "tune.h"

static const tat_api_t *T;

#define SCALE 2
#define CW ((TAT_SCREEN + SCALE - 1) / SCALE)   /* 233 */
#define CC (CW / 2)

// Panel px (the original's world) onto the canvas. The court, 356 panel px tall with its curb, lands at
// 171 canvas px, inside the 233 square with the paving visible round it.
#define FC_K 0.48f

// Telemetry: -D FC_DEBUG logs the match a few times a second; -D FC_AUTOPLAY plays whole matches with a
// scripted bot instead of waiting for a kid (and skips the calibrate page). Neither ships.
// #define FC_DEBUG 1
// #define FC_AUTOPLAY 1

enum { SC_CALIBRATE, SC_KICKOFF, SC_MATCH, SC_GOAL, SC_FULLTIME };
static const char *const SCREEN_NAME[] = {"calibrate", "kickoff", "match", "goal", "fulltime"};

static struct {
    tat_canvas_t *cv;
    FcCard card;
    FcMatch match;
    FcGrav neutral;
    FcVec tilt;              // this frame's tilt away from the neutral, milli-g
    int screen;
    int save_wins, save_level, save_rung, save_taught;
    bool dirty, tap_pending;
    uint32_t ms, page_ms, step_ms, press_ms, debug_ms, seed;
    uint16_t match_no;
} g;

// ---------------------------------------------------------------- colors

// The ground: what shadows fall on, lit and in shade (render.cpp's table, baked 62% shade and all).
enum { M_PAVE, M_JOINT, M_CURB, M_ASPHALT, M_CHALK, M_TEAL_NET, M_TEAL_LINE, M_TEAL_POST, M_CORAL_NET,
       M_CORAL_LINE, M_CORAL_POST };
static uint8_t C_MAT[11][2];
static uint8_t C_SUN, C_SUN_EDGE, C_INK, C_WHITE;
// The kits: shirt, its edge, and the number's ink.
static uint8_t KIT_SHIRT[4], KIT_EDGE[4], KIT_INK[4];
static uint8_t C_HAIR[4], C_HEAD_EDGE, C_GLOVE, C_BALL_WHITE, C_BALL_EDGE, C_BALL_PATCH, C_SIGN_FACE;
static uint8_t C_CUP, C_CUP_DARK;
static const uint32_t MAT_RGB[11] = {0xE8C791, 0xCDA66C, 0xD9D3C5, 0x4F5B67, 0xF1EDE2,
                                     0x1F4A48, 0x8CC9C1, 0x7FDCCF, 0x56302B, 0xD69C90, 0xF0735E};
static const uint32_t KIT_RGB[4][3] = {{0x7FDCCF, 0x2E8A80, 0x1E3A36}, {0x4FB8AC, 0x1F6F67, 0x1E3A36},
                                       {0xF0735E, 0x9E3D2C, 0x2A1A18}, {0xA8412F, 0x5E2016, 0xFFFFFF}};

// ---------------------------------------------------------------- small helpers

#define FC_CX (CC)               // the court's middle on the canvas: low enough that the crown clears the top net
#define FC_CY (CC + 14)
static int ds(float v) { return (int)lroundf(v * FC_K); }
static int fx(float x) { return FC_CX + (int)lroundf(x * FC_K); }   // match.h's court to the canvas
static int fy(float y) { return FC_CY + (int)lroundf(y * FC_K); }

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

// Even-odd scanline fill of a small polygon (the chevrons, the go sign, the cup, the clock's wedges).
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
        for (int i = 1; i < nx; i++) {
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

// ---------------------------------------------------------------- the court

// Half the width of a round-cornered rectangle (half sizes hw x hh, corner radius r) at row offset dy from
// its middle; -1 when the row misses it. All canvas px.
static int round_half(int dy, int hw, int hh, int r) {
    const int a = abs(dy);
    if (a > hh) return -1;
    if (a <= hh - r) return hw;
    const int k = a - (hh - r);
    return hw - r + isqrt(r * r - k * k);
}

// One row of the court, [x0, x1): paving, curb, the chalk edge, asphalt, the chalk lines, the nets. Painted
// in layers that do not overlap, so a full repaint writes each pixel about once.
static void seg(int y, int a, int b, int mat, bool shade) {
    if (a < 0) a = 0;
    if (b > CW) b = CW;
    if (b > a) T->canvas_fill_rect(g.cv, a, y, b - a, 1, C_MAT[mat][shade]);
}

// s less a hole inside it (or none).
static void around(int y, int s0, int s1, int h0, int h1, int mat, bool shade) {
    if (h0 >= h1) {
        seg(y, s0, s1, mat, shade);
        return;
    }
    seg(y, s0, h0 < s1 ? h0 : s1, mat, shade);
    seg(y, h1 > s0 ? h1 : s0, s1, mat, shade);
}

// Sandstone slabs in a running bond: 36 panel-px courses, 48 panel-px slabs with 2 px joints, each course
// shifted half a slab; drawn on the canvas at the scaled rhythm.
static void paving(int y, int a, int b, bool shade) {
    if (a < 0) a = 0;
    if (b > CW) b = CW;
    if (b <= a) return;
    const int yp = (int)floorf((float)y / FC_K) + 360;
    if (yp % 36 < 2) {
        seg(y, a, b, M_JOINT, shade);
        return;
    }
    const int off = yp / 36 % 2 * 24;
    int x = a;
    for (int j = a - ((a - off) % 23 + 23) % 23; x < b; j += 23) {   // slab, joint, slab...
        if (j > x) {
            seg(y, x, j < b ? j : b, M_PAVE, shade);
            x = j;
        }
        if (x < b && x < j + 1) {
            seg(y, x, j + 1 < b ? j + 1 : b, M_JOINT, shade);
            x = j + 1;
        }
    }
}

static void court_row(int y, int x0, int x1, bool shade) {
    const int dy = y - FC_CY;
    if (x0 < 0) x0 = 0;
    if (x1 > CW) x1 = CW;
    if (x0 >= x1) return;
    const int curb = round_half(dy, ds(FC_HALF_W + 6), ds(FC_HALF_H + 6), ds(FC_CORNER_R + 6));
    const int court = round_half(dy, ds(FC_HALF_W), ds(FC_HALF_H), ds(FC_CORNER_R));
    const int inner = round_half(dy, ds(FC_HALF_W - 3), ds(FC_HALF_H - 3), ds(FC_CORNER_R - 3));
    const int a = abs(dy);
    const int gh = ds(FC_GOAL_HALF);
    const bool in_net = a > ds(FC_HALF_H) && a <= ds(FC_HALF_H + FC_NET_DEPTH + 3);
    const int goal0 = in_net ? FC_CX - gh - 2 : 0, goal1 = in_net ? FC_CX + gh + 3 : 0;

    // the paving, out to the row's ends - or to the curb (or the net's span) where one covers it
    if (curb >= 0) {
        paving(y, x0, FC_CX - curb, shade);
        paving(y, FC_CX + curb + 1, x1, shade);
    } else if (in_net) {
        paving(y, x0, goal0, shade);
        paving(y, goal1, x1, shade);
    } else {
        paving(y, x0, x1, shade);
    }
    // the curb, where the court (or the net) does not cover it
    if (curb >= 0) {
        const int hole0 = court >= 0 ? FC_CX - court : goal0, hole1 = court >= 0 ? FC_CX + court + 1 : goal1;
        around(y, FC_CX - curb, FC_CX + curb + 1, hole0, hole1, M_CURB, shade);
    }
    // the court's chalk edge, the asphalt, the chalk lines
    if (court >= 0) {
        around(y, FC_CX - court, FC_CX + court + 1, FC_CX - inner, FC_CX + inner + 1, M_CHALK, shade);
        if (inner >= 0) {
            seg(y, FC_CX - inner, FC_CX + inner + 1, M_ASPHALT, shade);
            // the boxes by the goals
            const int box_y = ds(FC_HALF_H - 58);
            if (a >= box_y - 1 && a <= box_y + 1)
                seg(y, FC_CX - ds(80) - 1, FC_CX + ds(80) + 2, M_CHALK, shade);
            else if (a > box_y && a <= ds(FC_HALF_H)) {
                seg(y, FC_CX - ds(80) - 1, FC_CX - ds(80) + 2, M_CHALK, shade);
                seg(y, FC_CX + ds(80) - 1, FC_CX + ds(80) + 2, M_CHALK, shade);
            }
            // the centre circle, the halfway line, the kick-off spot
            const int ro = ds(FC_CIRCLE_R) + 1, ri = ds(FC_CIRCLE_R) - 2;
            if (a <= ro) {
                const int o = isqrt(ro * ro - dy * dy);
                seg(y, FC_CX - o, FC_CX + o + 1, M_CHALK, shade);
                if (a <= ri) {
                    const int ri2 = isqrt(ri * ri - dy * dy);
                    seg(y, FC_CX - ri2, FC_CX + ri2 + 1, M_ASPHALT, shade);
                }
            }
            if (a <= 1) seg(y, FC_CX - inner, FC_CX + inner + 1, M_CHALK, shade);
            if (a <= 2) T->canvas_fill_circle(g.cv, FC_CX, y, 1, C_MAT[M_CHALK][shade]);
        }
    }
    // the goals: a frame in the attackers' colour round a dark mouth with a diamond net
    if (in_net) {
        const bool top = dy < 0;
        const uint8_t bg = C_MAT[top ? M_TEAL_NET : M_CORAL_NET][shade],
                      line = C_MAT[top ? M_TEAL_LINE : M_CORAL_LINE][shade],
                      post = C_MAT[top ? M_TEAL_POST : M_CORAL_POST][shade];
        if (a > ds(FC_HALF_H + FC_NET_DEPTH)) {   // the back frame
            T->canvas_fill_rect(g.cv, goal0, y, goal1 - goal0, 1, post);
        } else {
            T->canvas_fill_rect(g.cv, goal0, y, 2, 1, post);
            T->canvas_fill_rect(g.cv, FC_CX + gh + 1, y, 2, 1, post);
            for (int x = goal0 + 2; x < FC_CX + gh + 1; x++) {
                const int u = x - FC_CX + 400;
                T->canvas_pixel(g.cv, x, y, (u + a) % 4 == 0 || (u - a) % 4 == 0 ? line : bg);
            }
        }
    }
}

static void paint_court(void) {
    for (int y = 0; y < CW; y++) court_row(y, 0, CW, false);
}

static void shade(int y, int l, int r) {   // the court in the sun's shadow along [l, r) of row y
    if (y < 0 || y >= CW) return;
    if (l < 0) l = 0;
    if (r > CW) r = CW;
    if (r > l) court_row(y, l, r, true);
}

// The sun is low in the upper left: a standing player's shadow reaches well past his feet to the lower
// right, a capsule from under him to about a body and a half away.
static void player_shadow(int x, int y) {
    const int ax = x + 1, ay = y + 1, bx = x + 7, by = y + 10, r = 6;
    const float ux = (float)(bx - ax), uy = (float)(by - ay), l = sqrtf(ux * ux + uy * uy);
    const int nx = (int)lroundf(-uy / l * r), ny = (int)lroundf(ux / l * r);
    const int q[8] = {ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny};
    for (int yy = ay - r; yy <= by + r; yy++) {
        int l0 = 100000, r0 = -100000;
        for (int end = 0; end < 2; end++) {   // the two round ends of the capsule
            const int cx = end ? bx : ax, cy = end ? by : ay, dy = yy - cy;
            const int h = isqrt(r * r + r - dy * dy);
            if (h > 0) {
                if (cx - h < l0) l0 = cx - h;
                if (cx + h > r0) r0 = cx + h;
            }
        }
        int xs[16], nxs = 0;
        for (int i = 0; i < 4 && nxs < 15; i++) {
            const int j = (i + 1) % 4, ya = q[2 * i + 1], yb = q[2 * j + 1];
            if ((ya <= yy && yb > yy) || (yb <= yy && ya > yy)) {
                const float t = (float)(yy - ya) / (float)(yb - ya);
                xs[nxs++] = (int)floorf(q[2 * i] + (q[2 * j] - q[2 * i]) * t);
            }
        }
        if (nxs == 2) {
            if (xs[0] < l0) l0 = xs[0];
            if (xs[1] > r0) r0 = xs[1];
        }
        if (r0 > l0) shade(yy, l0, r0);
    }
}

static void ball_shadow(int x, int y) {
    for (int yy = y - 3; yy <= y + 6; yy++) {
        const int h = isqrt(2 * 2 + 2 - (yy - y - 2) * (yy - y - 2));
        if (h > 0) shade(yy, x + 1 - h, x + 1 + h + 1);
    }
}

// ---------------------------------------------------------------- the things on the court

// The shirts: 0 teal, 1 teal keeper, 2 coral, 3 coral keeper - game.cpp's table, hair and all.
static const int KIT_OF[FC_PLAYERS] = {0, 0, 1, 2, 2, 3};
static const int HAIR_OF[FC_PLAYERS] = {0, 1, 2, 1, 3, 0};
static const char *const NUMBER_OF[FC_PLAYERS] = {"10", "9", "1", "4", "8", "1"};

static void paint_ring(int x, int y) {   // the sun-yellow ring round the kid's player, on the ground
    T->canvas_fill_circle(g.cv, x, y, 11, C_SUN_EDGE);
    T->canvas_fill_circle(g.cv, x, y, 10, C_SUN);
    T->canvas_fill_circle(g.cv, x, y, 9, C_SUN_EDGE);
}

static void paint_player(int x, int y, FcVec face, int i, bool target) {
    const int kit = KIT_OF[i];
    const int hx = x + (int)lroundf(face.x * 8), hy = y + (int)lroundf(face.y * 8);
    T->canvas_fill_circle(g.cv, hx, hy, 4, C_HEAD_EDGE);
    T->canvas_fill_circle(g.cv, hx, hy, 3, C_HAIR[HAIR_OF[i] & 3]);
    if (fc_is_keeper(i))
        for (int s = -1; s <= 1; s += 2) {
            const int gx = x + (int)lroundf(-face.y * 8 * s), gy = y + (int)lroundf(face.x * 8 * s);
            T->canvas_fill_circle(g.cv, gx, gy, 3, C_HEAD_EDGE);
            T->canvas_fill_circle(g.cv, gx, gy, 2, C_GLOVE);
        }
    T->canvas_fill_circle(g.cv, x, y, 8, KIT_EDGE[kit]);
    T->canvas_fill_circle(g.cv, x, y, 7, KIT_SHIRT[kit]);
    T->canvas_text_centered(g.cv, x, y - 3, NUMBER_OF[i], KIT_INK[kit], 1, true);
    if (target) {   // the pass target gets a sun-yellow marker over him
        const int t[6] = {x - 4, y - 15, x + 4, y - 15, x, y - 10}, in[6] = {x - 2, y - 14, x + 2, y - 14, x, y - 11};
        poly_fill(t, 3, C_SUN_EDGE);
        poly_fill(in, 3, C_SUN);
    }
}

static void paint_ball(int x, int y) {
    T->canvas_fill_circle(g.cv, x, y, 3, C_BALL_EDGE);
    T->canvas_fill_circle(g.cv, x, y, 2, C_BALL_WHITE);
    T->canvas_pixel(g.cv, x - 1, y - 1, C_BALL_PATCH);
    T->canvas_pixel(g.cv, x + 1, y + 1, C_BALL_PATCH);
}

static void paint_aim_spot(int x, int y) {   // where a shot will cross the goal line
    T->canvas_fill_circle(g.cv, x, y, 4, C_SUN_EDGE);
    T->canvas_fill_circle(g.cv, x, y, 3, C_SUN);
    T->canvas_pixel(g.cv, x, y, C_SUN_EDGE);
}

// The right-hand scoreboard: coral's goals above (their end), teal's below, the match clock between.
#define BOARD_X (FC_CX + 90)
#define TILE 22
#define CLOCK_R 9

static void tile(int cx, int cy, int kit, const char *s) {
    T->canvas_fill_rect(g.cv, cx - TILE / 2, cy - TILE / 2 + 2, TILE, TILE, KIT_EDGE[kit]);   // its edge, below
    T->canvas_fill_rect(g.cv, cx - TILE / 2, cy - TILE / 2, TILE, TILE, KIT_SHIRT[kit]);
    if (s) T->canvas_text_centered(g.cv, cx, cy - 4, s, KIT_INK[kit], 1, true);
}

static void paint_scoreboard(int teal, int coral, int hide) {
    char buf[2] = {0, 0};
    if (hide != 1) {
        buf[0] = (char)('0' + coral);
        tile(BOARD_X, FC_CY - 17, 2, buf);
    } else {
        tile(BOARD_X, FC_CY - 17, 2, NULL);
    }
    if (hide != 0) {
        buf[0] = (char)('0' + teal);
        tile(BOARD_X, FC_CY + 17, 0, buf);
    } else {
        tile(BOARD_X, FC_CY + 17, 0, NULL);
    }
}

// A chalk dial with the time played filling it clockwise from the top in dark asphalt.
static void paint_clock(int steps) {
    T->canvas_fill_circle(g.cv, BOARD_X, FC_CY, CLOCK_R, C_INK);
    T->canvas_fill_circle(g.cv, BOARD_X, FC_CY, CLOCK_R - 1, C_MAT[M_CHALK][0]);
    for (int i = 0; i < steps && i < 24; i++) {
        const float a0 = -1.5708f + i * 0.2618f, a1 = a0 + 0.2618f, r = CLOCK_R - 1;
        const int t[6] = {BOARD_X, FC_CY, BOARD_X + (int)lroundf(cosf(a0) * r), FC_CY + (int)lroundf(sinf(a0) * r),
                          BOARD_X + (int)lroundf(cosf(a1) * r), FC_CY + (int)lroundf(sinf(a1) * r)};
        poly_fill(t, 3, C_MAT[M_ASPHALT][0]);
    }
}

// A sun-yellow diamond road sign with a go arrow; not ready yet, the same sign unlit.
static void paint_go_sign(int x, int y, bool pressed, bool ready) {
    if (pressed) y += 1;
    const int edge[8] = {x, y - 21, x + 21, y, x, y + 21, x - 21, y};
    const int face[8] = {x, y - 18, x + 18, y, x, y + 18, x - 18, y};
    const int go[6] = {x - 5, y - 8, x + 8, y, x - 5, y + 8};
    poly_fill(edge, 4, ready ? C_INK : C_MAT[M_CURB][1]);
    poly_fill(face, 4, ready ? C_SUN : C_MAT[M_CURB][0]);
    poly_fill(go, 3, ready ? C_INK : C_MAT[M_CURB][1]);
}

// Three chevrons on the ground in the kid's colour, one behind the other, pointing at the goal they attack.
static void paint_chevrons(int step, bool corals_ball) {
    const int PITCH = 11, HALF = 12, RISE = 8, THICK = 5;
    for (int i = corals_ball ? 2 - step : 0; i < 3; i++) {
        const int y = (corals_ball ? 70 : 91 - step * PITCH) + i * PITCH;
        for (int s = -1; s <= 1; s += 2) {   // two arms
            const int arm[8] = {FC_CX, y, FC_CX + s * HALF, y + RISE, FC_CX + s * HALF, y + RISE + THICK, FC_CX, y + THICK};
            poly_fill(arm, 4, KIT_SHIRT[0]);
        }
    }
}

// The Full time page: two big score tiles, a cup for a win.
static void paint_result(int teal, int coral, bool won) {
    char buf[2] = {0, 0};
    tile(FC_CX - 29, FC_CY - 10, 0, NULL);
    tile(FC_CX + 29, FC_CY - 10, 2, NULL);
    buf[0] = (char)('0' + teal);
    T->canvas_text_centered(g.cv, FC_CX - 29, FC_CY - 15, buf, KIT_INK[0], 2, true);
    buf[0] = (char)('0' + coral);
    T->canvas_text_centered(g.cv, FC_CX + 29, FC_CY - 15, buf, KIT_INK[2], 2, true);
    if (!won) return;
    const int x = FC_CX, y = FC_CY - 60;   // a cup: handles, bowl, stem, base
    T->canvas_fill_circle(g.cv, x - 14, y - 4, 6, C_CUP_DARK);
    T->canvas_fill_circle(g.cv, x + 14, y - 4, 6, C_CUP_DARK);
    T->canvas_fill_circle(g.cv, x - 14, y - 4, 3, C_MAT[M_ASPHALT][0]);
    T->canvas_fill_circle(g.cv, x + 14, y - 4, 3, C_MAT[M_ASPHALT][0]);
    const int bowl[8] = {x - 14, y - 14, x + 14, y - 14, x + 8, y + 4, x - 8, y + 4};
    poly_fill(bowl, 4, C_CUP);
    T->canvas_fill_circle(g.cv, x, y + 4, 7, C_CUP);
    T->canvas_fill_rect(g.cv, x - 2, y + 10, 5, 7, C_CUP_DARK);
    T->canvas_fill_rect(g.cv, x - 9, y + 16, 19, 5, C_CUP);
}

// ---------------------------------------------------------------- the pages

static int countdown(void) {   // the Kickoff page's 3-2-1, the digit showing
    const int left = 3 - (int)((g.ms - g.page_ms) * 3 / FC_KICKOFF_MS);
    return left < 1 ? 1 : left > 3 ? 3 : left;
}

static int clock_steps(void) {   // the clock dial's 24 steps, filled so far
    const int s = (int)((float)g.match.ms / FC_MATCH_MS * 24 + 0.5f);
    return s < 24 ? s : 24;
}

static FcKick kid_aim(void) {   // what a tap would do now (the aim spot and the pass marker)
    const bool live = g.screen == SC_KICKOFF || g.screen == SC_MATCH;
    if (!live || g.match.ball.owner != g.match.control) {
        FcKick k = {FC_KICK_ROLL, -1, {0, 0}, false};
        return k;
    }
    return fc_kid_kick(&g.match, g.tilt);
}

// Shadows first, then the kid's ring on the ground, the players nearest the top first (a player lower down
// stands in front), and the ball over them all: at a player's feet his head would hide it. Then the
// scoreboard, the clock, the aim spot.
static void paint_pitch(void) {
    paint_court();
    if (g.screen == SC_KICKOFF) paint_chevrons(3 - countdown(), fc_team_of(g.match.ball.owner) == FC_CORAL);
    const FcKick k = kid_aim();
    if (k.kind == FC_KICK_SHOOT) paint_aim_spot(fx(k.at.x), fy(k.at.y) - ds(FC_NET_DEPTH) / 2);
    for (int i = 0; i < FC_PLAYERS; i++) player_shadow(fx(g.match.pl[i].p.x), fy(g.match.pl[i].p.y));
    ball_shadow(fx(g.match.ball.p.x), fy(g.match.ball.p.y));
    const FcPlayer *c = &g.match.pl[g.match.control];
    paint_ring(fx(c->p.x), fy(c->p.y));
    int order[FC_PLAYERS];
    for (int i = 0; i < FC_PLAYERS; i++) {   // insertion sort by row, index breaking ties
        int j = i;
        for (; j > 0 && fy(g.match.pl[order[j - 1]].p.y) > fy(g.match.pl[i].p.y); j--) order[j] = order[j - 1];
        order[j] = i;
    }
    for (int n = 0; n < FC_PLAYERS; n++) {
        const int i = order[n];
        const FcPlayer *p = &g.match.pl[i];
        paint_player(fx(p->p.x), fy(p->p.y), p->face, i, k.kind == FC_KICK_PASS && k.to == i);
    }
    paint_ball(fx(g.match.ball.p.x), fy(g.match.ball.p.y));
    paint_scoreboard(g.match.score[FC_TEAL], g.match.score[FC_CORAL], -1);
    paint_clock(clock_steps());
}

// The calibrate page's card over the court: the ring fills while the watch is held still, then the lines
// and the start pill - the words carry the pose, as on Marble Kick.
static void paint_card(void) {
    T->canvas_fill_circle(g.cv, CC, CC, 68, C_MAT[M_CURB][0]);   // the card's border on the court
    T->canvas_fill_circle(g.cv, CC, CC, 66, C_MAT[M_ASPHALT][1]);
    const int ring_r = 44;
    const int dots = (int)(fc_card_ring(&g.card) * 72);
    for (int i = 0; i < 72; i++) {
        const float a = -1.5708f + i * 0.0872665f;
        const int x = CC + (int)lroundf(cosf(a) * ring_r), y = CC + 2 + (int)lroundf(sinf(a) * ring_r);
        T->canvas_fill_circle(g.cv, x, y, 1, i < dots ? C_SUN : C_MAT[M_CURB][1]);
    }
    if (g.card.phase == FC_CARD_HOLD) {
        T->canvas_text_centered(g.cv, CC, CC - 56, "HOLD IT FLAT", C_WHITE, 1, true);
        T->canvas_text_centered(g.cv, CC, CC + 52, fc_card_elbows(&g.card) ? "REST YOUR ELBOWS" : "KEEP STILL",
                                C_MAT[M_CHALK][1], 1, true);
    } else {
        T->canvas_text_centered(g.cv, CC, CC - 58, "TIP TO RUN.", C_WHITE, 1, true);
        T->canvas_text_centered(g.cv, CC, CC + 46, "TAP ANYWHERE: KICK.", C_WHITE, 1, true);
        const char *go_line = "TIP TO START";
        const int w = T->text_width(go_line, 1, true) + 14;
        T->canvas_fill_rect(g.cv, CC - w / 2, CC - 40, w, 15, C_SUN);
        T->canvas_text_centered(g.cv, CC, CC - 37, go_line, C_INK, 1, true);
    }
}

// The banner: the platform's own panel, in the plate colour the original would have used.
static void banner(const char *top, const char *mid, uint8_t panel, uint8_t ink) {
    const tat_banner_t b = {
        .top = top, .mid = mid, .bottom = NULL,
        .top_color = ink, .mid_color = ink, .bottom_color = ink,
        .panel = panel, .border = C_INK,
        .top_scale = 2, .bars = false,
    };
    T->canvas_banner(g.cv, CC, CC - 14, 150, &b);
}

static void paint_goal_page(void) {
    paint_pitch();
    const int blink = (g.ms - g.page_ms) / 250 % 2;
    if (g.match.ownGoal) banner("OOPS!", "OTHER WAY", C_MAT[M_TEAL_POST][0], C_WHITE);
    else if (g.match.scored == FC_CORAL) banner("THEY SCORED", NULL, C_MAT[M_CORAL_POST][0], C_WHITE);
    else banner("GOAL!", NULL, C_MAT[M_TEAL_POST][0], C_WHITE);
    (void)blink;   // the score tiles' blink is the pitch's job on a repaint; the banner carries the news here
}

static void paint_fulltime(void) {
    paint_court();
    paint_result(g.match.score[FC_TEAL], g.match.score[FC_CORAL], g.match.score[FC_TEAL] > g.match.score[FC_CORAL]);
    if (g.match.teach && g.match.score[FC_TEAL] < g.match.score[FC_CORAL]) {
        const char *s = "TAP TO KICK";
        const int w = T->text_width(s, 1, true) + 14;
        T->canvas_fill_rect(g.cv, CC - w / 2, CC + 26, w, 15, C_SIGN_FACE);
        T->canvas_text_centered(g.cv, CC, CC + 29, s, C_SUN, 1, true);
    }
    const bool ready = g.ms - g.page_ms >= FC_FT_READY_MS;
    const tat_input_t *in = T->input();
    const bool lit = ready && (int32_t)(g.press_ms - g.page_ms) >= (int32_t)FC_FT_READY_MS;
    const int dxg = in->touch.x / SCALE - CC, dyg = in->touch.y / SCALE - (CC + 56);
    paint_go_sign(CC, CC + 56, lit && in->touch.down && abs(dxg) + abs(dyg) <= 17, ready);
}

static void draw_page(void) {
    switch (g.screen) {
    case SC_CALIBRATE: {
        paint_court();
        player_shadow(fx(0), fy(0));
        FcPlayer kid = {{0, 0}, {0, 0}, {0, -1}, 0, 0, 0};
        paint_player(fx(0), fy(0), kid.face, 0, false);
        paint_card();
        break;
    }
    case SC_KICKOFF: {
        paint_pitch();
        char buf[2] = {(char)('0' + countdown()), 0};
        banner(buf, NULL, C_SIGN_FACE, C_SUN);
        break;
    }
    case SC_MATCH: paint_pitch(); break;
    case SC_GOAL: paint_goal_page(); break;
    default: paint_fulltime(); break;
    }
}

// ---------------------------------------------------------------- what changed: redraw only that

// The pixels on show, named small enough to compare in one memcmp. The live pages (kickoff, match, goal)
// animate and redraw every frame; the calibrate and full-time pages are static between state changes.
static bool page_static(void) { return g.screen == SC_CALIBRATE || g.screen == SC_FULLTIME; }

static struct {
    int screen, card_key, ft_key;
} sig, sig_last;

static bool sig_current(void) {
    memset(&sig, 0, sizeof(sig));
    sig.screen = g.screen;
    if (g.screen == SC_CALIBRATE)
        sig.card_key = (int)(fc_card_ring(&g.card) * 72) + (g.card.phase << 8) + (fc_card_elbows(&g.card) ? 1 << 16 : 0);
    if (g.screen == SC_FULLTIME) {
        const tat_input_t *in = T->input();
        const bool ready = g.ms - g.page_ms >= FC_FT_READY_MS;
        const bool pressed = ready && in->touch.down &&
                             (int32_t)(g.press_ms - g.page_ms) >= (int32_t)FC_FT_READY_MS;
        sig.ft_key = (ready ? 1 : 0) + (pressed ? 2 : 0);
    }
    return memcmp(&sig, &sig_last, sizeof(sig)) == 0;
}

// ---------------------------------------------------------------- the bot (FC_AUTOPLAY)

#if FC_AUTOPLAY
// A scripted teal: steer at the ball, or at the goal's mouth when carrying, and tap to kick. Deterministic
// from the match seed, so whole matches play the same every run - the regression is the match itself.
static FcVec bot_tilt(void) {
    const FcMatch *m = &g.match;
    const FcPlayer *c = &m->pl[m->control];
    FcVec target;
    if (m->ball.owner == m->control) {
        target.x = m->ball.p.x * 0.3f;   // carry it up the middle
        target.y = -FC_HALF_H + 14;
    } else if (m->ball.owner < 0 && m->ball.passTo == m->control) {
        target = m->ball.p;
    } else {
        target = m->ball.p;
    }
    FcVec d = {target.x - c->p.x, target.y - c->p.y};
    const float l = sqrtf(d.x * d.x + d.y * d.y);
    if (l < 1) return (FcVec){0, 0};
    FcVec t = {d.x / l * 1000, d.y / l * 1000};
    return t;
}

static bool bot_tap(void) {
    const FcMatch *m = &g.match;
    const FcPlayer *c = &m->pl[m->control];
    const FcVec g2 = {0, -FC_HALF_H};
    const float dx = c->p.x, dy = c->p.y + FC_HALF_H;
    const float dGoal = sqrtf(dx * dx + dy * dy);
    const float dxB = m->ball.p.x - c->p.x, dyB = m->ball.p.y - c->p.y;
    const bool onBall = m->ball.owner == m->control || (sqrtf(dxB * dxB + dyB * dyB) < FC_PLAYER_R + FC_BALL_R + 6);
    if (m->ball.owner == m->control && (dGoal < FC_SHOOT_RANGE || m->ball.heldMs > 2200)) return true;
    if (!onBall) return false;
    return m->ms / 1500 % 2 == 0;   // chase and tackle on a beat
}
#endif

// ---------------------------------------------------------------- the game

static void go(int s) {
    const bool was_in_play = g.screen == SC_KICKOFF || g.screen == SC_MATCH || g.screen == SC_GOAL;
    const bool in_play = s == SC_KICKOFF || s == SC_MATCH || s == SC_GOAL;
    g.screen = s;
    g.page_ms = g.ms;
    g.tap_pending = false;
    if (s == SC_CALIBRATE) fc_card_begin(&g.card, g.save_taught == 0);
    g.dirty = !was_in_play || !in_play;   // the court keeps playing across kickoff/match/goal
    T->log("screen=tiltfc_%s", SCREEN_NAME[s]);
}

static bool teaching(void) { return g.save_taught == 0; }

static void new_match(bool teach) {
    g.match = fc_start((uint8_t)g.save_level, g.seed + ++g.match_no, teach, (uint8_t)g.save_rung);
    go(SC_KICKOFF);
}

// The match is decided (the third goal, or the whistle): into the save at once, before GOAL! or Full time
// shows, so leaving then keeps it. A win counts and makes the next match a little harder; a loss by two or
// more a little easier (match.h's settle).
static void settle(int teal, int coral) {
    int at = g.save_rung ? g.save_rung - 1 : FC_RUNGS + g.save_level;
    if (teal > coral && at < FC_RUNGS + FC_LEVELS - 1) at++;
    if (coral - teal >= 2 && at > 0) at--;
    g.save_rung = at < FC_RUNGS ? at + 1 : 0;
    g.save_level = at < FC_RUNGS ? 0 : at - FC_RUNGS;
    T->save_set("level", g.save_level);
    T->save_set("rung", g.save_rung);
}

static void decide(void) {
    const int teal = g.match.score[FC_TEAL], coral = g.match.score[FC_CORAL];
    T->log("fc final teal=%d coral=%d ms=%u", teal, coral, g.match.ms / 1000);
    if (teal > coral) {
        g.save_wins++;
        T->save_set("wins", g.save_wins);
    }
    if (!g.match.teach) settle(teal, coral);
    if (teaching()) {
        g.save_taught = 1;
        T->save_set("taught", 1);
    }
}

static void update_match(float dt) {
    FcVec tilt;
    bool tap;
#if FC_AUTOPLAY
    tilt = bot_tilt();
    tap = bot_tap();
#else
    tilt = g.tilt;
    const tat_input_t *in = T->input();
    tap = g.tap_pending;
#endif
    float frame_ms = dt * 1000;
    if (frame_ms > FC_MAX_FRAME_MS) frame_ms = FC_MAX_FRAME_MS;
    g.step_ms += (uint32_t)frame_ms;
    for (; g.step_ms >= FC_STEP_MS && g.match.scored < 0 && !g.match.over; g.step_ms -= FC_STEP_MS) {
        fc_step(&g.match, tilt, tap);
        tap = false;
    }
    g.tap_pending = false;
    if (g.match.scored < 0 && !g.match.over) {
#if FC_DEBUG
        if (g.ms - g.debug_ms >= 200) {
            g.debug_ms = g.ms;
            const FcPlayer *c = &g.match.pl[g.match.control];
            T->log("fc teal=%d coral=%d clock=%u control=%d owner=%d x=%d y=%d bx=%d by=%d", g.match.score[FC_TEAL],
                   g.match.score[FC_CORAL], g.match.ms / 1000, g.match.control, g.match.ball.owner, (int)c->p.x,
                   (int)c->p.y, (int)g.match.ball.p.x, (int)g.match.ball.p.y);
        }
#endif
        return;
    }
    if (fc_finished(&g.match)) decide();
    go(g.match.scored >= 0 ? SC_GOAL : SC_FULLTIME);
}

static FcGrav grav_now(void);

static void update_calibrate(void) {
#if FC_AUTOPLAY
    g.neutral = (FcGrav){0, 0, 1000};
    g.seed = (uint32_t)(T->now_us() / 1000);
    new_match(false);
    T->log("fc autoplay match seed=%u", g.match.rng);
    return;
#endif
    const tat_gestures_t *ges = T->gestures();
    fc_card_step(&g.card, grav_now(), g.ms, ges->tap);
    if (g.card.phase == FC_CARD_GO) {
        g.neutral = g.card.neutral;
        new_match(teaching());
    }
}

static FcGrav grav_now(void) {
    const tat_input_t *in = T->input();
    const FcGrav grav = {in->tilt.ax * 1000, in->tilt.ay * 1000, in->tilt.az * 1000};
    return grav;
}

static void mk_update(float dt) {
    if (!g.cv) return;
    if (dt > 1.0f / 20) dt = 1.0f / 20;
    g.ms += (uint32_t)(dt * 1000 + 0.5f);
    const tat_input_t *in = T->input();
    const tat_gestures_t *ges = T->gestures();

    if (T->menu_is_open()) {
        switch (T->menu_update()) {
        case 0: T->menu_toggle_sound(); break;
        case 1:   // new match: back to the grip lesson
            g.screen = SC_CALIBRATE;
            go(SC_CALIBRATE);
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

    const FcTilt t = fc_from(grav_now(), g.neutral);   // the api's face-up sign, in calib.c
    g.tilt = (FcVec){t.x, t.y};
    if (in->touch.pressed) g.press_ms = g.ms;
    // A press anywhere is the kid's one button; the pause menu owns swipe left.
    if ((g.screen == SC_KICKOFF || g.screen == SC_MATCH) && in->touch.pressed) g.tap_pending = true;

#if FC_DEBUG
    T->log("fc frame ms=%u screen=%d", g.ms, g.screen);
#endif
    switch (g.screen) {
    case SC_CALIBRATE: update_calibrate(); break;
    case SC_KICKOFF:
        if (g.ms - g.page_ms >= FC_KICKOFF_MS) go(SC_MATCH);
        break;
    case SC_MATCH: update_match(dt); break;
    case SC_GOAL:
        // GOAL! stays up for GOAL_MS whatever the kid taps: a kid mashing the glass still sees it.
        if (g.ms - g.page_ms < FC_GOAL_MS) break;
        if (fc_finished(&g.match)) {
            go(SC_FULLTIME);
            break;
        }
        fc_kickoff(&g.match, 1 - g.match.scored);
        go(SC_KICKOFF);
        break;
    default:
        // Only a press that began once the result had shown plays on.
        if (ges->tap && g.ms - g.page_ms >= FC_FT_READY_MS &&
            (int32_t)(g.press_ms - g.page_ms) >= (int32_t)FC_FT_READY_MS) {
            T->log("fc rematch from full time");
            go(SC_CALIBRATE);
        }
        break;
    }
}

static void mk_draw(void) {
    if (!g.cv) return;

    if (T->menu_is_open()) {
        char score[16];
        snprintf(score, sizeof(score), "%d - %d", g.match.score[FC_TEAL], g.match.score[FC_CORAL]);
        const tat_menu_row_t rows[] = {
            T->menu_sound_row(),
            {"NEW MATCH", "GO", T->ui_color(TAT_UI_ACCENT)},
            {"SCORE", score, T->ui_color(TAT_UI_LABEL)},
        };
        T->menu_draw(rows, 3, "PAUSED");
        return;
    }

    if (!g.dirty && page_static() && sig_current()) return;
    sig_last = sig;
    g.dirty = false;
    draw_page();
    T->canvas_present(g.cv);
}

static void mk_enter(void) { g.dirty = true; }

static void mk_redraw(void) { g.dirty = true; }

static bool mk_keep_awake(void) { return !T->menu_is_open() && g.screen != SC_FULLTIME; }

static void mk_begin(const tat_api_t *api) {
    T = api;
    memset(&g, 0, sizeof(g));
    g.cv = T->canvas_create(SCALE, 0);
    if (!g.cv) {
        T->log("no memory for the court");
        return;
    }
    for (int i = 0; i < 11; i++)
        for (int k = 0; k < 2; k++) {
            const uint32_t c = k ? ((MAT_RGB[i] >> 16 & 255) * 62 / 100) << 16 | ((MAT_RGB[i] >> 8 & 255) * 62 / 100) << 8 |
                                        (MAT_RGB[i] & 255) * 62 / 100
                                 : MAT_RGB[i];
            C_MAT[i][k] = T->canvas_color(g.cv, T->rgb((c >> 16) & 255, (c >> 8) & 255, c & 255));
        }
    C_SUN = T->canvas_color(g.cv, T->rgb(0xFF, 0xD2, 0x3F));
    C_SUN_EDGE = T->canvas_color(g.cv, T->rgb(0x9C, 0x74, 0x12));
    C_INK = T->canvas_color(g.cv, T->rgb(0x2A, 0x1A, 0x18));
    C_WHITE = T->canvas_color(g.cv, T->rgb(255, 255, 255));
    for (int i = 0; i < 4; i++) {
        KIT_SHIRT[i] = T->canvas_color(g.cv, T->rgb((KIT_RGB[i][0] >> 16) & 255, (KIT_RGB[i][0] >> 8) & 255, KIT_RGB[i][0] & 255));
        KIT_EDGE[i] = T->canvas_color(g.cv, T->rgb((KIT_RGB[i][1] >> 16) & 255, (KIT_RGB[i][1] >> 8) & 255, KIT_RGB[i][1] & 255));
        KIT_INK[i] = T->canvas_color(g.cv, T->rgb((KIT_RGB[i][2] >> 16) & 255, (KIT_RGB[i][2] >> 8) & 255, KIT_RGB[i][2] & 255));
    }
    C_HAIR[0] = T->canvas_color(g.cv, T->rgb(0x3B, 0x2A, 0x20));
    C_HAIR[1] = T->canvas_color(g.cv, T->rgb(0x1C, 0x18, 0x16));
    C_HAIR[2] = T->canvas_color(g.cv, T->rgb(0xD9, 0xA6, 0x50));
    C_HAIR[3] = T->canvas_color(g.cv, T->rgb(0x7E, 0x3F, 0x1F));
    C_HEAD_EDGE = T->canvas_color(g.cv, T->rgb(0x14, 0x10, 0x0E));
    C_GLOVE = T->canvas_color(g.cv, T->rgb(0xF4, 0xF1, 0xE8));
    C_BALL_WHITE = T->canvas_color(g.cv, T->rgb(0xFB, 0xFB, 0xF7));
    C_BALL_EDGE = T->canvas_color(g.cv, T->rgb(0x3C, 0x3C, 0x38));
    C_BALL_PATCH = T->canvas_color(g.cv, T->rgb(0x2B, 0x2B, 0x28));
    C_SIGN_FACE = T->canvas_color(g.cv, T->rgb(0x2C, 0x4A, 0x5E));
    C_CUP = T->canvas_color(g.cv, T->rgb(0xF2, 0xB6, 0x32));
    C_CUP_DARK = T->canvas_color(g.cv, T->rgb(0x9E, 0x6E, 0x0E));

    T->save_get("wins", &g.save_wins, 100000);
    T->save_get("level", &g.save_level, FC_LEVELS);
    T->save_get("rung", &g.save_rung, FC_RUNGS + 1);
    T->save_get("taught", &g.save_taught, 2);
    if (g.save_wins == 0 && !g.save_taught) g.save_rung = 1;   // no save: the first step after the teaching round
    if (g.save_rung > FC_RUNGS || g.save_level) g.save_rung = 0;
    g.seed = (uint32_t)(T->now_us() / 1000);   // the time the game opened: another visit, other matches
    memset(&g.match, 0, sizeof(g.match));      // no match until the how-to card's move: 0-0
    T->log("tiltfc ready, wins %d level %d rung %d", g.save_wins, g.save_level, g.save_rung);
    go(SC_CALIBRATE);
}

static void mk_unload(void) {
    if (g.cv) T->canvas_destroy(g.cv);
    g.cv = NULL;
}

const tat_game_t tat_game = {
    .magic = TAT_GAME_MAGIC,
    .api_major = TAT_API_MAJOR,
    .api_minor = TAT_API_MINOR,
    .id = "tiltfc",
    .name = "TILT FC",
    .accent_r = 127,
    .accent_g = 220,
    .accent_b = 207,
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
