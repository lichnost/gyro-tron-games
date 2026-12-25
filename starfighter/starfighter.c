// STARFIGHTER - a silent arcade space run ported from the Porthole firmware's
// starfighter: bank an upright watch like a steering wheel through four fighter waves,
// a turret-lined trench and a targeting pass, and torpedo the space station.
//
// The port keeps the original's shape: rules.c is the original's pure fixed-step
// simulation (native 480x480 pixels), and this file is the original's game.cpp plus
// render.cpp - the App becomes the tat_game table, the RGB565 scene buffer becomes the
// palette canvas. The render was drawn against the original's 160x160 logical grid;
// every logical coordinate maps onto the canvas where it is drawn, so the original's
// layout constants stay verbatim below.
//
//   tilt (wheel)  - steer, after the grip lesson
//   tap           - fire one paired volley / press the page's button
//   swipe left    - the console's pause menu (sound, restart, best)
//
// Written against tat_api.h alone. Built as a package with tools/mktat.py.
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tat/tat_api.h"

#include "controls.h"
#include "rules.h"

// The pure-rule suites behind the dbg "checks" and "soak" fixtures (rules_checks.c).
void sf_checks_run(void (*logf)(const char *fmt, ...));
void sf_soak_run(void (*logf)(const char *fmt, ...));

static const tat_api_t *T;

// ---------------------------------------------------------------- layout

#define SCALE 2
#define LW 160   // the original render's logical grid; everything below is drawn in it

static struct {
    tat_canvas_t *cv;
    tat_sheet_t *sh_fighter, *sh_burst, *sh_enemy, *sh_heavy, *sh_pilot;
    int cw;   // the canvas asks its own width - never assume 233
} g;

// logical -> canvas, rounded; MM(1) is 1 and MM(2) is 3, so glyph pixels stay >= 1 px.
static int MM(int v) { return (v * g.cw + LW / 2) / LW; }

// ---------------------------------------------------------------- the art palette

// The original's 24-colour art palette, in its own index order. Entry 0 of a canvas
// palette draws black and is transparent in sprites, so the art lands on entries 1..24
// (PAL below) and canvas_set_palette pins them before any sheet loads - a sprite pixel
// then carries exactly the index it was drawn with.
static const uint32_t SF_ART_COLORS[24] = {
    0x050B18, 0x101F35, 0x213750, 0x395675, 0x6687A4, 0x9BB4C9, 0xCFDDE2, 0xF2F4DB,
    0x0D3971, 0x14599A, 0x258ACB, 0x62D6EF, 0xA42E3C, 0xEC4E45, 0xFF9660, 0xF9C54E,
    0xFFF1B0, 0x275949, 0x4BCF72, 0xBAF8AD, 0x694A4F, 0xB77761, 0xEDB38B, 0x483E66};
enum {
    SPACE, INK, PANEL, STEEL, SLATE, SILVER, HULL, WHITE,
    DEEP_BLUE, BLUE, AZURE, ICE, DARK_RED, RED, ORANGE, GOLD, CREAM,
    DARK_GREEN, GREEN, LIME, SKIN_DARK, SKIN_SHADE, SKIN, VIOLET
};
#define PAL(a) ((a) + 1)

// ---------------------------------------------------------------- state

enum { SC_TITLE = 0, SC_HELP, SC_CALIBRATE, SC_BRIEF, SC_FLIGHT };
#define SF_HELP_PAGES 2

// Career counters, blob format v1 - the byte layout is the save contract (docs/BRIEF.md):
// version, runs, wins, last_score, last stage. Little-endian, 14 bytes.
#define SF_CAREER_V1 1
#define SF_CAREER_LEN 14

static struct {
    uint8_t screen;
    SfRun *run;
    SfCalibration calib;
    SfGrav neutral;
    SfGrav grav;          // this frame's gravity, for the grip page and the fixtures
    float bank;
    uint32_t ms, step_ms, seed, run_no, gate_ms;
    int taps;
    int best;
    uint32_t runs, wins, last_score;
    uint8_t last_stage;
    bool career_done;     // one run end writes the career blob once
    bool dirty;
    int help_page;        // the welcome wizard's page, while the screen is SC_HELP
    int help_prev;        // the screen the wizard returns to when it is done
    int help_seen;
} st;

// ---------------------------------------------------------------- drawing primitives
// The original's paint helpers, in logical coordinates, mapped at the pixel.

static uint8_t *px;

static void pix(int x, int y, int c) {
    const int xx = MM(x), yy = MM(y);
    if ((unsigned)xx < (unsigned)g.cw && (unsigned)yy < (unsigned)g.cw) px[yy * g.cw + xx] = PAL(c);
}

static void box(int x, int y, int w, int h, int c) {
    const int x0 = MM(x), y0 = MM(y), x1 = MM(x + w), y1 = MM(y + h);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++)
            if ((unsigned)xx < (unsigned)g.cw && (unsigned)yy < (unsigned)g.cw)
                px[yy * g.cw + xx] = PAL(c);
}

static void line(int x, int y, int xx, int yy, int c) {
    int dx = abs(xx - x), dy = -abs(yy - y), sx = x < xx ? 1 : -1, sy = y < yy ? 1 : -1, err = dx + dy;
    for (;;) {
        pix(x, y, c);
        if (x == xx && y == yy) break;
        int twice = err * 2;
        if (twice >= dy) { err += dy; x += sx; }
        if (twice <= dx) { err += dx; y += sy; }
    }
}

static void disc(int x, int y, int r, int c) {
    for (int dy = -r; dy <= r; ++dy) {
        int dx = (int)sqrtf((float)(r * r - dy * dy));
        box(x - dx, y + dy, dx * 2 + 1, 1, c);
    }
}

static void ring(int x, int y, int r, int c) {
    for (int yy = -r; yy <= r; ++yy)
        for (int xx = -r; xx <= r; ++xx) {
            int d = xx * xx + yy * yy;
            if (d <= r * r && d > (r - 1) * (r - 1)) pix(x + xx, y + yy, c);
        }
}

