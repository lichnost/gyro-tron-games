#include "rules.h"

#include <math.h>
#include <string.h>

static float rnd(TgRound *r) {
    r->rng = r->rng * 1664525u + 1013904223u;
    return (float)(r->rng >> 8) * (1.0f / 16777216.0f);
}

static int cell_of(float x, float y) {
    const int cx = (int)floorf(x / TG_CELL), cy = (int)floorf(y / TG_CELL);
    return cx < 0 || cy < 0 || cx >= TG_GRID || cy >= TG_GRID ? -1 : cy * TG_GRID + cx;
}

static uint16_t tick(const TgRound *r) { return (uint16_t)(r->ms / 10); }

static void push(TgRound *r, int i, bool pen) {
    r->ink[i][r->inked[i]++ % TG_INK_RING] = (TgInk){r->p[i].x, r->p[i].y, pen};
}

static void effect(TgRound *r, int kind, int who) {
    r->fx[r->fxCount++ % TG_FX_RING] =
        (TgFx){(uint8_t)kind, (uint8_t)who, (int16_t)lroundf(r->p[who].x), (int16_t)lroundf(r->p[who].y), r->ms};
}

static void hop(TgRound *r, int i) {
    TgPlayer *p = &r->p[i];
    if (!p->alive || p->hopped || p->airMs) return;
    p->hopped = true;
    p->airMs = TG_HOP_MS;
    effect(r, TG_FX_HOP, i);
}

// The bot: the steer of seven whose path runs longest before anything stops it, a little noise, and a hop
// when every way is short.
static void think(TgRound *r, int i) {
    TgPlayer *p = &r->p[i];
    static const float WAYS[7] = {-1, -0.6f, -0.25f, 0, 0.25f, 0.6f, 1};
    float best = -1, pick = 0;
    for (int w = 0; w < 7; w++) {
        const float s = WAYS[w];
        float x = p->x, y = p->y, a = p->a, d = 0;
        for (; d < TG_BOT_LOOK; d += TG_BOT_STEP) {
            a += s * r->turn * TG_BOT_STEP / r->speed;
            x += cosf(a) * TG_BOT_STEP;
            y += sinf(a) * TG_BOT_STEP;
            if (tg_blocked(r, x, y, i)) break;
        }
        const float score = d + (s == p->way ? 6 : 0) + rnd(r) * 8;
        if (score > best) {
            best = score;
            pick = s;
        }
    }
    p->way = pick;
    p->steer = pick * p->skill + (rnd(r) - 0.5f) * 0.3f * (1 - p->skill);
    if (best < 14 && !p->hopped && rnd(r) < 0.6f) hop(r, i);
}

static void ink(TgRound *r, int i, int c, bool pen) {
    TgPlayer *p = &r->p[i];
    if (pen && p->cell >= 0 && c != p->cell) {   // a diagonal step also takes a corner cell: no squeezing
        const int ox = p->cell % TG_GRID, oy = p->cell / TG_GRID, nx = c % TG_GRID, ny = c / TG_GRID;
        const int s = oy * TG_GRID + nx;
        if (ox != nx && oy != ny && r->own[s] < 0) {
            r->own[s] = (int8_t)i;
            r->at[s] = tick(r);
        }
    }
    p->cell = c;
    if (pen) {
        r->own[c] = (int8_t)i;
        r->at[c] = tick(r);
    }
}

// The holes in a trail: a gap of the round's gapMs now and then, at a random spacing.
static void gap_step(TgRound *r, TgPlayer *p) {
    if (p->gapMs) {
        p->gapMs = p->gapMs > TG_STEP_MS ? p->gapMs - TG_STEP_MS : 0;
        if (!p->gapMs) p->nextGapMs = TG_GAP_EVERY_MS + (uint32_t)(rnd(r) * TG_GAP_SPREAD_MS);
    } else if (p->nextGapMs > TG_STEP_MS)
        p->nextGapMs -= TG_STEP_MS;
    else
        p->gapMs = r->gapMs;
}

static void add_hole(TgRound *r, TgSeg h) { r->hole[r->trailHoles++ % TG_HOLES] = h; }

// A hole that opens or closes in a hop takes the hop's end for its own, rare enough for the counts.
static void holes(TgRound *r, TgPlayer *p, bool was, float x0, float y0) {
    if (!was && p->gapMs) {
        p->gx = x0;
        p->gy = y0;
    } else if (was && !p->gapMs) {
        TgSeg h = {p->gx, p->gy, p->x, p->y};
        add_hole(r, h);
    }
}

