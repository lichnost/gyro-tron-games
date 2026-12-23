#include "launcher_icon.h"
#include "game.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx565.h"
#include "telemetry.h"

namespace fc {
namespace {
// Logical hit areas (the audit sees each as its box): the leave sign on the left of every page, the go sign under the
// centre circle on the Calibrate page and under the result on the Full time page.
constexpr int SIGN_HX = ui::SIGN_CX, SIGN_HY = ui::SIGN_CY, SIGN_HR = ui::SIGN_HIT_R;   // the shell's one way home
constexpr int GO_X = paint::CX, FT_GO_Y = 376, GO_HX = GO_X / 3, FT_GO_HY = FT_GO_Y / 3;
constexpr int GO_HR = 14;
// The how-to card's two lines (the design's table): tilt runs, a tap anywhere kicks. Slide tackles are not taught.
constexpr int CX = paint::CX;
constexpr int COUNTDOWN_Y = 374, GOAL_Y = 160;   // the big words' line tops: the count below the chevrons and the kid's two
constexpr uint32_t BLINK_MS = 250;                // the Goal page's changed digit: this long on, this long off
constexpr int OWN_ARROW_Y = 78;                  // an own goal's arrow tip, above the plate
// Who is who besides the shirt numbers (paint::NUMBERS): hair and kits.
constexpr uint8_t HAIR[PLAYERS] = {0, 1, 2, 1, 3, 0};
constexpr paint::Kit KIT[PLAYERS] = {paint::KIT_TEAL, paint::KIT_TEAL, paint::KIT_TEAL_KEEPER,
                                     paint::KIT_CORAL, paint::KIT_CORAL, paint::KIT_CORAL_KEEPER};


int sx(float x) { return CX + (int)lroundf(x); }   // match.h's court to the panel
int sy(float y) { return paint::COURT_Y + (int)lroundf(y); }
bool within(int x, int y, int cx, int cy, int r) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r; }
// Players are drawn facing one of 16 ways (the head's place), so a key names exactly what a player's pixels show.
int dirIndex(Vec f) { return ((int)lroundf(atan2f(f.y, f.x) * 8 / 3.14159265f) + 16) % 16; }
Vec dirVec(int k) { const float a = k * 3.14159265f / 8; return {cosf(a), sinf(a)}; }
}  // namespace

const gfx::Sprite& Game::icon() const { return LAUNCHER_ICON; }

// Every visit starts on the Calibrate page with the kid's own difficulty.
void Game::enter(const AppEnter& e) {
  now_ = e.nowSec; ms_ = e.ms; in_ = Input{}; daylight_ = e.daylight;
  save_ = Save{};
  save_.rung = 1;   // no save: the first step after the teaching round
  for (int i = 0; i < e.n; i++)   // only this kid's save; a bad one starts like a new kid's
    if (e.all[i].id == e.who->id && e.saves[i].len) loadBlob(e.saves[i].data, e.saves[i].len, save_);
  if (save_.level >= LEVELS) save_.level = LEVELS - 1;
  if (save_.rung > RUNGS || save_.level) save_.rung = 0;
  dirty_ = wantsHome_ = false;
  seed_ = e.ms;   // the time the game opened: another visit, other matches
  matchNo_ = 0;
  match_ = {};    // no match until the how-to card's move: 0-0
  teach_ = e.teach; demo_ = e.demo;
  go(SC_CALIBRATE);
}