// A sheet frame, scaled like the original's sprite(): the percent is the share of the
// logical grid the sprite fills, the anchor is its centre, and the retreat flips both
// ways (the victory flypast and the station's death run the film backwards).
static void blit(tat_sheet_t *sh, int frame, int cx, int cy, int percent, bool retreat) {
    if (!sh) return;
    int w, h, fw, fh;
    T->sheet_info(sh, &w, &h, &fw, &fh);
    const uint8_t *sp = T->sheet_pixels(sh) + (frame % (w / fw)) * fw;
    const int dw = fw * percent * g.cw / (100 * LW);
    const int dh = fh * percent * g.cw / (100 * LW);
    if (dw < 1 || dh < 1) return;
    const int x0 = MM(cx) - dw / 2, y0 = MM(cy) - dh / 2;
    for (int r = 0; r < dh; r++) {
        const int y = y0 + r;
        if ((unsigned)y >= (unsigned)g.cw) continue;
        int sr = r * fh / dh;
        if (retreat) sr = fh - 1 - sr;
        for (int c = 0; c < dw; c++) {
            const int x = x0 + c;
            if ((unsigned)x >= (unsigned)g.cw) continue;
            int sc = c * fw / dw;
            if (retreat) sc = fw - 1 - sc;
            const uint8_t v = sp[sr * w + sc];
            if (v) px[y * g.cw + x] = v;
        }
    }
}

// ---------------------------------------------------------------- the instrument font

// The original's cut-corner instrument alphabet, byte for byte: the open counters and
// squared curves distinguish it from the console font, and no console font or sprite is
// reused. Letters A-Z (0-25), digits 0-9 (26-35), then ! : - + space / .
static const uint8_t LETTERS[][7] = {
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{15,16,16,16,16,16,15},
    {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
    {15,16,16,19,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
    {7,1,1,1,17,17,14},{17,18,20,28,18,17,17},{16,16,16,16,16,16,31},
    {17,27,21,17,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,18,17,17},
    {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4},{17,17,17,17,21,27,17},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{30,1,1,14,16,16,31},
    {30,1,1,14,1,1,30},{17,17,17,31,1,1,1},{31,16,16,30,1,1,30},
    {15,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,1,30},{4,4,4,4,0,0,4},{0,0,4,0,0,4,0},
    {0,0,0,31,0,0,0},{0,4,4,31,4,4,0},{0,0,0,0,0,0,0},
    {1,1,2,4,8,16,16}
};
static int glyph(char ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= '0' && ch <= '9') return ch - '0' + 26;
    if (ch == '!') return 36;
    if (ch == ':') return 37;
    if (ch == '-') return 38;
    if (ch == '+') return 39;
    if (ch == '/') return 41;
    return 40;
}
static void ink(int x, int y, const char *s, int c, int scale) {
    for (int n = 0; s[n]; ++n)
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 5; ++col)
                if (LETTERS[glyph(s[n])][row] & (16 >> col))
                    box(x + n * 6 * scale + col * scale, y + row * scale, scale, scale, c);
}
static void text(int y, const char *s, int c, int scale, int cx) {
    const int w = (int)strlen(s) * 6 * scale - scale, x = cx - w / 2;
    ink(x, y, s, c, scale);
}

// A separate 3x5 instrument face keeps rim counters small and upright.
static const uint8_t TINY[][5] = {
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7},
    {5,5,7,5,5},{7,5,5,5,7},{4,4,4,4,7},{6,5,5,5,6},
    {5,5,5,7,5},{2,5,7,5,5},{5,5,5,5,2},{7,4,6,4,7}
};
static int tiny_glyph(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    static const char letters[] = "HOLDWAVE";
    const char *found = strchr(letters, c);
    return found ? 10 + (int)(found - letters) : 0;
}
static void tiny_text(int x, int y, const char *s, int c) {
    const int width = (int)strlen(s) * 4 - 1;
    box(x - 1, y - 1, width + 2, 7, SPACE);
    for (int n = 0; s[n]; ++n)
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 3; ++col)
                if (TINY[tiny_glyph(s[n])][row] & (4 >> col))
                    box(x + n * 4 + col, y + row, 1, 1, c);
}

// ---------------------------------------------------------------- pages and buttons

// Logical hit boxes; every corner sits inside the round glass. The original's EXIT and
// HOLD signs are not ported - leaving is the console pause menu's job.
typedef struct { int x, y, w, h; } SfBox;
static const SfBox MAIN = {43, 106, 74, 24};

// The box is in logical units; the tap arrives in canvas pixels (a gesture's device
// coordinates divided by the canvas scale).
static bool tap_in(const SfBox *b, int gx, int gy) {
    const int x0 = MM(b->x), y0 = MM(b->y), x1 = MM(b->x + b->w), y1 = MM(b->y + b->h);
    return gx >= x0 && gx < x1 && gy >= y0 && gy < y1;
}

static void control(const SfBox *b, const char *s, bool primary) {
    const int rim = primary ? ICE : SLATE;
    box(b->x + 2, b->y, b->w - 4, b->h, rim);
    box(b->x, b->y + 2, b->w, b->h - 4, rim);
    box(b->x + 2, b->y + 2, b->w - 4, b->h - 4, primary ? PANEL : INK);
    box(b->x + 5, b->y + b->h - 4, b->w - 10, 1, primary ? AZURE : STEEL);
    if (*s) text(b->y + 8, s, primary ? WHITE : HULL, 1, b->x + b->w / 2);
}

// ---------------------------------------------------------------- the space scene

static void stars(uint32_t ms, float bank, bool busy) {
    T->canvas_clear(g.cv, PAL(SPACE));
    const int count = busy ? 32 : 58;
    for (int i = 0; i < count; ++i) {
        int depth = i % 3 + 1;
        int x = (i * 71 + 17 - (int)(bank * depth * 4) + 320) % 160;
        int y = (i * i * 19 + i * 23 + (int)(ms / (95 / depth))) % 160;
        box(x, y, 1, depth == 3 ? 2 : 1, depth == 1 ? STEEL : depth == 2 ? SLATE : HULL);
        if (i % 19 == 0) {
            box(x - 1, y, 3, 1, SLATE);
            box(x, y - 1, 1, 3, SLATE);
            box(x, y, 1, 1, WHITE);
        }
    }
}

