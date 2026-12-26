// RALLY - a short, silent arcade race on the round watch: hold the watch upright like a
// steering wheel, collect Boost and Rocket charges, jump ramps and race three rivals for
// three laps. First entry opens on the ring page; later entries start at the track cards.
//
// A port of the Porthole game Rally (games/racing, launcher name Rally, namespace racing).
// The race engine (race.c), the four circuits (track.c) and every tunable (tune.h) are the
// original's, verbatim: same normalized speeds, same seeded rng, same fixed 20 ms step, same
// difficulty ladder - so the rivals drive exactly as they do there. The frame is the
// original's too: the chase view draws the Porthole sprites themselves (the four cars and
// their lean frames, the obstacles, the pickups, the roadside props, the skylines and the
// clouds, extracted verbatim from the original's art headers by tools/mksheets.py), its
// theme colours, its speed arc with the green-gold-orange slots, and its outlined HUD
// numerals - everything scaled from the 480-px panel onto the round 233x233 canvas. What
// changed beyond the drawing is only the shell:
//
//   - Porthole's shell becomes the platform's own: swipe left opens the console pause menu,
//     the save is save_get/save_set (per-track level and best race/lap), and the ring page is
//     the how-to card's WHEEL pose (calib.c): held upright, the ring fills while steady, and a
//     turn of the wheel starts the race - the same grip the race steers by;
//   - PWR is Boost; a tap on the Rocket button fires it;
//   - the garage comes over (the original's garage.h): the five Power parts at 10/25/50 stars,
//     the second and third tier opened by the kid's rank (Racer at 5 finishes, Champion at 15),
//     the nine paints and four stripes, every purchase Undo-able until the kid leaves the
//     garage. A finish pays stars by the place (5/3/2/1 - the simplified purse, no day cap).
//     The difficulty chip (AUTO / EASY / NORMAL / HARD, save.h Mode) rides above the track
//     cards, and a never-raced track seeds one level below the best level raced elsewhere
//     (seedLevels). The leaderboard of nearby kids stays behind - no radio. The Home sign of
//     the original has no job on the watch (BOOT is home), so the place numeral sits at
//     12 o'clock in its stead, with the lap and the speed flanking it under the arc.
//
//   tilt (upright) - steer the car
//   PWR / tap      - boost / fire a rocket, on its button
//   swipe left     - pause menu
//
// Silent, like the original.
//
// Written against tat_api.h alone. Built as a package with tools/mktat.py.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tat/tat_api.h"

#include "calib.h"
#include "race.h"
#include "track.h"
#include "tune.h"

static const tat_api_t *T;

#define SCALE 2
#define CW ((TAT_SCREEN + SCALE - 1) / SCALE)   /* 233 */
#define CC (CW / 2)
#define K (CW / 480.0f)   /* the original's 480-px panel onto this canvas */

// Telemetry: -D RL_DEBUG logs the race a few times a second; -D RL_AUTOPLAY races with a
// scripted driver (and skips the ring page). Neither ships.
// #define RL_DEBUG 1
// #define RL_AUTOPLAY 1

enum { SC_HELP, SC_TRACKS, SC_GARAGE, SC_CALIBRATE, SC_RACE, SC_RESULTS };
static const char *const SCREEN_NAME[] = {"help", "tracks", "garage", "calibrate", "race", "results"};
#define RL_HELP_PAGES 2

// The chase view's geometry, the original's scaled onto the canvas (480 -> 233).
#define HORIZON 109
#define CAR_ROW 193
#define CAR_DEPTH (CAR_ROW - HORIZON)   /* 84 */
#define DEPTH_K (6.0f * CAR_DEPTH)
#define ROWS (CW - HORIZON - 1)
#define ROAD_SLOPE 1.25f
#define CURVE_K 0.0042f
#define CAMERA_BACK 6.0f
#define PIC_SCALE 2.0f
#define MPH_AT_TOP 90

static struct {
    tat_canvas_t *cv;
    tat_sheet_t *sh_cars, *sh_obst, *sh_prop, *sh_pick, *sh_fx, *sh_clouds, *sh_sky;
    RcCard card;
    RcGrav neutral;
    RlRace race;
    RlControls ctl;      // fresh presses waiting for the next simulation step
    float steer;         // the smoothed wheel
    int screen, track;
    int help_page, help_prev;   // the welcome wizard's page, and the screen it returns to
    int save_level[RL_TRACKS], save_br[RL_TRACKS], save_bl[RL_TRACKS], help_seen;
    int stars, finishes, tiers, looks, paint, stripe, mode;   // the garage (the original's save.h)
    int pay, rank_up;    // what the last finish paid, and the rank it reached (0: none, 1..2 rank+1)
    int garage_tab;      // 0: parts, 1: looks
    struct { uint16_t looks; uint8_t parts[RL_PARTS]; uint8_t paint, stripe; } visit;   // this garage visit, for Undo
    bool dirty, tap_boost, tap_rocket, btn_boost, btn_rocket;
    uint32_t ms, page_ms, step_ms, debug_ms, finish_hold;
    uint32_t seed, runs;
    int new_best;        // 1: race, 2: lap, 3: both
    uint32_t prev_best;
    float scroll;        // the skyline slides the way the road bends
    uint32_t scroll_dist;
} g;

// ---------------------------------------------------------------- colours (the original's)

typedef struct {
    uint8_t sky_top, sky_low, grass_a, grass_b, rumble_a, rumble_b, road_a, road_b, lane;
    uint8_t hazard, hazard_edge, ice, ice_edge;
} RlTheme;
static RlTheme TH[RL_TRACKS];
static uint32_t THRGB[RL_TRACKS][13];   // the same colours as RGB, for the sky's six mixed bands
static uint8_t SKYBAND[RL_TRACKS][6];   // the sky's bands, pre-mixed
static uint8_t C_INK, C_PLATE, C_PLATE_HI, C_RIM, C_CREAM, C_DIM, C_ORANGE, C_CYAN, C_GOLD, C_GREEN;
static uint8_t C_HELD, C_RING, C_STEEL, C_STEEL_DARK;
static uint8_t SLOT[24];   // the speed arc's green-gold-orange slots, past them the boost's cyan

// ---------------------------------------------------------------- the garage (the original's garage.h)

enum { G_AUTO, G_EASY, G_NORMAL, G_HARD, G_MODES };
static const char *const MODE_NAME[G_MODES] = {"AUTO", "EASY", "NORMAL", "HARD"};
static const int8_t HARD_LEVEL[RL_TRACKS] = {3, 1, 2, 4};   // the fixed Hard level, by track

#define RL_PAINTS 9
#define RL_STRIPES 4
#define RL_LOOK_STRIPE_BIT 8   // a stripe's owned bit: look | (1 << (RL_LOOK_STRIPE_BIT + i))
enum { GP_PAINT, GP_STRIPE, GP_PART };
static const uint16_t PAINT_PRICE[RL_PAINTS] = {0, 5, 5, 5, 10, 10, 10, 20, 30};
static const uint32_t PAINT_RGB[RL_PAINTS] = {
    0xE61010, 0x1065E6, 0x10E210, 0x9628DC, 0xFF5AA0, 0xEBEBEB, 0x383840, 0xE6B610, 0xAABED2};
static const uint8_t RIVAL_LOOKALIKE[RL_PAINTS] = {0, 1, 3, 0, 0, 0, 0, 2, 0};   // that rival wears stock red
static const char *const STRIPE_NAME[RL_STRIPES] = {"None", "Racing", "Flames", "Bolt"};
static const uint16_t STRIPE_PRICE[RL_STRIPES] = {0, 10, 15, 15};
static const char *const PART_NAME[RL_PARTS] = {"Engine", "Turbo", "Tires", "Suspension", "Nitro"};
static const char *const PART_GAIN[RL_PARTS] = {"Top speed", "Pickup", "Grip", "Bumps", "Boost time"};
static const uint16_t PART_PRICE[RL_TIERS] = {10, 25, 50};
enum { RK_ROOKIE, RK_RACER, RK_CHAMPION };
static const char *const RANK_NAME[3] = {"Rookie", "Racer", "Champion"};
static const uint8_t RANK_AT[3] = {0, 5, 15};
static const uint8_t PAY_PLACE[4] = {5, 3, 2, 1};   // stars a finish pays, by place (the simplified purse)

// ---------------------------------------------------------------- small helpers

static void seg(int y, int a, int b, uint8_t col) {
    if (a < 0) a = 0;
    if (b > CW) b = CW;
    if (b > a) T->canvas_fill_rect(g.cv, a, y, b - a, 1, col);
}