static void move(TgRound *r, int i, float steer, bool tapped) {
    TgPlayer *p = &r->p[i];
    if (tapped) hop(r, i);
    p->steer = steer;
    const float x0 = p->x, y0 = p->y;
    float s = steer;
    if (s < -1) s = -1;
    if (s > 1) s = 1;
    p->a += s * r->turn * TG_DT;
    p->x += cosf(p->a) * r->speed * TG_DT;
    p->y += sinf(p->a) * r->speed * TG_DT;
    const bool landed = p->airMs && p->airMs <= TG_STEP_MS;   // a hop ends on this step: where it lands counts
    if (p->airMs) p->airMs = p->airMs > TG_STEP_MS ? p->airMs - TG_STEP_MS : 0;
    const bool gap = p->gapMs != 0;
    gap_step(r, p);
    const int c = cell_of(p->x, p->y);
    const float dx = p->x - TG_CX, dy = p->y - TG_CY, w = tg_wall(r) - TG_TRAIL_HALF;
    const bool out = c < 0 || dx * dx + dy * dy > w * w;
    if (out || ((c != p->cell || landed) && !p->airMs && tg_blocked(r, p->x, p->y, i))) {
        p->alive = false;
        p->outMs = r->ms;
        p->end = out ? TG_END_WALL : r->own[c] == i ? TG_END_OWN : TG_END_OTHER;
        effect(r, TG_FX_CRASH, i);
        return;
    }
    holes(r, p, gap, x0, y0);
    const bool pen = !p->airMs && !p->gapMs;
    ink(r, i, c, pen);
    push(r, i, pen);
}

static void decide(TgRound *r) {   // over: the last one left takes the round
    r->winner = -1;
    for (int i = 0; i < TG_MAX_PLAYERS; i++)
        if (r->p[i].alive) r->winner = i;
}

float tg_wall(const TgRound *r) {
    if (r->ms <= TG_WALL_AT_MS) return TG_ARENA_R;
    if (r->ms >= TG_WALL_END_MS) return TG_WALL_MIN;
    return TG_ARENA_R - (TG_ARENA_R - TG_WALL_MIN) * (float)(r->ms - TG_WALL_AT_MS) / (TG_WALL_END_MS - TG_WALL_AT_MS);
}

bool tg_blocked(const TgRound *r, float x, float y, int who) {
    const float dx = x - TG_CX, dy = y - TG_CY, w = tg_wall(r) - TG_TRAIL_HALF;
    if (dx * dx + dy * dy > w * w) return true;
    const int c = cell_of(x, y);
    if (c < 0) return true;
    const int o = r->own[c];
    return o >= 0 && (o != who || (uint32_t)(tick(r) - r->at[c]) * 10 > TG_SELF_GRACE_MS);
}

int tg_alive(const TgRound *r) {
    int n = 0;
    for (int i = 0; i < TG_MAX_PLAYERS; i++) n += r->p[i].alive;
    return n;
}

void tg_start(TgRound *r, uint32_t seed, const bool *human) {
    memset(r, 0, sizeof(*r));
    memset(r->own, -1, (size_t)(TG_GRID * TG_GRID));
    r->rng = seed ? seed : 1;
    r->winner = -1;
    r->speed = TG_SPEED;
    r->turn = TG_TURN;
    r->gapMs = (uint32_t)(TG_HOLE_PX * 1000 / TG_SPEED / TG_STEP_MS + 0.5f) * TG_STEP_MS;
    // On the diagonals, so no start sits under the score row; who starts where is the seed's.
    const float PI = 3.14159265f;
    const float a0 = PI / 4 + (float)(int)(rnd(r) * 4) * PI / 2;
    for (int i = 0; i < TG_MAX_PLAYERS; i++) {
        TgPlayer *p = &r->p[i];
        const float a = a0 + i * PI / 2;
        p->x = TG_CX + cosf(a) * TG_SPAWN_R;
        p->y = TG_CY + sinf(a) * TG_SPAWN_R;
        p->a = a + PI * 0.62f + (rnd(r) - 0.5f) * 0.4f;   // mostly along the circle, a little inward
        p->alive = true;
        p->bot = !human[i];
        p->cell = -1;
        p->way = 0;
        p->skill = TG_BOT_SKILL_MIN + rnd(r) * (1 - TG_BOT_SKILL_MIN);
        p->nextGapMs = TG_GAP_EVERY_MS / 2 + (uint32_t)(rnd(r) * TG_GAP_SPREAD_MS);
        ink(r, i, cell_of(p->x, p->y), true);
        push(r, i, true);
    }
}

void tg_step(TgRound *r, const float *steer, const bool *hop_tap) {
    if (tg_over(r)) return;
    r->ms += TG_STEP_MS;
    for (int i = 0; i < TG_MAX_PLAYERS; i++) {
        TgPlayer *p = &r->p[i];
        if (!p->alive) continue;
        if (p->bot) {
            p->thinkMs = p->thinkMs > TG_STEP_MS ? p->thinkMs - TG_STEP_MS : 0;
            if (!p->thinkMs) {
                p->thinkMs = TG_BOT_THINK_MS;
                think(r, i);
            }
            move(r, i, p->steer, false);
        } else
            move(r, i, steer ? steer[i] : 0, hop_tap && hop_tap[i]);
    }
    if (tg_over(r)) decide(r);
}

int tg_points(const TgRound *r, int i) {
    int n = 0;
    for (int j = 0; j < TG_MAX_PLAYERS; j++)
        if (j != i && !r->p[j].alive && (r->p[i].alive || r->p[j].outMs < r->p[i].outMs)) n++;
    return n;
}

int tg_leader(const uint8_t *score) {
    int best = 0, ties = 0;
    for (int i = 1; i < TG_MAX_PLAYERS; i++) {
        if (score[i] > score[best]) {
            best = i;
            ties = 0;
        } else if (score[i] == score[best])
            ties++;
    }
    return ties ? -1 : best;
}
