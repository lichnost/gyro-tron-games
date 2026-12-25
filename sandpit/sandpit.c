// SANDPIT - a jar of sand and water on a round screen. Tip the watch, and whatever is
// in the jar obeys the pull; touch the glass to pour more; click PWR to shake it up.
//
//   touch the glass   pour the chosen thing (erase removes)
//   tool row          SAND / WATER / STONE / ERASE
//   PWR click         shake the jar
//   swipe left        pause menu (sound, restart, how to play)
//
// Every launch opens on a one-page how-to card over the living jar; a tap dismisses
// it and the toy begins. It returns from the pause menu's HOW TO PLAY row.
//
// The physics is a cellular toy: a grid of cells, at most one grain per cell, whole-cell
// moves at a fixed step. Its rules, in the order they matter:
//
//   - gravity is the in-plane pull; lying flat is a dead zone, a jolt is a shake;
//   - nothing moves uphill: a blocked grain slides along a screen axis only when that
//     axis carries enough of the pull, and keeps only part of its speed - no bouncing;
//   - sand holds a heap (a resting grain rolls off with a small chance, the angle of
//     repose) and sinks through water; water levels, walking along the true level line;
//   - a grain whose eight neighbours are all taken is asleep, and a write beside it
//     wakes it: a settled jar costs nothing, and only its surface ever moves;
//   - grains are processed downhill-first (buckets along the pull), so the ones above
//     fall into the room the ones below leave.
//
// Nothing is saved: closing the toy empties the jar. Written against tat_api.h alone;
// built as a package with tools/mktat.py.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "tat/tat_api.h"

#include "tune.h"

static const tat_api_t *T;

// The grid. The canvas runs at its minimum scale of 2 (233 canvas px); a cell is two
// canvas px, four on the glass, and the jar is the biggest circle of cells that stays
// inside the screen's own, with a rim left over.
#define G 116
#define CELL 2                       // canvas px per cell (4 screen px)
#define SCALE 2
#define CW (TAT_SCREEN / SCALE)      // the canvas across, 233
#define CX 57.5f                     // the glass centre, in cell coordinates
#define R_GLASS2 (55.5f * 55.5f)     // inside this: glass
#define R_RIM2 (54.0f * 54.0f)       // between this and R_GLASS2: the rim

enum { MAT_NONE = 0, MAT_SAND = 1, MAT_WATER = 2, MAT_STONE = 3 };
enum { MODE_SAND, MODE_WATER, MODE_STONE, MODE_ERASE, MODE_COUNT };
static const char *const MODE_NAME[MODE_COUNT] = {"sand", "water", "stone", "erase"};

// occ holds, per cell: 0 empty, -1 wall (off the glass), or grain index + 1.
#define EMPTY 0
#define WALL (-1)

typedef struct {
    int16_t x, y;      // cell
    float vx, vy;      // cells per step
    float ex, ey;      // whole-cell residuals: how speed becomes whole-cell moves
    int8_t sux, suy;   // the pull's direction (x100) under which this grain last slept
    int8_t hist[4][2]; // the cells of its last rest moves: a surface grain must not
    uint8_t hist_at;   // shuttle between two potholes forever
    uint8_t mat;       // MAT_NONE once the grain is gone (its slot is on the free list)
    bool awake;
    int16_t order;     // the height bucket's link, while a step is running
} grain_t;

// The height buckets: awake grains sorted downhill-first, by their projection on the
// pull in quarter cells.
#define KEYS (4 * G + 16)

// The tools row: the console's own button row geometry, four chips across it. The
// bottom chord at the row's lower edge is ±141 px, so the row spans x 91..375 - the
// same floor the console's shipped screens stand on.
#define CHIP_W 66
#define CHIP_H 54
#define CHIP_Y 364
#define CHIP_X0 92
#define CHIP_STEP (CHIP_W + 6)

static struct {
    tat_canvas_t *cv;
    int16_t *occ;          // G*G
    grain_t *gr;           // cap_gr slots; the gone ones live on the free list
    int16_t *free_slots;
    int cap_gr, n_gr, n_free;

    int16_t bucket[KEYS];  // per key: the head grain index + 1, chained by order

    uint8_t c_bg, c_glass, c_rim, c_shine, c_text, c_panel, c_accent;
    uint8_t c_mat[MAT_STONE + 1][2];   // [material][texture], two shades each

    int mode;
    bool welcome;          // the how-to card is up (every launch; nothing is saved)
    float pull_x, pull_y;  // the pull this step, in g, glass plane, already clamped
    bool dirty;            // the picture is behind the jar
    bool ui_dirty;         // the tools row is behind the mode
    float slow_t;          // while > 0, one step a frame
    float step_acc;
    float shake_cd;        // while > 0, a shake is not detected again
    float prev_ax, prev_ay, prev_az;
} s;

// ---------------------------------------------------------------- small helpers

static inline int idx(int x, int y) { return y * G + x; }

static inline int isign(float v) { return v >= 0 ? 1 : -1; }

static inline bool in_grid(int x, int y) { return x >= 0 && y >= 0 && x < G && y < G; }

static inline bool open_cell(int x, int y) { return in_grid(x, y) && s.occ[idx(x, y)] == EMPTY; }

static inline grain_t *grain_at(int x, int y)
{
    if (!in_grid(x, y)) return NULL;   // every caller may ask off the grid
    const int o = s.occ[idx(x, y)];
    return o > 0 ? &s.gr[o - 1] : NULL;
}

// A write beside a sleeping grain is what wakes it: an undermined column must fall.
static void wake_around(int x, int y)
{
    static const int8_t OFF[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0},
                                     {1, 0},   {-1, 1}, {0, 1},  {1, 1}};
    for (int i = 0; i < 8; i++) {
        const int nx = x + OFF[i][0], ny = y + OFF[i][1];
        if (!in_grid(nx, ny)) continue;
        grain_t *g = grain_at(nx, ny);
        if (g && g->mat != MAT_NONE && g->mat != MAT_STONE) g->awake = true;
    }
}