#if RL_AUTOPLAY
static float clampf2(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
#endif

static uint8_t col(uint32_t rgb) { return T->canvas_color(g.cv, T->rgb(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255)); }

static void save_int(const char *key, int v) { T->save_set(key, v); }

static void go(int s);   // the screens switch later in the file

// ---------------------------------------------------------------- garage helpers (garage.h)

static int rank_of(int finishes) { return finishes >= RANK_AT[2] ? RK_CHAMPION : finishes >= RANK_AT[1] ? RK_RACER : RK_ROOKIE; }
static int tier_of(int part) { return g.tiers >> (2 * part) & 3; }
static void set_tier(int part, int t) { g.tiers = (g.tiers & ~(3u << 2 * part)) | (unsigned)t << 2 * part; }

// A look's owned bit: index 0 (stock red, no stripe) is always on hand, never stored.
static int look_bit(int group, int i) { return group == GP_PAINT ? i : RL_LOOK_STRIPE_BIT + i; }
static bool look_owned(int group, int i) { return !i || (g.looks >> look_bit(group, i) & 1); }
static bool look_worn(int group, int i) { return group == GP_PAINT ? g.paint == i : g.stripe == i; }
static int price_of(int group, int i) {
    if (group == GP_PAINT) return PAINT_PRICE[i];
    if (group == GP_STRIPE) return STRIPE_PRICE[i];
    const int t = tier_of(i);
    return t < RL_TIERS ? PART_PRICE[t] : 0;
}
// The races a part's next tier still waits for (0: open). Looks are open from the start.
static int unlock_at(int part) {
    const int need = RANK_AT[tier_of(part)];
    return g.finishes >= need ? 0 : need;
}
static bool look_bought_this_visit(int group, int i) { return (g.visit.looks >> look_bit(group, i) & 1) != 0; }

// The level the next race on a track runs at (levelOn): the fixed modes, or the ladder - where a
// never-raced track starts one level below the best level raced elsewhere, inside 0..SEED_MAX.
static int level_on(int track) {
    switch (g.mode) {
    case G_EASY: return RL_EASY_LEVEL;
    case G_NORMAL: return 0;
    case G_HARD: return HARD_LEVEL[track];
    default: break;
    }
    if (!g.save_br[track]) {
        int top = RL_LEVEL_MIN - 1;   // none raced yet
        for (int t = 0; t < RL_TRACKS; t++)
            if (g.save_br[t] && g.save_level[t] > top) top = g.save_level[t];
        if (top >= RL_LEVEL_MIN) {
            const int seed = top - 1 < 0 ? 0 : top - 1 > RL_LEVEL_SEED_MAX ? RL_LEVEL_SEED_MAX : top - 1;
            return rl_clamp_level(seed, track);
        }
    }
    return g.save_level[track];
}

// A sheet frame, anchored at its bottom centre like the original's scaled(): the anchor is
// how far things shrink toward the horizon.
static void spr(tat_sheet_t *sh, int fw, int fh, int frame, float cx, float bottom, float scale, bool flip) {
    const int w = (int)(fw * scale + 0.5f), h = (int)(fh * scale + 0.5f);
    if (w < 1 || h < 1) return;
    T->canvas_sprite_scaled(g.cv, sh, frame, cx, bottom, (float)w / fw, (float)h / fh, flip);
}

// ---------------------------------------------------------------- the wheel (controls.h)

// The screen-plane gravity rotated by the calibrated neutral is the wheel angle: dead 3 degrees,
// full steering at 20 (the original's controls.h, and Starfighter's bank maths).
#define RC_WHEEL_DEAD_DEG 3.0f
#define RC_WHEEL_FULL_DEG 20.0f
#define RC_HELD_MG 250.0f

static bool rc_plausible(RcGrav g) {
    const float m = g.x * g.x + g.y * g.y + g.z * g.z;
    return m >= 800 * 800 && m <= 1200 * 1200;
}

static bool rc_upright(RcGrav g) {
    return rc_plausible(g) && g.y >= 400 && g.x * g.x + g.y * g.y >= 650.0f * 650.0f;
}

// Still held like a wheel during a race: anything but nearly flat.
static bool rc_held(RcGrav g) {
    return rc_plausible(g) && g.x * g.x + g.y * g.y >= RC_HELD_MG * RC_HELD_MG;
}

static float rc_steer(RcGrav g, RcGrav neutral) {
    if (!rc_plausible(g) || !rc_upright(neutral)) return 0;
    if (!rc_held(g)) return 0;
    const float cross = g.x * neutral.y - g.y * neutral.x, dot = g.x * neutral.x + g.y * neutral.y;
    const float angle = atan2f(cross, dot) * (180.0f / 3.14159265f);
    const float amount = (fabsf(angle) - RC_WHEEL_DEAD_DEG) / (RC_WHEEL_FULL_DEG - RC_WHEEL_DEAD_DEG);
    if (amount <= 0) return 0;
    return copysignf(amount > 1 ? 1 : amount, angle);
}

// ---------------------------------------------------------------- the road

static int sc_center[ROWS], sc_half[ROWS];
static float sc_z[ROWS];
static int sc_n;

// The things on and beside the road: the original's own pictures, far to near.
typedef struct {
    float z, x, lift;
    tat_sheet_t *sh;
    int8_t frame;
    uint8_t fw, fh;      // the frame's own size, for shadows, offsets and sparks
    float size;          // the original's scale factor (its panel pixels)
    bool shadow, flames;
    uint16_t struck_ms;
    int8_t copies;
} RlThing;
#define RL_MAX_THINGS 48
static RlThing sc_things[RL_MAX_THINGS];

// The obstacle sheet keeps the four pictures' own widths: an obstacle is drawn exactly as
// wide as it hits, a narrow picture repeated side by side rather than stretched.
static const uint8_t OBST_W[RL_TRACKS] = {26, 14, 30, 30};

static float row_z(int y) { return DEPTH_K / (float)(y - HORIZON); }

static void project(float dist, float x) {
    const RlTrack *t = &RL_TRACK[g.track];
    float offset = 0, slope = 0, last_z = row_z(CW - 1);
    for (int y = CW - 1; y > HORIZON; y--) {
        const int i = y - HORIZON - 1;
        const float z = row_z(y), dz = z - last_z;
        slope += rl_curve(t, dist + z) * CURVE_K * dz;
        offset += slope * dz;
        last_z = z;
        sc_z[i] = z;
        sc_half[i] = (int)(ROAD_SLOPE * (float)(y - HORIZON));
        sc_center[i] = CC + (int)((offset - x) * (float)sc_half[i]);
    }
}

static bool patch_here(const RlTrack *t, const RlFeature *o, float z) {
    const float at = rl_feature_at(t, o);
    return o->kind == RL_RAMP ? (z >= at - 5 && z <= at) : (z >= at && z <= at + rl_feature_len(t, o));
}

static void patches(float dist, int y, float world) {
    const RlTrack *t = &RL_TRACK[g.track];
    const RlTheme *th = &TH[g.track];
    const int i = y - HORIZON - 1;
    const float z = rl_lap_pos(t, world);
    for (int f = 0; f < t->nFeatures; f++) {
        const RlFeature *o = &t->features[f];
        if ((o->kind != RL_RAMP && o->kind != RL_SLOW && o->kind != RL_ICE) || !rl_active(o, g.race.rung) ||
            !patch_here(t, o, z))
            continue;
        const int cx = sc_center[i] + (int)(o->x / 100.0f * (float)sc_half[i]);
        const int hw = (int)(o->w / 100.0f * (float)sc_half[i]);
        const float at = rl_feature_at(t, o), end = o->kind == RL_RAMP ? at : at + rl_feature_len(t, o);
        const bool edge = o->kind != RL_RAMP && (z < at + 1.2f || z > end - 1.2f);
        uint8_t c = o->kind == RL_ICE ? th->ice : th->hazard, ring = o->kind == RL_ICE ? th->ice_edge : th->hazard_edge;
        if (o->kind == RL_RAMP) {   // the ramp: orange chevrons on a cream face, dark sides
            const float u = (z - (at - 5)) * 1.6f;
            c = ((int)u & 1) ? C_ORANGE : C_CREAM;
            ring = C_RIM;
        }
        seg(y, cx - hw, cx + hw, edge ? ring : c);
        seg(y, cx - hw - 1, cx - hw, ring);
        seg(y, cx + hw, cx + hw + 1, ring);
    }
}

static void rails(int y, int cx, int hw, float world) {
    const int h = hw / 16 + 1, w = hw / 120 + 1;
    const bool post = (int)floorf(world / 3) != (int)floorf((world + 0.6f) / 3);
    for (int k = -1; k <= 1; k += 2) {
        const int x = cx + k * (int)(hw * (RL_RAIL + RL_CAR_HALF_W));   // where the car's side stops
        seg(y - h, x - w, x + w, C_STEEL);
        seg(y - h + h / 3 + 1, x - w, x + w, C_STEEL_DARK);
        if (post) seg(y - h, x - w / 2, x - w / 2 + w + 1, C_STEEL_DARK);
    }
}

static void road_row(float dist, int y) {
    const RlTrack *t = &RL_TRACK[g.track];
    const RlTheme *th = &TH[g.track];
    const int i = y - HORIZON - 1, cx = sc_center[i], hw = sc_half[i];
    const float world = dist + sc_z[i];
    const bool band = (int)floorf(world / 6) & 1;
    const int rumble = hw / 7 + 2;
    const uint8_t grass = band ? th->grass_a : th->grass_b, edge = band ? th->rumble_a : th->rumble_b;
    seg(y, 0, cx - hw - rumble, grass);
    seg(y, cx - hw - rumble, cx - hw, edge);
    seg(y, cx - hw, cx + hw, band ? th->road_a : th->road_b);
    seg(y, cx + hw, cx + hw + rumble, edge);
    seg(y, cx + hw + rumble, CW, grass);
    const int line = hw / 40 + 1;   // at least one pixel, so a far line never drops
    seg(y, cx - hw + rumble / 2, cx - hw + rumble / 2 + line, C_CREAM);
    seg(y, cx + hw - rumble / 2 - line, cx + hw - rumble / 2, C_CREAM);
    if ((int)floorf(world / 4) % 3 == 0) {   // dashed lane guides: visual only, steering stays continuous
        seg(y, cx - line / 2 - line, cx - line / 2 + line, th->lane);
        seg(y, cx - hw / 2 - line / 2, cx - hw / 2 + line / 2, C_CREAM);
        seg(y, cx + hw / 2 - line / 2, cx + hw / 2 + line / 2, C_CREAM);
    }
    const float lap = rl_lap_pos(t, world);
    if (lap < 2 || lap > t->length - 2) {   // the start/finish line: a checkered band
        for (int x = -hw; x < hw; x += 6) seg(y, cx + x, cx + x + 3, ((x / 6 + (int)(lap * 2)) & 1) ? C_CREAM : C_RIM);
    }
    patches(dist, y, world);
}

// ---------------------------------------------------------------- the things on and beside the road

static void add_thing(float z, float x, float lift, tat_sheet_t *sh, int frame, int fw, int fh, float size,
                      bool shadow, bool flames, uint16_t struck_ms, int copies) {
    if (z < 1.5f || z > row_z(HORIZON + 3) || sc_n >= RL_MAX_THINGS) return;
    RlThing *t = &sc_things[sc_n++];
    t->z = z;
    t->x = x;
    t->lift = lift;
    t->sh = sh;
    t->frame = (int8_t)frame;
    t->fw = (uint8_t)fw;
    t->fh = (uint8_t)fh;
    t->size = size;
    t->shadow = shadow;
    t->flames = flames;
    t->struck_ms = struck_ms;
    t->copies = (int8_t)copies;
}

// An obstacle is drawn exactly as wide as it hits (2 * w, race.c obstacles); a narrow picture
// (Industrial's crate stack) is repeated side by side rather than stretched past 1.5x.
static int obstacle_copies(int track, const RlFeature *o) {
    const float px = 2 * o->w / 100.0f * ROAD_SLOPE * CAR_DEPTH;
    const int n = (int)ceilf(px / (float)(OBST_W[track] * PIC_SCALE * 1.5f));
    return n < 1 ? 1 : n;
}

static void place_track(float cam_dist) {
    const RlTrack *t = &RL_TRACK[g.track];
    for (int f = 0; f < t->nFeatures; f++) {
        const RlFeature *o = &t->features[f];
        if (!rl_active(o, g.race.rung)) continue;
        const float ahead = rl_feature_at(t, o) - rl_lap_pos(t, cam_dist);
        const float z = ahead < -10 ? ahead + t->length : ahead;
        if (o->kind == RL_OBSTACLE) {
            const int copies = obstacle_copies(g.track, o);
            const float size =
                2 * o->w / 100.0f * ROAD_SLOPE * CAR_DEPTH / (copies * (float)OBST_W[g.track] * PIC_SCALE);
            add_thing(z + rl_feature_len(t, o) / 2, o->x / 100.0f, 0, g.sh_obst, g.track, 30, 24, size, false, false, 0,
                      copies);
        }
        if (o->kind == RL_PICKUP && !(g.race.taken & (1u << f)))
            add_thing(z, o->x / 100.0f, o->raised ? 0.9f : 0.15f, g.sh_pick, o->item, 16, 20, 1, o->raised != 0, false, 0,
                      1);
    }
    const float first = ceilf(cam_dist / 18) * 18;   // roadside scenery past the rails, alternating sides
    for (float d = first; d < cam_dist + 220; d += 18) {
        const int n = (int)(d / 18);
        add_thing(d - cam_dist, (n & 1) ? 1.95f : -1.95f, 0, g.sh_prop, g.track * 2 + ((n / 2) & 1), 32, 64, 1, false,
                  false, 0, 1);
    }
}

static float hop_of(const RlCar *c) {
    return rl_airborne(c) ? sinf((float)(RL_AIR_MS - c->airMs) / RL_AIR_MS * 3.14159f) : 0;
}

// The car's drawn frames: straight, leaning into a left turn, a right one. A car leans once its
// steering (-1..1) is past LEAN_ON and straightens under LEAN_OFF, so a wheel held near the edge
// does not flicker.
enum { CAR_STRAIGHT, CAR_LEFT, CAR_RIGHT };
#define LEAN_ON 0.4f
#define LEAN_OFF 0.25f

static int lean_of(float steer, int *frame) {
    if (steer < -LEAN_ON) *frame = CAR_LEFT;
    else if (steer > LEAN_ON) *frame = CAR_RIGHT;
    else if (fabsf(steer) < LEAN_OFF) *frame = CAR_STRAIGHT;
    return *frame;
}

static void place_cars(float cam_dist) {
    static int leaning[RL_CARS];   // each rival's lean frame, kept for the hysteresis
    for (int i = 1; i < RL_CARS; i++) {
        const RlCar *c = &g.race.car[i];
        if (c->finished || c->out) continue;   // home rivals leave the road
        const float lift = hop_of(c) * 0.9f;
        // A rival leans by the steering its sideways motion needs (race.c slide): what it pulls
        // plus what the bend pushes. Hit: it slews one way and the other.
        int frame = lean_of((c->vx + rl_curve(g.race.track, c->dist) * RL_DRIFT * c->speed * c->speed) / RL_STEER_RATE,
                            &leaning[i]);
        if (c->struckMs) frame = (c->struckMs / 80) & 1 ? CAR_LEFT : CAR_RIGHT;
        add_thing(c->dist - cam_dist, c->x, lift, g.sh_cars, frame * 4 + c->paint, 34, 28, 1, true, c->boostMs > 0,
                  c->struckMs, 1);
    }
    for (int i = 0; i < RL_MAX_ROCKETS; i++)
        if (g.race.rocket[i].live)
            add_thing(g.race.rocket[i].dist - cam_dist, g.race.rocket[i].x, 0.15f, g.sh_fx, 0, 18, 14, 2.6f, false,
                      false, 0, 1);   // easy to follow
    for (int i = 0; i < RL_MAX_PUFFS; i++)
        if (g.race.puff[i].ms)
            add_thing(g.race.puff[i].dist - cam_dist + 0.5f, g.race.puff[i].x, 0.2f, g.sh_fx, 1, 18, 14, 1.8f, false,
                      false, 0, 1);
}

// A boosting car's short exhaust flames, bounded and baked (no glow); k: the car's size against
// the player's. The kid's burn orange and gold; a rival's are drawn half as big again in the
// boost's cyan, so a rival boosting past is told apart from the kid's own boost at a glance.
static void flames(int x, int bottom, float k, bool rival) {
    if (rival) k *= 1.5f;
    const uint8_t a = rival ? C_CYAN : C_ORANGE, b = rival ? C_CREAM : C_GOLD;
    int w = (int)lroundf(7 * k * K), h = (int)lroundf((10 + (int)((g.ms / 30) % 3) * 5) * k * K);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    for (int side = -1; side <= 1; side += 2)
        T->canvas_fill_rect(g.cv, x + (int)lroundf(side * 14 * k * K) - w / 2, bottom - (int)lroundf(4 * k * K), w, h,
                            (g.ms / 60) & 1 ? a : b);
}

// Sparks flying out from a rocket hit, the same size near or far: a far hit still reads.
static void sparks(int x, int cy, uint32_t struck_ms) {
    const float k = 1 - (float)struck_ms / RL_STRUCK_MS;
    const int r = (int)(16 * K + k * 44 * K);
    for (int i = 0; i < 8; i++) {
        const float a = i * 0.7854f + 0.39f;
        const int sx = x + (int)(cosf(a) * r), sy = cy + (int)(sinf(a) * r * 0.7f);
        const float dx = (float)(sx - CC), dy = (float)(sy - CC);
        if (dx * dx + dy * dy < 113.0f * 113.0f)
            T->canvas_fill_circle(g.cv, sx, sy, k < 0.5f ? 3 : 2, k < 0.5f ? C_CREAM : C_ORANGE);
    }
}

static void draw_thing(const RlThing *t) {
    const int y = HORIZON + (int)(DEPTH_K / t->z);
    if (y <= HORIZON || y >= CW) return;
    const int i = y - HORIZON - 1;
    const float scale = t->size * PIC_SCALE * (float)sc_half[i] / (ROAD_SLOPE * (float)CAR_DEPTH);
    int x = sc_center[i] + (int)(t->x * (float)sc_half[i]);
    if (t->struck_ms) x += (int)lroundf(((t->struck_ms / 80) & 1 ? 8 : -8) * scale / PIC_SCALE * K);
    const int lift = (int)(t->lift * 60 * scale / PIC_SCALE * K);
    if (t->shadow)
        T->canvas_fill_rect(g.cv, x - (int)(t->fw * scale * 0.42f * K), y - 1, (int)(t->fw * scale * 0.84f * K),
                            (int)(3 * scale * K) + 1, C_RIM);
    if (t->flames) flames(x, y - lift, scale / PIC_SCALE, true);
    const float w = t->fw * scale * K;
    for (int k = 0; k < t->copies; k++)
        spr(t->sh, t->fw, t->fh, t->frame, x + (int)lroundf((k - (t->copies - 1) / 2.0f) * w), y - lift, scale * K,
            false);
    if (t->struck_ms) sparks(x, y - lift - (int)(t->fh * scale * K / 2), t->struck_ms);
}

static void draw_things(void) {
    for (int i = 1; i < sc_n; i++)   // far first
        for (int j = i; j > 0 && sc_things[j].z > sc_things[j - 1].z; j--) {
            const RlThing t = sc_things[j];
            sc_things[j] = sc_things[j - 1];
            sc_things[j - 1] = t;
        }
    for (int i = 0; i < sc_n; i++) draw_thing(&sc_things[i]);
}

// ---------------------------------------------------------------- sky, clouds, skyline

static void paint_scene_back(int track) {
    for (int i = 0; i < 6; i++) {   // flat bands from the theme's two sky colours
        const int y0 = HORIZON * i / 6, y1 = HORIZON * (i + 1) / 6;
        seg(y0, 0, CW, SKYBAND[track][i]);
        if (y1 > y0 + 1) T->canvas_fill_rect(g.cv, 0, y0 + 1, CW, y1 - y0 - 1, SKYBAND[track][i]);
    }
    if (track != 1 && track != 3) {   // Industrial's sunset haze and Night Run's indigo stay clear
        int off = (int)(g.scroll / 2) % 360;
        if (off < 0) off += 360;
        for (int x = -off - 60; x < (int)(CW / K); x += 360)
            spr(g.sh_clouds, 150, 22, 0, (x + 150) * K, 78 * K, 2 * K, false);
    }
    // The skyline at 2x, mirrored every other tile so it repeats without a seam, its bottom row on the horizon.
    const float tile_w = 320 * 2 * K;
    int start = (int)g.scroll % 640;
    if (start < 0) start += 640;
    const float x0 = -start * K;
    for (int m = 0; m < 3; m++) spr(g.sh_sky, 320, 99, track, x0 + tile_w * m + tile_w / 2, HORIZON + 1, 2 * K, m & 1);
}

// ---------------------------------------------------------------- the kid's paint job (garage looks)

// The sheet's red car is the kid's: its four body shades (the art's own RGB, tools/mksheets.py
// keeps them) are found by the very canvas indices the sheet loaded onto - col(rgb) after the
// load hands back the same entry. The worn paint replaces them, each keeping its share of the
// body colour's brightness; the stripe paints over the body in one flat colour. Every other
// pixel (windows, tyres, lights) passes through as its own index.
#define KID_BODY_N 4
static const uint32_t KID_BODY_RGB[KID_BODY_N] = {0xE61010, 0x941829, 0x4A1020, 0xB43418};
static const uint8_t KID_BODY_F[KID_BODY_N] = {255, 164, 82, 199};   // the shade's share of the body's brightness
static uint8_t KID_BODY_IDX[KID_BODY_N], KID_BODY_MAP[KID_BODY_N];
static int kid_built_paint = -1, kid_built_stripe = -1;

static uint32_t kid_scaled(uint32_t rgb, int k) {   // rgb held to the pixel's shade
    const unsigned r = (rgb >> 16 & 255) * KID_BODY_F[k] / 255, gg = (rgb >> 8 & 255) * KID_BODY_F[k] / 255,
                   b = (rgb & 255) * KID_BODY_F[k] / 255;
    return (r > 255 ? 255 : r) << 16 | (gg > 255 ? 255 : gg) << 8 | (b > 255 ? 255 : b);
}

static void kid_car_build(void) {
    if (kid_built_paint == g.paint && kid_built_stripe == g.stripe) return;
    uint32_t over = 0;   // the stripe's colour, or 0: none
    if (g.stripe == 1) over = 0xFAFAFA;
    if (g.stripe == 2) over = 0xFF7818;
    if (g.stripe == 3) over = 0xFFE63C;
    for (int k = 0; k < KID_BODY_N; k++) {
        KID_BODY_IDX[k] = col(KID_BODY_RGB[k]);
        KID_BODY_MAP[k] = col(kid_scaled(over ? over : PAINT_RGB[g.paint], k));
    }
    kid_built_paint = g.paint;
    kid_built_stripe = g.stripe;
}

// The kid's car, blitted by hand so the worn paint and stripe show: the sheet draw has no
// recolour. Same anchor as spr() (bottom centre), nearest-neighbour like canvas_sprite_scaled.
static void blit_kid_car(float cx, float bottom, float scale, int frame, bool flip) {
    if (!g.sh_cars) return;
    int sw = 0, sh = 0, fw = 0, fh = 0;
    T->sheet_info(g.sh_cars, &sw, &sh, &fw, &fh);
    const uint8_t *px = T->sheet_pixels(g.sh_cars);
    if (!px) return;
    kid_car_build();
    const int w = (int)(fw * scale + 0.5f), h = (int)(fh * scale + 0.5f);
    if (w < 1 || h < 1) return;
    const int x0 = (int)(cx - w / 2.0f), y0 = (int)(bottom - h);
    for (int dy = 0; dy < h; dy++) {
        const int sy = (int)(dy / scale);
        if (sy < 0 || sy >= fh) continue;
        const uint8_t *row = px + sy * sw + frame * fw;
        for (int dx = 0; dx < w; dx++) {
            const int sx = flip ? fw - 1 - (int)(dx / scale) : (int)(dx / scale);
            if (sx < 0 || sx >= fw) continue;
            const uint8_t c = row[sx];
            if (!c) continue;
            uint8_t out = c;
            for (int k = 0; k < KID_BODY_N; k++)
                if (c == KID_BODY_IDX[k]) {
                    out = KID_BODY_MAP[k];
                    break;
                }
            T->canvas_pixel(g.cv, x0 + dx, y0 + dy, out);
        }
    }
}

static void paint_player_car(float steer) {
    static int frame = CAR_STRAIGHT;
    const RlCar *p = &g.race.car[RL_PLAYER];
    const int i = CAR_ROW - HORIZON - 1;
    int x = sc_center[i] + (int)(p->x * (float)sc_half[i]) + (int)(steer * 3 * K);
    if (p->wobbleMs) x += ((g.ms / 40) & 1) ? (int)(3 * K) : -(int)(3 * K);
    const int lean = lean_of(steer, &frame);
    const int lift = (int)(hop_of(p) * 44 * K);
    T->canvas_fill_rect(g.cv, x - (int)(30 * K), CAR_ROW - 3, (int)(60 * K), 3, C_RIM);   // the shadow stays on the road
    if (p->boostMs) flames(x, CAR_ROW - lift, 1, false);
    if (!g.paint && !g.stripe)   // stock red, no stripe: the sheet's own draw
        spr(g.sh_cars, 34, 28, lean * 4, (float)x, (float)(CAR_ROW - lift), 2 * K, false);
    else blit_kid_car((float)x, (float)(CAR_ROW - lift), 2 * K, lean * 4, false);
}

// ---------------------------------------------------------------- outlined text (the reference HUD's numerals)

// Bright letters in a thick black outline, straight on the scene.
static void out_text(int x, int y, const char *s, int scale, uint8_t c) {
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) T->canvas_text(g.cv, x + dx, y + dy, s, C_RIM, scale, true);
    T->canvas_text(g.cv, x, y, s, c, scale, true);
}

