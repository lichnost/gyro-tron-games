// The pure-rule suites behind the dbg "checks" and "soak" fixtures, translated from the
// original's host test test_starfighter_rules.cpp. They run inside the emulator - the
// same code the watch runs - and log one line per case, so a scenario asserts the
// summary. Each case is the original's, seed and all.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "rules.h"

static void (*LOGF)(const char *fmt, ...);
static int CASES, FAILS;

#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            LOGF("sf_check %s FAIL line %d: %s", name, __LINE__, #cond); \
            FAILS++;                                                     \
        }                                                                \
    } while (0)

static float limit(float v) { return v < -1 ? -1 : v > 1 ? 1 : v; }

static void start_and_steer(void) {
    const char *name = "start_and_steer";
    SfRun r;
    sf_restart(&r, 42);
    CHECK(r.stage == SF_SQUADRON && r.lives == 3 && r.score == 0);
    for (int i = 0; i < 100; ++i) sf_step(&r, 0, false);
    CHECK(r.player.x == 240);
    for (int i = 0; i < 100; ++i) sf_step(&r, 9, false);
    CHECK(r.player.x <= SF_PLAYER_MAX_X && r.player.bank <= 1);
    for (int i = 0; i < 200; ++i) sf_step(&r, -9, false);
    CHECK(r.player.x >= SF_PLAYER_MIN_X && r.player.bank >= -1);
}

static SfRun arena(void) {
    SfRun r;
    sf_restart(&r, 17);
    r.groups_spawned = SF_GROUPS_PER_WAVE;
    SfEnemy *e = &r.enemies[0];
    e->x = e->home_x = 150;
    e->y = 100;
    e->fire_ms = 100000;
    e->hp = 1;
    e->active = true;
    return r;
}

static int count_bolts(const SfRun *r) {
    int n = 0;
    for (int i = 0; i < SF_MAX_BOLTS; ++i)
        if (r->bolts[i].active && !r->bolts[i].enemy) ++n;
    return n;
}

static void volleys(void) {
    const char *name = "volleys";
    SfRun r = arena();
    sf_step(&r, 0, true);
    CHECK(r.volleys == 1 && count_bolts(&r) == 2);
    // Visible cannon tips are +/-34 native px; the first 20-ms step converges 5.6 px.
    CHECK(fabsf(r.bolts[0].x - r.player.x + 28.4f) < 0.01f);
    CHECK(fabsf(r.bolts[1].x - r.player.x - 28.4f) < 0.01f);
    CHECK(r.bolts[0].y == r.player.y - SF_CANNON_Y - SF_PLAYER_BOLT_SPEED * SF_DT);
    for (int i = 0; i < 8; ++i) sf_step(&r, 0, false);
    CHECK(r.volleys == 1 && count_bolts(&r) == 2);
    sf_step(&r, 0, true);
    CHECK(r.volleys == 2 && count_bolts(&r) == 4);
    for (int i = 0; i < SF_MAX_BOLTS; ++i) {
        r.bolts[i].x = 40;
        r.bolts[i].y = 300;
        r.bolts[i].vx = r.bolts[i].vy = 0;
        r.bolts[i].volley = 1;
        r.bolts[i].enemy = false;
        r.bolts[i].active = true;
    }
    r.bolts[0].active = false;
    sf_step(&r, 0, true);
    CHECK(r.volleys == 2 && count_bolts(&r) == SF_MAX_BOLTS - 1);
    r.bolts[1].active = false;
    sf_step(&r, 0, true);
    CHECK(r.volleys == 3 && count_bolts(&r) == SF_MAX_BOLTS);
}

static void pressure_ramp(void) {
    const char *name = "pressure_ramp";
    SfRun first, last;
    sf_restart(&first, 37);
    sf_restart(&last, 37);
    last.wave = SF_WAVES - 1;
    sf_step(&first, 0, false);
    sf_step(&last, 0, false);
    CHECK(first.enemies[0].formation == last.enemies[0].formation);
    CHECK(last.enemies[0].y > first.enemies[0].y);
    CHECK(first.enemies[0].fire_ms - last.enemies[0].fire_ms == (SF_WAVES - 1) * SF_WAVE_FIRE_GAIN_MS);
    first.enemies[0].fire_ms = last.enemies[0].fire_ms = SF_STEP_MS;
    sf_step(&first, 0, false);
    sf_step(&last, 0, false);
    CHECK(first.enemies[0].fire_ms - last.enemies[0].fire_ms == (SF_WAVES - 1) * SF_WAVE_FIRE_GAIN_MS);
}