static void wake_all(void)
{
    for (int i = 0; i < s.n_gr; i++) {
        grain_t *g = &s.gr[i];
        if (g->mat != MAT_NONE && g->mat != MAT_STONE) g->awake = true;
    }
}

static void kick(float power)
{
    wake_all();
    for (int i = 0; i < s.n_gr; i++) {
        grain_t *g = &s.gr[i];
        if (g->mat == MAT_NONE || g->mat == MAT_STONE) continue;
        g->vx += ((int)(T->random() % 512) - 256) / 256.0f * power;
        g->vy += ((int)(T->random() % 512) - 256) / 256.0f * power;
    }
    if (power <= 0.0f) return;
    const tat_tone_t rumble = {.f0 = 65, .f1 = 45, .ms = 200, .wave = TAT_SQUARE, .volume = 0.4f,
                               .delay_ms = 0};
    T->tone(&rumble);
    s.dirty = true;
}

// ---------------------------------------------------------------- the grains

static int spawn(int x, int y, int mat)
{
    if (!open_cell(x, y)) return -1;
    int i;
    if (s.n_free > 0) {
        i = s.free_slots[--s.n_free];
    } else {
        if (s.n_gr >= s.cap_gr) return -1;
        i = s.n_gr++;
    }
    grain_t *g = &s.gr[i];
    g->x = (int16_t)x;
    g->y = (int16_t)y;
    g->vx = g->vy = g->ex = g->ey = 0;
    g->sux = (int8_t)(s.pull_x * 100);
    g->suy = (int8_t)(s.pull_y * 100);
    g->mat = (uint8_t)mat;
    g->awake = mat != MAT_STONE;   // stone is placed where it stands, forever
    s.occ[idx(x, y)] = (int16_t)(i + 1);
    wake_around(x, y);
    s.dirty = true;
    return i;
}

static void despawn(int i)
{
    grain_t *g = &s.gr[i];
    s.occ[idx(g->x, g->y)] = EMPTY;
    wake_around(g->x, g->y);
    g->mat = MAT_NONE;
    s.free_slots[s.n_free++] = (int16_t)i;
    s.dirty = true;
}

static void move_grain(grain_t *g, int nx, int ny)
{
    s.occ[idx(g->x, g->y)] = EMPTY;
    wake_around(g->x, g->y);
    g->x = (int16_t)nx;
    g->y = (int16_t)ny;
    s.occ[idx(nx, ny)] = (int16_t)(g - s.gr + 1);
    wake_around(nx, ny);
    s.dirty = true;
}

// Water in the way gives room to what falls into it: sand sinks, the water takes the
// sand's old cell, and nothing is created or lost.
static bool sink_through_water(grain_t *g, int nx, int ny)
{
    if (!in_grid(nx, ny) || g->mat != MAT_SAND) return false;   // a blocked step can leave the grid
    grain_t *w = grain_at(nx, ny);
    if (!w || w->mat != MAT_WATER) return false;
    if ((T->random() & 0xFF) >= (int)(SAND_SINK * 256)) return false;
    const int ox = g->x, oy = g->y;
    s.occ[idx(ox, oy)] = (int16_t)((w - s.gr) + 1);
    s.occ[idx(nx, ny)] = (int16_t)((g - s.gr) + 1);
    w->x = (int16_t)ox;
    w->y = (int16_t)oy;
    g->x = (int16_t)nx;
    g->y = (int16_t)ny;
    wake_around(ox, oy);
    wake_around(nx, ny);
    s.dirty = true;
    return true;
}

// A resting grain's sideways move: refused if the cell is one the grain has just
// been in - a surface may offer two equally good spots, and taking turns between
// them is a perpetual-motion toy, not water. Genuine spreading always lands somewhere
// new and passes.
static bool rest_move(grain_t *g, int nx, int ny)
{
    for (int i = 0; i < 4; i++)
        if (g->hist[i][0] == nx && g->hist[i][1] == ny) return false;
    move_grain(g, nx, ny);
    g->hist_at = (g->hist_at + 1) & 3;
    g->hist[g->hist_at][0] = (int8_t)nx;
    g->hist[g->hist_at][1] = (int8_t)ny;
    return true;
}

// A buried grain cannot move: every neighbour taken. For sand, water does not count
// as taking - it is room the sand may sink into - so a grain inside a pool keeps
// trying instead of sleeping suspended in it. A wall counts as taken: the glass floor
// is what a heap stands on.
static bool buried(const grain_t *g)
{
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy) continue;
            const int nx = g->x + dx, ny = g->y + dy;
            if (!in_grid(nx, ny)) continue;
            const int o = s.occ[idx(nx, ny)];
            if (o == EMPTY) return false;
            if (o > 0 && g->mat == MAT_SAND && s.gr[o - 1].mat == MAT_WATER) return false;
        }
    return true;
}

// What a resting grain's surface behaviour concluded: it rolled, there was nowhere to
// go (it should sleep - a grain in a stable pocket spins awake forever otherwise), or
// the dice said not this step.
enum { ROLLED, BLOCKED, DICE_NO };
static int repose_roll(grain_t *g)
{
    const float pl = sqrtf(s.pull_x * s.pull_x + s.pull_y * s.pull_y);
    if (pl < SAND_FLAT_G) return BLOCKED;
    const float ux = s.pull_x / pl, uy = s.pull_y / pl;
    // Both downhill diagonals, then the more strongly pulled one first.
    int c[2][2];
    if (fabsf(uy) >= fabsf(ux)) {
        c[0][0] = isign(ux);
        c[1][0] = -isign(ux);
        c[0][1] = c[1][1] = isign(uy);
    } else {
        c[0][1] = isign(uy);
        c[1][1] = -isign(uy);
        c[0][0] = c[1][0] = isign(ux);
    }
    if ((T->random() & 0xFF) >= (int)(SAND_REPOSE * 256)) return DICE_NO;
    const float d0 = c[0][0] * ux + c[0][1] * uy;
    const float d1 = c[1][0] * ux + c[1][1] * uy;
    for (int i = d1 > d0 ? 1 : 0; i >= 0; i--) {
        if (open_cell(g->x + c[i][0], g->y + c[i][1])) {
            if (rest_move(g, g->x + c[i][0], g->y + c[i][1])) return ROLLED;
        }
    }
    return BLOCKED;
}

