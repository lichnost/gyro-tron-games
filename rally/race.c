#include "race.h"

#include <math.h>
#include <string.h>

static const RlHandling RL_STOCK = {1, RL_ACCEL, RL_STEER_RATE, RL_ICE_TAU, RL_ICE_RESPONSE,
                                    RL_OFFROAD_CAP, RL_SLOW_CAP, RL_BOOST_MS};
static const int8_t RL_LEVEL_SHIFT[RL_TRACKS] = {7, 6, 2, 5};
static const float RL_LEVEL_FLOOR[RL_TRACKS] = {0.87f, 0.80f, 0.80f, 0.80f};
static const float RL_RIVAL_TOP[3] = {0.92f, 0.97f, 1.0f};
static const float RL_RIVAL_CAP[3] = {0.99f, 0.99f, 1.0f};
static const float RL_RIVAL_FORM[3] = {0.035f, 0.035f, 0};
static const uint8_t RL_RIVAL_CAREFUL[3] = {0, 3, 3};
static const uint8_t RL_LADDER_CHARGE[] = {1, 2, 1, 2, 1, 2, 3, 3, 3};
static const uint8_t RL_LADDER_TOP[] = {2, 2, 1, 1, 1, 1};
static const uint8_t RL_LADDER_REFILL[] = {3, 1, 2};
#define RL_LADDER_RUNGS_ALL (int)(sizeof RL_LADDER_CHARGE + sizeof RL_LADDER_TOP + sizeof RL_LADDER_REFILL)
static const uint8_t RL_HARD_LEVEL[RL_TRACKS] = {3, 1, 2, 4};

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static uint32_t down(uint32_t v) { return v > RL_STEP_MS ? v - RL_STEP_MS : 0; }
static uint32_t rnd(uint32_t *s) {
    *s = *s * 1664525u + 1013904223u;
    return *s >> 8;
}

// Did a car moving from prev to cur pass the gate at `at` (meters into a lap), on any lap? Swept, so a long
// step (or a boost) can never hop over a gate, ramp or line.
static bool crossed(const RlTrack *t, float prev, float cur, float at) {
    return floorf((cur - at) / t->length) > floorf((prev - at) / t->length);
}

static bool within(const RlTrack *t, float dist, float at, float len, float margin) {
    const float z = rl_lap_pos(t, dist);
    return z + margin >= at && z - margin <= at + len;
}

static void puff(RlRace *r, float dist, float x) {
    int oldest = 0;
    for (int i = 1; i < RL_MAX_PUFFS; i++)
        if (r->puff[i].ms < r->puff[oldest].ms) oldest = i;
    r->puff[oldest].dist = dist;
    r->puff[oldest].x = x;
    r->puff[oldest].ms = 400;
}

static void impact(RlRace *r, int i, float factor) {
    RlCar *c = &r->car[i];
    if (c->protectMs) return;   // protection only blocks a new instantaneous loss
    c->speed = rl_hit_speed(c->speed, factor);
    c->protectMs = RL_PROTECT_MS;
    c->wobbleMs = 500;
    if (i == RL_PLAYER) r->impacts++;
    puff(r, c->dist, c->x);
}

static const RlHandling *of(const RlRace *r, const RlCar *c) {
    return c == &r->car[RL_PLAYER] ? &r->kit : &RL_STOCK;
}

static float cap_for(const RlRace *r, const RlCar *c, bool *ice) {
    float cap = c->boostMs ? RL_BOOST_CAP : c->top * of(r, c)->top;
    *ice = false;
    if (!rl_airborne(c)) {
        const float terrain = rl_tuned(rl_terrain_cap(r->track, r->rung, c->dist, c->x, ice), of(r, c));
        if (terrain < 1 && terrain < cap) cap = terrain;   // terrain wins over Boost; never multiplied
    }
    return cap;
}

static void throttle(RlCar *c, float cap, const RlHandling *h) {
    const float accel = h->accel * (c->boostMs ? 2 : 1) * RL_DT;
    if (c->speed < cap) c->speed = c->speed + accel > cap ? cap : c->speed + accel;
    else c->speed = c->speed - RL_DECEL * RL_DT < cap ? cap : c->speed - RL_DECEL * RL_DT;
}

