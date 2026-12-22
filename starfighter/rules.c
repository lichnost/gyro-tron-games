// The pure simulation, translated from the original's rules.cpp - the translation keeps
// the original's structure and constants line for line where the languages allow, so a
// seeded case from the original's rule tests still means the same thing here.
#include "rules.h"

#include <math.h>
#include <string.h>

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static uint32_t rnd(SfRun *r) {
    r->seed ^= r->seed << 13;
    r->seed ^= r->seed >> 17;
    r->seed ^= r->seed << 5;
    return r->seed;
}

static bool hit(float x, float y, float xx, float yy, float radius) {
    const float dx = x - xx, dy = y - yy;
    return dx * dx + dy * dy <= radius * radius;
}

bool sf_playing(uint8_t s) { return s != SF_VICTORY && s != SF_DEFEAT; }

bool sf_aligned(const SfRun *r) { return fabsf(r->player.x - r->target_x) <= SF_TARGET_TOLERANCE; }

const char *sf_stage_name(uint8_t s) {
    static const char *const names[] = {"squadron", "waveclear", "trenchentry", "trench", "target",
                                        "torpedo", "explosion", "victory", "defeat"};
    return names[s];
}

static void effect(SfRun *r, float x, float y, bool large) {
    for (int i = 0; i < SF_MAX_EFFECTS; i++) {
        SfEffect *e = &r->effects[i];
        if (e->active) continue;
        e->x = x;
        e->y = y;
        e->ms = large ? 720 : 360;
        e->large = large;
        e->active = true;
        return;
    }
}

static void clear_hazards(SfRun *r) {
    for (int i = 0; i < SF_MAX_BOLTS; i++) r->bolts[i].active = false;
    for (int i = 0; i < SF_MAX_OBSTACLES; i++) r->obstacles[i].active = false;
}

static void enter(SfRun *r, uint8_t stage) {
    r->stage = stage;
    r->stage_ms = 0;
    clear_hazards(r);
}

void sf_restart(SfRun *r, uint32_t seed) {
    memset(r, 0, sizeof(*r));
    r->player.x = 240;
    r->player.y = SF_PLAYER_Y;
    r->target_x = 240;
    r->lives = 3;
    r->seed = seed ? seed : 0xA341316Cu;
}

static void hurt(SfRun *r) {
    if (r->player.invulnerable_ms || !r->lives) return;
    r->lives--;
    r->player.invulnerable_ms = SF_INVULNERABLE_MS;
    effect(r, r->player.x, r->player.y, false);
    if (!r->lives) enter(r, SF_DEFEAT);
}

static void steer(SfRun *r, float bank) {
    if (!isfinite(bank)) bank = 0;
    bank = clampf(bank, -1, 1);
    if (fabsf(bank) < SF_BANK_DEAD) bank = 0;
    r->player.bank += (bank - r->player.bank) * 0.18f;
    const bool trench = r->stage == SF_TRENCH || r->stage == SF_TARGET;
    const float lo = trench ? 145 : SF_PLAYER_MIN_X, hi = trench ? 335 : SF_PLAYER_MAX_X;
    r->player.x = clampf(r->player.x + bank * SF_PLAYER_SPEED * SF_DT, lo, hi);
}

static int free_bolts(const SfRun *r) {
    int count = 0;
    for (int i = 0; i < SF_MAX_BOLTS; i++)
        if (!r->bolts[i].active) count++;
    return count;
}

static void bolt(SfRun *r, SfBolt shot) {
    for (int i = 0; i < SF_MAX_BOLTS; i++) {
        if (r->bolts[i].active) continue;
        r->bolts[i] = shot;
        return;
    }
}

static void volley(SfRun *r) {
    if (free_bolts(r) < 2) return;
    r->volleys++;
    for (int side = -1; side <= 1; side += 2) {
        SfBolt shot = {r->player.x + side * SF_CANNON_X, r->player.y - SF_CANNON_Y,
                       -side * SF_LASER_CONVERGE_SPEED, -SF_PLAYER_BOLT_SPEED,
                       r->volleys, false, true, r->player.x + side * 12};
        bolt(r, shot);
    }
}

static void enemy_fire(SfRun *r, float x, float y) {
    const float dx = r->player.x - x, dy = r->player.y - y;
    const float length = sqrtf(dx * dx + dy * dy);
    if (length < 1 || dy < 35) return;
    SfBolt shot = {x, y + 12, dx / length * SF_ENEMY_BOLT_SPEED, dy / length * SF_ENEMY_BOLT_SPEED,
                   0, true, true, 0};
    bolt(r, shot);
}

static uint32_t fire_wait(SfRun *r, bool first) {
    return (first ? 4500 : 10000) + rnd(r) % (uint32_t)(first ? 6500 : 7000) - r->wave * SF_WAVE_FIRE_GAIN_MS;
}

