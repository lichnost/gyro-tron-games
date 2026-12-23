#include "match.h"

#include <math.h>
#include <string.h>

#define DT (FC_STEP_MS / 1000.0f)
#define PI 3.14159265f
#define FC_LEAD_S 0.25f       // a pass goes where the receiver will be this much later
#define FC_LANE_T 0.55f       // the covering defender stands this far along the lane from the ball to its target
#define FC_PRESSED_PX 58.0f   // a carrier with an opponent this close ahead passes or bends away
#define FC_PASS_CHANCE 0.06f  // per step, once pressed with an open lane: a coral pass comes within ~0.2 s
#define FC_MATE_ACCEL 900.0f  // teal teammates turn quicker than coral: they are on the kid's side

static FcVec add(FcVec a, FcVec b) { FcVec r = {a.x + b.x, a.y + b.y}; return r; }
static FcVec sub(FcVec a, FcVec b) { FcVec r = {a.x - b.x, a.y - b.y}; return r; }
static FcVec mul(FcVec a, float k) { FcVec r = {a.x * k, a.y * k}; return r; }
static float dot(FcVec a, FcVec b) { return a.x * b.x + a.y * b.y; }
static float len(FcVec a) { return sqrtf(dot(a, a)); }
static float dist(FcVec a, FcVec b) { return len(sub(a, b)); }
static FcVec unit(FcVec a, FcVec otherwise) {
    const float l = len(a);
    FcVec r = l > 0.001f ? mul(a, 1 / l) : otherwise;
    return r;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static uint16_t down(uint16_t t) { return t > FC_STEP_MS ? (uint16_t)(t - FC_STEP_MS) : 0; }
static float frand(FcMatch *m) {
    m->rng = m->rng * 1664525u + 1013904223u;
    return (float)(m->rng >> 8) / 16777216.0f;
}

static FcVec goal_of(int team) {   // the goal a team attacks
    FcVec g = {0, team == FC_TEAL ? -FC_HALF_H : FC_HALF_H};
    return g;
}
static FcVec own_goal(int team) { return goal_of(1 - team); }
static FcVec forward(int team) { FcVec f = {0, team == FC_TEAL ? -1.0f : 1.0f}; return f; }
static int mate_of(int i) { return i == 0 ? 1 : i == 1 ? 0 : i == 3 ? 4 : 3; }   // an outfield player's partner
static int keeper_of(int team) { return team == FC_TEAL ? FC_TEAL_KEEPER : FC_CORAL_KEEPER; }
static int first_outfield(int team) { return team == FC_TEAL ? 0 : 3; }

// Keeps a round body of radius r inside the court (a rectangle with round corners); true, with the wall's
// outward normal, when it had to.
static bool wall(FcVec *p, float r, FcVec *n) {
    const float ix = FC_HALF_W - FC_CORNER_R, iy = FC_HALF_H - FC_CORNER_R, lim = FC_CORNER_R - r;
    const float qx = fabsf(p->x) - ix, qy = fabsf(p->y) - iy;
    const float sx = p->x < 0 ? -1.0f : 1.0f, sy = p->y < 0 ? -1.0f : 1.0f;
    if (qx > 0 && qy > 0) {   // in a corner's square: the round part
        const float d = sqrtf(qx * qx + qy * qy);
        if (d <= lim) return false;
        *n = (FcVec){sx * qx / d, sy * qy / d};
        *p = (FcVec){sx * (ix + qx / d * lim), sy * (iy + qy / d * lim)};
        return true;
    }
    if (qx > lim) {
        p->x = sx * (ix + lim);
        *n = (FcVec){sx, 0};
        return true;
    }
    if (qy > lim) {
        p->y = sy * (iy + lim);
        *n = (FcVec){0, sy};
        return true;
    }
    return false;
}

// A velocity toward `to` at `speed`, easing off over the last few px so a player settles instead of jittering.
static FcVec toward(FcVec from, FcVec to, float speed) {
    const FcVec d = sub(to, from);
    const float l = len(d);
    if (l < 0.5f) {
        FcVec z = {0, 0};
        return z;
    }
    return mul(d, (l < 12 ? speed * l / 12 : speed) / l);
}

// Turns a player's velocity toward `want` by at most `accel` * DT: weight, so a sidestep can beat him.
static void run(FcPlayer *p, FcVec to, float speed, float accel) {
    const FcVec want = toward(p->p, to, p->slowMs ? FC_SLOW_SPEED : speed), d = sub(want, p->v);
    const float l = len(d), most = accel * DT;
    p->v = l <= most ? want : add(p->v, mul(d, most / l));
}

static const struct FcCoral *coral_of(const FcMatch *m) {
    return m->teach ? &FC_TEACH_CORAL : m->rung ? &FC_RUNG_CORAL[m->rung - 1] : &FC_CORAL_AT[m->level];
}
static bool safe(const FcMatch *m) { return m->teach && m->ms < FC_TEACH_SAFE_MS; }   // the teaching round's opening
static float speed_of(const FcMatch *m, int i) {
    return fc_team_of(i) == FC_TEAL ? FC_MATE_SPEED : coral_of(m)->speed;
}
static float accel_of(const FcMatch *m, int i) {
    return fc_team_of(i) == FC_TEAL ? FC_MATE_ACCEL : coral_of(m)->accel;
}

// Kicks: the ball leaves `who` toward `at` at `speed`.
static void kick(FcMatch *m, int who, FcVec at, float speed, int passTo) {
    FcBall *b = &m->ball;
    b->v = mul(unit(sub(at, b->p), m->pl[who].face), speed);
    b->owner = -1;
    b->passTo = (int8_t)passTo;
    b->kicker = (int8_t)who;
    b->heldMs = 0;
    m->pl[who].coolMs = FC_KICK_COOL_MS;
    m->reactMs = (uint16_t)(frand(m) * FC_REACT_SPREAD_MS);
}

static void play(FcMatch *m, int who, const FcKick *k) {
    static const float SPEED[] = {FC_ROLL_SPEED, FC_PASS_SPEED, FC_SHOT_SPEED, FC_SHOT_SPEED};   // by kind
    kick(m, who, k->at, SPEED[k->kind], k->kind == FC_KICK_PASS ? k->to : -1);
}

// Where a shot along `dir` from `from` crosses the goal line at `gy`, inside the posts.
#define FC_INSIDE (FC_GOAL_HALF - FC_BALL_R - 5)
static FcVec shot_spot(FcVec from, FcVec dir, float gy) {
    const float x = fabsf(dir.y) > 0.05f && (gy - from.y) * dir.y > 0 ? from.x + dir.x * (gy - from.y) / dir.y : 0;
    FcVec s = {clampf(x, -FC_INSIDE, FC_INSIDE), gy};
    return s;
}

// No opponent outfield player within reach of the line from the ball to `to`.
static bool lane_open(const FcMatch *m, FcVec to, int team) {
    const FcVec a = m->ball.p, ab = sub(to, a);
    const float l2 = dot(ab, ab);
    for (int j = first_outfield(1 - team), k = 0; k < 2; j++, k++) {
        const float t = l2 > 0 ? clampf(dot(sub(m->pl[j].p, a), ab) / l2, 0, 1) : 0;
        if (dist(m->pl[j].p, add(a, mul(ab, t))) < FC_PLAYER_R + FC_BALL_R + 4) return false;
    }
    return true;
}

static int nearest_outfield(const FcMatch *m, int team, FcVec to) {
    const int a = first_outfield(team);
    return dist(m->pl[a].p, to) <= dist(m->pl[a + 1].p, to) ? a : a + 1;
}

static int nearest_opponent(const FcMatch *m, int i) {   // keeper included
    int best = -1;
    for (int j = 0; j < FC_PLAYERS; j++)
        if (fc_team_of(j) != fc_team_of(i) &&
            (best < 0 || dist(m->pl[j].p, m->pl[i].p) < dist(m->pl[best].p, m->pl[i].p)))
            best = j;
    return best;
}

// ---- the players nobody steers
// Get open for the carrier (a teammate or the keeper): wide on the other side from him and further up the court.
static FcVec open_spot(const FcMatch *m, int i, FcVec carrier) {
    const int t = fc_team_of(i);
    const float side = carrier.x > 8 ? -1.0f : carrier.x < -8 ? 1.0f : m->pl[i].p.x < 0 ? -1.0f : 1.0f;
    const float y = carrier.y + forward(t).y * 95;
    FcVec s = {side * 78, clampf(y, -(FC_HALF_H - 70.0f), FC_HALF_H - 70.0f)};
    return s;
}

// A teal teammate without the ball marks the opponent further from it, goal side: the kid's player goes for the ball.
static FcVec mark_spot(const FcMatch *m, int i) {
    const int t = fc_team_of(i), a = first_outfield(1 - t);
    const int o = dist(m->pl[a].p, m->ball.p) > dist(m->pl[a + 1].p, m->ball.p) ? a : a + 1;
    return sub(m->pl[o].p, mul(forward(t), 34));
}

// A coral defender who is not pressing covers: in the lane from the carrier to his partner, or when the ball
// is loose, between it and their goal.
static FcVec cover_spot(const FcMatch *m, int i) {
    const FcBall *b = &m->ball;
    if (b->owner >= 0) return add(b->p, mul(sub(m->pl[mate_of(b->owner)].p, b->p), FC_LANE_T));
    return add(b->p, mul(sub(own_goal(fc_team_of(i)), b->p), 0.35f));
}

static FcVec off_ball_spot(const FcMatch *m, int i) {
    const FcBall *b = &m->ball;
    const int t = fc_team_of(i);
    if (t == FC_CORAL && m->leading) {
        FcVec s = {m->pl[i].p.x < b->p.x ? -FC_TEACH_ASIDE_X : FC_TEACH_ASIDE_X, m->pl[i].p.y};
        return s;   // out of his way
    }
    if (b->owner >= 0 && fc_team_of(b->owner) == t) return open_spot(m, i, m->pl[b->owner].p);
    if (b->owner == keeper_of(1 - t)) {
        FcVec s = {i % 2 ? -60.0f : 60.0f, own_goal(t).y * 0.35f};
        return s;   // drop back
    }
    if (t == FC_TEAL) return mark_spot(m, i);
    if (nearest_outfield(m, t, b->p) != i) return cover_spot(m, i);
    return b->owner >= 0 ? add(b->p, mul(m->pl[b->owner].v, 0.2f)) : b->p;   // press: at the ball, a little ahead
}

// A carrier the kid is not steering (coral's): shoot in range or after holding it long enough, pass when
// pressed and his partner's lane is open, else run at the goal, bending away from a defender in the way.
static void ai_shoot(FcMatch *m, int i) {
    const FcVec g = goal_of(fc_team_of(i));
    const float keeperX = m->pl[keeper_of(1 - fc_team_of(i))].p.x, corner = FC_GOAL_HALF - 14.0f;
    const float x = (keeperX > 0 ? -corner : corner) + (frand(m) - 0.5f) * 2 * coral_of(m)->shotMiss;
    FcVec at = {x, g.y};
    kick(m, i, at, coral_of(m)->shotSpeed, -1);
}

// Coral shoot from in front of the goal (not from beside a post, along the line into the keeper): within
// range and no wider than the goal's middle is far.
static bool in_shooting_zone(FcVec p, FcVec g) {
    return dist(p, g) < FC_AI_SHOOT_RANGE && fabsf(p.x) < fabsf(g.y - p.y) + 10;
}

// The teaching round holds coral's shots: none before TEACH_SAFE_MS, then only from the last third.
static bool may_shoot(const FcMatch *m, FcVec p) { return !m->teach || (!safe(m) && p.y > FC_TEACH_ZONE_Y); }

// Where a carrier runs: in front of the goal, or while the teaching round holds the shots, about the middle third.
static FcVec carry_spot(const FcMatch *m, int i, FcVec g) {
    FcVec s;
    if (safe(m)) {
        s.x = m->ball.heldMs / FC_TEACH_PASS_MS % 2 ? -70.0f : 70.0f;
        s.y = FC_TEACH_ZONE_Y;
        return s;
    }
    s.x = clampf(m->pl[i].p.x * 0.5f, -40, 40);
    s.y = g.y - forward(fc_team_of(i)).y * (FC_AI_SHOOT_RANGE - 40);
    return s;
}

static void carry(FcMatch *m, int i) {
    FcPlayer *c = &m->pl[i];
    const int t = fc_team_of(i);
    const FcVec g = goal_of(t);
    const bool shoots = may_shoot(m, c->p);
    if (shoots && (in_shooting_zone(c->p, g) || m->ball.heldMs > FC_AI_HOLD_MS)) {
        ai_shoot(m, i);
        return;
    }
    const FcVec fwd = unit(sub(carry_spot(m, i, g), c->p), forward(t));
    const FcVec toD = sub(m->pl[nearest_opponent(m, i)].p, c->p);
    const bool pressed = len(toD) < FC_PRESSED_PX && dot(unit(toD, fwd), fwd) > 0.2f;
    const int mate = mate_of(i);
    if ((pressed || (!shoots && m->ball.heldMs > FC_TEACH_PASS_MS)) && m->ball.heldMs > 300 &&
        lane_open(m, m->pl[mate].p, t) && frand(m) < FC_PASS_CHANCE) {
        kick(m, i, add(m->pl[mate].p, mul(m->pl[mate].v, FC_LEAD_S)), FC_PASS_SPEED, mate);
        return;
    }
    FcVec want = fwd;
    if (pressed) {   // bend away from him
        const FcVec side = {-fwd.y, fwd.x};
        want = unit(add(fwd, mul(dot(side, toD) > 0 ? mul(side, -1) : side, 1.4f)), fwd);
    }
    run(c, add(c->p, mul(want, 40)), speed_of(m, i) * 0.92f, accel_of(m, i));
}

// A caught ball goes out to the teammate with the most room whose lane is open, once one has room and is up
// the court from the ball (never back toward his own goal line: a throw to a player running behind the
// keeper went in); else, after a while, it is rolled out wide on the side away from the nearest opponent.
#define FC_THROW_ROOM 45.0f
#define FC_THROW_AHEAD 20.0f
static void throw_out(FcMatch *m, int k) {
    const int t = fc_team_of(k), them = first_outfield(1 - t);
    int to = -1;
    float room = FC_THROW_ROOM;
    FcVec at = {0, 0};
    for (int j = first_outfield(t), n = 0; n < 2; j++, n++) {
        const FcVec p = m->pl[j].p, lead = add(p, mul(m->pl[j].v, FC_LEAD_S));
        const float r = fminf(dist(p, m->pl[them].p), dist(p, m->pl[them + 1].p));
        if (r > room && dot(sub(lead, m->ball.p), forward(t)) >= FC_THROW_AHEAD && lane_open(m, p, t)) {
            room = r;
            to = j;
            at = lead;
        }
    }
    if (to >= 0) {
        kick(m, k, at, FC_PASS_SPEED * 0.9f, to);
        return;
    }
    if (m->ball.heldMs < 2 * FC_KEEPER_HOLD_MS) return;
    const float side = m->pl[nearest_opponent(m, k)].p.x > m->pl[k].p.x ? -1.0f : 1.0f;
    FcVec wide = {side * 110, m->pl[k].p.y};
    kick(m, k, add(wide, mul(forward(t), 110)), FC_PASS_SPEED * 0.9f, -1);
}

// Keepers stay on their line: level with the ball (half as far across), and once a shot has been in the air
// for their reaction time, where it will cross the line. A caught ball is thrown to the most open teammate.
static void keeper(FcMatch *m, int i) {
    FcPlayer *k = &m->pl[i];
    const FcBall *b = &m->ball;
    const int t = fc_team_of(i);
    k->face = forward(t);
    if (b->owner == i) {
        FcVec z = {0, 0};
        k->v = z;
        if (b->heldMs >= FC_KEEPER_HOLD_MS) throw_out(m, i);
        return;
    }
    const float ky = own_goal(t).y > 0 ? FC_KEEPER_Y : -FC_KEEPER_Y;
    const bool teal = t == FC_TEAL, incoming = b->owner < 0 && b->v.y * ky > 0 && fabsf(b->v.y) > 120;
    float x = b->p.x * 0.5f;
    if (incoming && b->heldMs < (teal ? FC_TEAL_KEEPER_REACT_MS : coral_of(m)->keeperReactMs) + m->reactMs)
        x = k->p.x;   // not yet
    else if (incoming)
        x = b->p.x + b->v.x * (ky - b->p.y) / b->v.y;
    x = clampf(x, -(FC_GOAL_HALF - 10.0f), FC_GOAL_HALF - 10.0f);
    FcVec line = {x, ky};
    k->v = toward(k->p, line, teal ? FC_TEAL_KEEPER_SPEED : coral_of(m)->keeperSpeed);
}

// A kickoff, either side's: until the taker has moved the ball off the spot (or KICKOFF_WAIT_MS has gone
// by), the other team keeps out of the centre circle, so a kid still finding his grip is not robbed on the spot.
static bool kickoff_wait(const FcMatch *m, int i) {
    const FcBall *b = &m->ball;
    return m->kickoffOn && b->owner >= 0 && fc_team_of(b->owner) != fc_team_of(i);
}

static FcVec outside_circle(FcVec p, FcVec c) {   // p, or the nearest point outside the circle round c
    const FcVec d = sub(p, c);
    const float l = len(d);
    if (l >= FC_CIRCLE_R + FC_PLAYER_R) return p;
    const FcVec fallback = {0, -1};
    return add(c, mul(unit(d, fallback), FC_CIRCLE_R + FC_PLAYER_R));
}

static void think(FcMatch *m, int i) {
    const FcBall *b = &m->ball;
    if (fc_is_keeper(i)) keeper(m, i);
    else if (b->owner == i) carry(m, i);
    else if (b->owner < 0 && b->passTo == i) run(&m->pl[i], b->p, speed_of(m, i), accel_of(m, i));   // meet the pass
    else if (kickoff_wait(m, i))
        run(&m->pl[i], outside_circle(off_ball_spot(m, i), m->spot), speed_of(m, i), accel_of(m, i));
    else
        run(&m->pl[i], off_ball_spot(m, i), speed_of(m, i), accel_of(m, i));
}

// ---- the kid's player
// The kid steers the teal outfield player with the ball, the one a teal pass is heading to, or else the one
// nearer the ball (by a margin, so control does not flicker between two players level with it).
static void pick_control(FcMatch *m) {
    const FcBall *b = &m->ball;
    int c = m->control;
    if (b->owner == 0 || b->owner == 1) c = b->owner;
    else if (b->owner < 0 && (b->passTo == 0 || b->passTo == 1)) c = b->passTo;
    else if (!m->pl[c].slideMs && dist(m->pl[1 - c].p, b->p) + FC_SWITCH_MARGIN < dist(m->pl[c].p, b->p)) c = 1 - c;
    m->control = (int8_t)c;
}

// The teaching round's forward tip: roughly straight up the court with the ball, it leads to the goal's
// mouth, not on into a corner.
static bool leads(const FcMatch *m, FcVec h) {
    return m->teach && m->ball.owner == m->control && h.y < -cosf(FC_TEACH_UP_DEG * PI / 180);
}
static FcVec lead_in(const FcMatch *m, FcVec h) {
    return leads(m, h) ? unit(sub(goal_of(FC_TEAL), m->pl[m->control].p), h) : h;
}

static void steer_kid(FcMatch *m, FcVec tilt) {
    FcPlayer *k = &m->pl[m->control];
    const FcBall *b = &m->ball;
    if (k->slideMs) return;   // a slide keeps its speed and direction
    FcVec h = lead_in(m, fc_heading(tilt));
    m->leading = !m->kickoffOn && leads(m, fc_heading(tilt));
    if (b->owner < 0 && b->passTo == m->control) h = unit(sub(b->p, k->p), h);   // a pass to him: he meets it
    // Until the first goal the tip slows down in front of the goal: time to tap before he runs into the keeper.
    const bool waits = m->leading && m->gift == FC_GIFT_WAITING && k->p.y < -(FC_HALF_H - FC_TEACH_NEAR);
    k->v = mul(h, k->slowMs || waits ? FC_SLOW_SPEED : FC_RUN_SPEED);
}

// With the ball: pass, shoot or roll it along the aim, or punt it at the goal (fc_kid_kick). Without: slide
// along the tilt (or where he faces).
static void kid_tap(FcMatch *m, FcVec tilt) {
    FcPlayer *k = &m->pl[m->control];
    if (m->ball.owner == m->control) {
        FcKick kick = fc_kid_kick(m, tilt);
        if (kick.kind == FC_KICK_PUNT) kick.at.x = (frand(m) * 2 - 1) * FC_PUNT_MISS;
        if (kick.gift) m->gift = FC_GIFT_FLYING;
        play(m, m->control, &kick);
        return;
    }
    if (k->slideMs || k->slowMs) return;
    k->face = fc_aim_dir(m, tilt);
    k->slideMs = FC_SLIDE_MS;
    k->v = mul(k->face, FC_SLIDE_SPEED);
}

// ---- the world
static void timers(FcMatch *m) {
    for (int i = 0; i < FC_PLAYERS; i++) {
        FcPlayer *p = &m->pl[i];
        p->coolMs = down(p->coolMs);
        p->slowMs = down(p->slowMs);
        if (p->slideMs && !(p->slideMs = down(p->slideMs))) p->slowMs = FC_SLOW_MS;   // a slide that won nothing
    }
    FcBall *b = &m->ball;
    b->heldMs += FC_STEP_MS;
    if (b->owner < 0 && b->passTo >= 0 && b->heldMs > FC_PASS_MS) b->passTo = -1;
    if (b->owner < 0 || dist(b->p, m->spot) >= 1 || b->heldMs >= FC_KICKOFF_WAIT_MS) m->kickoffOn = false;
}

static void separate(FcMatch *m) {   // bodies do not overlap: two players touching push each other apart
    for (int i = 0; i < FC_PLAYERS; i++)
        for (int j = i + 1; j < FC_PLAYERS; j++) {
            const FcVec d = sub(m->pl[j].p, m->pl[i].p);
            const float l = len(d);
            if (l >= 2 * FC_PLAYER_R) continue;
            const FcVec n = l > 0.01f ? mul(d, 1 / l) : (FcVec){1, 0};
            const float push = (2 * FC_PLAYER_R - l) / 2;
            m->pl[i].p = sub(m->pl[i].p, mul(n, push));
            m->pl[j].p = add(m->pl[j].p, mul(n, push));
        }
}

// Room the rules give the side on the ball: a keeper holding it (nobody camps on him and takes his throw),
// and a kickoff until the ball moves (kickoff_wait). Opponents are kept out, whatever their run.
static void room(FcMatch *m) {
    const int k = m->ball.owner;
    if (k < 0) return;
    const bool keeper = fc_is_keeper(k);
    if (!keeper && !kickoff_wait(m, first_outfield(1 - fc_team_of(k)))) return;
    const FcVec c = keeper ? m->pl[k].p : m->spot;
    const float r = keeper ? FC_KEEPER_ROOM : FC_CIRCLE_R + FC_PLAYER_R;
    for (int j = first_outfield(1 - fc_team_of(k)), n = 0; n < 2; j++, n++) {
        const FcVec d = sub(m->pl[j].p, c);
        if (len(d) < r) m->pl[j].p = add(c, mul(unit(d, forward(fc_team_of(k))), r));
    }
}

static void move(FcMatch *m) {
    for (int i = 0; i < FC_PLAYERS; i++) {
        FcPlayer *p = &m->pl[i];
        p->p = add(p->p, mul(p->v, DT));
        if (!fc_is_keeper(i) && !p->slideMs && len(p->v) > 5) p->face = unit(p->v, p->face);
    }
    separate(m);
    room(m);
    FcVec n;
    for (int i = 0; i < FC_PLAYERS; i++) wall(&m->pl[i].p, FC_PLAYER_R, &n);
}

// The ball off the walls; in front of a goal (between the posts) the end wall is open.
static void ball_wall(FcBall *b) {
    if (fabsf(b->p.x) <= FC_GOAL_HALF - FC_BALL_R) return;
    FcVec n;
    if (!wall(&b->p, FC_BALL_R, &n) || b->owner >= 0) return;
    const float vn = dot(b->v, n);
    if (vn > 0) b->v = sub(b->v, mul(n, (1 + FC_BALL_BOUNCE) * vn));
}

static void goal_check(FcMatch *m) {
    FcBall *b = &m->ball;
    if (fabsf(b->p.y) <= FC_HALF_H) return;   // the whole ball past the line is not needed: its middle is enough
    const bool corals_touch = b->kicker >= 0 && fc_team_of(b->kicker) == FC_CORAL;
    if ((m->teach || m->rung) && b->p.y > 0 && (safe(m) || !corals_touch)) {   // no goal: the kid's keeper has it
        const FcPlayer *k = &m->pl[FC_TEAL_KEEPER];
        b->p = add(k->p, mul(k->face, FC_FOOT));
        b->v = (FcVec){0, 0};
        b->owner = FC_TEAL_KEEPER;
        b->passTo = -1;
        b->kicker = FC_TEAL_KEEPER;
        b->heldMs = 0;
        return;
    }
    if (m->gift == FC_GIFT_FLYING) m->gift = FC_GIFT_USED;
    m->scored = b->p.y < 0 ? FC_TEAL : FC_CORAL;
    m->ownGoal = m->scored == FC_CORAL && b->kicker >= 0 && fc_team_of(b->kicker) == FC_TEAL;
    m->score[m->scored]++;
    b->owner = b->passTo = -1;
    b->v = (FcVec){0, 0};
    b->p.y = b->p.y < 0 ? -(FC_HALF_H + FC_NET_DEPTH / 2.0f) : FC_HALF_H + FC_NET_DEPTH / 2.0f;   // in the net
}

static void roll(FcMatch *m) {
    FcBall *b = &m->ball;
    if (b->owner >= 0) {
        const FcPlayer *o = &m->pl[b->owner];
        b->p = add(o->p, mul(o->face, FC_FOOT));
        b->v = o->v;
    } else {
        const float s = len(b->v), lose = s * FC_BALL_DRAG * DT + FC_BALL_FRICTION * DT;
        b->v = s <= lose ? (FcVec){0, 0} : mul(b->v, (s - lose) / s);
        b->p = add(b->p, mul(b->v, DT));
    }
    ball_wall(b);
    goal_check(m);
}

static float reach(const FcMatch *m, int i) {   // a slide gets a foot further; a keeper has to be right there
    return fc_is_keeper(i) ? FC_KEEPER_REACH : m->pl[i].slideMs ? 8.0f : 0.0f;
}

// A loose ball goes to the nearest player touching it (one who may touch it).
static void pick_up(FcMatch *m) {
    FcBall *b = &m->ball;
    if (m->gift == FC_GIFT_FLYING) return;   // the kid's first shot on target: everyone is late to it
    int best = -1;
    float bestD = 1e9f;
    for (int i = 0; i < FC_PLAYERS; i++) {
        const float d = dist(m->pl[i].p, b->p);
        if (!m->pl[i].coolMs && d < FC_PLAYER_R + FC_BALL_R + reach(m, i) && d < bestD) {
            best = i;
            bestD = d;
        }
    }
    if (best < 0) return;
    b->owner = b->kicker = (int8_t)best;
    b->passTo = -1;
    b->heldMs = 0;
    m->pl[best].slideMs = 0;   // a slide that wins the ball: no getting up
}

// An opponent touching the carried ball knocks it loose, on along his run; the carrier cannot take it
// straight back. A keeper's ball in his hands is his.
static void tackle(FcMatch *m) {
    FcBall *b = &m->ball;
    const int o = b->owner;
    if (fc_is_keeper(o)) return;
    for (int i = 0; i < FC_PLAYERS; i++) {
        FcPlayer *t = &m->pl[i];
        if (fc_team_of(i) == fc_team_of(o) || t->coolMs || dist(t->p, b->p) >= FC_PLAYER_R + FC_BALL_R + reach(m, i))
            continue;
        m->pl[o].coolMs = FC_LOSE_MS;
        b->v = mul(unit(len(t->v) > 5 ? t->v : sub(b->p, t->p), t->face), FC_KNOCK_SPEED);
        b->owner = b->passTo = -1;
        b->kicker = (int8_t)i;
        b->heldMs = 0;
        t->slideMs = 0;
        t->coolMs = 120;
        return;
    }
}

// The kid's player on the ball at `spot`, facing up the court as at a kickoff; coral wait outside the circle
// round it until the ball moves (kickoff_wait, room).
static void take_at(FcMatch *m, int taker, FcVec spot) {
    FcPlayer *t = &m->pl[taker];
    t->p = add(spot, mul(forward(FC_TEAL), -FC_FOOT));
    t->v = (FcVec){0, 0};
    t->face = forward(FC_TEAL);
    t->coolMs = t->slideMs = t->slowMs = 0;
    m->ball.p = spot;
    m->ball.v = (FcVec){0, 0};
    m->ball.owner = (int8_t)taker;
    m->ball.passTo = -1;
    m->ball.kicker = (int8_t)taker;
    m->ball.heldMs = 0;
    m->spot = m->ball.p;
    m->stillAt = spot;
    m->stillMs = 0;
    m->kickoffOn = true;
    room(m);   // coral out of the circle at once (it lies inside the walls)
}

// A dead ball: one nobody has moved for DEAD_BALL_MS (a carrier pinning it into a corner, where no opponent
// can reach it). The whistle: the kid's side takes it at the nearest spot inside DROP_X and DROP_Y, coral
// waiting as at a kickoff. A kickoff's own wait is not counted.
static void dead_ball(FcMatch *m) {
    const FcVec b = m->ball.p;
    if (m->kickoffOn || dist(b, m->stillAt) > FC_STILL_PX) {
        m->stillAt = b;
        m->stillMs = 0;
        return;
    }
    if ((m->stillMs += FC_STEP_MS) < FC_DEAD_BALL_MS) return;
    FcVec drop = {clampf(b.x, -FC_DROP_X, FC_DROP_X), clampf(b.y, -FC_DROP_Y, FC_DROP_Y)};
    take_at(m, m->control, drop);
}

// At the whistle a teal attack plays on (the ball at a teal outfield player's feet, or his kick still
// rolling), for EXTRA_MS at most: the clock never takes a chance away from the kid.
static void whistle(FcMatch *m) {
    if (m->scored >= 0 || !fc_time_up(m)) return;
    const FcBall *b = &m->ball;
    const int who = b->owner >= 0 ? b->owner : b->kicker;
    const bool attack = who >= 0 && fc_team_of(who) == FC_TEAL && !fc_is_keeper(who) &&
                        (b->owner >= 0 || b->heldMs < FC_PASS_MS);
    if (!attack || m->ms >= FC_MATCH_MS + FC_EXTRA_MS) m->over = true;
}

// Kickoff places with teal kicking off: the taker on the ball in the middle, his partner wide behind, coral
// in their half. Coral kicking off: the same places turned half round, player i where player (i + 3) % 6 stood.
static const FcVec FC_KICKOFF[FC_PLAYERS] = {
    {0, FC_FOOT}, {-80, 70}, {0, FC_KEEPER_Y}, {-55, -70}, {55, -70}, {0, -FC_KEEPER_Y}};

void fc_kickoff(FcMatch *m, int team) {
    for (int i = 0; i < FC_PLAYERS; i++) {
        const FcVec s = team == FC_TEAL ? FC_KICKOFF[i] : mul(FC_KICKOFF[(i + 3) % FC_PLAYERS], -1);
        m->pl[i].p = s;
        m->pl[i].v = (FcVec){0, 0};
        m->pl[i].face = forward(fc_team_of(i));
        m->pl[i].coolMs = m->pl[i].slideMs = m->pl[i].slowMs = 0;
    }
    const int taker = first_outfield(team);
    m->ball.p = (FcVec){0, 0};
    m->ball.v = (FcVec){0, 0};
    m->ball.owner = (int8_t)taker;
    m->ball.passTo = -1;
    m->ball.kicker = (int8_t)taker;
    m->ball.heldMs = 0;
    m->control = 0;
    m->scored = -1;
    m->ownGoal = false;
    m->kickoffOn = true;
    m->spot = m->stillAt = (FcVec){0, 0};
    m->stillMs = 0;
}

FcMatch fc_start(uint8_t level, uint32_t seed, bool teach, uint8_t rung) {
    FcMatch m;
    memset(&m, 0, sizeof(m));
    m.teach = teach;
    m.level = level < FC_LEVELS ? level : FC_LEVELS - 1;
    m.rung = rung <= FC_RUNGS ? rung : 0;
    m.rng = seed * 2654435761u + 1;
    fc_kickoff(&m, FC_TEAL);
    return m;
}

FcVec fc_heading(FcVec tilt) {
    const float l = len(tilt);
    return l <= FC_DEAD_MG ? (FcVec){0, 0} : mul(tilt, 1 / l);
}

FcVec fc_aim_dir(const FcMatch *m, FcVec tilt) {
    const FcVec h = lead_in(m, fc_heading(tilt));
    return h.x != 0 || h.y != 0 ? h : m->pl[m->control].face;
}

// The goal in the cone and in range: a shot at where the aim crosses the goal line (inside the posts). Else
// a pass to the teammate (outfield or keeper) nearest the aim inside the cone. Else the ball rolls on ahead.
FcKick fc_aim(const FcMatch *m, int who, FcVec dir) {
    const int t = fc_team_of(who);
    const FcVec from = m->ball.owner == who ? m->ball.p : m->pl[who].p, g = goal_of(t), toGoal = sub(g, from);
    const float cone = cosf(FC_CONE_DEG * PI / 180);
    if (len(toGoal) <= FC_SHOOT_RANGE && dot(unit(toGoal, dir), dir) >= cone) {
        FcKick k = {FC_KICK_SHOOT, -1, shot_spot(from, dir, g.y), false};
        return k;
    }
    const int mates[2] = {fc_is_keeper(who) ? first_outfield(t) : mate_of(who), keeper_of(t)};
    int to = -1;
    float best = cone;
    for (int n = 0; n < 2; n++) {
        const int j = mates[n];
        const float c = dot(unit(sub(m->pl[j].p, from), dir), dir);
        if (j != who && c >= best) {
            best = c;
            to = j;
        }
    }
    if (to >= 0) {
        FcKick k = {FC_KICK_PASS, (int8_t)to, add(m->pl[to].p, mul(m->pl[to].v, FC_LEAD_S)), false};
        return k;
    }
    FcVec at = add(from, mul(dir, 100));
    FcKick k = {FC_KICK_ROLL, -1, at, false};
    return k;
}

// The teaching round's first shot on target: from anywhere in coral's half, along an aim that meets the
// goal's mouth (or one that shoots anyway), at the side of the goal the keeper is not on. False when that
// line would hit a post.
static bool gift_shot(const FcMatch *m, FcVec dir, FcKick *k) {
    const FcVec from = m->ball.p;
    if (from.y >= 0) return false;
    const bool meets = dir.y < -0.05f && fabsf(from.x + dir.x * (-FC_HALF_H - from.y) / dir.y) <= FC_GOAL_HALF;
    if (k->kind != FC_KICK_SHOOT && !meets) return false;
    const float CLEAR = FC_PLAYER_R + FC_BALL_R + 4;
    const float keeperX = m->pl[FC_CORAL_KEEPER].p.x;
    FcVec at = shot_spot(from, dir, -FC_HALF_H);
    if (fabsf(at.x - keeperX) < CLEAR) at.x = clampf(keeperX > 0 ? keeperX - CLEAR : keeperX + CLEAR, -FC_INSIDE, FC_INSIDE);
    const float wallY = -(FC_HALF_H - FC_BALL_R);   // where the end wall turns the ball back outside the posts
    const float t = fmaxf(0, (wallY - from.y) / (at.y - from.y));
    if (fabsf(from.x + (at.x - from.x) * t) > FC_GOAL_HALF - FC_BALL_R) return false;
    *k = (FcKick){FC_KICK_SHOOT, -1, at, true};
    return true;
}

// A tap without a tilt aims where the kid's player faces; when that finds nobody it passes to his teammate
// rather than rolling the ball on to whoever stands ahead. A tilt that finds nobody rolls it ahead, or up to
// level 0 (the teaching round and the rungs too) punts it at the goal.
FcKick fc_kid_kick(const FcMatch *m, FcVec tilt) {
    const FcVec h = fc_heading(tilt), dir = fc_aim_dir(m, tilt);
    FcKick k = fc_aim(m, m->control, dir);
    if (m->teach && m->gift == FC_GIFT_WAITING && gift_shot(m, dir, &k)) return k;
    if (k.kind != FC_KICK_ROLL) return k;
    if (h.x != 0 || h.y != 0) return m->teach || !m->level ? (FcKick){FC_KICK_PUNT, -1, goal_of(FC_TEAL), false} : k;
    const FcPlayer *mate = &m->pl[mate_of(m->control)];
    FcKick pk = {FC_KICK_PASS, (int8_t)mate_of(m->control), add(mate->p, mul(mate->v, FC_LEAD_S)), false};
    return pk;
}

void fc_step(FcMatch *m, FcVec tilt, bool tap) {
    if (m->scored >= 0 || m->over) return;
    m->ms += FC_STEP_MS;
    timers(m);
    pick_control(m);
    steer_kid(m, tilt);
    if (tap) kid_tap(m, tilt);
    for (int i = 0; i < FC_PLAYERS; i++)
        if (i != m->control) think(m, i);
    move(m);
    roll(m);
    if (m->scored >= 0) return;
    if (m->ball.owner < 0) pick_up(m);
    else tackle(m);
    dead_ball(m);
    whistle(m);
}
