// ANARCH for Gyro-Tron - a port of drummyfish's ANARCH (CC0), the suckless
// Doom-style shooter, onto the round 466px watch. The game core (game.h,
// raycastlib.h and the asset headers) is the original, unmodified; this file
// is the platform frontend: rendering into the console canvas, the watch's
// touch-and-PWR input, the console pause menu in place of ANARCH's own menu,
// bytebeat music and SFX through the PCM stream, and the save as a blob.
//
// Controls (the product contract, also in docs/BRIEF.md):
//
//   look (yaw the watch)  - turn (analog; the motion glossary's look control:
//                           the watch is a back camera, yaw swings the view,
//                           roll is ignored for turning)
//   tap top 1/5 of glass  - switch weapon (the core's NEXT_WEAPON)
//   hold next 3/5         - walk forward (movement continues while held)
//   hold bottom 1/5       - walk backward
//   jump                  - a quick tap in a walk zone, then a second touch
//                           held: the hold confirms the jump
//   roll the watch (wheel)- sidestep, the keyboard's A/D in the original:
//                           roll right steers right, roll left steers left,
//                           with hysteresis so a casual wrist tilt is ignored
//   PWR                   - fire / confirm on screens
//   double-tap            - jump
//   swipe left            - console pause menu
//   swipe right           - back (leaves the map screen)
//
// The core paces itself off the console clock (SFG_getTimeMs returns real
// time): when the watch cannot hold 30 logic+render fps, the scheduler runs
// catch-up steps rather than slowing the world, exactly as on a slow PC.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "tat/tat_api.h"

// ---------------------------------------------------------------- settings
// ANARCH reads these in settings.h; they must be predefined before game.h.

#define SFG_SCREEN_RESOLUTION_X 240        // the canvas: 240x240 at scale 2, centred
#define SFG_SCREEN_RESOLUTION_Y 240
#define SFG_FPS 30                         // logic+render rate; the watch UI runs at 60
#define SFG_RAYCASTING_SUBSAMPLE 2         // one ray per 2 columns - the watch CPU budget
#define SFG_CAN_EXIT 0                     // no exit item; BOOT is home, the console owns it
#define SFG_MOUSE_SENSITIVITY_HORIZONTAL 140 // look px to turn units: see FG_LOOK_PX_PER_DEG
// The core writes SFG_LOG sites with no semicolon of their own, so the macro
// must expand to a statement that stands bare: a block, like the default {}.
#define SFG_LOG(s) { if (T) T->log("anarch: %s", s); }

static const tat_api_t *T;
static void fg_log(const char *s) { if (T) T->log("anarch: %s", s); }

#include "game.h"      // the ANARCH core, verbatim
#include "sounds.h"    // SFX samples and the bytebeat music, verbatim

// ---------------------------------------------------------------- state

#define FG_CANVAS 240
#define FG_WEAPON_ZONE_Y (TAT_SCREEN / 5)      // top 1/5 of the glass switches weapon
#define FG_WALK_ZONE_Y ((TAT_SCREEN * 4) / 5)  // next 3/5 walks forward, the bottom 1/5 back
#define FG_TAP_WALK_STEPS 10                   // the walk dbg hook's step count
#define FG_DOUBLE_TAP_US 350000                // a walk-zone tap arms the jump this long
#define FG_JUMP_HOLD_US 200000                 // the second touch held this long jumps
#define FG_DRAG_ARM_PX 60                      // drag distance before a screen registers L/R
#define FG_DRAG_RELEASE_PX 20
#define FG_PAN_CLAMP_PX 64                     // one step may turn by at most ~90 deg
#define FG_LOOK_PX_PER_DEG 2.6f                // wrist yaw deg to look px: 466 px ~ 180 deg
                                               // (the drag mapping, kept as the turn scale)
#define FG_STEER_ARM_G 0.28f                   // gravity sideways that arms a strafe (about
                                               // 16 degrees of wheel); below the release
#define FG_STEER_RELEASE_G 0.16f               // threshold the strafe lets go - the pair is
                                               // the hysteresis against casual wrist tilts
#define FG_SFX_VOICES 4

// audio: the bytebeat music and the 4-bit SFX, mixed into the console stream
#define FG_AUDIO_RATE_HZ 8000  // the rate both the bytebeat and the SFX samples live at
#define FG_MUSIC_GAIN 90.0f    // bytebeat is 0..255 around 128; about 35% of full scale
#define FG_SFX_GAIN 2000.0f    // SFX sample unit (4-bit), then scaled by its volume