static void moon(int x, int y) {
    disc(x, y, 21, STEEL);
    disc(x - 3, y - 3, 18, SLATE);
    for (int i = 0; i < 7; ++i) {
        int xx = x - 13 + (i * 13) % 27, yy = y - 13 + (i * 17) % 25, r = i % 3 + 2;
        disc(xx, yy, r, STEEL);
        box(xx - r + 1, yy - r, r + 1, 1, SILVER);
    }
    // equatorial station seam and one illuminated docking aperture
    box(x - 20, y + 4, 40, 2, PANEL);
    box(x - 17, y + 5, 33, 1, STEEL);
    box(x + 8, y - 7, 4, 3, PANEL);
    box(x + 8, y - 7, 2, 1, ICE);
}

static void planet(uint32_t ms, float bank) {
    int cx = 6 - (int)(bank * 3) + (int)(ms / 12000 % 5), cy = 170;
    for (int y = 96; y < 160; ++y)
        for (int x = 0; x < 100; ++x) {
            int dx = x - cx, dy = y - cy, d = dx * dx + dy * dy;
            if (d > 78 * 78) continue;
            int c = d > 75 * 75 ? ICE : d > 70 * 70 ? AZURE : d > 63 * 63 ? BLUE : DEEP_BLUE;
            if (d < 70 * 70 && ((x + y * 2) / 7) % 9 == 0) c = BLUE;
            pix(x, y, c);
        }
}

static void space(uint32_t ms, float bank, bool busy) {
    stars(ms, bank, busy);
    planet(ms, bank);
    moon(128 - (int)(bank * 2), 50 + (int)(ms / 18000 % 5));
    for (int i = 0; i < 5; ++i) {
        int x = (i * 47 + 31 - (int)(bank * 12) + 320) % 160, y = (i * 61 + (int)(ms / 28)) % 190 - 15;
        box(x, y, 3, 2, STEEL);
        box(x + 1, y, 1, 1, SLATE);
        box(x + 3, y + 2, 2, 1, PANEL);
    }
}

static void engine_trails(int x, int y, float bank, uint32_t ms) {
    int pose = bank < -.15f ? -1 : bank > .15f ? 1 : 0;
    for (int side = -1; side <= 1; side += 2)
        for (int engine = 0; engine < 2; ++engine) {
            int sx = side * (engine ? 20 : 14), sy = engine ? 49 : 39, ax = 30 + sx, ay = sy;
            if (pose) {
                ax = 30 + (int)roundf(sx * .89f) + (int)roundf((28 - sy) * pose * .1f);
                ay = sy + (int)roundf(sx * pose * .22f);
            }
            int xx = x + ax / 2 - 15, yy = y + ay / 2 - 14;
            int radius = 79 * 79 - (xx - 80) * (xx - 80);
            int floor = 79 + (int)sqrtf((float)(radius > 0 ? radius : 0));
            int length = floor - yy > 0 ? floor - yy : 0;
            int cap = 2 + (int)(ms / 80 % 2) + (fabsf(bank) > .3f ? 1 : 0);
            if (length > cap) length = cap;
            box(xx - 1, yy, 3, length, DARK_RED);
            box(xx, yy, 1, length - 1, ORANGE);
        }
}

static void fighter(int x, int y, float bank, uint32_t ms) {
    engine_trails(x, y, bank, ms);
    blit(g.sh_fighter, bank < -.15f ? 1 : bank > .15f ? 2 : 0, x, y, 50, false);
}

static void life(int x, int y, bool on) {
    int c = on ? HULL : STEEL;
    box(x + 2, y, 1, 5, c);
    box(x, y + 2, 5, 1, c);
    box(x, y + 1, 1, 4, c);
    box(x + 4, y + 1, 1, 4, c);
    box(x + 1, y + 5, 1, 1, on ? RED : PANEL);
    box(x + 3, y + 5, 1, 1, on ? RED : PANEL);
}

static void hud(const SfRun *r) {
    static const int lx[] = {26, 35, 45}, ly[] = {33, 24, 18}, sy[] = {15, 18, 21, 25, 29};
    for (int i = 0; i < 3; ++i) life(lx[i], ly[i], i < r->lives);
    char score[12];
    snprintf(score, sizeof(score), "%u", (unsigned)(r->score > 99999 ? 99999 : r->score));
    int length = (int)strlen(score), first = (5 - length) / 2;
    for (int i = 0; i < length; ++i) {
        char digit[] = {score[i], 0};
        tiny_text(105 + (first + i) * 5, sy[first + i], digit, SILVER);
    }
    if (r->stage >= SF_TRENCHENTRY) return;
    static const int wx[] = {17, 14, 12, 11}, wy[] = {47, 53, 59, 65};
    for (int i = 0; i < SF_WAVES; ++i) box(wx[i], wy[i], 3, 2, i <= r->wave ? ICE : STEEL);
    tiny_text(9, 72, "WAVE", SLATE);
}

// ---------------------------------------------------------------- menu pages

static void plaque(int y, const char *s, int c) {
    const int w = (int)strlen(s) * 6 + 7;
    box(80 - w / 2, y - 3, w, 13, SPACE);
    text(y, s, c, 1, 80);
}

static void title(uint32_t ms) {
    space(ms, 0, false);
    text(20, "BANK TAP FLY", ICE, 1, 80);
    box(15, 31, 130, 22, SPACE);
    ink(17, 38, "STARFIGHTER", DARK_RED, 2);
    text(36, "STARFIGHTER", GOLD, 2, 80);
    // The best rides the one band the title art leaves free: above BANK TAP FLY, where
    // a short line still fits the round glass. The career counters live in the pause
    // menu - the fighter sprite owns the middle of this page.
    char best[16];
    snprintf(best, sizeof(best), "BEST %d", st.best);
    text(9, best, HULL, 1, 80);
    blit(g.sh_fighter, 0, 80, 80, 100, false);
    control(&MAIN, "START", true);
}

static void hand(int x, bool right) {
    box(x, 67, 11, 29, SKIN_DARK);
    box(x + 2, 67, 8, 26, SKIN);
    box(x + (right ? -4 : 8), 70, 7, 14, SKIN_SHADE);
    box(x + (right ? -3 : 9), 70, 5, 10, SKIN);
    for (int i = 0; i < 3; ++i) box(x + 1, 74 + i * 6, 8, 1, SKIN_SHADE);
    box(x + 2, 94, 9, 8, STEEL);
    box(x + 3, 94, 7, 2, ICE);
}