static void spawn_group(SfRun *r) {
    const uint8_t f = (r->wave + r->groups_spawned) % 3;
    int count = 0;
    for (int i = 0; i < SF_MAX_ENEMIES; i++) {
        SfEnemy *e = &r->enemies[i];
        if (e->active) continue;
        const float x = 150 + count * 60.0f;
        const float y = SF_ENEMY_MIN_Y + (fabsf(count - 1.5f) - 0.5f) * 28;
        e->x = x;
        e->y = y;
        e->home_x = x;
        e->phase = rnd(r) % 628 / 100.0f;
        e->fire_ms = fire_wait(r, true);
        e->last_volley = 0;
        e->hp = (f == SF_FORMATION_HEAVY && count == 1) ? 2 : 1;
        e->group = r->groups_spawned;
        e->formation = f;
        e->active = true;
        e->heavy = e->hp > 1;
        if (++count == SF_SHIPS_PER_GROUP) break;
    }
    r->groups_spawned++;
}

static bool enemies_alive(const SfRun *r) {
    for (int i = 0; i < SF_MAX_ENEMIES; i++)
        if (r->enemies[i].active) return true;
    return false;
}

static void move_enemies(SfRun *r) {
    for (int i = 0; i < SF_MAX_ENEMIES; i++) {
        SfEnemy *e = &r->enemies[i];
        if (!e->active) continue;
        e->phase += SF_DT * (e->formation == SF_FORMATION_SWOOP ? 1.15f : 0.55f);
        e->x = clampf(e->home_x + sinf(e->phase) * (e->formation == SF_FORMATION_SWOOP ? 52 : 22), 122, 358);
        e->y += SF_DT * (e->formation == SF_FORMATION_SWOOP ? 19 : 13) * (1 + r->wave * SF_WAVE_SPEED_GAIN);
        if (e->y > 405) e->y = SF_ENEMY_MIN_Y;  // a missed fighter loops around; only shooting clears it
        if (e->fire_ms > SF_STEP_MS) e->fire_ms -= SF_STEP_MS;
        else {
            enemy_fire(r, e->x, e->y);
            e->fire_ms = fire_wait(r, false);
        }
        if (hit(e->x, e->y, r->player.x, r->player.y, SF_ENEMY_RAM_RADIUS)) hurt(r);
        if (r->stage == SF_DEFEAT) return;
    }
}

static void damage_enemy(SfRun *r, SfEnemy *e, SfBolt *b) {
    b->active = false;
    if (e->last_volley == b->volley) return;
    e->last_volley = b->volley;
    e->hp--;
    effect(r, e->x, e->y, e->hp == 0);
    if (e->hp) return;
    e->active = false;
    r->score += e->heavy ? 150 : 100;
}

static bool enemy_hit(const SfEnemy *e, const SfBolt *b) {
    return fabsf(b->x - e->x) <= (e->heavy ? SF_HEAVY_HALF_W : SF_ENEMY_HALF_W) &&
           fabsf(b->y - e->y) <= (e->heavy ? SF_HEAVY_HALF_H : SF_ENEMY_HALF_H);
}

static void player_bolt(SfRun *r, SfBolt *b) {
    for (int i = 0; i < SF_MAX_ENEMIES; i++) {
        SfEnemy *e = &r->enemies[i];
        if (!e->active || !enemy_hit(e, b)) continue;
        damage_enemy(r, e, b);
        return;
    }
    for (int i = 0; i < SF_MAX_OBSTACLES; i++) {
        SfObstacle *o = &r->obstacles[i];
        if (!o->active || !(fabsf(b->x - o->x) <= SF_TURRET_HALF_W && fabsf(b->y - o->y) <= SF_TURRET_HALF_H))
            continue;
        o->active = false;
        b->active = false;
        effect(r, o->x, o->y, true);
        r->score += 50;
        return;
    }
}

static void move_bolt(SfBolt *b) {
    b->x += b->vx * SF_DT;
    b->y += b->vy * SF_DT;
    if (b->enemy || !b->vx) return;
    if ((b->vx > 0 && b->x >= b->aim_x) || (b->vx < 0 && b->x <= b->aim_x)) {
        b->x = b->aim_x;
        b->vx = 0;
    }
}

static void move_bolts(SfRun *r) {
    for (int i = 0; i < SF_MAX_BOLTS; i++) {
        SfBolt *b = &r->bolts[i];
        if (!b->active) continue;
        move_bolt(b);
        if (b->x < 30 || b->x > 450 || b->y < 35 || b->y > 438) b->active = false;
        if (!b->active) continue;
        if (!b->enemy) player_bolt(r, b);
        else if (hit(b->x, b->y, r->player.x, r->player.y, SF_PLAYER_RADIUS + 4)) {
            b->active = false;
            hurt(r);
        }
    }
}