static tat_canvas_t *cv;
static uint8_t *px;                            // canvas pixels, row major

static const char *const FG_STATE_NAME[] = {
    "init", "playing", "win", "lose", "intro", "outro", "map", "level_start", "menu",
};

// pause menu rows: 0 is the console's sound row, then the game's. The console
// draws at most four; weapon switching needs no row - the first ammo pickup
// equips its weapon (the core's addAmmo does that), and that is the normal path.
enum { FG_ROW_NEW_GAME = 1, FG_ROW_RESTART, FG_ROW_MAP };

static uint8_t fg_keys[SFG_KEY_COUNT];     // held inputs, rebuilt every frame
static uint8_t fg_pulse[SFG_KEY_COUNT];    // one-shots, cleared once a step has read them

static int32_t fg_pan_dx;                  // drag px since the last consumed mouse offset
static int32_t fg_drag_total;              // drag px since the finger landed
static int32_t fg_last_x;
static int8_t fg_drag_dir;                 // screen-state L/R from drag: -1, 0, +1
static uint16_t fg_walk_steps;             // steps the forward key stays held (hook)
static int64_t fg_jump_arm_us;             // a walk-zone tap armed the jump at this time
static uint8_t fg_jump_arm_zone;           // which zone armed it: 1 forward, 2 backward
static bool fg_jump_pending;               // a second touch came; the hold will jump
static int64_t fg_jump_press_us;           // when that second touch landed
static uint16_t fg_jumps;                  // jumps made, for the stats hook
static int8_t fg_steer;                    // wheel-steer strafe with hysteresis: -1, 0, +1
static bool fg_tap_eaten;                  // a tap the game itself consumed (leaving the map)

static uint8_t fg_last_state;              // for the screen= lines on state changes

static bool fg_rendered;                   // a game step drew since the last present
static bool fg_present;                    // present once even without a new frame

// The welcome wizard: four pages over the frozen core, drawn with the core's own font.
static bool fg_help;                       // the wizard is up; the core is pinned under it
static uint8_t fg_help_page;               // the page on screen
static bool fg_help_seen;                  // the "help1" save flag: read it through once
static bool fg_intro_confirm;              // the story's confirm came from the player
#define FG_HELP_PAGES 4

// audio: the bytebeat music and the 4-bit SFX, mixed into the console stream
static int fg_audio_rate;                  // 0 = there is no audio path
static uint8_t fg_music_on;
static uint32_t fg_sample_step;            // 16.16 source samples per output sample
static int32_t fg_music_pos;
static uint8_t fg_music_last;
static struct {
    uint8_t sound;
    uint8_t active;
    uint8_t volume;
    uint16_t idx;                          // next source sample, 0..2047
    uint32_t pos;                          // 16.16 fractional
    uint8_t last;                          // value held between consumed samples
} fg_voice[FG_SFX_VOICES];
static uint8_t fg_voice_rr;

// ---------------------------------------------------------------- the ANARCH platform functions

static inline void SFG_setPixel(uint16_t x, uint16_t y, uint8_t colorIndex)
{
    px[y * FG_CANVAS + x] = colorIndex;
}

int8_t SFG_keyPressed(uint8_t key) { return fg_keys[key] || fg_pulse[key]; }

uint32_t SFG_getTimeMs(void) { return (uint32_t)(T->now_us() / 1000); }

void SFG_sleepMs(uint16_t timeMs) { (void)timeMs; }   // the watch paces us, not the core

void SFG_getMouseOffset(int16_t *x, int16_t *y)
{
    // Look accumulates while the wrist turns and is handed over whole, the way
    // a mouse frontend hands over motion since the last frame, then centres.
    int32_t dx = fg_pan_dx;
    if (dx > FG_PAN_CLAMP_PX) dx = FG_PAN_CLAMP_PX;
    if (dx < -FG_PAN_CLAMP_PX) dx = -FG_PAN_CLAMP_PX;
    fg_pan_dx = 0;
    *x = (int16_t)dx;
    *y = 0;   // vertical look stays off; pitch and roll do not turn the view
}

void SFG_setMusic(uint8_t value)
{
    if (value == SFG_MUSIC_TURN_OFF) fg_music_on = 0;
    else if (value == SFG_MUSIC_TURN_ON) fg_music_on = 1;
    else { SFG_nextMusicTrack(); fg_music_on = 1; }   // SFG_MUSIC_NEXT, on level change
}