static void out_centered(int cx, int y, const char *s, int scale, uint8_t c) {
    out_text(cx - T->text_width(s, scale, true) / 2, y, s, scale, c);
}

// "4th": the reference's big place digit and its small suffix, as one unit centred on cx.
static void out_ordinal(int cx, int y, const char *place, int digit_scale, int suffix_scale, uint8_t c) {
    const char num[2] = {place[0], 0};
    const int w = T->text_width(num, digit_scale, true) + 2 + T->text_width(place + 1, suffix_scale, true);
    int x = cx - w / 2;
    out_text(x, y, num, digit_scale, c);
    out_text(x + T->text_width(num, digit_scale, true) + 2, y + (digit_scale - suffix_scale) * 3, place + 1,
             suffix_scale, c);
}

// ---------------------------------------------------------------- the race HUD

// The speed arc hugs the top rim: 24 slots across 56 degrees either side of 12 o'clock, with a
// gap of 15 degrees either side of 12 o'clock. Which of its pixels belongs to which slot (or is
// its dark rim) is worked out once, so a frame only looks it up.
#define ARC_SEGMENTS 24
#define ARC_DEG 56.0f
#define ARC_GAP 15.0f
#define ARC_R_IN (210.0f * K)
#define ARC_R_OUT (228.0f * K)
#define ARC_MAX 2400
#define ARC_RIM 255

