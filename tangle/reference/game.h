// Tangle: four trails on a round arena, steered by tilting the board; a round pays a point for each trail you
// outlast, and the first to WIN_POINTS alone takes the match. Solo against three bots, or two to
// four boards nearby in one match (together.h, game_together.cpp). Nothing saved.
#pragma once
#include "app.h"
#include "controls.h"
#include "howto.h"
#include "lab.h"
#include "lan.h"
#include "party.h"
#include "render.h"
#include "rules.h"
#include "together.h"
#include "ui.h"

namespace tangle {
inline bool inside(const Input& i, const ui::Box& b) { return i.hit(b.x, b.y, b.w, b.h); }
class Game final : public App {
 public:
  const char* name() const override { return "Tangle"; }
  const gfx::Sprite& icon() const override { return paint::icon(); }
  const char* store() const override { return "tangle"; }
  void enter(const AppEnter& e) override;
  void update(uint32_t nowSec, uint32_t ms, const Input& in) override;
  void render() override;
  Surface surface() const override { return SURFACE_RGB565; }
  Tint tint() const override { return TINT_DAY; }
  bool asleep() const override { return false; }
  bool soundOn(uint32_t) override { return false; }
  bool takeSave(const void**, size_t*, bool) override { return false; }
  bool wantsHome() override { const bool h = home_; home_ = false; return h; }
  void leave() override;
  const char* screenName() const override;
  void debugPrint() override;
  void debugCmd(const char* cmd) override;

  enum class Screen : uint8_t { Title, Count, Play, Over, Win, Lobby, Lab, Card };   // Card: the how-to card
  const Round& round() const { return round_; }
  const uint8_t* score() const { return score_; }
  float steering() const { return steer_; }
  const controls::Stick& stick() const { return stick_; }
  Screen screen() const { return screen_; }
  bool inRound() const { return screen_ == Screen::Count || screen_ == Screen::Play; }
  uint32_t roundsPlayed() const { return rounds_; }
  int you() const { return you_; }
  bool together() const { return together_; }
  const party::Party& party() const { return party_; }
  bool wantsAgain() const { return again_; }
  paint::View view() const;                // what render() draws
  // The Lab (lab.cpp): its knobs, the board's choice every solo round uses, and the values this round runs at.
  const lab::Knobs& knobs() const { return knobs_; }
  const Tune& boardTune() const { return board_; }
  const Tune& tune() const;
  bool inLab() const { return labOn_; }
  const Watch& holes() const { return watch_; }

 private:
  Screen screen_ = Screen::Title;
  Round round_{};
  controls::Stick stick_;
  uint8_t score_[MAX_PLAYERS] = {};
  uint32_t seed_ = 1, roundNo_ = 0, rounds_ = 0, matchMs_ = 0;
  uint32_t rawMs_ = 0, ms_ = 0, pageMs_ = 0, stepMs_ = 0, taps_ = 0;
  uint32_t lookMs_ = 0;   // the lobby's look starts here: when it opened, or the radio came up
  bool skip_ = false;                      // out, and tapped to see the round end sooner
  uint32_t noHopMs_ = 0, exitTapMs_ = 0;   // a tap with the hop used, a tap on the home sign: their hints
  float steer_ = 0;
  steer::Tip tip_ = {0, 0};   // TILT SPEED and ROLL: this frame's tip
  controls::Roll roll_ = {0, 0};
  bool home_ = false, demo_ = false;
  // The how-to card (os/howto.h): while the kid is being taught (AppEnter::teach; demo mode) the game opens straight
  // into a solo match whose first round starts from the card instead of the count; the title waits for after.
  howto::Card card_;
  Teach* teach_ = nullptr;
  bool cardNext_ = false;                  // the next round opens on the card
  Input in_{};
  ui::FreshGate gate_;
  ui::Hold hold_;
  int you_ = 0;                            // this board's seat: 0 solo, its party slot together