static void arrow(int x, bool right) {
    int s = right ? 1 : -1;
    box(x - 7, 63, 15, 3, ICE);
    for (int i = 0; i < 6; ++i) box(x + s * (3 + i), 60 + i, 2, 2, ICE);
}

static void calibration_page(uint32_t ms, float bank, uint16_t cal_permille, bool ready, bool upright) {
    stars(ms, 0, false);
    text(28, "BANK TO STEER", WHITE, 1, 80);
    text(40, ready ? "READY TO FLY" : upright ? "HOLD STEADY" : "LIFT UPRIGHT", ready ? LIME : ICE, 1, 80);
    disc(80, 77, 28, STEEL);
    disc(80, 77, 25, PANEL);
    ring(80, 77, 22, SLATE);
    blit(g.sh_fighter, bank < -.15f ? 1 : bank > .15f ? 2 : 0, 80, 77, 60, false);
    hand(42, false);
    hand(108, true);
    arrow(27, false);
    arrow(132, true);
    control(&MAIN, ready ? "CONTINUE" : "WAIT", ready);
    box(48, 128, (int)(64 * (cal_permille > 1000 ? 1000 : cal_permille) / 1000), 2, GOLD);
}

static void briefing(uint32_t ms) {
    space(ms, 0, false);
    text(23, "YOUR MISSION", ICE, 1, 80);
    box(63, 35, 34, 28, PANEL);
    box(65, 37, 30, 24, INK);
    blit(g.sh_pilot, 0, 80, 49, 80, false);
    plaque(66, "CLEAR FIGHTERS", WHITE);
    plaque(76, "FLY THE TRENCH", WHITE);
    plaque(86, "BANK TO STEER", ICE);
    plaque(96, "TAP TO FIRE", ICE);
    control(&MAIN, "FLY", true);
}

// The welcome wizard, over the drifting stars: a first visit reads it between the
// title's START and the grip lesson, and the pause menu's HOW TO PLAY row opens it
// over any page. The MAIN button turns the pages, like every page here.
static void help_pages(uint32_t ms) {
    space(ms, 0, false);
    text(24, "HOW TO FLY", ICE, 1, 80);
    if (st.help_page == 0) {
        text(46, "BANK TO STEER.", WHITE, 1, 80);
        text(58, "TAP TO FIRE.", WHITE, 1, 80);
        text(70, "SWIPE LEFT TO PAUSE.", WHITE, 1, 80);
        control(&MAIN, "MORE", true);
    } else {
        text(46, "THREE LIVES PER RUN.", WHITE, 1, 80);
        text(58, "PAUSE TO RESTART.", ICE, 1, 80);
        text(76, "GOOD LUCK PILOT!", GOLD, 1, 80);
        control(&MAIN, "FLY", true);
    }
}

// ---------------------------------------------------------------- the flight scene

// Deliberately discrete depth bands: the outer wall faces, raised rim, deep floor and
// lit rail each move a different distance as the player banks.
static void trench_floor(float bank) {
    int shift = (int)(bank * 11), vanish = 80 + (int)(bank * 2);
    for (int y = 50; y < 160; ++y) {
        int d = y - 50, lean = shift * d / 110;
        int a = vanish - 7 - d * 113 / 100 + lean, b = vanish + 7 + d * 113 / 100 + lean;
        int l = vanish - 7 - d * 32 / 100 + lean, r = vanish + 7 + d * 32 / 100 + lean;
        box(0, y, a, 1, PANEL);
        box(a, y, 4, 1, SILVER);
        box(a + 4, y, l - a - 4, 1, STEEL);
        box(l, y, r - l, 1, INK);
        box(r, y, b - r - 4, 1, SLATE);
        box(b - 4, y, 4, 1, HULL);
        box(b, y, 160 - b, 1, PANEL);
        pix(l - 1, y, PANEL);
        pix(r, y, STEEL);
        if (y > 64) {
            pix(l + 3, y, DEEP_BLUE);
            pix(r - 3, y, DEEP_BLUE);
        }
    }
    for (int s = -1; s <= 1; s += 2) {
        line(vanish + s * 6, 50, vanish + s * 23 + shift, 159, STEEL);
        line(vanish + s * 7, 50, vanish + s * 62 + shift, 159, PANEL);
        line(vanish + s * 8, 50, vanish + s * 88 + shift, 159, PANEL);
    }
}

static void ribs(uint32_t ms, float bank) {
    for (int i = 0; i < 9; ++i) {
        int depth = (i * 111 + (int)(ms / 14)) % 1000;
        int y = 51 + depth * depth * 108 / 1000000, d = y - 50, shift = (int)(bank * 11) * d / 110;
        int l = 80 - 7 - d * 32 / 100 + shift, r = 80 + 7 + d * 32 / 100 + shift;
        int ty = 50 + d * 60 / 100, tx = 80 - 7 - d * 68 / 100 + shift;
        int rx = 80 + 7 + d * 68 / 100 + shift;
        for (int w = 0; w < 1 + d / 35; ++w) {
            line(tx - w, ty, l - w, y, PANEL);
            line(rx + w, ty, r + w, y, PANEL);
        }
        line(tx + 2, ty, l - 1, y, SILVER);
        line(rx - 2, ty, r + 1, y, HULL);
        line(l + 2, y, r - 2, y, STEEL);
        if (d > 28) {
            box(tx - 1, ty, 3, 2, ICE);
            box(rx - 1, ty, 3, 2, ICE);
        }
    }
}

static void trench_scene(const SfRun *r) {
    stars(r->ms, r->player.bank, true);
    moon(82, 40);
    trench_floor(r->player.bank);
    ribs(r->ms, r->player.bank);
}

static void turret_part(int x, int y, int bx, int by, int bw, int bh, int c) {
    int left = (int)roundf(bx * .8f), top = (int)roundf(by * .8f);
    int right = (int)roundf((bx + bw) * .8f), bottom = (int)roundf((by + bh) * .8f);
    box(x + left, y + top, right - left > 1 ? right - left : 1, bottom - top > 1 ? bottom - top : 1, c);
}

