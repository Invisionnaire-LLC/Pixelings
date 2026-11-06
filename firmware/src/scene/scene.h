// Clawd's corner of the desk: what the scene knows and the numbers it is
// drawn with, ported from the powerline-band mod's clawd.ts.
//
// Coordinates are clawd.ts's: CSS pixels from the ground line at x = 0, up
// negative. The board scales them by 3.
#pragma once

#include <stdint.h>

#include "canvas.h"
#include "color.h"

enum class Mode { Idle, Working, Waiting, Compacting };

// What a waiting session waits on: a permission prompt, a question for you,
// or nothing in particular (your move).
enum class Ask : uint8_t { None, Permission, Question };

struct SceneState {
  Mode mode = Mode::Idle;
  // The mode before it; Clawd hops over from where that one had him.
  Mode from = Mode::Idle;
  // When this mode began and when the desk first dropped in (0 before the
  // first turn), on the board's clock.
  uint32_t since = 0;
  uint32_t deskSince = 0;
  // The mod's own `since` and `deskSince`, which seed the random picks.
  uint32_t seedSince = 0;
  uint32_t seedDesk = 0;
  // The context bar's scaled percent.
  int pct = 0;
  Ask ask = Ask::None;
  // His body's colour (his look in Pixelings); Clawd's own orange unless
  // sent.
  Rgb body = Rgb{217, 119, 87};
};

struct Senses;

// One Clawd's station at a shared desk (several threads, screen.h): the
// columns of the scene he needs, his prop, his laptop and himself peeking
// out beside it (he is 11 sprite pixels, 33 units, wide), from STATION_X0
// to STATION_X1. There he sprays from beside his laptop.
constexpr float STATION_X0 = 22;
constexpr float STATION_X1 = 98;

// Draws the whole scene for `now` (board clock, ms) at the canvas origin,
// shifted by cameraX(). `senses` (may be null): taps and shakes he reacts to.
// As a `station` at a shared desk: no desk of its own (the caller draws one
// table for all), only the flames on his laptop, no camera pan.
void drawScene(Canvas& canvas, const SceneState& state, uint32_t now, const Senses* senses = nullptr,
               bool station = false);

// How far the view is slid sideways (CSS px): CAMERA_SPRAY_X while he
// sprays, easing over MOVE_MS into and out of it, 0 otherwise (and always 0
// at a station).
float cameraX(const SceneState& state, uint32_t now, bool station = false);

// 0 cool, 1 smoking, 2 a small fire, 3 a bigger one, 4 the whole desk.
int heat(int pct);

// ---- On the board ----

// Device pixels per CSS pixel: a sprite pixel is 12x12.
constexpr int LAYOUT_SCALE = 4;
// Device pixel of CSS x 0: the desk (CSS 15..105) centred on the panel, which
// shows CSS 0..120.
constexpr int LAYOUT_ORIGIN_X = 0;
// While he sprays from the desk's end the view slides this far (CSS px) so
// he fits: it then shows CSS 13..133.
constexpr float CAMERA_SPRAY_X = -13;
// The ground line near the bottom of the screen, so the desk stands on the
// bezel instead of floating; the space above is where the desk drops in from.
constexpr int LAYOUT_GROUND_Y = 440;

// ---- Sprite scale ----

// CSS pixels per sprite pixel.
constexpr int U = 3;
// Everything stays below this line above the ground.
constexpr int SCENE_HEIGHT = 16 * U + 1;

// ---- Colours ----

constexpr Rgb COLOR_BODY{217, 119, 87};
constexpr Rgb COLOR_EYE{32, 32, 31};
constexpr Rgb COLOR_HAT{95, 95, 105};
constexpr Rgb COLOR_HAT_BAND{130, 230, 210};
constexpr Rgb COLOR_WOOD{139, 94, 60};
constexpr Rgb COLOR_WOOD_LIGHT{176, 124, 82};
constexpr Rgb COLOR_WOOD_DARK{100, 66, 42};
constexpr Rgb COLOR_LID{176, 180, 190};
constexpr Rgb COLOR_LID_EDGE{118, 122, 132};
constexpr Rgb COLOR_BASE{70, 72, 80};
constexpr Rgb COLOR_GLOW{150, 200, 255};
constexpr Rgb COLOR_CODE{130, 230, 210};
constexpr Rgb COLOR_SMOKE{150, 150, 150};
constexpr Rgb COLOR_SMOKE_DARK{95, 95, 95};
constexpr Rgb COLOR_STEAM{225, 228, 235};
constexpr Rgb COLOR_FLAME_MID{255, 140, 30};
constexpr Rgb COLOR_EMBER{255, 200, 80};
constexpr Rgb COLOR_SWEAT{150, 200, 255};
constexpr Rgb COLOR_FOAM{240, 244, 250};
constexpr Rgb COLOR_DREAM{190, 200, 235};
constexpr Rgb COLOR_BUBBLE{235, 235, 235};
constexpr Rgb COLOR_BULB{255, 230, 100};
constexpr Rgb COLOR_BLACK{30, 30, 30};
// The band's panel, behind everything.
constexpr Rgb COLOR_BACKGROUND{21, 21, 21};

// ---- Where Clawd stands ----

// The left edge of his body and how high its top is, in sprite pixels.
struct Spot {
  float x;
  int top;
};
// The idle spot is CSS x 44 here (130 in the mod): before the first turn he
// stands alone in the middle of the screen.
constexpr Spot SPOT_IDLE{44, 8};
// On a stool behind the laptop, his eyes just over its lid.
constexpr Spot SPOT_TYPING{36, 11};
// Standing behind the desk, right of the laptop.
constexpr Spot SPOT_PEEK{63, 8};
// On the floor at the desk's right end (117 in the mod, clear of the desk),
// so the whole scene fits at 4x (99: his shake reaches 1 px right); he is
// drawn in front of the desk there.
constexpr Spot SPOT_SPRAY{99, 8};
// At a station (several threads) he sprays from beside his laptop.
constexpr Spot SPOT_STATION_SPRAY{63, 8};

const Spot& spotOf(Mode mode, bool station = false);

// ---- Timing (ms) ----

constexpr uint32_t BLINK_MS = 4000;
constexpr uint32_t BREATH_MS = 2000;
constexpr uint32_t GLANCE_MS = 7000;
constexpr uint32_t HOP_MS = 9000;
constexpr uint32_t DROWSY_MS = 90000;
constexpr uint32_t SLEEP_MS = 150000;
constexpr uint32_t TAP_MS = 160;
constexpr int BEATS = 30;
constexpr uint32_t BEAT_MS = 600;
constexpr uint32_t DROP_MS = 600;
constexpr uint32_t MOVE_MS = 450;
constexpr uint32_t DOUSE_MS = 2500;
constexpr uint32_t FLICKER_MS = 110;
constexpr uint32_t SMOKE_MS = 2600;