// Water settles into a dip the way sand rolls off a heap: one of the two downhill
// diagonals, the more strongly pulled one first. Monotonically down, so it converges.
static int water_dip(grain_t *g)
{
    const float pl = sqrtf(s.pull_x * s.pull_x + s.pull_y * s.pull_y);
    if (pl < SAND_FLAT_G) return BLOCKED;
    const float ux = s.pull_x / pl, uy = s.pull_y / pl;
    int c[2][2];
    if (fabsf(uy) >= fabsf(ux)) {
        c[0][0] = isign(ux);
        c[1][0] = -isign(ux);
        c[0][1] = c[1][1] = isign(uy);
    } else {
        c[0][1] = isign(uy);
        c[1][1] = -isign(uy);
        c[0][0] = c[1][0] = isign(ux);
    }
    const float d0 = c[0][0] * ux + c[0][1] * uy;
    const float d1 = c[1][0] * ux + c[1][1] * uy;
    for (int i = d1 > d0 ? 1 : 0; i >= 0; i--) {
        if (open_cell(g->x + c[i][0], g->y + c[i][1])) {
            if (rest_move(g, g->x + c[i][0], g->y + c[i][1])) return ROLLED;
        }
    }
    return BLOCKED;
}

// Water levels: walk along the true level line - the direction perpendicular to the
// pull - and take the farthest open cell there, or at once the first one with room to
// fall into. Levelled water finds nothing it has not just left, and stays: the walk
// moves through rest_move, whose short memory is what keeps a surface grain from
// shuttling between two equally good spots forever.
static int level_walk(grain_t *g)
{
    const float pl = sqrtf(s.pull_x * s.pull_x + s.pull_y * s.pull_y);
    if (pl < SAND_FLAT_G) return BLOCKED;
    const float ux = s.pull_x / pl, uy = s.pull_y / pl;
    if ((T->random() & 0xFF) >= (int)(WATER_LEVEL_CHANCE * 256)) return DICE_NO;
    const float px = -uy, py = ux;   // the level line's direction
    for (int side = 0; side < 2; side++) {
        const float sgn = side ? -1.0f : 1.0f;
        int fx = g->x, fy = g->y;
        bool moved_on = false;
        for (int k = 1; k <= WATER_SPREAD; k++) {
            const int nx = g->x + (int)lroundf(px * k * sgn);
            const int ny = g->y + (int)lroundf(py * k * sgn);
            if (!open_cell(nx, ny)) break;   // this side is blocked
            fx = nx;
            fy = ny;
            moved_on = true;
            // Room to fall ends the walk: water takes the hole at once.
            if (open_cell(nx + (int)lroundf(ux), ny + (int)lroundf(uy))) break;
        }
        if (moved_on && rest_move(g, fx, fy)) return ROLLED;
    }
    return BLOCKED;
}

// One blocked sub-move: try to slide along a screen axis that carries enough of the
// pull (nothing moves uphill), keeping part of that axis's speed - the blocked part is
// lost, grains do not bounce. No axis qualifies: the grain stops.
static void slide_or_stop(grain_t *g)
{
    const float pl = sqrtf(s.pull_x * s.pull_x + s.pull_y * s.pull_y);
    const float ux = pl > 0 ? s.pull_x / pl : 0, uy = pl > 0 ? s.pull_y / pl : 0;
    const bool x_ok = fabsf(ux) >= SAND_MINDOT && open_cell(g->x + isign(ux), g->y);
    const bool y_ok = fabsf(uy) >= SAND_MINDOT && open_cell(g->x, g->y + isign(uy));
    if (x_ok && (!y_ok || fabsf(ux) >= fabsf(uy))) {
        move_grain(g, g->x + isign(ux), g->y);
        g->vy = 0;
        g->ey = 0;
        g->vx *= SAND_FRIC;
    } else if (y_ok) {
        move_grain(g, g->x, g->y + isign(uy));
        g->vx = 0;
        g->ex = 0;
        g->vy *= SAND_FRIC;
    } else {
        g->vx = g->vy = g->ex = g->ey = 0;
    }
}

// One physics step: SAND_STEP_MS of toy time for every awake grain. At flat the step
// still runs - speed already earned drains away and grains settle - but nothing new
// accelerates and no roll is worth trying, which is what the dead zone means. A grain
// records the pull it slept under (zero at flat), so the wake scan can tell a real
// turn of the jar from the direction it was shaped for.
static void sleep_grain(grain_t *g, float ux, float uy)
{
    g->awake = false;
    g->vx = g->vy = g->ex = g->ey = 0;
    g->sux = (int8_t)(ux * 100);
    g->suy = (int8_t)(uy * 100);
}