static void turret(int x, int y) {
    turret_part(x, y, -8, -4, 17, 10, INK);
    turret_part(x, y, -6, -5, 13, 9, STEEL);
    turret_part(x, y, -4, -7, 9, 7, SLATE);
    turret_part(x, y, -3, -7, 5, 2, HULL);
    turret_part(x, y, -2, -3, 5, 3, DARK_RED);
    turret_part(x, y, -1, -2, 3, 2, RED);
    turret_part(x, y, -4, 2, 2, 7, PANEL);
    turret_part(x, y, 3, 2, 2, 7, PANEL);
    turret_part(x, y, -4, 7, 2, 2, GREEN);
    turret_part(x, y, 3, 7, 2, 2, GREEN);
}

static void combat(const SfRun *r) {
    for (int i = 0; i < SF_MAX_OBSTACLES; ++i)
        if (r->obstacles[i].active) turret((int)(r->obstacles[i].x / 3), (int)(r->obstacles[i].y / 3));
    for (int i = 0; i < SF_MAX_ENEMIES; ++i)
        if (r->enemies[i].active)
            blit(r->enemies[i].heavy ? g.sh_heavy : g.sh_enemy, 0,
                 (int)(r->enemies[i].x / 3), (int)(r->enemies[i].y / 3), 80, false);
    for (int i = 0; i < SF_MAX_BOLTS; ++i) {
        const SfBolt *b = &r->bolts[i];
        if (!b->active) continue;
        int x = (int)(b->x / 3), y = (int)(b->y / 3);
        box(x - 1, y - 3, 3, 8, b->enemy ? DARK_GREEN : DARK_RED);
        box(x, y - 3, 1, 7, b->enemy ? GREEN : RED);
        box(x, y - 3, 1, 3, b->enemy ? LIME : CREAM);
    }
}

static void effects(const SfRun *r) {
    for (int i = 0; i < SF_MAX_EFFECTS; ++i) {
        const SfEffect *e = &r->effects[i];
        if (!e->active) continue;
        const uint32_t duration = e->large ? 720 : 360;
        uint32_t left = e->ms < duration ? e->ms : duration;
        unsigned frame = (duration - left) * 5 / duration;
        if (frame > 4) frame = 4;
        blit(g.sh_burst, (int)frame, (int)(e->x / 3), (int)(e->y / 3), e->large ? 135 : 100, false);
    }
}

static void player_ship(const SfRun *r, uint32_t ms) {
    bool blink = r->player.invulnerable_ms && ms / 100 % 2;
    if (!blink) fighter((int)(r->player.x / 3), (int)(r->player.y / 3), r->player.bank, ms);
    if (r->player.invulnerable_ms > SF_INVULNERABLE_MS - 650) plaque(86, "SHIP HIT", GOLD);
}

static void target_scene(const SfRun *r) {
    int x = (int)(r->target_x / 3), y = 64;
    box(x - 20, y - 16, 41, 33, PANEL);
    box(x - 17, y - 13, 35, 27, STEEL);
    box(x - 14, y - 11, 29, 23, INK);
    ring(x, y, 10, RED);
    ring(x, y, 7, ORANGE);
    disc(x, y, 4, DARK_RED);
    const int c = sf_aligned(r) ? LIME : ICE;
    int aim = (int)(r->player.x / 3);
    for (int s = -1; s <= 1; s += 2) {
        box(aim + s * 14 - (s < 0 ? 0 : 4), y - 13, 5, 2, c);
        box(aim + s * 14, y - 13, 2, 7, c);
        box(aim + s * 14 - (s < 0 ? 0 : 4), y + 12, 5, 2, c);
        box(aim + s * 14, y + 7, 2, 7, c);
    }
    plaque(86, r->stage == SF_TORPEDO ? "TORPEDO AWAY" : sf_aligned(r) ? "TAP NOW!" : "LINE UP", c);
    if (r->target_passes && r->stage != SF_TORPEDO) plaque(98, "ANOTHER PASS", GOLD);
}

static void torpedo(const SfRun *r) {
    target_scene(r);
    int x = (int)(r->player.x / 3);
    int y = 112 - (int)(r->stage_ms < 1400 ? r->stage_ms : 1400) * 48 / 1400;
    box(x - 2, y, 5, 14, BLUE);
    box(x - 1, y, 3, 8, ICE);
    box(x, y, 1, 5, WHITE);
}

static void transition_scene(const SfRun *r) {
    if (r->stage == SF_WAVECLEAR) {
        box(12, 63, 136, 26, SPACE);
        text(68, "WAVE CLEAR", GOLD, 2, 80);
        char next[20];
        if (r->wave + 1 >= SF_WAVES)
            snprintf(next, sizeof(next), "THE TRENCH");
        else
            snprintf(next, sizeof(next), "SQUADRON %u", (unsigned)(r->wave + 2));
        plaque(93, next, ICE);
    }
    if (r->stage == SF_TRENCHENTRY) {
        box(12, 63, 136, 26, SPACE);
        text(68, "THE TRENCH", GOLD, 2, 80);
        plaque(93, "DODGE AND FIRE", ICE);
    }
}

static void station(uint32_t ms) {
    ring(80, 75, 47 + (int)(ms / 120 % 10), DARK_RED);
    disc(80, 75, 44, STEEL);
    disc(76, 71, 40, SLATE);
    box(37, 76, 86, 3, PANEL);
    box(43, 83, 75, 2, STEEL);
    for (int i = 0; i < 13; ++i) {
        int x = 49 + i * 23 % 58, y = 49 + i * 17 % 51;
        box(x, y, 7 + i % 3, 2, STEEL);
        box(x, y + 3, 3, 1, HULL);
    }
    disc(64, 60, 10, PANEL);
    disc(66, 61, 7, STEEL);
    box(66, 60, 3, 3, INK);
    int frame = (int)(ms / 120 % 3);
    blit(g.sh_burst, frame, 82, 74, 290, false);
    blit(g.sh_burst, 1, 106, 53, 130, false);
    blit(g.sh_burst, 2, 53, 87, 150, false);
    for (int i = 0; i < 12; ++i) {
        int dx = (i * 31 % 81) - 40, dy = (i * 23 % 67) - 33;
        int travel = (int)(ms / 60 % 18);
        box(80 + dx + dx * travel / 40, 75 + dy + dy * travel / 40, 2 + i % 2, 2, ORANGE);
    }
}