static void full_capacity(void) {
    const char *name = "full_capacity";
    SfRun r = arena();
    for (int i = 0; i < SF_MAX_EFFECTS; ++i) {
        r.effects[i].x = 240;
        r.effects[i].y = 360;
        r.effects[i].ms = 10000;
        r.effects[i].large = true;
        r.effects[i].active = true;
    }
    for (int i = 1; i < SF_MAX_BOLTS; ++i) {
        r.bolts[i].x = 40;
        r.bolts[i].y = 300;
        r.bolts[i].vx = r.bolts[i].vy = 0;
        r.bolts[i].volley = 0;
        r.bolts[i].enemy = false;
        r.bolts[i].active = true;
    }
    r.bolts[0].x = r.player.x;
    r.bolts[0].y = r.player.y;
    r.bolts[0].vx = r.bolts[0].vy = 0;
    r.bolts[0].volley = 0;
    r.bolts[0].enemy = true;
    r.bolts[0].active = true;
    sf_step(&r, 0, true);
    CHECK(r.lives == 2 && r.volleys == 0);
    int effects = 0;
    for (int i = 0; i < SF_MAX_EFFECTS; ++i)
        if (r.effects[i].active) ++effects;
    CHECK(effects == SF_MAX_EFFECTS);
    r.player.invulnerable_ms = 100000;
    for (int i = 0; i < SF_MAX_ENEMIES; ++i) {
        r.enemies[i] = r.enemies[0];
        r.enemies[i].fire_ms = SF_STEP_MS;
    }
    for (int i = 0; i < 500; ++i) sf_step(&r, 0, true);
    CHECK(r.stage == SF_SQUADRON && r.lives == 2);
}

static void collisions(void) {
    const char *name = "collisions";
    SfRun r = arena();
    for (int i = 0; i < SF_MAX_BOLTS; ++i) {
        r.bolts[i].x = r.player.x;
        r.bolts[i].y = r.player.y;
        r.bolts[i].vx = r.bolts[i].vy = 0;
        r.bolts[i].volley = 0;
        r.bolts[i].enemy = true;
        r.bolts[i].active = true;
    }
    sf_step(&r, 0, false);
    CHECK(r.lives == 2 && r.player.invulnerable_ms == SF_INVULNERABLE_MS);
    for (int i = 0; i < 50; ++i) {
        r.bolts[0].x = r.player.x;
        r.bolts[0].y = r.player.y;
        r.bolts[0].active = true;
        sf_step(&r, 0, false);
    }
    CHECK(r.lives == 2 && r.player.invulnerable_ms >= 500);
    while (r.player.invulnerable_ms) sf_step(&r, 0, false);
    r.bolts[0].x = r.player.x;
    r.bolts[0].y = r.player.y;
    r.bolts[0].active = true;
    sf_step(&r, 0, false);
    CHECK(r.lives == 1);
    r.player.invulnerable_ms = 0;
    r.bolts[0].x = r.player.x;
    r.bolts[0].y = r.player.y;
    r.bolts[0].active = true;
    sf_step(&r, 0, false);
    CHECK(r.stage == SF_DEFEAT && r.lives == 0);
    const uint32_t ms = r.ms, score = r.score;
    for (int i = 0; i < 500; ++i) sf_step(&r, 1, true);
    CHECK(r.ms == ms && r.score == score && r.lives == 0);
}

static void heavy_enemy(void) {
    const char *name = "heavy_enemy";
    SfRun r = arena();
    SfEnemy *e = &r.enemies[0];
    e->x = e->home_x = 240;
    e->y = 240;
    e->hp = 2;
    e->heavy = true;
    e->formation = SF_FORMATION_HEAVY;
    sf_step(&r, 0, true);
    for (int i = 0; i < 20; ++i) sf_step(&r, 0, false);
    CHECK(e->active && e->hp == 1 && e->heavy && r.score == 0);
    CHECK(e->last_volley == 1);  // two red beams from one tap cannot count twice
    sf_step(&r, 0, true);
    for (int i = 0; i < 20; ++i) sf_step(&r, 0, false);
    CHECK(!e->active && r.score == 150 && r.stage == SF_WAVECLEAR);
}