static void physics_step(void)
{
    const float pull = sqrtf(s.pull_x * s.pull_x + s.pull_y * s.pull_y);
    const float ux = pull > 1e-4f ? s.pull_x / pull : 0, uy = pull > 1e-4f ? s.pull_y / pull : 0;

    // Downhill-first order: bucket every awake grain by its projection on the pull,
    // then walk the buckets from the deepest. A grain woken by this step's writes has
    // no bucket - it waits for the next one, which is one step per layer of a collapse.
    memset(s.bucket, 0, sizeof(s.bucket));
    for (int i = 0; i < s.n_gr; i++) {
        grain_t *g = &s.gr[i];
        if (g->mat == MAT_NONE || g->mat == MAT_STONE || !g->awake) continue;
        int key = (int)(((g->x - CX) * ux + (g->y - CX) * uy) * 2) + 2 * G;
        if (key < 0) key = 0;
        if (key >= KEYS) key = KEYS - 1;
        g->order = s.bucket[key];
        s.bucket[key] = (int16_t)(i + 1);
    }

    for (int key = KEYS - 1; key >= 0; key--) {
        while (s.bucket[key]) {
            grain_t *g = &s.gr[s.bucket[key] - 1];
            s.bucket[key] = g->order;

            const float acc = g->mat == MAT_WATER ? WATER_ACC : SAND_ACC;
            const float vmax = g->mat == MAT_WATER ? WATER_VMAX : SAND_VMAX;
            const float drag = g->mat == MAT_WATER ? WATER_DRAG : SAND_DRAG;
            g->vx = (g->vx + ux * acc) * drag;
            g->vy = (g->vy + uy * acc) * drag;
            const float sp = sqrtf(g->vx * g->vx + g->vy * g->vy);
            if (sp > vmax) {
                g->vx *= vmax / sp;
                g->vy *= vmax / sp;
            }

            // Travel: whole-cell moves out of the accumulated speed, each along the
            // residual's dominant axis, so the path rounds to the velocity.
            int cap = (int)ceilf(fmaxf(fabsf(g->vx), fabsf(g->vy))) + 1;
            while (cap-- > 0) {
                g->ex += fabsf(g->vx);
                g->ey += fabsf(g->vy);
                int dx = 0, dy = 0;
                if (g->ex >= g->ey && g->ex >= 1) {
                    dx = isign(g->vx);
                    g->ex -= 1;
                } else if (g->ey >= 1) {
                    dy = isign(g->vy);
                    g->ey -= 1;
                } else {
                    break;
                }
                const int nx = g->x + dx, ny = g->y + dy;
                if (open_cell(nx, ny)) {
                    move_grain(g, nx, ny);
                } else if (sink_through_water(g, nx, ny)) {
                    // swapped through, speed kept
                } else {
                    slide_or_stop(g);
                    break;
                }
            }

            // A grain that cannot go anywhere sleeps. One that rests in the open still
            // owes the toy its surface behaviour: sand rolls off its heap and sinks
            // under the water it stands on, water levels along its line - with a
            // chance, so it reads as stuff, not as a solver. Nowhere to go is sleep
            // too: a grain in a stable pocket must not churn awake forever.
            if (buried(g)) {
                sleep_grain(g, ux, uy);
            } else if (fabsf(g->vx) < 0.05f && fabsf(g->vy) < 0.05f) {
                int went = BLOCKED;
                if (g->mat == MAT_SAND) {
                    // Standing on water is not rest: the sink is tried again every
                    // step until the grain is under.
                    const int bx = g->x + (int)lroundf(ux), by = g->y + (int)lroundf(uy);
                    const grain_t *under = grain_at(bx, by);
                    if (under && under->mat == MAT_WATER) {
                        if ((T->random() & 0xFF) < (int)(SAND_SINK * 256)) sink_through_water(g, bx, by);
                        went = DICE_NO;
                    } else {
                        went = repose_roll(g);
                    }
                } else if (g->mat == MAT_WATER) {
                    // Into a dip first, if there is one; along the level line second.
                    went = water_dip(g);
                    if (went == BLOCKED) went = level_walk(g);
                }
                if (went == BLOCKED) sleep_grain(g, ux, uy);
            }
        }
    }
}

// ---------------------------------------------------------------- the finger

// Where the touch is, in cells; false when there is no touch worth pouring at.
static bool finger_cell(int *fx, int *fy)
{
    const tat_input_t *in = T->input();
    if (!in->touch.down) return false;
    // The tools row is not part of the jar: a finger resting on a chip pours nothing.
    if (in->touch.y >= CHIP_Y && in->touch.y < CHIP_Y + CHIP_H) return false;
    const int x = in->touch.x / (CELL * SCALE), y = in->touch.y / (CELL * SCALE);
    if (!in_grid(x, y)) return false;
    const float d2 = (x - CX) * (x - CX) + (y - CX) * (y - CX);
    if (d2 > R_GLASS2 - 9) return false;   // not against the rim
    *fx = x;
    *fy = y;
    return true;
}

static void finger_step(void)
{
    int fx, fy;
    if (!finger_cell(&fx, &fy)) return;
    if (s.mode == MODE_ERASE) {
        int removed = 0;
        for (int dy = -SAND_FINGER_R; dy <= SAND_FINGER_R && removed < SAND_ERASE_RATE; dy++)
            for (int dx = -SAND_FINGER_R; dx <= SAND_FINGER_R && removed < SAND_ERASE_RATE; dx++) {
                if (dx * dx + dy * dy > SAND_FINGER_R * SAND_FINGER_R) continue;
                if (!in_grid(fx + dx, fy + dy)) continue;   // the disc can reach off the grid
                grain_t *g = grain_at(fx + dx, fy + dy);
                if (g && g->mat != MAT_NONE) {
                    despawn((int)(g - s.gr));
                    removed++;
                }
            }
        return;
    }
    for (int k = 0; k < SAND_POUR_RATE; k++) {
        // A point in the disc, rejected until it is inside it; a full spot pours
        // nowhere, which is what a jar does.
        for (int tries = 0; tries < 4; tries++) {
            const int dx = (int)(T->random() % (2 * SAND_FINGER_R + 1)) - SAND_FINGER_R;
            const int dy = (int)(T->random() % (2 * SAND_FINGER_R + 1)) - SAND_FINGER_R;
            if (dx * dx + dy * dy > SAND_FINGER_R * SAND_FINGER_R) continue;
            const int mat = s.mode == MODE_SAND ? MAT_SAND
                          : s.mode == MODE_WATER ? MAT_WATER : MAT_STONE;
            if (spawn(fx + dx, fy + dy, mat) >= 0) break;
        }
    }
}

// ---------------------------------------------------------------- the shake