void SFG_playSound(uint8_t soundIndex, uint8_t volume)
{
    if (soundIndex >= 6 || !fg_audio_rate) return;

    fg_voice[fg_voice_rr].sound = soundIndex;
    fg_voice[fg_voice_rr].active = 1;
    fg_voice[fg_voice_rr].volume = volume;
    fg_voice[fg_voice_rr].idx = 0;
    fg_voice[fg_voice_rr].pos = 0;
    fg_voice[fg_voice_rr].last = SFG_GET_SFX_SAMPLE(soundIndex, 0);
    fg_voice_rr = (uint8_t)((fg_voice_rr + 1) % FG_SFX_VOICES);
}

void SFG_processEvent(uint8_t event, uint8_t data) { (void)event; (void)data; }

void SFG_save(uint8_t data[SFG_SAVE_SIZE])
{
    if (!T->save_blob("save", data, SFG_SAVE_SIZE)) fg_log("save write failed");
}

uint8_t SFG_load(uint8_t data[SFG_SAVE_SIZE])
{
    uint8_t buf[SFG_SAVE_SIZE];
    const int n = T->save_blob_get("save", buf, SFG_SAVE_SIZE);

    if (n == 0) return 1;               // nothing stored: the defaults stand, saving works
    if (n != SFG_SAVE_SIZE) return 0;   // refuse anything that is not exactly our shape
    memcpy(data, buf, SFG_SAVE_SIZE);
    return 1;
}

// ---------------------------------------------------------------- input