static void visible_wing_hits(void) {
    const char *name = "visible_wing_hits";
    SfRun r = arena();
    SfEnemy *e = &r.enemies[0];
    r.bolts[0].x = e->x + 22;
    r.bolts[0].y = e->y;
    r.bolts[0].vx = r.bolts[0].vy = 0;
    r.bolts[0].volley = 1;
    r.bolts[0].enemy = false;
    r.bolts[0].active = true;
    sf_step(&r, 0, false);
    CHECK(!e->active && r.score == 100);
    sf_restart(&r, 17);
    r.groups_spawned = SF_GROUPS_PER_WAVE;
    e = &r.enemies[0];
    e->x = e->home_x = 150;
    e->y = 100;
    e->fire_ms = 100000;
    e->hp = 1;
    e->heavy = true;
    e->active = true;
    r.bolts[0].x = e->x + 30;  // the heavy silhouette stays large after its first hit
    r.bolts[0].y = e->y;
    r.bolts[0].vx = r.bolts[0].vy = 0;
    r.bolts[0].volley = 2;
    r.bolts[0].enemy = false;
    r.bolts[0].active = true;
    sf_step(&r, 0, false);
    CHECK(!e->active && r.score == 150);
}

static void smaller_sprites_do_not_catch_empty_space(void) {
    const char *name = "smaller_sprites_do_not_catch_empty_space";
    SfRun r = arena();
    r.bolts[0].x = r.enemies[0].x + 30;
    r.bolts[0].y = r.enemies[0].y;
    r.bolts[0].vx = r.bolts[0].vy = 0;
    r.bolts[0].volley = 1;
    r.bolts[0].enemy = false;
    r.bolts[0].active = true;
    sf_step(&r, 0, false);
    CHECK(r.enemies[0].active && r.score == 0);
    sf_restart(&r, 17);
    r.groups_spawned = SF_GROUPS_PER_WAVE;
    SfEnemy *e = &r.enemies[0];
    e->x = e->home_x = 150;
    e->y = 100;
    e->fire_ms = 100000;
    e->hp = 2;
    e->heavy = true;
    e->active = true;
    r.bolts[0].x = e->x + 38;
    r.bolts[0].y = e->y;
    r.bolts[0].vx = r.bolts[0].vy = 0;
    r.bolts[0].volley = 2;
    r.bolts[0].enemy = false;
    r.bolts[0].active = true;
    sf_step(&r, 0, false);
    CHECK(e->active && r.score == 0);
}

static void smaller_hazard_contacts(void) {
    const char *name = "smaller_hazard_contacts";
    SfRun r = arena();
    r.enemies[0].x = r.enemies[0].home_x = r.player.x + 20;
    r.enemies[0].y = r.player.y;
    sf_step(&r, 0, false);
    CHECK(r.lives == 3);
    r.enemies[0].home_x = r.player.x + 15;
    sf_step(&r, 0, false);
    CHECK(r.lives == 2);
    sf_restart(&r, 5);
    r.stage = SF_TRENCH;
    r.obstacles[0].x = 240;
    r.obstacles[0].y = 240;
    r.obstacles[0].active = true;
    r.bolts[0].x = 263;
    r.bolts[0].y = 240;
    r.bolts[0].vx = r.bolts[0].vy = 0;
    r.bolts[0].volley = 1;
    r.bolts[0].enemy = false;
    r.bolts[0].active = true;
    sf_step(&r, 0, false);
    CHECK(r.obstacles[0].active && r.score == 0);
    r.bolts[0].x = 258;
    r.bolts[0].y = r.obstacles[0].y;
    r.bolts[0].volley = 2;
    sf_step(&r, 0, false);
    CHECK(!r.obstacles[0].active && r.score == 50);
}

static void no_free_clears(void) {
    const char *name = "no_free_clears";
    SfRun r = arena();
    r.player.invulnerable_ms = 1000000;
    SfEnemy *e = &r.enemies[0];
    e->y = 404.9f;
    sf_step(&r, 0, false);
    CHECK(e->active && e->y >= SF_ENEMY_MIN_Y && r.score == 0 && r.stage == SF_SQUADRON);
    for (int i = 0; i < 10000; ++i) sf_step(&r, 0, false);
    CHECK(e->active && r.stage == SF_SQUADRON && r.score == 0);
    CHECK(e->x >= SF_PLAYER_MIN_X - 12 && e->x <= SF_PLAYER_MAX_X + 12);
}