static void explosion_scene(const SfRun *r) {
    stars(r->ms, 0, true);
    station(r->stage_ms);
    int retreat = (int)(r->stage_ms / 100);
    if (retreat > 23) retreat = 23;
    blit(g.sh_fighter, 0, 80, 114 + retreat, 70 + retreat, true);
    plaque(42, "GREAT SHOT!", CREAM);
}

static void end_scene(const SfRun *r, uint32_t ms) {
    bool won = r->stage == SF_VICTORY;
    stars(ms, 0, false);
    if (won) {
        station(ms);
        blit(g.sh_fighter, 1, 80, 85, 90, true);
    } else {
        planet(ms, 0);
        moon(125, 63);
        blit(g.sh_fighter, 2, 80, 87, 80, false);
        box(64, 103, 9, 2, STEEL);
        box(100, 96, 5, 3, STEEL);
        box(53, 90, 3, 2, RED);
    }
    box(11, 37, 138, 22, SPACE);
    text(41, won ? "VICTORY!" : "GAME OVER", won ? GOLD : WHITE, 2, 80);
    char score[24];
    snprintf(score, sizeof(score), "SCORE %u", (unsigned)r->score);
    plaque(63, score, ICE);
    control(&MAIN, won ? "PLAY AGAIN" : "TRY AGAIN", true);
}

static void flight(uint32_t ms) {
    const SfRun *r = st.run;
    if (!sf_playing(r->stage)) {
        end_scene(r, ms);
        return;
    }
    if (r->stage == SF_EXPLOSION) {
        explosion_scene(r);
        return;
    }
    if (r->stage >= SF_TRENCHENTRY) trench_scene(r);
    else space(ms, r->player.bank, true);
    combat(r);
    if (r->stage == SF_TARGET) target_scene(r);
    if (r->stage == SF_TORPEDO) torpedo(r);
    player_ship(r, ms);
    effects(r);
    transition_scene(r);
    hud(r);
}

// ---------------------------------------------------------------- saves

// The career blob, format v1: version, runs, wins, last_score, last stage. A wrong
// length or version is refused whole - the counters play fresh and the next run end
// overwrites; unknown bytes are never interpreted.
static void career_pack(uint8_t out[SF_CAREER_LEN]) {
    out[0] = SF_CAREER_V1;
    for (int i = 0; i < 4; ++i) {
        out[1 + i] = (uint8_t)(st.runs >> (8 * i));
        out[5 + i] = (uint8_t)(st.wins >> (8 * i));
        out[9 + i] = (uint8_t)(st.last_score >> (8 * i));
    }
    out[13] = st.last_stage;
}

static void career_unpack(const uint8_t *in, int len) {
    st.runs = st.wins = st.last_score = 0;
    st.last_stage = 0;
    if (len != SF_CAREER_LEN || in[0] != SF_CAREER_V1) return;
    for (int i = 0; i < 4; ++i) {
        st.runs |= (uint32_t)in[1 + i] << (8 * i);
        st.wins |= (uint32_t)in[5 + i] << (8 * i);
        st.last_score |= (uint32_t)in[9 + i] << (8 * i);
    }
    st.last_stage = in[13];
    if (st.last_stage > SF_DEFEAT) st.last_stage = 0;
}

// A run ends exactly once: the best and the career counters move together here.
static void finish_run(void) {
    if (st.career_done) return;
    st.career_done = true;
    st.runs++;
    if (st.run->stage == SF_VICTORY) st.wins++;
    st.last_score = st.run->score;
    st.last_stage = st.run->stage;
    if ((int)st.run->score > st.best) {
        st.best = (int)st.run->score;
        T->save_set("best", st.best);
    }
    uint8_t blob[SF_CAREER_LEN];
    career_pack(blob);
    if (!T->save_blob("career", blob, SF_CAREER_LEN))
        T->log("career blob refused - the counters still live for this session");
}

// ---------------------------------------------------------------- the app

static void log_stage(uint8_t stage) {
    T->log("screen=starfighter_%s", sf_stage_name(stage));
}

// A page or stage change: carried touches and rapid double taps do not act.
static void gate(void) {
    st.gate_ms = st.ms + 250;
    st.taps = 0;
    st.step_ms = 0;   // the original's transition() dropped the half-accumulated step
    st.dirty = true;
}

static void go(uint8_t screen) {
    st.screen = screen;
    if (screen == SC_CALIBRATE) {
        sf_calibration_reset(&st.calib);
        st.gate_ms = 0;
    }
    if (screen == SC_TITLE) T->log("screen=starfighter_title");
    if (screen == SC_HELP) T->log("screen=starfighter_help");
    if (screen == SC_CALIBRATE) T->log("screen=starfighter_calibrate");
    if (screen == SC_BRIEF) T->log("screen=starfighter_brief");
    gate();
}

static void start_run(void) {
    sf_restart(st.run, st.seed + ++st.run_no);
    st.bank = 0;
    st.career_done = false;
    go(SC_FLIGHT);
    log_stage(st.run->stage);
}

static bool terminal(void) { return st.screen == SC_FLIGHT && !sf_playing(st.run->stage); }

static void update_flight(uint32_t dt_ms, bool tap, int tap_x, int tap_y) {
    if (terminal()) {
        if (tap && tap_in(&MAIN, tap_x, tap_y)) go(SC_CALIBRATE);
        return;
    }
    const float target = sf_bank(st.grav, st.neutral, SF_BANK_FULL_DEG / T->tilt_sensitivity());
    if (tap) st.taps++;
    st.step_ms += dt_ms;
    const uint8_t before = st.run->stage;
    if (st.step_ms >= SF_STEP_MS) st.dirty = true;
    while (st.step_ms >= SF_STEP_MS) {
        st.step_ms -= SF_STEP_MS;
        st.bank += (target - st.bank) * (SF_STEP_MS / (100.0f + SF_STEP_MS));
        sf_step(st.run, st.bank, st.taps > 0);
        if (st.taps) st.taps--;
        if (st.run->stage != before) {
            gate();
            log_stage(st.run->stage);
            if (!sf_playing(st.run->stage)) finish_run();
            break;
        }
    }
}

// The welcome wizard: shown once on the road from the title (a career that has not
// started, and has not read it yet), always reachable from the pause menu.
static void help_open(void) {
    st.help_prev = st.screen;
    st.help_page = 0;
    go(SC_HELP);
}