static void fg_input_frame(const tat_input_t *in, const tat_gestures_t *ges)
{
    bool tap = ges->tap;
    if (fg_tap_eaten) { tap = false; fg_tap_eaten = false; }

    fg_keys[SFG_KEY_A] = (in->held & TAT_BTN_B) ? 1 : 0;
    // Confirming the story with the held PWR is a player path too: the wizard waits
    // behind it exactly as behind the tap confirm.
    if (SFG_game.state == SFG_GAME_STATE_INTRO && (in->held & TAT_BTN_B)) fg_intro_confirm = true;
    // Movement is hold-based: a finger kept in a walk zone keeps moving. The
    // top 1/5 is the weapon tap, so it does not walk; the bottom 1/5 walks back.
    fg_keys[SFG_KEY_UP] = (in->touch.down && in->touch.y >= FG_WEAPON_ZONE_Y &&
                           in->touch.y < FG_WALK_ZONE_Y) || fg_walk_steps > 0;
    fg_keys[SFG_KEY_DOWN] = in->touch.down && in->touch.y >= FG_WALK_ZONE_Y;

    if (in->touch.pressed) {
        fg_last_x = in->touch.x;
        fg_drag_total = 0;
        fg_drag_dir = 0;
    } else if (in->touch.down) {
        const int32_t dx = (int32_t)in->touch.x - fg_last_x;
        fg_last_x = in->touch.x;
        fg_drag_total += dx;
    }

    // Look: turning is yaw only. The frame's yaw integral (tilt.ry, degrees -
    // turn by THIS, not by gy*rdt) is handed to the view. The delivery contract
    // pins the sign: turning right lowers the heading, ry < 0, and a rightward
    // view swing is a positive mouse dx - so pan px = -ry. Roll and pitch are
    // ignored for turning (a tilting horizon makes a player seasick). The turn
    // is relative - the game keeps its own view angle - so no anchor is
    // captured and there is nothing to re-centre. The console's sensitivity
    // scales the gain; only play accumulates, so nothing dumps a stored swing
    // into the first frame after the pause menu closes.
    const float sens = T->tilt_sensitivity ? T->tilt_sensitivity() : 1.0f;
    if (SFG_game.state == SFG_GAME_STATE_PLAYING && !T->menu_is_open()) {
        fg_pan_dx += (int32_t)(-in->tilt.ry * (FG_LOOK_PX_PER_DEG / sens));

        // Wheel steer: rolling the watch like a wheel sidesteps that way - the
        // original's keyboard A/D. Gravity's screen axis carries it (ax > 0 on
        // a rightward roll), absolute so it never drifts. The arm/release pair
        // is hysteresis: a strafe stays on until gravity comes back near
        // level, and a casual wrist tilt never crosses the arm threshold.
        if (fg_steer == 0) {
            if (in->tilt.ax > FG_STEER_ARM_G / sens) fg_steer = 1;
            else if (in->tilt.ax < -FG_STEER_ARM_G / sens) fg_steer = -1;
        } else if (in->tilt.ax < FG_STEER_RELEASE_G / sens &&
                   in->tilt.ax > -FG_STEER_RELEASE_G / sens) fg_steer = 0;
    } else {
        fg_steer = 0;
    }
    fg_keys[SFG_KEY_STRAFE_RIGHT] = fg_steer > 0;
    fg_keys[SFG_KEY_STRAFE_LEFT] = fg_steer < 0;

    // On screens the core reads (the win screen wants LEFT/RIGHT to advance), a
    // horizontal drag becomes those keys, with hysteresis so it does not chatter.
    if (SFG_game.state != SFG_GAME_STATE_PLAYING) {
        if (fg_drag_dir == 0) {
            if (fg_drag_total > FG_DRAG_ARM_PX) fg_drag_dir = 1;
            else if (fg_drag_total < -FG_DRAG_ARM_PX) fg_drag_dir = -1;
        } else if (fg_drag_dir > 0 && fg_drag_total < FG_DRAG_RELEASE_PX) fg_drag_dir = 0;
        else if (fg_drag_dir < 0 && fg_drag_total > -FG_DRAG_RELEASE_PX) fg_drag_dir = 0;
    }
    fg_keys[SFG_KEY_LEFT] = fg_drag_dir < 0;
    fg_keys[SFG_KEY_RIGHT] = fg_drag_dir > 0;

    // Jump: a quick tap in a walk zone arms it for FG_DOUBLE_TAP_US; a second
    // touch in the SAME zone within that window, held for FG_JUMP_HOLD_US, is
    // the jump - the hold tells it apart from another tap, and the same-zone
    // rule keeps a quick forward-to-backward switch from jumping.
    const int64_t now = T->now_us();
    const uint8_t zone = in->touch.y >= FG_WALK_ZONE_Y ? 2 :
                         in->touch.y >= FG_WEAPON_ZONE_Y ? 1 : 0;
    if (SFG_game.state == SFG_GAME_STATE_PLAYING && !T->menu_is_open()) {
        if (in->touch.pressed && zone == fg_jump_arm_zone &&
            now - fg_jump_arm_us < FG_DOUBLE_TAP_US) {
            fg_jump_pending = true;
            fg_jump_press_us = now;
        }
        if (fg_jump_pending) {
            if (!in->touch.down) fg_jump_pending = false;
            else if (now - fg_jump_press_us >= FG_JUMP_HOLD_US) {
                fg_pulse[SFG_KEY_JUMP] = 1;
                fg_jumps++;
                fg_jump_pending = false;
                fg_jump_arm_us = 0;   // one jump per armed tap
            }
        }
    } else {
        fg_jump_pending = false;
    }

    if (!tap) return;
    if (T->menu_is_open()) return;   // a tap under the pause menu is the console's
    if (SFG_game.state == SFG_GAME_STATE_PLAYING) {
        // The weapon tap; a walk-zone tap only arms the jump (handled above).
        if (ges->y < FG_WEAPON_ZONE_Y) fg_pulse[SFG_KEY_NEXT_WEAPON] = 1;
        else {
            fg_jump_arm_us = now;
            fg_jump_arm_zone = ges->y >= FG_WALK_ZONE_Y ? 2 : 1;
        }
    } else if (SFG_game.state != SFG_GAME_STATE_MAP) {
        if (SFG_game.state == SFG_GAME_STATE_INTRO) fg_intro_confirm = true;
        fg_pulse[SFG_KEY_A] = 1;   // tap confirms on screens; the map is left by tap below
    }
}

// ---------------------------------------------------------------- the welcome wizard
//
// A first player reads it on the road out of the story (the intro's last confirm),
// and the pause menu's HOW TO PLAY row - the short row set the non-playing screens
// get - opens it any time. While the wizard is up the core's clock is pinned like
// under the pause menu: nothing under it moves, and no key reaches it.

static void fg_help_start(void)
{
    fg_help = true;
    fg_help_page = 0;
    if (fg_audio_rate) T->audio_stop();   // the wizard goes silent, like the menu
    T->log("screen=anarch_help");
}