static void slide(const RlRace *r, RlCar *c, float steer, bool ice) {
    const RlHandling *h = of(r, c);
    const float bend = rl_curve(r->track, c->dist);
    float response = h->steer * (0.4f + 0.6f * fminf(c->speed, 1));
    if (ice) response *= h->iceResponse;
    if (rl_airborne(c)) response *= 0.5f;
    const float target = clampf(steer, -1, 1) * response - bend * RL_DRIFT * c->speed * c->speed;
    const float tau = ice ? h->iceTau : RL_GRIP_TAU;
    c->vx += (target - c->vx) * fminf(1, RL_DT / tau);
    c->x += c->vx * RL_DT;
    if (fabsf(c->x) > RL_RAIL) {
        c->x = copysignf(RL_RAIL, c->x);
        c->vx = 0;
    }
}

// Solid obstacles: one speed loss on entry; while overlapping, the car is eased sideways to the nearer free
// road.
static void obstacles(RlRace *r, int i) {
    RlCar *c = &r->car[i];
    const RlTrack *t = r->track;
    for (int f = 0; f < t->nFeatures; f++) {
        const RlFeature *o = &t->features[f];
        if (o->kind != RL_OBSTACLE || !rl_active(o, r->rung)) continue;
        const float ox = o->x / 100.0f, ow = o->w / 100.0f + RL_CAR_HALF_W;
        const uint16_t bit = (uint16_t)(1u << f);
        const float ahead = rl_middle_ahead(t, o, c->dist);
        const bool inside = !rl_airborne(c) && ahead >= 0 && ahead <= RL_CAR_REACH && fabsf(c->x - ox) < ow;
        if (inside && !(c->solid & bit)) impact(r, i, RL_OBSTACLE_LOSS);
        if (inside) {
            const bool right = ox - ow < -RL_RAIL + 0.1f || (c->x >= ox && ox + ow < RL_RAIL);
            c->x = clampf(c->x + (right ? RL_OBSTACLE_PUSH : -RL_OBSTACLE_PUSH) * RL_DT, -RL_RAIL, RL_RAIL);
            c->vx = 0;
        }
        c->solid = inside ? (uint16_t)(c->solid | bit) : (uint16_t)(c->solid & ~bit);
    }
}

static void ramps(RlRace *r, int i, float prev) {
    RlCar *c = &r->car[i];
    const RlTrack *t = r->track;
    for (int f = 0; f < t->nFeatures; f++) {
        const RlFeature *o = &t->features[f];
        if (o->kind != RL_RAMP || !rl_active(o, r->rung) || rl_airborne(c) ||
            !crossed(t, prev, c->dist, rl_feature_at(t, o)))
            continue;
        if (fabsf(c->x - o->x / 100.0f) > o->w / 100.0f) continue;
        c->airMs = RL_AIR_MS;
        if (i == RL_PLAYER) r->jumps++;
    }
}

static void pickups(RlRace *r, float prev) {
    RlCar *c = &r->car[RL_PLAYER];
    const RlTrack *t = r->track;
    for (int f = 0; f < t->nFeatures; f++) {
        const RlFeature *o = &t->features[f];
        if (o->kind != RL_PICKUP || !rl_active(o, r->rung) || o->raised != rl_airborne(c) ||
            !crossed(t, prev, c->dist, rl_feature_at(t, o)))
            continue;
        if (fabsf(c->x - o->x / 100.0f) > RL_PICKUP_HALF_W || (r->taken & (1u << f))) continue;
        if (r->inventory[o->item] >= RL_MAX_INVENTORY) {
            r->fullMs[o->item] = 900;
            continue;   // stays for a later lap
        }
        r->inventory[o->item]++;
        r->taken |= (uint16_t)(1u << f);
        r->pickups++;
    }
}

// A rival's line: its lane, the inside of the coming bend, around what it sees ahead, now and then a wobble.
static float around_hazards(const RlRace *r, int i, float line) {
    const RlTrack *t = r->track;
    const RlCar *c = &r->car[i];
    for (int f = 0; f < t->nFeatures; f++) {
        const RlFeature *o = &t->features[f];
        if (o->kind == RL_PICKUP || !rl_active(o, r->rung) || (o->kind != RL_OBSTACLE && !c->careful))
            continue;   // a careless rival ignores patches
        // An obstacle until the car is level with where it is drawn (its middle); a patch until the car is
        // past its end.
        const float ahead = rl_middle_ahead(t, o, c->dist),
                    clear = o->kind == RL_OBSTACLE ? 0 : -rl_feature_len(t, o) / 2;
        const float ox = o->x / 100.0f, room = o->w / 100.0f + 0.3f;
        if (ahead > clear && ahead < 60 && fabsf(line - ox) < room) line = ox + (ox > 0 ? -room : room);
    }
    return line;
}