// The reading leaving 1 g, or jumping between frames, is a shake - a kick to every
// grain. Flipping the watch fast reads as a jolt too, and honestly so: a flipped jar
// sloshes.
static void shake_detect(float dt)
{
    s.shake_cd -= dt;
    const tat_input_t *in = T->input();
    const float mag = sqrtf(in->tilt.ax * in->tilt.ax + in->tilt.ay * in->tilt.ay +
                            in->tilt.az * in->tilt.az);
    const float jolt = fabsf(in->tilt.ax - s.prev_ax) + fabsf(in->tilt.ay - s.prev_ay) +
                       fabsf(in->tilt.az - s.prev_az);
    s.prev_ax = in->tilt.ax;
    s.prev_ay = in->tilt.ay;
    s.prev_az = in->tilt.az;
    if (s.shake_cd > 0) return;
    if (fabsf(mag - 1.0f) < SAND_SHAKE_OFF_G && jolt < SAND_SHAKE_JOLT_G) return;
    s.shake_cd = SAND_SHAKE_COOLDOWN_S;
    kick(SAND_SHAKE_KICK);
}

// The welcome card, over the living jar (the opening stream keeps falling behind it,
// and the tool chips stay visible below the panel it ends above). One page, one tap:
// the toy saves nothing, so it greets every launch.
static void draw_welcome(void)
{
    T->canvas_fill_rect(s.cv, 40, 60, CW - 80, 112, s.c_panel);
    T->canvas_rect(s.cv, 40, 60, CW - 80, 112, s.c_accent);
    T->canvas_text_centered(s.cv, CW / 2, 70, "SANDPIT", s.c_accent, 2, true);
    T->canvas_text_centered(s.cv, CW / 2, 92, "TIP THE WATCH -", s.c_text, 1, true);
    T->canvas_text_centered(s.cv, CW / 2, 104, "THE PILE OBEYS", s.c_text, 1, true);
    T->canvas_text_centered(s.cv, CW / 2, 118, "TOUCH POURS THE TOOL", s.c_text, 1, true);
    T->canvas_text_centered(s.cv, CW / 2, 130, "PWR OR A JOLT STIRS", s.c_text, 1, true);
    T->canvas_text_centered(s.cv, CW / 2, 150, "TAP TO PLAY", s.c_accent, 1, true);
}

// ---------------------------------------------------------------- the picture

// The glass: every cell at once. The rim and its shine are cells too - the round edge
// is built from the same grid the sand lives on.
static void draw(void)
{
    T->canvas_clear(s.cv, s.c_bg);
    uint8_t *px = T->canvas_pixels(s.cv);
    const int w = T->canvas_width(s.cv);
    for (int j = 0; j < G; j++) {
        for (int i = 0; i < G; i++) {
            const float dx = i - CX, dy = j - CX;
            const float d2 = dx * dx + dy * dy;
            if (d2 > R_GLASS2) continue;
            uint8_t col;
            if (d2 > R_RIM2) {
                col = (dx < -14 && dy < -14) ? s.c_shine : s.c_rim;
            } else {
                const int o = s.occ[idx(i, j)];
                col = o > 0 ? s.c_mat[s.gr[o - 1].mat][(i + j) & 1] : s.c_glass;
            }
            const int bx = i * CELL, by = j * CELL;
            for (int r = 0; r < CELL; r++) {
                uint8_t *row = px + (size_t)(by + r) * w + bx;
                row[0] = row[1] = col;
            }
        }
    }

    // The tools row, drawn over whatever is behind it: the jar reaches the bottom of
    // the screen, and the chips sit on its glass. (Chip geometry is screen px; the
    // canvas is at half scale, and every chip edge is even, so the divide is exact.)
    for (int i = 0; i < MODE_COUNT; i++) {
        const int x = (CHIP_X0 + i * CHIP_STEP) / SCALE;
        const uint8_t fill = i == s.mode ? s.c_accent : s.c_panel;
        const uint8_t label = i == s.mode ? s.c_bg : s.c_text;
        T->canvas_fill_rect(s.cv, x, CHIP_Y / SCALE, CHIP_W / SCALE, CHIP_H / SCALE, fill);
        T->canvas_text_centered(s.cv, x + CHIP_W / (2 * SCALE), (CHIP_Y + CHIP_H / 2 - 5) / SCALE,
                                MODE_NAME[i], label, 1, false);
    }

    if (s.welcome) draw_welcome();

    T->canvas_present(s.cv);
    s.dirty = false;
    s.ui_dirty = false;
}

// ---------------------------------------------------------------- the game

static void reset_walls(void)
{
    memset(s.occ, 0, (size_t)G * G * sizeof(*s.occ));
    s.n_gr = s.n_free = 0;
    for (int j = 0; j < G; j++)
        for (int i = 0; i < G; i++) {
            const float dx = i - CX, dy = j - CX;
            if (dx * dx + dy * dy > R_GLASS2) s.occ[idx(i, j)] = WALL;
        }
    s.dirty = true;
    s.ui_dirty = true;
}

// Pour into the jar's upper half: rejection-sampled over the region, so the stream
// fills the circle the glass actually has up there. `half` narrows the stream (0 =
// the whole jar).
static void pour_from_top(int n, int mat, int half)
{
    if (half <= 0 || half >= G / 2) half = G / 2 - 1;
    int done = 0;
    for (int k = 0; k < n * 24 && done < n; k++) {
        const int x = G / 2 + (int)(T->random() % (2 * half + 1)) - half;
        const int y = 2 + (int)(T->random() % (G / 2 - 2));
        if (spawn(x, y, mat) >= 0) done++;
    }
}

// The jar opens with sand already falling in, so the first second is the toy.
static void new_game(void)
{
    reset_walls();
    pour_from_top(SAND_START_POUR, MAT_SAND, 0);
}