static void fg_help_done(void)
{
    if (!fg_help_seen) {
        fg_help_seen = 1;
        T->save_set("help1", 1);
    }
    fg_help = false;
    fg_present = true;
    if (fg_audio_rate) fg_audio_rate = T->audio_start(FG_AUDIO_RATE_HZ);
}

// One line, centred, in the core's font; size 1 is the story text's own size.
static void fg_help_line(const char *s, int y, uint8_t size, uint8_t color)
{
    const int w = (int)strlen(s) * size * (SFG_FONT_CHARACTER_SIZE + 1);
    const int x = (SFG_GAME_RESOLUTION_X - w) / 2;
    SFG_drawText(s, (uint16_t)(x < 0 ? 0 : x), (uint16_t)y, size, color, 0, 0);
}

static void fg_draw_help(void)
{
    static const char *const TITLES[FG_HELP_PAGES] = {"MOVE", "LOOK", "FIRE", "JUMP"};
    static const char *const LINES[FG_HELP_PAGES][3] = {
        {"HOLD MIDDLE OF THE", "GLASS TO WALK. HOLD", "BOTTOM TO BACK UP."},
        {"YAW THE WATCH TO LOOK", "AROUND. ROLL IT TO", "STEP LEFT OR RIGHT."},
        {"HOLD PWR TO FIRE.", "TAP TOP STRIP TO", "SWITCH THE WEAPON."},
        {"TAP IN A WALK ZONE,", "THEN HOLD IT TO JUMP.", "TAP CONFIRMS SCREENS."},
    };
    SFG_clearScreen(0);
    fg_help_line(TITLES[fg_help_page], 46, SFG_FONT_SIZE_BIG, 7);
    for (int i = 0; i < 3; i++)
        fg_help_line(LINES[fg_help_page][i], 108 + i * 24, SFG_FONT_SIZE_MEDIUM, 7);
    char pg[32];
    snprintf(pg, sizeof(pg), "%d/%d", fg_help_page + 1, FG_HELP_PAGES);
    fg_help_line(pg, 196, SFG_FONT_SIZE_SMALL, 4);
    fg_help_line(fg_help_page == FG_HELP_PAGES - 1 ? "TAP TO PLAY" : "TAP TO CONTINUE", 214,
                 SFG_FONT_SIZE_SMALL, 23);
}

// ---------------------------------------------------------------- the pause menu

static void fg_menu(void)
{
    const int row = T->menu_update();

    if (row == 0) {
        T->menu_toggle_sound();   // the console's sound row: the game toggles it
        return;
    }
    if (SFG_game.state != SFG_GAME_STATE_PLAYING) {
        // The short row set for the story screens and the map: the wizard takes the
        // NEW GAME slot, RESTART LEVEL keeps its own.
        if (row == 1) {
            T->menu_close();
            fg_help_start();
        } else if (row == 2) {
            SFG_setAndInitLevel(SFG_currentLevel.levelNumber);
            T->menu_close();
        } else if (row == TAT_MENU_CLOSED) {
            fg_present = true;
            if (fg_audio_rate) fg_audio_rate = T->audio_start(FG_AUDIO_RATE_HZ);
        }
        return;
    }
    if (row == FG_ROW_NEW_GAME) {
        // The original's PLAY item: totals reset, the story again; unlocked levels stay.
        for (uint8_t i = 6; i < SFG_SAVE_SIZE; ++i) SFG_game.save[i] = 0;
        SFG_game.save[0] &= 0x0f;
        SFG_currentLevel.levelNumber = 0;
        SFG_setGameState(SFG_GAME_STATE_INTRO);
        T->menu_close();
    } else if (row == FG_ROW_RESTART) {
        SFG_setAndInitLevel(SFG_currentLevel.levelNumber);
        T->menu_close();
    } else if (row == FG_ROW_MAP) {
        SFG_setGameState(SFG_GAME_STATE_MAP);
        T->menu_close();
    } else if (row == TAT_MENU_CLOSED) {
        fg_present = true;
        if (fg_audio_rate) fg_audio_rate = T->audio_start(FG_AUDIO_RATE_HZ);
    }
}

// ---------------------------------------------------------------- audio

static void fg_audio_start(void)
{
    fg_audio_rate = T->audio_start(FG_AUDIO_RATE_HZ);
    if (!fg_audio_rate) return;
    fg_sample_step = (uint32_t)(((uint64_t)FG_AUDIO_RATE_HZ << 16) / fg_audio_rate);
}

