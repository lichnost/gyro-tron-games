#include "launcher_icon.h"
#include "game.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx565.h"
#include "telemetry.h"

namespace marble {
namespace {
// Logical hit areas (the audit sees each as its box): the shell's home sign at 12 o'clock, the Done page's big button
// under its coins, and the coins, three rows of four, the top row clear of the sign.
constexpr int SIGN_HX = ui::SIGN_CX, SIGN_HY = ui::SIGN_CY, SIGN_HR = ui::SIGN_HIT_R;
constexpr int GO_HX = 80, DONE_GO_HY = 121, DONE_GO_HR = 12;
constexpr int COIN_HX[4] = {41, 67, 93, 119}, COIN_HY[3] = {42, 68, 94}, COIN_HALF = 12;
static_assert(NUM_LEVELS <= 12, "the Done page holds twelve coins");
static_assert(NUM_LEVELS <= STAR_LEVELS, "the save holds stars for every level");
// The tray's center: physics coordinates are relative to it, turned half round on the glass so every goal (they stay
// between -45 and 60 degrees of the level's top) sits at the bottom, clear of the home sign at 12 o'clock.
constexpr int CX = gfx565::CX, CY = gfx565::CY;
constexpr float TURN = 3.14159265f;   // the level's angles to the screen's
// The level's coin sits on the rim at the upper left, where no goal ever turns.
constexpr int COIN_X = 88, COIN_Y = 104;


int sx(float x) { return CX - (int)lroundf(x); }   // the level's x and y on the screen
int sy(float y) { return CY - (int)lroundf(y); }
paint::Mouth netAt(const Level& l, uint32_t ms) { return paint::mouth(l.goalHalf, goalAngle(l, ms) + TURN); }
int coinX(int i) { return COIN_HX[i % 4]; }
int coinY(int i) { return COIN_HY[i / 4]; }
// A goalpost where the goal is drawn: at the quarter degree its net is drawn at (paint::Mouth), so the posts never
// move without the key that says the net did.
Vec postOnScreen(const Level& l, int side, const paint::Mouth& m) {
  const float lx = (float)(side * l.goalHalf), ly = -sqrtf((float)(POST_RING * POST_RING - l.goalHalf * l.goalHalf));
  return {CX + lx * m.c - ly * m.s, CY + lx * m.s + ly * m.c};
}
Rail onScreen(const Rail& r) { return {(int16_t)sx(r.x0), (int16_t)sy(r.y0), (int16_t)sx(r.x1), (int16_t)sy(r.y1)}; }
}  // namespace

const gfx::Sprite& Game::icon() const { return LAUNCHER_ICON; }

// Every visit: the kid's own level (demo: level 1), and the Calibrate page. After all of them, level 1 again.
void Game::enter(const AppEnter& e) {
  now_ = e.nowSec; ms_ = e.ms; in_ = Input{}; daylight_ = e.daylight;
  save_ = Save{};
  for (int i = 0; i < e.n; i++)   // only this kid's save; a bad one starts from the first level
    if (e.all[i].id == e.who->id && e.saves[i].len) loadBlob(e.saves[i].data, e.saves[i].len, save_);
  level_ = save_.level < NUM_LEVELS && !e.demo ? save_.level : 0;
  dirty_ = wantsHome_ = false;
  ball_ = start(LEVELS[level_]);
  teach_ = e.teach;
  firstRun_ = !teach_ || teach_->due();
  go(SC_CALIBRATE);
}

// A new page: every touch waits for the fresh-page pause, and both panel buffers get the whole page.
void Game::go(Screen s) {
  screen_ = s;
  gate_.shown(ms_);
  pageMs_ = ms_;
  if (s == SC_CALIBRATE) card_.begin(howto::TRAY, firstRun_);
  frames_.reset();
}
void Game::play(int level) {
  level_ = level;
  ball_ = start(LEVELS[level]);
  stepMs_ = 0;
  go(SC_PLAY);
}

void Game::update(uint32_t nowSec, uint32_t ms, const Input& in) {
  const uint32_t dt = ms - ms_;
  now_ = nowSec; ms_ = ms; in_ = in;
  gate_.filter(in_, ms_);
  hold_.step(screen_ == SC_PLAY && pressing(SIGN_HX, SIGN_HY, SIGN_HR), ms_);
  if (leaving()) { wantsHome_ = true; return; }
  switch (screen_) {
    case SC_CALIBRATE: updateCalibrate(); break;
    case SC_PLAY: updatePlay(dt); break;
    case SC_GOAL: updateGoal(); break;
    default: updateDone(); break;
  }
}
bool Game::pressingBox(int cx, int cy, int half) const {   // the same, for a square: a Done page coin's tap box
  return in_.down && abs(in_.downX - cx) <= half && abs(in_.downY - cy) <= half && abs(in_.x - cx) <= half && abs(in_.y - cy) <= half;
}
bool Game::goPressed() const { return screen_ == SC_DONE && pressing(GO_HX, DONE_GO_HY, DONE_GO_HR); }   // the red button
// Home: a tap on the sign, except during play, where a hand on the case may brush it: there it takes a hold.
bool Game::leaving() {
  if (screen_ != SC_PLAY) return ui::onSign(in_);
  in_.hit(SIGN_HX - SIGN_HR, SIGN_HY - SIGN_HR, 2 * SIGN_HR, 2 * SIGN_HR);   // for the UI audit
  return hold() >= 1;   // the ring's rule (os/ui.h), not the tracker's long press
}
float Game::hold() const { return screen_ == SC_PLAY ? hold_.ring() : 0; }

// The how-to card (os/howto.h): held still the ring fills; teaching, the two lines, and a tip starts play from the grip
// the ring settled on (the tip rolls the ball: that is the lesson). Taught, a full ring starts it.
void Game::updateCalibrate() {
  card_.step({in_.gx, in_.gy, in_.gz}, ms_, in_.tap && !ui::onSign(in_));   // a tap on the lines starts it too
  if (card_.go()) { neutral_ = card_.neutral(); play(level_); }
}
// Fixed substeps (tune.h), the tilt as it is this frame. Taps do nothing here: a hand on the case may brush the glass.
void Game::updatePlay(uint32_t dt) {
  stepMs_ += dt > MAX_FRAME_MS ? MAX_FRAME_MS : dt;
  const Vec t = tiltAccel({in_.gx, in_.gy, in_.gz}, neutral_), a = {-t.x, -t.y};   // the screen's tilt in the level
  for (; stepMs_ >= STEP_MS && !ball_.goal; stepMs_ -= STEP_MS) step(ball_, a);
  if (!ball_.goal) return;
  if (save_.level < level_ + 1) { save_.level = (uint8_t)(level_ + 1); dirty_ = true; }
  const uint8_t got = (uint8_t)starCount(ball_.stars);
  if (save_.stars[level_] < got) { save_.stars[level_] = got; dirty_ = true; }
  telemetry::roundFinished({name(), level_ + 1, "won", (long)(ball_.ms / 1000), got});   // score: the level's stars
  if (teach_) teach_->done();   // a goal: the card goes to the ring alone
  go(SC_GOAL);
}
void Game::updateGoal() {
  if (!in_.tap && ms_ - pageMs_ < GOAL_MS) return;
  firstRun_ = false;
  if (level_ + 1 < NUM_LEVELS) play(level_ + 1);
  else go(SC_DONE);
}
// All done: any coin plays its level again, the button starts over from level 1.
void Game::updateDone() {
  for (int i = 0; i < NUM_LEVELS; i++)
    if (in_.tapIn(coinX(i) - COIN_HALF, coinY(i) - COIN_HALF, 2 * COIN_HALF, 2 * COIN_HALF)) { play(i); return; }
  if (in_.tapInCircle(GO_HX, DONE_GO_HY, DONE_GO_HR)) play(0);
}
int Game::pressedCoin() const {
  for (int i = 0; screen_ == SC_DONE && i < NUM_LEVELS; i++) if (pressingBox(coinX(i), coinY(i), COIN_HALF)) return i;
  return -1;
}

// What moves on this page, each with a box (shadow included) and a key: the pixels in the box are fully named by the
// box and the key, so an unchanged pair needs no repaint.
Game::Mover Game::ballMover() const {
  if (sinking(ball_) && ball_.sinkMs >= SINK_MS) return {paint::NONE, -1};   // gone into the hole, not back yet
  return {paint::ballBox(sx(ball_.p.x), sy(ball_.p.y)), ball_.sinkMs};
}
int Game::movers(Mover* out) const {
  if (screen_ == SC_CALIBRATE) {   // the ring as it fills; its lines change with the look
    out[0] = {howto::RING_BOX, card_.key()};
    return 1;
  }
  if (screen_ != SC_PLAY) return 0;
  const Level& l = LEVELS[level_];
  int n = 0;
  out[n++] = ballMover();
  for (int i = 0; i < l.pegCount; i++) {
    if (l.pegs[i].kind == STILL) continue;
    const Vec c = pegAt(l, l.pegs[i], ball_.ms);
    const int x = sx(c.x), y = sy(c.y), r = l.pegs[i].r;
    out[n++] = {{x - r - 1, y - r - 1, x + r + paint::SHADOW_DX + 2, y + r + paint::SHADOW_DY + 2}, 0};
  }
  if (l.goal.mode != FIXED) {
    const paint::Mouth m = netAt(l, ball_.ms);
    out[n++] = {m.box, m.key};
  }
  return n;
}
// The hold's key counts the sign's ring dots as ui::sign565 draws them (one as soon as it starts).
uint32_t Game::look() const {
  const uint32_t since = ms_ - pageMs_, dots = hold() > 0 ? (uint32_t)(hold() * 40) + 1 : 0;
  uint32_t k = (uint32_t)pressing(SIGN_HX, SIGN_HY, SIGN_HR) | dots << 1 | (uint32_t)goPressed() << 7;
  if (screen_ == SC_CALIBRATE) k |= (uint32_t)card_.phase() << 8 | (uint32_t)card_.elbows() << 10;
  if (screen_ == SC_PLAY) k |= (uint32_t)ball_.stars << 8;   // a star picked up
  if (screen_ == SC_DONE) k |= (uint32_t)(pressedCoin() + 1) << 8 | (since < paint::CONFETTI_MS ? since + 1 : 0) << 13;
  return k;
}

using DrawFn = void (Game::*)();
void Game::draw() {
  static const DrawFn DRAW[] = {&Game::drawCalibrate, &Game::drawPlay, &Game::drawGoal, &Game::drawDone};
  static_assert(sizeof DRAW / sizeof DRAW[0] == SC_COUNT, "one draw per page, in Screen order");
  const DrawFn fn = DRAW[screen_];   // never (this->*TABLE[i])(): see Biscuit's game.cpp
  (this->*fn)();
  ui::sign565(false, pressing(SIGN_HX, SIGN_HY, SIGN_HR), hold());   // on top of everything, confetti included
}
void Game::render() {
  Mover now[MAX_MOVERS];
  const int n = movers(now);
  frames_.render(now, n, look(), [this] { draw(); });
}

// Every shadow first, then what casts them, so a shadow never lies on top of a peg; holes and stars lie flat on the
// felt. `things`: the level's pegs, rails, holes and stars (the Done page shows a bare tray).
void Game::drawTray(bool things) {
  const Level& l = LEVELS[level_];
  const paint::Mouth m = netAt(l, ball_.ms);
  paint::tray(m);
  if (things) for (int i = 0; i < l.pegCount; i++)
    if (l.pegs[i].kind == DEFENDER) paint::groove(onScreen({l.pegs[i].x, l.pegs[i].y, l.pegs[i].bx, l.pegs[i].by}), m);
  drawShadows(things, m);
  if (things) drawThings();
  for (int side = -1; side <= 1; side += 2) { const Vec p = postOnScreen(l, side, m); paint::post((int)lroundf(p.x), (int)lroundf(p.y)); }
  if (screen_ == SC_PLAY || screen_ == SC_GOAL) drawBall();
  paint::knob(CX, sy(KNOB_Y));
}
void Game::drawShadows(bool things, const paint::Mouth& m) const {
  const Level& l = LEVELS[level_];
  for (int i = 0; things && i < l.pegCount; i++) {
    const Vec c = pegAt(l, l.pegs[i], ball_.ms);
    paint::shadow(sx(c.x), sy(c.y), l.pegs[i].r, m);
  }
  for (int i = 0; things && i < l.railCount; i++) paint::railShadow(onScreen(l.rails[i]), m);
  for (int side = -1; side <= 1; side += 2) { const Vec p = postOnScreen(l, side, m); paint::shadow((int)lroundf(p.x), (int)lroundf(p.y), POST_R, m); }
  paint::shadow(CX, sy(KNOB_Y), KNOB_R, m);
  if ((screen_ == SC_PLAY || screen_ == SC_GOAL) && !sinking(ball_)) paint::shadow(sx(ball_.p.x), sy(ball_.p.y), BALL_R, m);
}
void Game::drawThings() const {
  const Level& l = LEVELS[level_];
  for (int i = 0; i < l.holeCount; i++) paint::hole(sx(l.holes[i].x), sy(l.holes[i].y), l.holes[i].r);
  for (int i = 0; i < STARS; i++) {
    if (ball_.stars >> i & 1) continue;
    paint::starPad(sx(l.stars[i].x), sy(l.stars[i].y), STAR_R);
    paint::star(sx(l.stars[i].x), sy(l.stars[i].y), STAR_R + 2, true);
  }
  for (int layer = 0; layer < 3; layer++)
    for (int i = 0; i < l.railCount; i++) paint::rail(onScreen(l.rails[i]), layer);
  for (int i = 0; i < l.pegCount; i++) {
    const Vec c = pegAt(l, l.pegs[i], ball_.ms);
    if (l.pegs[i].kind == KEEPER) paint::keeper(sx(c.x), sy(c.y));
    else paint::peg(sx(c.x), sy(c.y), l.pegs[i].r);
  }
}
// The ball; dropping into a hole, it shrinks and darkens for SINK_MS, then is gone until it comes back at the start.
void Game::drawBall() const {
  if (!sinking(ball_)) { paint::ball(sx(ball_.p.x), sy(ball_.p.y), BALL_R, 0); return; }
  if (ball_.sinkMs >= SINK_MS) return;
  const int r = BALL_R - BALL_R * 2 / 3 * ball_.sinkMs / SINK_MS, dark = ball_.sinkMs < 150 ? 0 : ball_.sinkMs < 330 ? 1 : 2;
  paint::ball(sx(ball_.p.x), sy(ball_.p.y), r, dark);
}
void Game::drawFlags() const {
  const Level& l = LEVELS[level_];
  const paint::Mouth m = netAt(l, ball_.ms);
  const float a = atan2f(m.s, m.c);
  for (int side = -1; side <= 1; side += 2) {
    const Vec p = postOnScreen(l, side, m);
    paint::flag((int)lroundf(p.x), (int)lroundf(p.y), a, side);
  }
}
// The tray under the how-to card.
void Game::drawCalibrate() {
  drawTray(true);
  paint::card(card_, paint::LINES);
}
void Game::drawPlay() {
  drawTray(true);
  if (!firstRun_) paint::coin(COIN_X, COIN_Y, level_ + 1, 22);
}
// GOAL! on wooden blocks, pennants on the posts, and the three stars of this run: picked up ones in brass.
void Game::drawGoal() {
  drawPlay();
  drawFlags();
  paint::blocks("GOAL!", CX, 206, 7);
  for (int i = 0; !firstRun_ && i < STARS; i++) paint::star(CX - 56 + 56 * i, 306, 20, ball_.stars >> i & 1);
}
// All done: pennants up, confetti, every level's coin (its best stars under it) to play again, and the button to
// start over.
void Game::drawDone() {
  drawTray(false);
  drawFlags();
  const int pressed = pressedCoin();
  for (int i = 0; i < NUM_LEVELS; i++) {
    const int x = coinX(i) * 3, y = coinY(i) * 3 + (i == pressed ? 2 : 0);
    paint::coin(x, y, i + 1, 27);
    for (int k = 0; k < STARS; k++) paint::star(x - 14 + 14 * k, y + 33, 6, k < save_.stars[i]);
  }
  paint::playButton(GO_HX * 3, DONE_GO_HY * 3, goPressed());
  paint::confetti(ms_ - pageMs_);
}

bool Game::takeSave(const void** data, size_t* len, bool allowed) {
  if (!allowed || !dirty_) return false;
  seal(save_);
  *data = &save_; *len = sizeof save_;   // the shell copies it out before the next update
  dirty_ = false;
  return true;
}

const char* Game::screenName() const {
  static const char* const N[] = {"mk_calibrate", "mk_play", "mk_goal", "mk_done"};
  static_assert(sizeof N / sizeof N[0] == SC_COUNT, "one name per page");
  return N[screen_];
}
void Game::debugPrint() {
  printf("[marblekick level=%d reached=%u x=%d y=%d speed=%d goal=%d neutralX=%d neutralY=%d neutralZ=%d card=%d ring=%d elbows=%d]\n",
         level_ + 1, (unsigned)save_.level, (int)lroundf(ball_.p.x), (int)lroundf(ball_.p.y),
         (int)lroundf(sqrtf(ball_.v.x * ball_.v.x + ball_.v.y * ball_.v.y)), ball_.goal, neutral_.x, neutral_.y,
         neutral_.z, (int)card_.phase(), (int)(card_.ring() * 100), (int)card_.elbows());
  printf("stars=%d best=%u sinking=%d clock=%u\n", starCount(ball_.stars), (unsigned)save_.stars[level_], sinking(ball_),
         (unsigned)ball_.ms);
  printf("screen=%s\n", screenName());
}
void Game::debugCmd(const char* cmd) {
  if (strncmp(cmd, "level", 5)) return;
  const int n = atoi(cmd + 5);
  if (n < 1 || n > NUM_LEVELS) return;
  neutral_ = {in_.gx, in_.gy, in_.gz};
  play(n - 1);
}
}  // namespace marble