static void sp_begin(const tat_api_t *api)
{
    T = api;
    memset(&s, 0, sizeof(s));
    s.cv = T->canvas_create(SCALE, 0);
    s.cap_gr = 9800;   // the glass holds about 9.7k cells
    s.occ = T->alloc((size_t)G * G * sizeof(*s.occ));
    s.gr = T->alloc((size_t)s.cap_gr * sizeof(*s.gr));
    s.free_slots = T->alloc((size_t)s.cap_gr * sizeof(*s.free_slots));
    if (!s.cv || !s.occ || !s.gr || !s.free_slots) {
        T->log("no memory for the jar");
        return;
    }

    s.c_bg = T->canvas_color(s.cv, T->rgb(6, 7, 12));
    s.c_glass = T->canvas_color(s.cv, T->rgb(13, 15, 24));
    s.c_rim = T->canvas_color(s.cv, T->rgb(58, 66, 96));
    s.c_shine = T->canvas_color(s.cv, T->rgb(96, 110, 150));
    s.c_text = T->canvas_color(s.cv, T->rgb(246, 248, 255));
    s.c_panel = T->canvas_color(s.cv, T->rgb(10, 12, 22));
    s.c_accent = T->canvas_color(s.cv, T->rgb(232, 180, 80));
    // Warm sand, deep water, grey stone; the second shade of each is the texture.
    s.c_mat[MAT_SAND][0] = T->canvas_color(s.cv, T->rgb(226, 176, 82));
    s.c_mat[MAT_SAND][1] = T->canvas_color(s.cv, T->rgb(198, 148, 62));
    s.c_mat[MAT_WATER][0] = T->canvas_color(s.cv, T->rgb(64, 122, 226));
    s.c_mat[MAT_WATER][1] = T->canvas_color(s.cv, T->rgb(48, 96, 196));
    s.c_mat[MAT_STONE][0] = T->canvas_color(s.cv, T->rgb(150, 156, 170));
    s.c_mat[MAT_STONE][1] = T->canvas_color(s.cv, T->rgb(122, 128, 142));

    new_game();
    s.welcome = true;   // every launch opens on the how-to card
}

static void sp_enter(void)
{
    s.dirty = true;
    s.ui_dirty = true;
    T->log("screen=sandpit_%s", s.welcome ? "welcome" : "jar");
}

// The card goes away with the tap that dismisses it; that tap pours nothing.
static void welcome_dismiss(void)
{
    s.welcome = false;
    s.dirty = true;
    T->log("screen=sandpit_jar");
}

static void sp_update(float dt)
{
    if (!s.cv || !s.occ) return;
    if (dt > 0.1f) dt = 0.1f;

    const tat_input_t *in = T->input();
    const tat_gestures_t *ges = T->gestures();

    if (T->menu_is_open()) {
        switch (T->menu_update()) {
        case 0: T->menu_toggle_sound(); break;
        case 1:
            new_game();
            T->menu_close();
            break;
        case 2:
            T->menu_close();
            s.welcome = true;
            s.dirty = true;
            T->log("screen=sandpit_welcome");
            break;
        }
        if (!T->menu_is_open()) s.dirty = true;
        return;
    }
    if (ges->swipe_left) {
        T->menu_open();
        return;
    }

    if (s.welcome) {
        // The jar lives behind the card, but the glass takes no finger and the
        // buttons wait: the first tap is the dismissal, not a pour.
        if (ges->tap) welcome_dismiss();
    } else {
        if (ges->tap) {
            for (int i = 0; i < MODE_COUNT; i++) {
                const int x = CHIP_X0 + i * CHIP_STEP;
                if (ges->x >= x && ges->x < x + CHIP_W && ges->y >= CHIP_Y && ges->y < CHIP_Y + CHIP_H) {
                    if (s.mode != i) {
                        s.mode = i;
                        s.ui_dirty = true;
                        T->log("sandpit_state mode=%s", MODE_NAME[i]);
                        const tat_tone_t blip = {.f0 = 700 + 90 * i, .f1 = 0, .ms = 60,
                                                 .wave = TAT_TRIANGLE, .volume = 0.3f, .delay_ms = 0};
                        T->tone(&blip);
                    }
                    break;
                }
            }
        }
        if (in->clicked & TAT_BTN_B) {   // PWR: the shake, by hand
            s.shake_cd = SAND_SHAKE_COOLDOWN_S;   // one kick, not one per frame
            kick(SAND_SHAKE_KICK);
        }
    }

    // The pull, as the glass plane sees it: clamped, and dead when the watch lies flat.
    float px = in->tilt.ax, py = in->tilt.ay;
    const float pl = sqrtf(px * px + py * py);
    if (pl > SAND_G_CLAMP) {
        px *= SAND_G_CLAMP / pl;
        py *= SAND_G_CLAMP / pl;
    }
    s.pull_x = px;
    s.pull_y = py;

    // A sleeping grain was shaped for the pull it slept under, and a real turn of
    // that pull wakes it, so the heaps answer a tilt. A jar lying flat never wakes
    // for direction, because on a table direction is noise: that is what the dead
    // zone is for - and grains that slept at flat (direction 0,0) wake at the first
    // real pull. The comparison is against each grain's own recorded direction, so a
    // slow turn accumulates instead of chasing itself.
    if (pl >= SAND_FLAT_G) {
        const float ux = px / pl, uy = py / pl;
        const int qx = (int)(ux * 100), qy = (int)(uy * 100);
        for (int i = 0; i < s.n_gr; i++) {
            grain_t *g = &s.gr[i];
            if (g->mat == MAT_NONE || g->mat == MAT_STONE || g->awake) continue;
            // The stored direction is a rounded unit vector; normalise it back, or a
            // diagonal's rounding error reads as a turn and wakes the grain it slept.
            const float gl = sqrtf((float)g->sux * g->sux + (float)g->suy * g->suy);
            const float dot = gl > 0.5f ? (qx * g->sux + qy * g->suy) / (100.0f * gl) : -1.0f;
            if (dot < SAND_WAKE_DOT) g->awake = true;
        }
    }

    shake_detect(dt);

    // The toy's own clock: whole steps at a fixed beat, however the frames arrive. A
    // late frame means the machine cannot keep two steps up, so it slows down honestly
    // for a while instead of falling behind.
    s.step_acc += dt * 1000.0f;
    if (dt * 1000.0f > SAND_LATE_MS) s.slow_t = SAND_SLOW_MS;
    if (s.slow_t > 0) s.slow_t -= dt;
    int steps = 0;
    const int max_steps = s.slow_t > 0 ? 1 : SAND_MAX_STEPS;
    while (s.step_acc >= SAND_STEP_MS && steps < max_steps) {
        s.step_acc -= SAND_STEP_MS;
        physics_step();
        if (!s.welcome) finger_step();   // the card keeps the finger out of the glass
        steps++;
    }
    if (s.step_acc > 4 * SAND_STEP_MS) s.step_acc = 4 * SAND_STEP_MS;   // never a backlog
}