static uint32_t arc_px[ARC_MAX];   // canvas offset << 8 | slot (ARC_RIM: the dark edge and the gaps)
static int arc_n;

static void build_arc(void) {
    arc_n = 0;
    for (int y = 0; y < CC; y++)
        for (int x = 0; x < CW; x++) {
            const float dx = (float)(x - CC), dy = (float)(CC - y), r = sqrtf(dx * dx + dy * dy);
            const float deg = atan2f(dx, dy) * (180.0f / 3.14159265f);
            if (r < ARC_R_IN || r > ARC_R_OUT || fabsf(deg) > ARC_DEG || fabsf(deg) < ARC_GAP || arc_n >= ARC_MAX)
                continue;
            const float side = ARC_DEG - ARC_GAP;   // the two halves read as one arc, left to right
            const float at = (deg < 0 ? deg + ARC_DEG : side + deg - ARC_GAP) / (2 * side) * ARC_SEGMENTS;
            const float in_slot = at - floorf(at);
            const bool edge = r < ARC_R_IN + 1 || r > ARC_R_OUT - 1 || in_slot < 0.12f || in_slot > 0.88f;
            arc_px[arc_n++] = (uint32_t)(y * CW + x) << 8 | (edge ? ARC_RIM : (uint32_t)at);
        }
}

// Slot colours: the road range runs green to gold to orange; the slots past top speed are the boost's cyan.
static void build_slots(void) {
    const int road = (int)(ARC_SEGMENTS / RL_BOOST_CAP + 0.5f);
    for (int i = 0; i < ARC_SEGMENTS; i++) {
        if (i >= road) {
            SLOT[i] = C_CYAN;
            continue;
        }
        const float t = (float)i / (road - 1);
        const uint32_t a = t < 0.5f ? 0x7BE07B : 0xFFD23A, b = t < 0.5f ? 0xFFD23A : 0xFF8A1E;
        const float u = t < 0.5f ? t * 2 : t * 2 - 1;
        const uint32_t rr = (uint32_t)((a >> 16 & 255) * (1 - u) + (b >> 16 & 255) * u);
        const uint32_t gg = (uint32_t)((a >> 8 & 255) * (1 - u) + (b >> 8 & 255) * u);
        const uint32_t bb = (uint32_t)((a & 255) * (1 - u) + (b & 255) * u);
        SLOT[i] = col(rr << 16 | gg << 8 | bb);
    }
}

static void paint_speed_arc(void) {
    const RlCar *p = &g.race.car[RL_PLAYER];
    bool ice = false;
    const bool slowed =
        p->protectMs || (!rl_airborne(p) && rl_terrain_cap(g.race.track, g.race.rung, p->dist, p->x, &ice) < 1);
    const int lit = (int)lroundf(fminf(p->speed / RL_BOOST_CAP, 1) * ARC_SEGMENTS);
    for (int i = 0; i < arc_n; i++) {
        const int slot = arc_px[i] & 255;
        const uint8_t c =
            slot == ARC_RIM ? C_RIM : slot >= lit ? C_PLATE : slowed ? C_HELD : SLOT[slot];
        T->canvas_pixel(g.cv, (int)(arc_px[i] >> 8) % CW, (int)(arc_px[i] >> 8) / CW, c);
    }
}

static void paint_action_button(int cx, int cy, int item, bool lit, bool full) {
    const int count = g.race.inventory[item];
    const int inward = item == RL_BOOST ? 1 : -1;   // the count sits toward the middle of the screen
    T->canvas_fill_circle(g.cv, cx, cy, 19, C_RIM);
    T->canvas_fill_circle(g.cv, cx, cy, 17, lit ? (item == RL_BOOST ? C_CYAN : C_ORANGE) : count ? C_RING : C_DIM);
    T->canvas_fill_circle(g.cv, cx, cy, 15, count ? C_PLATE : C_INK);
    const char n[2] = {(char)('0' + count), 0};
    spr(g.sh_pick, 16, 20, item, (float)cx, cy + (int)(22 * K), 2.2f * K, false);
    const int w = T->text_width(n, 2, true);
    out_text(cx + inward * (int)(20 * K) - w / 2, cy + (int)(12 * K), n, 2, count ? C_CREAM : C_DIM);
    if (full) out_centered(cx + inward * (int)(8 * K), cy - (int)(70 * K), "FULL", 1, C_GOLD);
}

static const char *ordinal(int n) {
    static const char *const O[] = {"1st", "2nd", "3rd", "4th"};
    return O[(n < 1 ? 1 : n > 4 ? 4 : n) - 1];
}

// The speed and the lap flank the place numeral under the arc, symmetric about the vertical
// axis (the original's Home sign has no job on the watch, so 12 o'clock is the place's).
static void paint_hud(void) {
    const RlRace *r = &g.race;
    const RlCar *p = &r->car[RL_PLAYER];
    paint_speed_arc();

    // the place at 12 o'clock, in the Home sign's stead
    out_ordinal(CC, 10, ordinal(r->place), 3, 1, C_GOLD);

    // the speed: big digits just under the arc, cyan while boosting, red-orange when held back
    bool ice = false;
    const bool slowed =
        p->protectMs || (!rl_airborne(p) && rl_terrain_cap(g.race.track, g.race.rung, p->dist, p->x, &ice) < 1);
    const uint8_t speed_c = p->boostMs ? C_CYAN : slowed ? C_HELD : C_CREAM;
    char n[8];
    snprintf(n, sizeof(n), "%d", (int)lroundf(p->speed * MPH_AT_TOP));
    const int wn = T->text_width(n, 2, true), wm = T->text_width("mph", 1, true);
    const int sx = CC + 52 - (wn + 2 + wm) / 2;
    out_text(sx, 32, n, 2, speed_c);
    out_text(sx + wn + 2, 36, "mph", 1, speed_c);

    // the lap, the speed's mirror on the left
    char lap[8];
    snprintf(lap, sizeof(lap), "%d/%d", rl_lap_of(r, RL_PLAYER), RL_LAPS);
    out_centered(CC - 52, 32, lap, 2, C_CREAM);

    paint_action_button(28, CC, RL_BOOST, p->boostMs > 0, r->fullMs[RL_BOOST] > 0);
    paint_action_button(CW - 28, CC, RL_ROCKET, r->cooldownMs > 0, r->fullMs[RL_ROCKET] > 0);

    // the news, alone over the road: the countdown, the lap, a hit, the finish
    if (r->phase == RL_COUNTDOWN) {
        const int left = 3 - (int)(r->ms * 3 / RL_COUNTDOWN_MS);
        char c[2] = {(char)('0' + (left < 1 ? 1 : left > 3 ? 3 : left)), 0};
        out_centered(CC, 73, c, 4, C_GOLD);
    } else if (r->raceMs < 700) out_centered(CC, 73, "GO!", 4, C_GREEN);
    if (r->calloutMs) out_centered(CC, 82, r->playerLap >= RL_LAPS ? "Final lap" : "Lap 2", 2, C_CREAM);
    if (r->phase == RL_FINISHED) out_centered(CC, 90, "Finish!", 3, C_GOLD);
    if (r->hitMs) out_centered(CC, r->calloutMs ? 106 : 95, "Hit!", 2, C_ORANGE);
}