static float around_cars(const RlRace *r, int i, float line) {   // never sit in the back of a car just ahead
    const RlCar *c = &r->car[i];
    for (int j = 0; j < RL_CARS; j++) {
        const RlCar *o = &r->car[j];
        if (j == i || o->finished || o->out || o->dist < c->dist || o->dist - c->dist > 14 ||
            fabsf(o->x - line) > 0.35f)
            continue;
        line = o->x + (o->x > 0 ? -0.4f : 0.4f);
    }
    return line;
}

// Low levels only: a rival with the kid close behind it in its lane moves half a road out of the way, the
// closer the lower the level (up to 16 m), so a struggling kid can get past.
static float courtesy(const RlRace *r, int i, float line) {
    if (r->level > RL_LEVEL_COURTESY) return line;
    const int reach = 2 * (RL_LEVEL_COURTESY + 1 - r->level);
    const RlCar *p = &r->car[RL_PLAYER];
    const float gap = r->car[i].dist - p->dist;
    if (gap <= 0 || gap >= (reach < 16 ? reach : 16) || fabsf(p->x - line) >= 0.4f) return line;
    return p->x + (p->x > 0 ? -0.5f : 0.5f);
}

static float rival_line(RlRace *r, int i) {
    RlCar *c = &r->car[i];
    if (c->lineMs == 0) {
        c->lineMs = 6000 + rnd(&r->seed) % 7000;
        c->wobbleMs = rnd(&r->seed) % c->wobbleOdds == 0 ? 1200 : 0;
    }
    float line = (i - 2) * 0.45f + rl_curve(r->track, c->dist + 30) * c->cut;
    if (c->wobbleMs > 500) line += (c->lineMs & 1) ? 0.9f : -0.9f;   // a seeded line error, then recovery
    return clampf(courtesy(r, i, around_cars(r, i, around_hazards(r, i, line))), -0.85f, 0.85f);
}

static float rival_steer(RlRace *r, int i) {
    RlCar *c = &r->car[i];
    const float feed = rl_curve(r->track, c->dist) * RL_DRIFT * c->speed * c->speed / RL_STEER_RATE;
    return clampf((rival_line(r, i) - c->x) * 3 + feed, -1, 1);
}

// The moment inside this step a car moving from prev to cur crossed `line`.
static uint32_t crossing_ms(const RlRace *r, float prev, float cur, float line) {
    return r->raceMs - RL_STEP_MS + (uint32_t)lroundf((line - prev) / (cur - prev) * RL_STEP_MS);
}

// The player's lap times: each lap runs from one crossing of the start line to the next (the first from the
// flying crossing just after GO), so every lap is timed the same way the finish is.
static void lap_clock(RlRace *r, float prev, float cur) {
    const float len = r->track->length;
    for (int k = 0; k <= RL_LAPS; k++) {
        if (prev >= k * len || cur < k * len) continue;
        const uint32_t at = crossing_ms(r, prev, cur, k * len);
        if (k > 0) r->lapMs[k - 1] = at - r->lapStartMs;
        r->lapStartMs = at;
    }
}

static void drive(RlRace *r, int i, float steer) {
    RlCar *c = &r->car[i];
    const float prev = c->dist;
    bool ice = false;
    throttle(c, cap_for(r, c, &ice), of(r, c));
    c->dist += c->speed * RL_V_MAX * RL_DT;
    slide(r, c, steer, ice);
    obstacles(r, i);
    if (i == RL_PLAYER) {
        pickups(r, prev);
        lap_clock(r, prev, c->dist);
    } else if (c->refill && crossed(r->track, prev, c->dist, 0)) {
        c->boosts = RL_MAX_INVENTORY;
    }
    ramps(r, i, prev);
    const float line = RL_LAPS * r->track->length;
    if (prev < line && c->dist >= line) {   // interpolate the crossing inside this step
        c->finished = true;
        c->finishMs = crossing_ms(r, prev, c->dist, line);
        r->finishedCount++;
    }
}