static void trench_collisions(void) {
    const char *name = "trench_collisions";
    SfRun r;
    sf_restart(&r, 5);
    r.stage = SF_TRENCH;
    r.obstacles[0].x = r.player.x;
    r.obstacles[0].y = r.player.y;
    r.obstacles[0].active = true;
    sf_step(&r, 0, false);
    CHECK(r.lives == 2 && !r.obstacles[0].active);
    r.obstacles[0].x = 240;
    r.obstacles[0].y = 240;
    r.obstacles[0].active = true;
    sf_step(&r, 0, true);
    for (int i = 0; i < 20; ++i) sf_step(&r, 0, false);
    CHECK(!r.obstacles[0].active && r.score == 50);
    for (int i = 0; i < 100; ++i) sf_step(&r, -1, false);
    CHECK(r.player.x >= 145);
    for (int i = 0; i < 100; ++i) sf_step(&r, 1, false);
    CHECK(r.player.x <= 335);
}

static void finish_torpedo(SfRun *r, int *fails, const char *name) {
    (void)fails;
    const float launch_x = r->player.x, target_x = r->target_x;
    for (int i = 0; i < 40; ++i) sf_step(r, i % 2 ? -1 : 1, true);
    CHECK(r->stage == SF_TORPEDO && r->player.x == launch_x && r->target_x == target_x);
    while (sf_playing(r->stage)) sf_step(r, 0, true);
    CHECK(r->stage == SF_VICTORY && r->score == 1750);
}

static void forgiving_target(void) {
    const char *name = "forgiving_target";
    SfRun r;
    sf_restart(&r, 9);
    r.stage = SF_TARGET;
    r.player.x = 145;
    for (int pass = 0; pass < 20; ++pass) {
        for (uint32_t t = 0; t < SF_TARGET_PASS_MS; t += SF_STEP_MS) sf_step(&r, -1, true);
        CHECK(r.stage == SF_TARGET && r.lives == 3 && r.score == 0);
        CHECK(r.target_passes == (uint32_t)(pass + 1));
    }
    while (r.player.x < 238) sf_step(&r, 1, false);
    CHECK(sf_aligned(&r));
    sf_step(&r, 0, true);
    CHECK(r.stage == SF_TORPEDO && r.score == 1750);
    finish_torpedo(&r, &FAILS, name);
    sf_restart(&r, 9);
    CHECK(r.stage == SF_SQUADRON && r.lives == 3 && !r.score && !r.target_passes && !r.volleys);
}

static void fighters_clear_hud(void) {
    const char *name = "fighters_clear_hud";
    for (uint8_t wave = 0; wave < SF_WAVES; ++wave) {
        SfRun r;
        sf_restart(&r, 5);
        r.wave = wave;
        sf_step(&r, 0, false);
        for (int i = 0; i < SF_MAX_ENEMIES; ++i) {
            SfEnemy *e = &r.enemies[i];
            if (!e->active) continue;
            CHECK(e->y - (e->heavy ? 32.4f : 27.6f) > 117);  // bottom of the actual rim lives
            e->y = 405.1f;
        }
        sf_step(&r, 0, false);
        for (int i = 0; i < SF_MAX_ENEMIES; ++i) {
            const SfEnemy *e = &r.enemies[i];
            if (e->active) CHECK(e->y - (e->heavy ? 32.4f : 27.6f) > 117);
        }
    }
}

// ---------------------------------------------------------------- the pilots

static float space_aim(const SfRun *r, int *target) {
    if (*target < 0 || !r->enemies[*target].active || r->enemies[*target].y > 315) {
        *target = -1;
        for (int i = 0; i < SF_MAX_ENEMIES; ++i) {
            if (!r->enemies[i].active || r->enemies[i].y > 315) continue;
            if (*target < 0 || fabsf(r->enemies[i].x - r->player.x) < fabsf(r->enemies[*target].x - r->player.x))
                *target = i;
        }
    }
    if (*target < 0) return 240;
    const SfEnemy *e = &r->enemies[*target];
    const bool swoop = e->formation == SF_FORMATION_SWOOP;
    const float flight = (r->player.y - 22 - e->y) / (SF_PLAYER_BOLT_SPEED + (swoop ? 19 : 13));
    return e->home_x + sinf(e->phase + flight * (swoop ? 1.15f : 0.55f)) * (swoop ? 52 : 22);
}