// A new page: both panel buffers get the whole page. Stepping onto the court or off it, every touch waits for the
// fresh-page pause; Kickoff, Match and Goal are one court, where a press plays at once and a hold on the leave sign
// carries on across a page change.
void Game::go(Screen s) {
  const bool wasInPlay = inPlay();
  screen_ = s;
  if (!wasInPlay || !inPlay()) gate_.shown(ms_);
  pageMs_ = ms_;
  tapPending_ = false;
  if (s == SC_CALIBRATE) card_.begin(howto::TRAY, teaching());
  stepMs_ = 0;
  frames_.reset();
}
void Game::newMatch(bool teach) {
  match_ = start(save_.level, seed_ + ++matchNo_, teach, save_.rung);
  go(SC_KICKOFF);
}
// The match is decided (the third goal, or the whistle): into the save at once, before GOAL! or Full time shows, so
// leaving then keeps it. A win counts and makes the next match a little harder; a loss by two or more a little easier.
void Game::decide() {
  const int teal = match_.score[TEAL], coral = match_.score[CORAL];
  const int level = match_.rung ? match_.rung - 1 - RUNGS : match_.level;   // the rungs: -2, -1
  telemetry::Round round = {name(), level, teal > coral ? "won" : teal < coral ? "lost" : "done", (long)(match_.ms / 1000), teal,
                            telemetry::P("against", (long)coral)};
  round.teach = match_.teach;
  telemetry::roundFinished(round);
  if (teach_) teach_->done();   // a match played to its end: the card goes to the ring alone
  if (teal > coral) save_.wins++;
  if (!match_.teach) settle(save_, teal, coral);   // the teaching round is easier than any level, so its result moves none
  dirty_ = true;
}

void Game::update(uint32_t nowSec, uint32_t ms, const Input& in) {
  const uint32_t dt = ms - ms_;
  now_ = nowSec; ms_ = ms; in_ = in;
  gate_.filter(in_, ms_);
  if (in_.pressed) pressMs_ = ms_;
  tilt_ = tilt::from({in_.gx, in_.gy, in_.gz}, neutral_);
  hold_.step(inPlay() && pressing(SIGN_HX, SIGN_HY, SIGN_HR), ms_);
  if (leaving()) {
    // The frame's play still happens: a third goal or the whistle in it is decided, so the save keeps the result.
    if (screen_ == SC_MATCH) updateMatch(dt);
    wantsHome_ = true;
    return;
  }
  switch (screen_) {
    case SC_CALIBRATE: updateCalibrate(); break;
    case SC_KICKOFF: updateKickoff(); break;
    case SC_MATCH: updateMatch(dt); break;
    case SC_GOAL: updateGoal(); break;
    default: updateFullTime(); break;
  }
}
bool Game::onSign(int x, int y) const { return within(x, y, SIGN_HX, SIGN_HY, SIGN_HR); }
// A sign taken by a tap, or by a long press let go on it (a kid often holds a sign down): the finger went down on it and
// came up on it.
bool Game::released(int cx, int cy, int r) const {
  UiAudit::add(cx - r, cy - r, 2 * r, 2 * r);
  return in_.released && within(in_.downX, in_.downY, cx, cy, r) && within(in_.x, in_.y, cx, cy, r);
}
// Leaving: the sign let go on, except in a match (Kickoff, Match, Goal), where a hand on the case may brush it: there
// it takes a hold (os/ui.h).
bool Game::leaving() {
  if (!inPlay()) return released(SIGN_HX, SIGN_HY, SIGN_HR);
  UiAudit::add(SIGN_HX - SIGN_HR, SIGN_HY - SIGN_HR, 2 * SIGN_HR, 2 * SIGN_HR);
  return hold() >= 1;
}
float Game::hold() const { return inPlay() ? hold_.ring() : 0; }

