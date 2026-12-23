// Rally: a short, silent arcade race. A kid's first race (and every demo entry) opens on the ring page; later entries
// start at the track cards.
#pragma once
#include "app.h"
#include "controls.h"
#include "garage.h"
#include "howto.h"
#include "purse.h"
#include "race.h"
#include "render.h"
#include "save.h"
#include "telemetry.h"
#include "together.h"
#include "ui.h"

namespace racing {
constexpr uint32_t RESUME_MS = 1000;   // the Ready beat before a paused race moves again
constexpr uint32_t LISTEN_MS = 1000;   // a first race's entry listens this long for a friend's cards near
static_assert(howto::Card::RING_MS >= LISTEN_MS, "the ring never fills while the first race still listens");
class Game final : public App {
 public:
  const char* name() const override { return "Rally"; }
  const gfx::Sprite& icon() const override { return paint::icon(); }
  const char* store() const override { return "racing"; }
  void enter(const AppEnter& e) override;
  void update(uint32_t nowSec, uint32_t ms, const Input& in) override;
  void render() override;
  Surface surface() const override { return SURFACE_RGB565; }
  Tint tint() const override { return daylight_ ? TINT_DAY : clockTint(now_); }
  bool asleep() const override { return false; }
  bool soundOn(uint32_t) override { return false; }
  bool takeSave(const void** data, size_t* len, bool allowed) override;
  bool saveUrgent() const override { return urgent_; }
  bool wantsHome() override { const bool w = home_; home_ = false; return w; }
  void leave() override;
  const char* screenName() const override;
  void debugPrint() override;
  void debugCmd(const char* cmd) override;
  const Race& race() const { return race_; }
  float steering() const { return steer_; }
  using Screen = paint::Page;   // one page per screen
  Screen screen() const { return screen_; }
  paint::Duo duo() { paint::Duo d; duoView(d); return d; }   // the race together as the pages show it
  uint8_t raceId() const { return raceId_; }   // the race together this board ran (its host's slot in the low bits)
  const howto::Card& card() const { return card_; }   // the ring page
  uint8_t buttonsShown() const { return shown_; }   // Rocket and Boost showing, a bit per item
  bool coaching(int item) const { return coach_ & 1u << item; }   // the shared callout on that button (os/howto.h)

 private:
  Screen screen_ = Screen::Tracks;
  Race race_{};
  Input in_{};
  howto::Card card_;                     // the ring page: the how-to card (os/howto.h), its neutral the race's grip
  Teach* teach_ = nullptr;
  tilt::Grav neutral_ = {0, 1000, 0};    // the race's straight ahead
  ui::FreshGate gate_;
  ui::Hold hold_;                        // the home sign held during a race: pause
  paint::Leave leave_ = paint::Leave::Tracks;
  uint32_t now_ = 0, rawMs_ = 0, ms_ = 0, clockMs_ = 0, stepMs_ = 0, resumeMs_ = 0, badGripMs_ = 0, finishMs_ = 0, seed_ = 1, runs_ = 0;
  int track_ = 0;
  float steer_ = 0;
  bool first_ = false;     // the game teaches itself (AppEnter::teach): ring page first, its two lines, Race again
  bool demo_ = false;      // demo mode: every race a stranger's first
  bool wasFirst_ = false;  // Results of that first race: Race again and Tracks
  uint8_t shown_ = paint::BOTH_BUTTONS;      // Rocket and Boost buttons showing (bit per item); a first race shows each at its first charge
  howto::Callout callout_[2];   // Boost's and Rocket's "Tap to ..." while taught: once a visit, at its first use
  uint8_t coach_ = 0;           // which of them shows this frame (bit per item)
  bool home_ = false, daylight_ = false, gripLost_ = false;
  bool boost_ = false, rocket_ = false;   // fresh presses waiting for the next simulation step
  // The leaderboard: every profile's best times (their saves, read on entry), this kid's own among them.
  struct Kid { char name[12]; Best best[TRACKS]; uint16_t stock[TRACKS], power; bool me; };   // as in Save
  Kid kids_[MAX_PROFILES] = {};
  int nKids_ = 0, me_ = -1;
  Save save_{};
  bool dirty_ = false, recorded_ = false, urgent_ = false;   // urgent_: a setting change, checkpointed at once
  uint8_t newBest_ = 0;            // BEST_RACE / BEST_LAP bits from this finish
  uint32_t prevBestMs_ = 0;        // the kid's best race here before this finish (0: first time)
  // The garage (garage.h): the page's item, this visit's purchases for Undo, the not-enough-stars hint's timer.
  garage::Item item_{};
  garage::Visit visit_{};
  uint32_t hintMs_ = 0, resultsMs_ = 0;
  int8_t rankUp_ = -1;             // the rank this finish reached, for the Results banner (-1: none)
  bool boardStock_ = false;        // Times: the Stock board (parts off) rather than Tuned (every time)
  purse::Day pay_;                 // today's paid finishes (purse.h)

  tilt::Grav gravity() const { return {in_.gx, in_.gy, in_.gz}; }
  void go(Screen s);
  void startRace();
  uint32_t tickClock(uint32_t ms);
  void updateTracks();
  void updateCalibrate();
  bool neverFinished() const;
  bool listening() const;   // a first race's entry: the cards say this kid is here a moment, in case a friend's are near
  void calloutStep();
  bool onCallout(int item) const;
  void updateRace(uint32_t dt);
  bool signHeld();
  void updatePause();
  void updateConfirm();
  void updateResults();
  void updateBoard();
  void updateGarage();
  void updateShop();
  void updateBuy();
  void shopStep(int by);
  void dirtyNow() { dirty_ = urgent_ = true; }   // a purchase or a switch: checkpointed at once, with the stars
  bool raceStock() const { return garage::racePower(save_) == 0; }   // the class the next race counts in
  void countFinish();
  bool gripOk(uint32_t dt);
  void simulate(uint32_t dt);
  void debugFixture(const char* cmd);
  void loadKids(const AppEnter& e);
  void recordFinish();
  void seedLevels();
  int raceLevel() const;   // the level this kid's next race on this track runs at
  int board(paint::Row out[MAX_PROFILES], bool stock) const;
  int levelOn(int track) const;   // the level this kid's next race on `track` runs at
  void fresh();                   // a new run's timers and flags, then the race page

