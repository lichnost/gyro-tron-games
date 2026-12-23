// Marble Kick: a wooden labyrinth toy seen from above, a felt pitch inside. Tilt the device and the ball rolls; roll it
// past the pegs into the goal cut into the rim. Tilt is the only control: during play a brush of the glass does
// nothing, and leaving takes holding the home sign. Nothing punishes: no timer, no lives; a hole only sends the ball
// back to the start; a level is only not finished yet. Runs as an App in the Porthole shell, all on the RGB565 surface.
// Rules: physics.h, levels.h, tune.h; save: save.h; look: render.h.
// Design: docs/superpowers/specs/2026-09-27-marble-kick-design.md.
#pragma once
#include <stdint.h>
#include "app.h"
#include "howto.h"
#include "physics.h"
#include "render.h"
#include "canvas.h"
#include "save.h"
#include "ui.h"

namespace marble {
class Game final : public App {
 public:
  const char* name() const override { return "Marble Kick"; }
  const gfx::Sprite& icon() const override;
  const char* store() const override { return STORE; }
  void enter(const AppEnter& e) override;
  void update(uint32_t nowSec, uint32_t ms, const Input& in) override;
  void render() override;
  Surface surface() const override { return SURFACE_RGB565; }
  Tint tint() const override { return daylight_ ? TINT_DAY : clockTint(now_); }   // the launcher's light: handing back keeps it
  bool asleep() const override { return false; }
  bool soundOn(uint32_t) override { return false; }        // no sound in slice 1
  bool takeSave(const void** data, size_t* len, bool allowed) override;
  bool wantsHome() override { bool w = wantsHome_; wantsHome_ = false; return w; }
  void leave() override {}
  const char* screenName() const override;
  void debugPrint() override;
  void debugCmd(const char* cmd) override;   // "level<N>": calibrate as held now and play level N (1-based)
  const Ball& ball() const { return ball_; }   // for host/test_marble.cpp's render check

  enum Screen : uint8_t { SC_CALIBRATE, SC_PLAY, SC_GOAL, SC_DONE, SC_COUNT };

 private:
  Save save_{};                   // the level reached
  bool dirty_ = false, wantsHome_ = false;
  uint32_t now_ = 0, ms_ = 0, pageMs_ = 0;   // pageMs_: when this page appeared (the goal, the celebration)
  bool daylight_ = false;                    // AppEnter::daylight
  Input in_{};
  ui::FreshGate gate_;            // every page change ignores touches for a moment (os/ui.h)
  ui::Hold hold_;                 // Play: the home sign held
  Screen screen_ = SC_CALIBRATE;
  int level_ = 0;                 // the level on the tray (index into LEVELS)
  Grav neutral_ = {0, 0, -1000};  // gravity as the kid held the device when play started
  Ball ball_{};
  uint32_t stepMs_ = 0;           // time not yet simulated, under one STEP_MS
  howto::Card card_;              // Calibrate: the how-to card; its ring's grip is play's neutral
  Teach* teach_ = nullptr;        // AppEnter::teach
  bool firstRun_ = false;         // a visit that teaches: the level coin and the Goal page's stars wait for one goal
  // What each of the panel's two buffers holds (os/canvas.h): this page, its movers (the ball, the moving pegs, a
  // moving goal; the card's ring) as boxes with keys, and the rest of its state as `look` (pressed buttons, the hold
  // ring, the card's lines, stars picked up, the confetti's frame).
  static constexpr int MAX_MOVERS = 2 + MAX_PEGS;
  using Mover = canvas::Mover;
  canvas::Frames<MAX_MOVERS> frames_;

  void go(Screen s);
  void play(int level);
  bool pressing(int cx, int cy, int r) const { return ui::pressing(in_, cx, cy, r); }
  bool pressingBox(int cx, int cy, int half) const;
  bool goPressed() const;
  bool leaving();
  float hold() const;             // Play: how far holding the home sign has got to leaving, 0..1 (os/ui.h)
  int pressedCoin() const;        // Done: the coin under the finger, or -1
  Mover ballMover() const;
  int movers(Mover* out) const;
  uint32_t look() const;
  void draw();
  void updateCalibrate(); void drawCalibrate();
  void updatePlay(uint32_t dt); void drawPlay();
  void updateGoal(); void drawGoal();
  void updateDone(); void drawDone();
  void drawTray(bool things);     // the tray, the level's things (or none), the goalposts, the ball, the bumper
  void drawShadows(bool things, const paint::Mouth& m) const;
  void drawThings() const;
  void drawBall() const;
  void drawFlags() const;
};
}  // namespace marble