// The how-to card (os/howto.h): held flat and still the ring fills, then the two lines, and a tip starts the match
// from the grip the ring settled on.
void Game::updateCalibrate() {
  card_.step({in_.gx, in_.gy, in_.gz}, ms_, in_.tap && !ui::onSign(in_));   // a tap on the lines starts it too
  if (card_.go()) { neutral_ = card_.neutral(); newMatch(teaching()); }
}
void Game::updateKickoff() {
  if (ms_ - pageMs_ >= KICKOFF_MS) go(SC_MATCH);
}
// Fixed steps (tune.h), the tilt as it is this frame. A press anywhere but on the leave sign is the kid's one button.
void Game::updateMatch(uint32_t dt) {
  stepMs_ += dt > MAX_FRAME_MS ? MAX_FRAME_MS : dt;
  tapPending_ = tapPending_ || (in_.pressed && !onSign(in_.downX, in_.downY));
  for (; stepMs_ >= STEP_MS && match_.scored < 0 && !match_.over; stepMs_ -= STEP_MS) {
    step(match_, tilt_, tapPending_);
    tapPending_ = false;
  }
  if (match_.scored < 0 && !match_.over) return;
  if (finished(match_)) decide();
  go(match_.scored >= 0 ? SC_GOAL : SC_FULLTIME);
}
// GOAL! stays up for GOAL_MS whatever the kid taps: a kid mashing the glass still sees it.
void Game::updateGoal() {
  if (ms_ - pageMs_ < GOAL_MS) return;
  if (finished(match_)) { go(SC_FULLTIME); return; }
  kickoff(match_, 1 - match_.scored);
  go(SC_KICKOFF);
}
// Only the go sign plays on, and only a press that began once the result had shown for FT_READY_MS: one that went
// down on the unlit sign never counts, however long it is held.
bool Game::ftReady() const { return screen_ == SC_FULLTIME && ms_ - pageMs_ >= FT_READY_MS; }
bool Game::ftPress() const { return ftReady() && (int32_t)(pressMs_ - pageMs_) >= (int32_t)FT_READY_MS; }
void Game::updateFullTime() {
  if (released(GO_HX, FT_GO_HY, GO_HR) && ftPress()) go(SC_CALIBRATE);
}

// The aim spot and the pass marker show only while the kid can kick: on the Kickoff and Match pages.
Kick Game::kidAim() const {
  const bool live = screen_ == SC_KICKOFF || screen_ == SC_MATCH;
  if (!live || match_.ball.owner != match_.control) return {Kick::ROLL, -1, {0, 0}};
  return kidKick(match_, tilt_);
}
int Game::clockSteps() const {   // the clock dial's 24 steps, filled so far (the extra time: all of them)
  const int s = (int)((float)match_.ms / MATCH_MS * paint::CLOCK_STEPS + 0.5f);
  return s < paint::CLOCK_STEPS ? s : paint::CLOCK_STEPS;
}
int Game::countdown() const {   // the Kickoff page's 3-2-1, the digit showing
  const int left = 3 - (int)((ms_ - pageMs_) * 3 / KICKOFF_MS);
  return left < 1 ? 1 : left > 3 ? 3 : left;
}
// What moves on this page, each with a box (shadow included) and a key: the pixels in the box are fully named by the
// box and the key, so an unchanged pair needs no repaint.
int Game::movers(Mover* out) const {
  if (screen_ == SC_FULLTIME) return 0;   // nothing moves on an empty court
  if (screen_ == SC_CALIBRATE) {   // the ring as it fills; its lines change with the look
    out[0] = {paint::CARD_RING, card_.key()};
    return 1;
  }
  const Kick k = kidAim();
  int n = 0;
  for (int i = 0; i < PLAYERS; i++) {
    const Player& p = match_.pl[i];
    const int key = dirIndex(p.face) | (i == match_.control) << 4 | (k.kind == Kick::PASS && k.to == i) << 5;
    out[n++] = {paint::playerBox(sx(p.p.x), sy(p.p.y)), key};
  }
  out[n++] = {paint::ballBox(sx(match_.ball.p.x), sy(match_.ball.p.y)), 0};
  out[n++] = {k.kind == Kick::SHOOT ? paint::aimBox(sx(k.at.x), sy(k.at.y) - NET_DEPTH / 2) : paint::NONE, 0};
  out[n++] = {paint::clockBox(), clockSteps()};
  return n;
}
bool Game::goPressed() const {
  return screen_ == SC_FULLTIME && ftPress() && pressing(GO_HX, FT_GO_HY, GO_HR);
}
// On the Goal page the digit that just changed blinks (BLINK_MS on, BLINK_MS off), so the eye goes to whose it is:
// the team whose digit is off right now, or -1.
int Game::blinkOff() const {
  if (screen_ != SC_GOAL || match_.scored < 0) return -1;
  return (ms_ - pageMs_) / BLINK_MS % 2 ? match_.scored : -1;
}
uint32_t Game::look() const {
  const uint32_t count = screen_ == SC_KICKOFF ? (uint32_t)countdown() : 0;
  return (uint32_t)pressing(SIGN_HX, SIGN_HY, SIGN_HR) | (uint32_t)(hold() * 24) << 1 | (uint32_t)match_.score[TEAL] << 6 |
         (uint32_t)match_.score[CORAL] << 9 | count << 12 | (uint32_t)goPressed() << 14 | (uint32_t)ftReady() << 15 |
         (uint32_t)card_.phase() << 16 | (uint32_t)card_.elbows() << 18 | (uint32_t)(blinkOff() + 1) << 19;
}