static void sp_draw(void)
{
    if (!s.cv || !s.occ) return;

    if (T->menu_is_open()) {
        const tat_menu_row_t rows[] = {
            T->menu_sound_row(),
            {"RESTART GAME", "CLEAR", T->ui_color(TAT_UI_ACCENT)},
            {"HOW TO PLAY", "SHOW", T->ui_color(TAT_UI_ACCENT)},
        };
        T->menu_draw(rows, 3, "SANDPIT");
        return;
    }

    if (s.ui_dirty) s.dirty = true;
    if (!s.dirty) return;
    draw();
}

static void sp_redraw(void) { s.dirty = true; }

static bool sp_keep_awake(void)
{
    if (!s.occ) return false;
    if (s.welcome) return true;   // reading the card is not idle
    for (int i = 0; i < s.n_gr; i++) {
        const grain_t *g = &s.gr[i];
        if (g->mat != MAT_NONE && g->mat != MAT_STONE && g->awake) return true;
    }
    return T->input()->touch.down;
}

static void sp_unload(void)
{
    if (s.cv) T->canvas_destroy(s.cv);
    if (s.occ) T->free(s.occ);
    if (s.gr) T->free(s.gr);
    if (s.free_slots) T->free(s.free_slots);
    s.cv = NULL;
    s.occ = NULL;
    s.gr = NULL;
    s.free_slots = NULL;
}

// Nothing is saved: the toy is the jar while it is open. state_save returning 0 is the
// API's "nothing to keep", and a snapshot that keeps nothing cannot be corrupted.
static int sp_state_save(void *buf, size_t max) { (void)buf; (void)max; return 0; }

static bool sp_state_load(const void *buf, size_t len) { (void)buf; (void)len; return false; }

