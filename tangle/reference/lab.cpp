// Tangle's Lab, the Game's side: the knob pages, the practice arena, and what every round
// records for telemetry's tangle_round and the serial trace (os/trace.h). The knobs themselves are lab.h's.
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "telemetry.h"
#include "trace.h"

namespace tangle {
void Game::openLab() {
  go(Screen::Lab);
  labOn_ = false; held_ = -1; noteMs_ = 0;
}
// A practice round: straight into play after a crash (the grip is the one just played), through the count at first.
void Game::labRound(bool count) {
  if (log_.on) finishLog();
  labOn_ = true;
  practice(round_, seed_++, knobs_.bots ? 3 : 0, knobs_.tune.pace);
  roundNo_++; rounds_++; steer_ = 0; roll_ = {0, 0}; noHopMs_ = exitTapMs_ = outMs_ = 0; skip_ = false;
  if (count) { stick_.arm(); go(Screen::Count); }
  else go(Screen::Play);
}
// Out in practice: the crash shows a moment, then the next one starts. One still going starts over at
// LAB_ROUND_MAX_MS, before its clock outruns the trail's 16-bit ticks.
bool Game::labPlayTick() {
  if (round_.ms >= LAB_ROUND_MAX_MS) { labRound(false); return true; }
  if (round_.p[you_].alive) return false;
  if (!outMs_) outMs_ = ms_;
  if (ms_ - outMs_ < LAB_RESTART_MS) return false;
  labRound(false);
  return true;
}
// A knob's minus or plus acts on the press, and again every REPEAT_MS while held there.
void Game::knobPress() {
  if (!in_.down) { held_ = -1; return; }
  const int base = labPage_ * lab::ROWS;
  if (in_.pressed) {
    held_ = -1;
    for (int b = 0; b < 2 * lab::ROWS; b++)
      if (inside(in_, paint::labStep(b))) { held_ = (int8_t)b; repeatMs_ = ms_ + REPEAT_AFTER_MS; break; }
    if (held_ >= 0) lab::nudge(knobs_, base + held_ / 2, held_ % 2 ? 1 : -1);
    return;
  }
  if (held_ < 0 || !inside(in_, paint::labStep(held_)) || (int32_t)(ms_ - repeatMs_) < 0) return;
  repeatMs_ += REPEAT_MS;
  lab::nudge(knobs_, base + held_ / 2, held_ % 2 ? 1 : -1);
}
// KNOBS in practice and RESET on the page take a hold: a brush in play, or a slip off BACK, must not act. A tap
// makes the button say HOLD.
bool Game::labHeld(const ui::Box& b, bool armed) {
  if (in_.pressed && inside(in_, b)) labTapMs_ = ms_;
  labHold_.step(armed && ui::pressing(in_, b), ms_);
  return labHold_.progress() >= 1;
}
void Game::updateLab() {
  if (ui::onSign(in_)) { noteMs_ = 0; go(Screen::Title); return; }   // the sign's arrow: back to the title
  if (noteMs_) {   // USE THESE's card: a tap or a few seconds put it away
    if (in_.tap || ms_ - noteMs_ > NOTE_MS) noteMs_ = 0;
    return;
  }
  knobPress();
  if (labHeld(paint::LAB_RESET)) { knobs_ = {}; board_ = {}; labHold_ = {}; labTapMs_ = 0; gate_.shown(ms_); return; }   // the finger must lift first
  if (!in_.tap) return;
  if (inside(in_, paint::LAB_PREV)) labPage_ = (uint8_t)((labPage_ + lab::PAGES - 1) % lab::PAGES);
  else if (inside(in_, paint::LAB_NEXT)) labPage_ = (uint8_t)((labPage_ + 1) % lab::PAGES);
  else if (inside(in_, paint::LAB_PLAY)) labRound(true);
  else if (inside(in_, paint::LAB_USE)) { board_ = knobs_.tune; noteMs_ = ms_; }
}
void Game::labView(paint::View& v) const {
  v.labBtn = screen_ == Screen::Title;
  v.pressedLab = v.labBtn && ui::pressing(in_, paint::LAB);
  v.touch = tune().control == TOUCH;
  if (screen_ != Screen::Lab && !labOn_) return;
  v.labHold = labHold_.progress();
  v.holdLab = labTapMs_ && ms_ - labTapMs_ < HINT_MS && v.labHold == 0;
  v.lab = labOn_;
  v.tried = watch_.tried; v.passed = watch_.passed;
  if (labOn_) { v.pressedLab = ui::pressing(in_, paint::LAB_KNOBS); return; }
  auto& k = v.knobs;
  k.page = labPage_;
  for (int r = 0; r < lab::ROWS; r++) {
    const int n = labPage_ * lab::ROWS + r;
    k.label[r] = lab::range(n).label;
    lab::text(knobs_, n, k.value[r], sizeof k.value[r]);
  }
  k.inUse = lab::same(knobs_.tune, board_);
  k.note = noteMs_ != 0;
  k.pressed = -1;
  for (int b = 0; b < paint::LAB_BOXES; b++)
    if (ui::pressing(in_, paint::labBox(b))) k.pressed = b;
}

int Game::botsIn() const {
  if (together_) return __builtin_popcount(bots_);
  return labOn_ ? (knobs_.bots ? 3 : 0) : MAX_PLAYERS - 1;
}
void Game::mark(const char* fmt, ...) {
  size_t n = strlen(marks_);
  if (n && n + 1 < sizeof marks_) marks_[n++] = '|';
  va_list a;
  va_start(a, fmt);
  vsnprintf(marks_ + n, sizeof marks_ - n, fmt, a);
  va_end(a);
}
static const char* gripName(const controls::Stick& s, uint8_t control) {
  return control == TOUCH ? "none" : s.grip() == steer::WHEEL ? "wheel" : "hand";
}
void Game::beginLog() {
  log_ = {}; log_.on = true;
  watch_ = {}; outMs_ = 0;
  const Tune& t = tune();
  char k[24];
  lab::line(t, k);
  mark("start:%s:%s:%s:lab%d:bots%d", lab::CONTROL_NAMES[t.control], gripName(stick_, t.control), k, (int)labOn_, botsIn());
}
// While your head is in the round: frames, time, full steer, and reversals (the steer's sign changed past the dead
// zone, where it is 0).
void Game::logFrame(uint32_t dt) {
  if (!log_.on || !round_.p[you_].alive) return;
  log_.frames++; log_.ms += dt;
  log_.full += fabsf(steer_) >= 0.99f;
  const int8_t s = steer_ > 0 ? 1 : steer_ < 0 ? -1 : 0;
  if (s && log_.sign && s != log_.sign) log_.flips++;
  if (s) log_.sign = s;
}
// The round's line in telemetry (docs/telemetry-events.md): one per round you played, solo, together or in the Lab.
void Game::finishLog() {
  log_.on = false;
  const Player& p = round_.p[you_];
  const Tune& t = tune();
  const char* end = endName(p);
  mark("end:%s", end);
  char k[24];
  lab::line(t, k);
  using telemetry::P;
  telemetry::emit("tangle_round", {P("control", lab::CONTROL_NAMES[t.control]), P("grip", gripName(stick_, t.control)), P("knobs", k),
                                   P("secs", (long)((p.alive ? round_.ms : p.outMs) / 1000)), P("end", end),
                                   P("tried", (long)watch_.tried), P("passed", (long)watch_.passed),
                                   P("full_pct", (long)(log_.frames ? log_.full * 100 / log_.frames : 0)),
                                   P("reversals", (long)log_.flips), P("fps", (long)(log_.ms ? log_.frames * 1000 / log_.ms : 0)),
                                   P("lab", (long)labOn_), P("bots", (long)botsIn())});
}
// One line a frame while the trace is on: the clock, the frame, raw and filtered gravity (mg), the steer and heading
// (x1000), the head (px) and this frame's events. tools/tangle_trace.py reads it.
void Game::traceFrame(uint32_t dt) {
  if (trace::on() && (log_.on || marks_[0])) {
    const Player& p = round_.p[you_];
    const tilt::Grav f = stick_.filtered();
    char line[256];
    snprintf(line, sizeof line, "TT t=%u dt=%u a=%d,%d,%d f=%d,%d,%d s=%d h=%d x=%.1f y=%.1f ev=%s", (unsigned)ms_, (unsigned)dt,
             in_.gx, in_.gy, in_.gz, f.x, f.y, f.z, (int)lroundf(steer_ * 1000), (int)lroundf(remainderf(p.a, 6.2831853f) * 1000),
             p.x, p.y, marks_[0] ? marks_ : "-");
    trace::line(line);
  }
  marks_[0] = 0;
}
}  // namespace tangle
