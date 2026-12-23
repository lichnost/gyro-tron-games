// Tilt FC's look, drawn in code on the RGB565 surface: a sunny street court seen from above, blue-grey asphalt with
// chalk lines inside a concrete curb, warm sandstone paving round it, goals with a diamond net in the
// colour of the team that scores there, teal (the kid's team) against coral, and a low sun in the upper left throwing
// long shadows to the lower right. Its own flat colors (render.cpp) and Rubik Mono One (generated/fonts.h), shared with no other game.
//
// Everything goes through the runtime's clipped span writer (os/canvas.h, which also sets font::clip for the few
// words), so any rectangle can be repainted alone: the court is computed row by row from the geometry in match.h, no cached image. That is what lets
// game.cpp repaint only what moved in each of the panel's two buffers. Panel px, absolute (the court's middle is
// 240,240; match.h's positions are relative to it).
#pragma once
#include <stdint.h>
#include "canvas.h"
#include "gfx565.h"
#include "howto.h"
#include "match.h"

namespace fc::paint {
// The clipped painter is the runtime's (os/canvas.h): every draw below, text included, touches only canvas::clip's box.
using canvas::Box; using canvas::FULL; using canvas::NONE; using canvas::unite; using canvas::clip;

constexpr int CX = gfx565::CX, CY = gfx565::CY;
constexpr int COURT_Y = CY + 30;   // the court's middle on the panel: low enough that the home sign clears the top net
// What a player covers, his long shadow and the marker over his head included; a ball, its shadow included.
inline Box playerBox(int x, int y) { return {x - 27, y - 32, x + 32, y + 36}; }
inline Box ballBox(int x, int y) { return {x - BALL_R - 1, y - BALL_R - 1, x + BALL_R + 5, y + BALL_R + 6}; }
inline Box aimBox(int x, int y) { return {x - 10, y - 10, x + 11, y + 11}; }

// Every string the game draws: the shirt numbers (the kid's favourite is 10), GOAL!, and single digits (scores, the
// countdown). host/test_tiltfc.cpp holds them to the font's GLYPHS: a glyph outside it would draw nothing.
inline constexpr const char* NUMBERS[PLAYERS] = {"10", "9", "1", "4", "8", "1"};
inline constexpr const char* GOAL_WORD = "GOAL!";
inline constexpr const char* OOPS_WORD = "OOPS!";      // the Goal page after the kid's side put it in their own goal...
inline constexpr const char* OTHER_WAY = "OTHER WAY";  // ...under it, and a chalk arrow up the court
inline constexpr const char* THEY_WORD = "THEY";       // coral's goal by its own play, on coral's plate, no cheer...
inline constexpr const char* SCORED_WORD = "SCORED";   // ...under it
inline constexpr const char* TAP_TO_KICK = "TAP TO KICK";   // Full time after a lost teaching round
enum Kit : uint8_t { KIT_TEAL, KIT_TEAL_KEEPER, KIT_CORAL, KIT_CORAL_KEEPER };
struct Look { Kit kit; uint8_t hair; const char* number; bool keeper, target; };
void court();                                    // pavement, curb, asphalt, chalk and both goals: the whole clip box
void playerShadow(int x, int y);                 // a long shadow from the feet toward the lower right
void ballShadow(int x, int y);
void ring(int x, int y);                         // the sun-yellow ring round the kid's player, on the ground
void player(int x, int y, Vec face, const Look& l);
void ball(int x, int y);
void aimSpot(int x, int y);                      // where a shot will cross the goal line: a sun-yellow arrowhead
// The right-hand scoreboard: coral's goals above (their end), teal's below, the match clock between. `hide`, a team
// (0 teal, 1 coral, -1 none), leaves its digit off the tile: the Goal page blinks the digit that just changed.
void scoreboard(int teal, int coral, int hide = -1);
constexpr int CLOCK_STEPS = 24;
void clock(int steps);                           // the match played, 0..CLOCK_STEPS: a chalk dial filling with asphalt
void card(const howto::Card& c, const howto::Lines& lines);   // Calibrate: the how-to card over the court
constexpr howto::Lines LINES = {"Tip to run.", "Tap anywhere: kick.", howto::TRAY};   // the how-to card
constexpr Box CARD_RING = howto::RING_BOX;
// A sun-yellow diamond road sign with a go arrow; not ready yet, the same sign unlit (bare concrete, no sun).
void goSign(int x, int y, bool pressed, bool ready);
// Big words (GOAL!, the countdown) on a street-name plate over the court, centered, line top y: readable over any
// player. A closing "!" is set up close. `plate`: the leave sign's dark blue with sun-yellow words, the kid's teal for
// the kid's goal, or coral's colour for theirs, set small and calm (no big word: it is not a cheer).
enum Plate : uint8_t { PLATE_SIGN, PLATE_TEAL, PLATE_CORAL };
void banner(const char* s, int y, const char* sub = nullptr, Plate plate = PLATE_SIGN);
void upArrow(int x, int tip);                    // a chalk arrow up the court (to coral's goal), its tip at (x, tip)
void chevrons(int step, bool coralsBall);        // Kickoff: teal chevrons up the court (to coral's goal), `step` (0..2) places on (coral's ball: that many more)
void result(int teal, int coral, bool won);      // the Full time page: two big score tiles, a cup for a win
void hint(const char* s);                        // Full time: one line between the tiles and the go sign
constexpr int BOARD_X = 428, TILE = 46, CLOCK_R = 17;         // the scoreboard's column and sizes
inline Box clockBox() { return {BOARD_X - CLOCK_R - 1, CY - CLOCK_R - 1, BOARD_X + CLOCK_R + 2, CY + CLOCK_R + 2}; }
}  // namespace fc::paint