static void help_done(void) {
    const bool first = !st.help_seen;
    if (first) {
        st.help_seen = 1;
        T->save_set("help1", 1);
    }
    // A first visit carries on to the grip lesson; the pause menu's visit goes back.
    go(first && st.help_prev == SC_TITLE ? SC_CALIBRATE : st.help_prev);
}

static void sf_update(float dt) {
    if (!g.cv || !st.run) return;
    // The original's frame-gap cap: a hitch hands the accumulator up to MAX_FRAME_MS,
    // never more - and nothing below 50 fps runs a step behind real time.
    if (dt > SF_MAX_FRAME_MS / 1000.0f) dt = SF_MAX_FRAME_MS / 1000.0f;
    const uint32_t dt_ms = (uint32_t)(dt * 1000.0f + 0.5f);
    st.ms += dt_ms;

    const tat_input_t *in = T->input();
    const tat_gestures_t *ges = T->gestures();
    st.grav.x = in->tilt.ax;
    st.grav.y = in->tilt.ay;
    st.grav.z = in->tilt.az;
    const bool tap = ges->tap && st.ms >= st.gate_ms;
    const int tap_x = ges->x / SCALE, tap_y = ges->y / SCALE;   // canvas pixels

    if (T->menu_is_open()) {
        switch (T->menu_update()) {
        case 0: T->menu_toggle_sound(); break;
        case 1:
            T->menu_close();
            start_run();
            break;
        case 3:
            T->menu_close();
            help_open();
            break;
        }
        if (!T->menu_is_open()) st.dirty = true;
        return;
    }
    if (ges->swipe_left) {
        T->menu_open();
        return;
    }

    switch (st.screen) {
    case SC_TITLE:
        if (tap && tap_in(&MAIN, tap_x, tap_y)) {
            if (!st.help_seen && st.runs == 0) help_open();
            else go(SC_CALIBRATE);
        }
        break;
    case SC_HELP:
        // The MAIN button turns the pages, like every page here; swipe right goes back.
        if (ges->swipe_right && st.help_page > 0) {
            st.help_page--;
            st.dirty = true;
        } else if (tap && tap_in(&MAIN, tap_x, tap_y)) {
            if (++st.help_page >= SF_HELP_PAGES) help_done();
            else st.dirty = true;
        }
        break;
    case SC_CALIBRATE:
        sf_calibration_add(&st.calib, st.grav, st.ms);
        st.bank = sf_bank(st.grav, st.neutral, SF_BANK_FULL_DEG / T->tilt_sensitivity());
        st.dirty = true;   // the preview and the progress bar follow the grip
        if (tap && tap_in(&MAIN, tap_x, tap_y) && sf_calibration_get(&st.calib, &st.neutral))
            go(SC_BRIEF);
        break;
    case SC_BRIEF:
        if (tap && tap_in(&MAIN, tap_x, tap_y)) start_run();
        break;
    case SC_FLIGHT:
        update_flight(dt_ms, tap, tap_x, tap_y);
        break;
    }
}

static void sf_draw(void) {
    if (!g.cv) return;
    if (T->menu_is_open()) {
        char rec[24];
        snprintf(rec, sizeof(rec), "%d W%u/%u", st.best, (unsigned)st.wins, (unsigned)st.runs);
        const tat_menu_row_t rows[] = {
            T->menu_sound_row(),
            {"RESTART GAME", "GO", T->ui_color(TAT_UI_ACCENT)},
            {"HOW TO PLAY", "SHOW", T->ui_color(TAT_UI_ACCENT)},
            {"RECORD", rec, T->ui_color(TAT_UI_LABEL)},
        };
        T->menu_draw(rows, 4, "PAUSED");
        return;
    }
    // Static pages redraw when something changed; flight repaints while it plays -
    // every frame is a state change there. This keeps the panel wire quiet for the
    // console's own widgets (the pause menu paints over a quiet wire on hardware).
    if (!st.dirty && !(st.screen == SC_FLIGHT && sf_playing(st.run->stage))) return;
    st.dirty = false;
    px = T->canvas_pixels(g.cv);
    switch (st.screen) {
    case SC_TITLE: title(st.ms); break;
    case SC_HELP: help_pages(st.ms); break;
    case SC_CALIBRATE: {
        SfGrav n;
        calibration_page(st.ms, st.bank, sf_calibration_progress(&st.calib),
                         sf_calibration_get(&st.calib, &n), sf_upright(st.grav));
        break;
    }
    case SC_BRIEF: briefing(st.ms); break;
    case SC_FLIGHT: flight(st.ms); break;
    }
    T->canvas_present(g.cv);
}

// ---------------------------------------------------------------- the fixtures

// A deterministic fresh fixture placed at a stage, through the game's own paths; these
// are reachability fixtures, not evidence of natural progression.
static void debug_stage(uint8_t stage) {
    if (sf_upright(st.grav)) st.neutral = st.grav;
    start_run();
    sf_restart(st.run, 1);
    st.run->stage = stage;
    if (stage == SF_DEFEAT) st.run->lives = 0;
    gate();
    log_stage(stage);
}

// Digits only - the frozen libc export list has no scanf family.
static int parse_int(const char **s) {
    int v = 0;
    bool neg = false;
    while (**s == ' ') (*s)++;
    if (**s == '-') { neg = true; (*s)++; }
    while (**s >= '0' && **s <= '9') v = v * 10 + (*(*s)++ - '0');
    return neg ? -v : v;
}