// ---------------------------------------------------------------- the pages

static void paint_race_scene(void) {
    const RlCar *p = &g.race.car[RL_PLAYER];
    const float cam_dist = p->dist - CAMERA_BACK;
    const float cam_x = p->x * 0.7f;
    if (fabsf(p->dist - (float)g.scroll_dist) < 50)
        g.scroll = fmodf(g.scroll + rl_curve(g.race.track, p->dist) * (p->dist - (float)g.scroll_dist) * 0.9f, 3600);
    else
        g.scroll = 0;   // a new race starts the skyline afresh
    g.scroll_dist = (uint32_t)p->dist;
    project(cam_dist, cam_x);
    paint_scene_back(g.track);
    for (int y = HORIZON + 1; y < CW; y++) road_row(cam_dist, y);
    for (int y = HORIZON + 3; y < CW; y++)
        rails(y, sc_center[y - HORIZON - 1], sc_half[y - HORIZON - 1], cam_dist + sc_z[y - HORIZON - 1]);
    sc_n = 0;
    place_track(cam_dist);
    place_cars(cam_dist);
    draw_things();
    paint_player_car(g.steer);
}

static void paint_race(void) {
    paint_race_scene();
    paint_hud();
}

#define CARD_W 68
#define CARD_H 48

// A track card: the original's plate, its sky and skyline in a box, the two name lines.
static void paint_track_card(int i, int x, int y, bool pressed) {
    const RlTrack *t = &RL_TRACK[i];
    if (pressed) y += 1;
    T->canvas_fill_rect(g.cv, x - CARD_W / 2, y - CARD_H / 2, CARD_W, CARD_H, C_PLATE_HI);
    T->canvas_fill_rect(g.cv, x - CARD_W / 2 + 2, y - CARD_H / 2 + 2, CARD_W - 4, CARD_H - 4, C_PLATE);
    // the track's own skyline, the bottom rows of the backdrop, the middle crop as the original's
    const uint8_t *px = T->sheet_pixels(g.sh_sky);
    if (px) {
        int sw = 0, sh = 0, fw = 0, fh = 0;
        T->sheet_info(g.sh_sky, &sw, &sh, &fw, &fh);
        const int crop_w = CARD_W - 4, crop_h = 18, src_x0 = (fw - crop_w) / 2, src_y0 = fh - crop_h;
        for (int dy = 0; dy < crop_h; dy++)
            for (int dx = 0; dx < crop_w; dx++) {
                const uint8_t c = px[(src_y0 + dy) * sw + i * fw + src_x0 + dx];
                if (c) T->canvas_pixel(g.cv, x - CARD_W / 2 + 2 + dx, y - CARD_H / 2 + 2 + dy, c);
            }
    }
    T->canvas_text_centered(g.cv, x, y + 8, t->line1, C_CREAM, 1, true);
    T->canvas_text_centered(g.cv, x, y + 17, t->line2, C_CREAM, 1, true);
}

static void paint_tracks(void) {
    T->canvas_clear(g.cv, C_INK);
    out_centered(CC, 6, "RALLY", 2, C_GOLD);
    // the difficulty chip: the adaptive ladder, or a fixed level (the original's Mode)
    char chip[12];
    snprintf(chip, sizeof(chip), "< %s >", MODE_NAME[g.mode]);
    const tat_input_t *in = T->input();
    const bool chip_dn = in->touch.down && abs(in->touch.x / SCALE - CC) <= 40 && abs(in->touch.y / SCALE - 32) <= 8;
    T->canvas_fill_rect(g.cv, CC - 40, 24, 80, 16, chip_dn ? C_GOLD : C_PLATE_HI);
    T->canvas_text_centered(g.cv, CC, 32, chip, chip_dn ? C_INK : C_CREAM, 1, true);
    for (int i = 0; i < RL_TRACKS; i++) {
        const int x = i % 2 ? CC + 38 : CC - 38, y = i < 2 ? 68 : 124;
        const bool pressed =
            in->touch.down && abs(in->touch.x / SCALE - x) <= CARD_W / 2 && abs(in->touch.y / SCALE - y) <= CARD_H / 2;
        paint_track_card(i, x, y, pressed);
        if (g.mode == G_AUTO) {   // the ladder's level the next race here runs at
            char lv[8];
            snprintf(lv, sizeof(lv), "LV %d", level_on(i));
            out_text(x - CARD_W / 2 + 4, y - CARD_H / 2 + 3, lv, 1, C_CREAM);
        }
    }
    T->canvas_text_centered(g.cv, CC, 172, "TAP A TRACK TO RACE IT", C_DIM, 1, true);
    // the garage: what the stars are for
    char st[12];
    snprintf(st, sizeof(st), "GARAGE *%d", g.stars);
    const bool g_dn = in->touch.down && abs(in->touch.x / SCALE - CC) <= 42 && abs(in->touch.y / SCALE - 156) <= 8;
    T->canvas_fill_rect(g.cv, CC - 42, 148, 84, 16, g_dn ? C_GOLD : C_ORANGE);
    T->canvas_fill_rect(g.cv, CC - 40, 150, 80, 12, g_dn ? C_GOLD : C_PLATE_HI);
    T->canvas_text_centered(g.cv, CC, 156, st, g_dn ? C_INK : C_GOLD, 1, true);
}

static void paint_calibrate(void) {
    // the ring page: a quiet plate, the road waiting under it (the original dims its page too)
    for (int y = 0; y < CW; y++) seg(y, 0, CW, C_PLATE);
    T->canvas_fill_circle(g.cv, CC, CC, 66, C_INK);
    T->canvas_fill_circle(g.cv, CC, CC, 64, C_PLATE);
    const int ring_r = 44;
    const int dots = (int)(rc_card_ring(&g.card) * 36);
    for (int i = 0; i < 36; i++) {   // from 12 o'clock, clockwise, like the original's ring
        const float a = (float)i * 6.2831853f / 36;
        const int x = CC + (int)lroundf(sinf(a) * ring_r), y = CC + 2 - (int)lroundf(cosf(a) * ring_r);
        T->canvas_fill_circle(g.cv, x, y, i < dots ? 2 : 1, i < dots ? (dots >= 36 ? C_GREEN : C_GOLD) : C_PLATE_HI);
    }
    if (g.card.pose == RC_WHEEL) T->canvas_text_centered(g.cv, CC, CC - 14, "WHEEL", C_CREAM, 2, true);
    if (g.card.phase == RC_CARD_HOLD) {
        T->canvas_text_centered(g.cv, CC, CC - 58, "HOLD IT LIKE THIS", C_CREAM, 1, true);
        T->canvas_text_centered(g.cv, CC, CC + 52, rc_card_elbows(&g.card) ? "REST YOUR ELBOWS" : "KEEP STILL",
                                C_DIM, 1, true);
    } else {
        T->canvas_text_centered(g.cv, CC, CC - 58, "TURN TO STEER.", C_CREAM, 1, true);
        T->canvas_text_centered(g.cv, CC, CC + 46, "THE WHEEL DRIVES ITSELF.", C_CREAM, 1, true);
        const char *go_line = "TURN TO START";
        const int w = T->text_width(go_line, 1, true) + 14;
        T->canvas_fill_rect(g.cv, CC - w / 2, CC - 40, w, 15, C_GOLD);
        T->canvas_text_centered(g.cv, CC, CC - 37, go_line, C_INK, 1, true);
    }
}

// The welcome wizard, in the ring page's style: the quiet plate, the lines, the gold
// pill. A tap moves on, a swipe right steps back; the last tap hands over to the grip
// lesson, where the wheel pose settles the first race's neutral.
static void paint_help(void) {
    for (int y = 0; y < CW; y++) seg(y, 0, CW, C_PLATE);
    T->canvas_fill_circle(g.cv, CC, CC, 66, C_INK);
    T->canvas_fill_circle(g.cv, CC, CC, 64, C_PLATE);
    char pg[32];
    snprintf(pg, sizeof(pg), "%d OF %d", g.help_page + 1, RL_HELP_PAGES);
    T->canvas_text_centered(g.cv, CC, 58, pg, C_GOLD, 1, true);
    if (g.help_page == 0) {
        T->canvas_text_centered(g.cv, CC, 96, "HOLD IT LIKE A WHEEL", C_CREAM, 1, true);
        T->canvas_text_centered(g.cv, CC, 112, "TURN IT TO STEER.", C_CREAM, 1, true);
        T->canvas_text_centered(g.cv, CC, 128, "GRAB THE CHARGES.", C_CREAM, 1, true);
    } else {
        T->canvas_text_centered(g.cv, CC, 96, "LEFT BOOSTS, RIGHT", C_CREAM, 1, true);
        T->canvas_text_centered(g.cv, CC, 112, "FIRES. PWR BOOSTS.", C_CREAM, 1, true);
        T->canvas_text_centered(g.cv, CC, 128, "STARS TUNE YOUR CAR.", C_CREAM, 1, true);
    }
    const char *go_line = g.help_page == RL_HELP_PAGES - 1 ? "TO THE WHEEL" : "MORE";
    const int w = T->text_width(go_line, 1, true) + 14;
    T->canvas_fill_rect(g.cv, CC - w / 2, 152, w, 15, C_GOLD);
    T->canvas_text_centered(g.cv, CC, 155, go_line, C_INK, 1, true);
}

