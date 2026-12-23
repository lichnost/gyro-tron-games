// Rally's look: a pseudo-3D chase view drawn straight into the 480x480 RGB565 target every frame, and the menu pages.
// Hit boxes are logical 160x160 pixels; every corner of every box sits inside the round glass (host/test_racing.cpp).
// Every page carries the one home sign at 12 o'clock (ui::sign565): a house to the launcher on the cards, the results
// and the pause page (held during a race: pause), an arrow back one page everywhere else. Nothing else sits under it.
#pragma once
#include "garage.h"
#include "howto.h"
#include "gfx.h"
#include "pic.h"
#include "race.h"
#include "ui.h"

namespace racing::paint {
enum class Page : uint8_t { Tracks, Calibrate, Race, Pause, Confirm, Results, Board, Garage, Shop, Buy };
// The home sign's hit circle (ui::SIGN_*) as a box: nothing else under it.
constexpr ui::Box SIGN{ui::SIGN_CX - ui::SIGN_HIT_R, 0, 2 * ui::SIGN_HIT_R, ui::SIGN_CY + ui::SIGN_HIT_R};
constexpr uint8_t BOTH_BUTTONS = 1u << BOOST | 1u << ROCKET;   // Rocket and Boost both showing (bit per Item)
constexpr ui::Box CARD[TRACKS] = {{27, 54, 52, 34}, {81, 54, 52, 34}, {27, 90, 52, 34}, {81, 90, 52, 34}};
constexpr ui::Box TIMES{48, 126, 30, 24};                         // Tracks: every kid's best times, no race needed
constexpr ui::Box CAR_BTN{82, 126, 30, 24};                       // Tracks: the garage
constexpr ui::Box TOGETHER{48, 30, 64, 22};  // Tracks, under the sign: Race! with a kid on another Porthole's cards (only then)
constexpr ui::Box PREV_TRACK{26, 24, 24, 24}, NEXT_TRACK{110, 24, 24, 24};   // Times
constexpr ui::Box TUNED_CHIP{48, 50, 30, 22}, STOCK_CHIP{82, 50, 30, 22};   // Times: which board
// The garage. Confirm's Buy sits clear of every button of the item page, so a double tap never passes both.
constexpr ui::Box MODE_CHIP{5, 63, 31, 29};   // Garage: tap to cycle the rivals' setting (Auto, Easy, Normal, Hard)
constexpr ui::Box STOCK_SW{126, 62, 28, 30}, LOOKS_BTN{28, 96, 50, 24}, POWER_BTN{82, 96, 50, 24};
constexpr ui::Box GROUP_CHIP{46, 31, 68, 22}, PREV_ITEM{6, 60, 24, 30}, NEXT_ITEM{130, 60, 24, 30};
constexpr ui::Box MAIN{46, 118, 68, 24}, SPLIT_UNDO{34, 118, 44, 24}, SPLIT_MAIN{82, 118, 44, 24};
constexpr ui::Box BUY_YES{34, 84, 44, 24}, BUY_NO{82, 84, 44, 24};
constexpr uint32_t HINT_MS = 2000, BANNER_MS = 2500;   // the not-enough-stars hint; the new-rank banner on Results
constexpr uint8_t NO_POWER = 255;                      // a Stock board row: no Power badge
constexpr const char* MODE_NAME[] = {"Auto", "Easy", "Normal", "Hard"};   // by Mode (save.h)
constexpr uint16_t RING_FULL = 1000;                              // the ring page's ring, permille
constexpr ui::Box LAP{26, 28, 32, 24};                            // shown only: the sign held pauses
constexpr ui::Box PLACE{100, 30, 34, 18};                         // shown only, never tapped
constexpr ui::Box ROCKET_BTN{5, 66, 26, 28}, BOOST_BTN{129, 66, 26, 28};
// A button's box in physical px, as the shared callout (os/howto.h) takes it.
inline canvas::Box physical(const ui::Box& b) { return {b.x * 3, b.y * 3, (b.x + b.w) * 3, (b.y + b.h) * 3}; }   // 9 and 3 o'clock, at the rim, off the road view
constexpr ui::Box RESUME{40, 44, 80, 24}, TRACKS_BTN{54, 78, 52, 24};   // Pause (home: the sign)
constexpr ui::Box YES{30, 84, 48, 24}, NO{82, 84, 48, 24};
constexpr ui::Box REPLAY{26, 100, 52, 24}, RESULT_TRACKS{82, 100, 52, 24};
constexpr ui::Box AGAIN_BIG{30, 100, 100, 28}, FIRST_TRACKS{56, 130, 48, 24};   // Results after a kid's first race
enum class Leave : uint8_t { Tracks, Home };

struct Row { const char* name; uint32_t raceMs, lapMs; bool me; uint8_t power; };   // a leaderboard line, power: P<n>
// The garage as its pages show it (garage.h).
struct Shop {
  const Save* save = nullptr;
  uint32_t stars = 0;                     // the kid's balance
  garage::Item item;                      // the item page's
  const garage::Visit* visit = nullptr;   // this visit's purchases (Undo)
  bool hint = false;                      // "Stars come from..." after a tap on a price the kid can't pay yet
  bool dot = false;                       // something new to buy: the gold dot on the Car button
};
// A race together (together.h), as the pages show it. Faces: the profiles' avatars, 20x20.
constexpr int MATES = 3;   // the other kids of a party of four, at most
struct Mate {              // another kid: near on the cards, or in this party
  const pic::Pic* face = nullptr;
  const char* name = "";
  bool in = false;         // the cards: tapped Race!; the ring page: in this race
  bool ready = false;      // the ring page: their grip is set
  bool onRoad = false, finished = false, gone = false;
  float dist = 0, x = 0;
  uint8_t place = 0;       // 1..5 among the kids and the rivals; 0 when they went before finishing
  uint32_t finishMs = 0;
};
struct Duo {
  bool on = false;              // in a party (grip, race, results)
  bool radio = false;           // this build has a network (no Race! without one)
  bool host = false, waiting = false;   // waiting: this kid's grip is set, someone else's is not
  const pic::Pic* face = nullptr;       // this kid's
  Mate mate[MATES];             // in a party: the others in join order; on the cards: the boards near, nearest first
  int mates = 0;
  bool gone = false, holdOff = false;   // gone: a kid left this race
  bool soloEnd = false;         // everyone else went before finishing: a place among the rivals, no stars
  uint32_t lineMs = 0;          // this kid's finish on the race clock (the time Results shows)
  struct Rival { uint8_t place = 0, paint = 0; uint32_t ms = 0; };
  Rival rival[CARS - 1];        // Results: the rivals home ahead of every kid, so the list starts at 1st
  int rivals = 0;
  bool alone = false;           // everyone else has gone: Again is a race alone
  float wind = 0;               // the tailwind's help, 0..1
  uint8_t place = 0;            // 1..5 among the kids and the rivals
  uint8_t races = 0, stars = 0; // races together today, stars this finish earned
  const char* paused = nullptr; // a kid who paused everyone
  uint8_t pauseIn = 0;          // seconds until the race goes on without them
  const char* again = nullptr;  // a kid already back on the ring page after a race
  // The track cards: Race! with the faces near; once this kid tapped, "In! Go in N".
  bool ready = false;           // this kid tapped Race!
  uint8_t readyIn = 0;          // the ring page: seconds until a kid not ready is left out, 0 none
  uint8_t goIn = 0;             // seconds until the party locks, 0 while nobody else is in
  bool isNew = false;           // Race! is news to this kid (Kid news): the red dot
};
struct View {
  Page page = Page::Tracks;
  const Race* race = nullptr;
  int track = 0;
  uint32_t ms = 0;            // the page clock, for animation only
  float steer = 0;            // smoothed wheel, -1..1
  const howto::Card* card = nullptr;   // the ring page (os/howto.h)
  uint16_t ring = 0;          // its ring, permille (together: full is this kid ready)
  uint16_t hold = 0;          // the sign held during a race, permille: full pauses
  bool signDown = false;      // a press on the sign
  uint32_t resumeMs = 0;      // the "ready" cue before a paused race moves again
  bool gripUpright = false, gripHeld = false, gripLost = false;
  Leave leave = Leave::Tracks;
  uint8_t buttons = BOTH_BUTTONS;        // which of Rocket and Boost show (bit per item): a first race shows each at its first charge
  uint8_t coach = 0;          // ... and which show their callout (os/howto.h)
  const howto::Callout* callout = nullptr;   // Boost's and Rocket's, by item
  bool firstResults = false;  // Results of a kid's first race: a big Race again and Tracks
  const Row* board = nullptr;   // this track's best times across every profile, fastest first
  int boardRows = 0;
  uint8_t newBest = 0;          // BEST_RACE / BEST_LAP: what this finish improved on the kid's own record here
  uint32_t prevBestMs = 0;      // the kid's best race here before this finish, for "+1.9" when slower
  uint8_t mode = 0;             // the kid's difficulty setting (save.h Mode), on the track cards
  const char* notice = nullptr; // a passing line: the other kid went home, the race is off
  Duo duo;
  bool boardStock = false;      // the board shown is the Stock one (Times, Results, the time to beat)
  uint8_t paint = 0, stripe = 0;   // the kid's car (garage.h); stock in a race together
  uint8_t earned = 0;           // stars this finish paid
  int8_t rankUp = -1;           // a rank just reached, for its banner on Results
  Shop shop;
};
void draw(const View& v);
const gfx::Sprite& icon();
// What is drawn, for the host tests to hold the race to: a car's picture covers its dist up to carReach() m ahead and
// carHalf() road half-widths either side; an obstacle's, obstacleHalf() either side of its x.
float carReach();
float carHalf();
float obstacleHalf(int track, const Feature& o);
float pxPerHalfWidth();   // screen px in a road half-width at the car's depth
}  // namespace racing::paint
