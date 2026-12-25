// TOWER - a fixed turret against a swarm of insect machines on the round screen.
//
// The tower never moves: it stands on the base at the bottom of the field and defends a
// 160-degree sector in front of it. Enemies walk in from the rim of the round meadow
// towards the base; when one crosses the defence ring around the tower, the base takes
// the hit. The player steers the barrel by turning the watch like a wheel (the gravity
// roll below, the racer one), fires with a tap or a hold anywhere on the screen - the
// base included - and switches between the two weapons with PWR: the machine gun is
// automatic and endless but overheats, the cannon is six shells a wave and beats armour.
//
//   turn           - steer the barrel (aim = roll from neutral, clamped to the sector)
//   tap / hold     - fire the selected weapon (the gun chatters while held)
//   tap top fifth  - recenter: the current turn position becomes "straight ahead"
//   PWR            - select gun / cannon, no shot
//   swipe left     - pause menu (sound, restart game, best)
//
// Everything is polar around the tower pivot in world coordinates, drawn upright; the
// frame goes to the screen through canvas_present_rotated with the gravity roll, the
// racer's trick: turning the watch steers, but the picture itself stays still - level
// with the world instead of spinning with the hand. The hit test is the enemy's
// bearing against the aim. Sprites never rotate on screen - positions do, flip_x only.
//
// Written against tat_api.h alone. Built as a package with tools/mktat.py.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "tat/tat_api.h"

static const tat_api_t *T;

#define SCALE 2
#define CW ((TAT_SCREEN + SCALE - 1) / SCALE)   /* 233 */
#define CC (CW / 2)
#define DEG (float)M_PI / 180.0f

// ---------------------------------------------------------------- geometry
// Canvas pixels, safe radius 111 around (116,116). The tower pivot and the rack
// positions are fixed decisions; see docs/TECH_DESIGN.md for the derivation of the
// spawn radius (the safe circle's boundary along a bearing, minus a margin).
#define PIVOT_X 116
#define PIVOT_Y 164
#define R_RING 24          // the defence line around the pivot
#define AIM_MAX 80.0f      // +/-80 deg: the 160-degree sector
#define FULL_AIM 0.70f     /* radians of wheel for full aim, the racer's FULL_LOCK */
#define SPAWN_MARGIN 8.0f  // enemies appear this far inside the safe circle
#define R_SAFE 111.0f
#define PANEL_W 27
#define PANEL_H 19
#define PANEL_Y 197           // the windows of the bracket baked into the background
#define PANEL_X(i) ((i) ? 122 : 83)

// ---------------------------------------------------------------- weapons and pools

#define GUN_RATE (1.0f / 6.0f)   // 6 shots a second, automatic while held
#define GUN_HEAT 16.0f           // shots before the barrel jams
#define GUN_COOL 3.0f            // heat shed per second while not firing
#define PICKUP_CHANCE 12         // % of spawn ticks that drop a supply drop instead of an enemy
#define PICKUP_HP 4              // what the cross repairs
#define PICKUP_SHELLS 3          // what the bomb crate refills
#define PICKUP_R 8.0f            // the crate disc's radius on the field
#define PICKUP_SPEED 14.0f       // px/s of r, between the walker and the runner
#define MAX_PICKUPS 4
#define GUN_JAM_S 1.0f
#define CANNON_SHELLS 6
#define SHELL_FLIGHT_S 0.45f
#define BLAST_R 14.0f
#define MUZZLE_R 14.0f     // the barrel sprite's brake, this far from the pivot
#define BULLET_S 0.08f     // the gun's pellet flies muzzle to impact in this time

#define MAX_ENEMIES 32
#define MAX_PART 64
#define MAX_PROJ 8
#define MAX_POP 6
#define MAX_FX 16
#define MAX_QUEUE 48             // wave 5 doubled at the last level is the largest: (10+6+4+3) * 2

// ---------------------------------------------------------------- palette
// The master palette docs/palette.png, 256 entries, installed whole with
// canvas_set_palette before any sheet is loaded and never changed afterwards, so the
// sheets land on their colours' own entries. Slot 0 stays black and transparent; the
// I_* constants are entries of this table (the index is the x column of palette.png).
enum {
    I_CLEAR = 0, I_WHITE = 15, I_SMOKE_D = 4, I_KHAKI = 79,
    I_GLOW = 17, I_CYAN = 18, I_SAND = 51, I_COOL_D = 122, I_METAL_P = 115,
    I_METAL = 119, I_METAL_D = 120, I_STEEL_L = 117, I_METAL_L = 213, I_LEAF = 87,
    I_YELLOW = 175, I_PALE = 101, I_EN = 35, I_EN_L = 36, I_EN_P = 38, I_EN_D = 167,
    I_GND_D = 90, I_GND = 89, I_GND_L = 88, I_WARM_D = 150, I_INK = 152,
    I_RUST = 166, I_ORANGE = 37, I_FIRE = 162, I_ALARM = 160,
    I_RED = 31, I_GRASS_D = 181, I_BLUE = 49,
};