static bool on_road(const RlCar *c) { return !c->finished && !c->out && !rl_airborne(c); }   // a touchable car

static void contacts(RlRace *r) {
    int pair = 0;
    for (int i = 0; i < RL_CARS; i++)
        for (int j = i + 1; j < RL_CARS; j++, pair++) {
            RlCar *a = &r->car[i], *b = &r->car[j];
            const uint8_t bit = (uint8_t)(1u << pair);
            const bool touch = on_road(a) && on_road(b) && fabsf(a->dist - b->dist) < RL_CAR_REACH &&
                               fabsf(a->x - b->x) < 2 * RL_CAR_HALF_W;   // drawn bodies overlap
            if (touch && !(r->contact & bit)) impact(r, a->dist < b->dist ? i : j, RL_CONTACT_LOSS);   // behind
            if (touch) {   // ease apart sideways until separated
                const float push = (a->x < b->x ? -1.2f : 1.2f) * RL_DT;
                a->x = clampf(a->x + push, -RL_RAIL, RL_RAIL);
                b->x = clampf(b->x - push, -RL_RAIL, RL_RAIL);
            }
            r->contact = touch ? (uint8_t)(r->contact | bit) : (uint8_t)(r->contact & ~bit);
        }
}

static void fire(RlRace *r) {
    const RlCar *p = &r->car[RL_PLAYER];
    for (int i = 0; i < RL_MAX_ROCKETS; i++) {
        RlRocket *k = &r->rocket[i];
        if (k->live) continue;
        k->dist = p->dist + RL_CAR_LEN;
        k->x = p->x;
        k->ageMs = 0;
        k->live = true;
        r->inventory[RL_ROCKET]--;
        r->cooldownMs = RL_ROCKET_COOLDOWN_MS;
        r->rocketsFired++;
        return;
    }
}

static void fly_rocket(RlRace *r, RlRocket *k) {
    const float prev = k->dist;
    k->dist += RL_ROCKET_SPEED * RL_V_MAX * RL_DT;
    k->x -= rl_curve(r->track, k->dist) * RL_DRIFT * RL_DT;   // flies along the tangent: a bend carries it out
    k->ageMs += RL_STEP_MS;
    if (k->ageMs >= RL_ROCKET_LIFE_MS || fabsf(k->x) >= RL_RAIL) {
        if (fabsf(k->x) >= RL_RAIL) puff(r, k->dist, k->x);
        k->live = false;
        return;
    }
    for (int i = 1; i < RL_CARS; i++) {
        RlCar *c = &r->car[i];
        if (c->finished || c->out || c->dist < prev - RL_CAR_LEN / 2 || c->dist > k->dist + RL_CAR_LEN / 2) continue;
        if (fabsf(c->x - k->x) > RL_CAR_HALF_W + 0.06f) continue;
        impact(r, i, RL_ROCKET_LOSS);
        c->struckMs = RL_STRUCK_MS;
        r->rocketHits++;
        if (r->struck[i] < 255) r->struck[i]++;
        r->hitMs = 900;
        puff(r, c->dist, c->x);
        k->live = false;
        return;
    }
}

static void tick(RlRace *r) {
    for (int i = 0; i < RL_CARS; i++) {
        RlCar *c = &r->car[i];
        c->boostMs = down(c->boostMs);
        c->protectMs = down(c->protectMs);
        c->airMs = down(c->airMs);
        c->wobbleMs = down(c->wobbleMs);
        c->lineMs = down(c->lineMs);
        c->struckMs = down(c->struckMs);
    }
    for (int i = 0; i < RL_MAX_PUFFS; i++) r->puff[i].ms = down(r->puff[i].ms);
    r->rivalBoostMs = down(r->rivalBoostMs);
    r->cooldownMs = down(r->cooldownMs);
    r->calloutMs = down(r->calloutMs);
    r->hitMs = down(r->hitMs);
    r->fullMs[0] = down(r->fullMs[0]);
    r->fullMs[1] = down(r->fullMs[1]);
}

// A rival spends a charge only while chasing (the kid a little ahead of it), never as a hidden head start,
// and never right after another rival's boost.
static void rival_boosts(RlRace *r) {
    for (int i = 1; i < RL_CARS && !r->rivalBoostMs; i++) {
        RlCar *c = &r->car[i];
        const float gap = r->car[RL_PLAYER].dist - c->dist;
        if (!c->boosts || c->boostMs || c->finished || c->out || gap <= RL_CHASE_MIN || gap >= RL_CHASE_MAX)
            continue;
        c->boosts--;
        c->boostMs = RL_BOOST_MS;
        r->rivalBoostMs = RL_RIVAL_BOOST_GAP_MS;
    }
}

