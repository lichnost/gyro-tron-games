#include "physics.h"

#include <math.h>

#define DT (MK_STEP_MS / 1000.0f)
#define PI 3.14159265f

static float dot(MkVec a, MkVec b) { return a.x * b.x + a.y * b.y; }

static MkVec rotate(MkVec p, float a) {   // clockwise on the screen (+y down) by a radians
    const float c = cosf(a), s = sinf(a);
    MkVec r = {p.x * c - p.y * s, p.x * s + p.y * c};
    return r;
}

static float ease(uint32_t ms, uint16_t periodMs) {
    return periodMs ? (1 - cosf(2 * PI * (float)(ms % periodMs) / periodMs)) / 2 : 0;
}

// Keeps the ball out of a circle moving at velocity u: pushed back to touching, and its speed into the
// circle, relative to the circle's own, reflected. A moving peg hits back with its own velocity: a nudge.
static void bump_off(MkBall *b, MkVec c, float r, MkVec u) {
    MkVec d = {b->p.x - c.x, b->p.y - c.y};
    const float touch = r + MK_BALL_R, d2 = dot(d, d);
    if (d2 >= touch * touch) return;
    const float dist = sqrtf(d2);
    const MkVec n = dist > 0.001f ? (MkVec){d.x / dist, d.y / dist} : (MkVec){0, -1};
    b->p = (MkVec){c.x + n.x * touch, c.y + n.y * touch};
    const float vn = dot((MkVec){b->v.x - u.x, b->v.y - u.y}, n);
    if (vn < 0) b->v = (MkVec){b->v.x - (1 + MK_PEG_BOUNCE) * vn * n.x, b->v.y - (1 + MK_PEG_BOUNCE) * vn * n.y};
}

// A rail is a capsule: the ball bounces off the nearest point of its middle line, RAIL_R + BALL_R away.
static void bump_rail(MkBall *b, const MkRail *r) {
    const MkVec a = {(float)r->x0, (float)r->y0}, ab = {(float)(r->x1 - r->x0), (float)(r->y1 - r->y0)};
    const float len2 = dot(ab, ab), t = len2 > 0 ? dot((MkVec){b->p.x - a.x, b->p.y - a.y}, ab) / len2 : 0;
    const float k = t < 0 ? 0 : t > 1 ? 1 : t;
    const MkVec c = {a.x + ab.x * k, a.y + ab.y * k}, zero = {0, 0};
    bump_off(b, c, MK_RAIL_R, zero);
}

// Where the ball's center may be: the felt (its edge stops at the wall), and the goal's mouth, a channel
// toward the goal as wide as the ball can use between the posts. Outside it, the ball goes back to the
// nearer of the two edges: rolling along the rim it flows into the mouth, with no corner at a post to park
// in and no jump. Worked out in the goal's own frame (its mouth at the top), wherever the goal is now.
static float mouth(const MkLevel *l) { return (float)(l->goalHalf - MK_POST_R - MK_BALL_R); }

static void bounce_off(MkBall *b, MkVec n, float restitution) {   // n: the outward normal of the edge
    const float vn = dot(b->v, n);
    if (vn > 0) b->v = (MkVec){b->v.x - (1 + restitution) * vn * n.x, b->v.y - (1 + restitution) * vn * n.y};
}

static void rim(MkBall *b) {
    const float d = sqrtf(dot(b->p, b->p)), lim = MK_PITCH_R - MK_BALL_R, m = mouth(b->level);
    if (d <= lim || mk_in_gap(b->level, b->p, b->ms)) return;
    const float a = mk_goal_angle(b->level, b->ms);
    const MkVec q = rotate(b->p, -a);   // the goal's frame
    if (q.y < 0 && fabsf(q.x) - m < d - lim) {   // nearer the mouth's side than the felt's edge
        const float side = q.x < 0 ? -1.0f : 1.0f;
        b->p = rotate((MkVec){side * m, q.y}, a);
        bounce_off(b, rotate((MkVec){side, 0}, a), MK_RIM_BOUNCE);
        return;
    }
    const MkVec n = {b->p.x / d, b->p.y / d};
    b->p = (MkVec){n.x * lim, n.y * lim};
    bounce_off(b, n, MK_RIM_BOUNCE);
}

// Felt drag and rolling friction together take this much speed; a ball they would stop, stops (never reverses).
static void roll(MkBall *b) {
    const float s = sqrtf(dot(b->v, b->v)), lose = s * MK_DAMPING * DT + MK_ROLL_DECEL * DT;
    const float keep = s <= lose ? 0 : (s - lose > MK_V_MAX ? MK_V_MAX : s - lose) / s;
    b->v = (MkVec){b->v.x * keep, b->v.y * keep};
}

static void obstacles(MkBall *b) {
    const MkLevel *l = b->level;
    for (int i = 0; i < l->pegCount; i++) {
        const MkVec c = mk_peg_at(l, &l->pegs[i], b->ms), next = mk_peg_at(l, &l->pegs[i], b->ms + MK_STEP_MS);
        MkVec u = {(next.x - c.x) / DT, (next.y - c.y) / DT};
        bump_off(b, c, (float)l->pegs[i].r, u);
    }
    for (int i = 0; i < l->railCount; i++) bump_rail(b, &l->rails[i]);
    const MkVec knob = {0, (float)MK_KNOB_Y}, zero = {0, 0};
    bump_off(b, knob, MK_KNOB_R, zero);
    rim(b);
}