// ---------------------------------------------------------------- test hooks
//
// Fixture commands (docs/reference/GAME_API.md, debug hooks): the emulator's
// `dbg "<command>"` script word lands here, and the brief's Test hooks section says
// what each command does. Every command goes through the game's own paths, so what a
// scripted run sees afterwards is a state play could have reached:
//
//   stats            the jar, as key=value: grains, sand, water, stone, awake, mode,
//                    tilt (milli-g, the pull as the physics sees it)
//   check            one grain per cell, every grain inside the glass:
//                    sandpit_check ok cells=<n> | sandpit_check bad <what>
//   pour <mat> <n> [half]   n grains of sand|water|stone fall in from above; a
//                           half-width in cells narrows the stream (default the jar)
//   mode <m>         the tool becomes sand|water|stone|erase
//   settle <steps>   up to n physics steps, or fewer if everything settles first
//   shake            the shake kick, the way a PWR click gives it
//   clear            an empty jar
//   com              each material's centre of mass, cells from the glass centre
//   level            the water surface's worst deviation from level, in cells
void tat_dbg(const char *cmd)
{
    if (!T || !cmd) return;
    char name[16];
    int n, half = 0;
    if (sscanf(cmd, "pour %15s %d %d", name, &n, &half) >= 2) {
        const int mat = !strcmp(name, "sand") ? MAT_SAND
                      : !strcmp(name, "water") ? MAT_WATER
                      : !strcmp(name, "stone") ? MAT_STONE : 0;
        if (!mat || n < 0 || n > 5000) {
            T->log("dbg: unknown material: %s", name);
            return;
        }
        pour_from_top(n, mat, half);
        T->log("sandpit_state poured=%d", n);
    } else if (sscanf(cmd, "settle %d", &n) == 1 && n >= 0 && n <= 100000) {
        for (int k = 0; k < n; k++) {
            physics_step();
            if ((k & 63) == 63) {
                int awake = 0;
                for (int i = 0; i < s.n_gr; i++) {
                    const grain_t *g = &s.gr[i];
                    awake += g->mat != MAT_NONE && g->mat != MAT_STONE && g->awake;
                }
                if (!awake) break;
            }
        }
        T->log("sandpit_state settled");
    } else if (sscanf(cmd, "mode %15s", name) == 1) {
        for (int i = 0; i < MODE_COUNT; i++)
            if (!strcmp(name, MODE_NAME[i])) {
                s.mode = i;
                s.ui_dirty = true;
                T->log("sandpit_state mode=%s", MODE_NAME[s.mode]);
                return;
            }
        T->log("dbg: unknown mode: %s", name);
    } else if (!strcmp(cmd, "stats")) {
        int sand = 0, water = 0, stone = 0, awake = 0;
        for (int i = 0; i < s.n_gr; i++) {
            const grain_t *g = &s.gr[i];
            if (g->mat == MAT_NONE) continue;
            sand += g->mat == MAT_SAND;
            water += g->mat == MAT_WATER;
            stone += g->mat == MAT_STONE;
            awake += g->mat != MAT_STONE && g->awake;
        }
        T->log("sandpit_state grains=%d sand=%d water=%d stone=%d awake=%d mode=%s tilt=%d,%d",
               sand + water + stone, sand, water, stone, awake, MODE_NAME[s.mode],
               (int)(s.pull_x * 1000), (int)(s.pull_y * 1000));
    } else if (!strcmp(cmd, "check")) {
        int cells = 0;
        for (int i = 0; i < s.n_gr; i++) {
            const grain_t *g = &s.gr[i];
            if (g->mat == MAT_NONE) continue;
            if (s.occ[idx(g->x, g->y)] != i + 1) {
                T->log("sandpit_check bad occupancy at %d,%d", g->x, g->y);
                return;
            }
            const float d2 = (g->x - CX) * (g->x - CX) + (g->y - CX) * (g->y - CX);
            if (d2 > R_GLASS2) {
                T->log("sandpit_check bad outside glass at %d,%d", g->x, g->y);
                return;
            }
            cells++;
        }
        T->log("sandpit_check ok cells=%d", cells);
    } else if (!strcmp(cmd, "shake")) {
        s.shake_cd = SAND_SHAKE_COOLDOWN_S;
        kick(SAND_SHAKE_KICK);
        T->log("sandpit_state shaken");
    } else if (!strcmp(cmd, "clear")) {
        reset_walls();
        T->log("sandpit_state cleared");
    } else if (!strcmp(cmd, "com")) {
        float sx = 0, sy = 0, wx = 0, wy = 0;
        int ns = 0, nw = 0;
        for (int i = 0; i < s.n_gr; i++) {
            const grain_t *g = &s.gr[i];
            if (g->mat == MAT_SAND) {
                sx += g->x;
                sy += g->y;
                ns++;
            } else if (g->mat == MAT_WATER) {
                wx += g->x;
                wy += g->y;
                nw++;
            }
        }
        if (ns) {
            sx /= ns;
            sy /= ns;
        }
        if (nw) {
            wx /= nw;
            wy /= nw;
        }
        T->log("sandpit_com sand=%.1f,%.1f,%d water=%.1f,%.1f,%d", sx - CX, sy - CX, ns,
               wx - CX, wy - CX, nw);
    } else if (!strncmp(cmd, "level", 5)) {
        // The worst deviation from level, in cells along the pull, between the highest
        // and the lowest of the material's top-surface grains. Water settles to ~1; a
        // heap of sand holds its own height. Defaults to water.
        name[0] = 0;
        sscanf(cmd, "level %15s", name);
        const int mat = !strcmp(name, "sand") ? MAT_SAND
                      : !strcmp(name, "stone") ? MAT_STONE : MAT_WATER;
        const float pl = sqrtf(s.pull_x * s.pull_x + s.pull_y * s.pull_y);
        if (!mat || pl < SAND_FLAT_G) {
            T->log("sandpit_level flat");
            return;
        }
        const float ux = s.pull_x / pl, uy = s.pull_y / pl;
        float top = 1e9f, bot = -1e9f;
        for (int i = 0; i < s.n_gr; i++) {
            const grain_t *g = &s.gr[i];
            if (g->mat != mat) continue;
            const grain_t *above = grain_at(g->x - (int)lroundf(ux), g->y - (int)lroundf(uy));
            if (above && above->mat == mat) continue;   // under the rest, not surface
            const float h = (g->x - CX) * ux + (g->y - CX) * uy;
            if (h < top) top = h;
            if (h > bot) bot = h;
        }
        if (top > bot)
            T->log("sandpit_level dry");
        else
            T->log("sandpit_level worst=%d", (int)ceilf(bot - top));
    } else if (!strcmp(cmd, "above")) {
        // Sand grains resting above the water's surface: the sink's own claim is that
        // there are none once things have settled.
        const float pl = sqrtf(s.pull_x * s.pull_x + s.pull_y * s.pull_y);
        if (pl < SAND_FLAT_G) {
            T->log("sandpit_above flat");
            return;
        }
        const float ux = s.pull_x / pl, uy = s.pull_y / pl;
        float wtop = 1e9f;
        for (int i = 0; i < s.n_gr; i++) {
            const grain_t *g = &s.gr[i];
            if (g->mat != MAT_WATER) continue;
            const float h = (g->x - CX) * ux + (g->y - CX) * uy;
            if (h < wtop) wtop = h;
        }
        int n = 0;
        for (int i = 0; i < s.n_gr; i++) {
            const grain_t *g = &s.gr[i];
            if (g->mat != MAT_SAND) continue;
            const float h = (g->x - CX) * ux + (g->y - CX) * uy;
            if (h < wtop - 1.0f) n++;
        }
        T->log("sandpit_above n=%d", n);
    } else if (!strncmp(cmd, "peek", 4)) {
        int x = 0, y = 0;
        sscanf(cmd, "peek %d %d", &x, &y);
        char m[26];
        size_t at = 0;
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                const int o = in_grid(x + dx, y + dy) ? s.occ[idx(x + dx, y + dy)] : -2;
                m[at++] = o == EMPTY ? '.' : o == WALL ? '#' : o == -2 ? ' ' :
                          s.gr[o - 1].mat == MAT_SAND ? 's' :
                          s.gr[o - 1].mat == MAT_WATER ? 'w' : 't';
            }
            m[at++] = '/';
        }
        m[at] = 0;
        T->log("sandpit_peek %d,%d %s", x, y, m);
    } else if (!strcmp(cmd, "awake")) {
        int sand = 0, water = 0;
        char at[96] = "";
        size_t used = 0;
        for (int i = 0; i < s.n_gr; i++) {
            const grain_t *g = &s.gr[i];
            if (g->mat == MAT_NONE || !g->awake) continue;
            sand += g->mat == MAT_SAND;
            water += g->mat == MAT_WATER;
            if (used < sizeof(at) - 12)
                used += (size_t)snprintf(at + used, sizeof(at) - used, " %d,%d:%c", g->x, g->y,
                                         g->mat == MAT_SAND ? 's' : g->mat == MAT_WATER ? 'w' : 't');
        }
        T->log("sandpit_awake sand=%d water=%d at%s", sand, water, at);
    } else {
        T->log("dbg: unknown or out of place: %s", cmd);
    }
}

const tat_game_t tat_game = {
    .magic = TAT_GAME_MAGIC,
    .api_major = TAT_API_MAJOR,
    .api_minor = TAT_API_MINOR,
    .id = "sandpit",
    .name = "SANDPIT",
    .accent_r = 232, .accent_g = 180, .accent_b = 80,
    .assets = NULL,
    .asset_count = 0,
    .begin = sp_begin,
    .enter = sp_enter,
    .update = sp_update,
    .draw = sp_draw,
    .leave = NULL,
    .unload = sp_unload,
    .redraw = sp_redraw,
    .keep_awake = sp_keep_awake,
    .state_save = sp_state_save,
    .state_load = sp_state_load,
};