static void actions(RlRace *r, const RlControls *in) {
    RlCar *p = &r->car[RL_PLAYER];
    if (in->boost && r->inventory[RL_BOOST] && !p->boostMs) {
        r->inventory[RL_BOOST]--;
        p->boostMs = r->kit.boostMs;
    }
    if (in->rocket && r->inventory[RL_ROCKET] && !r->cooldownMs) fire(r);
}

static void laps(RlRace *r) {
    const int lap = rl_lap_of(r, RL_PLAYER);
    if (lap != r->playerLap) {
        if (r->playerLap) r->calloutMs = 1500;   // a new lap's callout
        r->playerLap = (uint8_t)lap;
        r->taken = 0;   // every gate comes back on the next lap
    }
    r->place = (uint8_t)rl_place_of(r, RL_PLAYER);
    if (r->place == 1) r->firstMs += RL_STEP_MS;
    if (r->car[RL_PLAYER].finished) r->phase = RL_FINISHED;   // the place is locked here, once
}

// The ladder in tune.h, one step a level: slower below 0, then charges, pace, and charges back each lap.
static void ladder(RlCar *c, int i, int level, int rung, float floor) {
    const int TOPS = (int)sizeof RL_LADDER_CHARGE, REFILLS = TOPS + (int)sizeof RL_LADDER_TOP;
    if (level < 0)   // below 0 rivals are slower on every track, a bad day never under the floor
        c->top = fmaxf(c->top * rl_slowdown(level, floor), RL_RIVAL_TOP[i - 1] * floor);
    for (int k = 0; k < rung && k < RL_LADDER_RUNGS_ALL; k++) {   // Pro rungs change the track, not the rivals
        if (k < TOPS) c->boosts = (uint8_t)(c->boosts + (RL_LADDER_CHARGE[k] == i));
        else if (k < REFILLS) {
            if (RL_LADDER_TOP[k - TOPS] == i) c->top = fminf(RL_RIVAL_CAP[i - 1], c->top + RL_LEVEL_TOP_STEP);
        } else
            c->refill = c->refill || RL_LADDER_REFILL[k - REFILLS] == i;
    }
}

static float unit(uint32_t *s) { return (float)(rnd(s) % 1001) / 1000; }   // 0..1

// Seeds a run apart start the generator on near neighbours whose first draws walk in step, so the shuffle
// would rotate the colors in a fixed cycle: it draws from its own stream, the seed's bits mixed first.
static uint32_t mix(uint32_t h) {
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    return h ^ (h >> 16);
}

static void rivals(RlRace *r) {
    uint8_t colors[RL_CARS - 1] = {1, 2, 3};
    uint32_t deal = mix(r->seed);
    for (int k = RL_CARS - 2; k > 0; k--) {
        const int j = (int)(rnd(&deal) % (uint32_t)(k + 1));
        const uint8_t t = colors[k];
        colors[k] = colors[j];
        colors[j] = t;
    }
    for (int i = 1; i < RL_CARS; i++) {
        RlCar *c = &r->car[i];
        c->paint = colors[i - 1];
        c->top = fminf(RL_RIVAL_CAP[i - 1], RL_RIVAL_TOP[i - 1] + (unit(&r->seed) * 2 - 1) * RL_RIVAL_FORM[i - 1]);
        c->cut = RL_RIVAL_CUT_MIN + (RL_RIVAL_CUT_MAX - RL_RIVAL_CUT_MIN) * unit(&r->seed);
        c->wobbleOdds = (uint8_t)(RL_RIVAL_WOBBLE_MIN + rnd(&r->seed) % (RL_RIVAL_WOBBLE_MAX - RL_RIVAL_WOBBLE_MIN + 1));
        c->careful = RL_RIVAL_CAREFUL[i - 1] && rnd(&r->seed) % RL_RIVAL_CAREFUL_OF < RL_RIVAL_CAREFUL[i - 1];
    }
}

uint32_t rl_best_lap(const RlRace *r) {
    uint32_t best = 0;
    for (int i = 0; i < RL_LAPS; i++)
        if (r->lapMs[i] && (!best || r->lapMs[i] < best)) best = r->lapMs[i];
    return best;
}