static float trench_aim(const SfRun *r, bool hold_safe_lane) {
    // Preserve the original recentering pilot; the alternate holds its safe lane after dodging.
    float aim = hold_safe_lane ? r->player.x : 240;
    for (int i = 0; i < SF_MAX_OBSTACLES; ++i) {
        const SfObstacle *o = &r->obstacles[i];
        if (o->active && o->y > 230 && fabsf(o->x - r->player.x) < 40) aim = o->x < 240 ? 300 : 180;
    }
    for (int i = 0; i < SF_MAX_BOLTS; ++i) {
        const SfBolt *b = &r->bolts[i];
        if (b->active && b->enemy && b->y > 230 && b->y < 380 && fabsf(b->x - r->player.x) < 40)
            aim = b->x < 240 ? 310 : 170;
    }
    return aim;
}

static void pilot(SfRun *r, int *target) {
    float aim = r->stage == SF_SQUADRON ? space_aim(r, target) : trench_aim(r, false);
    if (r->stage == SF_TARGET) aim = r->target_x;
    const bool tap = r->ms % 240 == 0;
    sf_step(r, limit((aim - r->player.x) / 24), tap);
}

static void no_combat_dead_air(void) {
    const char *name = "no_combat_dead_air";
    SfRun r;
    sf_restart(&r, 17);
    int target = -1;
    uint32_t empty_ms = 0;
    while (r.wave == 0 && sf_playing(r.stage) && r.ms < 60000) {
        pilot(&r, &target);
        bool enemy_visible = false;
        for (int i = 0; i < SF_MAX_ENEMIES; ++i)
            if (r.enemies[i].active) enemy_visible = true;
        if (r.stage == SF_SQUADRON && !enemy_visible) empty_ms += SF_STEP_MS;
        else empty_ms = 0;
        CHECK(empty_ms <= 1600);  // a successful child sees the next approach promptly
    }
    CHECK(r.wave > 0);
}

static void deterministic_and_bounded(void) {
    const char *name = "deterministic_and_bounded";
    SfRun a, b;
    sf_restart(&a, 23);
    sf_restart(&b, 23);
    int target = -1;
    for (int i = 0; i < 12000 && sf_playing(a.stage); ++i) {
        float aim = a.stage == SF_SQUADRON ? space_aim(&a, &target) : trench_aim(&a, false);
        if (a.stage == SF_TARGET) aim = a.target_x;
        const float bank = limit((aim - a.player.x) / 24);
        const bool tap = a.ms % 240 == 0;
        sf_step(&a, bank, tap);
        sf_step(&b, bank, tap);
        CHECK(a.stage == b.stage && a.seed == b.seed && a.score == b.score && a.lives == b.lives);
        CHECK(a.player.x == b.player.x && isfinite(a.player.x));
        for (int n = 0; n < SF_MAX_ENEMIES; ++n) {
            CHECK(a.enemies[n].x == b.enemies[n].x && a.enemies[n].hp == b.enemies[n].hp);
            CHECK(!a.enemies[n].active || (a.enemies[n].hp > 0 && a.enemies[n].hp <= 2));
        }
        for (int n = 0; n < SF_MAX_BOLTS; ++n)
            CHECK(a.bolts[n].x == b.bolts[n].x && a.bolts[n].active == b.bolts[n].active);
    }
    CHECK(a.stage == SF_VICTORY);
    sf_restart(&a, 1);
    sf_restart(&b, 2);
    sf_step(&a, 0, false);
    sf_step(&b, 0, false);
    CHECK(a.enemies[0].phase != b.enemies[0].phase);
    sf_restart(&a, 0);
    sf_step(&a, NAN, false);
    CHECK(isfinite(a.player.x) && a.seed != 0);
}

static void idle_loss(void) {
    const char *name = "idle_loss";
    SfRun r;
    sf_restart(&r, 11);
    while (sf_playing(r.stage) && r.ms < 120000) sf_step(&r, 0, false);
    CHECK(r.stage == SF_DEFEAT && r.lives == 0 && r.score == 0);
    CHECK(r.ms >= 10000);  // enough time for the child to find their grip
}

