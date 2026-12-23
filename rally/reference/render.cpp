#include "launcher_icon.h"
#include "render.h"
#include <math.h>
#include <initializer_list>
#include <new>
#include <stdio.h>
#include <string.h>
#include "assets.h"
#include "font.h"
#include "fonts.h"
#include "gfx565.h"
#include "palette.h"
#include "pictures.h"
#include "save.h"
#include "utf8.h"

#ifdef ESP_PLATFORM
#pragma GCC optimize("O2")   // the board builds -Os; this draws every frame
#endif

// The look follows the approved reference boards (docs/superpowers/specs/porthole-racing/assets/reference/): Style 2
// panels 2A-2D and the four-track showcase. Pictures come from tools/pictures.py, the font and road colors from
// tools/art.py; everything is a flat fill or a pre-made picture, no runtime blending.
namespace racing::paint {
namespace {
// Rally's own interface colors: a navy-black plate, white and gold numerals with a black outline, a race-orange accent.
constexpr uint32_t INK = 0x141623, PLATE = 0x1F2438, PLATE_HI = 0x343C5C, RIM = 0x07080C, CREAM = 0xFFF6E4;
constexpr uint32_t DIM = 0x8A8FA3, ORANGE = 0xFF8A1E, CYAN = 0x45E3FF, GOLD = 0xFFD23A, GREEN = 0x7BE07B;
constexpr uint32_t HELD = 0xFF5A36;   // the speed held back by a trap
constexpr uint32_t RING = 0xDCE2EC, STEEL = 0xB4BCC6, STEEL_DARK = 0x5C6470;
constexpr uint32_t SKIN = 0xF2C49C;   // the hands on the ring page's wheel
constexpr float MPH_AT_TOP = 90;
constexpr int HORIZON = 228, CAR_ROW = 402, CAR_DEPTH = CAR_ROW - HORIZON, PIC_SCALE = 2;
constexpr float DEPTH_K = 6.0f * CAR_DEPTH;   // z (m ahead of the camera) = DEPTH_K / rows below the horizon
constexpr float CAMERA_BACK = 6, ROAD_SLOPE = 1.25f, CURVE_K = 0.0042f;
constexpr int ROWS = 480 - HORIZON;
float scroll = 0, scrollDist = 0;          // the skyline slides the way the road bends

void fill(int x, int y, int w, int h, uint32_t c) { gfx565::rect(x, y, w, h, rgb888_to_565(c)); }

// ---- text: Russo One (fonts.h), four sizes picked by the old scale numbers so layouts read 2 = body ... 8 = countdown.
// y is the top of the capitals, as before, so a line sits where its letters start.
const font::Font& face(int scale) { return scale <= 2 ? fonts::SMALL : scale == 3 ? fonts::LABEL : scale <= 5 ? fonts::BIG : fonts::GIANT; }
int capTop(const font::Font& f) { return f.lineHeight - f.baseLine - f.glyphs['H' - 31].boxH; }   // line top to cap top
int textWidth(const char* s, int scale) { return font::textWidth(face(scale), s); }
void ink(int x, int y, const char* s, int scale, uint16_t c) { font::text(face(scale), s, x, y - capTop(face(scale)), c); }
void text(int x, int y, const char* s, int scale, uint32_t color) {   // font::text logs the line for the UI audit
  ink(x, y, s, scale, rgb888_to_565(color));
}
void centered(int cx, int y, const char* s, int scale, uint32_t color) { text(cx - textWidth(s, scale) / 2, y, s, scale, color); }
// The reference HUD's numerals: bright letters in a thick black outline, straight on the scene. Only the fill is
// logged, against the outline it sits on.
void outlined(int x, int y, const char* s, int scale, uint32_t color) {
  const int t = scale > 3 ? 3 : 2;
  const bool logging = gfx::textLogEnabled;
  gfx::textLogEnabled = false;
  for (int dy = -t; dy <= t; dy += t) for (int dx = -t; dx <= t; dx += t) if (dx || dy) ink(x + dx, y + dy, s, scale, rgb888_to_565(RIM));
  ink(x, y, s, scale, rgb888_to_565(color));
  gfx::textLogEnabled = logging;
  const font::Font& f = face(scale);
  if (logging && gfx::textLogCount < gfx::TEXT_LOG_MAX)
    gfx::textLog[gfx::textLogCount++] = {(int16_t)((x - t) / 3), (int16_t)((y - t) / 3), (int16_t)((textWidth(s, scale) + 2 * t + 2) / 3),
                                         (int16_t)((f.lineHeight - f.baseLine - capTop(f) + 2 * t + 2) / 3), color, RIM, true};
}

// ---- pictures
void pic(const pic::Pic& p, int x, int y, int scale, bool dim = false) {
  for (int sy = 0; sy < p.h; sy++)
    for (int sx = 0; sx < p.w; sx++) {
      const uint8_t c = p.px[sy * p.w + sx];
      if (c != pic::CLEAR && (!dim || ((sx + sy) & 1))) gfx565::rect(x + sx * scale, y + sy * scale, scale, scale, p.pal[c]);
    }
}
// Nearest-neighbor at any size, anchored at its bottom center: how far things shrink toward the horizon.
void scaled(const pic::Pic& p, int cx, int bottom, float scale, uint16_t flash = 0) {   // flash: one solid color
  const int w = (int)(p.w * scale + 0.5f), h = (int)(p.h * scale + 0.5f);
  if (w < 1 || h < 1) return;
  const int x0 = cx - w / 2, y0 = bottom - h;
  const int from = x0 < 0 ? -x0 : 0, to = x0 + w > 480 ? 480 - x0 : w;   // only the columns on the panel
  if (from >= to) return;
  for (int y = y0 < 0 ? -y0 : 0; y < h && y0 + y < 480; y++) {
    const uint8_t* src = p.px + (y * p.h / h) * p.w;
    uint16_t* out = gfx565::fb + (y0 + y) * 480 + x0;
    for (int x = from; x < to; x++) {
      const uint8_t c = src[x * p.w / w];
      if (c != pic::CLEAR) out[x] = flash ? flash : p.pal[c];
    }
  }
}

// The car's drawn frames (tools/pictures.py): straight, leaning into a left turn, a right one. A car leans once its
// steering (-1..1) is past LEAN_ON and straightens under LEAN_OFF, so a wheel held near the edge does not flicker.
enum { STRAIGHT, LEFT, RIGHT };
constexpr float LEAN_ON = 0.4f, LEAN_OFF = 0.25f;
int lean(float steer, int& frame) {
  if (steer < -LEAN_ON) frame = LEFT;
  else if (steer > LEAN_ON) frame = RIGHT;
  else if (fabsf(steer) < LEAN_OFF) frame = STRAIGHT;
  return frame;
}
int kidLean(float steer) { static int frame = STRAIGHT; return lean(steer, frame); }
// The kid's car (garage.h): its paint (tools/pictures.py, the rivals' recolor) and a stripe over the body, colored by
// the stock car's shade under it, two tones; on a light paint the stripe goes dark so it shows.
constexpr uint32_t STRIPE_TONE[STRIPES][2] = {{0, 0}, {CREAM, 0xC8CCD8}, {GOLD, ORANGE}, {GOLD, 0xE0A020}};
constexpr uint32_t STRIPE_ON_LIGHT[STRIPES][2] = {{0, 0}, {PLATE, INK}, {HELD, 0xC8301E}, {PLATE, INK}};
constexpr bool LIGHT_PAINT[PAINTS] = {false, false, false, false, false, true, false, true, true};   // White, Gold, Chrome
const pic::Pic& kidCar(int paint, int stripe, int frame = STRAIGHT) {
  paint = paint < PAINTS ? paint : 0; stripe = stripe < STRIPES ? stripe : 0;
  if (!stripe) return *pic::PAINT[frame][paint];
  // The car's palette with the stripe's two tones in its last two entries (the kit's palette leaves them free).
  constexpr int LIGHT = 254, SHADE = 255;
  static_assert(sizeof pic::PAL_KIT / sizeof pic::PAL_KIT[0] <= LIGHT, "the kit palette leaves room for two tones");
  static_assert(sizeof pic::CAR0_L_PX == sizeof pic::CAR0_PX && sizeof pic::CAR0_R_PX == sizeof pic::CAR0_PX, "every frame one size");
  static uint8_t px[sizeof pic::CAR0_PX];
  static uint16_t pal[256];
  static pic::Pic out{pic::CAR0.w, pic::CAR0.h, px, pal};
  static int made = -1;
  if (made == (frame * PAINTS + paint) * STRIPES + stripe) return out;
  made = (frame * PAINTS + paint) * STRIPES + stripe;
  const pic::Pic& base = *pic::PAINT[frame][paint];
  const pic::Pic& stock = *pic::PAINT[frame][0];
  const uint8_t* mask = pic::STRIPE[frame][stripe];
  const uint32_t* tone = LIGHT_PAINT[paint] ? STRIPE_ON_LIGHT[stripe] : STRIPE_TONE[stripe];
  memcpy(pal, pic::PAL_KIT, sizeof pic::PAL_KIT);
  pal[LIGHT] = rgb888_to_565(tone[0]); pal[SHADE] = rgb888_to_565(tone[1]);
  for (int i = 0; i < base.w * base.h; i++) {
    const bool on = mask[i / 8] >> (i % 8) & 1;
    px[i] = on ? ((pic::PAL_KIT[stock.px[i]] >> 11) >= 20 ? LIGHT : SHADE) : base.px[i];   // the red's light or shade
  }
  return out;
}
// A five-point star in gold, the star of the kid's balance and of a price.
void star(int cx, int cy, int r, uint32_t color) {
  float vx[10], vy[10];
  for (int k = 0; k < 10; k++) {
    const float a = k * 3.14159265f / 5, rr = k % 2 ? r * 0.45f : (float)r;
    vx[k] = cx + rr * sinf(a); vy[k] = cy - rr * cosf(a);
  }
  const uint16_t c = rgb888_to_565(color);
  for (int y = cy - r; y <= cy + r; y++)
    for (int x = cx - r; x <= cx + r; x++) {
      bool in = false;   // even-odd rule over the star's outline
      for (int i = 0, j = 9; i < 10; j = i++)
        if ((vy[i] > y) != (vy[j] > y) && x < (vx[j] - vx[i]) * (y - vy[i]) / (vy[j] - vy[i]) + vx[i]) in = !in;
      if (in) gfx565::pixel(x, y, c);
    }
}
// "<star> 124": a star and a number (or "+1"), centered on cx.
void starText(int cx, int y, const char* t, uint32_t color, int scale = 2) {
  const int w = textWidth(t, scale), r = scale > 2 ? 13 : 10, x = cx - (w + 2 * r + 8) / 2;
  star(x + r, y + (scale > 2 ? 12 : 8), r, GOLD);
  text(x + 2 * r + 8, y, t, scale, color);
}

// ---- interface pieces
void plate(const ui::Box& b, uint32_t face, uint32_t rim) {
  const gfx565::Rect r = {b.x * 3, b.y * 3, b.w * 3, b.h * 3};
  gfx565::roundRect(r, 14, rgb888_to_565(rim));
  gfx565::roundRect({r.x + 4, r.y + 4, r.w - 8, r.h - 8}, 11, rgb888_to_565(face));
}
void button(const ui::Box& b, const char* label, bool on) {
  UiAudit::add(b.x, b.y, b.w, b.h);
  plate(b, on ? PLATE_HI : INK, on ? ORANGE : PLATE);
  centered(b.x * 3 + b.w * 3 / 2, b.y * 3 + b.h * 3 / 2 - 10, label, 2, on ? CREAM : DIM);
}
void heading(int y, const char* s, int scale, uint32_t color) { centered(240, y, s, scale, color); }
void pill(int y, const char* s, uint32_t color) {   // a line of news, ink on a colored pill
  const int w = textWidth(s, 2) + 30;
  gfx565::roundRect({240 - w / 2, y, w, 34}, 14, rgb888_to_565(color));
  centered(240, y + 8, s, 2, INK);
}
void sky(int track, int bottom) {   // flat bands from the theme's two sky colors, then its clouds
  const art::Theme& t = art::THEME[track];
  for (int i = 0; i < 6; i++) {
    auto mix = [&](int s) { return (((t.skyTop >> s & 255) * (5 - i) + (t.skyLow >> s & 255) * i) / 5) << s; };
    fill(0, bottom * i / 6, 480, bottom / 6 + 1, mix(16) | mix(8) | mix(0));
  }
}
void clouds(int track, int offset) {
  if (track == 1 || track == 3) return;   // Industrial's sunset haze and Night Run's indigo stay clear
  const pic::Pic& c = pic::CLOUDS;
  for (int x = -((offset / 2) % 360 + 360) % 360 - 60; x < 480; x += 360) pic(c, x, 34, 2);
}
// The skyline at 2x, mirrored every other tile so it repeats without a seam, its bottom row on the horizon.
void skyline(int track, int bottom, int offset) {
  const pic::Pic& b = *pic::BACKDROP[track];
  const int top = bottom - b.h * 2, start = (offset % (2 * b.w) + 2 * b.w) % (2 * b.w);
  for (int y = 0; y < b.h; y++) {
    const int py = top + y * 2;
    if (py < 0 || py + 1 >= 480) continue;
    const uint8_t* row = b.px + y * b.w;
    uint16_t* out = gfx565::fb + py * 480;
    for (int x = 0, u = start; x < 240; x++, u = u + 1 == 2 * b.w ? 0 : u + 1) {
      const uint8_t c = row[u < b.w ? u : 2 * b.w - 1 - u];
      if (c != pic::CLEAR) out[2 * x] = out[2 * x + 1] = b.pal[c];
    }
    memcpy(out + 480, out, 480 * sizeof(uint16_t));   // each art row covers two panel rows
  }
}

// ---- the road. Its per-row tables and the list of things on it live on the heap (PSRAM on the board), allocated
// at the first race frame, never at static init: internal RAM stays free for the wireless update's screen and TLS.
struct Thing {   // size: drawn bigger than life; copies: the picture repeated side by side
  float z; const pic::Pic* p; float x, lift = 0; bool shadow = false; float size = 1; bool flames = false; int copies = 1;
  const pic::Pic* flag = nullptr;   // the other kid's avatar over their car (a race together)
  uint32_t struckMs = 0;            // a rival a rocket just hit: it shakes side to side and flashes cream
};
constexpr int MAX_THINGS = 48;
// The speed arc hugs the top rim: SEGMENTS slots across ARC_DEG either side of 12 o'clock, between ARC_IN and ARC_OUT,
// with a gap of GAP_DEG either side of 12 o'clock for the home sign.
// Which slot each of its pixels belongs to (or its dark rim) is worked out once, so a frame only looks it up.
constexpr int SEGMENTS = 24, ARC_IN = 210, ARC_OUT = 228, ARC_MAX = 9000, ARC_RIM = 255;
constexpr float ARC_DEG = 56, GAP_DEG = 15;
struct Scratch {
  int16_t center[ROWS], half[ROWS];   // road center and half-width for each row below the horizon
  float z[ROWS];
  Thing things[MAX_THINGS];
  int n;
  uint32_t arc[ARC_MAX];              // panel offset << 8 | slot (ARC_RIM: the dark edge and the gaps)
  int arcCount;
};
Scratch* sc = nullptr;
void buildArc();   // with the HUD, below
struct Camera { const Race* r; int track; float dist, x; const Duo* duo; const pic::Pic* me; int lookalike; };
// An obstacle is drawn exactly as wide as it hits (2 * w, race.cpp obstacles), its picture scaled up to that; a narrow
// picture (Industrial's crate stack) is repeated side by side rather than stretched past 1.5 times the car's scale.
float obstaclePx(const Feature& o) { return 2 * o.w / 100.0f * ROAD_SLOPE * CAR_DEPTH; }   // at the car's depth
int obstacleCopies(int track, const Feature& o) {
  const int n = (int)ceilf(obstaclePx(o) / (pic::OBSTACLE[track]->w * PIC_SCALE * 1.5f));
  return n < 1 ? 1 : n;
}
float obstacleSize(int track, const Feature& o, int copies) { return obstaclePx(o) / (copies * pic::OBSTACLE[track]->w * PIC_SCALE); }
float rowZ(int y) { return DEPTH_K / (float)(y - HORIZON); }
void project(const Camera& cam) {   // bottom row up: the bend accumulates with distance
  const Track& t = *cam.r->track;
  float offset = 0, slope = 0, lastZ = rowZ(479);
  for (int y = 479; y > HORIZON; y--) {
    const int i = y - HORIZON - 1;
    const float z = rowZ(y), dz = z - lastZ;
    slope += curve(t, cam.dist + z) * CURVE_K * dz;
    offset += slope * dz;
    lastZ = z;
    sc->z[i] = z;
    sc->half[i] = (int16_t)(ROAD_SLOPE * (y - HORIZON));
    sc->center[i] = (int16_t)(240 + (offset - cam.x) * sc->half[i]);
  }
}
bool patchHere(const Track& t, const Feature& o, float z) {
  const float at = featureAt(t, o);
  return o.kind == Kind::Ramp ? (z >= at - 5 && z <= at) : (z >= at && z <= at + featureLen(t, o));
}
void patches(const Camera& cam, int y, float world) {   // ramps, mud, oil, slush, ice, puddles on this row
  const Track& t = *cam.r->track;
  const art::Theme& th = art::THEME[cam.track];
  const int i = y - HORIZON - 1;
  const float z = lapPos(t, world);
  for (int f = 0; f < t.nFeatures; f++) {
    const Feature& o = t.features[f];
    if ((o.kind != Kind::Ramp && o.kind != Kind::Slow && o.kind != Kind::Ice) || !active(o, cam.r->rung) || !patchHere(t, o, z)) continue;
    const int cx = sc->center[i] + (int)(o.x / 100.0f * sc->half[i]), hw = (int)(o.w / 100.0f * sc->half[i]);
    const float at = featureAt(t, o), end = o.kind == Kind::Ramp ? at : at + featureLen(t, o);
    const bool edge = o.kind != Kind::Ramp && (z < at + 1.2f || z > end - 1.2f);
    uint32_t c = o.kind == Kind::Ice ? th.ice : th.hazard, ring = o.kind == Kind::Ice ? th.iceEdge : th.hazardEdge;
    if (o.kind == Kind::Ramp) {   // the showcase's ramp: orange chevrons on a cream face, dark sides
      const float u = (z - (at - 5)) * 1.6f;
      c = ((int)u & 1) ? ORANGE : CREAM;
      ring = RIM;
    }
    fill(cx - hw, y, 2 * hw, 1, edge ? ring : c);
    fill(cx - hw - 3, y, 3, 1, ring); fill(cx + hw, y, 3, 1, ring);
  }
}
void rails(int y, int cx, int hw, float world) {   // guardrails on both shoulders, as in the reference
  const int h = hw / 8 + 1, w = hw / 60 + 1;
  const bool post = (int)floorf(world / 3) != (int)floorf((world + 0.6f) / 3);
  for (int k = -1; k <= 1; k += 2) {
    const int x = cx + k * (int)(hw * (RAIL + CAR_HALF_W));   // where the car's side stops: the rail it leans on
    fill(x - w, y - h, 2 * w, h / 3 + 1, STEEL);
    fill(x - w, y - h + h / 3 + 1, 2 * w, h / 5 + 1, STEEL_DARK);
    if (post) fill(x - w / 2, y - h, w + 1, h, STEEL_DARK);
  }
}
void roadRow(const Camera& cam, int y) {
  const art::Theme& th = art::THEME[cam.track];
  const int i = y - HORIZON - 1, cx = sc->center[i], hw = sc->half[i];
  const float world = cam.dist + sc->z[i];
  const bool band = (int)floorf(world / 6) & 1;
  const int rumble = hw / 7 + 2;   // five spans that never overlap: every pixel of the row written once
  const uint32_t grass = band ? th.grassA : th.grassB, edge = band ? th.rumbleA : th.rumbleB;
  fill(0, y, cx - hw - rumble, 1, grass);
  fill(cx - hw - rumble, y, rumble, 1, edge);
  fill(cx - hw, y, 2 * hw, 1, band ? th.roadA : th.roadB);
  fill(cx + hw, y, rumble, 1, edge);
  fill(cx + hw + rumble, y, 480 - (cx + hw + rumble), 1, grass);
  const int line = hw / 40 + 1 < 2 ? 2 : hw / 40 + 1;   // at least one 2x2 block, so grid2 never drops a far line
  fill(cx - hw + rumble / 2, y, line, 1, CREAM); fill(cx + hw - rumble / 2 - line, y, line, 1, CREAM);
  if ((int)floorf(world / 4) % 3 == 0) {   // dashed lane guides: visual only, steering stays continuous
    fill(cx - line / 2 - line, y, 2 * line, 1, th.lane);
    for (int k = -1; k <= 1; k += 2) fill(cx + k * hw / 2 - line / 2, y, line, 1, CREAM);
  }
  const float lap = lapPos(*cam.r->track, world);
  if (lap < 2 || lap > cam.r->track->length - 2)   // the start/finish line: a checkered band
    for (int x = -hw; x < hw; x += 12) fill(cx + x, y, 6, 1, ((x / 12 + (int)(lap * 2)) & 1) ? CREAM : RIM);
  patches(cam, y, world);
}

// The road on the skyline's 2x grid (docs/pixel-art.md, one grid): each 2x2 block of panel pixels from row `top` down
// takes its top-left pixel. The cars and things drawn after it scale with depth, a named exception.
void grid2(int top) {
  for (int y = top; y + 1 < 480; y += 2) {
    uint16_t* row = gfx565::fb + y * 480;
    for (int x = 0; x < 480; x += 2) row[x + 1] = row[x];
    memcpy(row + 480, row, 480 * sizeof(uint16_t));
  }
}

// ---- things beside and on the road, far to near
void add(const Thing& t) {
  if (t.z < 1.5f || t.z > rowZ(HORIZON + 3) || sc->n >= MAX_THINGS) return;
  sc->things[sc->n++] = t;
}
void placeTrack(const Camera& cam) {
  const Track& t = *cam.r->track;
  for (int f = 0; f < t.nFeatures; f++) {
    const Feature& o = t.features[f];
    if (!active(o, cam.r->rung)) continue;
    const float ahead = featureAt(t, o) - lapPos(t, cam.dist);
    const float z = ahead < -10 ? ahead + t.length : ahead;
    if (o.kind == Kind::Obstacle) {
      const int copies = obstacleCopies(cam.track, o);
      add({z + featureLen(t, o) / 2, pic::OBSTACLE[cam.track], o.x / 100.0f, 0, false, obstacleSize(cam.track, o, copies), false, copies});
    }
    if (o.kind == Kind::Pickup && !(cam.r->taken & (1u << f)))
      add({z, pic::PICKUP[o.item], o.x / 100.0f, o.raised ? 0.9f : 0.15f, o.raised});
  }
  const float first = ceilf(cam.dist / 18) * 18;   // roadside scenery past the rails, alternating sides
  for (float d = first; d < cam.dist + 220; d += 18) {
    const int n = (int)(d / 18);
    add({d - cam.dist, pic::PROP[cam.track][(n / 2) & 1], (n & 1) ? 1.95f : -1.95f});
  }
}
float hop(const Car& c) { return airborne(c) ? sinf((float)(AIR_MS - c.airMs) / AIR_MS * 3.14159f) : 0; }   // 0..1..0
void placeCars(const Camera& cam) {
  const Race& r = *cam.r;
  static int leaning[CARS];   // each rival's lean frame, kept for the hysteresis
  for (int i = 1; i < CARS; i++) {
    const Car& c = r.car[i];
    if (c.finished || c.out) continue;   // home rivals leave the road; a kid took an out one's slot
    const float lift = hop(c) * 0.9f;
    const int look = c.paint == cam.lookalike ? 0 : c.paint;   // never a twin of the kid's paint: stock red instead
    // A rival leans by the steering its sideways motion needs (race.cpp slide): what it pulls plus what the bend pushes.
    int frame = lean((c.vx + curve(*r.track, c.dist) * DRIFT * c.speed * c.speed) / STEER_RATE, leaning[i]);
    if (c.struckMs) frame = (c.struckMs / 80) & 1 ? LEFT : RIGHT;   // hit: it slews one way and the other
    add({c.dist - cam.dist, pic::CAR[frame][look], c.x, lift, true, 1, c.boostMs > 0, 1, nullptr, c.struckMs});
  }
  const Duo& d = *cam.duo;   // the other kids: the player's car with their avatar over it, never in the way
  for (int i = 0; i < d.mates; i++)
    if (d.mate[i].onRoad) add({d.mate[i].dist - cam.dist, pic::CAR[STRAIGHT][0], d.mate[i].x, 0, true, 1, false, 1, d.mate[i].face});
  for (const Rocket& k : r.rocket) if (k.live) add({k.dist - cam.dist, &pic::MISSILE, k.x, 0.15f, false, 2.6f});   // easy to follow
  for (const Puff& p : r.puff) if (p.ms) add({p.dist - cam.dist + 0.5f, &pic::PUFF, p.x, 0.2f, false, 1.8f});
}
// A boosting car's short exhaust flames, bounded and baked (no glow); k: the car's size against the player's. The
// kid's burn orange and gold; a rival's are drawn half as big again in the boost's cyan, so a rival boosting past
// is told apart from the kid's own boost at a glance.
void flames(int x, int bottom, float k, uint32_t ms, bool rival) {
  if (rival) k *= 1.5f;
  const uint32_t a = rival ? CYAN : ORANGE, b = rival ? CREAM : GOLD;
  const int w = (int)lroundf(7 * k), h = (int)lroundf((10 + (int)((ms / 30) % 3) * 5) * k);
  for (int side = -1; side <= 1; side += 2)
    fill(x + (int)lroundf(side * 14 * k) - (int)lroundf(3 * k), bottom - (int)lroundf(4 * k), w > 0 ? w : 1, h > 0 ? h : 1,
         (ms / 60) & 1 ? a : b);
}
// Sparks flying out from a rocket hit, the same size near or far: a far hit still reads.
void sparks(int x, int cy, uint32_t struckMs) {
  const float k = 1 - (float)struckMs / STRUCK_MS;
  const int r = 16 + (int)(k * 44);
  for (int i = 0; i < 8; i++) {
    const float a = i * 0.7854f + 0.39f;
    const int sx = x + (int)(cosf(a) * r), sy = cy + (int)(sinf(a) * r * 0.7f);
    if (gfx565::inCircle(sx, sy, 6)) gfx565::circle(sx, sy, k < 0.5f ? 5 : 4, rgb888_to_565(k < 0.5f ? CREAM : ORANGE));
  }
}
void drawThing(const Thing& t, uint32_t ms) {
  const int y = HORIZON + (int)(DEPTH_K / t.z);
  if (y <= HORIZON || y >= 480) return;
  const int i = y - HORIZON - 1;
  const float scale = t.size * PIC_SCALE * sc->half[i] / (ROAD_SLOPE * CAR_DEPTH);
  int x = sc->center[i] + (int)(t.x * sc->half[i]);
  if (t.struckMs) x += (int)lroundf(((t.struckMs / 80) & 1 ? 8 : -8) * scale / PIC_SCALE);
  const uint16_t flash = t.struckMs > STRUCK_MS / 2 && (t.struckMs / 60) & 1 ? rgb888_to_565(CREAM) : 0;
  const int lift = (int)(t.lift * 60 * scale / PIC_SCALE);
  if (t.shadow) fill(x - (int)(t.p->w * scale * 0.42f), y - 2, (int)(t.p->w * scale * 0.84f), (int)(3 * scale) + 1, RIM);
  if (t.flames) flames(x, y - lift, scale / PIC_SCALE, ms, true);
  const float w = t.p->w * scale;
  for (int k = 0; k < t.copies; k++) scaled(*t.p, x + (int)lroundf((k - (t.copies - 1) / 2.0f) * w), y - lift, scale, flash);
  if (t.flag) scaled(*t.flag, x, y - lift - (int)(t.p->h * scale) - 4, scale * 1.3f);
  if (t.struckMs) sparks(x, y - lift - (int)(t.p->h * scale / 2), t.struckMs);
}
void drawThings(uint32_t ms) {
  for (int i = 1; i < sc->n; i++)   // far first
    for (int j = i; j > 0 && sc->things[j].z > sc->things[j - 1].z; j--) { const Thing t = sc->things[j]; sc->things[j] = sc->things[j - 1]; sc->things[j - 1] = t; }
  for (int i = 0; i < sc->n; i++) drawThing(sc->things[i], ms);
}
void player(const Camera& cam, float steer, uint32_t ms) {
  const Car& p = cam.r->car[PLAYER];
  const int i = CAR_ROW - HORIZON - 1;
  int x = sc->center[i] + (int)((p.x) * sc->half[i]) + (int)(steer * 3);
  if (p.wobbleMs) x += ((ms / 40) & 1) ? 3 : -3;
  const pic::Pic& s = *cam.me;
  const int lift = (int)(hop(p) * 44);
  fill(x - s.w + 4, CAR_ROW - 6, 2 * s.w - 8, 7, RIM);   // the shadow stays on the road
  if (p.boostMs) flames(x, CAR_ROW - lift, 1, ms, false);
  pic(s, x - s.w, CAR_ROW - lift - 2 * s.h, PIC_SCALE);
}
// The tailwind, when it helps: a few streaks either side of the car, longer the stronger it blows.
void wind(float k, uint32_t ms) {
  if (k <= 0.05f) return;
  const int len = 20 + (int)(k * 50);
  for (int i = 0; i < 4; i++) {
    const int y = 300 + i * 26, off = (int)((ms / 4 + i * 37) % 60);
    fill(110 - off, y, len, 3, CREAM);
    fill(370 + off - len, y + 13, len, 3, CREAM);
  }
}
void scene(const View& v) {
  const Race& r = *v.race;
  const Duo& duo = v.duo;
  const int track = v.track;
  if (!sc) { sc = new (std::nothrow) Scratch(); if (sc) buildArc(); }
  if (!sc) return;
  const Car& p = r.car[PLAYER];
  Camera cam{&r, track, p.dist - CAMERA_BACK, p.x * 0.7f, &duo, &kidCar(v.paint, v.stripe, kidLean(v.steer)),
             garage::RIVAL_LOOKALIKE[v.paint < PAINTS ? v.paint : 0]};
  if (fabsf(p.dist - scrollDist) < 50) scroll = fmodf(scroll + curve(*r.track, p.dist) * (p.dist - scrollDist) * 0.9f, 3600);
  else scroll = 0;   // a new race starts the skyline afresh
  scrollDist = p.dist;
  project(cam);
  sky(track, HORIZON);
  clouds(track, (int)scroll);
  skyline(track, HORIZON + 1, (int)scroll);
  for (int y = HORIZON + 1; y < 480; y += 2) roadRow(cam, y);   // the second row of each pair is a copy (grid2)
  for (int y = HORIZON + 6; y < 480; y++) rails(y, sc->center[y - HORIZON - 1], sc->half[y - HORIZON - 1], cam.dist + sc->z[y - HORIZON - 1]);
  grid2(HORIZON + 1);
  sc->n = 0;
  placeTrack(cam);
  placeCars(cam);
  drawThings(v.ms);
  wind(duo.wind, v.ms);
  player(cam, v.steer, v.ms);
}

// ---- the race HUD, after the reference: lap and place numerals on the scene, two round action buttons
const char* ordinal(int n) { static const char* const O[] = {"1st", "2nd", "3rd", "4th", "5th"}; return O[(n < 1 ? 1 : n > 5 ? 5 : n) - 1]; }
void action(const ui::Box& b, int item, int count, bool lit, bool full) {
  UiAudit::add(b.x, b.y, b.w, b.h);
  const int cx = b.x * 3 + b.w * 3 / 2, cy = b.y * 3 + b.h * 3 / 2, inward = item == ROCKET ? 1 : -1;
  gfx565::circle(cx, cy, 39, rgb888_to_565(RIM));
  gfx565::circle(cx, cy, 36, rgb888_to_565(lit ? (item == BOOST ? CYAN : ORANGE) : count ? RING : DIM));
  gfx565::circle(cx, cy, 32, rgb888_to_565(count ? PLATE : INK));
  const pic::Pic& icon = *pic::PICKUP[item];
  if (count) scaled(icon, cx, cy + 22, 2.2f);
  else pic(icon, cx - icon.w, cy - icon.h, 2, true);   // spent: a dotted icon
  char n[2] = {(char)('0' + count), 0};
  outlined(cx + inward * 20 - 12, cy + 12, n, 3, count ? CREAM : DIM);   // the count, toward the middle
  if (full) { const int w = textWidth("Full", 2); outlined(cx + inward * 8 - w / 2, cy - 70, "Full", 2, GOLD); }
}
// The how-to card's and the callouts' look (os/howto.h): Rally's colors and font.
void cardText(const char* s, int cx, int y, uint16_t c, bool big) { ink(cx - textWidth(s, big ? 3 : 2) / 2, y, s, big ? 3 : 2, c); }
const howto::Look LOOK = {rgb888_to_565(CREAM), rgb888_to_565(GOLD), rgb888_to_565(PLATE_HI), rgb888_to_565(CREAM),
                          rgb888_to_565(PLATE), rgb888_to_565(SKIN), rgb888_to_565(INK), cardText};
void callout(const View& v, const ui::Box& b, int item) {   // a taught button's first use: ring and bubble over it
  if (v.coach & 1u << item && v.callout)
    howto::callout(v.callout[item], physical(b), item == BOOST ? "Tap to boost!" : "Tap to fire!", LOOK, v.ms);
}
void buildArc() {
  sc->arcCount = 0;
  for (int y = 240 - ARC_OUT; y < 240; y++)
    for (int x = 0; x < 480; x++) {
      const float dx = (float)(x - 240), dy = (float)(240 - y), r = sqrtf(dx * dx + dy * dy);
      const float deg = atan2f(dx, dy) * (180 / 3.14159265f);
      if (r < ARC_IN || r > ARC_OUT || fabsf(deg) > ARC_DEG || fabsf(deg) < GAP_DEG || sc->arcCount >= ARC_MAX) continue;
      const float side = ARC_DEG - GAP_DEG;   // the two halves read as one arc, left to right
      const float at = (deg < 0 ? deg + ARC_DEG : side + deg - GAP_DEG) / (2 * side) * SEGMENTS, inSlot = at - floorf(at);
      const bool edge = r < ARC_IN + 2 || r > ARC_OUT - 2 || inSlot < 0.12f || inSlot > 0.88f;
      sc->arc[sc->arcCount++] = (uint32_t)(y * 480 + x) << 8 | (edge ? ARC_RIM : (uint32_t)at);
    }
}
// Slot colors: the road range runs green to gold to orange; the slots past top speed are the boost's cyan.
uint16_t slotColor(int i) {
  constexpr int ROAD = (int)(SEGMENTS / BOOST_CAP + 0.5f);
  if (i >= ROAD) return rgb888_to_565(CYAN);
  const float t = (float)i / (ROAD - 1);
  const uint32_t a = t < 0.5f ? GREEN : GOLD, b = t < 0.5f ? GOLD : ORANGE;
  const float u = t < 0.5f ? t * 2 : t * 2 - 1;
  auto mix = [&](int s) { return (uint32_t)((a >> s & 255) * (1 - u) + (b >> s & 255) * u) << s; };
  return rgb888_to_565(mix(16) | mix(8) | mix(0));
}
// The speed: an arc of slots along the top rim lighting left to right, and big digits under it. Held back (a slow
// patch, off the road, the moment after a hit) the lit slots and digits turn red-orange; boosting, the digits are
// cyan as the boost slots fill. 1.0 (dry-road top speed) reads 90 mph.
void speedo(const Race& r) {
  const Car& p = r.car[PLAYER];
  bool ice = false;
  const bool slowed = p.protectMs || (!airborne(p) && terrainCap(*r.track, r.rung, p.dist, p.x, &ice) < 1);
  const int lit = (int)lroundf(fminf(p.speed / BOOST_CAP, 1) * SEGMENTS);
  const uint16_t rim = rgb888_to_565(RIM), off = rgb888_to_565(PLATE), held = rgb888_to_565(HELD);
  for (int i = 0; i < sc->arcCount; i++) {
    const uint32_t slot = sc->arc[i] & 255;
    gfx565::fb[sc->arc[i] >> 8] = slot == ARC_RIM ? rim : (int)slot >= lit ? off : slowed ? held : slotColor((int)slot);
  }
  const uint32_t color = p.boostMs ? CYAN : slowed ? HELD : CREAM;
  char n[8];
  snprintf(n, sizeof n, "%d", (int)lroundf(p.speed * MPH_AT_TOP));
  outlined(250 - textWidth(n, 3), 88, n, 3, color);   // under the home sign
  outlined(256, 94, "mph", 2, color);
}
// The nearest friends under the place: the one ahead (green, up) and the one behind (orange, down), face then arrow.
void arrow(int x, int y, bool up) {
  for (int i = 0; i < 12; i++) {   // a 24 px triangle
    const int w = up ? 2 + i * 2 : 24 - i * 2;
    fill(x + 12 - w / 2, y + 8 + i * 2, w, 2, up ? GREEN : ORANGE);
  }
}
void gap(const Duo& d, float myDist) {
  int ahead = -1, behind = -1;
  for (int i = 0; i < d.mates; i++) {
    const Mate& m = d.mate[i];
    if (!m.onRoad) continue;
    if (m.dist > myDist ? ahead < 0 || m.dist < d.mate[ahead].dist : behind < 0 || m.dist > d.mate[behind].dist)
      (m.dist > myDist ? ahead : behind) = i;
  }
  int x = PLACE.x * 3 + 6;
  const int y = PLACE.y * 3 + 60;
  const int near[2] = {ahead, behind};
  for (int k : near) {
    if (k < 0) continue;
    if (d.mate[k].face) pic(*d.mate[k].face, x, y, 2);
    arrow(x + 44, y, k == ahead);
    x += 72;
  }
}
void hud(const View& v) {
  const Race& r = *v.race;
  speedo(r);
  char lap[8];
  snprintf(lap, sizeof lap, "%d/%d", lapOf(r, PLAYER), LAPS);
  const int lx = LAP.x * 3, ly = LAP.y * 3, lw = LAP.w * 3;
  outlined(lx + (lw - textWidth(lap, 4)) / 2, ly + 14, lap, 4, v.duo.holdOff ? DIM : CREAM);   // dim: no pauses left
  const char* place = ordinal(v.duo.on && v.duo.place ? v.duo.place : r.place);
  const char num[2] = {place[0], 0};
  const int px = PLACE.x * 3 + 4, py = PLACE.y * 3 + 2;
  outlined(px, py, num, 6, GOLD);   // the reference's big place digit and its small suffix
  outlined(px + textWidth(num, 6) + 6, py + 4, place + 1, 3, GOLD);
  if (v.duo.on) gap(v.duo, r.car[PLAYER].dist);
  if (v.buttons & 1u << ROCKET) action(ROCKET_BTN, ROCKET, r.inventory[ROCKET], r.cooldownMs > 0, r.fullMs[ROCKET] > 0);
  if (v.buttons & 1u << BOOST) action(BOOST_BTN, BOOST, r.inventory[BOOST], r.car[PLAYER].boostMs > 0, r.fullMs[BOOST] > 0);
  callout(v, ROCKET_BTN, ROCKET);
  callout(v, BOOST_BTN, BOOST);
}
void banner(int y, const char* s, int scale, uint32_t color) {
  outlined(240 - textWidth(s, scale) / 2, y, s, scale, color);
}
void clock(char* out, size_t n, uint32_t ms) {   // m:ss.t
  snprintf(out, n, "%u:%02u.%u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60), (unsigned)(ms / 100 % 10));
}
// The time to beat on this track: the record holder's, or the kid's own; false when nobody has a time yet.
bool toBeat(const View& v, char* line, size_t n) {
  if (!v.boardRows) return false;
  char t[16];
  clock(t, sizeof t, v.board[0].raceMs);
  if (v.board[0].me) snprintf(line, n, "Your record %s", t);
  else snprintf(line, n, "To beat: %s %s", v.board[0].name, t);
  return true;
}
void callouts(const View& v) {
  const Race& r = *v.race;
  if (r.phase == Phase::Countdown) {
    static const char* const C[] = {"3", "2", "1"};
    const uint32_t i = r.ms / 1000;
    banner(150, C[i < 3 ? i : 2], 8, GOLD);
    char line[48];   // the time to beat again on a Replay, which skips the ring page
    if (toBeat(v, line, sizeof line)) outlined(240 - textWidth(line, 2) / 2, 232, line, 2, GOLD);
  } else if (r.raceMs < 700) banner(150, "GO!", 8, GREEN);
  char line[48];
  if (v.duo.paused) {   // alone over the road, under the place and its faces
    snprintf(line, sizeof line, "%s paused", v.duo.paused); banner(200, line, 4, GOLD);
    snprintf(line, sizeof line, "Go again in %d", v.duo.pauseIn); banner(244, line, 2, CREAM);
  } else {
    if (r.calloutMs) banner(170, r.playerLap >= LAPS ? "Final lap" : "Lap 2", 4, CREAM);
    if (v.resumeMs) banner(160, "Ready", 5, GOLD);
    if (r.hitMs) banner(r.calloutMs ? 222 : 196, "Hit!", 4, ORANGE);   // under a lap banner, never over it
  }
  if (r.phase == Phase::Finished) banner(186, "Finish!", 6, GOLD);   // under the lap chip
  if (v.notice) banner(260, v.notice, 2, CREAM);
}

// ---- pages
void track(int i, int x, int y, int w, int h) {   // a track's own sky and skyline in a box
  const art::Theme& t = art::THEME[i];
  fill(x, y, w, h, t.skyLow);
  const pic::Pic& b = *pic::BACKDROP[i];
  const int top = y + h - b.h;
  for (int sy = top < y ? y - top : 0; sy < b.h; sy++)
    for (int sx = 0; sx < w; sx++) {
      const uint8_t c = b.px[sy * b.w + (sx + (b.w - w) / 2)];
      if (c != pic::CLEAR) gfx565::pixel(x + sx, top + sy, b.pal[c]);
    }
}
// The faces on Race!: this kid's once in, then the boards near, lit when in (all lit before this kid is in).
void faceRow(const Duo& d, int cx, int y) {
  const pic::Pic* f[MATES + 1];
  bool lit[MATES + 1];
  int n = 0;
  if (d.ready) { f[n] = d.face; lit[n++] = true; }
  for (int i = 0; i < d.mates; i++) { f[n] = d.mate[i].face; lit[n++] = !d.ready || d.mate[i].in; }
  const int x0 = cx - (n * 44 - 4) / 2;
  for (int i = 0; i < n; i++) if (f[i]) pic(*f[i], x0 + i * 44, y, 2, !lit[i]);
}
// Friends at an arcade, in place of the title: the faces of the boards near and Race!; once this kid tapped it, their own
// face too, lit with everyone in (the others dim) and "In! Go in N" in gold.
void raceButton(const View& v) {
  const Duo& d = v.duo;
  const ui::Box& b = TOGETHER;
  UiAudit::add(b.x, b.y, b.w, b.h);
  bool other = false;
  for (int i = 0; i < d.mates; i++) other = other || d.mate[i].in;
  const bool flash = other && !d.ready && (v.ms / 250) % 2;
  plate(b, flash ? GREEN : PLATE_HI, d.ready ? GOLD : GREEN);
  faceRow(d, b.x * 3 + b.w * 3 / 2, b.y * 3 + 8);
  char line[24];
  if (d.ready && d.goIn) snprintf(line, sizeof line, "In! Go in %d", d.goIn);
  else snprintf(line, sizeof line, "%s", d.ready ? "In!" : "Race!");
  centered(b.x * 3 + b.w * 3 / 2, b.y * 3 + 44, line, 2, flash ? INK : d.ready ? GOLD : GREEN);
  if (d.isNew) ui::newDot565(b);
}
void tracksPage(const View& v) {
  gfx565::clear(rgb888_to_565(INK));
  if (v.duo.mates) raceButton(v);   // under the sign; nobody near, the cards speak for themselves
  for (int i = 0; i < TRACKS; i++) {
    const ui::Box& b = CARD[i];
    UiAudit::add(b.x, b.y, b.w, b.h);
    plate(b, PLATE, PLATE_HI);
    track(i, b.x * 3 + 6, b.y * 3 + 6, b.w * 3 - 12, 46);   // the picture leaves the two name lines room in the card
    centered(b.x * 3 + b.w * 3 / 2, b.y * 3 + 56, TRACK[i].line1, 2, CREAM);
    centered(b.x * 3 + b.w * 3 / 2, b.y * 3 + 78, TRACK[i].line2, 2, CREAM);
  }
  button(TIMES, "Times", true);
  button(CAR_BTN, "Car", true);
  if (v.shop.dot) { gfx565::circle(CAR_BTN.x * 3 + CAR_BTN.w * 3 - 6, CAR_BTN.y * 3 + 6, 9, rgb888_to_565(INK)); gfx565::circle(CAR_BTN.x * 3 + CAR_BTN.w * 3 - 6, CAR_BTN.y * 3 + 6, 6, rgb888_to_565(GOLD)); }
  // Why a race together ended ("Race is off", "Oki left"): a gold pill across the cards, where the eye already is.
  if (v.notice) pill(244, v.notice, GOLD);
}
// A kid's name on a line: 8 letters at most, as the keyboard types (a longer legacy name is cut between letters).
struct Name8 { char s[12]; explicit Name8(const char* n) { utf8::copy(s, sizeof s, n, 8); } };
// Together, under the wheel: the track (the first kid in's last one) and everyone's face, "ok" once their grip is set.
void readyRow(const View& v, int y) {
  const Duo& d = v.duo;
  char line[48];
  snprintf(line, sizeof line, "%s %s", TRACK[v.track].line1, TRACK[v.track].line2);
  centered(240, y, line, 2, CREAM);
  const pic::Pic* f[MATES + 1] = {d.face};
  bool ok[MATES + 1] = {d.waiting};
  int n = 1;
  for (int i = 0; i < d.mates; i++) if (d.mate[i].in) { f[n] = d.mate[i].face; ok[n++] = d.mate[i].ready; }
  const int x0 = 240 - (n * 56 - 16) / 2;
  for (int i = 0; i < n; i++) {
    if (f[i]) pic(*f[i], x0 + i * 56, y + 28, 2, !ok[i]);
    centered(x0 + i * 56 + 20, y + 70, ok[i] ? "ok" : "...", 2, ok[i] ? GREEN : DIM);
  }
}
void waitingFor(const Duo& d, char* out, size_t n) {   // together: the first kid whose grip is not set
  const Mate* late = nullptr;
  for (int i = 0; i < d.mates && !late; i++) if (d.mate[i].in && !d.mate[i].ready) late = &d.mate[i];
  if (d.readyIn) snprintf(out, n, "Waiting for %s %d", late ? Name8(late->name).s : "...", d.readyIn);
  else snprintf(out, n, "Waiting for %s...", late ? Name8(late->name).s : "...");
}
// Together, before this kid's grip is set: who is ready already, and the time left when someone will be left out.
bool readyNudge(const Duo& d, char* out, size_t n) {
  const Mate* one = nullptr;
  int ready = 0;
  for (int i = 0; i < d.mates; i++) if (d.mate[i].in && d.mate[i].ready) { one = &d.mate[i]; ready++; }
  if (!d.on || d.waiting || !ready) return false;
  const int len = ready == 1 ? snprintf(out, n, "%s is ready!", Name8(one->name).s) : snprintf(out, n, "Friends are ready!");
  if (d.readyIn && len > 0 && (size_t)len < n) snprintf(out + len, n - (size_t)len, " %d", d.readyIn);
  return true;
}
// The ring page's picture: a wheel in two hands, turned with the kid's wheel; it pulses while the puck is not held up.
void heldWheel(const View& v, int cx, int cy) {
  const int r = 46 + (v.gripUpright ? 0 : (int)(4 * sinf(v.ms / 150.0f)));
  const float a = v.steer * 0.6f;   // the wheel turns a little way with the kid's
  gfx565::circle(cx, cy, r, rgb888_to_565(CREAM));
  gfx565::circle(cx, cy, r - 9, rgb888_to_565(PLATE));
  gfx565::circle(cx, cy, 12, rgb888_to_565(CREAM));
  for (int k = 2; k * 8 < r - 8; k++) gfx565::circle(cx + (int)(sinf(a) * k * 8), cy - (int)(cosf(a) * k * 8), 4, rgb888_to_565(GOLD));
  for (int side : {-1, 1}) {   // the hands at 9 and 3
    const float h = a + side * 1.5708f;
    gfx565::roundRect({cx + (int)(sinf(h) * r) - 15, cy - (int)(cosf(h) * r) - 21, 30, 42}, 13, rgb888_to_565(SKIN));
  }
}
// The ring round it: fills while the puck is held like a wheel and still; full, the race starts by itself.
void ring(int cx, int cy, int r, uint16_t permille) {
  constexpr int DOTS = 36;
  const int lit = permille * DOTS / RING_FULL;
  for (int i = 0; i < DOTS; i++) {
    const float a = (float)i * 6.2831853f / DOTS;
    const uint32_t c = i >= lit ? PLATE_HI : permille >= RING_FULL ? GREEN : GOLD;
    gfx565::circle(cx + (int)lroundf(sinf(a) * r), cy - (int)lroundf(cosf(a) * r), i < lit ? 8 : 6, rgb888_to_565(c));
  }
}
// Together, under the ring: who is ready already or who we wait for, then the track and everyone's face.
void gripTogether(const View& v) {
  char line[40];
  if (v.duo.waiting) { waitingFor(v.duo, line, sizeof line); heading(268, line, 2, GREEN); }
  else if (readyNudge(v.duo, line, sizeof line)) heading(268, line, 2, GOLD);   // a nudge, with the time left if any
  else heading(268, "Hold like a wheel", 2, CREAM);
  readyRow(v, 300);
}
// The ring page: alone, the how-to card (os/howto.h) in Rally's colors; together, the ring round a wheel in two hands
// with everyone's faces under it. No Go: a full ring starts the race (together: this kid is ready).
void calibratePage(const View& v) {
  gfx565::clear(rgb888_to_565(INK));
  if (v.duo.on) {
    ring(240, 168, 80, v.ring);
    heldWheel(v, 240, 168);
    gripTogether(v);
    return;
  }
  static const howto::Lines LINES = {"Turn to steer.", "It drives itself.", howto::WHEEL};
  howto::draw(*v.card, LINES, LOOK);
}
void pausePage(const View& v) {
  gfx565::clear(rgb888_to_565(INK));
  if (v.gripLost && !v.gripHeld) heading(96, "Hold like a wheel", 2, GOLD);
  else heading(94, "Paused", 3, ORANGE);
  button(RESUME, "Resume", v.gripHeld);   // waits for the puck held like a wheel again
  button(TRACKS_BTN, "Tracks", true);
}
void confirmPage(const View& v) {
  gfx565::clear(rgb888_to_565(INK));
  static const char* const Q[] = {"Pick a new track?", "Go home?"};
  heading(150, Q[(int)v.leave], 2, ORANGE);
  heading(188, "This race ends.", 2, CREAM);
  button(YES, "Yes", true);
  button(NO, "No", true);
}
void lapTime(char* out, size_t n, uint32_t ms) {   // "29.8", or "1:02.4" past a minute
  if (ms < 60000) snprintf(out, n, "%u.%u", (unsigned)(ms / 1000), (unsigned)(ms / 100 % 10));
  else clock(out, n, ms);
}
// A new rank, for a moment over the bottom of the board: its parts are now in the garage.
void rankBanner(const View& v) {
  if (v.rankUp < 0) return;
  char line[48];
  snprintf(line, sizeof line, "%s! New parts in Garage", garage::RANK_NAME[v.rankUp]);
  pill(258, line, ORANGE);
}
// A Times / Results board's class: Tuned (every time, with its Power) or Stock (parts off).
void chip(const ui::Box& b, const char* label, bool on) {
  UiAudit::add(b.x, b.y, b.w, b.h);
  plate(b, on ? PLATE_HI : INK, on ? GREEN : PLATE);
  centered(b.x * 3 + b.w * 3 / 2, b.y * 3 + b.h * 3 / 2 - 10, label, 2, on ? GREEN : DIM);
}
// This track's leaderboard, one row a kid from `y` down: best race (Tuned: and its Power), fastest first, this kid in gold.
void boardRows(const View& v, int y) {
  char t[16], line[64];
  for (int i = 0; i < v.boardRows; i++) {
    clock(t, sizeof t, v.board[i].raceMs);
    // No lap a row: with four kids and long names a lap and the Power badge do not both fit the glass, and the Stock
    // board keeps races only (save.h); the Tuned board names the fastest lap on top.
    if (v.board[i].power == NO_POWER) snprintf(line, sizeof line, "%d %s %s", i + 1, Name8(v.board[i].name).s, t);
    else snprintf(line, sizeof line, "%d %s %s  P%u", i + 1, Name8(v.board[i].name).s, t, v.board[i].power);
    centered(240, y + i * 24, line, 2, v.board[i].me ? GOLD : CREAM);
  }
}
// Times, from the track cards without a race: one track's board, its race and lap records across every kid on top.
void boardPage(const View& v) {
  gfx565::clear(rgb888_to_565(INK));
  button(PREV_TRACK, "<", true);
  button(NEXT_TRACK, ">", true);
  centered(240, 82, TRACK[v.track].line1, 2, CREAM);
  centered(240, 108, TRACK[v.track].line2, 2, CREAM);
  chip(TUNED_CHIP, "Tuned", !v.boardStock);
  chip(STOCK_CHIP, "Stock", v.boardStock);
  int fast = -1;   // the fastest lap on the board, whoever drove it
  for (int i = 0; i < v.boardRows; i++)
    if (v.board[i].lapMs && (fast < 0 || v.board[i].lapMs < v.board[fast].lapMs)) fast = i;
  char t[16], line[64];
  if (!v.boardRows) heading(270, v.boardStock ? "No Stock times yet" : "No times yet", 2, DIM);
  if (fast >= 0) {   // row 1 is the fastest race already (times playtest, finding 3)
    lapTime(t, sizeof t, v.board[fast].lapMs);
    snprintf(line, sizeof line, "Fastest lap %s %s", Name8(v.board[fast].name).s, t);
    heading(226, line, 2, GREEN);
  }
  boardRows(v, 254);
}
// A race together: every kid's place and time in finishing order ("racing..." until they're home), no Best times.
struct Kid { const pic::Pic* face; const char* name; int place; bool home, gone, me; uint32_t ms; bool car = false; };
void kidRow(const Kid& k, int y) {
  if (k.face && k.car) pic(*k.face, 103, y - 6, 1, k.gone);   // a rival: its car
  else if (k.face) pic(*k.face, 100, y - 8, 2, k.gone);
  char t[16], line[48];
  if (k.home) clock(t, sizeof t, k.ms);
  if (k.place && k.home) snprintf(line, sizeof line, "%s %s %s", ordinal(k.place), Name8(k.name).s, t);
  else if (k.gone && !k.home) snprintf(line, sizeof line, "%s left", Name8(k.name).s);
  else snprintf(line, sizeof line, "%s %s", Name8(k.name).s, k.home ? t : "racing...");
  text(152, y, line, 2, k.me ? GOLD : k.gone ? DIM : CREAM);
}
bool before(const Kid& a, const Kid& b) {   // home first by place, then those racing, those who left last
  if (a.home != b.home) return a.home;
  if (a.home) return a.place < b.place;
  return !a.gone && b.gone;
}
int addRow(Kid* k, int n, const Kid& row) {   // in order: returns the rows now
  int j = n;
  for (; j > 0 && before(row, k[j - 1]); j--) k[j] = k[j - 1];
  k[j] = row;
  return n + 1;
}
// Results' rows after this kid's own (k[0]): the rivals home ahead of every kid (named, so the list starts at 1st; their
// car for a face), then the kids in the race. Returns the rows.
int resultRows(const Duo& d, Kid* k) {
  int n = 1;
  for (int i = 0; i < d.rivals; i++)
    n = addRow(k, n, {pic::CAR[STRAIGHT][d.rival[i].paint % 4], "Rival", d.rival[i].place, true, false, false, d.rival[i].ms, true});
  for (int i = 0; i < d.mates; i++) {
    const Mate& m = d.mate[i];
    if (m.in) n = addRow(k, n, {m.face, m.name, m.place, m.finished, m.gone, false, m.finishMs});
  }
  return n;
}
void jointResults(const View& v) {
  const Duo& d = v.duo;
  gfx565::clear(rgb888_to_565(INK));
  Kid k[MATES + CARS] = {{d.face, "You", d.place, true, false, true, d.lineMs}};
  const int n = resultRows(d, k);
  const int gapY = n > 4 ? 34 : n > 3 ? 40 : 46;
  for (int i = 0; i < n; i++) kidRow(k[i], 92 + i * gapY);
  char line[48];
  if (d.stars) snprintf(line, sizeof line, "+%d stars  Races together: %d", d.stars, d.races);
  else snprintf(line, sizeof line, "Races together: %d", d.races);
  if (d.stars || d.races) heading(n > 3 ? 254 : 236, line, 2, GREEN);   // none yet: the others left before the line
  if (d.again) { snprintf(line, sizeof line, "%s wants again!", Name8(d.again).s); heading(n > 3 ? 278 : 266, line, 2, GOLD); }
  button(REPLAY, d.alone ? "Replay" : "Again", true);
  button(RESULT_TRACKS, "Tracks", true);
  rankBanner(v);
}
// The finish, then this track's leaderboard: every kid's best race and best lap, fastest first, this kid in gold.
void resultsPage(const View& v) {
  if (v.duo.on) { jointResults(v); return; }
  const Race& r = *v.race;
  gfx565::clear(rgb888_to_565(INK));
  banner(88, ordinal(r.place), 5, GOLD);   // "Finish!" was on the line; the place says the rest
  char t[16], line[64];
  clock(t, sizeof t, r.car[PLAYER].finishMs);
  // Said plainly for a six-year-old: a best of their own is not beating a sibling's record.
  const uint32_t mine = r.car[PLAYER].finishMs;
  const bool top = v.boardRows && v.board[0].me && v.board[0].raceMs == mine;
  if (v.newBest & BEST_RACE) snprintf(line, sizeof line, "%s  %s", t, top && v.boardRows > 1 ? "Track record!" : "Your best yet!");
  else if (v.newBest & BEST_LAP) snprintf(line, sizeof line, "%s  Best lap yet!", t);
  else if (v.prevBestMs && mine > v.prevBestMs && r.place != 1)   // a win is never a shortfall
    snprintf(line, sizeof line, "%s  (+%u.%u)", t, (unsigned)((mine - v.prevBestMs) / 1000), (unsigned)((mine - v.prevBestMs) / 100 % 10));
  else snprintf(line, sizeof line, "Your time %s", t);
  centered(240, 142, line, 2, v.newBest ? GREEN : CREAM);
  if (v.earned) {   // beside the place: four kids' rows leave no line of its own
    snprintf(line, sizeof line, "+%u", v.earned);
    starText(240 + textWidth(ordinal(r.place), 5) / 2 + 62, 102, line, GOLD, 3);
  }
  centered(240, 170, v.boardStock ? "Best times  Stock" : "Best times  Tuned", 2, DIM);
  boardRows(v, 196);
  if (v.firstResults) {   // the first race: one big way to race again, and the cards from now on
    UiAudit::add(AGAIN_BIG.x, AGAIN_BIG.y, AGAIN_BIG.w, AGAIN_BIG.h);
    plate(AGAIN_BIG, PLATE_HI, GREEN);
    centered(AGAIN_BIG.x * 3 + AGAIN_BIG.w * 3 / 2, AGAIN_BIG.y * 3 + 22, "Race again", 3, CREAM);
    button(FIRST_TRACKS, "Tracks", true);
  } else {
    button(REPLAY, "Replay", true);
    button(RESULT_TRACKS, "Tracks", true);
  }
  rankBanner(v);
}

// ---- the garage (garage.h)
void podium(int cx, int y, int a, int b) {   // a dark oval the car stands on
  for (int dy = -b; dy <= b; dy++) {
    const int half = (int)(a * sqrtf(1 - (float)(dy * dy) / (b * b)));
    fill(cx - half, y + dy, 2 * half, 1, dy == -b || dy == b ? PLATE_HI : PLATE);
  }
}
void showCar(const View& v, int paint, int stripe, int top, int scale) {   // the kid's car on its podium, bobbing
  const pic::Pic& c = kidCar(paint, stripe);
  const int bob = (int)(sinf(v.ms / 400.0f) * 3);
  podium(240, top + c.h * scale - 4, c.w * scale * 3 / 4, 10);
  pic(c, 240 - c.w * scale / 2, top + bob, scale);
}
void garagePage(const View& v) {
  const Save& s = *v.shop.save;
  gfx565::clear(rgb888_to_565(INK));
  char line[32];
  snprintf(line, sizeof line, "%u", (unsigned)v.shop.stars);
  starText(240, 84, line, GOLD, 3);
  showCar(v, s.paint, s.stripe, 124, 3);
  const bool stock = s.stockOn;
  if (stock) {
    heading(222, "Stock", 3, GREEN);
    heading(256, "Parts off, looks stay", 2, DIM);
  } else {
    snprintf(line, sizeof line, "Power %d", garage::power(s));
    heading(222, line, 3, GOLD);
    for (int i = 0; i < PARTS * TIERS; i++) fill(143 + i * 13, 260, 10, 10, i < garage::power(s) ? GOLD : PLATE_HI);
  }
  UiAudit::add(STOCK_SW.x, STOCK_SW.y, STOCK_SW.w, STOCK_SW.h);   // the Stock switch: parts off in one tap
  plate(STOCK_SW, INK, stock ? GREEN : PLATE_HI);
  const int sx = STOCK_SW.x * 3 + STOCK_SW.w * 3 / 2, sy = STOCK_SW.y * 3;
  centered(sx, sy + 14, "Stock", 2, stock ? GREEN : DIM);
  gfx565::roundRect({sx - 26, sy + 48, 52, 24}, 12, rgb888_to_565(stock ? GREEN : PLATE_HI));
  gfx565::circle(stock ? sx + 14 : sx - 14, sy + 60, 9, rgb888_to_565(CREAM));
  // The rivals' setting, mirroring the Stock switch: what they are like, in one word under "Rivals".
  UiAudit::add(MODE_CHIP.x, MODE_CHIP.y, MODE_CHIP.w, MODE_CHIP.h);
  plate(MODE_CHIP, INK, PLATE_HI);
  const int mx = MODE_CHIP.x * 3 + MODE_CHIP.w * 3 / 2, my = MODE_CHIP.y * 3;
  centered(mx, my + 14, "Rivals", 2, DIM);
  centered(mx, my + 50, MODE_NAME[v.mode], 2, GOLD);
  button(LOOKS_BTN, "Looks", true);
  button(POWER_BTN, "Power", true);
}
// The status under an item: its price, how far the kid's stars are from it, what opens it, or that it is theirs.
void status(const View& v, garage::State st, int y, bool fresh) {
  using garage::State;
  const Save& s = *v.shop.save;
  const garage::Item it = v.shop.item;
  char line[48];
  const unsigned price = garage::price(s, it);
  switch (st) {
    case State::Buy: snprintf(line, sizeof line, "%u", price); starText(240, y, line, GOLD); break;
    case State::Short:   // gold, never red: a goal, not a failure
      snprintf(line, sizeof line, "%u / %u", (unsigned)v.shop.stars, price);
      centered(240, y, line, 2, GOLD);
      fill(160, y + 26, 160, 6, PLATE_HI);
      fill(160, y + 26, 160 * (int)v.shop.stars / (int)price, 6, GOLD);
      break;
    case State::Locked: {
      const int need = garage::unlockAt(s, it);
      snprintf(line, sizeof line, "%s: %u / %d races", garage::RANK_NAME[garage::rank(need)], s.finishes, need);
      centered(240, y, line, 2, GOLD);
      break;
    }
    case State::Full: centered(240, y, fresh ? "New! On your car" : "All on your car", 2, GREEN); break;
    case State::Equip: centered(240, y, "Yours", 2, GREEN); break;
    case State::Wearing: centered(240, y, fresh ? "New! You drive this" : "On your car", 2, fresh ? GREEN : DIM); break;
  }
}
void action(const ui::Box& b, garage::State st, unsigned price) {
  using garage::State;
  static const char* const LABEL[] = {"Buy", "", "Locked", "Full", "Equip", "Wearing"};
  const bool live = st == State::Buy || st == State::Equip;
  button(b, LABEL[(int)st], live);
  if (st != State::Short) return;
  char t[12];
  snprintf(t, sizeof t, "%u", price);
  starText(b.x * 3 + b.w * 3 / 2, b.y * 3 + b.h * 3 / 2 - 10, t, DIM);
}
void lookView(const View& v) {
  const Save& s = *v.shop.save;
  const garage::Item it = v.shop.item;
  UiAudit::add(GROUP_CHIP.x, GROUP_CHIP.y, GROUP_CHIP.w, GROUP_CHIP.h);   // Paint and Stripes: a tap turns it over
  plate(GROUP_CHIP, PLATE, ORANGE);   // the darker face: the dim half still reads
  const int cy = GROUP_CHIP.y * 3 + GROUP_CHIP.h * 3 / 2 - 10, cx = GROUP_CHIP.x * 3 + GROUP_CHIP.w * 3 / 2;
  text(cx - 92, cy, "Paint", 2, it.group == garage::PAINT ? GOLD : DIM);
  text(cx + 8, cy, "Stripes", 2, it.group == garage::STRIPE ? GOLD : DIM);
  const int paint = it.group == garage::PAINT ? it.index : s.paint, stripe = it.group == garage::STRIPE ? it.index : s.stripe;
  showCar(v, paint, stripe, 170, 4);   // tried on for free
  heading(290, garage::name(it), 3, CREAM);
}
void partView(const View& v) {
  const Save& s = *v.shop.save;
  const int part = v.shop.item.index, tier = garage::tier(s, part);
  heading(96, garage::PART_NAME[part], 3, CREAM);
  for (int k = 0; k < TIERS; k++) {
    gfx565::circle(190 + k * 50, 168, 18, rgb888_to_565(k < tier ? GOLD : PLATE_HI));
    if (k >= tier) gfx565::circle(190 + k * 50, 168, 13, rgb888_to_565(INK));
  }
  char line[40];
  snprintf(line, sizeof line, "%s %d/%d", garage::PART_GAIN[part], tier < TIERS ? tier + 1 : TIERS, TIERS);
  heading(208, line, 3, tier < TIERS ? CYAN : GREEN);
  heading(250, garage::PART_LINE[part], 2, DIM);
}
void shopPage(const View& v) {
  const Shop& sh = v.shop;
  gfx565::clear(rgb888_to_565(INK));
  button(PREV_ITEM, "<", true);
  button(NEXT_ITEM, ">", true);
  const garage::State st = garage::state(*sh.save, sh.stars, sh.item);
  const bool undo = garage::canUndo(*sh.save, sh.item, *sh.visit);
  const unsigned price = garage::price(*sh.save, sh.item);
  if (sh.item.group == garage::PART) { partView(v); status(v, st, 292, undo); }
  else { lookView(v); status(v, st, 320, undo); }
  if (undo) { button(SPLIT_UNDO, "Undo", true); action(SPLIT_MAIN, st, price); }
  else action(MAIN, st, price);
  if (!sh.hint) return;
  gfx565::roundRect({48, 150, 384, 84}, 14, rgb888_to_565(GOLD));   // where stars come from, gold and quiet
  gfx565::roundRect({52, 154, 376, 76}, 11, rgb888_to_565(PLATE));
  heading(162, "Stars come from", 2, CREAM);
  heading(194, "races & other games", 2, GOLD);
}
// The one question before stars are spent; its Buy is nowhere near the item page's.
void buyPage(const View& v) {
  const Shop& sh = v.shop;
  const Save& s = *sh.save;
  const garage::Item it = sh.item;
  gfx565::clear(rgb888_to_565(INK));
  char line[48];
  if (it.group == garage::PART) {
    heading(84, garage::PART_NAME[it.index], 3, CREAM);
    snprintf(line, sizeof line, "Buy %s %d/%d?", garage::PART_GAIN[it.index], garage::tier(s, it.index) + 1, TIERS);
  } else {
    const pic::Pic& car = kidCar(it.group == garage::PAINT ? it.index : s.paint, it.group == garage::STRIPE ? it.index : s.stripe);
    pic(car, 240 - car.w, 88, 2);
    snprintf(line, sizeof line, "Buy %s?", garage::name(it));
  }
  heading(156, line, 3, CREAM);
  heading(196, "You have", 2, DIM);
  const unsigned price = garage::price(s, it), have = sh.stars;
  snprintf(line, sizeof line, "%u", have);
  starText(170, 222, line, GOLD);
  centered(240, 222, "to", 2, DIM);
  snprintf(line, sizeof line, "%u", have >= price ? have - price : 0);
  starText(312, 222, line, GOLD);
  UiAudit::add(BUY_YES.x, BUY_YES.y, BUY_YES.w, BUY_YES.h);
  plate(BUY_YES, PLATE_HI, GREEN);
  centered(BUY_YES.x * 3 + BUY_YES.w * 3 / 2, BUY_YES.y * 3 + BUY_YES.h * 3 / 2 - 10, "Buy", 2, CREAM);
  button(BUY_NO, "No", true);
}

void drawPage(const View& v) {
  switch (v.page) {
    case Page::Tracks: tracksPage(v); break;
    case Page::Calibrate: calibratePage(v); break;
    case Page::Race: scene(v); hud(v); callouts(v); break;
    case Page::Pause: pausePage(v); break;
    case Page::Confirm: confirmPage(v); break;
    case Page::Results: resultsPage(v); break;
    case Page::Board: boardPage(v); break;
    case Page::Garage: garagePage(v); break;
    case Page::Shop: shopPage(v); break;
    case Page::Buy: buyPage(v); break;
  }
}

}  // namespace

void draw(const View& v) {
  if (!gfx565::fb) return;
  drawPage(v);
  // The one way home (ui::sign565): a house where it leaves for the launcher (held during a race: pause), else an arrow.
  const bool house = v.page == Page::Tracks || v.page == Page::Race || v.page == Page::Pause || v.page == Page::Results;
  ui::sign565(!house, v.signDown, v.page == Page::Race ? v.hold / 1000.0f : 0);
}

const gfx::Sprite& icon() { return LAUNCHER_ICON; }
float carReach() { return DEPTH_K / (float)(CAR_DEPTH - PIC_SCALE * pic::CAR[STRAIGHT][0]->h) - DEPTH_K / CAR_DEPTH; }
float pxPerHalfWidth() { return ROAD_SLOPE * CAR_DEPTH; }
float carHalf() { return (float)(pic::CAR[STRAIGHT][0]->w * PIC_SCALE / 2) / (ROAD_SLOPE * CAR_DEPTH); }
float obstacleHalf(int track, const Feature& o) {
  const int copies = obstacleCopies(track, o);
  const float scale = obstacleSize(track, o, copies) * PIC_SCALE;
  return copies * (int)(pic::OBSTACLE[track]->w * scale + 0.5f) / 2.0f / (ROAD_SLOPE * CAR_DEPTH);   // as scaled() rounds
}
}  // namespace racing::paint