static const uint8_t PAL_RGB[256][3] = {
    {0x00, 0x00, 0x00},  /* slot 0: transparent */
    {0xBD, 0xBA, 0xBD},  /* role ash */
    {0x73, 0x75, 0x73},  /* role smoke_mid */
    {0x44, 0x24, 0x34},  /* role warm_dark */
    {0x41, 0x44, 0x41},
    {0xD8, 0xB8, 0x78},  /* variant */
    {0xE8, 0xF0, 0xF0},  /* variant */
    {0x28, 0x58, 0x18},  /* variant */
    {0xE0, 0xEC, 0xF0},  /* variant */
    {0x60, 0xB0, 0x28},  /* variant */
    {0x60, 0xB0, 0x20},  /* variant */
    {0x10, 0x14, 0x18},  /* variant */
    {0x28, 0x28, 0x40},  /* variant */
    {0xE0, 0xC8, 0x88},  /* variant */
    {0x58, 0xB0, 0x20},  /* variant */
    {0xFF, 0xFF, 0xFF},
    {0x10, 0x18, 0x18},  /* variant */
    {0x39, 0xBE, 0xBD},
    {0x00, 0xFF, 0xFF},
    {0xE8, 0xF4, 0xF8},  /* variant */
    {0xE0, 0xC4, 0x88},  /* variant */
    {0x40, 0x80, 0x20},  /* variant */
    {0x40, 0x84, 0x20},  /* variant */
    {0x18, 0x18, 0x20},  /* variant */
    {0x58, 0xAC, 0x20},  /* variant */
    {0x20, 0x24, 0x40},  /* variant */
    {0x48, 0xA0, 0x18},  /* variant */
    {0x40, 0x9C, 0x18},  /* variant */
    {0x20, 0x20, 0x38},  /* variant */
    {0xE0, 0xF0, 0xF8},  /* variant */
    {0x18, 0x1C, 0x30},  /* variant */
    {0xFF, 0x00, 0x00},
    {0x20, 0x24, 0x38},  /* variant */
    {0xD8, 0xB4, 0x78},  /* variant */
    {0x30, 0x30, 0x38},  /* variant */
    {0x7B, 0x3C, 0x00},
    {0xBD, 0x7D, 0x39},
    {0xFF, 0x7D, 0x00},
    {0xFF, 0xBE, 0x83},
    {0x40, 0xA0, 0x10},  /* variant */
    {0xE8, 0xF8, 0xF8},  /* variant */
    {0xD8, 0xBC, 0x78},  /* variant */
    {0x10, 0x10, 0x10},  /* variant */
    {0x20, 0x54, 0x18},  /* variant */
    {0x40, 0x84, 0x28},  /* variant */
    {0x08, 0x10, 0x10},  /* variant */
    {0x88, 0x68, 0x20},  /* variant */
    {0xD0, 0xB0, 0x70},  /* variant */
    {0xE0, 0xC4, 0x80},  /* variant */
    {0x4A, 0x7D, 0xCD},
    {0x38, 0x80, 0x20},  /* variant */
    {0xCD, 0xAA, 0x8B},
    {0x60, 0xAC, 0x28},  /* variant */
    {0x08, 0x10, 0x18},  /* variant */
    {0x18, 0x14, 0x20},  /* variant */
    {0xD8, 0xEC, 0xF0},  /* variant */
    {0x40, 0x98, 0x10},  /* variant */
    {0x18, 0x10, 0x10},  /* variant */
    {0x20, 0x58, 0x20},  /* variant */
    {0x10, 0x1C, 0x18},  /* variant */
    {0x38, 0x10, 0x08},  /* variant */
    {0x70, 0x7C, 0x90},  /* variant */
    {0x10, 0x10, 0x18},  /* variant */
    {0xD0, 0xB4, 0x70},  /* variant */
    {0x20, 0x50, 0x18},  /* variant */
    {0x10, 0x4C, 0x20},  /* variant */
    {0xD0, 0xAC, 0x68},  /* variant */
    {0x18, 0x18, 0x30},  /* variant */
    {0x20, 0x14, 0x10},  /* variant */
    {0x20, 0x1C, 0x20},  /* variant */
    {0x08, 0x38, 0x18},  /* variant */
    {0x50, 0x14, 0x08},  /* variant */
    {0x08, 0x40, 0x10},  /* variant */
    {0x10, 0x54, 0x10},  /* variant */
    {0x08, 0x44, 0x20},  /* variant */
    {0x08, 0x0C, 0x10},  /* variant */
    {0x40, 0x90, 0x18},  /* variant */
    {0xE0, 0x44, 0x10},  /* variant */
    {0x20, 0x28, 0x38},  /* variant */
    {0x8B, 0x8D, 0x52},
    {0x00, 0x14, 0x10},  /* variant */
    {0x68, 0x1C, 0x10},  /* variant */
    {0x18, 0x60, 0x10},  /* variant */
    {0x10, 0x48, 0x10},  /* variant */
    {0x28, 0x08, 0x00},  /* variant */
    {0x88, 0x24, 0x10},  /* variant */
    {0xC8, 0xA8, 0x68},  /* variant */
    {0x8B, 0xBE, 0x52},
    {0x73, 0x8D, 0x52},
    {0x5A, 0x7D, 0x39},
    {0x41, 0x50, 0x31},
    {0x20, 0x14, 0x18},  /* variant */
    {0x18, 0x0C, 0x18},  /* variant */
    {0x18, 0x18, 0x08},  /* variant */
    {0xB8, 0x2C, 0x10},  /* variant */
    {0x10, 0x30, 0x18},  /* variant */
    {0x38, 0x14, 0x18},  /* variant */
    {0x30, 0x60, 0x20},  /* variant */
    {0x10, 0x0C, 0x10},  /* variant */
    {0x38, 0x84, 0x20},  /* variant */
    {0x00, 0x30, 0x08},  /* variant */
    {0xE6, 0xFA, 0xFF},
    {0x10, 0x10, 0x08},  /* variant */
    {0xD0, 0xE4, 0xF0},  /* variant */
    {0x08, 0x14, 0x18},  /* variant */
    {0x30, 0x18, 0x08},  /* variant */
    {0x08, 0x14, 0x20},  /* variant */
    {0x30, 0x20, 0x18},  /* variant */
    {0x20, 0x0C, 0x10},  /* variant */
    {0x30, 0x30, 0x40},  /* variant */
    {0x38, 0x8C, 0x18},  /* variant */
    {0x38, 0x3C, 0x48},  /* variant */
    {0xD8, 0xE4, 0xE8},  /* variant */
    {0x08, 0x1C, 0x08},  /* variant */
    {0xC8, 0xA4, 0x60},  /* variant */
    {0xAC, 0xC6, 0xE6},
    {0x20, 0x68, 0x18},  /* variant */
    {0x8B, 0xAA, 0xC5},
    {0x38, 0x84, 0x18},  /* variant */
    {0x52, 0x71, 0x8B},
    {0x39, 0x55, 0x73},
    {0x20, 0x70, 0x18},  /* variant */
    {0x18, 0x1C, 0x39},
    {0xC8, 0xDC, 0xE8},  /* variant */
    {0x18, 0x08, 0x08},  /* variant */
    {0x30, 0x2C, 0x38},  /* variant */
    {0x20, 0x24, 0x10},  /* variant */
    {0x28, 0x78, 0x18},  /* variant */
    {0x20, 0x1C, 0x28},  /* variant */
    {0x40, 0x80, 0x28},  /* variant */
    {0x50, 0x20, 0x20},  /* variant */
    {0x30, 0x84, 0x18},  /* variant */
    {0x18, 0x0C, 0x00},  /* variant */
    {0xB8, 0x94, 0x50},  /* variant */
    {0x18, 0x18, 0x28},  /* variant */
    {0x10, 0x1C, 0x08},  /* variant */
    {0xC0, 0xD4, 0xE0},  /* variant */
    {0xD8, 0xB4, 0x70},  /* variant */
    {0x18, 0x60, 0x20},  /* variant */
    {0xE0, 0xC0, 0x80},  /* variant */
    {0x30, 0x74, 0x28},  /* variant */
    {0xB8, 0xCC, 0xD8},  /* variant */
    {0xD8, 0xB8, 0x70},  /* variant */
    {0x08, 0x24, 0x08},  /* variant */
    {0x18, 0x14, 0x28},  /* variant */
    {0xC0, 0xA0, 0x60},  /* variant */
    {0x20, 0x24, 0x30},  /* variant */
    {0x20, 0x10, 0x20},  /* variant */
    {0x20, 0x34, 0x10},  /* variant */
    {0x28, 0x30, 0x18},  /* variant */
    {0x4A, 0x28, 0x31},
    {0x30, 0x30, 0x48},  /* variant */
    {0x29, 0x08, 0x18},
    {0xD8, 0xC0, 0x80},  /* variant */
    {0x20, 0x28, 0x40},  /* variant */
    {0x28, 0x48, 0x18},  /* variant */
    {0x58, 0xA8, 0x18},  /* variant */
    {0xC0, 0x9C, 0x58},  /* variant */
    {0xA0, 0xB4, 0xC0},  /* variant */
    {0x28, 0x28, 0x30},  /* variant */
    {0xFF, 0x61, 0x62},
    {0x58, 0xAC, 0x18},  /* variant */
    {0xFF, 0xA5, 0x39},
    {0xA8, 0xBC, 0xC8},  /* variant */
    {0x80, 0x68, 0x20},  /* variant */
    {0x18, 0x14, 0x18},  /* variant */
    {0xA4, 0x48, 0x00},
    {0x5A, 0x30, 0x10},
    {0x38, 0x80, 0x28},  /* variant */
    {0xE8, 0x74, 0x18},  /* variant */
    {0x18, 0x3C, 0x10},  /* variant */
    {0xB0, 0xC4, 0xD0},  /* variant */
    {0x98, 0x60, 0x20},  /* variant */
    {0xA8, 0x88, 0x48},  /* variant */
    {0xA0, 0x80, 0x40},  /* variant */
    {0xFF, 0xEA, 0x4A},
    {0x78, 0x94, 0xA0},  /* variant */
    {0x28, 0x28, 0x28},  /* variant */
    {0xA0, 0xB0, 0xB8},  /* variant */
    {0xC0, 0x98, 0x58},  /* variant */
    {0x88, 0xA4, 0xB0},  /* variant */
    {0x39, 0x6D, 0x10},
    {0x98, 0x78, 0x38},  /* variant */
    {0x58, 0xB0, 0x18},  /* variant */
    {0x88, 0x88, 0x88},  /* variant */
    {0x38, 0x80, 0x18},  /* variant */
    {0x48, 0x48, 0x48},  /* variant */
    {0xB0, 0x90, 0x50},  /* variant */
    {0xB8, 0x98, 0x58},  /* variant */
    {0x28, 0x6C, 0x30},  /* variant */
    {0x60, 0xB4, 0x20},  /* variant */
    {0xB0, 0xC4, 0xC8},  /* variant */
    {0x88, 0x64, 0x28},  /* variant */
    {0xC8, 0xD8, 0xD8},  /* variant */
    {0x78, 0x8C, 0x98},  /* variant */
    {0x30, 0x74, 0x18},  /* variant */
    {0xA0, 0xA0, 0xA0},  /* variant */
    {0x90, 0xAC, 0xB8},  /* variant */
    {0x28, 0x40, 0x20},  /* variant */
    {0x48, 0x5C, 0x68},  /* variant */
    {0x58, 0xA8, 0x28},  /* variant */
    {0x58, 0x68, 0x70},  /* variant */
    {0x90, 0x6C, 0x30},  /* variant */
    {0x38, 0x7C, 0x28},  /* variant */
    {0x98, 0xA8, 0xB0},  /* variant */
    {0x50, 0x9C, 0x20},  /* variant */
    {0x88, 0x78, 0x40},  /* variant */
    {0x48, 0x94, 0x20},  /* variant */
    {0x60, 0x74, 0x80},  /* variant */
    {0xA8, 0xBC, 0xC0},  /* variant */
    {0x48, 0x48, 0x58},  /* variant */
    {0x40, 0x54, 0x60},  /* variant */
    {0x40, 0x58, 0x60},  /* variant */
    {0x6A, 0x9D, 0xC5},
    {0x80, 0x9C, 0xA8},  /* variant */
    {0x78, 0x54, 0x18},  /* variant */
    {0x70, 0x84, 0x90},  /* variant */
    {0x80, 0x5C, 0x20},  /* variant */
    {0x58, 0x70, 0x78},  /* variant */
    {0x60, 0x7C, 0x88},  /* variant */
    {0x40, 0x50, 0x58},  /* variant */
    {0x68, 0x80, 0x88},  /* variant */
    {0x20, 0x6C, 0x18},  /* variant */
    {0x50, 0x64, 0x70},  /* variant */
    {0xC0, 0xCC, 0xD0},  /* variant */
    {0x40, 0x3C, 0x28},  /* variant */
    {0xB8, 0x94, 0x58},  /* variant */
    {0x38, 0x48, 0x50},  /* variant */
    {0x30, 0x70, 0x28},  /* variant */
    {0x40, 0x80, 0x30},  /* variant */
    {0x38, 0x78, 0x30},  /* variant */
    {0x20, 0x68, 0x20},  /* variant */
    {0xA8, 0x84, 0x48},  /* variant */
    {0x80, 0x90, 0x98},  /* variant */
    {0x48, 0x90, 0x30},  /* variant */
    {0x30, 0x44, 0x48},  /* variant */
    {0x60, 0x64, 0x60},  /* variant */
    {0x58, 0x5C, 0x58},  /* variant */
    {0x90, 0x70, 0x40},  /* variant */
    {0x50, 0x50, 0x50},  /* variant */
    {0x90, 0xA0, 0xA8},  /* variant */
    {0x40, 0x8C, 0x30},  /* variant */
    {0x68, 0x48, 0x10},  /* variant */
    {0x78, 0x88, 0x98},  /* variant */
    {0x30, 0x50, 0x20},  /* variant */
    {0x48, 0x7C, 0x28},  /* variant */
    {0x28, 0x38, 0x40},  /* variant */
    {0x90, 0x90, 0x88},  /* variant */
    {0x60, 0x60, 0x60},  /* variant */
    {0x88, 0x98, 0xA0},  /* variant */
    {0x38, 0x64, 0x28},  /* variant */
    {0x58, 0x9C, 0x30},  /* variant */
    {0x70, 0x7C, 0x80},  /* variant */
    {0x38, 0x38, 0x38},  /* variant */
    {0x78, 0x7C, 0x78},  /* variant */
    {0x68, 0x6C, 0x68},  /* variant */
};

// ---------------------------------------------------------------- enemies and waves

enum { EK_WALKER, EK_RUNNER, EK_BRUTE, EK_BOMBER, EK_COUNT };
enum { EN_SPAWN, EN_MOVE };
enum { WP_GUN, WP_CANNON, WP_COUNT };
enum { ST_HELP, ST_ATTRACT, ST_INTRO, ST_PLAY, ST_WCLEAR, ST_CLEAR, ST_OVER };
#define TW_HELP_PAGES 2
enum { FX_EXPLODE, FX_MUZZLE, FX_RING, FX_BULLET };

// hp, speed (px/s of r), base damage, score, sprite frame size, walk-cycle frame rate
static const struct {
    float hp, speed, dmg;
    int score;
    uint8_t fw, fh, frames;
    float fps;
} KIND[EK_COUNT] = {
    [EK_WALKER] = {3.0f,  14.0f, 2.0f, 25, 16, 16, 4, 6.0f},
    [EK_RUNNER] = {1.0f,  26.0f, 1.0f, 10, 10, 10, 3, 12.0f},
    [EK_BRUTE]  = {9.0f,  8.0f,  4.0f, 60, 24, 24, 4, 3.5f},
    [EK_BOMBER] = {4.0f,  12.0f, 6.0f, 40, 14, 14, 4, 3.0f},
};

// Aim assist, the four levels of the pause-menu row: while playing, the enemy nearest
// the barrel line takes the wheel over inside `win` degrees, and the bearing settles
// on it with the easing time constant `tau` - a nudge at MIN, the wheel's word at MAX.
static const struct { float win, tau; } ASSIST[4] = {
    {3.0f,  0.60f},   // MIN
    {8.0f,  0.25f},   // LOW
    {15.0f, 0.12f},   // MID
    {25.0f, 0.06f},   // MAX
};
static const char *const ASSIST_NAME[4] = {"MIN", "LOW", "MID", "MAX"};

typedef struct {
    uint8_t n[EK_COUNT];   // how many of each kind
    float pause;           // seconds between spawns
} wave_t;

static const wave_t WAVES[] = {
    {{6, 0, 0, 0}, 1.8f},
    {{8, 3, 0, 0}, 1.4f},
    {{6, 6, 1, 0}, 1.2f},
    {{0, 8, 3, 2}, 1.1f},
    {{10, 6, 4, 3}, 1.1f},
};

#define N_WAVES ((int)(sizeof(WAVES) / sizeof(WAVES[0])))

// Six levels, one biome each: the same field and the same wave shape, harder every time.
typedef struct {
    const char *bg;
    const char *name;      // the biome's name, in the wave-1 banner
    const wave_t *waves;
    int n_waves;
} level_t;

static const level_t LEVELS[] = {
    {"bg_meadow.png", "MEADOW", WAVES, N_WAVES},
    {"bg_waste.png", "WASTE", WAVES, N_WAVES},
    {"bg_forest.png", "FOREST", WAVES, N_WAVES},
    {"bg_snow.png", "SNOW", WAVES, N_WAVES},
    {"bg_volcano.png", "VOLCANO", WAVES, N_WAVES},
    {"bg_night.png", "NIGHT", WAVES, N_WAVES},
};

