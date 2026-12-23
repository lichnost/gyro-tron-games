#include "render.h"
#include <ctype.h>
#include <math.h>
#include <string.h>
#include "gfx.h"
#include "gfx565.h"
#include "physics.h"

#ifdef ESP_PLATFORM
#pragma GCC optimize("O2")   // the board builds -Os; this draws every frame
#endif

namespace marble::paint {
using namespace canvas;   // the painter: span, disc, poly, roundBox, isqrt, rows, clipBox
namespace {
constexpr uint16_t c565(uint32_t c) { return (uint16_t)((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x001F)); }
constexpr uint32_t dim(uint32_t c) {   // the same wood, felt or chalk in shade: 70% of each channel, baked, not blended
  return ((c >> 16 & 255) * 7 / 10) << 16 | ((c >> 8 & 255) * 7 / 10) << 8 | (c & 255) * 7 / 10;
}
// The tray's materials, lit and in shade.
// LINE: the pitch's lines, a pale grass, so the ball and the rails are the only cream things on the felt.
enum Mat : uint8_t { WALNUT_EDGE, WALNUT, MAPLE, GRAIN, LIP, FELT_A, FELT_B, CHALK, NET, NET_LINE, LINE, MAT_COUNT };
constexpr uint32_t MAT_RGB[MAT_COUNT] = {0x3E2615, 0x5A3A22, 0xE3BD83, 0xC99E62, 0xB8915C,
                                         0x2F7D4F, 0x3A8E5C, 0xEFE7D2, 0x1C2E22, 0x8FA08E, 0x7DB88E};
struct Shades { uint16_t c[MAT_COUNT][2]; };
constexpr Shades makeShades() {
  Shades s{};
  for (int i = 0; i < MAT_COUNT; i++) { s.c[i][0] = c565(MAT_RGB[i]); s.c[i][1] = c565(dim(MAT_RGB[i])); }
  return s;
}
constexpr Shades SHADES = makeShades();
constexpr uint32_t BRASS_RGB = 0xD9A441;
constexpr uint16_t BRASS = c565(BRASS_RGB), BRASS_DARK = c565(0xA67A24), BRASS_HI = c565(0xF2CF7A);
constexpr uint16_t RAIL_SIDE = c565(0x8C6A3A), STAR_RING = c565(0x5C4210);
constexpr uint16_t PEG = c565(0xB5452F), PEG_HI = c565(0xD8664B), PEG_DARK = c565(0x86301F), SHINE = c565(0xF6E3C8);
constexpr uint16_t BALL = c565(0xF7F2E6), PENT = c565(0x2A2420), WHITE = c565(0xFFFFFF);
constexpr uint16_t HOLE_DARK = c565(0x16261C), HOLE_DEEP = c565(0x0C150F);
// A ball sinking into a hole darkens in steps (baked colors, not a blend): edge, body, as it goes down.
constexpr uint16_t SUNK_EDGE[3] = {c565(0xC9BFA8), c565(0x8C8575), c565(0x524D44)};
constexpr uint16_t SUNK_BODY[3] = {c565(0xF7F2E6), c565(0xAAA496), c565(0x645F55)};
constexpr int CX = gfx565::CX, CY = gfx565::CY;   // the tray's center
constexpr uint32_t FACE_RGB = 0xF0D5A6;
constexpr uint16_t FACE = c565(FACE_RGB), SIDE = c565(0xB8915C);
constexpr uint32_t INK_RGB[3] = {0x3E2615, 0x7A2418, 0x1E5234};   // walnut, dark lacquer, dark felt: 6.5:1 or more on FACE

// Rings of the tray from the outside in: ring i covers radii from RINGS[i + 1].r up to RINGS[i].r. The first also
// covers the panel's corners; the ones outside PITCH_R are the rim, where the goal's net is cut in.
struct Ring { int16_t r; int8_t mat; };   // mat < 0: the felt (striped, and the halfway line inside the touchline)
constexpr int FELT = -1, FELT_OUT = -2, WALL_SHADE = -3;
constexpr Ring RINGS[] = {{2000, WALNUT_EDGE}, {236, WALNUT}, {217, WALNUT_EDGE}, {214, MAPLE}, {209, GRAIN}, {207, MAPLE},
                          {201, GRAIN}, {199, MAPLE}, {195, GRAIN}, {194, MAPLE}, {191, LIP}, {PITCH_R, WALL_SHADE},
                          {181, FELT_OUT}, {174, LINE}, {171, FELT}, {60, LINE}, {57, FELT}, {6, LINE}};
constexpr int NRINGS = sizeof RINGS / sizeof RINGS[0];

uint16_t felt(int y, int ring, bool shade) {
  const bool line = ring == FELT && y >= CY - 1 && y <= CY + 1;   // the halfway line, inside the touchline only
  const int m = line ? LINE : (y / 40) % 2 ? FELT_B : FELT_A;
  return SHADES.c[m][shade || ring == WALL_SHADE];
}
// A row of the tray being painted: lit or in shade, and where the goal is.
struct Row { int y; bool shade; const Mouth* m; };
// The rim across the goal's box, pixel by pixel in the goal's frame: its mouth shows the net (a 9 px mesh), the rest
// the ring's wood.
void rimRun(const Row& row, int x0, int x1, int mat) {
  const Box& c = clipBox();
  if (x0 < c.x0) x0 = c.x0;
  if (x1 > c.x1) x1 = c.x1;
  const Mouth& m = *row.m;
  const float dy = (float)(row.y - CY);
  for (int x = x0; x < x1; x++) {
    const float dx = (float)(x - CX), lx = dx * m.c + dy * m.s, ly = -dx * m.s + dy * m.c;
    const bool in = ly < 0 && fabsf(lx) < m.half;
    const bool line = (int)floorf(lx + 900) % 9 == 0 || (int)floorf(ly + 900) % 9 == 0;
    gfx565::pixel(x, row.y, SHADES.c[!in ? mat : line ? NET_LINE : NET][row.shade]);
  }
}
// One run of one ring's material, x1 exclusive. In the rim across the goal, the goal's mouth shows the net instead.
void fill(const Row& row, int x0, int x1, int ring) {
  const Ring& g = RINGS[ring];
  if (g.mat < 0) { span(row.y, x0, x1, felt(row.y, g.mat, row.shade)); return; }
  const Box& b = row.m->box;
  if (g.r <= PITCH_R || row.y < b.y0 || row.y >= b.y1 || x1 <= b.x0 || x0 >= b.x1) { span(row.y, x0, x1, SHADES.c[g.mat][row.shade]); return; }
  span(row.y, x0, b.x0, SHADES.c[g.mat][row.shade]);
  span(row.y, b.x1, x1, SHADES.c[g.mat][row.shade]);
  rimRun(row, x0 > b.x0 ? x0 : b.x0, x1 < b.x1 ? x1 : b.x1, g.mat);
}
// The tray along a row from x0 to x1: each ring's part of the row, left and right of the next ring in, never twice.
void trayRow(const Row& row, int x0, int x1) {
  const int dy = row.y - CY;
  int h = 1000;
  for (int i = 0; i < NRINGS; i++) {
    const int in = i + 1 < NRINGS ? isqrt(RINGS[i + 1].r * RINGS[i + 1].r - dy * dy - 1) : -1;
    if (in < 0) { fill(row, x0 > CX - h ? x0 : CX - h, x1 < CX + 1 + h ? x1 : CX + 1 + h, i); return; }
    fill(row, x0 > CX - h ? x0 : CX - h, x1 < CX - in ? x1 : CX - in, i);
    fill(row, x0 > CX + 1 + in ? x0 : CX + 1 + in, x1 < CX + 1 + h ? x1 : CX + 1 + h, i);
    h = in;
  }
}

// 5x7 glyphs for the letter blocks, a row per byte, bit 4 the leftmost column.
struct Glyph { char c; uint8_t rows[7]; };
constexpr Glyph GLYPHS[] = {
  {' ', {0, 0, 0, 0, 0, 0, 0}},   // blank: what any other character draws
  {'0', {14, 17, 19, 21, 25, 17, 14}}, {'1', {4, 12, 4, 4, 4, 4, 14}},   {'2', {14, 17, 1, 2, 4, 8, 31}},
  {'3', {30, 1, 1, 14, 1, 1, 30}},     {'4', {2, 6, 10, 18, 31, 2, 2}},  {'5', {31, 16, 30, 1, 1, 17, 14}},
  {'6', {6, 8, 16, 30, 17, 17, 14}},   {'7', {31, 1, 2, 4, 8, 8, 8}},    {'8', {14, 17, 17, 14, 17, 17, 14}},
  {'9', {14, 17, 17, 15, 1, 2, 12}},   {'G', {14, 17, 16, 23, 17, 17, 15}}, {'O', {14, 17, 17, 17, 17, 17, 14}},
  {'A', {14, 17, 17, 31, 17, 17, 17}}, {'L', {16, 16, 16, 16, 16, 16, 31}}, {'!', {4, 4, 4, 4, 4, 0, 4}},
  // the how-to card's words
  {'B', {30, 17, 17, 30, 17, 17, 30}}, {'D', {30, 17, 17, 17, 17, 17, 30}}, {'E', {31, 16, 16, 30, 16, 16, 31}},
  {'F', {31, 16, 16, 30, 16, 16, 16}}, {'H', {17, 17, 17, 31, 17, 17, 17}}, {'I', {14, 4, 4, 4, 4, 4, 14}},
  {'K', {17, 18, 20, 24, 20, 18, 17}}, {'N', {17, 17, 25, 21, 19, 17, 17}}, {'P', {30, 17, 17, 30, 16, 16, 16}},
  {'R', {30, 17, 17, 30, 20, 18, 17}}, {'S', {15, 16, 16, 14, 1, 1, 30}},   {'T', {31, 4, 4, 4, 4, 4, 4}},
  {'U', {17, 17, 17, 17, 17, 17, 14}}, {'W', {17, 17, 17, 21, 21, 21, 10}}, {'Y', {17, 17, 10, 4, 4, 4, 4}},
  {',', {0, 0, 0, 0, 12, 4, 8}},       {'.', {0, 0, 0, 0, 0, 12, 12}},
};
const Glyph& glyph(char c) {
  for (const Glyph& g : GLYPHS) if (g.c == c) return g;
  return GLYPHS[0];
}
// How a glyph is drawn: its cell size in px, its ink, and the face under it (both RGB888, for the UI audit).
struct Pen { int cell; uint32_t ink, bg; };
// The audit's view of a glyph (gfx::textLog, logical px, rounded outward): its ink box and colors.
void logText(const Box& b, const Pen& p) {
  if (!gfx::textLogEnabled || gfx::textLogCount >= (int)(sizeof gfx::textLog / sizeof *gfx::textLog)) return;
  gfx::textLog[gfx::textLogCount++] = {(int16_t)(b.x0 / 3), (int16_t)(b.y0 / 3), (int16_t)((b.x1 + 2) / 3 - b.x0 / 3),
                                       (int16_t)((b.y1 + 2) / 3 - b.y0 / 3), p.ink, p.bg, true};
}
void cells(const Glyph& g, int x, int y, int s, uint16_t c) {
  for (int r = 0; r < 7; r++)
    for (int k = 0; k < 5; k++)
      if (g.rows[r] >> (4 - k) & 1) roundBox({x + k * s, y + r * s, x + k * s + s, y + r * s + s}, 0, c);
}
void drawGlyph(const Glyph& g, int x, int y, const Pen& p) {
  cells(g, x, y, p.cell, c565(p.ink));
  logText({x, y, x + 5 * p.cell, y + 7 * p.cell}, p);
}
}  // namespace

Mouth mouth(int goalHalf, float angle) {
  Mouth m = {goalHalf, 0, 0, angleKey(angle), NONE};
  const float a = m.key * 3.14159265f / 720;   // drawn at the quarter degree its key names
  m.c = cosf(a); m.s = sinf(a);
  const float w = (float)(goalHalf + POST_R + 8), ys[2] = {-248, -165};
  for (int i = 0; i < 4; i++) {   // the corners of its box in the goal's frame, turned onto the screen
    const float lx = i & 1 ? w : -w, ly = ys[i >> 1];
    const int x = CX + (int)floorf(lx * m.c - ly * m.s), y = CY + (int)floorf(lx * m.s + ly * m.c);
    m.box = i ? unite(m.box, {x - 16, y - 16, x + 17, y + 17}) : Box{x - 16, y - 16, x + 17, y + 17};
  }
  return m;
}
void tray(const Mouth& m) {
  const Box& c = clipBox();
  for (int y = c.y0; y < c.y1; y++) trayRow({y, false, &m}, c.x0, c.x1);
}
void shadow(int x, int y, int r, const Mouth& m) {
  const int cx = x + SHADOW_DX, cy = y + SHADOW_DY;
  const Box& c = clipBox();
  int y0 = cy - r, y1 = cy + r + 1;
  rows(y0, y1);
  for (int yy = y0; yy < y1; yy++) {
    const int h = isqrt(r * r + r - (yy - cy) * (yy - cy));
    trayRow({yy, true, &m}, cx - h < c.x0 ? c.x0 : cx - h, cx + h + 1 > c.x1 ? c.x1 : cx + h + 1);
  }
}
namespace {
// A bar: every px (its center) within r of the segment from (x0, y0) to (x1, y1), shifted by (sx, sy); r is
// counted as disc() counts it. Worked out per row from the segment itself, not a rounded outline, so a slanted bar's
// edges and its layers stay one even width.
struct Bar { const Rail& b; int r, sx, sy; };
struct Range { float lo, hi; };
// Narrows x to where k x + m lies in [a, b].
void within(float k, float m, float a, float b, Range& x) {
  if (k == 0) { if (m < a || m > b) x.hi = -1e9f; return; }
  const float t0 = (a - m) / k, t1 = (b - m) / k;
  x.lo = fmaxf(x.lo, fminf(t0, t1));
  x.hi = fminf(x.hi, fmaxf(t0, t1));
}
Run barRun(const Bar& bar, int y) {
  const float x0 = (float)(bar.b.x0 + bar.sx), y0 = (float)(bar.b.y0 + bar.sy), dx = (float)(bar.b.x1 - bar.b.x0),
              dy = (float)(bar.b.y1 - bar.b.y0), ry = (float)y - y0, r2 = (float)(bar.r * bar.r + bar.r), l2 = dx * dx + dy * dy;
  float lo = 1e9f, hi = -1e9f;
  for (int end = 0; end < 2; end++) {   // the round ends
    const float ey = ry - end * dy, h2 = r2 - ey * ey;
    if (h2 >= 0) { lo = fminf(lo, x0 + end * dx - sqrtf(h2)); hi = fmaxf(hi, x0 + end * dx + sqrtf(h2)); }
  }
  Range s = {-1e9f, 1e9f};   // the straight part: along the segment within it, across it within r
  within(dx, dy * ry - dx * x0, 0, l2, s);
  within(-dy, dx * ry + dy * x0, -sqrtf(r2 * l2), sqrtf(r2 * l2), s);
  if (l2 > 0 && s.lo <= s.hi) { lo = fminf(lo, s.lo); hi = fmaxf(hi, s.hi); }
  return lo > hi ? Run{0, 0} : Run{(int)ceilf(lo), (int)floorf(hi) + 1};
}
template <class F> void barRows(const Bar& bar, F f) {
  const int ys[2] = {bar.b.y0, bar.b.y1};
  int y0 = (ys[0] < ys[1] ? ys[0] : ys[1]) + bar.sy - bar.r, y1 = (ys[0] > ys[1] ? ys[0] : ys[1]) + bar.sy + bar.r + 1;
  rows(y0, y1);
  for (int y = y0; y < y1; y++) { const Run run = barRun(bar, y); if (run.r > run.l) f(y, run); }
}
void shadeBar(const Bar& bar, const Mouth& m) {   // the tray in shade under a bar
  const Box& c = clipBox();
  barRows(bar, [&](int y, const Run& run) { trayRow({y, true, &m}, run.l < c.x0 ? c.x0 : run.l, run.r > c.x1 ? c.x1 : run.r); });
}
}  // namespace
void railShadow(const Rail& b, const Mouth& m) {
  shadeBar({b, RAIL_R, SHADOW_DX, SHADOW_DY}, m);
}
// A wooden bar in three layers, each over every bar before the next so joined bars read as one: its dark side, a
// lit top edge toward the top left, its maple top.
void rail(const Rail& b, int layer) {
  static constexpr struct { int inset, shift; uint16_t c; } LAYERS[3] = {{0, 0, RAIL_SIDE}, {1, -1, SHINE}, {2, 0, SHADES.c[MAPLE][0]}};
  const auto& l = LAYERS[layer];
  barRows({b, RAIL_R - l.inset, l.shift, l.shift}, [&](int y, const Run& run) { span(y, run.l, run.r, l.c); });
}
// A defender's track: a groove pressed into the felt along its line.
void groove(const Rail& b, const Mouth& m) { shadeBar({b, 3, 0, 0}, m); }
// A hole: a dark pocket in the felt with a turned maple lip.
void hole(int x, int y, int r) {
  disc(x, y, r + 3, SHADES.c[LIP][0]);
  disc(x, y, r, HOLE_DARK);
  disc(x + 3, y + 3, r - 6, HOLE_DEEP);
}
// Under a star on the felt: a flat dark brass ring round a pad of felt in shade, so the brass stands off both stripes.
void starPad(int x, int y, int r) {
  disc(x, y, r + 8, STAR_RING);
  disc(x, y, r + 5, SHADES.c[FELT_B][1]);
}
// A star to roll over: five brass points round a middle; unlit, just its dark outline (an empty slot).
void star(int x, int y, int r, bool lit) {
  int pts[10][2];
  for (int i = 0; i < 10; i++) {
    const float a = -1.5708f + i * 0.62832f, k = i & 1 ? 0.45f : 1;
    pts[i][0] = x + (int)lroundf(cosf(a) * r * k); pts[i][1] = y + (int)lroundf(sinf(a) * r * k);
  }
  const uint16_t fill = lit ? BRASS_HI : SHADES.c[WALNUT][1], edge = lit ? BRASS_DARK : SHADES.c[WALNUT_EDGE][0];
  for (int pass = 0; pass < 2; pass++) {   // the edge a px out, then the fill
    const int grow = pass ? 0 : 2;
    int middle[10];
    for (int i = 0; i < 5; i++) {
      const int* in0 = pts[(2 * i + 9) % 10]; const int* tip = pts[2 * i]; const int* in1 = pts[2 * i + 1];
      const int t[6] = {in0[0], in0[1], tip[0], tip[1] - (i == 0 ? grow : 0), in1[0], in1[1]};
      poly(t, 3, pass ? fill : edge);
      middle[2 * i] = in1[0]; middle[2 * i + 1] = in1[1];
    }
    poly(middle, 5, pass ? fill : edge);
    if (!pass && grow) disc(x, y, r * 2 / 5 + grow, edge);
  }
}
// The keeper: a brass peg in a red lacquer band.
void keeper(int x, int y) {
  disc(x, y, 18, BRASS_DARK);
  disc(x - 1, y - 1, 16, PEG);
  disc(x - 1, y - 1, 11, BRASS);
  disc(x - 4, y - 4, 3, BRASS_HI);
}
void peg(int x, int y, int r) {
  disc(x, y, r, PEG_DARK);
  disc(x - 1, y - 1, r - 3, PEG);
  disc(x - r / 4, y - r / 4, r / 2, PEG_HI);
  disc(x - r * 2 / 5, y - r * 2 / 5, r / 7 + 1, SHINE);
}
void post(int x, int y) {
  disc(x, y, POST_R, BRASS_DARK);
  disc(x - 1, y - 1, POST_R - 2, BRASS);
  disc(x - 2, y - 2, 2, BRASS_HI);
}
void ball(int x, int y, int r, int dark) {
  disc(x, y, r, SUNK_EDGE[dark]);
  disc(x - 1, y - 1, r - 2, SUNK_BODY[dark]);
  int p[10];
  for (int i = 0; i < 5; i++) {   // the dark pentagon, point up
    const float a = -1.5708f + i * 1.2566f;
    p[2 * i] = x + (int)lroundf(cosf(a) * r * 0.4f); p[2 * i + 1] = y + (int)lroundf(sinf(a) * r * 0.4f);
  }
  poly(p, 5, PENT);
  if (!dark) disc(x - r * 2 / 5, y - r * 9 / 20, r / 7 + 1, WHITE);
}
// A brass bumper on the wall at the bottom.
void knob(int x, int y) {
  disc(x, y, KNOB_R, BRASS_DARK);
  disc(x - 1, y - 1, KNOB_R - 3, BRASS);
  disc(x - 13, y - 13, 4, BRASS_HI);
}
void coin(int x, int y, int number, int r) {
  disc(x, y, r, BRASS_DARK);
  disc(x - 1, y - 1, r - 3, BRASS);
  const int digits = number >= 10 ? 2 : 1, cell = r >= 30 ? 5 - (digits - 1) : 4 - (digits - 1), w = digits * 5 * cell + (digits - 1) * cell;
  if (digits == 2) drawGlyph(glyph((char)('0' + number / 10 % 10)), x - w / 2, y - 7 * cell / 2, {cell, INK_RGB[0], BRASS_RGB});
  drawGlyph(glyph((char)('0' + number % 10)), x + w / 2 - 5 * cell, y - 7 * cell / 2, {cell, INK_RGB[0], BRASS_RGB});
}
void playButton(int x, int y, bool pressed) {
  if (pressed) y += 2;
  disc(x, y, 40, PEG_DARK);
  disc(x - 1, y - 1, 37, PEG);
  disc(x - 13, y - 14, 8, PEG_HI);
  const int arrow[] = {x - 10, y - 19, x + 21, y, x - 10, y + 19};
  poly(arrow, 3, BALL);
}
void flag(int x, int y, float angle, int dir) {   // drawn as at the top, turned with the goal about its post
  static const int CLOTH[] = {0, -2, 56, -22, 0, -42}, STRIPE[] = {0, -15, 22, -22, 0, -29};
  const float c = cosf(angle), s = sinf(angle);
  int cloth[6], stripe[6];
  for (int i = 0; i < 3; i++) {
    const float cx = (float)(CLOTH[2 * i] * dir), cy = (float)CLOTH[2 * i + 1], sx = (float)(STRIPE[2 * i] * dir), sy = (float)STRIPE[2 * i + 1];
    cloth[2 * i] = x + (int)lroundf(cx * c - cy * s); cloth[2 * i + 1] = y + (int)lroundf(cx * s + cy * c);
    stripe[2 * i] = x + (int)lroundf(sx * c - sy * s); stripe[2 * i + 1] = y + (int)lroundf(sx * s + sy * c);
  }
  poly(cloth, 3, PEG);
  poly(stripe, 3, BALL);
  post(x, y);
}
// Confetti falling through the whole glass for CONFETTI_MS after `ms` = 0, in the tray's own colors; then gone.
void confetti(uint32_t ms) {
  static const uint16_t COLORS[4] = {PEG, BRASS, SHADES.c[CHALK][0], PEG_HI};
  if (ms >= CONFETTI_MS) return;
  const float t = ms / 1000.0f;
  for (int i = 0; i < 28; i++) {
    const uint32_t h = (uint32_t)(i + 1) * 2654435761u;
    const int x = 60 + (int)(h % 360) + (int)lroundf(sinf(t * 4 + i) * (8 + (h >> 5) % 10));
    const int y = -20 - (int)((h >> 9) % 220) + (int)lroundf(t * (240 + (h >> 17) % 90));
    const int w = i & 1 ? 10 : 6, hgt = i & 1 ? 6 : 10;
    roundBox({x, y, x + w, y + hgt}, 0, COLORS[i % 4]);
  }
}
void blocks(const char* s, int x, int y, int cell) {
  int n = 0;
  while (s[n]) n++;
  const int w = 5 * cell + 2 * cell, gap = cell;
  int bx = x - (n * w + (n - 1) * gap) / 2;
  for (int i = 0; i < n; i++, bx += w + gap) {
    roundBox({bx, y + cell, bx + w, y + 10 * cell}, cell * 2, SIDE);   // the block's side, below its face
    roundBox({bx, y, bx + w, y + 9 * cell}, cell * 2, FACE);
    drawGlyph(glyph(s[i]), bx + cell, y + cell, {cell, INK_RGB[i % 3], FACE_RGB});
  }
}
bool canSpell(const char* s) {
  for (; *s; s++)
    if (*s != ' ' && &glyph((char)toupper((unsigned char)*s)) == &GLYPHS[0]) return false;
  return true;
}
// The how-to card's words: capitals in the 5x7 glyphs, cells of 4 px for the hold line and 3 for the rest, one line
// logged for the UI audit over the card's darkened tray (or, for the start line, the brass pill).
namespace {
constexpr uint32_t CARD_INK = 0xEFE7D2, CARD_PILL = BRASS_RGB, CARD_BG = 0x173E27;   // chalk, brass; felt in the shade
void cardText(const char* s, int cx, int top, uint16_t c, bool big) {
  const int cell = big ? 4 : 3, n = (int)strlen(s), w = n * 6 * cell - cell;
  int x = cx - w / 2;
  for (int i = 0; i < n; i++, x += 6 * cell) cells(glyph((char)toupper((unsigned char)s[i])), x, top, cell, c);
  const bool pill = c == c565(INK_RGB[0]);
  logText({cx - w / 2, top, cx - w / 2 + w, top + 7 * cell}, {cell, pill ? INK_RGB[0] : c == BRASS ? CARD_PILL : CARD_INK, pill ? CARD_PILL : CARD_BG});
}
}  // namespace
void card(const howto::Card& c, const howto::Lines& lines) {
  static const howto::Look LOOK = {c565(CARD_INK), BRASS, SHADES.c[WALNUT][0], SHADES.c[MAPLE][0], SHADES.c[FELT_A][0],
                                   c565(0xEDBE94), c565(INK_RGB[0]), cardText};
  howto::draw(c, lines, LOOK);
}
}  // namespace marble::paint