using DrawFn = void (Game::*)();
void Game::draw() {
  static const DrawFn DRAW[] = {&Game::drawCalibrate, &Game::drawKickoff, &Game::drawPitch, &Game::drawGoal, &Game::drawFullTime};
  static_assert(sizeof DRAW / sizeof DRAW[0] == SC_COUNT, "one draw per page, in Screen order");
  const DrawFn fn = DRAW[screen_];   // never (this->*TABLE[i])(): see Biscuit's game.cpp
  (this->*fn)();
}
void Game::render() {
  Mover now[MAX_MOVERS];
  const int n = movers(now);
  frames_.render(now, n, look(), [this] { draw(); });
}

// Shadows first, then the kid's ring on the ground, the players nearest the top first (a player lower down stands in
// front), and the ball over them all: at a player's feet his head would hide it, and the ball is what the kid follows.
// Then the scoreboard and the leave sign.
void Game::drawPitch() {
  paint::court();
  if (screen_ == SC_KICKOFF) paint::chevrons(3 - countdown(), teamOf(match_.ball.owner) == CORAL);
  const Kick k = kidAim();
  if (k.kind == Kick::SHOOT) paint::aimSpot(sx(k.at.x), sy(k.at.y) - NET_DEPTH / 2);
  for (const Player& p : match_.pl) paint::playerShadow(sx(p.p.x), sy(p.p.y));
  const Ball& b = match_.ball;
  paint::ballShadow(sx(b.p.x), sy(b.p.y));
  const Player& c = match_.pl[match_.control];
  paint::ring(sx(c.p.x), sy(c.p.y));
  int order[PLAYERS];
  for (int i = 0; i < PLAYERS; i++) {   // insertion sort by row, index breaking ties
    int j = i;
    for (; j > 0 && sy(match_.pl[order[j - 1]].p.y) > sy(match_.pl[i].p.y); j--) order[j] = order[j - 1];
    order[j] = i;
  }
  for (int i : order) {
    const Player& p = match_.pl[i];
    paint::player(sx(p.p.x), sy(p.p.y), dirVec(dirIndex(p.face)),
                  {KIT[i], HAIR[i], paint::NUMBERS[i], isKeeper(i), k.kind == Kick::PASS && k.to == i});
  }
  paint::ball(sx(b.p.x), sy(b.p.y));
  paint::scoreboard(match_.score[TEAL], match_.score[CORAL], blinkOff());
  paint::clock(clockSteps());
  ui::sign565(false, pressing(SIGN_HX, SIGN_HY, SIGN_HR), hold());
}
// The kid's number 10 alone in the centre circle, under the how-to card.
void Game::drawCalibrate() {
  paint::court();
  paint::playerShadow(sx(0), sy(0));
  paint::player(sx(0), sy(0), {0, -1}, {paint::KIT_TEAL, HAIR[0], paint::NUMBERS[0], false, false});
  paint::card(card_, paint::LINES);
  ui::sign565(false, pressing(SIGN_HX, SIGN_HY, SIGN_HR), 0);
}
void Game::drawKickoff() {
  static const char* const COUNT[] = {"1", "2", "3"};
  drawPitch();
  paint::banner(COUNT[countdown() - 1], COUNTDOWN_Y);
}
// Whose goal it was, at a glance: the kid's (or coral's own goal) is GOAL! on the kid's teal; coral's by its own play
// THEY SCORED on coral's colour, no cheer; an own goal by the kid's side OOPS! OTHER WAY under an arrow up the court.
void Game::drawGoal() {
  drawPitch();
  if (match_.ownGoal) {
    paint::upArrow(CX, OWN_ARROW_Y);
    paint::banner(paint::OOPS_WORD, GOAL_Y, paint::OTHER_WAY);
  } else if (match_.scored == CORAL) {
    paint::banner(paint::THEY_WORD, GOAL_Y, paint::SCORED_WORD, paint::PLATE_CORAL);
  } else {
    paint::banner(paint::GOAL_WORD, GOAL_Y, nullptr, paint::PLATE_TEAL);
  }
}
// The court cleared: the cup for a win, the score on the two teams' tiles, the go sign (unlit until FT_READY_MS).
void Game::drawFullTime() {
  paint::court();
  paint::result(match_.score[TEAL], match_.score[CORAL], match_.score[TEAL] > match_.score[CORAL]);
  if (match_.teach && match_.score[TEAL] < match_.score[CORAL]) paint::hint(paint::TAP_TO_KICK);
  paint::goSign(GO_X, FT_GO_Y, goPressed(), ftReady());
  ui::sign565(false, pressing(SIGN_HX, SIGN_HY, SIGN_HR), 0);
}