#define N_LEVELS ((int)(sizeof(LEVELS) / sizeof(LEVELS[0])))

// ---------------------------------------------------------------- state

typedef struct {
    float r, th;       // world polar around the pivot, th in degrees
    float hp;
    float anim, weave;
    float flash;       // the one-frame white remap while this is over 0
    float t;           // spawn timer
    uint8_t kind, state;
} enemy_t;

// A supply drop that drifts in instead of an enemy: shoot it to take it, let it reach
// the line and it is wasted. kind: 0 the repair cross, 1 the shell crate.
typedef struct {
    float r, th;       // world polar around the pivot, th in degrees
    float anim;
    uint8_t kind;
} pickup_t;

typedef struct {
    float x, y, vx, vy, age, life;
    uint8_t col, kind, size;   // kind: 0 dot, 1 spark, 2 smoke
} particle_t;

typedef struct {
    float sx, sy, tx, ty;      // world pixels: muzzle -> impact
    float t, trail;
} projectile_t;

typedef struct {
    float x, y, age, life, a, b;   // meaning of a/b per kind
    uint8_t kind, col;
} fx_t;

typedef struct {
    float x, y, age;   // world pixels
    int val;
} popup_t;

static struct {
    tat_canvas_t *cv;
    tat_sheet_t *sh_bg[N_LEVELS];   // every biome stays resident once loaded
    tat_sheet_t *sh_barrel, *sh_icons;
    tat_sheet_t *sh_en[EK_COUNT];
    tat_sheet_t *sh_fx;
    uint8_t flash_map[256];   // identity, except every colour -> white: the hit flash

    // aim steering (gravity roll, the racer's wheel), and the aim it produces
    float grav_x, grav_y, grav_z;
    float roll;         // wheel angle, radians
    float roll0;        // the anchor: aim is measured from here
    bool reanchor;      // capture roll0 on the next frame
    float aim;          // degrees, -80..80

    uint8_t state;
    float st_t;
    uint8_t help_page;   // the welcome wizard's page, while state is ST_HELP
    uint8_t help_prev;   // the state the wizard returns to when it is done
    uint8_t help_seen;
    uint8_t wave, level;
    int score, best, best_level, hp;
    uint8_t weapon;
    uint8_t assist;     // the aim-assist level, 0..3, saved
    float heat, jam_t;
    uint8_t shells;
    float gun_cd, cannon_cd;
    float recoil, shake_t;
    bool firing, locked;

    enemy_t en[MAX_ENEMIES];
    int n_en;
    pickup_t pk[MAX_PICKUPS];
    int n_pk;
    particle_t part[MAX_PART];
    int n_part;
    projectile_t proj[MAX_PROJ];
    int n_proj;
    fx_t fx[MAX_FX];
    int n_fx;
    popup_t pop[MAX_POP];
    int n_pop;

    uint8_t queue[MAX_QUEUE];
    int qi, qn;
    float spawn_t;

#ifdef TOWER_AUTOPLAY
    bool auto_hold;
#endif
} g;

// ---------------------------------------------------------------- small maths