  // Together: a race with up to three kids on Portholes near this one (together.h, os/party.h). game_together.cpp.
  party::Party party_;
  together::Wire wire_{};   // what this board says
  struct Mate {             // another member, by party slot: its last word (kept after it goes)
    together::Wire w{};
    uint32_t gen = 0, frames = 0;   // frames: heard this race (the loss rate)
    uint32_t pausedMs = 0;          // when its pause began, 0 none
    uint32_t heardMs = 0;           // its last frame here, 0 none
    bool apart = false;             // its newest frame came after DROP_MS unheard: a split healed
    bool heard = false, said = false;   // said: its drop was told
    float shown = 0;                    // its car on this screen: carried forward and blended, never a jump
    bool showing = false;               // ... since it came on the road
  };
  Mate mates_[party::MAX];
  bool duo_ = false, host_ = false, gripDone_ = false, raced_ = false, gone_ = false;
  bool finishedWith_ = false;       // a mate was still in this race when this kid finished: it was a race, won or not
  bool told_ = true;        // together_party sent for this party (or none to send)
  uint8_t avatar_ = 0;      // this kid's
  uint8_t raceId_ = 0, racers_ = 0, pausesLeft_ = 0, starsGot_ = 0;
  uint8_t applied_[party::MAX][CARS] = {};   // each member's rocket hits taken so far (the host's)
  // The finishes every board ranks from (together.h Wire::line): the kids' by slot, the rivals' as the host sends them;
  // 0 not yet. goMs_: this board's GO, on clockMs_ (the race clock's zero).
  uint32_t line_[party::MAX] = {}, rivalLine_[CARS] = {}, goMs_ = 0;
  uint8_t drops_ = 0, hostMoved_ = 0;        // this race, for telemetry
  uint32_t hostAddr_ = 0, readyMs_ = 0, dueMs_ = 0, noticeMs_ = 0, joinMs_ = 0, slotMs_ = 0, sendSlots_ = 0;
  uint32_t* wallet_ = nullptr;
  skills::Book* book_ = nullptr;   // the engine that caps play stars a day (purse.h)
  char notice_[40] = {};
  const char* pausedBy_ = nullptr;
  uint32_t pausedEnd_ = 0;   // when the others race on without pausedBy_
  const gfx::Sprite* avatars_ = nullptr;
  NewSpots* news_ = nullptr;   // the red dot on Race! (Kid news)
  int nAvatars_ = 0;
  uint8_t facePx_[party::MAX + 1][20 * 20] = {};   // the kids' avatars (indices): by party slot, or the boards near
  pic::Pic faces_[party::MAX + 1] = {};
  int16_t faceOf_[party::MAX + 1] = {};   // the avatar + 1 each slot holds, 0 none
  void togetherTick(uint32_t dt);
  void air();   // the radio off through a solo race (battery)
  lan::Radio* radio_ = nullptr;   // lan::radio() at enter
  bool airOn_ = false;
  void fillWire();
  together::Stage stageNow() const;
  void hear();
  void onMate(int i);
  void takeHits(int i);
  void mateGone(int i);
  void hostMoved();
  void followRivals(const together::Wire& w);
  void rivalsAhead(paint::Duo& d) const;
  void partyEvent(const char* outcome);
  void leftOut(const char* outcome, const char* why);
  void endTogether();
  void say(const char* fmt, const char* name);
  bool tracksTogether();
  void joinParty();
  void awaitStart();
  void followHost(int host, int me);
  bool missedRace(int me) const;
  void gripTogether();
  void driveRivals(uint32_t dt);
  uint8_t readyNow(uint8_t* here) const;
  uint8_t readyIn() const;
  void startAs(int me);
  int gridSlot(int me) const;
  void mateView(int i, paint::Mate& m, paint::Duo& d);
  void startJointRace();
  void finishLine(uint32_t dt);
  void jointFinish();
  void payTogether();
  bool overdue(bool due);
  bool peerHold();                // another kid paused: this race waits, then a Ready beat
  bool holdsAll(int i) const;     // member i's pause holds everyone (for HOLD_ALL_MS)
  bool inRace(int i) const;       // member i is in this race, wherever this kid is
  bool racing(int i) const;       // member i is in this race and its frames are about it
  bool onRoad(int i) const;       // ... and its car is still on the road (not home, not gone)
  bool counted(int i) const;      // member i has a place in this race (still there, or home before it went)
  float liveDist(int i) const;
  float mateDist(int i) const;
  float windTop() const;
  uint8_t placeOf(int who) const; // who: a member slot, or MAX + a rival's car; 1..5 among the kids and the rivals
  uint32_t lineNow(int car) const;   // a car that just finished, on this board's race clock
  void timeLines();               // this kid's finish and (the host's) the rivals', on the race clock
  void showMates(uint32_t dt);    // friends' cars on this screen follow their frames smoothly
  static bool stale(Mate& t, const party::Member& m);   // a frame heard after a newer one
  const pic::Pic* face(int slot, int avatar);
  void duoView(paint::Duo& d);
  void nearView(paint::Duo& d);
  void raceView(paint::Duo& d);
  void raceTelemetry(telemetry::Prop* p) const;   // 4 props
};
}  // namespace racing