// The finish, then this kid's records: the place says the rest (the original's results page).
static void paint_results(void) {
    T->canvas_clear(g.cv, C_INK);
    const RlRace *r = &g.race;
    out_ordinal(CC, 32, ordinal(r->place), 3, 1, C_GOLD);
    char buf[32];
    const uint32_t ms = r->car[RL_PLAYER].finishMs;
    snprintf(buf, sizeof(buf), "Your time %u:%02u.%u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60),
             (unsigned)(ms / 100 % 10));
    T->canvas_text_centered(g.cv, CC, 62, buf, C_CREAM, 1, true);
    const uint32_t lap = rl_best_lap(r);
    if (lap) {
        snprintf(buf, sizeof(buf), "Best lap %u.%us", (unsigned)(lap / 1000), (unsigned)(lap / 100 % 10));
        T->canvas_text_centered(g.cv, CC, 74, buf, C_DIM, 1, true);
    }
    if (g.new_best & 1) out_centered(CC, 86, "Your best yet!", 2, C_GREEN);
    else if (g.prev_best && ms > g.prev_best) {
        snprintf(buf, sizeof(buf), "+%u.%us", (unsigned)((ms - g.prev_best) / 10000),
                 (unsigned)((ms - g.prev_best) / 1000 % 10));
        T->canvas_text_centered(g.cv, CC, 88, buf, C_DIM, 1, true);
    }
    // what the finish paid, and the rank it reached, clear of the best-yet banner
    if (g.pay) {
        if (g.rank_up) snprintf(buf, sizeof(buf), "* +%d  YOU ARE %s", g.pay, RANK_NAME[g.rank_up]);
        else snprintf(buf, sizeof(buf), "* +%d", g.pay);
        out_centered(CC, g.new_best ? 104 : 97, buf, 1, C_GOLD);
    }
    // the two taps: race again (left), the tracks (right)
    const tat_input_t *in = T->input();
    const bool a_down = in->touch.down && abs(in->touch.x / SCALE - (CC - 48)) <= 32 && abs(in->touch.y / SCALE - 128) <= 11;
    const bool t_down = in->touch.down && abs(in->touch.x / SCALE - (CC + 48)) <= 32 && abs(in->touch.y / SCALE - 128) <= 11;
    for (int k = 0; k < 2; k++) {
        const int x = k ? CC + 48 : CC - 48;
        T->canvas_fill_rect(g.cv, x - 32, 117, 64, 22, k ? (t_down ? C_GOLD : C_ORANGE) : (a_down ? C_GOLD : C_ORANGE));
        T->canvas_fill_rect(g.cv, x - 30, 119, 60, 18, k ? (t_down ? C_GOLD : C_PLATE_HI) : (a_down ? C_GOLD : C_PLATE_HI));
        T->canvas_text_centered(g.cv, x, 128, k ? "TRACKS" : "REPLAY", C_CREAM, 1, true);
    }
}

// ---------------------------------------------------------------- the garage

#define GAR_ROW_W 112
#define GAR_ROW_H 22
#define GAR_ROW_Y0 58
#define GAR_ROW_GAP 24

static void paint_garage(void) {
    T->canvas_clear(g.cv, C_INK);
    T->canvas_text_centered(g.cv, CC, 12, "GARAGE", C_GOLD, 2, true);
    char line[32];
    snprintf(line, sizeof(line), "*%d", g.stars);
    out_text(50, 24, line, 1, C_GOLD);
    snprintf(line, sizeof(line), "%s", RANK_NAME[rank_of(g.finishes)]);
    out_text(186 - T->text_width(line, 1, true), 24, line, 1, C_DIM);
    const tat_input_t *in = T->input();
    for (int t = 0; t < 2; t++) {   // the two shelves
        const int x = t ? CC + 40 : CC - 40;
        const bool on = g.garage_tab == t;
        const bool dn = !on && in->touch.down && abs(in->touch.x / SCALE - x) <= 35 && abs(in->touch.y / SCALE - 40) <= 8;
        T->canvas_fill_rect(g.cv, x - 35, 32, 70, 16, on || dn ? C_GOLD : C_PLATE_HI);
        T->canvas_text_centered(g.cv, x, 40, t ? "LOOKS" : "PARTS", on || dn ? C_INK : C_CREAM, 1, true);
    }
    if (!g.garage_tab) {   // the five Power parts, the next tier's price on the row
        for (int p = 0; p < RL_PARTS; p++) {
            const int y = GAR_ROW_Y0 + p * GAR_ROW_GAP;
            const bool dn = in->touch.down && abs(in->touch.x / SCALE - CC) <= GAR_ROW_W / 2 &&
                            abs(in->touch.y / SCALE - y) <= GAR_ROW_H / 2;
            T->canvas_fill_rect(g.cv, CC - GAR_ROW_W / 2, y - GAR_ROW_H / 2 + (dn ? 1 : 0), GAR_ROW_W, GAR_ROW_H - 1,
                                C_PLATE_HI);
            T->canvas_fill_rect(g.cv, CC - GAR_ROW_W / 2 + 1, y - GAR_ROW_H / 2 + 1 + (dn ? 1 : 0), GAR_ROW_W - 2,
                                GAR_ROW_H - 3, C_PLATE);
            T->canvas_text(g.cv, CC - 52, y - 9, PART_NAME[p], C_CREAM, 1, true);
            T->canvas_text(g.cv, CC - 52, y + 1, PART_GAIN[p], C_DIM, 1, true);
            const int t = tier_of(p);
            for (int d = 0; d < RL_TIERS; d++)
                T->canvas_fill_circle(g.cv, CC + 32 + d * 10, y - 8, 2, d < t ? C_GOLD : C_PLATE_HI);
            const int need = unlock_at(p);
            int px = CC + 52;   // the right column, right-aligned to the row's edge
            if (t >= RL_TIERS) {
                snprintf(line, sizeof(line), "MAX");
                px -= T->text_width(line, 1, true);
                T->canvas_text(g.cv, px, y + 4, line, C_GREEN, 1, true);
            } else if (need) {
                snprintf(line, sizeof(line), "%d RACES", need);
                px -= T->text_width(line, 1, true);
                T->canvas_text(g.cv, px, y + 4, line, C_HELD, 1, true);
            } else {
                snprintf(line, sizeof(line), "*%d", PART_PRICE[t]);
                px -= T->text_width(line, 1, true);
                T->canvas_text(g.cv, px, y + 4, line, g.stars >= PART_PRICE[t] ? C_GOLD : C_DIM, 1, true);
            }
        }
    } else {   // the nine paints and the four stripes; a tap wears what is owned
        for (int i = 0; i < RL_PAINTS; i++) {
            const int x = CC + (i % 3 - 1) * 44, y = 56 + i / 3 * 30;
            const bool owned = look_owned(GP_PAINT, i), worn = look_worn(GP_PAINT, i);
            T->canvas_fill_circle(g.cv, x, y, 12, C_RIM);
            T->canvas_fill_circle(g.cv, x, y, worn ? 10 : 9, col(PAINT_RGB[i]));
            const char *l;
            if (worn) l = "WORN";
            else if (owned) l = "OWN";
            else {
                snprintf(line, sizeof(line), "*%d", PAINT_PRICE[i]);
                l = line;
            }
            T->canvas_text_centered(g.cv, x, y + 16, l,
                                    worn ? C_GOLD : owned ? C_CREAM : g.stars >= PAINT_PRICE[i] ? C_GOLD : C_DIM, 1,
                                    true);
        }
        for (int s = 0; s < RL_STRIPES; s++) {
            const int x = CC + (s - 1) * 52, y = 156;
            const bool worn = look_worn(GP_STRIPE, s);
            T->canvas_fill_rect(g.cv, x - 25, y - 8, 50, 16, worn ? C_GOLD : C_PLATE_HI);
            T->canvas_text_centered(g.cv, x, y, STRIPE_NAME[s], worn ? C_INK : C_CREAM, 1, true);
        }
    }
    blit_kid_car((float)CC, 200, 1.2f, CAR_STRAIGHT * 4, false);   // the car as it is worn now
    T->canvas_fill_rect(g.cv, CC - 30, 207, 60, 14, C_ORANGE);
    T->canvas_fill_rect(g.cv, CC - 28, 209, 56, 10, C_PLATE_HI);
    T->canvas_text_centered(g.cv, CC, 214, "BACK", C_CREAM, 1, true);
}

static void garage_save(void) {   // every purchase checkpoints at once (the original's dirtyNow)
    save_int("st", g.stars);
    save_int("fin", g.finishes);
    save_int("tr", g.tiers);
    save_int("lk", g.looks);
    save_int("pe", g.paint);
    save_int("se", g.stripe);
    save_int("mod", g.mode);
}

static void garage_open(void) {   // a visit begins: its purchases Undo until the kid leaves
    memset(&g.visit, 0, sizeof(g.visit));
    g.visit.paint = (uint8_t)g.paint;
    g.visit.stripe = (uint8_t)g.stripe;
    go(SC_GARAGE);
}

static void garage_wear(int group, int i) {
    if (group == GP_PAINT) g.paint = i;
    else g.stripe = i;
    kid_built_paint = -1;   // the next blit rebuilds
    garage_save();
    g.dirty = true;
}

static void garage_tap_part(int p) {
    const int t = tier_of(p);
    if (t >= RL_TIERS || unlock_at(p)) return;   // full, or still waiting on the rank
    if (g.visit.parts[p]) {   // undo: the top tier bought this visit goes back
        set_tier(p, t - 1);
        g.stars += PART_PRICE[t - 1];
        g.visit.parts[p]--;
        T->log("rl undo part=%d tier=%d", p, t - 1);
    } else if (g.stars >= PART_PRICE[t]) {
        g.stars -= PART_PRICE[t];
        set_tier(p, t + 1);
        g.visit.parts[p]++;
        T->log("rl buy part=%d tier=%d stars=%d", p, t + 1, g.stars);
    }
    garage_save();
    g.dirty = true;
}

static void garage_tap_look(int group, int i) {
    if (look_owned(group, i)) {
        if (look_worn(group, i) && look_bought_this_visit(group, i)) {   // undo: back to what it wore coming in
            g.looks &= ~(1 << look_bit(group, i));
            g.visit.looks &= ~(1 << look_bit(group, i));
            g.stars += price_of(group, i);
            const int back = group == GP_PAINT ? g.visit.paint : g.visit.stripe;
            T->log("rl undo look=%d", look_bit(group, i));
            garage_wear(group, look_owned(group, back) ? back : 0);
            return;
        }
        garage_wear(group, i);   // owned: just wear it
    } else if (g.stars >= price_of(group, i)) {
        g.stars -= price_of(group, i);
        g.looks |= 1 << look_bit(group, i);
        g.visit.looks |= 1 << look_bit(group, i);
        T->log("rl buy look=%d stars=%d", look_bit(group, i), g.stars);
        garage_wear(group, i);   // a new look goes on at once
    }
}