  // The Lab (lab.cpp). RAM only: the board's choice lasts until RESET or a restart.
  bool labOn_ = false;                     // Count and Play are the Lab's practice
  lab::Knobs knobs_;                       // what the Lab tries
  Tune board_;                             // USE THESE: every solo round on this board
  uint8_t labPage_ = 0;
  int8_t held_ = -1;                       // a knob's button held down: it repeats from repeatMs_
  uint32_t repeatMs_ = 0, noteMs_ = 0, outMs_ = 0;   // noteMs_: USE THESE's card; outMs_: a practice crash
  bool knobsArmed_ = false;                // KNOBS' press began in play, not in the count before it
  ui::Hold labHold_;                       // KNOBS in practice, RESET on the page: each takes a hold
  uint32_t labTapMs_ = 0;                  // a tap on one of them: it says HOLD
  // This round, for telemetry's tangle_round and the trace.
  struct Log { uint32_t frames, ms, full, flips; int8_t sign; bool on; };
  Log log_{};
  Watch watch_{};
  char marks_[128] = {};                   // this frame's trace events

  // Together (game_together.cpp). radio_ is lan::radio() at enter (nullptr in demo mode or with no radio).
  lan::Radio* radio_ = nullptr;
  bool on_ = false;                        // the radio started (the lobby was opened)
  bool together_ = false;                  // locked: a match together
  bool scored_ = false;                    // score_ holds this round's points (the host's word, or this board's)
  bool again_ = false;                     // AGAIN tapped on the Win page: the host's starts the next match
  uint8_t goneSeen_ = 0;                   // the members already said to have left (a bit a slot)
  uint32_t gaveWay_ = 0;                   // party_.gaveWay() as last seen
  bool apart_ = false;                     // back after a split, the host's bot plays this board's seat this round
  bool waiting_ = false;                   // back after a split mid-round: waits on the round card for the next
  bool rejoin_ = false;                    // gave way after a split: the host's next word is the match's
  int8_t leftSeat_ = -1;                   // the last one gone, said for LEFT_MS from leftMs_
  uint32_t leftMs_ = 0;
  uint8_t stage_[party::MAX] = {};         // each member's stage, as it last said
  party::Party party_;
  together::Wire wire_{};
  uint16_t roundId_ = 0;
  uint8_t bots_ = 0;                       // the seats the host runs this round
  uint32_t roundSeed_ = 0, boards_ = 0;
  int8_t author_[MAX_PLAYERS] = {};        // the party slot that moves each seat this round
  uint16_t got_[MAX_PLAYERS] = {};         // the newest point of each puppet placed
  uint32_t heardMs_[MAX_PLAYERS] = {};     // when each puppet's board last spoke of it
  uint32_t gen_[party::MAX] = {};
  uint16_t seq_[party::MAX] = {};
  bool heard_[party::MAX] = {};

  const ui::Box& playBox() const { return paint::playBox(true); }   // the title's PLAY, raised for LAB beside it
  void go(Screen s);
  void startMatch();
  void newRound();
  void freshRound();
  void addPoints();
  void win();
  bool leaving();
  bool teaching() const { return !teach_ || teach_->due(); }   // the shell's due() holds every open in demo mode
  void updateCard();
  void updateTitle(uint32_t dt);
  void updateCount();
  void updatePlay(uint32_t dt);
  void updateOver();
  void updateWin();
  void endRound();
  void playFrame(uint32_t dt);
  void steps(uint32_t ms);
  void drive(Player& p, float* steer);
  void touches(bool touch);
  float touchSteer() const;
  void hop();
  int botsIn() const;

  void openLab();
  void updateLab();
  void labRound(bool count);
  void knobPress();
  bool labPlayTick();
  bool labHeld(const ui::Box& b, bool armed = true);
  void mark(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  void beginLog();
  void logFrame(uint32_t dt);
  void finishLog();
  void traceFrame(uint32_t dt);
  void labView(paint::View& v) const;
  int leader() const;

  void openLobby();
  void updateLobby();
  void togetherTick();
  void joinParty();
  void endTogether();
  void hostRound();
  void beginRound(uint32_t seed);
  void fillWire();
  void packTrack(together::Track& t, int seat) const;
  void hear();
  void followHost(const together::Wire& w);
  void takeParty(const together::Wire& w);
  void lost(int member);
  bool named(int seat, int left) const;
  void takeTracks(int from, const together::Wire& w);
  void feed(int seat, const together::Track& t, bool moving);
  void quiet();
  together::Stage stageNow() const;
  void lobbyView(paint::View& v) const;
  void partyView(paint::View& v) const;
};
}  // namespace tangle