static void fg_audio(void)
{
    if (!fg_audio_rate) return;

    // At most what one 60 Hz frame will play, plus a little slack: the queue
    // must never tempt this loop into minutes of rendering in a single frame.
    int space = T->audio_space();
    const int budget = fg_audio_rate / 60 + 32;
    if (space > budget) space = budget;
    while (space > 0) {
        int16_t buf[64];
        const int chunk = space < 64 ? space : 64;
        const bool music = fg_music_on && (SFG_game.settings & 0x02);

        for (int i = 0; i < chunk; i++) {
            int32_t s = 0;

            if (music) {
                fg_music_pos += (int32_t)fg_sample_step;
                while (fg_music_pos >= 65536) {
                    fg_music_pos -= 65536;
                    fg_music_last = SFG_getNextMusicSample();
                }
                s += (int32_t)(((int)fg_music_last - 128) * FG_MUSIC_GAIN);
            }

            for (uint8_t v = 0; v < FG_SFX_VOICES; v++) {
                if (!fg_voice[v].active) continue;
                fg_voice[v].pos += fg_sample_step;
                while (fg_voice[v].pos >= 65536 && fg_voice[v].active) {
                    fg_voice[v].pos -= 65536;
                    if (++fg_voice[v].idx >= SFG_SFX_SAMPLE_COUNT) fg_voice[v].active = 0;
                    else fg_voice[v].last = SFG_GET_SFX_SAMPLE(fg_voice[v].sound, fg_voice[v].idx);
                }
                if (fg_voice[v].active)
                    s += (int32_t)((((int)fg_voice[v].last >> 4) - 8) * 2 *
                                   FG_SFX_GAIN * fg_voice[v].volume / 255.0f);
            }

            if (s > 32767) s = 32767;
            if (s < -32768) s = -32768;
            buf[i] = (int16_t)s;
        }

        const int pushed = T->audio_push(buf, chunk);
        if (pushed <= 0) break;
        space -= pushed;
    }
}

// ---------------------------------------------------------------- lifecycle

static void fg_boot(void)
{
    // In place of ANARCH's INIT-to-menu hand shake: continue a saved position,
    // or play the story for a fresh player. SFG_START_LEVEL (test builds) wins.
#if SFG_START_LEVEL == 0
    if (SFG_game.save[0] >> 4) {
        // the original's LOAD item, minus its save-array backup dance
        SFG_setAndInitLevel(SFG_game.save[0] >> 4);
        SFG_player.health = SFG_game.save[2];
        SFG_player.ammo[0] = SFG_game.save[3];
        SFG_player.ammo[1] = SFG_game.save[4];
        SFG_player.ammo[2] = SFG_game.save[5];
        SFG_playerRotateWeapon(1);   // picks a weapon the saved ammo covers
    } else {
        SFG_currentLevel.levelNumber = 0;
        SFG_setGameState(SFG_GAME_STATE_INTRO);
    }
#endif
}

static void fg_begin(const tat_api_t *api)
{
    T = api;
    cv = T->canvas_create(2, FG_CANVAS);
    if (!cv) {
        fg_log("no canvas");
        return;
    }
    px = T->canvas_pixels(cv);

    // The canvas palette becomes ANARCH's own 256, in order: pixel indices the
    // core writes are canvas indices, no lookup table at blit time.
    tat_color_t pal[256];
    for (int i = 0; i < 256; i++) {
        const uint16_t c = paletteRGB565[i];
        pal[i] = T->rgb((uint8_t)(((c >> 11) & 0x1f) * 255 / 31),
                        (uint8_t)(((c >> 5) & 0x3f) * 255 / 63),
                        (uint8_t)((c & 0x1f) * 255 / 31));
    }
    T->canvas_set_palette(cv, pal, 256);

    fg_audio_start();

    SFG_init();
    int help_seen = 0;
    T->save_get("help1", &help_seen, 0);
    fg_help_seen = help_seen != 0;
    fg_boot();

    fg_last_state = SFG_game.state;
    T->log("screen=anarch_%s", FG_STATE_NAME[fg_last_state]);
    fg_present = true;
}

