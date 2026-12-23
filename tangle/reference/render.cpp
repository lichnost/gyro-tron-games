#include "render.h"
#include <math.h>
#include <algorithm>
#include <new>
#include <stdio.h>
#include <string.h>
#include "gfx.h"
#include "gfx565.h"
#include "lab.h"
#include "launcher_icon.h"
#include "palette.h"

#ifdef ESP_PLATFORM
#pragma GCC optimize("O2")   // the board builds -Os; this draws every frame
#endif

namespace tangle::paint {
namespace {
constexpr const char* LEFT_NOTE = "%s LEFT  A BOT PLAYS";   // in play and on the Win page
constexpr const char* APART_NOTE = "A BOT PLAYS YOU  BACK NEXT ROUND";   // back after a split, mid-round
using CBox = canvas::Box;
constexpr int W = gfx565::W;
constexpr uint32_t HUD = 0x8090a0, HUD_DIM = 0x4a5a64;   // play's words and scores: under any trail's core (playtest:
                                                        // a line hidden under a hint put a player out)
constexpr uint32_t BG = 0x03040a, GRID_RGB = 0x0d2028, INK = 0xd9fbff, LIME = 0xc4ff3a, ALARM = 0xff3b5c;
constexpr uint32_t COLS[MAX_PLAYERS] = {0x40f0ff, 0xff4fd8, 0xc4ff3a, 0xffb02e};
const char* const NAMES[MAX_PLAYERS] = {"CYAN", "PINK", "LIME", "AMBER"};

// A line's look: its core and two glow bands, each a flat colour, and how far out each reaches.
struct Pen { uint16_t c[3]; float r[3], r2[3]; int lum[3]; uint32_t rgb; };   // rgb: the glow, for the UI audit
int lum(uint16_t c) { return ((c >> 11) & 31) * 2 + ((c >> 5) & 63) + (c & 31); }
uint32_t mix(uint32_t a, uint32_t b, int pct) {   // a toward b, at build time of a pen: never on the glass per pixel
  uint32_t o = 0;
  for (int s = 0; s < 24; s += 8) {
    const int ca = (a >> s) & 255, cb = (b >> s) & 255;
    o |= (uint32_t)(ca + (cb - ca) * pct / 100) << s;
  }
  return o;
}
Pen pen(uint32_t core, uint32_t glow, float half) {
  Pen p;
  p.rgb = glow;
  const uint32_t rgb[3] = {core, mix(BG, glow, 50), mix(BG, glow, 20)};
  const float r[3] = {half, half + 2, half + 4.5f};
  for (int i = 0; i < 3; i++) { p.c[i] = rgb888_to_565(rgb[i]); p.r[i] = r[i]; p.r2[i] = r[i] * r[i]; p.lum[i] = lum(p.c[i]); }
  return p;
}
Pen solid(uint32_t c, float half) {   // one band: the arena's faint grid
  Pen p = pen(c, c, half);
  p.r[1] = p.r[2] = half;
  p.r2[1] = p.r2[2] = half * half;
  return p;
}

uint16_t* layer_ = nullptr;   // the arena: background, grid and trails, in PSRAM on the board
uint16_t* dst_ = nullptr;     // what the primitives draw into: the layer or the panel buffer
CBox clip_ = canvas::FULL;     // and where

// Writes a band's colour where it is brighter than what is there: the crossing of two lines keeps the brighter.
inline void put(int x, int y, const Pen& p, int i) {
  uint16_t& px = dst_[y * W + x];
  if (p.lum[i] > lum(px)) px = p.c[i];
}
inline void plot(int x, int y, float d2, const Pen& p) {
  for (int i = 0; i < 3; i++)
    if (d2 <= p.r2[i]) { put(x, y, p, i); return; }
}
// A segment with round ends.
void beam(float x0, float y0, float x1, float y1, const Pen& p) {
  const float R = p.r[2];
  int bx0 = (int)floorf(fminf(x0, x1) - R), by0 = (int)floorf(fminf(y0, y1) - R);
  int bx1 = (int)ceilf(fmaxf(x0, x1) + R) + 1, by1 = (int)ceilf(fmaxf(y0, y1) + R) + 1;
  if (bx0 < clip_.x0) bx0 = clip_.x0;
  if (by0 < clip_.y0) by0 = clip_.y0;
  if (bx1 > clip_.x1) bx1 = clip_.x1;
  if (by1 > clip_.y1) by1 = clip_.y1;
  const float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy, inv = len2 > 0 ? 1 / len2 : 0;
  for (int y = by0; y < by1; y++)
    for (int x = bx0; x < bx1; x++) {
      float px = x + 0.5f - x0, py = y + 0.5f - y0;
      if (len2 > 0) {
        float t = (px * dx + py * dy) * inv;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        px -= t * dx; py -= t * dy;
      }
      plot(x, y, px * px + py * py, p);
    }
}
// One row's run of a ring: each pixel takes the band its squared distance from the centre falls in.
struct Bands { const float* lo2; const float* hi2; const Pen* p; float cx; };
void ringRun(int a, int b, int y, float dy, const Bands& k) {
  a = std::max(a, clip_.x0); b = std::min(b, clip_.x1);
  for (int x = a; x < b; x++) {
    const float dx = x + 0.5f - k.cx, d2 = dx * dx + dy * dy;
    for (int i = 0; i < 3; i++)
      if (d2 >= k.lo2[i] && d2 <= k.hi2[i]) { put(x, y, *k.p, i); break; }
  }
}
// A circle's outline of radius r: only the rows' two short runs near it are visited.
void ring(float cx, float cy, float r, const Pen& p) {
  const float R = p.r[2], ro = r + R, ri = r - R > 0 ? r - R : 0;
  float lo2[3], hi2[3];   // band i: squared distances from the centre between these
  for (int i = 0; i < 3; i++) { const float a = fmaxf(r - p.r[i], 0); lo2[i] = a * a; hi2[i] = (r + p.r[i]) * (r + p.r[i]); }
  int y0 = (int)floorf(cy - ro), y1 = (int)ceilf(cy + ro) + 1;
  if (y0 < clip_.y0) y0 = clip_.y0;
  if (y1 > clip_.y1) y1 = clip_.y1;
  for (int y = y0; y < y1; y++) {
    const float dy = y + 0.5f - cy, o2 = ro * ro - dy * dy;
    if (o2 < 0) continue;
    const float xo = sqrtf(o2), i2 = ri * ri - dy * dy, xi = i2 > 0 ? sqrtf(i2) : -1;
    const int spans[2][2] = {{(int)floorf(cx - xo), xi < 0 ? (int)ceilf(cx + xo) + 1 : (int)ceilf(cx - xi) + 1},
                             {xi < 0 ? 0 : (int)floorf(cx + xi), xi < 0 ? 0 : (int)ceilf(cx + xo) + 1}};
    for (const auto& s : spans) ringRun(s[0], s[1], y, dy, Bands{lo2, hi2, &p, cx});
  }
}
void dot(float cx, float cy, const Pen& p) { beam(cx, cy, cx, cy, p); }
void fill(const CBox& b, uint16_t c) {
  for (int y = b.y0 > clip_.y0 ? b.y0 : clip_.y0; y < (b.y1 < clip_.y1 ? b.y1 : clip_.y1); y++)
    for (int x = b.x0 > clip_.x0 ? b.x0 : clip_.x0; x < (b.x1 < clip_.x1 ? b.x1 : clip_.x1); x++) dst_[y * W + x] = c;
}

// The stroke font: each glyph on a 4 x 6 grid, strokes of points "xy" (x 0-4, y 0-6, y down), spaces between strokes.
struct Glyph { char ch; const char* s; };
const Glyph FONT[] = {
    {'A', "0602204246 0343"}, {'B', "06003041423303 3344453606"}, {'C', "401001051646"}, {'D', "06003042443606"},
    {'E', "40000646 0333"}, {'F', "400006 0333"}, {'G', "41301001051636454323"}, {'H', "0006 4046 0343"},
    {'I', "1030 2026 1636"}, {'J', "4045361605"}, {'K', "0006 400346"}, {'L', "000646"}, {'M', "0600234046"},
    {'N', "06004640"}, {'O', "103041453616050110"}, {'P', "06003041423303"}, {'Q', "103041453616050110 2446"},
    {'R', "06003041423303 2346"}, {'S', "413010010213334445361605"}, {'T', "0040 2026"}, {'U', "000516364540"},
    {'V', "002640"}, {'W', "0016233640"}, {'X', "0046 4006"}, {'Y', "002340 2326"}, {'Z', "00400646"},
    {'0', "103041453616050110 3115"}, {'1', "112026 1636"}, {'2', "01103041420646"},
    {'3', "01103041423313 3344453616 05"}, {'4', "36300444"}, {'5', "4000023243453606"},
    {'6', "413010010516364544331304"}, {'7', "00404116"}, {'8', "334130100102133344453616050413"},
    {'9', "4233130201103041453616"}, {'!', "2024 2626"}, {'.', "2626"}, {'-', "1333"}, {':', "2121 2525"},
    {'?', "0110304142232324 2626"}, {'/', "0640"}, {'\'', "2021"}, {'>', "002306"}, {'<', "402346"},
    {'+', "2125 0343"},
};
const char* glyph(char c) {
  if (c >= 'a' && c <= 'z') c = (char)(c - 32);   // a player's name: the font has capitals only
  for (const Glyph& g : FONT) if (g.ch == c) return g.s;
  return nullptr;
}
constexpr int ADVANCE = 6;   // grid units a letter takes, its gap included
int textWidth(const char* s, float u) { const int n = (int)strlen(s); return n ? (int)lroundf((n * ADVANCE - 2) * u) : 0; }
void logText(int x, int y, int w, int h, uint32_t rgb) {
  if (!gfx::textLogEnabled || gfx::textLogCount >= gfx::TEXT_LOG_MAX) return;
  gfx::textLog[gfx::textLogCount++] = {(int16_t)(x / 3), (int16_t)(y / 3), (int16_t)((w + 2) / 3 + 1),
                                       (int16_t)((h + 2) / 3 + 1), rgb, BG, true};
}
// Text centred on cx, its top at y, each grid unit u px.
void text(int cx, int y, const char* s, float u, const Pen& p) {
  const int w = textWidth(s, u);
  const float x0 = cx - w / 2.0f;
  logText((int)(x0 - p.r[0]), (int)(y - p.r[0]), w + 2 * (int)ceilf(p.r[0]), (int)(6 * u + 2 * p.r[0]), p.rgb);
  for (int i = 0; s[i]; i++) {
    const char* g = glyph(s[i]);
    if (!g) continue;
    const float gx = x0 + i * ADVANCE * u;
    float lx = 0, ly = 0;
    bool first = true;
    for (const char* q = g; *q; q++) {
      if (*q == ' ') { first = true; continue; }
      const float x = gx + (q[0] - '0') * u, yy = y + (q[1] - '0') * u;
      if (first) dot(x, yy, p); else beam(lx, ly, x, yy, p);
      lx = x; ly = yy; first = false; q++;
    }
  }
}
void words(int cx, int y, const char* s, float u, uint32_t rgb) { text(cx, y, s, u, pen(rgb, rgb, 0.4f * u + 0.3f)); }   // a line as thick as its size asks
// The unit that keeps s within w px: a long name shrinks its line rather than leave its card or the glass.
float fit(const char* s, float u, int w) {
  const int n = (int)strlen(s) * ADVANCE - 2;
  return n > 0 && n * u > w ? (float)w / n : u;
}
const char* seat(const View& v, int i) { return label(v.name[i], i); }

// The arena's backdrop, into the layer: black, a faint polar grid.
void backdrop() {
  for (int i = 0; i < W * W; i++) layer_[i] = rgb888_to_565(BG);
  const Pen g = solid(GRID_RGB, 0.6f);
  for (int r = 40; r < (int)ARENA_R; r += 46) ring(CX, CY, r, g);
  for (int i = 0; i < 12; i++) {
    const float a = i * 3.14159265f / 6;
    beam(CX + cosf(a) * 20, CY + sinf(a) * 20, CX + cosf(a) * ARENA_R, CY + sinf(a) * ARENA_R, g);
  }
}
constexpr uint32_t WALL_RGB = 0xb59cff;   // the Lab's walls: lines like a trail's, in no player's colour
Pen trailPen(int i, int you) { return i == you ? pen(mix(COLS[i], 0xffffff, 70), COLS[i], TRAIL_HALF) : pen(COLS[i], COLS[i], TRAIL_HALF); }

// What the layer holds: which round, and how much of each trail.
struct Drawn { uint32_t roundNo; uint32_t read[MAX_PLAYERS]; bool ready; int you; };
Drawn drawn_{};
// Each head's place at the last frame, so a head's box also covers the trail drawn since.
float lastX_[MAX_PLAYERS], lastY_[MAX_PLAYERS];
canvas::Frames<MAX_PLAYERS + FX_RING + 1> frames_;

void catchUp(const View& v) {
  const Round& r = *v.round;
  if (!drawn_.ready || drawn_.roundNo != v.roundNo || drawn_.you != v.you) {
    dst_ = layer_; clip_ = canvas::FULL;
    backdrop();
    drawn_ = {v.roundNo, {}, true, v.you};
    for (int i = 0; i < MAX_PLAYERS; i++) { lastX_[i] = r.p[i].x; lastY_[i] = r.p[i].y; }
    const Pen w = pen(mix(WALL_RGB, 0xffffff, 40), WALL_RGB, TRAIL_HALF);
    for (int i = 0; i < r.walls; i++) beam(r.wall[i].x0, r.wall[i].y0, r.wall[i].x1, r.wall[i].y1, w);
  }
  dst_ = layer_; clip_ = canvas::FULL;
  for (int i = 0; i < MAX_PLAYERS; i++) {
    uint32_t& n = drawn_.read[i];
    const uint32_t from = r.inked[i] - n > INK_RING ? r.inked[i] - INK_RING : n;   // fell behind: what the ring holds
    const bool behind = from != n;
    n = from;
    const Pen p = trailPen(i, v.you);
    for (; n < r.inked[i]; n++) {
      const Ink& b = r.ink[i][n % INK_RING];
      if (!b.pen) continue;
      if (n == 0 || (behind && n == from)) { dot(b.x, b.y, p); continue; }   // its predecessor is gone from the ring
      const Ink& a = r.ink[i][(n - 1) % INK_RING];
      if (a.pen) beam(a.x, a.y, b.x, b.y, p); else dot(b.x, b.y, p);
    }
  }
}

float lift(const Player& p) { return p.airMs ? sinf((1 - (float)p.airMs / HOP_MS) * 3.14159265f) : 0; }
constexpr int HEAD_PAD = 21;   // the ring round your head at the top of a hop: 14 px and its glow
CBox headBox(const Round& r, int i, int more = 22) {   // more: past the ring, for a hop's lift and the count's arrow
  const Player& p = r.p[i];
  const int x0 = (int)fminf(p.x, lastX_[i]), x1 = (int)fmaxf(p.x, lastX_[i]);
  const int y0 = (int)fminf(p.y, lastY_[i]), y1 = (int)fmaxf(p.y, lastY_[i]);
  return {x0 - HEAD_PAD - more, y0 - HEAD_PAD - more, x1 + HEAD_PAD + more + 1, y1 + HEAD_PAD + more + 1};   // a hop lifts it 10 px
}
constexpr uint32_t FX_MS = 1200;
float fxRadius(const Fx& f, uint32_t ms) {
  const float u = (float)(ms - f.ms) / FX_MS;
  return f.kind == FX_CRASH ? 4 + u * 40 + 12 : 8 + u * 2 * 50;
}
bool fxLive(const Round& r, const Fx& f) { return r.ms - f.ms < (f.kind == FX_CRASH ? FX_MS : FX_MS / 2); }

// The YOU label beside your head: the count and the round's first 1.5 s (playtest: a young player could not tell which
// trail was theirs). Above a head in the lower half, below one in the upper, so it keeps off the hints and the
// score row at the bottom and the home sign at the top (the starts are on the diagonals).
constexpr uint32_t YOU_MS = 1500;
constexpr int YOU_PAD = 34;   // past HEAD_PAD: the label's 32 px, its height and glow, a hop's lift
bool youMark(const View& v) { return v.you >= 0 && (v.page == Page::Count || (v.page == Page::Play && v.round->ms < YOU_MS)); }
void youLabel(const Player& p, float y, uint32_t col) {
  const float u = 2.2f;
  text((int)lroundf(p.x), (int)lroundf(y + (p.y > CY ? -32 : 32) - 3 * u), "YOU", u, pen(INK, col, 0.4f * u + 0.3f));
}
void heads(const View& v) {
  const Round& r = *v.round;
  for (int i = 0; i < MAX_PLAYERS; i++) {
    const Player& p = r.p[i];
    if (!p.alive) continue;
    const float l = lift(p), y = p.y - l * 10;
    if (l > 0) ring(p.x, p.y, 3, solid(mix(BG, COLS[i], 30), 1));   // its shadow on the floor
    const Pen h = pen(0xffffff, COLS[i], 3 + l * 3);
    dot(p.x, y, h);
    if (i != v.you) continue;
    // Your ring: white while the round's hop is still yours (not lime: a bot is), a thin grey one once it is used.
    ring(p.x, y, 10 + l * 4, v.hopLeft ? pen(0xffffff, INK, 1.2f) : solid(0x6a7a80, 0.8f));
    if (youMark(v)) youLabel(p, y, COLS[i]);
    if (v.page == Page::Count) {   // which way you will go
      const float ax = p.x + cosf(p.a) * 30, ay = p.y + sinf(p.a) * 30;
      const Pen a = pen(INK, COLS[i], 1.3f);
      beam(p.x + cosf(p.a) * 15, p.y + sinf(p.a) * 15, ax, ay, a);
      beam(ax, ay, ax - cosf(p.a - 0.5f) * 9, ay - sinf(p.a - 0.5f) * 9, a);
      beam(ax, ay, ax - cosf(p.a + 0.5f) * 9, ay - sinf(p.a + 0.5f) * 9, a);
    }
  }
}
void effects(const View& v) {
  const Round& r = *v.round;
  for (const Fx& f : r.fx) {
    if (!f.ms || !fxLive(r, f)) continue;
    const float u = (float)(r.ms - f.ms) / FX_MS;
    if (f.kind == FX_CRASH) {
      const float r1 = 6 + u * 40, k = 1 - u;
      const Pen p = pen(mix(BG, COLS[f.who], (int)(100 * k)), mix(BG, COLS[f.who], (int)(100 * k)), 1.2f);
      for (int i = 0; i < 10; i++) {
        const float a = i * 0.628f + f.who;
        beam(f.x + cosf(a) * r1, f.y + sinf(a) * r1, f.x + cosf(a) * (r1 + 8), f.y + sinf(a) * (r1 + 8), p);
      }
      ring(f.x, f.y, 4 + u * 30, p);
    } else ring(f.x, f.y, 8 + u * 100, pen(mix(BG, COLS[f.who], (int)(100 * (1 - 2 * u))), BG, 1));
  }
}
CBox fxBox(const Round& r, const Fx& f) {
  if (!f.ms || !fxLive(r, f)) return canvas::NONE;
  const int R = (int)fxRadius(f, r.ms) + 8;
  return {f.x - R, f.y - R, f.x + R + 1, f.y + R + 1};
}

int wallStep(const Round& r) { return (int)(wall(r) / 3); }   // the closing wall moves in 3 px steps
void arenaWall(const Round& r) {
  const bool closing = r.ms > WALL_AT_MS;
  ring(CX, CY, wallStep(r) * 3.0f, pen(closing ? 0xff6b82 : 0x7af6ff, closing ? ALARM : COLS[0], 1.3f));
}

// The one way out: the shell's sign at 12 o'clock, the back arrow on the lobby and the knobs (to the title), else the
// house, its ring filling while held in a round.
void exitSign(const View& v, float hold = 0) { ui::sign565(v.page == Page::Lobby || v.page == Page::Lab, v.signDown, hold); }
// backed: on a page of its own (else over the arena, where it hides no line).
void button(const ui::Box& b, const char* label, bool pressed, bool backed = true) {
  const CBox p = {b.x * 3, b.y * 3, (b.x + b.w) * 3, (b.y + b.h) * 3};
  if (backed) fill(p, rgb888_to_565(pressed ? mix(BG, LIME, 25) : BG));
  const Pen edge = pen(LIME, LIME, 1.4f);
  beam(p.x0 + 6, p.y0, p.x1 - 6, p.y0, edge); beam(p.x0 + 6, p.y1 - 1, p.x1 - 6, p.y1 - 1, edge);
  beam(p.x0, p.y0 + 6, p.x0, p.y1 - 7, edge); beam(p.x1 - 1, p.y0 + 6, p.x1 - 1, p.y1 - 7, edge);
  beam(p.x0, p.y0 + 6, p.x0 + 6, p.y0, edge); beam(p.x1 - 7, p.y0, p.x1 - 1, p.y0 + 6, edge);
  beam(p.x0, p.y1 - 7, p.x0 + 6, p.y1 - 1, edge); beam(p.x1 - 1, p.y1 - 7, p.x1 - 7, p.y1 - 1, edge);
  const float u = fit(label, 4, p.x1 - p.x0 - 18);
  words((p.x0 + p.x1) / 2, (int)lroundf((p.y0 + p.y1) / 2.0f - 3 * u), label, u, LIME);
}
void scores(const View& v, int y) {
  for (int i = 0; i < MAX_PLAYERS; i++) {
    const int cx = CX - 99 + i * 66;
    dot(cx - 12, y + 9, pen(COLS[i], COLS[i], 4));
    char s[4];
    snprintf(s, sizeof s, "%u", (unsigned)v.score[i]);
    const uint32_t ink = v.page != Page::Play ? INK : v.round->p[i].alive ? HUD : HUD_DIM;
    words(cx + 8, y, s, 3, ink);
    const char* who = seat(v, i);
    if (who == NAMES[i]) continue;   // a bot, or a name the font can't draw: its colour is its name
    char tag[4];
    snprintf(tag, sizeof tag, "%.3s", who);   // under the score, short: the round glass is narrow down here
    words(cx, y + 28, tag, 2, ink);
  }
}
void card(int y0, int y1) {
  fill({60, y0, 420, y1}, rgb888_to_565(BG));
  const Pen edge = pen(mix(BG, COLS[0], 70), COLS[0], 1);
  beam(60, y0, 420, y0, edge); beam(60, y1, 420, y1, edge);
}
const char* hint(const View& v) {
  const Round& r = *v.round;
  if (v.you < 0) return nullptr;
  if (v.holdHome) return "HOLD TO LEAVE";
  if (!r.p[v.you].alive) return v.lab ? nullptr : v.together ? "OUT" : "OUT   TAP TO SKIP";   // the Lab starts over; together the time is everyone's
  if (v.noHop) return "HOP USED";
  if (!r.practice && r.ms > WALL_AT_MS - 5000 && r.ms < WALL_AT_MS) {
    static char s[] = "WALL IN 5";   // 1 to 5 s
    s[8] = (char)('0' + (WALL_AT_MS - r.ms + 999) / 1000);
    return s;
  }
  if (v.hopLeft && v.firstRound && r.ms < 6000) return v.touch ? nullptr : "TAP TO HOP";
  return nullptr;
}
void titlePage(const View& v) {
  fill({70, 110, 410, 380}, rgb888_to_565(BG));
  text(CX, 128, "TANGLE", 9, pen(mix(COLS[0], 0xffffff, 40), COLS[0], 2.4f));
  beam(130, 204, 350, 204, pen(COLS[1], COLS[1], 1.3f));
  words(CX, 232, v.touch ? "DRAG A FINGER" : "TILT TO STEER", 3, INK);
  words(CX, 262, v.touch ? "THE WAY TO GO" : "TAP TO HOP ONCE", 3, INK);
  button(playBox(v.radio || v.labBtn), "PLAY", v.pressedMain);
  if (v.radio) button(TOGETHER, "TOGETHER", v.pressedTogether);
  if (v.labBtn) button(LAB, "LAB", v.pressedLab);
  exitSign(v);
}
// The lobby: you and the boards nearby on Tangle's lobby (lime once in), the gather's seconds; the sign's arrow back.
void lobbyPage(const View& v) {
  fill(canvas::FULL, rgb888_to_565(BG));
  text(CX, 100, "TOGETHER", 5, pen(mix(COLS[1], 0xffffff, 40), COLS[1], 1.8f));
  beam(150, 150, 330, 150, pen(COLS[0], COLS[0], 1.2f));
  const auto& l = v.lobby;
  words(CX, 168, "YOU", 3, LIME);
  for (int i = 0; i < l.n; i++) words(CX, 196 + i * 28, l.name[i], 3, l.in[i] ? LIME : HUD_DIM);
  char s[24];
  if (v.together) snprintf(s, sizeof s, "STARTING");
  else if (!l.ready) snprintf(s, sizeof s, "RADIO ON...");
  else if (l.goIn) snprintf(s, sizeof s, "STARTS IN %u", (unsigned)l.goIn);
  else snprintf(s, sizeof s, l.n ? "WAITING FOR THEM" : "LOOKING FOR BOARDS");
  words(CX, 284, s, 2.4f, INK);
  exitSign(v);
}
void countPage(const View& v) {
  const int left = std::clamp((int)((v.countLeftMs + 499) / 500), 1, 3);   // 3, 2, 1 over the count's 1.5 s
  const char d[2] = {(char)('0' + left), 0};
  fill({CX - 60, CY - 60, CX + 61, CY + 61}, rgb888_to_565(BG));
  text(CX, CY - 30, d, 10, pen(0xffffff, COLS[0], 2.6f));
  const Pen ringPen = pen(v.holding >= 1 ? LIME : COLS[0], COLS[0], 1.6f);
  for (int i = 0; i < (int)(v.holding * 48); i++) {
    const float a = -1.5708f + i * 6.2832f / 48;
    dot(CX + cosf(a) * 56, CY + sinf(a) * 56, ringPen);
  }
  // Under the bottom starts, where the scores go in play (no score row here).
  words(CX, 384, v.touch ? "DRAG A FINGER" : "HOLD IT LIKE YOU PLAY", 2.1f, INK);
  words(CX, 412, v.touch ? "THE WAY TO GO" : "THEN KEEP STILL", 2.1f, INK);
}
// A hold's fill along a button's foot: KNOBS in practice, RESET on the knob page.
void holdBar(const ui::Box& b, float hold) {
  if (hold <= 0) return;
  const int x0 = b.x * 3 + 8, y = (b.y + b.h) * 3 - 8;
  beam(x0, y, x0 + (b.w * 3 - 16) * hold, y, pen(LIME, LIME, 1.4f));
}
void playPage(const View& v) {
  const char* h = hint(v);
  // Out, it reads bright: no line of yours is left to hide (playtest: a young player missed a dim OUT).
  if (h) words(CX, 330, h, 2.8f, v.fast ? INK : HUD);
  if (!v.lab) { scores(v, 398); return; }
  char s[24];
  snprintf(s, sizeof s, "HOLES %d/%d", v.passed, v.tried);   // passed of tried
  words(CX, 360, s, 2.8f, HUD);
  button(LAB_KNOBS, v.holdLab ? "HOLD" : "KNOBS", false, false);
  holdBar(LAB_KNOBS, v.labHold);
}
// The Lab's knobs: three a page, each its name, its value and a minus and a plus; the page and its arrows; PLAY (the
// practice), USE THESE (solo rounds on this board till RESET or a restart) and RESET; the sign's arrow to the title.
void labPage(const View& v) {
  fill(canvas::FULL, rgb888_to_565(BG));
  const auto& k = v.knobs;
  words(156, 42, "LAB", 3, LIME);
  char pg[24];
  snprintf(pg, sizeof pg, "%d/%d", k.page + 1, lab::PAGES);
  words(324, 42, pg, 3, INK);
  for (int r = 0; r < lab::ROWS; r++) {
    const int y = labStep(2 * r).y * 3;
    words(CX, y + 6, k.label[r], fit(k.label[r], 2, 120), HUD);   // clear of the minus and plus (168..312)
    words(CX, y + 30, k.value[r], fit(k.value[r], 3, 120), INK);
    button(labStep(2 * r), "-", k.pressed == 2 * r);
    button(labStep(2 * r + 1), "+", k.pressed == 2 * r + 1);
  }
  const char* const NAMES_[] = {"<", ">", "PLAY", k.inUse ? "IN USE" : "USE THESE", v.holdLab ? "HOLD" : "RESET"};
  for (int b = 6; b < LAB_BOXES; b++) button(labBox(b), NAMES_[b - 6], k.pressed == b);
  holdBar(LAB_RESET, v.labHold);
  exitSign(v);
  if (!k.note) return;
  card(120, 330);
  words(CX, 150, "KEPT FOR SOLO ROUNDS", 2.2f, INK);
  words(CX, 190, "ON THIS BOARD", 2.2f, INK);
  words(CX, 230, "UNTIL RESET OR A RESTART", 2.2f, INK);
  words(CX, 284, "TAP TO GO ON", 2.2f, HUD);
}
// The round card's headline: who took the round, in their colour.
void overHead(const View& v, int w) {
  char s[24];
  if (v.waiting) snprintf(s, sizeof s, "BACK NEXT ROUND");   // a round played apart: not the party's, no points
  else if (w < 0) snprintf(s, sizeof s, "NOBODY TAKES IT");
  else if (w == v.you) snprintf(s, sizeof s, "ROUND TO YOU");
  else snprintf(s, sizeof s, "%s TAKES IT", seat(v, w));
  const uint32_t c = w < 0 || v.waiting ? INK : COLS[w];
  text(CX, 206, s, fit(s, 4, 340), pen(mix(c, 0xffffff, w < 0 ? 0 : 30), c, 1.8f));
}
void overPage(const View& v) {
  const Round& r = *v.round;
  scores(v, 398);
  exitSign(v);
  if (v.pageMs < OVER_CARD_MS) return;   // the crash first
  card(190, 290);
  overHead(v, r.winner);
  char f[48];
  const int got = v.you >= 0 && !v.waiting ? points(r, v.you) : 0;
  int top = 0, atTop = 0;   // a tie at 10 or more: the match goes on
  for (int i = 0; i < MAX_PLAYERS; i++) top = std::max(top, (int)v.score[i]);
  for (int i = 0; i < MAX_PLAYERS; i++) atTop += v.score[i] == top;
  char goal[24] = "FIRST TO 10";
  static_assert(WIN_POINTS == 10, "the goal's text");
  if (top >= WIN_POINTS && atTop > 1) snprintf(goal, sizeof goal, "TIED ON TOP");
  else if (top >= WIN_POINTS) {   // the match ends here: say who got there, before the next page names them
    const int m = v.matchWinner;
    if (m == v.you) snprintf(goal, sizeof goal, "YOU HAVE %d", top);
    else if (m >= 0) snprintf(goal, sizeof goal, "%s HAS %d", seat(v, m), top);
  }
  if (got) snprintf(f, sizeof f, "+%d FOR YOU   %s", got, goal);
  else snprintf(f, sizeof f, "%s", goal);
  words(CX, 252, f, fit(f, 2.4f, 340), INK);
}
// Together: a board just gone, under the trails like the hints.
void notice(const View& v) {
  if (v.apart && v.page != Page::Over) { words(CX, 152, APART_NOTE, fit(APART_NOTE, 2.2f, 340), HUD); return; }
  if (v.leftSeat < 0) return;
  char s[32];
  snprintf(s, sizeof s, LEFT_NOTE, seat(v, v.leftSeat));
  words(CX, 152, s, fit(s, 2.2f, 340), HUD);
}
// Together, the Win page's line under AGAIN: this board waits for the host's, one wants again, or a board just gone.
void winLine(const View& v) {
  char s[32] = "";
  if (v.waitSeat >= 0) snprintf(s, sizeof s, "WAITING FOR %s", seat(v, v.waitSeat));
  else if (v.againSeat >= 0) snprintf(s, sizeof s, "%s WANTS AGAIN", seat(v, v.againSeat));   // before a left note
  else if (v.leftSeat >= 0) snprintf(s, sizeof s, LEFT_NOTE, seat(v, v.leftSeat));
  if (*s) words(CX, 400, s, fit(s, 2.4f, 290), v.waitSeat < 0 && v.againSeat < 0 ? HUD : LIME);
}
void winPage(const View& v) {
  fill(canvas::FULL, rgb888_to_565(BG));
  const int w = v.matchWinner;
  char s[24];
  if (w == v.you) snprintf(s, sizeof s, "YOU WIN");
  else snprintf(s, sizeof s, "%s WINS", seat(v, w < 0 ? 0 : w));
  const uint32_t c = COLS[w < 0 ? 0 : w];
  text(CX, 110, s, fit(s, 6, 380), pen(mix(c, 0xffffff, 40), c, 2.2f));
  for (int i = 0; i < MAX_PLAYERS; i++) {
    const int y = 178 + i * 30;
    const uint32_t ink = i == w ? 0xffffff : INK;
    dot(CX - 128, y + 9, pen(COLS[i], COLS[i], 4));
    const char* who = i == v.you ? "YOU" : seat(v, i);
    words(CX - 52, y + 1, who, fit(who, 2.6f, 116), ink);
    char n[4];
    snprintf(n, sizeof n, "%u", (unsigned)v.score[i]);
    words(CX + 80, y + 1, n, 2.6f, ink);
  }
  winLine(v);
  button(MAIN, "AGAIN", v.pressedMain);
  exitSign(v);
}
// The how-to card (os/howto.h) over the round about to start, in Phosphor: stroke capitals, lime ring and pill.
uint32_t rgb888(uint16_t c) { return gfx565::rgb888(c); }
void cardText(const char* s, int cx, int top, uint16_t c, bool big) { words(cx, top, s, big ? 3.5f : 2.8f, rgb888(c)); }
void cardPage(const View& v) {
  static const howto::Look LOOK = {rgb888_to_565(INK), rgb888_to_565(mix(BG, LIME, 60)), rgb888_to_565(GRID_RGB),
                                   rgb888_to_565(mix(BG, COLS[0], 45)), rgb888_to_565(BG), rgb888_to_565(0xffb07a),
                                   rgb888_to_565(LIME), cardText};
  howto::draw(*v.card, v.card->pose() == howto::TAP ? TOUCH_LINES : LINES, LOOK);
  exitSign(v);
}
void overlays(const View& v) {
  static void (*const PAGES[])(const View&) = {titlePage, countPage, playPage, overPage, winPage, lobbyPage, labPage, cardPage};   // by Page
  PAGES[(int)v.page](v);
}
bool flat(Page p) { return p == Page::Win || p == Page::Lobby || p == Page::Lab; }   // a page of its own, no arena
void whole(const View& v) {
  const CBox c = canvas::clipBox();
  clip_ = c; dst_ = gfx565::fb;
  for (int y = c.y0; y < c.y1; y++) memcpy(gfx565::fb + y * W + c.x0, layer_ + y * W + c.x0, (size_t)(c.x1 - c.x0) * 2);
  if (flat(v.page)) { overlays(v); return; }
  arenaWall(*v.round);
  notice(v);
  if (v.page == Page::Count || v.page == Page::Play) exitSign(v, v.exitHold);
  if (v.page == Page::Play) overlays(v);   // the words lie under the heads, as the trails lie over them
  heads(v);
  effects(v);
  if (v.page != Page::Play) overlays(v);
}
uint32_t lookLab(const View& v, uint32_t h) {   // the Lab's part of look()
  auto add = [&h](uint32_t x) { h = (h ^ x) * 16777619u; };
  add(v.labBtn); add(v.pressedLab); add(v.lab); add(v.touch); add((uint32_t)v.tried); add((uint32_t)v.passed);
  add((uint32_t)(v.labHold * 40)); add(v.holdLab);
  if (v.page != Page::Lab) return h;
  const auto& k = v.knobs;
  add((uint32_t)k.page); add(k.inUse); add(k.note); add((uint32_t)(k.pressed + 1));
  for (const auto& val : k.value) for (const char* q = val; *q; q++) add((uint8_t)*q);
  return h;
}
uint32_t look(const View& v) {
  const Round& r = *v.round;
  uint32_t h = 2166136261u;
  auto add = [&h](uint32_t x) { h = (h ^ x) * 16777619u; };
  add((uint32_t)v.page); add(v.roundNo); add((uint32_t)wallStep(r)); add(v.pressedMain); add((uint32_t)(v.exitHold * 40));
  add(v.signDown);
  if (v.page == Page::Card) { add(v.card->phase()); add(v.card->elbows()); add((uint32_t)v.card->key()); }
  for (int i = 0; i < MAX_PLAYERS; i++) { add(v.score[i]); add(r.p[i].alive); }
  if (v.page == Page::Count) { add(v.countLeftMs / 500); add((uint32_t)(v.holding * 48)); }
  const char* hn = v.page == Page::Play ? hint(v) : nullptr;
  for (const char* q = hn; q && *q; q++) add((uint8_t)*q);
  add(v.fast); add(v.hopLeft); add(youMark(v)); add(v.page == Page::Over && v.pageMs >= OVER_CARD_MS);
  add(v.radio); add(v.together); add(v.pressedTogether); add(v.apart); add(v.waiting);
  add((uint32_t)(v.leftSeat + 1)); add((uint32_t)(v.againSeat + 1)); add((uint32_t)(v.waitSeat + 1));
  for (const char* n : v.name) for (const char* q = n; q && *q; q++) add((uint8_t)*q);
  h = lookLab(v, h);
  if (v.page == Page::Lobby) {
    const auto& l = v.lobby;
    add((uint32_t)l.n); add(l.goIn); add(l.ready);
    for (int i = 0; i < l.n; i++) { add(l.in[i]); for (const char* q = l.name[i]; *q; q++) add((uint8_t)*q); }
  }
  return h;
}
}  // namespace

void draw(const View& v) {
  if (!layer_) layer_ = new (std::nothrow) uint16_t[W * W];
  if (!layer_) { gfx565::clear(rgb888_to_565(BG)); return; }
  catchUp(v);
  const Round& r = *v.round;
  canvas::Mover m[MAX_PLAYERS + FX_RING + 1];
  int n = 0;
  if (!flat(v.page)) {
    for (int i = 0; i < MAX_PLAYERS; i++) {
      const Player& p = r.p[i];
      m[n++] = {p.alive ? headBox(r, i, i == v.you && youMark(v) ? YOU_PAD : 22) : canvas::NONE, p.alive ? (int)lroundf(p.x * 8) * 7919 + (int)lroundf(p.y * 8) * 31 + (int)(lift(p) * 20) : 0};
    }
    for (const Fx& f : r.fx) m[n++] = {fxBox(r, f), (int)(r.ms - f.ms) / 20};
  }
  frames_.render(m, n, look(v), [&v] { whole(v); });
  for (int i = 0; i < MAX_PLAYERS; i++) { lastX_[i] = r.p[i].x; lastY_[i] = r.p[i].y; }
}
const char* label(const char* name, int seat) {
  if (!name || !*name) return NAMES[seat];
  for (const char* q = name; *q; q++)
    if (*q != ' ' && !glyph(*q)) return NAMES[seat];   // a letter the stroke font lacks (Ukrainian, a symbol)
  return name;
}
void forget() { frames_.reset(); }
void release() { delete[] layer_; layer_ = nullptr; drawn_.ready = false; forget(); }
const gfx::Sprite& icon() { return LAUNCHER_ICON; }
}  // namespace tangle::paint