static void update_garage(void) {
    const tat_gestures_t *ges = T->gestures();
    if (!ges->tap) return;
    const int x = ges->x / SCALE, y = ges->y / SCALE;
    if (abs(x - CC) <= 30 && abs(y - 214) <= 8) {
        go(SC_TRACKS);
        return;
    }
    if (abs(y - 40) <= 8) {
        if (abs(x - (CC - 40)) <= 35 && g.garage_tab) g.garage_tab = 0;
        else if (abs(x - (CC + 40)) <= 35 && !g.garage_tab) g.garage_tab = 1;
        else return;
        g.dirty = true;
        return;
    }
    if (!g.garage_tab) {
        for (int p = 0; p < RL_PARTS; p++)
            if (abs(x - CC) <= GAR_ROW_W / 2 && abs(y - (GAR_ROW_Y0 + p * GAR_ROW_GAP)) <= GAR_ROW_H / 2) {
                garage_tap_part(p);
                return;
            }
    } else {
        for (int i = 0; i < RL_PAINTS; i++) {
            const int px = CC + (i % 3 - 1) * 44, py = 56 + i / 3 * 30;
            if ((x - px) * (x - px) + (y - py) * (y - py) <= 14 * 14) {
                garage_tap_look(GP_PAINT, i);
                return;
            }
        }
        for (int s = 0; s < RL_STRIPES; s++)
            if (abs(x - (CC + (s - 1) * 52)) <= 25 && abs(y - 156) <= 8) {
                garage_tap_look(GP_STRIPE, s);
                return;
            }
    }
}

static void draw_page(void) {
    switch (g.screen) {
    case SC_HELP: paint_help(); break;
    case SC_TRACKS: paint_tracks(); break;
    case SC_GARAGE: paint_garage(); break;
    case SC_CALIBRATE: paint_calibrate(); break;
    case SC_RACE: paint_race(); break;
    default: paint_results(); break;
    }
}

// ---------------------------------------------------------------- the bot (RL_AUTOPLAY)

#if RL_AUTOPLAY
// A scripted driver: hold the middle with a bend's inside cut, boost on straights, rocket a rival
// ahead. Deterministic from the race seed, so whole races replay exactly.
static float bot_steer(void) {
    const RlRace *r = &g.race;
    const RlCar *c = &r->car[RL_PLAYER];
    const RlTrack *t = r->track;
    float line = rl_curve(t, c->dist + 30) * 0.35f;
    // around what it sees ahead, as a rival does
    for (int f = 0; f < t->nFeatures; f++) {
        const RlFeature *o = &t->features[f];
        if (o->kind == RL_PICKUP || !rl_active(o, r->rung)) continue;
        const float ahead = rl_middle_ahead(t, o, c->dist), clear = o->kind == RL_OBSTACLE ? 0 : -rl_feature_len(t, o) / 2;
        const float ox = o->x / 100.0f, room = o->w / 100.0f + 0.3f;
        if (ahead > clear && ahead < 60 && fabsf(line - ox) < room) line = ox + (ox > 0 ? -room : room);
    }
    for (int j = 1; j < RL_CARS; j++) {
        const RlCar *o = &r->car[j];
        if (o->finished || o->out || o->dist < c->dist || o->dist - c->dist > 14 || fabsf(o->x - line) > 0.35f) continue;
        line = o->x + (o->x > 0 ? -0.4f : 0.4f);
    }
    const float feed = rl_curve(t, c->dist) * RL_DRIFT * c->speed * c->speed / RL_STEER_RATE;
    return clampf2((line - c->x) * 2.5f + feed, -1, 1);
}

static bool straight_ahead(void) {
    const RlCar *c = &g.race.car[RL_PLAYER];
    return fabsf(rl_curve(g.race.track, c->dist + 30)) < 0.3f;
}
#endif

// ---------------------------------------------------------------- the game

static void go(int s) {
    g.screen = s;
    g.page_ms = g.ms;
    g.dirty = true;
    T->log("screen=rally_%s", SCREEN_NAME[s]);
}

static void record_finish(void) {
    const RlRace *r = &g.race;
    const uint32_t ms = r->car[RL_PLAYER].finishMs, lap = rl_best_lap(r);
    g.prev_best = g.save_br[g.track] ? (uint32_t)g.save_br[g.track] * 100u : 0;
    g.new_best = 0;
    if (!g.save_br[g.track] || (int)(ms / 100) < g.save_br[g.track]) {
        g.save_br[g.track] = (int)(ms / 100);
        g.new_best |= 1;
        char key[8];
        snprintf(key, sizeof(key), "br%d", g.track);
        T->save_set(key, g.save_br[g.track]);
    }
    if (lap && (!g.save_bl[g.track] || (int)(lap / 100) < g.save_bl[g.track])) {
        g.save_bl[g.track] = (int)(lap / 100);
        g.new_best |= 2;
        char key[8];
        snprintf(key, sizeof(key), "bl%d", g.track);
        T->save_set(key, g.save_bl[g.track]);
    }
    if (r->phase == RL_FINISHED) {   // the ladder moves on a finished race only
        const int next = rl_next_level(r->level, g.track, r->place, rl_runaway(r));
        if (next != g.save_level[g.track]) {
            g.save_level[g.track] = next;
            char key[8];
            snprintf(key, sizeof(key), "lvl%d", g.track);
            T->save_set(key, next);
        }
        // every finish counts toward the rank, and the place pays stars (the simplified purse)
        const int before = rank_of(g.finishes);
        if (g.finishes < 255) g.finishes++;
        g.rank_up = rank_of(g.finishes) > before ? rank_of(g.finishes) : 0;
        g.pay = PAY_PLACE[r->place < 1 ? 1 : r->place > 4 ? 4 : r->place - 1];
        g.stars += g.pay;
        garage_save();
        T->log("rl pay stars=%d rank=%d", g.pay, g.rank_up);
    }
    T->log("rl finish place=%d ms=%u best=%d level=%d", r->place, ms, g.save_br[g.track], g.save_level[g.track]);
}

static void start_race(void) {
    uint8_t kit[RL_PARTS];   // the kid's parts, not the stock car any more
    for (int i = 0; i < RL_PARTS; i++) kit[i] = (uint8_t)tier_of(i);
    rl_start(&g.race, &RL_TRACK[g.track], g.seed + ++g.runs, level_on(g.track), kit);
    if (RIVAL_LOOKALIKE[g.paint])   // a rival in the kid's exact colour wears stock red instead
        for (int i = 1; i < RL_CARS; i++)
            if (g.race.car[i].paint == RIVAL_LOOKALIKE[g.paint]) g.race.car[i].paint = 0;
    g.steer = 0;
    g.ctl.steer = 0;
    g.ctl.boost = g.ctl.rocket = false;
    g.finish_hold = 0;
    g.pay = g.rank_up = 0;
    go(SC_RACE);
}

static RcGrav grav_now(void) {
    const tat_input_t *in = T->input();
    const RcGrav grav = {in->tilt.ax * 1000, in->tilt.ay * 1000, in->tilt.az * 1000};
    return grav;
}

static void simulate(float dt) {
#if RL_AUTOPLAY
    const float target = bot_steer();
#else
    const RcGrav grav = grav_now();
    const float target = rc_steer(grav, g.neutral);
#endif
    float frame_ms = dt * 1000;
    if (frame_ms > RL_MAX_FRAME_MS) frame_ms = RL_MAX_FRAME_MS;
    g.step_ms += (uint32_t)frame_ms;
    while (g.step_ms >= RL_STEP_MS && g.race.phase != RL_FINISHED) {
        g.step_ms -= RL_STEP_MS;
        g.steer += (target - g.steer) * (RL_STEP_MS / (100.0f + RL_STEP_MS));   // ~100 ms smoothing
        const bool racing = g.race.phase == RL_RACING;
        RlControls c;
        c.steer = g.steer;
#if RL_AUTOPLAY
        const RlCar *p = &g.race.car[RL_PLAYER];
        c.boost = racing && g.race.inventory[RL_BOOST] && !p->boostMs && straight_ahead();
        c.rocket = racing && g.race.inventory[RL_ROCKET] && !g.race.cooldownMs &&
                   g.race.car[1].dist - p->dist > 8 && g.race.car[1].dist - p->dist < 40 &&
                   fabsf(g.race.car[1].x - p->x) < 0.35f;
#else
        c.boost = racing && g.btn_boost;
        c.rocket = racing && g.btn_rocket;
#endif
        g.btn_boost = g.btn_rocket = false;   // spent or not, a press is used once
        rl_step(&g.race, &c);
    }
#if RL_DEBUG
    if (g.ms - g.debug_ms >= 200) {
        g.debug_ms = g.ms;
        const RlCar *p = &g.race.car[RL_PLAYER];
        T->log("rl lap=%d place=%d speed=%d dist=%d x=%d inv=%d,%d steer=%d", g.race.playerLap, g.race.place,
               (int)(g.race.car[RL_PLAYER].speed * 100), (int)p->dist, (int)(p->x * 100), g.race.inventory[0],
               g.race.inventory[1], (int)(g.steer * 100));
    }
#endif
}

static void update_race(float dt) {
    simulate(dt);
    if (g.race.phase == RL_FINISHED) {
        g.finish_hold += (uint32_t)(dt * 1000);
        if (g.finish_hold >= 600) {   // the finish line flashes this long before the results
            record_finish();
            go(SC_RESULTS);
        }
    }
}

static void update_tracks(void) {
    const tat_gestures_t *ges = T->gestures();
    if (!ges->tap) return;
    if (abs(ges->x / SCALE - CC) <= 40 && abs(ges->y / SCALE - 32) <= 8) {   // the chip: AUTO -> EASY -> ...
        g.mode = (g.mode + 1) % G_MODES;
        garage_save();
        g.dirty = true;
        return;
    }
    if (abs(ges->x / SCALE - CC) <= 42 && abs(ges->y / SCALE - 156) <= 8) {   // the garage pill
        garage_open();
        return;
    }
    for (int i = 0; i < RL_TRACKS; i++) {
        const int x = i % 2 ? CC + 38 : CC - 38, y = i < 2 ? 68 : 124;
        if (abs(ges->x / SCALE - x) <= CARD_W / 2 && abs(ges->y / SCALE - y) <= CARD_H / 2) {
            g.track = i;
            go(SC_CALIBRATE);
            return;
        }
    }
}

static void update_results(void) {
    const tat_gestures_t *ges = T->gestures();
    if (!ges->tap) return;
    if (abs(ges->x / SCALE - (CC - 48)) <= 32 && abs(ges->y / SCALE - 128) <= 11) start_race();
    else if (abs(ges->x / SCALE - (CC + 48)) <= 32 && abs(ges->y / SCALE - 128) <= 11) go(SC_TRACKS);
}