static void fg_update(float dt)
{
    (void)dt;   // the core paces itself off the console clock
    if (!cv) return;

    const tat_input_t *in = T->input();
    const tat_gestures_t *ges = T->gestures();

    if (T->menu_is_open()) {
        // The pause menu goes silent at once, whatever was still queued, and
        // the core's clock is pinned to now: a paused game must not resume by
        // replaying every step the pause spanned.
        if (fg_audio_rate) T->audio_stop();
        SFG_game.frameTime = SFG_getTimeMs();
        fg_menu();
        return;
    }

    if (ges->swipe_left) {
        T->menu_open();   // the console owns the menu, the game asks for it
        if (fg_audio_rate) T->audio_stop();
        SFG_game.frameTime = SFG_getTimeMs();
        return;
    }

    if (fg_help) {
        // The wizard owns the frame: a tap turns the page, a swipe right goes back,
        // the core under it stays pinned and reads no keys.
        SFG_game.frameTime = SFG_getTimeMs();
        if (ges->tap) {
            if (++fg_help_page >= FG_HELP_PAGES) fg_help_done();
        } else if (ges->swipe_right && fg_help_page > 0) {
            fg_help_page--;
        }
        return;
    }

    // The outro's tap lands in the original's menu state; on the watch that is
    // the story again, and the pause menu does everything the menu did.
    if (SFG_game.state == SFG_GAME_STATE_MENU) SFG_setGameState(SFG_GAME_STATE_INTRO);
    if (SFG_game.state == SFG_GAME_STATE_MAP && ges->tap) {
        SFG_setGameState(SFG_GAME_STATE_PLAYING);
        fg_present = true;
        fg_tap_eaten = true;   // this tap only leaves the map; it must not walk
    }

    fg_input_frame(in, ges);

    const uint32_t frame_before = SFG_game.frame;
    SFG_mainLoopBody();

    if (SFG_game.frame != frame_before) {
        // a logic step ran, drew, and has sampled the one-shot inputs
        fg_rendered = true;
        memset(fg_pulse, 0, sizeof(fg_pulse));
        if (fg_walk_steps > 0) fg_walk_steps--;
    }

    if (SFG_game.state != fg_last_state) {
        // A first player's story is over the moment its own confirm hands to the first
        // level: the controls wizard waits there, the core pinned until the last tap.
        // A dbg-started or menu-restarted level is not the story's hand-off.
        if (!fg_help_seen && fg_intro_confirm && fg_last_state == SFG_GAME_STATE_INTRO &&
            SFG_game.state == SFG_GAME_STATE_LEVEL_START)
            fg_help_start();
        fg_intro_confirm = false;
        fg_last_state = SFG_game.state;
        T->log("screen=anarch_%s", FG_STATE_NAME[fg_last_state]);
    }

    fg_audio();
}

static void fg_draw(void)
{
    if (!cv) return;

    if (T->menu_is_open()) {
        if (SFG_game.state == SFG_GAME_STATE_PLAYING) {
            const tat_menu_row_t rows[] = {
                T->menu_sound_row(),
                {"NEW GAME", "GO", T->ui_color(TAT_UI_ACCENT)},
                {"RESTART LEVEL", "GO", 0},
                {"MAP", "SHOW", 0},
            };
            T->menu_draw(rows, 4, "ANARCH");
        } else {
            const tat_menu_row_t rows[] = {
                T->menu_sound_row(),
                {"HOW TO PLAY", "SHOW", T->ui_color(TAT_UI_ACCENT)},
                {"RESTART LEVEL", "GO", 0},
            };
            T->menu_draw(rows, 3, "ANARCH");
        }
        return;
    }

    if (fg_help) {
        fg_draw_help();
        T->canvas_present(cv);
        return;
    }

    if (!fg_rendered && !fg_present) return;
    fg_rendered = false;
    fg_present = false;
    T->canvas_present(cv);
}

static void fg_enter(void) { fg_present = true; }
static void fg_redraw(void) { fg_present = true; }

static bool fg_keep_awake(void) { return !T->menu_is_open(); }

static void fg_unload(void)
{
    if (fg_audio_rate) { T->audio_stop(); fg_audio_rate = 0; }
    if (cv) T->canvas_destroy(cv);
    cv = NULL;
    px = NULL;
}