bool Game::takeSave(const void** data, size_t* len, bool allowed) {
  if (!allowed || !dirty_) return false;
  seal(save_);
  *data = &save_; *len = sizeof save_;   // the shell copies it out before the next update
  dirty_ = false;
  return true;
}

const char* Game::screenName() const {
  static const char* const N[] = {"fc_calibrate", "fc_kickoff", "fc_match", "fc_goal", "fc_fulltime"};
  static_assert(sizeof N / sizeof N[0] == SC_COUNT, "one name per page");
  return N[screen_];
}
void Game::debugPrint() {
  const Player& c = match_.pl[match_.control];
  printf("[tiltfc wins=%u level=%u rung=%u teal=%d coral=%d clock=%u control=%d owner=%d x=%d y=%d bx=%d by=%d teach=%d]\n",
         (unsigned)save_.wins, (unsigned)save_.level, (unsigned)save_.rung, match_.score[TEAL], match_.score[CORAL], (unsigned)(match_.ms / 1000),
         match_.control, match_.ball.owner, (int)lroundf(c.p.x), (int)lroundf(c.p.y), (int)lroundf(match_.ball.p.x),
         (int)lroundf(match_.ball.p.y), (int)match_.teach);
  printf("neutralX=%d neutralY=%d neutralZ=%d card=%d ring=%d elbows=%d\n", neutral_.x, neutral_.y, neutral_.z,
         (int)card_.phase(), (int)(card_.ring() * 100), (int)card_.elbows());
  printf("screen=%s\n", screenName());
}
void Game::debugCmd(const char* cmd) {
  if (!strcmp(cmd, "kickoff")) {   // the match seeded by its number alone, as the playtests recorded it
    neutral_ = {in_.gx, in_.gy, in_.gz};
    seed_ = 0;
    newMatch(false);
    return;
  }
  static const char* const GOALS[] = {"goalteal", "goalcoral", "goalown"};   // a goal of each kind, its Goal page
  for (int k = 0; k < 3; k++) {
    if (strcmp(cmd, GOALS[k]) || match_.over) continue;
    match_.scored = k ? CORAL : TEAL;
    match_.ownGoal = k == 2;
    match_.score[match_.scored]++;
    if (finished(match_)) decide();
    go(SC_GOAL);
    return;
  }
  int t, c;
  if (sscanf(cmd, "score%d-%d", &t, &c) == 2 && t >= 0 && c >= 0 && t < GOALS_TO_WIN && c < GOALS_TO_WIN) {
    match_.score[TEAL] = (uint8_t)t; match_.score[CORAL] = (uint8_t)c;
    return;
  }
  if (sscanf(cmd, "clock%d", &t) == 1 && t >= -(int)(EXTRA_MS / 1000) && t <= (int)(MATCH_MS / 1000))
    match_.ms = (uint32_t)((int)MATCH_MS - t * 1000);
}
}  // namespace fc
