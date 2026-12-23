// Tangle's look, Phosphor: neon vector lines on black, drawn in code at native 480x480. Every line is a core and two
// flat glow bands of its own colour, and where lines cross the brighter band wins, so the glass only ever shows the
// look's own flat shades (no runtime blending). Text is a stroke font drawn the same way. The trails are stamped into
// a layer that holds the arena; each frame copies only what moved from it into the panel buffer (canvas::Frames).
#pragma once
#include <stdint.h>
#include "canvas.h"
#include "howto.h"
#include "rules.h"
#include "ui.h"

namespace tangle::paint {
// Logical px (the 160 grid the touch and the UI audit use). Every corner sits inside the glass.
// The way out is the shell's sign at 12 o'clock (ui::sign565): home (a tap off the race, a hold during it), or back to
// the title from the lobby and the Lab's knobs.
constexpr ui::Box MAIN{46, 104, 68, 26};   // Play / Again
// The title: PLAY a little higher, and under it TOGETHER (with a radio) and LAB, all inside the glass.
constexpr ui::Box PLAY_UP{46, 96, 68, 24}, TOGETHER{36, 122, 60, 24};
constexpr ui::Box LAB{100, 122, 24, 24};
constexpr const ui::Box& playBox(bool up) { return up ? PLAY_UP : MAIN; }
// The Lab's knob page: three rows of a knob's minus and plus round its name and value, page arrows at the sides, then
// PLAY and USE THESE, then RESET (a hold). The practice's way back to the knobs (a hold), at the bottom.
constexpr ui::Box LAB_PREV{3, 61, 24, 26}, LAB_NEXT{133, 61, 24, 26};
constexpr ui::Box LAB_PLAY{20, 109, 58, 22}, LAB_USE{82, 109, 58, 22}, LAB_RESET{68, 133, 24, 22};
constexpr ui::Box LAB_KNOBS{64, 132, 32, 22};
constexpr ui::Box labStep(int b) { return {b % 2 ? 104 : 30, 36 + b / 2 * 24, 26, 22}; }   // row b/2's minus (even), plus (odd)
constexpr int LAB_BOXES = 11;   // labStep 0..5, then the arrows, PLAY, USE THESE, RESET
constexpr ui::Box labBox(int b) {
  return b < 6 ? labStep(b) : b == 6 ? LAB_PREV : b == 7 ? LAB_NEXT : b == 8 ? LAB_PLAY : b == 9 ? LAB_USE : LAB_RESET;
}
constexpr int LOBBY_ROWS = 3;              // the other boards a lobby lists (a party is four)

enum class Page : uint8_t { Title, Count, Play, Over, Win, Lobby, Lab, Card };   // Card: the how-to card
// The how-to card's lines (os/howto.h): held like a wheel, or (the Lab's TOUCH, USE THESE) a finger.
constexpr howto::Lines LINES = {"Turn to turn.", "Tap to hop.", howto::WHEEL};
constexpr howto::Lines TOUCH_LINES = {"Drag to steer.", "", howto::TAP};
struct View {
  Page page = Page::Title;
  const Round* round = nullptr;
  uint32_t roundNo = 0;        // changes with every new round: the arena starts over
  const uint8_t* score = nullptr;
  int you = 0;                 // the player on this board, -1 on the title's bots
  uint32_t ms = 0;             // the game's clock, for pulses
  uint32_t countLeftMs = 0;    // Count: until the round starts
  uint32_t pageMs = 0;         // how long this page has shown
  float holding = 0;           // Count: the hold-still ring, 0..1
  float exitHold = 0;          // Play: the home sign's hold, 0..1
  bool signDown = false;       // the sign at 12 o'clock pressed
  const howto::Card* card = nullptr;   // Card
  bool fast = false;           // you are out (the bots finish quick, the hint reads bright)
  bool firstRound = false;     // the controls' hint
  bool hopLeft = false;        // your hop is not used yet
  bool noHop = false;          // a tap just now found it used
  bool holdHome = false;       // a tap on the home sign just now: it needs a hold
  int matchWinner = -1;        // Win
  bool pressedMain = false;
  bool radio = false;          // a radio to play together: the title's TOGETHER
  bool together = false;       // a match together: time is shared, no skip
  bool pressedTogether = false;
  bool labBtn = false;         // Title: LAB
  bool pressedLab = false;     // LAB on the title, KNOBS in practice
  bool lab = false;            // Count, Play: the Lab's practice (its walls, the holes counter, KNOBS)
  bool touch = false;          // steered by a finger: the words say so, and the middle band's edges show
  float labHold = 0;           // KNOBS in practice, RESET on the page: the hold, 0..1
  bool holdLab = false;        // a tap on one of them just now: it says HOLD
  int tried = 0, passed = 0;   // practice: holes passed of tried
  struct Knobs {               // the Lab's knob page
    int page = 0;
    const char* label[3] = {};
    char value[3][16] = {};
    bool inUse = false;        // these are the board's now (USE THESE)
    bool note = false;         // USE THESE's card
    int pressed = -1;          // labBox under the finger
  } knobs;
  // Together: each seat's player's profile name (nullptr: a bot, or solo; label() falls back to the colour word), a
  // board just gone (its notice), one wanting AGAIN, and the host this board's AGAIN waits for. -1: none.
  const char* name[MAX_PLAYERS] = {};
  int leftSeat = -1, againSeat = -1, waitSeat = -1;
  bool apart = false;          // back after a split: the host's bot plays this seat this round
  bool waiting = false;        // back after a split mid-round: the round card waits for the party's next
  struct Lobby {               // the lobby page
    int n = 0;
    const char* name[LOBBY_ROWS] = {};
    bool in[LOBBY_ROWS] = {};
    uint8_t goIn = 0;          // the gather's seconds left, 0 none
    bool ready = false;   // ready: the radio listens
  } lobby;
};
void draw(const View& v);
// What a seat is called: its player's name when the stroke font draws every letter of it (capitals), else its colour.
const char* label(const char* name, int seat);
void forget();                 // both panel buffers are unknown (enter, another screen drew over them)
void release();                // the layer goes back (leave)
const gfx::Sprite& icon();
}  // namespace tangle::paint