// The welcome wizard: shown once before the grip lesson (a first visit that has not
// read it yet), always reachable from the pause menu. It returns where it came from.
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
        if (++g.help_page >= RL_HELP_PAGES) help_done();
        else g.dirty = true;
    }
}

static void rl_update(float dt) {
    if (!g.cv) return;
    if (dt > 1.0f / 20) dt = 1.0f / 20;
    g.ms += (uint32_t)(dt * 1000 + 0.5f);
    const tat_input_t *in = T->input();
    const tat_gestures_t *ges = T->gestures();

    if (T->menu_is_open()) {
        switch (T->menu_update()) {
        case 0: T->menu_toggle_sound(); break;
        case 1:   // quit to the tracks
            if (g.screen == SC_RACE) {
                g.screen = SC_TRACKS;
                go(SC_TRACKS);
            }
            T->menu_close();
            break;
        case 2:   // the garage: a race still running is left behind
            T->menu_close();
            garage_open();
            break;
        case 3:   // the wizard, over whatever screen asked for it
            T->menu_close();
            help_open(g.screen);
            break;
        }
        if (!T->menu_is_open()) g.dirty = true;
        return;
    }
    if (ges->swipe_left) {
        T->menu_open();
        return;
    }

    // the race's two buttons: PWR is Boost; a tap on a button presses it
    if (g.screen == SC_RACE) {
        const int cx = in->touch.x / SCALE, cy = in->touch.y / SCALE;
        if (in->touch.pressed) {
            const float dxl = (float)(cx - 28), dyl = (float)(cy - CC), dxr = (float)(cx - (CW - 28));
            if (dxl * dxl + dyl * dyl <= 19 * 19) g.btn_boost = true;
            if (dxr * dxr + dyl * dyl <= 19 * 19) g.btn_rocket = true;
        }
        if (in->pressed & TAT_BTN_B) g.btn_boost = true;   // PWR: boost, on its fresh press
    }

    switch (g.screen) {
    case SC_HELP: update_help(); break;
    case SC_TRACKS: update_tracks(); break;
    case SC_GARAGE: update_garage(); break;
    case SC_CALIBRATE: {
#if RL_AUTOPLAY
        g.neutral = (RcGrav){0, 1000, 0};
        start_race();
        T->log("rl autoplay race seed=%u", g.race.seed);
        break;
#endif
        rc_card_step(&g.card, grav_now(), g.ms, ges->tap);
        if (g.card.phase == RC_CARD_GO) {
            g.neutral = g.card.neutral;
            start_race();
        }
        break;
    }
    case SC_RACE: update_race(dt); break;
    default: update_results(); break;
    }
}

static void rl_draw(void) {
    if (!g.cv) return;

    if (T->menu_is_open()) {
        const tat_menu_row_t rows[] = {
            T->menu_sound_row(),
            {"QUIT RACE", "GO", g.screen == SC_RACE ? T->ui_color(TAT_UI_DANGER) : T->ui_color(TAT_UI_LABEL)},
            {"GARAGE", "OPEN", T->ui_color(TAT_UI_ACCENT)},
            {"HOW TO PLAY", "SHOW", T->ui_color(TAT_UI_ACCENT)},
        };
        T->menu_draw(rows, 4, "PAUSED");
        return;
    }

    draw_page();
    T->canvas_present(g.cv);
}

static void rl_enter(void) { g.dirty = true; }

static void rl_redraw(void) { g.dirty = true; }

static bool rl_keep_awake(void) { return !T->menu_is_open() && g.screen != SC_TRACKS && g.screen != SC_GARAGE; }

static void rl_begin(const tat_api_t *api) {
    T = api;
    memset(&g, 0, sizeof(g));
    g.cv = T->canvas_create(SCALE, 0);
    if (!g.cv) {
        T->log("no memory for the road");
        return;
    }

    // the four countries: the original's own theme colours (games/racing/assets.h)
    static const struct {
        int sky_top, sky_low, grass_a, grass_b, rumble_a, rumble_b, road_a, road_b, lane, hazard, hazard_edge, ice,
            ice_edge;
    } RGB[RL_TRACKS] = {
        {0x2E7FD8, 0x9CD4F0, 0xE2B464, 0xD09A4E, 0xC0482A, 0xF2E2C4, 0x7A6A5E, 0x726256, 0xF6D040, 0x6A4226, 0x3E2414,
         0xBDF0FF, 0x5AA8D0},
        {0x5A2440, 0xFFA040, 0x5A2E1E, 0x4A2418, 0xFF8A1E, 0x1A1418, 0x3E3A3E, 0x383438, 0xF0C040, 0x0C0A10, 0x7A5AB0,
         0xBDF0FF, 0x5AA8D0},
        {0x4A8ADA, 0xD8ECFF, 0xF4F8FF, 0xD6E4F4, 0xD82828, 0xFFFFFF, 0x363A48, 0x313542, 0xF4F8FF, 0x8A8C96, 0x5A5E6A,
         0xBDF4FF, 0x4AA6D2},
        {0x0C0828, 0x4A2482, 0x343E5E, 0x2C3552, 0xFF3CAA, 0x30E0F0, 0x1E1A3E, 0x1A1636, 0xC8F0FF, 0x1A6A76, 0x5AE0E8,
         0xBDF0FF, 0x5AA8D0},
    };
    for (int i = 0; i < RL_TRACKS; i++) {
        uint8_t *dst = (uint8_t *)&TH[i];
        const int *src = (const int *)&RGB[i];
        for (unsigned k = 0; k < sizeof(RlTheme); k++) {
            dst[k] = col((uint32_t)src[k]);
            THRGB[i][k] = (uint32_t)src[k];
        }
        for (int b = 0; b < 6; b++) {   // the sky's six bands, the two colours mixed
            const uint32_t a = THRGB[i][0], z = THRGB[i][1];
            SKYBAND[i][b] = col((uint32_t)(((a >> 16 & 255) * (5 - b) + (z >> 16 & 255) * b) / 5) << 16 |
                                (uint32_t)(((a >> 8 & 255) * (5 - b) + (z >> 8 & 255) * b) / 5) << 8 |
                                (uint32_t)(((a & 255) * (5 - b) + (z & 255) * b) / 5));
        }
    }

    // Rally's own interface colours (the original's render.cpp)
    C_INK = col(0x141623);
    C_PLATE = col(0x1F2438);
    C_PLATE_HI = col(0x343C5C);
    C_RIM = col(0x07080C);
    C_CREAM = col(0xFFF6E4);
    C_DIM = col(0x8A8FA3);
    C_ORANGE = col(0xFF8A1E);
    C_CYAN = col(0x45E3FF);
    C_GOLD = col(0xFFD23A);
    C_GREEN = col(0x7BE07B);
    C_HELD = col(0xFF5A36);
    C_RING = col(0xDCE2EC);
    C_STEEL = col(0xB4BCC6);
    C_STEEL_DARK = col(0x5C6470);

    // the original's own pictures, one sheet a kind (tools/mksheets.py builds them from the art)
    static const struct { const char *name; int fw, fh; tat_sheet_t **out; } sheets[] = {
        {"cars.png", 34, 28, &g.sh_cars},     {"obstacles.png", 30, 24, &g.sh_obst}, {"props.png", 32, 64, &g.sh_prop},
        {"pickups.png", 16, 20, &g.sh_pick},  {"fx.png", 18, 14, &g.sh_fx},          {"clouds.png", 150, 22, &g.sh_clouds},
        {"sky.png", 320, 99, &g.sh_sky},
    };
    for (unsigned i = 0; i < sizeof sheets / sizeof sheets[0]; i++) {
        size_t len = 0;
        const void *png = T->asset(sheets[i].name, &len);
        *sheets[i].out = png ? T->sheet_load(g.cv, png, len, sheets[i].fw, sheets[i].fh) : NULL;
        if (!*sheets[i].out) T->log("sheet %s did not load", sheets[i].name);
    }
    build_slots();
    build_arc();

    for (int i = 0; i < RL_TRACKS; i++) {
        char key[8];
        snprintf(key, sizeof(key), "lvl%d", i);
        T->save_get(key, &g.save_level[i], 0);   // no limit: the ladder runs negative too
        snprintf(key, sizeof(key), "br%d", i);
        T->save_get(key, &g.save_br[i], 0);
        snprintf(key, sizeof(key), "bl%d", i);
        T->save_get(key, &g.save_bl[i], 0);
    }
    T->save_get("help1", &g.help_seen, 0);
    T->save_get("st", &g.stars, 0);      // stars can only grow
    T->save_get("fin", &g.finishes, 256);
    T->save_get("tr", &g.tiers, 1 << (2 * RL_PARTS));   // five parts, two bits each
    T->save_get("lk", &g.looks, 1 << 12);
    T->save_get("pe", &g.paint, RL_PAINTS);
    T->save_get("se", &g.stripe, RL_STRIPES);
    T->save_get("mod", &g.mode, G_MODES);
    g.seed = (uint32_t)(T->now_us() / 1000);
    g.track = 0;
    memset(&g.race, 0, sizeof(g.race));
    g.race.track = &RL_TRACK[0];
    T->log("rally ready, best %d %d %d %d", g.save_br[0], g.save_br[1], g.save_br[2], g.save_br[3]);
#if RL_AUTOPLAY
    g.neutral = (RcGrav){0, 1000, 0};
    start_race();
    T->log("rl autoplay race seed=%u", g.race.seed);
#else
    const bool fresh = !(g.save_br[0] || g.save_br[1] || g.save_br[2] || g.save_br[3]);
    if (fresh && !g.help_seen) help_open(SC_CALIBRATE);
    else go(fresh ? SC_CALIBRATE : SC_TRACKS);
#endif
}

static void rl_unload(void) {
    if (g.cv) T->canvas_destroy(g.cv);
    g.cv = NULL;
}

const tat_game_t tat_game = {
    .magic = TAT_GAME_MAGIC,
    .api_major = TAT_API_MAJOR,
    .api_minor = TAT_API_MINOR,
    .id = "rally",
    .name = "RALLY",
    .accent_r = 69,
    .accent_g = 227,
    .accent_b = 255,
    .assets = tat_assets,
    .asset_count = 7,
    .begin = rl_begin,
    .enter = rl_enter,
    .update = rl_update,
    .draw = rl_draw,
    .leave = NULL,
    .unload = rl_unload,
    .redraw = rl_redraw,
    .keep_awake = rl_keep_awake,
    .state_save = NULL,
    .state_load = NULL,
};