// ---------------------------------------------------------------- test hooks
//
// Fixture commands for the emulator's `dbg` script word. Every one goes through
// the game's own paths - the keys, pan and level-start code real play uses -
// so what a scripted run sees afterwards is a state play could have reached.
//
//   stats        the state, as key=value: state (screen name), level, hp,
//                weapon (index), ammo (b/r/p), kills, unlocked
//   level <n>    start level n the way PLAY does: totals zeroed, fresh gear
//   godmode      full health, full ammo, all cards, the SOLUTION - the cheat
//                code without typing it, so a bot can reach the exit
//   pan <px>     feed px into the turn path, as a real wrist yaw would
//   walk <n>     hold the forward key for the next n logic steps
//   hurt <n>     take n damage, the way a monster's hit would
//   win          step on the finish tile, the way walking onto it would
//   save / load  force the save or load, as the pause menu's flows would

void tat_dbg(const char *cmd)
{
    if (!T || !cmd) return;

    int n;
    if (!strcmp(cmd, "stats")) {
        T->log("anarch_state state=%s level=%d hp=%d weapon=%d ammo=%d,%d,%d kills=%d "
               "unlocked=%d dir=%d steer=%c jumps=%u",
               FG_STATE_NAME[SFG_game.state], SFG_currentLevel.levelNumber,
               SFG_player.health, SFG_player.weapon, SFG_player.ammo[0],
               SFG_player.ammo[1], SFG_player.ammo[2],
               SFG_game.save[10] + SFG_game.save[11] * 256, SFG_game.save[0] & 0x0f,
               (int)SFG_player.camera.direction,
               fg_steer > 0 ? 'R' : fg_steer < 0 ? 'L' : '-', fg_jumps);
    } else if (sscanf(cmd, "level %d", &n) == 1 && n >= 0 && n < SFG_NUMBER_OF_LEVELS) {
        for (uint8_t i = 6; i < SFG_SAVE_SIZE; ++i) SFG_game.save[i] = 0;
        SFG_setAndInitLevel((uint8_t)n);
    } else if (!strcmp(cmd, "godmode")) {
        SFG_playerChangeHealth(SFG_PLAYER_MAX_HEALTH);
        SFG_player.ammo[SFG_AMMO_BULLETS] = SFG_AMMO_MAX_BULLETS;
        SFG_player.ammo[SFG_AMMO_ROCKETS] = SFG_AMMO_MAX_ROCKETS;
        SFG_player.ammo[SFG_AMMO_PLASMA] = SFG_AMMO_MAX_PLASMA;
        SFG_player.cards |= 0x07;
        SFG_player.weapon = SFG_WEAPON_SOLUTION;
    } else if (sscanf(cmd, "pan %d", &n) == 1 && n >= -1000 && n <= 1000) {
        fg_pan_dx += n;
    } else if (sscanf(cmd, "walk %d", &n) == 1 && n > 0 && n <= 10000) {
        fg_walk_steps = (uint16_t)n;
    } else if (sscanf(cmd, "hurt %d", &n) == 1 && n > 0 && n <= 255) {
        // the core takes an int8_t per hit and halves it (the damage
        // multiplier), so land repeated hits until the request has landed,
        // the way a swarm of monsters would
        int applied = 0;
        while (SFG_player.health > 0 && applied < n) {
            const int before = SFG_player.health;
            int hit = n - applied;
            if (hit > 125) hit = 125;
            SFG_playerChangeHealth((int8_t)-hit);
            const int landed = before - SFG_player.health;
            if (landed <= 0) break;   // immortal cheat or not playing: give up
            applied += landed;
        }
    } else if (!strcmp(cmd, "win")) {
        SFG_winLevel();
    } else if (!strcmp(cmd, "save")) {
        SFG_gameSave();
    } else if (!strcmp(cmd, "load")) {
        SFG_gameLoad();
    } else {
        T->log("dbg: unknown command: %s", cmd);
    }
}

// ---------------------------------------------------------------- the descriptor

const tat_game_t tat_game = {
    .magic = TAT_GAME_MAGIC,
    .api_major = TAT_API_MAJOR,
    .api_minor = TAT_API_MINOR,
    .id = "anarch",
    .name = "ANARCH",
    .accent_r = 220, .accent_g = 60, .accent_b = 50,
    .assets = NULL,
    .asset_count = 0,
    .begin = fg_begin,
    .enter = fg_enter,
    .update = fg_update,
    .draw = fg_draw,
    .leave = NULL,
    .unload = fg_unload,
    .redraw = fg_redraw,
    .keep_awake = fg_keep_awake,
    .state_save = NULL,   // sleep loses the level; wake continues from the save blob
    .state_load = NULL,
};