static float wrap180(float a)
{
    while (a > 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// ---------------------------------------------------------------- sound

static void tone1(float f0, float f1, int ms, int wave, float vol, int delay)
{
    const tat_tone_t t = {.f0 = f0, .f1 = f1, .ms = (uint16_t)ms, .wave = (uint8_t)wave,
                          .volume = vol, .delay_ms = (uint16_t)delay};
    T->tone(&t);
}

static void sfx_gun(void) { tone1(520, 180, 50, TAT_SQUARE, 0.5f, 0); }
static void sfx_cannon(void)
{
    tone1(110, 40, 180, TAT_TRIANGLE, 0.8f, 0);
    tone1(90, 60, 120, TAT_NOISE, 0.3f, 0);
}
static void sfx_explosion(void)
{
    // Noise burst over a triangle body: squares read louder than noise at the same
    // peak, so the blast needs the extra layer to stay the loudest event in the mix.
    tone1(400, 80, 220, TAT_NOISE, 0.9f, 0);
    tone1(100, 45, 180, TAT_TRIANGLE, 0.75f, 0);
}
static void sfx_hit(bool heavy) { tone1(heavy ? 700 : 900, 0, 30, TAT_SQUARE, 0.3f, 0); }
static void sfx_base_hit(void) { tone1(150, 70, 300, TAT_SQUARE, 0.5f, 0); }
static void sfx_spawn(void) { tone1(200, 600, 120, TAT_TRIANGLE, 0.25f, 0); }
static void sfx_select(void) { tone1(1000, 0, 25, TAT_SQUARE, 0.35f, 0); }
static void sfx_empty(void) { tone1(200, 0, 30, TAT_SQUARE, 0.3f, 0); }
static void sfx_overheat(void) { tone1(500, 200, 250, TAT_NOISE, 0.4f, 0); }
static void sfx_wave_clear(void)
{
    tone1(523, 0, 120, TAT_TRIANGLE, 0.5f, 0);
    tone1(659, 0, 120, TAT_TRIANGLE, 0.5f, 120);
    tone1(784, 0, 160, TAT_TRIANGLE, 0.5f, 240);
}
static void sfx_level_clear(void)
{
    tone1(523, 0, 140, TAT_TRIANGLE, 0.6f, 0);
    tone1(659, 0, 140, TAT_TRIANGLE, 0.6f, 140);
    tone1(784, 0, 140, TAT_TRIANGLE, 0.6f, 280);
    tone1(1046, 0, 260, TAT_TRIANGLE, 0.6f, 420);
}
static void sfx_game_over(void)
{
    tone1(392, 0, 200, TAT_SQUARE, 0.45f, 0);
    tone1(262, 0, 200, TAT_SQUARE, 0.45f, 200);
    tone1(196, 0, 400, TAT_SQUARE, 0.45f, 400);
}

// ---------------------------------------------------------------- steering
// The racer's wheel: low-pass the gravity vector to take out hand tremor, then read the
// wheel angle from it. Turning the watch steers the barrel; a rightward turn raises the
// aim. Lying flat there is no "down" to read, so the last angle holds.

static void update_steering(const tat_input_t *in, float dt)
{
    const float k = 1.0f - expf(-dt / 0.12f);
    g.grav_x += (in->tilt.ax - g.grav_x) * k;
    g.grav_y += (in->tilt.ay - g.grav_y) * k;
    g.grav_z += (in->tilt.az - g.grav_z) * k;
    if (g.grav_x * g.grav_x + g.grav_y * g.grav_y > 0.09f)
        g.roll = atan2f(g.grav_x, g.grav_y);

    // Dead zone for small corrections, full authority at the ends, and aim eases toward
    // the wheel angle rather than snapping to it. The anchor (roll0) is the position the
    // last recenter captured: aim is the offset from it, not the absolute wheel angle.
    float s = (g.roll - g.roll0) / (FULL_AIM / T->tilt_sensitivity());
    const float dead = 0.06f;
    s = fabsf(s) < dead ? 0.0f : (s - copysignf(dead, s)) / (1.0f - dead);
    s = clampf(s, -1.0f, 1.0f);
    s = 0.65f * s + 0.35f * s * fabsf(s);
    g.aim += (s * AIM_MAX - g.aim) * (1.0f - expf(-dt / 0.08f));
}

// ---------------------------------------------------------------- world geometry

// How far the safe circle reaches along a bearing from the pivot: solve
// |pivot + r*dir - centre| = R_SAFE for r. The pivot sits 48 px below the centre, so
// straight up the field is long and to the sides it is short - enemies spawn on that
// boundary, minus a margin, never outside the visible circle.
static float spawn_r(float th_deg)
{
    const float c = cosf(th_deg * DEG) * (PIVOT_Y - CC);   // 48 at the fixed pivot
    return c + sqrtf(c * c + R_SAFE * R_SAFE - (PIVOT_Y - CC) * (PIVOT_Y - CC));
}

// A world polar point -> world canvas pixels. The picture is drawn upright; keeping it
// still under the turning hand is the presentation's job (canvas_present_rotated).
static void polar_to_world(float th_deg, float r, float *wx, float *wy)
{
    const float a = th_deg * DEG;
    *wx = PIVOT_X + r * sinf(a);
    *wy = PIVOT_Y - r * cosf(a);
}

static void w2s(float wx, float wy, float *sx, float *sy)
{
    *sx = wx;
    *sy = wy;
}

static float barrel_screen_angle(void) { return g.aim; }

// ---------------------------------------------------------------- pools

static void part_add(float x, float y, float vx, float vy, float life, uint8_t col, uint8_t kind,
                     uint8_t size)
{
    particle_t *p = NULL;
    for (int i = 0; i < g.n_part; i++) {
        if (g.part[i].age >= g.part[i].life) {
            p = &g.part[i];
            break;
        }
    }
    if (!p) {
        if (g.n_part < MAX_PART) p = &g.part[g.n_part++];
        else return;   // full and nothing dead: drop the new one, the oldest matters more
    }
    p->x = x;
    p->y = y;
    p->vx = vx;
    p->vy = vy;
    p->age = 0;
    p->life = life;
    p->col = col;
    p->kind = kind;
    p->size = size;
}

static void fx_add(uint8_t kind, float x, float y, float a, float b, float life, uint8_t col)
{
    fx_t *f = NULL;
    for (int i = 0; i < g.n_fx; i++) {
        if (g.fx[i].age >= g.fx[i].life) {
            f = &g.fx[i];
            break;
        }
    }
    if (!f) {
        if (g.n_fx < MAX_FX) f = &g.fx[g.n_fx++];
        else return;
    }
    f->kind = kind;
    f->x = x;
    f->y = y;
    f->a = a;
    f->b = b;
    f->age = 0;
    f->life = life;
    f->col = col;
}

static void pop_add(float wx, float wy, int val)
{
    popup_t *p = NULL;
    for (int i = 0; i < g.n_pop; i++) {
        if (g.pop[i].age >= 0.7f) {
            p = &g.pop[i];
            break;
        }
    }
    if (!p) {
        if (g.n_pop < MAX_POP) p = &g.pop[g.n_pop++];
        else return;
    }
    p->x = wx;
    p->y = wy;
    p->age = 0;
    p->val = val;
}

static void clear_pools(void)
{
    g.n_en = g.n_pk = g.n_part = g.n_proj = g.n_fx = g.n_pop = 0;
    g.qi = g.qn = 0;
}

// ---------------------------------------------------------------- enemies

static void en_remove(int i) { g.en[i] = g.en[--g.n_en]; }

static void death_particles(float wx, float wy, uint8_t kind)
{
    // The type's own colours: carapace for the soft ones, steel and visor for the brute,
    // a puff of shell dust for the ember - it just crawls, it does not burst.
    static const uint8_t DUST[EK_COUNT][2] = {
        {I_EN, I_EN_L}, {I_EN_L, I_EN_P}, {I_METAL_L, I_CYAN}, {I_SMOKE_D, I_KHAKI},
    };
    const int n = 8 + (int)(T->random() % 5);
    for (int i = 0; i < n; i++) {
        const float a = (float)(T->random() % 628) * 0.01f;
        const float sp = 20.0f + (float)(T->random() % 40);
        part_add(wx, wy, sinf(a) * sp, -cosf(a) * sp, 0.35f + (float)(T->random() % 10) * 0.01f,
                 DUST[kind][T->random() % 2], 0, 1 + (T->random() % 2));
    }
}

static void kill_enemy(int i)
{
    enemy_t *e = &g.en[i];
    float wx, wy;
    polar_to_world(e->th, e->r, &wx, &wy);
    g.score += KIND[e->kind].score;
    pop_add(wx, wy, KIND[e->kind].score);
    death_particles(wx, wy, e->kind);
    // A brute's plating yields a shell: the cannon feeds on armour.
    if (e->kind == EK_BRUTE && g.shells < CANNON_SHELLS) g.shells++;
    T->log("enemy down: kind=%d score=%d", e->kind, g.score);
    en_remove(i);
}

static void damage_enemy(int i, float dmg, bool sound)
{
    enemy_t *e = &g.en[i];
    if (sound) sfx_hit(e->kind == EK_BRUTE);   // the killing shot sounds too; AoE stays quiet
    e->hp -= dmg;
    e->flash = 0.12f;   // long enough to read as a white blink at the watch's frame rate
    if (e->hp <= 0) {
        kill_enemy(i);
    } else {
        float wx, wy;
        polar_to_world(e->th, e->r, &wx, &wy);
        for (int k = 0; k < 5; k++) {
            const float a = (float)(T->random() % 628) * 0.01f;
            const float sp = 30.0f + (float)(T->random() % 40);
            part_add(wx, wy, sinf(a) * sp, -cosf(a) * sp, 0.25f,
                     (T->random() % 2) ? I_WHITE : I_YELLOW, 1, 1);
        }
    }
}

static void hit_base(const enemy_t *e)
{
    g.hp -= (int)KIND[e->kind].dmg;
    g.shake_t = 0.15f;
    fx_add(FX_RING, PIVOT_X, PIVOT_Y, 16, 24, 0.25f, I_ALARM);
    sfx_base_hit();
    T->log("base hit: hp=%d", g.hp);
    if (g.hp <= 0) {
        g.hp = 0;
        if (g.score > g.best) {
            g.best = g.score;
            T->save_set("best", g.best);
        }
        if (g.level + 1 > g.best_level) {
            g.best_level = g.level + 1;
            T->save_set("level", g.best_level);
        }
        g.state = ST_OVER;
        g.st_t = 0;
        sfx_game_over();
#ifdef TOWER_AUTOPLAY
        T->log("autoplay: GAME OVER wave=%d score=%d", g.wave + 1, g.score);
#endif
    }
}

static void enemies_update(float dt)
{
    for (int i = 0; i < g.n_en; i++) {
        enemy_t *e = &g.en[i];
        if (e->flash > 0) e->flash -= dt;
        if (e->state == EN_SPAWN) {
            e->t -= dt;
            if (e->t <= 0) e->state = EN_MOVE;
            continue;
        }
        e->anim += dt;
        // Speeds up near the line (the bomber's whole threat), weaves slightly (walker).
        float spd = KIND[e->kind].speed;
        if (e->kind == EK_BOMBER && e->r < 48.0f) spd *= 1.75f;
        if (e->kind == EK_WALKER) e->th += sinf(e->weave * 2.2f) * 5.0f * dt;
        e->weave += dt;
        e->r -= spd * dt;
        if (e->r <= R_RING) {
            hit_base(e);
            en_remove(i);
            i--;   // the last enemy moved into the hole; look at it again
        }
    }
}

// ---------------------------------------------------------------- weapons

// The enemy nearest the barrel line within the window (the gun's aim sign), ties going
// to whichever is closest to the base. Spawn-ripple enemies are not there yet.
static int find_target(float window_deg)
{
    int best = -1;
    float best_err = window_deg, best_r = 1e9f;
    for (int i = 0; i < g.n_en; i++) {
        const enemy_t *e = &g.en[i];
        if (e->state != EN_MOVE) continue;
        const float err = fabsf(wrap180(e->th - g.aim));
        if (err > window_deg) continue;
        if (err < best_err - 0.01f || (err < best_err + 0.01f && e->r < best_r)) {
            best = i;
            best_err = err;
            best_r = e->r;
        }
    }
    return best;
}

static void muzzle_world(float *wx, float *wy)
{
    polar_to_world(g.aim, MUZZLE_R, wx, wy);   // the barrel sprite's brake, on the aim
}

static void collect_pickup(int i);   // the supply drops are defined below with their pool
static int pickup_on_line(float window_deg);
static int find_pickup(float window_deg);

static void fire_gun(void)
{
    g.gun_cd += GUN_RATE;
    g.heat += 1.0f;
    g.recoil = 0.1f;
    sfx_gun();

    float mx, my;
    muzzle_world(&mx, &my);
    float msx, msy;
    w2s(mx, my, &msx, &msy);
    fx_add(FX_MUZZLE, msx, msy, 0, 0, 0.09f, 0);

    const int t = find_target(5.0f);
    float tx, ty;
    if (t >= 0) {
        polar_to_world(g.en[t].th, g.en[t].r, &tx, &ty);
    } else {
        polar_to_world(g.aim, spawn_r(g.aim) - SPAWN_MARGIN, &tx, &ty);
    }
    float tsx, tsy;
    w2s(tx, ty, &tsx, &tsy);
    fx_add(FX_BULLET, msx, msy, tsx, tsy, BULLET_S, I_YELLOW);

    if (t >= 0) {
        damage_enemy(t, g.en[t].kind == EK_BRUTE ? 0.5f : 1.0f, true);
    } else {
        // Nothing to shoot on the bearing: the shot takes a supply drop if one drifts there.
        const int pk = pickup_on_line(5.0f);
        if (pk >= 0) collect_pickup(pk);
    }

    // The barrel jams after GUN_HEAT quick shots and rests for a second.
    if (g.heat >= GUN_HEAT) {
        g.jam_t = GUN_JAM_S;
        sfx_overheat();
        T->log("gun jammed");
    }
}

static void explosion(float wx, float wy)
{
    fx_add(FX_EXPLODE, wx, wy, 0, 0, 0.30f, 0);
    fx_add(FX_RING, wx, wy, 4, BLAST_R, 0.25f, I_FIRE);
    for (int i = 0; i < 6; i++) {
        const float a = (float)(T->random() % 628) * 0.01f;
        const float sp = 40.0f + (float)(T->random() % 50);
        part_add(wx, wy, sinf(a) * sp, -cosf(a) * sp, 0.4f, (T->random() % 2) ? I_FIRE : I_ORANGE, 0,
                 2);
    }
    for (int i = 0; i < 3; i++) {
        const float a = (float)(T->random() % 628) * 0.01f;
        part_add(wx + sinf(a) * 4, wy - cosf(a) * 4, sinf(a) * 8, -cosf(a) * 8, 0.7f, I_STEEL_L, 2,
                 2);
    }
    sfx_explosion();
    // Damage falls from 6 at the centre to 2 at the edge of the blast. Step back one
    // slot only when the blast killed: kill_enemy swaps the last enemy into the hole,
    // and stepping back after a surviving enemy would hit it twice in one frame.
    for (int i = 0; i < g.n_en; i++) {
        enemy_t *e = &g.en[i];
        if (e->state != EN_MOVE) continue;
        float ex, ey;
        polar_to_world(e->th, e->r, &ex, &ey);
        const float dx = ex - wx, dy = ey - wy;
        const float d = sqrtf(dx * dx + dy * dy);
        if (d > BLAST_R) continue;
        const float dmg = clampf(6.0f - 4.0f * d / BLAST_R, 2.0f, 6.0f);
        damage_enemy(i, dmg, false);
        if (e->hp <= 0) i--;
    }
    // The blast also opens any supply drop caught in it.
    for (int i = 0; i < g.n_pk; i++) {
        float px, py;
        polar_to_world(g.pk[i].th, g.pk[i].r, &px, &py);
        const float dx = px - wx, dy = py - wy;
        if (dx * dx + dy * dy <= BLAST_R * BLAST_R) {
            collect_pickup(i);
            i--;   // the last drop moved into the hole; look at it again
        }
    }
}

static void fire_cannon(int target)
{
    // The reload is the shell's flight: the next shell goes out the moment this one
    // lands, even while the blast is still on the screen.
    g.cannon_cd = SHELL_FLIGHT_S;
    g.shells--;
    g.recoil = 0.1f;
    sfx_cannon();

    float mx, my;
    muzzle_world(&mx, &my);
    float tx, ty;
    if (target >= 0) {
        polar_to_world(g.en[target].th, g.en[target].r, &tx, &ty);
    } else {
        // No enemy on the bearing: the shell lands on what the aim locked - a supply
        // drop where it drifts, the rim where nothing is - not past it at the rim.
        const int p = find_pickup(8.0f);
        if (p >= 0) polar_to_world(g.pk[p].th, g.pk[p].r, &tx, &ty);
        else polar_to_world(g.aim, spawn_r(g.aim) - SPAWN_MARGIN, &tx, &ty);
    }

    if (g.n_proj < MAX_PROJ) {
        projectile_t *p = &g.proj[g.n_proj++];
        p->sx = mx;
        p->sy = my;
        p->tx = tx;
        p->ty = ty;
        p->t = 0;
        p->trail = 0;
    }
}

// ---------------------------------------------------------------- waves and levels

// The current wave: the level's table entry with the level's scaling applied. A level
// turns the shared wave shape harder - more of every kind, faster spawns - so the same
// five waves carry all six biomes.
static wave_t cur_wave;

static void build_wave(int idx)
{
    const wave_t *w = &LEVELS[g.level].waves[idx];
    const int mul = 10 + 2 * (int)g.level;   // x1.0 .. x2.0 over the six levels
    for (int k = 0; k < EK_COUNT; k++) cur_wave.n[k] = (w->n[k] * mul + 9) / 10;
    cur_wave.pause = w->pause * (10 - (int)g.level) / 10.0f;
}

static void start_wave(int idx)
{
    g.wave = (uint8_t)idx;
    build_wave(idx);
    g.qn = 0;
    for (int k = 0; k < EK_COUNT; k++)
        for (int c = 0; c < cur_wave.n[k]; c++)
            if (g.qn < MAX_QUEUE) g.queue[g.qn++] = (uint8_t)k;
    // Shuffle the queue so the composition arrives in a different order every run.
    for (int i = g.qn - 1; i > 0; i--) {
        const int j = (int)(T->random() % (uint32_t)(i + 1));
        const uint8_t t = g.queue[i];
        g.queue[i] = g.queue[j];
        g.queue[j] = t;
    }
    g.qi = 0;
    g.spawn_t = 0.4f;
    g.shells = CANNON_SHELLS;
    g.heat = 0;           // every wave starts with a cool barrel: a wave spent overheated
    g.jam_t = 0;          // must not carry the jam into the next one
    g.gun_cd = 0;
    g.cannon_cd = 0;
    g.state = ST_INTRO;
    g.st_t = 0;
    g.reanchor = true;   // the hand does not sit at neutral; each wave starts from a fresh anchor
    T->log("level %d wave %d: %d enemies, %.1f s pause", g.level + 1, idx + 1, g.qn, cur_wave.pause);
}

static void start_level(void)
{
    clear_pools();
    g.level = 0;
    g.score = 0;
    g.hp = 20;
    g.weapon = WP_GUN;
    g.heat = 0;
    g.jam_t = 0;
    g.gun_cd = 0;
    g.cannon_cd = 0;
    start_wave(0);
}

// The run continues: the score and the gun carry over, the line gets a breath of repair.
static void next_level(void)
{
    clear_pools();
    g.level++;
    g.hp += 10;
    if (g.hp > 20) g.hp = 20;
    g.heat = 0;
    g.jam_t = 0;
    if (g.level + 1 > g.best_level) {
        g.best_level = g.level + 1;
        T->save_set("level", g.best_level);
    }
    start_wave(0);
}

static void to_attract(void)
{
    clear_pools();
    g.state = ST_ATTRACT;
    g.st_t = 0;
    g.reanchor = true;
}

static void spawn_enemy(uint8_t kind)
{
    if (g.n_en >= MAX_ENEMIES) return;   // decided before it can happen: a wave holds 23
    enemy_t *e = &g.en[g.n_en++];
    const float th = (float)(T->random() % 1561) * 0.1f - 78.0f;
    e->kind = kind;
    e->th = th;
    e->r = spawn_r(th) - SPAWN_MARGIN;
    e->hp = KIND[kind].hp;
    e->anim = 0;
    e->weave = (float)(T->random() % 628) * 0.01f;
    e->flash = 0;
    e->t = 0.3f;
    e->state = EN_SPAWN;
    float wx, wy;
    polar_to_world(th, e->r, &wx, &wy);
    fx_add(FX_RING, wx, wy, 2, 8, 0.3f, I_PALE);
    sfx_spawn();
    T->log("spawn kind=%d th=%.0f r=%.0f", kind, th, e->r);
}

// ---------------------------------------------------------------- supply drops

// What the line actually lacks: 0 the repair cross, 1 the shell crate, 2 nothing -
// a drop only drifts in when there is something to refill, and both lacking, even odds.
static uint8_t pickup_kind_needed(void)
{
    const bool hp_low = g.hp < 20;
    const bool shells_low = g.shells < CANNON_SHELLS;
    if (hp_low && shells_low) return (uint8_t)(T->random() % 2);
    if (hp_low) return 0;
    if (shells_low) return 1;
    return 2;
}

static void spawn_pickup(uint8_t kind)
{
    pickup_t *p = &g.pk[g.n_pk++];
    p->th = (float)(T->random() % 1561) * 0.1f - 78.0f;
    p->r = spawn_r(p->th) - SPAWN_MARGIN;
    p->anim = 0;
    p->kind = kind;
    T->log("pickup kind=%d th=%.0f", p->kind, p->th);
}

static void collect_pickup(int i)
{
    const pickup_t *p = &g.pk[i];
    float wx, wy;
    polar_to_world(p->th, p->r, &wx, &wy);
    if (p->kind == 0) {
        g.hp += PICKUP_HP;
        if (g.hp > 20) g.hp = 20;
        pop_add(wx, wy, PICKUP_HP);
    } else {
        g.shells += PICKUP_SHELLS;
        if (g.shells > CANNON_SHELLS) g.shells = CANNON_SHELLS;
        pop_add(wx, wy, PICKUP_SHELLS);
    }
    fx_add(FX_RING, wx, wy, 4, 10, 0.3f, I_LEAF);
    sfx_select();
    T->log("pickup taken: kind=%d hp=%d shells=%d", p->kind, g.hp, g.shells);
    g.pk[i] = g.pk[--g.n_pk];
}

static void pickups_update(float dt)
{
    for (int i = 0; i < g.n_pk; i++) {
        pickup_t *p = &g.pk[i];
        p->anim += dt;
        p->r -= PICKUP_SPEED * dt;
        if (p->r <= R_RING) {
            float wx, wy;
            polar_to_world(p->th, R_RING, &wx, &wy);
            fx_add(FX_RING, wx, wy, 4, 9, 0.25f, I_LEAF);   // wasted: it reached the line
            g.pk[i] = g.pk[--g.n_pk];
            i--;
        }
    }
}

// A pickup under the shot's bearing within its window: the gun takes what the bullet
// would have flown over.
static int pickup_on_line(float window_deg)
{
    for (int i = 0; i < g.n_pk; i++)
        if (fabsf(wrap180(g.pk[i].th - g.aim)) <= window_deg) return i;
    return -1;
}

// The nearest-to-the-line drop under the bearing: the aim treats a supply drop as a
// target too, so the cross rides onto it the same way it rides onto an enemy.
static int find_pickup(float window_deg)
{
    int best = -1;
    float best_r = 1e9f;
    for (int i = 0; i < g.n_pk; i++) {
        const pickup_t *p = &g.pk[i];
        if (fabsf(wrap180(p->th - g.aim)) > window_deg) continue;
        if (p->r < best_r) {
            best = i;
            best_r = p->r;
        }
    }
    return best;
}

static void spawning_update(float dt)
{
    if (g.qi >= g.qn) return;
    g.spawn_t -= dt;
    if (g.spawn_t <= 0) {
        // Every few spawns a supply drop drifts in instead of a foe - but only a drop the
        // line can use: repairs only with a HP deficit, shells only with a shell deficit.
        const uint8_t kind = pickup_kind_needed();
        if ((T->random() % 100) < PICKUP_CHANCE && kind != 2 && g.n_pk < MAX_PICKUPS) {
            spawn_pickup(kind);
            if (g.qi < g.qn) g.qi++;   // the drop takes this tick's foe's place
        } else {
            spawn_enemy(g.queue[g.qi++]);
        }
        g.spawn_t += cur_wave.pause;
    }
}

static void projectiles_update(float dt)
{
    for (int i = 0; i < g.n_proj; i++) {
        projectile_t *p = &g.proj[i];
        p->t += dt;
        p->trail -= dt;
        if (p->trail <= 0) {
            p->trail = 0.04f;
            const float k = p->t / SHELL_FLIGHT_S;
            const float x = p->sx + (p->tx - p->sx) * k;
            const float y = p->sy + (p->ty - p->sy) * k;
            part_add(x, y, 0, 0, 0.3f, I_FIRE, 2, 1);
        }
        if (p->t >= SHELL_FLIGHT_S) {
            explosion(p->tx, p->ty);
            g.proj[i] = g.proj[--g.n_proj];
            i--;
        }
    }
}

static void pools_update(float dt)
{
    for (int i = 0; i < g.n_part; i++) {
        particle_t *p = &g.part[i];
        p->age += dt;
        if (p->age >= p->life) continue;
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        const float k = 1.0f - 3.0f * dt;   // everything skids to a stop: no gravity here
        p->vx *= k;
        p->vy *= k;
    }
    for (int i = 0; i < g.n_fx; i++) g.fx[i].age += dt;
    for (int i = 0; i < g.n_pop; i++) g.pop[i].age += dt;
    if (g.recoil > 0) g.recoil -= dt;
    if (g.shake_t > 0) g.shake_t -= dt;
}

// ---------------------------------------------------------------- autoplay (tests)
// Scripts a whole level in the emulator: the aim tracks the most urgent enemy, the gun
// covers the swarm and the cannon takes armour. TOWER_AUTOPLAY_NOFIRE is the loss path.

#ifdef TOWER_AUTOPLAY
static bool autoplay_nofire(void)
{
#ifdef TOWER_AUTOPLAY_NOFIRE
    return true;
#else
    return false;
#endif
}

static void auto_pilot(void)
{
    int tgt = -1;
    for (int i = 0; i < g.n_en; i++) {
        const enemy_t *e = &g.en[i];
        if (e->state != EN_MOVE) continue;
        if (tgt < 0 || e->r < g.en[tgt].r) tgt = i;
    }
    if (tgt < 0) {
        g.aim += (0.0f - g.aim) * 0.2f;
        return;
    }
    const enemy_t *e = &g.en[tgt];
    g.aim = clampf(g.aim + wrap180(e->th - g.aim), -AIM_MAX, AIM_MAX);

    // Cannon for armour, gun for everything else - and exercise the switch.
    int brute = -1;
    for (int i = 0; i < g.n_en; i++) {
        const enemy_t *o = &g.en[i];
        if (o->kind == EK_BRUTE && o->state == EN_MOVE) brute = i;
    }
    const float err = fabsf(wrap180(e->th - g.aim));
    if (brute >= 0 && g.shells > 0 && fabsf(wrap180(g.en[brute].th - g.aim)) <= 8.0f) {
        g.weapon = WP_CANNON;
        if (g.cannon_cd <= 0 && !autoplay_nofire()) fire_cannon(brute);
    } else {
        g.weapon = WP_GUN;
        if (g.gun_cd <= 0 && g.jam_t <= 0 && err <= 5.0f && !autoplay_nofire()) fire_gun();
    }
}
#endif

// ---------------------------------------------------------------- input and states

static void wave_cleared(void)
{
    const int bonus = 100 * (g.wave + 1);
    g.score += bonus;
    g.state = ST_WCLEAR;
    g.st_t = 0;
    sfx_wave_clear();
    T->log("wave %d clear, bonus %d, score %d", g.wave + 1, bonus, g.score);
#ifdef TOWER_AUTOPLAY
    T->log("autoplay: wave %d clear score=%d hp=%d shells=%d", g.wave + 1, g.score, g.hp, g.shells);
#endif
}

static void level_cleared(void)
{
    if (g.score > g.best) {
        g.best = g.score;
        T->save_set("best", g.best);
    }
    g.state = ST_CLEAR;
    g.st_t = 0;
    sfx_level_clear();
#ifdef TOWER_AUTOPLAY
    T->log("autoplay: LEVEL CLEAR level=%d score=%d", g.level + 1, g.score);
#endif
}

// The welcome wizard: a first launch reads it between the attract tap and the first
// wave, and the pause menu's HOW TO PLAY row opens it over the frozen game.
static void help_open(int from)
{
    g.help_prev = (uint8_t)from;
    g.help_page = 0;
    g.state = ST_HELP;
    g.st_t = 0;
    T->log("screen=tower_help");
}

static void help_done(void)
{
    if (!g.help_seen) {
        g.help_seen = 1;
        T->save_set("help1", 1);
    }
    if (g.help_prev == ST_ATTRACT) {
        start_level();   // the tap that opened it meant "play"
        return;
    }
    g.state = g.help_prev;
    g.st_t = 0;
}

static void tw_update(float dt)
{
    if (!g.cv) return;
    if (dt > 1.0f / 20) dt = 1.0f / 20;

    if (T->menu_is_open()) {
        switch (T->menu_update()) {
        case 0: T->menu_toggle_sound(); break;
        case 1:
            g.assist = (uint8_t)((g.assist + 1) % 4);
            T->save_set("assist", g.assist);
            T->log("aim assist: %s", ASSIST_NAME[g.assist]);
            break;
        case 2:
            start_level();
            T->menu_close();
            break;
        case 3:
            T->menu_close();
            help_open(g.state);
            break;
        }
        return;
    }

    const tat_input_t *in = T->input();
    const tat_gestures_t *ges = T->gestures();

    update_steering(in, dt);
    // Aim assist speaks after the steering has: inside the level's window the nearest
    // enemy pulls the bearing, easing toward it on the level's time constant. A supply
    // drop counts as a target too, but only when no enemy is in the window - threats
    // first, refills second.
    if (g.state == ST_PLAY && g.assist < 4) {
        int t = find_target(ASSIST[g.assist].win);
        float tgt_th;
        if (t >= 0) {
            tgt_th = g.en[t].th;
        } else {
            const int p = find_pickup(ASSIST[g.assist].win);
            if (p < 0) tgt_th = g.aim;
            else tgt_th = g.pk[p].th;
        }
        if (tgt_th != g.aim)
            g.aim += wrap180(tgt_th - g.aim) * (1.0f - expf(-dt / ASSIST[g.assist].tau));
    }
    if (g.reanchor) {
        g.roll0 = g.roll;
        g.reanchor = false;
    }

    if (ges->swipe_left) {
        T->menu_open();
        return;
    }
    if (in->clicked & TAT_BTN_B) {
        // PWR switches weapons: gun and cannon alternate. No shot goes out with it.
        g.weapon = (uint8_t)(g.weapon == WP_GUN ? WP_CANNON : WP_GUN);
        sfx_select();
    }

    // A tap or a hold anywhere fires - the base panel no longer takes the touch for
    // itself, so the rack is display-only and the whole screen is the trigger. The
    // top fifth of the screen is the one exception: a tap there recenters instead.
    const tat_touch_t *tc = &in->touch;
    if (tc->pressed) {
        if (tc->y < TAT_SCREEN / 5) {
            // The current turn position becomes "straight ahead" again.
            g.reanchor = true;
            sfx_select();
        } else {
            g.firing = true;
            // An empty cannon answers with a dry click instead of a shell.
            if (g.state == ST_PLAY && g.weapon == WP_CANNON && g.shells == 0) sfx_empty();
        }
    }
    if (g.firing && (!tc->down || tc->released)) g.firing = false;

    switch (g.state) {
    case ST_HELP:
        g.st_t += dt;
        if (ges->swipe_right) {
            if (g.help_page > 0) g.help_page--;
        } else if (ges->tap && g.st_t >= 0.25f) {
            if (++g.help_page >= TW_HELP_PAGES) help_done();
            else g.st_t = 0;
        }
        break;

    case ST_ATTRACT:
        if (ges->tap) {
            if (!g.help_seen) help_open(ST_ATTRACT);
            else start_level();
        }
        break;

    case ST_INTRO:
        g.st_t += dt;
        if (g.st_t >= 1.4f) {
            g.state = ST_PLAY;
            g.spawn_t = 0.4f;
        }
        break;

    case ST_PLAY: {
#ifdef TOWER_AUTOPLAY
        auto_pilot();
#endif
        spawning_update(dt);
        enemies_update(dt);
        pickups_update(dt);
        projectiles_update(dt);

        // Cooldowns tick every play frame; heat only recovers while not firing.
        if (g.gun_cd > 0) g.gun_cd -= dt;
        if (g.cannon_cd > 0) g.cannon_cd -= dt;
        if (g.jam_t > 0) {
            g.jam_t -= dt;
            if (g.jam_t <= 0) g.heat = 0;
        } else if (!g.firing && g.heat > 0) {
            g.heat = g.heat - GUN_COOL * dt > 0 ? g.heat - GUN_COOL * dt : 0;
        }

        if (g.firing && g.state == ST_PLAY) {
            if (g.weapon == WP_GUN) {
                if (g.jam_t <= 0 && g.gun_cd <= 0) fire_gun();
            } else if (g.cannon_cd <= 0 && g.shells > 0) {
                fire_cannon(find_target(8.0f));
            }
        }

        if (g.qi >= g.qn && g.n_en == 0) wave_cleared();
        break;
    }

    case ST_WCLEAR:
        g.st_t += dt;
        if (g.st_t >= 1.4f) {
            if (g.wave + 1 >= N_WAVES) level_cleared();
            else start_wave(g.wave + 1);
        }
        break;

    case ST_CLEAR:
        g.st_t += dt;
        if (g.st_t > 0.6f && ges->tap) {
            if (g.level + 1 >= N_LEVELS) to_attract();   // the last biome held: the run is over
            else next_level();
        }
        break;

    case ST_OVER:
        g.st_t += dt;
        if (g.st_t > 0.6f && ges->tap) to_attract();
        break;
    }

    pools_update(dt);
}

// ---------------------------------------------------------------- drawing

static void blit(tat_sheet_t *s, int frame, int cx, int cy, bool flip, const uint8_t *remap)
{
    if (!s) return;
    int sw, sh, fw, fh;
    T->sheet_info(s, &sw, &sh, &fw, &fh);
    const uint8_t *px = T->sheet_pixels(s);
    if (!px) return;
    const int cols = sw / fw;
    const int fx = (frame % cols) * fw, fy = (frame / cols) * fh;
    const int x0 = cx - fw / 2, y0 = cy - fh / 2;
    uint8_t *dst = T->canvas_pixels(g.cv);
    for (int r = 0; r < fh; r++) {
        const int yy = y0 + r;
        if (yy < 0 || yy >= CW) continue;
        uint8_t *drow = dst + yy * CW;
        const uint8_t *srow = px + (fy + r) * sw + fx;
        for (int c = 0; c < fw; c++) {
            const int xx = x0 + c;
            if (xx < 0 || xx >= CW) continue;
            const int sc = flip ? fw - 1 - c : c;
            const uint8_t v = srow[sc];
            if (v) drow[xx] = remap ? remap[v] : v;
        }
    }
}

// A rotated blit: the frame turns about its centre by angle_deg so that what points up in the
// sheet (the barrel's muzzle) points along the screen bearing - the direction (sin a, -cos a)
// the rest of the drawing measures bearings with; what points down in the sheet (an enemy's
// head) points the opposite way. Nearest pixel: the rotated source pixel under the destination
// one, rounded, so the sprite keeps its centring; index 0 stays transparent.
static void blit_rot(tat_sheet_t *s, int frame, int cx, int cy, float angle_deg, const uint8_t *remap)
{
    if (!s) return;
    int sw, sh, fw, fh;
    T->sheet_info(s, &sw, &sh, &fw, &fh);
    const uint8_t *px = T->sheet_pixels(s);
    if (!px) return;
    const int cols = sw / fw;
    const int fx = (frame % cols) * fw, fy = (frame / cols) * fh;
    const float a = angle_deg * DEG, ca = cosf(a), sa = sinf(a);
    const int h2 = fw / 2;   // a square cell: the half-size is the same both ways
    uint8_t *dst = T->canvas_pixels(g.cv);
    for (int r = -h2; r < fh - h2; r++) {
        const int yy = cy + r;
        if (yy < 0 || yy >= CW) continue;
        uint8_t *drow = dst + yy * CW;
        for (int c = -h2; c < fw - h2; c++) {
            const int xx = cx + c;
            if (xx < 0 || xx >= CW) continue;
            // the source pixel: rotate (c, r) back into the sheet's frame (the turn is its
            // inverse), rounded - a +1024 bias keeps the rounding right on negative values
            const int u = (int)(c * ca + r * sa + 1024.5f) - 1024 + fw / 2;
            const int v = (int)(r * ca - c * sa + 1024.5f) - 1024 + fh / 2;
            if (u < 0 || u >= fw || v < 0 || v >= fh) continue;
            const uint8_t pix = px[(fy + v) * sw + fx + u];
            if (pix) drow[xx] = remap ? remap[pix] : pix;
        }
    }
}

static void ring_px(float cx, float cy, float r, uint8_t col)
{
    if (r < 1) return;
    for (int a = 0; a < 32; a++) {
        const float t = a * (float)M_PI / 16.0f;
        const int x = (int)(cx + r * sinf(t) + 0.5f);
        const int y = (int)(cy + r * cosf(t) + 0.5f);
        T->canvas_pixel(g.cv, x, y, col);
    }
}

static void draw_bg(void)
{
    tat_sheet_t *bg = g.sh_bg[g.level];
    if (bg) {
        int sw, sh, fw, fh;
        T->sheet_info(bg, &sw, &sh, &fw, &fh);
        const uint8_t *px = T->sheet_pixels(bg);
        if (px && fw == CW && fh == CW) {
            memcpy(T->canvas_pixels(g.cv), px, (size_t)CW * CW);
            return;
        }
    }
    T->canvas_clear(g.cv, I_GND);   // the art failed to load: flat ground, the game plays on
}

// The aim cursor: a white cross in a circle at the rim where the shot lands - the one
// thing that reads before the shot, so nothing else draws along the aim. It rides a
// locked target - enemy first, supply drop second - the same way the aim does.
static float shake_x(void) { return g.shake_t > 0 ? 2.0f * sinf(g.shake_t * 50.0f) : 0.0f; }
static float shake_y(void) { return g.shake_t > 0 ? 2.0f * cosf(g.shake_t * 41.0f) : 0.0f; }

static void draw_cursor(void)
{
    const float b = barrel_screen_angle();
    const float win = g.weapon == WP_GUN ? 5.0f : 8.0f;
    float r = spawn_r(b) - SPAWN_MARGIN, th = b;
    const int t = find_target(win);
    if (t >= 0) {
        th = g.en[t].th;
        r = g.en[t].r;
    } else {
        const int p = find_pickup(win);
        if (p >= 0) {
            th = g.pk[p].th;
            r = g.pk[p].r;
        }
    }
    float wx, wy, sx, sy;
    polar_to_world(th, r, &wx, &wy);
    w2s(wx, wy, &sx, &sy);
    const int x = (int)(sx + shake_x() + 0.5f), y = (int)(sy + shake_y() + 0.5f);
    ring_px((float)x, (float)y, 5.0f, I_WHITE);
    // The cross arms, 2 px thick, reaching out of the ring on every side.
    T->canvas_fill_rect(g.cv, x - 8, y - 1, 5, 2, I_WHITE);
    T->canvas_fill_rect(g.cv, x + 4, y - 1, 5, 2, I_WHITE);
    T->canvas_fill_rect(g.cv, x - 1, y - 8, 2, 5, I_WHITE);
    T->canvas_fill_rect(g.cv, x - 1, y + 4, 2, 5, I_WHITE);
}

static void draw_ground_fx(void)
{
    for (int i = 0; i < g.n_fx; i++) {
        const fx_t *f = &g.fx[i];
        // Dead rings must not draw: with k past 1 the radius would keep growing forever.
        if (f->kind != FX_RING || f->age >= f->life) continue;
        float sx, sy;
        w2s(f->x, f->y, &sx, &sy);
        const float k = f->age / f->life;
        ring_px(sx, sy, f->a + (f->b - f->a) * k, f->col);
    }
}

// The supply drops: a green disc over the field, with the repair cross or the rack's own
// bomb icon inside, bobbing gently as they drift in.
static void draw_pickups(void)
{
    for (int i = 0; i < g.n_pk; i++) {
        const pickup_t *p = &g.pk[i];
        float wx, wy, sx, sy;
        polar_to_world(p->th, p->r, &wx, &wy);
        w2s(wx, wy, &sx, &sy);
        const int x = (int)(sx + 0.5f), y = (int)(sy + 0.5f + sinf(p->anim * 3.0f) * 1.5f);
        T->canvas_fill_circle(g.cv, x, y, (int)PICKUP_R, I_LEAF);
        ring_px((float)x, (float)y, PICKUP_R, I_INK);
        if (p->kind == 0) {
            T->canvas_fill_rect(g.cv, x - 5, y - 1, 10, 3, I_ALARM);   // the cross's arms
            T->canvas_fill_rect(g.cv, x - 1, y - 5, 3, 10, I_ALARM);
        } else {
            blit(g.sh_icons, 1, x, y, false, NULL);   // the rack's bomb icon
        }
    }
}

static void draw_enemies(void)
{
    // Far ones first, so the one at the base - the urgent one - draws on top.
    uint8_t order[MAX_ENEMIES];
    for (int i = 0; i < g.n_en; i++) order[i] = (uint8_t)i;
    for (int i = 1; i < g.n_en; i++) {
        const uint8_t o = order[i];
        int j = i - 1;
        while (j >= 0 && g.en[order[j]].r < g.en[o].r) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = o;
    }
    for (int k = 0; k < g.n_en; k++) {
        const enemy_t *e = &g.en[order[k]];
        float wx, wy, sx, sy;
        polar_to_world(e->th, e->r, &wx, &wy);
        w2s(wx, wy, &sx, &sy);
        int frame = (int)(e->anim * KIND[e->kind].fps) % KIND[e->kind].frames;
        if (e->kind == EK_BOMBER && ((int)(e->anim * 4.0f) % 2)) frame += 2;   // the charged core flares
        // Head down in the sheet, head along the motion: blit_rot turns sheet-down to the
        // bearing plus half a turn, so the sprite takes the bearing itself (the screen bearing
        // carries the world rotation) and the head leads the walk to the base.
        blit_rot(g.sh_en[e->kind], frame, (int)(sx + 0.5f), (int)(sy + 0.5f),
                 e->th, e->flash > 0 ? g.flash_map : NULL);
    }
}

static void draw_particles(void)
{
    for (int i = 0; i < g.n_part; i++) {
        const particle_t *p = &g.part[i];
        if (p->age >= p->life) continue;
        float sx, sy;
        w2s(p->x, p->y, &sx, &sy);
        const int x = (int)(sx + 0.5f), y = (int)(sy + 0.5f);
        if (p->kind == 2) {
            // Smoke grows as it ages.
            const float k = p->age / p->life;
            T->canvas_fill_circle(g.cv, x, y, 1 + (int)(k * 2.0f), p->col);
        } else {
            T->canvas_fill_rect(g.cv, x, y, p->size, p->size, p->col);
        }
    }
}

static void draw_burst_fx(void)
{
    for (int i = 0; i < g.n_fx; i++) {
        const fx_t *f = &g.fx[i];
        if (f->age >= f->life) continue;
        if (f->kind == FX_EXPLODE) {
            float sx, sy;
            w2s(f->x, f->y, &sx, &sy);
            const int frame = (int)(f->age / 0.05f);
            blit(g.sh_fx, frame > 5 ? 5 : frame, (int)(sx + 0.5f), (int)(sy + 0.5f), false, NULL);
        } else if (f->kind == FX_MUZZLE) {
            blit(g.sh_fx, 6 + (f->age > 0.045f ? 1 : 0), (int)(f->x + 0.5f), (int)(f->y + 0.5f),
                 false, NULL);
        } else if (f->kind == FX_BULLET) {
            // A small pellet flying muzzle to impact: yellow with a white heart, so it reads
            // as a moving thing and not as a line drawn across the field.
            const float k = f->age / f->life;
            const int bx = (int)(f->x + (f->a - f->x) * k + 0.5f);
            const int by = (int)(f->y + (f->b - f->y) * k + 0.5f);
            T->canvas_fill_circle(g.cv, bx, by, 1, f->col);
            T->canvas_pixel(g.cv, bx, by, I_WHITE);
        }
    }
}

static void draw_shells(void)
{
    for (int i = 0; i < g.n_proj; i++) {
        const projectile_t *p = &g.proj[i];
        const float k = p->t / SHELL_FLIGHT_S;
        const float x = p->sx + (p->tx - p->sx) * k;
        const float y = p->sy + (p->ty - p->sy) * k;
        float sx, sy;
        w2s(x, y, &sx, &sy);
        blit(g.sh_fx, 14, (int)(sx + 0.5f), (int)(sy + 0.5f), false, NULL);
    }
}

static void draw_tower(void)
{
    const float sox = shake_x(), soy = shake_y();
    const float b = barrel_screen_angle();
    const float px = (int)(PIVOT_X + sox + 0.5f), py = (int)(PIVOT_Y + soy + 0.5f);

    // The barrel sprite is authored muzzle-up; blit_rot turns the sheet's up along the screen
    // bearing, so the barrel takes the bearing itself, muzzle along the aim. The recoil pulls
    // it 2 px back along the bearing. The dome under it is baked into the background: it does
    // not move, only the barrel turns.
    const float pull = g.recoil > 0 ? 2.0f : 0.0f;
    if (g.locked) {
        ring_px(px, py, 4.0f, I_WHITE);
        ring_px(px, py, 5.0f, I_WHITE);
    }
    blit_rot(g.sh_barrel, 0, (int)(PIVOT_X - sinf(b * DEG) * pull + sox + 0.5f),
             (int)(PIVOT_Y + cosf(b * DEG) * pull + soy + 0.5f), b, NULL);
}

static void draw_rack(void)
{
    // The weapon rack is the bracket baked into the background: the icons and the selection
    // frame draw into its two windows, the indicators fill the slots above them. Nothing
    // here takes the shake: the plate is part of the static background and does not move,
    // so its contents must not either - shaken pips would walk out of their slots.
    for (int i = 0; i < WP_COUNT; i++) {
        const int x = PANEL_X(i);
        const int y = PANEL_Y;
        // A light window behind the icon - inside the 27x19 opening the bake left dark, one
        // pixel of dark frame all round, so the icon reads off light steel, not off shadow.
        T->canvas_fill_rect(g.cv, x + 1, y + 1, 25, PANEL_H - 2, I_METAL_P);
        blit(g.sh_icons, i, x + PANEL_W / 2, y + PANEL_H / 2, false, NULL);
        if (g.weapon == i)
            T->canvas_rect(g.cv, x - 1, y - 1, PANEL_W + 2, PANEL_H + 2, I_WARM_D);

        // The slot above the window holds the weapon's ammo read as countable shapes: the
        // gun draws its bullets, the bomb its flames, both runs thinning as they spend.
        // The slot is 5 rows tall at y-8..y-4; the shapes take the middle 3, one spare
        // row to the slot's edge above and below, one pixel to its side wall.
        if (i == WP_GUN) {
            // One-pixel bullets a pixel apart, centred in the 26 px slot: 2 px wide they read
            // as one solid strip.
            const int left = GUN_HEAT - (int)g.heat;   // shots left before the jam
            // The slot fits 12 shapes, the barrel holds GUN_HEAT shots: the shapes scale.
            const int shown = left * 12 / GUN_HEAT;
            const uint8_t col = g.jam_t > 0 ? I_ALARM : g.heat > GUN_HEAT * 2.0f / 3.0f ? I_FIRE : I_LEAF;
            for (int k = 0; k < shown; k++) {
                const int bx = x + 1 + k * 2;
                T->canvas_fill_rect(g.cv, bx, y - 6, 1, 2, col);   // the case
                T->canvas_pixel(g.cv, bx, y - 7, col);             // the nose
            }
        } else {
            for (int k = 0; k < g.shells; k++) {
                const int fx = x + 1 + k * 4;
                T->canvas_pixel(g.cv, fx + 1, y - 7, I_FIRE);      // the flame's tip
                T->canvas_fill_rect(g.cv, fx, y - 6, 3, 1, I_FIRE);
                T->canvas_pixel(g.cv, fx + 1, y - 5, I_ORANGE);    // the ember
            }
        }
    }
}

static void draw_popups(void)
{
    char buf[12];
    for (int i = 0; i < g.n_pop; i++) {
        const popup_t *p = &g.pop[i];
        if (p->age >= 0.7f) continue;
        float sx, sy;
        w2s(p->x, p->y, &sx, &sy);
        snprintf(buf, sizeof(buf), "+%d", p->val);
        T->canvas_text_centered(g.cv, (int)(sx + 0.5f), (int)(sy - 10.0f * p->age - 4.0f), buf,
                                I_WHITE, 1, true);
    }
}

static void draw_hud(void)
{
    char buf[16];
    snprintf(buf, sizeof(buf), "L%d W%d/%d", g.level + 1, g.wave + 1, N_WAVES);
    T->canvas_text(g.cv, 12, 8, buf, I_PALE, 1, true);

    snprintf(buf, sizeof(buf), "L%d W%d/%d", g.level + 1, g.wave + 1, N_WAVES);
    T->canvas_text(g.cv, 12, 8, buf, I_PALE, 1, true);

    snprintf(buf, sizeof(buf), "%d", g.score);
    T->canvas_text(g.cv, 221 - T->text_width(buf, 1, true), 8, buf, I_PALE, 1, true);
}

// The HP arc hugs the bottom rim of the visible circle, right under the base shield: the
// top of the field is where the fight is, and a bar there covers the spawns. An arc
// follows the round edge, so it fits under the bracket without shrinking to its chord.
static void draw_hp(void)
{
    const uint8_t hp_col = g.hp > 13 ? I_LEAF : g.hp > 6 ? I_YELLOW : I_ALARM;
    // Centred on straight down, sweeping HP_SPAN degrees for the full 20 hp: the fill
    // grows from the left end, the rest of the span shows as a dark track.
    const float r_arc = 112.0f;   // from the canvas centre: the fill sits at 112..114,
    const int span = 76;          // inside the ~116 px visible circle, below the bracket
    const int steps = span * 2;   // half-degree steps
    for (int i = 0; i <= steps; i++) {
        const float a = (-span / 2 + i * 0.5f) * DEG;
        const uint8_t col = -span / 2 + i * 0.5f < -span / 2 + span * g.hp / 20.0f ? hp_col : I_INK;
        for (int w = 0; w < 3; w++) {
            const float r = r_arc + w;
            T->canvas_pixel(g.cv, (int)(CC + sinf(a) * r + 0.5f), (int)(CC + cosf(a) * r + 0.5f),
                            col);
        }
        // Border pixels on both edges: the fill's green is the grass's green, and without
        // a dark frame the full bar disappears into the meadow.
        for (int w = -1; w <= 3; w += 4) {
            const float r = r_arc + w;
            T->canvas_pixel(g.cv, (int)(CC + sinf(a) * r + 0.5f), (int)(CC + cosf(a) * r + 0.5f),
                            I_INK);
        }
    }
}

static void banner3(const char *top, const char *mid, const char *bottom, uint8_t top_col,
                    uint8_t border_col, bool bars)
{
    const tat_banner_t b = {
        .top = top, .mid = mid, .bottom = bottom,
        .top_color = top_col, .mid_color = I_PALE, .bottom_color = I_KHAKI,
        .panel = I_METAL_D, .border = border_col,
        .top_scale = 2, .bars = bars, .bottom_bold = true,
    };
    const int lines = 1 + (mid != NULL) + (bottom != NULL);
    T->canvas_banner(g.cv, CC, CC - 4 - lines * 8, CW - 40, &b);
}

static void draw_attract(void)
{
    T->canvas_text_centered(g.cv, CC, 58, "TOWER", I_WHITE, 3, true);
    T->canvas_text_centered(g.cv, CC, 92, "TURN TO AIM - HOLD TO FIRE", I_PALE, 1, true);
    T->canvas_text_centered(g.cv, CC, 104, "PWR TO SWITCH", I_KHAKI, 1, false);
    char buf[32];
    snprintf(buf, sizeof(buf), "BEST %d   LV %d", g.best, g.best_level);
    T->canvas_text_centered(g.cv, CC, 118, buf, I_SAND, 1, true);
    T->canvas_text_centered(g.cv, CC, 132, "TAP TO START", I_GLOW, 1, true);
}

// The welcome pages, a metal panel over the waiting field. A tap moves on, a swipe
// right steps back; the last tap starts the run the attract tap meant.
static void draw_help(void)
{
    T->canvas_fill_rect(g.cv, 20, 60, CW - 40, 116, I_METAL_D);
    T->canvas_rect(g.cv, 20, 60, CW - 40, 116, I_GLOW);
    char pg[32];
    snprintf(pg, sizeof(pg), "%d/%d", g.help_page + 1, TW_HELP_PAGES);
    T->canvas_text_centered(g.cv, CC, 68, pg, I_KHAKI, 1, false);
    if (g.help_page == 0) {
        T->canvas_text_centered(g.cv, CC, 92, "TURN THE WATCH TO AIM", I_WHITE, 1, true);
        T->canvas_text_centered(g.cv, CC, 108, "TAP OR HOLD TO FIRE", I_PALE, 1, true);
    } else {
        T->canvas_text_centered(g.cv, CC, 92, "PWR SWITCHES GUN", I_WHITE, 1, true);
        T->canvas_text_centered(g.cv, CC, 108, "AND CANNON", I_PALE, 1, true);
        T->canvas_text_centered(g.cv, CC, 128, "TAP TOP STRIP TO RE-CENTER", I_PALE, 1, false);
    }
    T->canvas_text_centered(g.cv, CC, 156,
                            g.help_page == TW_HELP_PAGES - 1 ? "TAP TO START" : "TAP FOR MORE",
                            I_GLOW, 1, true);
}

static void tw_draw(void)
{
    if (!g.cv) return;

    // The lock state the aim ray and the core ring draw with, this frame's own. A supply
    // drop in the window locks the same way an enemy does - the ring on the tower and the
    // cross riding the drop say "the next shot takes it".
    g.locked = false;
    if (g.state == ST_PLAY) {
        const float window = g.weapon == WP_GUN ? 5.0f : 8.0f;
        g.locked = find_target(window) >= 0 || find_pickup(window) >= 0;
    }

    if (T->menu_is_open()) {
        const tat_menu_row_t rows[] = {
            T->menu_sound_row(),
            {"AIM ASSIST", ASSIST_NAME[g.assist], T->ui_color(TAT_UI_ACCENT)},
            {"RESTART GAME", "GO", T->ui_color(TAT_UI_ACCENT)},
            {"HOW TO PLAY", "SHOW", T->ui_color(TAT_UI_ACCENT)},
        };
        T->menu_draw(rows, 4, "PAUSED");
        return;
    }

    draw_bg();
    draw_ground_fx();
    draw_enemies();
    draw_pickups();
    draw_shells();
    draw_particles();
    draw_burst_fx();
    draw_tower();
    draw_rack();
    draw_hp();
    draw_cursor();
    draw_popups();
    draw_hud();

    switch (g.state) {
    case ST_HELP:
        draw_help();
        break;
    case ST_ATTRACT:
        draw_attract();
        break;
    case ST_INTRO: {
        char top[12];
        snprintf(top, sizeof(top), "WAVE %d", g.wave + 1);
        banner3(top, NULL, g.wave == 0 ? LEVELS[g.level].name : NULL, I_GLOW, I_GLOW, true);
        break;
    }
    case ST_WCLEAR: {
        char mid[20], bottom[24];
        snprintf(mid, sizeof(mid), "BONUS %d", 100 * (g.wave + 1));
        snprintf(bottom, sizeof(bottom), "SCORE %d", g.score);
        banner3("WAVE CLEAR", mid, bottom, I_GLOW, I_GLOW, true);
        break;
    }
    case ST_CLEAR: {
        char mid[24], bottom[32];
        snprintf(mid, sizeof(mid), "SCORE %d", g.score);
        if (g.level + 1 >= N_LEVELS) {
            snprintf(bottom, sizeof(bottom), "TOWER HELD   TAP TO PLAY");
            banner3("VICTORY", mid, bottom, I_GLOW, I_GLOW, true);
        } else {
            snprintf(bottom, sizeof(bottom), "NEXT: %s   TAP", LEVELS[g.level + 1].name);
            banner3("LEVEL CLEAR", mid, bottom, I_GLOW, I_GLOW, true);
        }
        break;
    }
    case ST_OVER: {
        char mid[28], bottom[32];
        snprintf(mid, sizeof(mid), "WAVE %d   SCORE %d", g.wave + 1, g.score);
        snprintf(bottom, sizeof(bottom), "BEST %d   TAP TO PLAY", g.best);
        banner3("GAME OVER", mid, bottom, I_ALARM, I_ALARM, false);
        break;
    }
    }

    // The racer's presentation: the upright scene turns by the watch's own roll, so
    // steering with the wrist keeps the picture still - level with the world.
    T->canvas_present_rotated(g.cv, g.roll);
}

// ---------------------------------------------------------------- setup and lifecycle

static tat_sheet_t *load_sheet(const char *name, int fw, int fh)
{
    size_t len = 0;
    const void *png = T->asset(name, &len);
    if (!png) {
        T->log("asset missing: %s", name);
        return NULL;
    }
    return T->sheet_load(g.cv, png, len, fw, fh);
}

static void palette_install(void)
{
    tat_color_t pal[256];
    for (int i = 0; i < 256; i++) pal[i] = T->rgb(PAL_RGB[i][0], PAL_RGB[i][1], PAL_RGB[i][2]);
    // Before any sheet_load: the sheets' colours land on these exact entries, which is
    // what the flash remap and the code-drawn accents count on.
    T->canvas_set_palette(g.cv, pal, 256);
}

static void tw_begin(const tat_api_t *api)
{
    T = api;
    memset(&g, 0, sizeof(g));
    g.aim = 0.0f;    // the wheel starts straight until the first frame of gravity lands
    g.cv = T->canvas_create(SCALE, 0);
    if (!g.cv) {
        T->log("no memory for the canvas");
        return;
    }

    palette_install();
    g.sh_barrel = load_sheet("barrel.png", 32, 32);
    g.sh_icons = load_sheet("icons.png", 16, 16);
    g.sh_fx = load_sheet("fx.png", 20, 20);
    g.sh_en[EK_WALKER] = load_sheet("en_walk.png", 24, 24);
    g.sh_en[EK_RUNNER] = load_sheet("en_run.png", 16, 16);
    g.sh_en[EK_BRUTE] = load_sheet("en_brute.png", 40, 40);
    g.sh_en[EK_BOMBER] = load_sheet("en_ember.png", 24, 24);
    // The biomes load once, here, and stay resident: a level switch must not stall on I/O.
    for (int i = 0; i < N_LEVELS; i++) g.sh_bg[i] = load_sheet(LEVELS[i].bg, CW, CW);

    // The hit flash: one frame where every sprite colour reads as white.
    for (int i = 0; i < 256; i++) g.flash_map[i] = (uint8_t)i;
    for (int i = 1; i < 256; i++) g.flash_map[i] = I_WHITE;

    T->save_get("best", &g.best, 0);
    g.best_level = 1;
    T->save_get("level", &g.best_level, g.best_level);   // 1-based: the deepest level reached
    if (g.best_level < 1 || g.best_level > N_LEVELS) g.best_level = 1;
    int assist = 0;
    T->save_get("assist", &assist, 4);
    g.assist = (uint8_t)assist;
    int help_seen = 0;
    T->save_get("help1", &help_seen, 0);
    g.help_seen = (uint8_t)help_seen;

    to_attract();
#ifdef TOWER_AUTOPLAY
    g.help_seen = 1;   // the bot has read it
#endif
#ifdef TOWER_AUTOPLAY
    T->log("autoplay: ON%s", autoplay_nofire() ? " (nofire)" : "");
#endif
    T->log("ready, best %d", g.best);
}

static void tw_enter(void) { g.reanchor = true; }

static void tw_redraw(void) { }

static bool tw_keep_awake(void) { return g.state != ST_ATTRACT && !T->menu_is_open(); }

static void tw_unload(void)
{
    if (g.cv) T->canvas_destroy(g.cv);
    g.cv = NULL;
}

// Sleep snapshot: the run's numbers, not the field - the wave restarts at its schedule's
// beginning. Versioned; anything older than the format knows is refused, not guessed at.
#define TW_STATE_VERSION 1

static int tw_state_save(void *buf, size_t max)
{
    if (g.state == ST_ATTRACT || max < 12) return 0;
    uint8_t *p = buf;
    *p++ = TW_STATE_VERSION;
    *p++ = g.wave;
    *p++ = 0;   // was the steer mode; kept as pad so old snapshots keep the same layout
    *p++ = g.shells;
    *p++ = (uint8_t)g.hp;
    *p++ = g.weapon;
    *p++ = (uint8_t)(g.score & 0xff);
    *p++ = (uint8_t)((g.score >> 8) & 0xff);
    *p++ = (uint8_t)((g.score >> 16) & 0xff);
    *p++ = (uint8_t)((g.score >> 24) & 0xff);
    *p++ = g.level;   // pad to 12; the last pad byte still has room for one more field
    *p++ = 0;
    return (int)(p - (uint8_t *)buf);
}

static bool tw_state_load(const void *buf, size_t len)
{
    const uint8_t *p = buf;
    if (len != 12 || p[0] != TW_STATE_VERSION) return false;
    const int wave = p[1], shells = p[3], hp = p[4], weapon = p[5], level = p[10];
    const int score = p[6] | p[7] << 8 | p[8] << 16 | p[9] << 24;
    if (wave < 0 || wave >= N_WAVES || weapon > WP_CANNON) return false;
    if (level < 0 || level >= N_LEVELS) return false;
    if (hp <= 0 || hp > 20 || shells > CANNON_SHELLS) return false;
    clear_pools();
    g.score = score;
    g.hp = hp;
    g.weapon = (uint8_t)weapon;
    g.level = (uint8_t)level;
    g.heat = 0;
    g.jam_t = 0;
    start_wave(wave);   // shells refill here; the wave replays from its first spawn
    return true;
}

const tat_game_t tat_game = {
    .magic = TAT_GAME_MAGIC,
    .api_major = TAT_API_MAJOR,
    .api_minor = TAT_API_MINOR,
    .id = "tower",
    .name = "TOWER",
    .accent_r = 70, .accent_g = 200, .accent_b = 90,
    .assets = tat_assets,   /* the package (or the emulator) fills this in */
    .asset_count = 15,      /* every file in games/tower/assets/ */
    .begin = tw_begin,
    .enter = tw_enter,
    .update = tw_update,
    .draw = tw_draw,
    .leave = NULL,
    .unload = tw_unload,
    .redraw = tw_redraw,
    .keep_awake = tw_keep_awake,
    .state_save = tw_state_save,
    .state_load = tw_state_load,
};