void tat_dbg(const char *cmd) {
    if (!T || !st.run) return;
    if (!strcmp(cmd, "title")) { go(SC_TITLE); return; }
    if (!strcmp(cmd, "help")) { help_open(); return; }
    if (!strcmp(cmd, "calibrate")) { go(SC_CALIBRATE); return; }
    if (!strcmp(cmd, "brief")) { go(SC_BRIEF); return; }
    if (!strcmp(cmd, "start")) { debug_stage(SF_SQUADRON); return; }
    if (!strcmp(cmd, "lastwave")) { debug_stage(SF_WAVECLEAR); st.run->wave = SF_WAVES - 1; return; }
    if (!strcmp(cmd, "trench-end")) {
        debug_stage(SF_TRENCH);
        st.run->stage_ms = SF_TRENCH_MS - 100;
        return;
    }
    if (!strcmp(cmd, "hit")) {
        if (st.run->lives > 0 && !st.run->player.invulnerable_ms) {
            st.run->lives--;
            st.run->player.invulnerable_ms = SF_INVULNERABLE_MS;
            if (!st.run->lives) {
                st.run->stage = SF_DEFEAT;
                gate();
                log_stage(SF_DEFEAT);
                finish_run();
            }
        }
        return;
    }
    if (!strcmp(cmd, "stats")) {
        T->log("sf_stats stage=%s lives=%u score=%u wave=%u volleys=%u x=%d bank=%d "
               "invulnerable=%u targetPasses=%u ms=%u",
               sf_stage_name(st.run->stage), st.run->lives, st.run->score, st.run->wave + 1,
               st.run->volleys, (int)lroundf(st.run->player.x), (int)lroundf(st.bank * 1000),
               st.run->player.invulnerable_ms, st.run->target_passes, st.run->ms);
        return;
    }
    if (!strcmp(cmd, "grip")) {
        SfGrav n;
        T->log("sf_grip ready=%d progress=%u neutral=%d,%d,%d upright=%d",
               sf_calibration_get(&st.calib, &n) ? 1 : 0,
               sf_calibration_progress(&st.calib),
               (int)lroundf(st.neutral.x * 1000), (int)lroundf(st.neutral.y * 1000),
               (int)lroundf(st.neutral.z * 1000), sf_upright(st.grav) ? 1 : 0);
        return;
    }
    if (!strncmp(cmd, "save", 4)) {
        // Fixture seeding: best, then optional runs and wins. The career counters are
        // written exactly as given, the way a real run end writes them.
        const char *s = cmd + 4;
        st.best = parse_int(&s);
        T->save_set("best", st.best);
        st.runs = (uint32_t)parse_int(&s);
        st.wins = (uint32_t)parse_int(&s);
        st.last_score = (uint32_t)(st.best > 0 ? st.best : 0);
        st.last_stage = st.best > 0 ? SF_VICTORY : SF_DEFEAT;
        uint8_t blob[SF_CAREER_LEN];
        career_pack(blob);
        T->save_blob("career", blob, SF_CAREER_LEN);
        return;
    }
    if (!strcmp(cmd, "checks")) { sf_checks_run(T->log); return; }
    if (!strcmp(cmd, "soak")) { sf_soak_run(T->log); return; }
    static const char *stages[] = {"squadron", "waveclear", "entry", "trench", "target",
                                   "torpedo", "explosion", "victory", "defeat"};
    for (unsigned i = 0; i < sizeof stages / sizeof stages[0]; ++i)
        if (!strcmp(cmd, stages[i])) { debug_stage((uint8_t)i); return; }
}

// ---------------------------------------------------------------- the tat_game table

static void sf_begin(const tat_api_t *api) {
    T = api;
    memset(&st, 0, sizeof(st));
    memset(&g, 0, sizeof(g));
    g.cv = T->canvas_create(SCALE, 0);
    if (!g.cv) {
        T->log("no memory for the canvas");
        return;
    }
    g.cw = T->canvas_width(g.cv);

    tat_color_t pal[1 + 24];
    pal[0] = T->rgb(0, 0, 0);
    for (int i = 0; i < 24; ++i)
        pal[i + 1] = T->rgb((SF_ART_COLORS[i] >> 16) & 255, (SF_ART_COLORS[i] >> 8) & 255,
                            SF_ART_COLORS[i] & 255);
    T->canvas_set_palette(g.cv, pal, 1 + 24);

    static const struct { const char *name; int fw, fh; tat_sheet_t **out; } sheets[] = {
        {"fighter.png", 61, 57, &g.sh_fighter},
        {"burst.png", 35, 35, &g.sh_burst},
        {"enemy.png", 25, 23, &g.sh_enemy},
        {"heavy.png", 33, 27, &g.sh_heavy},
        {"pilot.png", 29, 31, &g.sh_pilot},
    };
    for (unsigned i = 0; i < sizeof sheets / sizeof sheets[0]; ++i) {
        size_t len = 0;
        const void *png = T->asset(sheets[i].name, &len);
        *sheets[i].out = png ? T->sheet_load(g.cv, png, len, sheets[i].fw, sheets[i].fh) : NULL;
        if (!*sheets[i].out) T->log("sheet %s did not load", sheets[i].name);
    }

    st.run = T->alloc(sizeof(SfRun));
    if (!st.run) {
        T->log("no memory for the run");
        return;
    }
    st.seed = T->random();
    st.neutral.x = 0;
    st.neutral.y = 1;   // the uncalibrated default reads as an upright grip
    st.neutral.z = 0;
    sf_restart(st.run, st.seed);
    T->save_get("best", &st.best, 999999);
    T->save_get("help1", &st.help_seen, 0);
    uint8_t blob[SF_CAREER_LEN];
    career_unpack(blob, T->save_blob_get("career", blob, SF_CAREER_LEN));
    T->log("ready, best %d, %u runs %u wins", st.best, (unsigned)st.runs, (unsigned)st.wins);
    go(SC_TITLE);   // the initial screen, logged like every transition
}

static void sf_enter(void) { st.dirty = true; }

static bool sf_keep_awake(void) {
    return st.run && (st.screen == SC_HELP || (st.screen == SC_FLIGHT && sf_playing(st.run->stage)));
}

static void sf_unload(void) {
    if (g.cv) T->canvas_destroy(g.cv);
    g.cv = NULL;
    if (st.run) T->free(st.run);
    st.run = NULL;
}

static void sf_redraw(void) { st.dirty = true; }

const tat_game_t tat_game = {
    .magic = TAT_GAME_MAGIC,
    .api_major = TAT_API_MAJOR,
    .api_minor = TAT_API_MINOR,
    .id = "starfighter",
    .name = "STARFIGHTER",
    .accent_r = 249, .accent_g = 197, .accent_b = 78,
    .assets = tat_assets,
    .asset_count = 5,
    .begin = sf_begin,
    .enter = sf_enter,
    .update = sf_update,
    .draw = sf_draw,
    .leave = NULL,
    .unload = sf_unload,
    .redraw = sf_redraw,
    .keep_awake = sf_keep_awake,
    .state_save = NULL,
    .state_load = NULL,
};
