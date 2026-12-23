#include "game.h"
#include <stdio.h>
#include <string.h>
#include "telemetry.h"
#include "trace.h"

namespace tangle {
namespace {
const bool BOTS[MAX_PLAYERS] = {false, false, false, false};
const bool SOLO[MAX_PLAYERS] = {true, false, false, false};   // solo you are player 0, the bots the rest
}  // namespace

void Game::enter(const AppEnter& e) {
  rawMs_ = e.ms; ms_ = 0; seed_ = e.ms | 1; home_ = false; in_ = {};
  demo_ = e.demo; teach_ = e.teach;
  labOn_ = false; noteMs_ = 0; held_ = -1; log_ = {};
  you_ = 0; together_ = on_ = false;
  radio_ = demo_ ? nullptr : lan::radio();   // demo mode or no radio: nullptr, never touched
  party_.begin(radio_, together::GAME);
  party_.setCheck(together::valid);
  if (e.who) party_.setMe(e.who->name, e.who->avatar);
  paint::forget();
  cardNext_ = teaching();
  if (demo_ || cardNext_) startMatch();   // demo mode or being taught: straight into a match (taught: the card first)
  else go(Screen::Title);
}
void Game::leave() {
  if (log_.on) finishLog();   // left mid-round: still a round played
  endTogether();
  if (on_) { party_.open(false); radio_->stop(); on_ = false; }
  paint::release();
}
void Game::go(Screen s) {
  if (log_.on && s != Screen::Play) finishLog();
  screen_ = s; pageMs_ = ms_; stepMs_ = taps_ = 0; hold_ = labHold_ = {}; labTapMs_ = 0;
  if (s != Screen::Play || tune().control != TOUCH) gate_.shown(ms_);   // a finger held through GO already steers
  if (s == Screen::Title) { labOn_ = false; start(round_, seed_++, BOTS); roundNo_++; }
  if (s == Screen::Play) beginLog();
}
// The values this round runs at: the Lab's in practice, solo rounds the board's choice (USE THESE), together the
// defaults (every board alike).
const Tune& Game::tune() const {
  static const Tune DEFAULTS{};
  if (labOn_) return knobs_.tune;
  return together_ ? DEFAULTS : board_;
}
void Game::startMatch() {
  labOn_ = false;
  memset(score_, 0, sizeof score_);
  rounds_ = matchMs_ = 0;
  newRound();
}
void Game::newRound() {
  if (log_.on) finishLog();
  if (together_) { hostRound(); return; }
  start(round_, seed_++, SOLO, tune().pace);
  freshRound();
}
void Game::freshRound() {
  roundNo_++; rounds_++; steer_ = 0; roll_ = {0, 0}; noHopMs_ = exitTapMs_ = 0; skip_ = scored_ = again_ = false;
  stick_.arm();
  if (!cardNext_ || together_) { go(Screen::Count); return; }
  cardNext_ = false;
  card_.begin(tune().control == TOUCH ? howto::TAP : howto::WHEEL, true);
  go(Screen::Card);
}
// The card instead of the round's count: the ring fills while the board is held still, then its lines, and turning it
// (or a tap, steered by a finger) starts the round from the grip the ring settled on.
void Game::updateCard() {
  card_.step({in_.gx, in_.gy, in_.gz}, ms_, in_.tap && !ui::pressingSign(in_));
  if (!card_.go()) return;
  stick_.settleOn(card_.neutral());
  go(Screen::Play);
}
bool Game::leaving() {
  if (inRound()) {   // a hand on the case may brush the glass: a hold
    constexpr int R = ui::SIGN_HIT_R;
    UiAudit::add(ui::SIGN_CX - R, ui::SIGN_CY - R, 2 * R, 2 * R);   // the round's way out, for the UI audit
    hold_.step(ui::pressingSign(in_), ms_);
    return hold_.progress() >= 1;
  }
  return ui::onSign(in_) && screen_ != Screen::Lobby && screen_ != Screen::Lab;   // there the sign goes back
}
void Game::update(uint32_t, uint32_t ms, const Input& in) {
  const int32_t elapsed = (int32_t)(ms - rawMs_);
  const uint32_t dt = elapsed <= 0 ? 0 : (uint32_t)elapsed > MAX_FRAME_MS ? MAX_FRAME_MS : (uint32_t)elapsed;
  rawMs_ = ms; ms_ += dt; in_ = in;
  gate_.filter(in_, ms_);
  stick_.tune(tune().feel, tune().control);
  stick_.feed({in.gx, in.gy, in.gz}, ms_, dt);
  if (leaving()) { home_ = true; return; }
  togetherTick();
  switch (screen_) {
    case Screen::Title: updateTitle(dt); break;
    case Screen::Count: updateCount(); break;
    case Screen::Play: updatePlay(dt); break;
    case Screen::Over: updateOver(); break;
    case Screen::Win: updateWin(); break;
    case Screen::Lobby: updateLobby(); break;
    case Screen::Lab: updateLab(); break;
    case Screen::Card: updateCard(); break;
  }
}
// The title plays a round of four bots behind its words, over and over.
void Game::updateTitle(uint32_t dt) {
  if (in_.tap && inside(in_, playBox())) { startMatch(); return; }
  if (in_.tap && inside(in_, paint::LAB)) { openLab(); return; }
  if (radio_ && in_.tap && inside(in_, paint::TOGETHER)) { openLobby(); return; }
  const float none[MAX_PLAYERS] = {};
  const bool no[MAX_PLAYERS] = {};
  for (stepMs_ += dt; stepMs_ >= STEP_MS; stepMs_ -= STEP_MS) step(round_, none, no);
  if (over(round_) && ms_ - pageMs_ > 1000) { start(round_, seed_++, BOTS); roundNo_++; pageMs_ = ms_; }
}
// 3, 2, 1: the way the board is held now is straight ahead. A board never held still starts once COUNT_MAX_MS is up;
// steered by touch, the tilt does not matter and it goes at COUNT_MS.
void Game::updateCount() {
  const uint32_t t = ms_ - pageMs_;
  if (t + NEUTRAL_FROM_END_MS < COUNT_MS) { stick_.arm(); return; }   // straight ahead is how it is held at GO, not before
  // Together every board goes at COUNT_MS, held still or not: the trails start together, so their clocks agree.
  const bool fixed = together_ || tune().control == TOUCH;
  if (t >= (fixed ? COUNT_MS : COUNT_MAX_MS) || (t >= COUNT_MS && stick_.steady())) { stick_.settle(); go(Screen::Play); }
}
void Game::updatePlay(uint32_t dt) {
  playFrame(dt);
  traceFrame(dt);
}
void Game::hop() { if (round_.p[you_].hopped) noHopMs_ = ms_; else taps_++; }
// The finger in play: the home sign needs a hold here (a tap says so); out, a tap plays the rest of the round at
// SKIP_FORWARD; else a press is the hop, in the tilt controls (steered by touch, a finger only steers).
void Game::touches(bool touch) {
  if (in_.pressed && ui::pressingSign(in_)) { exitTapMs_ = ms_; return; }
  if (labOn_ && inside(in_, paint::LAB_KNOBS)) return;   // a hold there goes back to the knobs
  if (in_.pressed && !round_.p[you_].alive) { skip_ = !together_; return; }
  if (in_.pressed && !touch) hop();
}
// Touch steering, a stick under the finger (board playtest: halves that turn and a middle that hops were not how a
// finger thinks): drag from where the finger went down and the trail turns toward the way dragged, on the screen, as the
// hand's tip does (TOUCH_PX_PER_DEG). A finger on the home sign or KNOBS steers nothing.
float Game::touchSteer() const {
  if (!in_.down || ui::pressingSign(in_) || (labOn_ && inside(in_, paint::LAB_KNOBS))) return 0;
  const steer::Tip t{(in_.x - in_.downX) / TOUCH_PX_PER_DEG, (in_.y - in_.downY) / TOUCH_PX_PER_DEG};
  return controls::pointTo(t, round_.p[you_].a, tune().feel);
}
// The frame's steps of the rules, the hop with the first, each step's holes tried and passed.
void Game::steps(uint32_t ms) {
  stepMs_ += ms;
  if (stepMs_ > MAX_STEPS * STEP_MS) stepMs_ = MAX_STEPS * STEP_MS;   // a long frame never outruns the ink ring
  while (stepMs_ >= STEP_MS && !over(round_)) {
    stepMs_ -= STEP_MS;
    float steer[MAX_PLAYERS] = {};
    bool hop[MAX_PLAYERS] = {};
    steer[you_] = steer_; hop[you_] = taps_ > 0;
    drive(round_.p[you_], &steer[you_]);
    if (taps_) taps_--;
    step(round_, steer, hop);
    const uint8_t m = watch(watch_, round_, you_);
    if (m & MARK_TRIED) mark("tried");
    if (m & MARK_PASSED) mark("passed");
  }
}
// Your head's own speed this step (TILT SPEED, TILT ROLL), or the round's (0). A marble sets the heading itself.
void Game::drive(Player& p, float* steer) {
  const Tune& t = tune();
  p.vel = 0;
  if (t.control == TILT_SPEED) p.vel = controls::speedOf(tip_, t.pace.speed, t.feel);
  if (t.control != TILT_ROLL) return;
  controls::roll(roll_, tip_, t.pace.speed, t.feel);
  const float v = sqrtf(roll_.vx * roll_.vx + roll_.vy * roll_.vy);
  if (v > 1) p.a = atan2f(roll_.vy, roll_.vx);
  p.vel = std::clamp(v, CRAWL, t.pace.speed);
  *steer = 0;
}
void Game::playFrame(uint32_t dt) {
  if (in_.pressed) knobsArmed_ = inside(in_, paint::LAB_KNOBS);   // a finger put down in the count is not a KNOBS hold
  if (!in_.down) knobsArmed_ = false;
  if (labOn_ && labHeld(paint::LAB_KNOBS, knobsArmed_)) { go(Screen::Lab); labOn_ = false; return; }
  const Tune& t = tune();
  setPace(round_, t.pace);   // a knob changed takes effect at the next step
  touches(t.control == TOUCH);
  steer_ = t.control == TOUCH ? touchSteer() : stick_.steer(round_.p[you_].a);
  tip_ = stick_.tip();
  logFrame(dt);
  const bool was = round_.p[you_].alive;
  // Out, the bots finish quick; together the round's time is everyone's, so it runs on as it is; the Lab starts over.
  const int speed = was || together_ || labOn_ ? 1 : skip_ ? SKIP_FORWARD : FAST_FORWARD;
  matchMs_ += dt;
  steps(dt * speed);
  if (was && !round_.p[you_].alive) mark("crash:%s", endName(round_.p[you_]));
  if (labOn_) labPlayTick();
  else if (over(round_)) endRound();
}
static_assert(MAX_STEPS < INK_RING, "a frame must not outrun the ink ring");
void Game::endRound() {
  if ((!together_ || party_.amHost()) && !scored_) addPoints();   // a guest's score row is the host's word; a new host may hold it already
  go(Screen::Over);
}
void Game::addPoints() {
  for (int i = 0; i < MAX_PLAYERS; i++) { const int s = score_[i] + points(round_, i); score_[i] = (uint8_t)(s > 99 ? 99 : s); }
  scored_ = true;
}
int Game::leader() const { return tangle::leader(score_); }
void Game::updateOver() {
  if (ms_ - pageMs_ < OVER_MS) return;
  if (together_ && !party_.amHost()) return;   // the host moves everyone on
  if (!scored_) addPoints();   // host now, and the one before never scored this round
  const int best = leader();
  if (best < 0 || score_[best] < WIN_POINTS) { newRound(); return; }   // a tie at the top plays on
  win();
}
// Solo, AGAIN is a new match. Together the party stays: the host's AGAIN starts the next match for every board still
// in it; a guest's waits for the host's (and a guest that becomes host, its own starts it).
void Game::updateWin() {
  if (in_.tap && inside(in_, paint::MAIN)) {
    if (!together_) { startMatch(); return; }
    again_ = true;
  }
  if (again_ && party_.amHost()) startMatch();
}
void Game::win() {
  const int best = leader();
  if (teach_) teach_->done();   // a match played to its end: the card is learned
  const telemetry::Prop more[2] = {telemetry::P("together", 1L), telemetry::P("boards", (long)boards_)};
  telemetry::roundFinished({name(), 0, best == you_ ? "won" : "lost", (long)(matchMs_ / 1000), (long)score_[you_],
                            telemetry::P("rounds", (long)rounds_), !together_,   // together: no warm-up, nobody waits
                            together_ ? more : nullptr, together_ ? 2 : 0});
  go(Screen::Win);
}
void Game::render() { paint::draw(view()); }
paint::View Game::view() const {
  paint::View v;
  static const paint::Page PAGES[] = {paint::Page::Title, paint::Page::Count, paint::Page::Play, paint::Page::Over,
                                      paint::Page::Win, paint::Page::Lobby, paint::Page::Lab, paint::Page::Card};
  v.page = PAGES[(int)screen_];
  v.round = &round_; v.roundNo = roundNo_; v.score = score_;
  v.you = screen_ == Screen::Title ? -1 : you_;
  v.radio = radio_ != nullptr; v.together = together_;
  v.ms = ms_;
  const uint32_t t = ms_ - pageMs_;
  v.countLeftMs = t >= COUNT_MS ? 0 : COUNT_MS - t;
  v.pageMs = t;
  v.holding = stick_.holding();
  v.exitHold = hold_.ring();
  v.signDown = ui::pressingSign(in_);
  v.card = &card_;
  v.fast = !round_.p[you_].alive;
  v.firstRound = rounds_ == 1;
  v.hopLeft = !round_.p[you_].hopped;
  v.noHop = noHopMs_ && ms_ - noHopMs_ < HINT_MS;
  v.holdHome = exitTapMs_ && ms_ - exitTapMs_ < HINT_MS && hold_.progress() == 0;
  v.matchWinner = leader();
  const bool buttons = screen_ == Screen::Title || screen_ == Screen::Win || screen_ == Screen::Lobby;
  v.pressedMain = again_ || (buttons && ui::pressing(in_, screen_ == Screen::Title ? playBox() : paint::MAIN));
  v.pressedTogether = screen_ == Screen::Title && radio_ && ui::pressing(in_, paint::TOGETHER);
  labView(v);
  if (screen_ == Screen::Lobby) lobbyView(v);
  if (together_) partyView(v);
  return v;
}
const char* Game::screenName() const {
  static const char* const N[] = {"tangle_title", "tangle_count", "tangle_play", "tangle_over", "tangle_win", "tangle_lobby", "tangle_lab",
                                 "tangle_card"};
  if (labOn_ && screen_ == Screen::Count) return "tangle_lab_count";
  if (labOn_ && screen_ == Screen::Play) return "tangle_lab_play";
  return N[(int)screen_];
}
void Game::debugPrint() {
  const Player& p = round_.p[you_];
  printf("[tangle screen=%s round=%u ms=%u alive=%d score=%u,%u,%u,%u you_alive=%d you_x=%d you_y=%d steer=%d hopped=%d wall=%d "
         "seat=%d joint=%d party_host=%d]\n",
         screenName(), (unsigned)rounds_, (unsigned)round_.ms, alive(round_), score_[0], score_[1], score_[2], score_[3],
         (int)p.alive, (int)p.x, (int)p.y, (int)lroundf(steer_ * 1000), (int)p.hopped, (int)wall(round_), you_,
         (int)together_, (int)party_.amHost());
  const tilt::Grav n = stick_.neutral();
  printf("neutralX=%d neutralY=%d neutralZ=%d grip=%s holding=%d\n", n.x, n.y, n.z,
         stick_.grip() == steer::WHEEL ? "wheel" : "hand", (int)(stick_.holding() * 100));
  const Tune& t = screen_ == Screen::Lab ? knobs_.tune : tune();   // the knobs on their page, else this round's
  char k[24];
  lab::line(t, k);
  printf("[tangle_lab lab=%d lab_page=%d control=%s knobs=%s speed=%d hole=%d gap_ms=%u bots=%d board_control=%s "
         "tried=%d passed=%d trace=%d]\n",
         (int)labOn_, labPage_, lab::CONTROL_NAMES[t.control], k, (int)lroundf(round_.speed),
         (int)lroundf(t.pace.hole), (unsigned)round_.gapMs, botsIn(), lab::CONTROL_NAMES[board_.control], watch_.tried,
         watch_.passed, (int)trace::on());
}
void Game::debugCmd(const char* cmd) {
  if (!strcmp(cmd, "title")) { go(Screen::Title); return; }
  if (!strcmp(cmd, "trace")) { trace::on() = !trace::on(); return; }   // the TT lines, to stderr in the sim
  if (!strcmp(cmd, "lab") && !together_) { openLab(); return; }
  if (!strcmp(cmd, "play")) { startMatch(); return; }
  if (!strcmp(cmd, "long") && labOn_) { round_.ms = LAB_ROUND_MAX_MS - 100; return; }   // practice about to start over
  if (!strcmp(cmd, "out")) { round_.p[you_].alive = false; return; }   // you crash now
  if (together_) return;   // the rest would start a match of this board's own
  if (!strcmp(cmd, "win")) { startMatch(); score_[you_] = WIN_POINTS - 1; return; }   // a point from the match
  if (!strcmp(cmd, "lose")) { startMatch(); score_[1] = WIN_POINTS - 1; return; }
  if (!strcmp(cmd, "won")) { startMatch(); score_[you_] = WIN_POINTS + 1; score_[2] = 7; go(Screen::Win); return; }   // the match page
  if (!strcmp(cmd, "wall")) { round_.ms = WALL_AT_MS + 5000; return; }   // the wall closing
}
}  // namespace tangle