static void age(SfRun *r) {
    r->ms += SF_STEP_MS;
    r->stage_ms += SF_STEP_MS;
    if (r->player.invulnerable_ms > SF_STEP_MS) r->player.invulnerable_ms -= SF_STEP_MS;
    else r->player.invulnerable_ms = 0;
    for (int i = 0; i < SF_MAX_EFFECTS; i++) {
        SfEffect *e = &r->effects[i];
        if (!e->active) continue;
        if (e->ms <= SF_STEP_MS) e->active = false;
        else e->ms -= SF_STEP_MS;
    }
}

static void reinforce(SfRun *r) {
    if (r->groups_spawned >= SF_GROUPS_PER_WAVE) return;
    if (enemies_alive(r)) {
        r->group_clear_ms = 0;
        return;
    }
    r->group_clear_ms += SF_STEP_MS;
    if (r->groups_spawned && r->group_clear_ms < SF_GROUP_GAP_MS) return;
    spawn_group(r);
    r->group_clear_ms = 0;
}

static void squadron(SfRun *r, bool tap) {
    reinforce(r);
    if (tap) volley(r);
    move_enemies(r);
    move_bolts(r);
    if (r->stage == SF_DEFEAT) return;
    if (r->groups_spawned == SF_GROUPS_PER_WAVE && !enemies_alive(r)) enter(r, SF_WAVECLEAR);
}

static void next_wave(SfRun *r) {
    if (r->stage_ms < SF_WAVE_CLEAR_MS) return;
    if (++r->wave == SF_WAVES) enter(r, SF_TRENCHENTRY);
    else {
        r->groups_spawned = 0;
        r->group_clear_ms = 0;
        enter(r, SF_SQUADRON);
    }
}

static void spawn_obstacle(SfRun *r) {
    static const int lanes[] = {0, 2, 0, 1, 2, 0, 2, 1};
    const int index = (r->stage_ms / SF_OBSTACLE_MS - 1) % 8;
    const float x = 160 + lanes[index] * 80.0f;
    for (int i = 0; i < SF_MAX_OBSTACLES; i++) {
        SfObstacle *o = &r->obstacles[i];
        if (o->active) continue;
        o->x = x;
        o->y = 95;
        o->active = true;
        enemy_fire(r, x, 110);
        return;
    }
}

static void move_obstacles(SfRun *r) {
    for (int i = 0; i < SF_MAX_OBSTACLES; i++) {
        SfObstacle *o = &r->obstacles[i];
        if (!o->active) continue;
        o->y += 68 * SF_DT;
        if (o->y > 420) o->active = false;
        else if (hit(o->x, o->y, r->player.x, r->player.y, SF_TURRET_RAM_RADIUS)) {
            o->active = false;
            hurt(r);
        }
    }
}

static void trench(SfRun *r, bool tap) {
    r->obstacle_ms += SF_STEP_MS;
    if (r->obstacle_ms >= SF_OBSTACLE_MS) {
        r->obstacle_ms = 0;
        spawn_obstacle(r);
    }
    if (tap) volley(r);
    move_obstacles(r);
    move_bolts(r);
    if (r->stage != SF_DEFEAT && r->stage_ms >= SF_TRENCH_MS) enter(r, SF_TARGET);
}

static void target(SfRun *r, bool tap) {
    r->target_x = 240 + sinf(r->stage_ms / 1700.0f) * 44;
    if (tap && sf_aligned(r)) {
        r->score += 1000 + r->lives * 250;
        enter(r, SF_TORPEDO);
    } else if (r->stage_ms >= SF_TARGET_PASS_MS) {
        r->target_passes++;
        r->stage_ms = 0;
    }
}

static void cinematic(SfRun *r) {
    if (r->stage == SF_TRENCHENTRY && r->stage_ms >= SF_TRENCH_ENTRY_MS) enter(r, SF_TRENCH);
    else if (r->stage == SF_TORPEDO && r->stage_ms >= SF_TORPEDO_MS) enter(r, SF_EXPLOSION);
    else if (r->stage == SF_EXPLOSION && r->stage_ms >= SF_EXPLOSION_MS) enter(r, SF_VICTORY);
}

void sf_step(SfRun *r, float bank, bool tap) {
    if (!sf_playing(r->stage)) return;
    age(r);
    if (r->stage != SF_TORPEDO) steer(r, bank);
    switch (r->stage) {
    case SF_SQUADRON: squadron(r, tap); break;
    case SF_WAVECLEAR: next_wave(r); break;
    case SF_TRENCH: trench(r, tap); break;
    case SF_TARGET: target(r, tap); break;
    default: cinematic(r); break;
    }
}