float rl_hit_speed(float before, float factor) {
    const float after = before * factor > RL_HIT_FLOOR ? before * factor : RL_HIT_FLOOR;
    return after < before ? after : before;
}

bool rl_airborne(const RlCar *c) { return c->airMs > 0; }

RlHandling rl_handling(const uint8_t *tier) {
    RlHandling h = RL_STOCK;
    if (!tier) return h;
    // the brief's Engine, Turbo and Nitro steps, scaled alike on every tier (KIT_SCALE)
    static const float KIT_TOP[] = {1, 1 + 0.01f * RL_KIT_SCALE, 1 + 0.02f * RL_KIT_SCALE, 1 + 0.03f * RL_KIT_SCALE},
                        KIT_ACCEL_S[] = {2.5f, 2.5f - 0.3f * RL_KIT_SCALE, 2.5f - 0.6f * RL_KIT_SCALE,
                                         2.5f - 0.9f * RL_KIT_SCALE},
                        KIT_STEER[] = {1.5f, 1.6f, 1.7f, 1.8f}, KIT_ICE_TAU[] = {0.25f, 0.20f, 0.15f, 0.11f},
                        KIT_ICE_RESPONSE[] = {0.75f, 0.80f, 0.85f, 0.90f}, KIT_OFFROAD[] = {0.55f, 0.61f, 0.67f, 0.72f},
                        KIT_SLOW[] = {0.65f, 0.70f, 0.74f, 0.78f};
    static const uint32_t KIT_BOOST_MS[] = {1500, 1500 + (uint32_t)(300 * RL_KIT_SCALE + 0.5f),
                                            1500 + (uint32_t)(600 * RL_KIT_SCALE + 0.5f),
                                            1500 + (uint32_t)(900 * RL_KIT_SCALE + 0.5f)};
    int at[RL_PARTS];
    for (int i = 0; i < RL_PARTS; i++) at[i] = tier[i] < RL_TIERS ? tier[i] : RL_TIERS;
    h.top = KIT_TOP[at[RL_ENGINE]];
    h.accel = 1 / KIT_ACCEL_S[at[RL_TURBO]];
    h.steer = KIT_STEER[at[RL_TIRES]];
    h.iceTau = KIT_ICE_TAU[at[RL_TIRES]];
    h.iceResponse = KIT_ICE_RESPONSE[at[RL_TIRES]];
    h.offroad = KIT_OFFROAD[at[RL_SUSPENSION]];
    h.slow = KIT_SLOW[at[RL_SUSPENSION]];
    h.boostMs = KIT_BOOST_MS[at[RL_NITRO]];
    return h;
}

float rl_terrain_cap(const RlTrack *t, int rung, float dist, float x, bool *onIce) {
    float cap = fabsf(x) > 1 ? RL_OFFROAD_CAP : 1;
    for (int f = 0; f < t->nFeatures; f++) {
        const RlFeature *o = &t->features[f];
        if ((o->kind != RL_SLOW && o->kind != RL_ICE) || !rl_active(o, rung)) continue;
        if (!within(t, dist, rl_feature_at(t, o), rl_feature_len(t, o), 0) ||
            fabsf(x - o->x / 100.0f) > o->w / 100.0f)
            continue;
        if (o->kind == RL_ICE) *onIce = true;
        else if (RL_SLOW_CAP < cap) cap = RL_SLOW_CAP;
    }
    return cap;
}

int rl_next_level(int level, int track, int place, bool runaway) {
    int next = level - 2;
    if (place == 1) next = level + (runaway ? 2 : 1);
    else if (level > RL_LEVEL_GENTLE && rl_rung_of(level, track) > RL_LEVEL_EASY) next = level - RL_LEVEL_HIGH_LOSS;
    else if (level > RL_LEVEL_GENTLE) next = -2;   // behind, the race would not change
    else if (level > 0) next = 0;
    return next < RL_LEVEL_MIN ? RL_LEVEL_MIN : next > RL_LEVEL_MAX ? RL_LEVEL_MAX : next;
}

bool rl_runaway(const RlRace *r) { return r->firstMs * RL_RUNAWAY_OF >= r->raceMs * RL_RUNAWAY_LED; }