void sf_checks_run(void (*logf)(const char *fmt, ...)) {
    LOGF = logf;
    CASES = FAILS = 0;
    const struct { const char *name; void (*fn)(void); } cases[] = {
        {"start_and_steer", start_and_steer},
        {"volleys", volleys},
        {"pressure_ramp", pressure_ramp},
        {"full_capacity", full_capacity},
        {"collisions", collisions},
        {"heavy_enemy", heavy_enemy},
        {"visible_wing_hits", visible_wing_hits},
        {"smaller_sprites_do_not_catch_empty_space", smaller_sprites_do_not_catch_empty_space},
        {"smaller_hazard_contacts", smaller_hazard_contacts},
        {"no_free_clears", no_free_clears},
        {"trench_collisions", trench_collisions},
        {"forgiving_target", forgiving_target},
        {"fighters_clear_hud", fighters_clear_hud},
        {"no_combat_dead_air", no_combat_dead_air},
        {"deterministic_and_bounded", deterministic_and_bounded},
        {"idle_loss", idle_loss},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const int before = FAILS;
        cases[i].fn();
        logf("sf_check %s %s", cases[i].name, FAILS == before ? "ok" : "FAIL");
        CASES++;
    }
    logf("sf_checks done n=%d fail=%d", CASES, FAILS);
}

// ---------------------------------------------------------------- the soak pilots

// The winning pilot over twelve seeded runs; the original proved every seed wins and
// how long a run takes. Those thresholds are the balance ledger, so they travel.
void sf_soak_run(void (*logf)(const char *fmt, ...)) {
    LOGF = logf;
    int soak_fails = 0;

    uint32_t shortest = 240000, longest = 0, space_min = 240000, space_max = 0;
    for (uint32_t seed = 1; seed <= 12; ++seed) {
        SfRun r;
        sf_restart(&r, seed);
        int target = -1;
        uint32_t space_ms = 0;
        while (sf_playing(r.stage) && r.ms < 240000) {
            if (r.stage == SF_TRENCHENTRY && !space_ms) space_ms = r.ms;
            pilot(&r, &target);
        }
        if (r.ms < shortest) shortest = r.ms;
        if (r.ms > longest) longest = r.ms;
        if (space_ms < space_min) space_min = space_ms;
        if (space_ms > space_max) space_max = space_ms;
        if (r.stage != SF_VICTORY) soak_fails++;
        if (r.ms < 120000 || r.ms > 240000) soak_fails++;
        if (space_ms < 75000 || space_ms > 110000) soak_fails++;
        if (r.score < 5800 || r.lives <= 0) soak_fails++;
    }
    logf("sf_soak natural 12 pilots: %u-%u ms, space %u-%u ms, %d fails",
         shortest, longest, space_min, space_max, soak_fails);

    // The novice pilot, both steering models; the original's floors are kept visible.
    for (int model = 0; model < 2; ++model) {
        const bool hold_safe_lane = model == 1;
        int victories = 0, starting_lives = 0, model_fails = 0;
        for (uint32_t seed = 1; seed <= 30; ++seed) {
            SfRun r;
            sf_restart(&r, seed);
            float aim = 240;
            int target = -1;
            while (sf_playing(r.stage) && r.ms < 240000) {
                if (r.ms % 400 == 0) {
                    if (r.stage == SF_SQUADRON) {
                        target = -1;
                        space_aim(&r, &target);
                        if (target >= 0) aim = r.enemies[target].x;  // reaction delay, no leading shots
                    } else
                        aim = r.stage == SF_TARGET ? r.target_x : trench_aim(&r, hold_safe_lane);
                }
                sf_step(&r, limit((aim - r.player.x) / 40) * 0.65f, r.ms % 600 == 0);
            }
            if (r.stage == SF_VICTORY) {
                victories++;
                starting_lives += r.lives;
            }
            if (sf_playing(r.stage) || r.ms > 200000) model_fails++;
        }
        logf("sf_soak novice %s: %d/30 wins, %d lives, %d fails",
             hold_safe_lane ? "hold safe lane" : "original recenter", victories,
             starting_lives, model_fails);
        if (victories < (hold_safe_lane ? 27 : 20) || starting_lives < 54) soak_fails++;
    }
    logf("sf_soak done fail=%d", soak_fails);
}