// Stars under the ball are picked up; a slow ball over a hole drops in.
static void pick_up(MkBall *b) {
    const MkLevel *l = b->level;
    for (int i = 0; i < MK_STARS; i++) {
        const float dx = b->p.x - l->stars[i].x, dy = b->p.y - l->stars[i].y, r = MK_STAR_R + MK_BALL_R;
        if (dx * dx + dy * dy < r * r) b->stars |= (uint8_t)(1 << i);
    }
    if (dot(b->v, b->v) >= MK_HOLE_SKIM * MK_HOLE_SKIM) return;
    for (int i = 0; i < l->holeCount; i++) {
        const float dx = b->p.x - l->holes[i].x, dy = b->p.y - l->holes[i].y, r = (float)(l->holes[i].r - MK_HOLE_IN);
        if (dx * dx + dy * dy < r * r) {
            b->sinkMs = MK_STEP_MS;
            b->hole = (MkVec){(float)l->holes[i].x, (float)l->holes[i].y};
            b->v = (MkVec){0, 0};
            return;
        }
    }
}

// In a hole: the ball settles into its middle as it sinks, then comes back at the start, still.
static void sink(MkBall *b) {
    b->sinkMs = (uint16_t)(b->sinkMs + MK_STEP_MS);
    b->p = (MkVec){b->p.x + (b->hole.x - b->p.x) * 0.1f, b->p.y + (b->hole.y - b->p.y) * 0.1f};
    if (b->sinkMs < MK_RESPAWN_MS) return;
    b->sinkMs = 0;
    b->p = (MkVec){(float)b->level->startX, (float)b->level->startY};
}

MkVec mk_tilt_accel(MkTilt t) {
    const float tx = t.x, ty = t.y, m = sqrtf(tx * tx + ty * ty);
    if (m <= MK_DEAD_MG) {
        MkVec z = {0, 0};
        return z;
    }
    const float k = m >= MK_FULL_MG ? 1 : (m - MK_DEAD_MG) / (MK_FULL_MG - MK_DEAD_MG);
    MkVec a = {tx / m * k * MK_ACCEL_FULL, ty / m * k * MK_ACCEL_FULL};
    return a;
}

float mk_goal_angle(const MkLevel *l, uint32_t ms) {
    const MkGoalMove *g = &l->goal;
    float deg = (float)g->a0;
    if (g->mode == MK_SWING) deg = (float)g->a0 + ((float)g->a1 - (float)g->a0) * ease(ms, g->periodMs);
    if (g->mode == MK_SPIN) {   // a1 degrees a second, turning back every periodMs
        const uint32_t P = g->periodMs, t = P ? ms % (2 * P) : ms;
        deg = (float)g->a0 + (float)g->a1 * (float)(P && t > P ? 2 * P - t : t) / 1000;
    }
    return deg * PI / 180;
}

MkVec mk_peg_at(const MkLevel *l, const MkPeg *p, uint32_t ms) {
    const float k = p->kind == MK_STILL ? 0 : ease(ms, p->periodMs);
    const MkVec at = {p->x + (p->bx - p->x) * k, p->y + (p->by - p->y) * k};
    return p->kind == MK_KEEPER ? rotate(at, mk_goal_angle(l, ms)) : at;
}

MkVec mk_post_at(const MkLevel *l, int side, uint32_t ms) {
    const MkVec top = {(float)(side * l->goalHalf),
                       -sqrtf((float)(MK_POST_RING * MK_POST_RING - l->goalHalf * l->goalHalf))};
    return rotate(top, mk_goal_angle(l, ms));
}

MkVec mk_mouth_at(const MkLevel *l, uint32_t ms) { return rotate((MkVec){0, (float)-MK_PITCH_R}, mk_goal_angle(l, ms)); }

bool mk_in_gap(const MkLevel *l, MkVec p, uint32_t ms) {   // its sides included
    const MkVec q = rotate(p, -mk_goal_angle(l, ms));
    return q.y < 0 && fabsf(q.x) <= mouth(l);
}

MkBall mk_start(const MkLevel *l) {
    MkBall b = {l, {(float)l->startX, (float)l->startY}, {0, 0}, false, false, 0, 0, 0, {0, 0}};
    return b;
}

int mk_star_count(uint8_t bits) { return (bits & 1) + (bits >> 1 & 1) + (bits >> 2 & 1); }

void mk_step(MkBall *b, MkVec accel) {
    if (b->goal) return;
    b->started = b->started || accel.x != 0 || accel.y != 0;
    if (b->started) b->ms += MK_STEP_MS;
    if (mk_sinking(b)) {
        sink(b);
        return;
    }
    b->v = (MkVec){b->v.x + accel.x * DT, b->v.y + accel.y * DT};
    roll(b);
    b->p = (MkVec){b->p.x + b->v.x * DT, b->p.y + b->v.y * DT};
    obstacles(b);
    pick_up(b);
    b->goal = !mk_sinking(b) && mk_in_gap(b->level, b->p, b->ms) && dot(b->p, b->p) > (float)(MK_PITCH_R * MK_PITCH_R);
}