// One rung per level everywhere, the track's shift in full. Rungs at or below 0 give the rivals nothing.
int rl_rung_of(int level, int track) { return level + RL_LEVEL_SHIFT[track]; }

int rl_clamp_level(int level, int track) {   // past the track's top the ladder has no rungs left
    const int top = RL_LEVEL_MAX - RL_LEVEL_SHIFT[track];
    return level < RL_LEVEL_MIN ? RL_LEVEL_MIN : level > top ? top : level;
}

void rl_start(RlRace *r, const RlTrack *t, uint32_t seed, int level, const uint8_t *tier) {
    memset(r, 0, sizeof(*r));
    r->track = t;
    if (tier)
        for (int i = 0; i < RL_PARTS; i++) r->tier[i] = tier[i] < RL_TIERS ? tier[i] : RL_TIERS;
    r->kit = rl_handling(r->tier);
    r->seed = seed ? seed : 1;
    const int track = (int)(t - RL_TRACK);
    r->level = (int8_t)rl_clamp_level(level, track);
    r->rung = (int8_t)rl_rung_of(r->level, track);
    rivals(r);
    for (int i = 0; i < RL_CARS; i++) {
        RlCar *c = &r->car[i];
        c->top = 1;   // the original's Car defaults: dry-road pace 1 (ladder and rivals re-set theirs)
        c->cut = 0.35f;
        const int slot = i == RL_PLAYER ? RL_CARS : i;   // the player starts at the back of the grid
        c->grid = (uint8_t)slot;
        c->dist = -(float)(slot * RL_GRID_SPACING);
        c->x = slot % 2 ? -0.35f : 0.35f;
        if (i != RL_PLAYER) ladder(c, i, r->level, r->rung, RL_LEVEL_FLOOR[track]);
        c->lineMs = 2000 + rnd(&r->seed) % 3000;
    }
    r->inventory[0] = r->inventory[1] = 1;
    r->playerLap = 1;
    r->place = RL_CARS;
}

void rl_step(RlRace *r, const RlControls *in) {
    r->ms += RL_STEP_MS;
    if (r->phase == RL_COUNTDOWN) {   // nothing moves or spends before GO
        if (r->ms >= RL_COUNTDOWN_MS) r->phase = RL_RACING;
        return;
    }
    const bool home = r->phase == RL_FINISHED;
    r->raceMs += RL_STEP_MS;
    tick(r);
    if (!home) actions(r, in);
    rival_boosts(r);
    for (int i = 0; i < RL_CARS; i++) {
        if (r->car[i].finished || r->car[i].out) continue;   // finished rivals keep their order
        drive(r, i, i == RL_PLAYER ? in->steer : rival_steer(r, i));
    }
    contacts(r);
    for (int i = 0; i < RL_MAX_ROCKETS; i++)
        if (r->rocket[i].live) fly_rocket(r, &r->rocket[i]);
    laps(r);
}

int rl_lap_of(const RlRace *r, int car) {
    const RlCar *c = &r->car[car];
    if (c->finished) return RL_LAPS;
    const int lap = (int)floorf(c->dist / r->track->length) + 1;
    return lap < 1 ? 1 : lap > RL_LAPS ? RL_LAPS : lap;
}

void rl_order(const RlRace *r, uint8_t *out) {
    for (int i = 0; i < RL_CARS; i++) out[i] = (uint8_t)i;
    // finished by crossing time, others by progress, ties by grid; out cars last
    for (int i = 1; i < RL_CARS; i++)
        for (int j = i; j > 0; j--) {
            const RlCar *x = &r->car[out[j]], *y = &r->car[out[j - 1]];
            bool ahead = false;
            if (x->out != y->out) ahead = y->out;
            else if (x->finished != y->finished) ahead = x->finished;
            else if (x->finished && x->finishMs != y->finishMs) ahead = x->finishMs < y->finishMs;
            else if (!x->finished && x->dist != y->dist) ahead = x->dist > y->dist;
            else ahead = x->grid < y->grid;
            if (!ahead) break;
            const uint8_t t = out[j];
            out[j] = out[j - 1];
            out[j - 1] = t;
        }
}

int rl_place_of(const RlRace *r, int car) {
    uint8_t o[RL_CARS];
    rl_order(r, o);
    for (int i = 0; i < RL_CARS; i++)
        if (o[i] == car) return i + 1;
    return RL_CARS;
}
