// A strip of an RGB565 frame that the scene draws into in its own units.
//
// The scene code uses clawd.ts's coordinates: CSS pixels, relative to an
// origin on the ground line, y positive downward (so "above the ground" is
// negative). The canvas scales those to device pixels, offsets them, clips
// them to its strip and blends them in.
#pragma once

#include <stdint.h>

#include "color.h"

// A frame's drawing recorded once in device pixels, then replayed into each
// 40-row strip: the scene's float math (no FPU on the C6) runs once per
// frame instead of once per strip.
struct DrawCmd {
  int16_t x0, y0, x1, y1;
  uint16_t color;
  uint8_t alpha;
  // 0 rect; 1 ellipse; 2 glow (params at `param`). For an ellipse or a
  // glow, x0 and x1 are the columns it is clipped to.
  uint8_t kind;
  uint16_t param;
};

struct DrawList {
  DrawCmd* cmds = nullptr;
  int cap = 0;
  int n = 0;
  float* params = nullptr;
  int paramCap = 0;
  int nParams = 0;
  // Ran out of room: the frame must be drawn directly instead.
  bool overflowed = false;
  // A glitch pass to run over each replayed strip.
  uint8_t glitch = 0;
  uint32_t glitchNow = 0, glitchSeed = 0;
  void clear() {
    n = 0;
    nParams = 0;
    overflowed = false;
    glitch = 0;
  }
};

struct Canvas {
  uint16_t* buf = nullptr;
  // The frame's width; the strip is `width` x `stripH` starting at row stripY0.
  int width = 0;
  int stripY0 = 0;
  int stripH = 0;
  // Device pixel of the scene's (0, 0).
  int originX = 0;
  int originY = 0;
  // Device pixels per scene unit.
  float scale = 1;
  // Rects that would have crossed the frame's left or right edge before
  // clipping.
  int overflowCount = 0;
  // When set, drawing is recorded here (device pixels) instead of drawn.
  DrawList* record = nullptr;
  // Only device columns [clipX0, clipX1) are drawn (a Clawd's station on a
  // shared desk). Kept by a recording too.
  int clipX0 = 0, clipX1 = 32767;

  // x, y, w, h in scene units.
  void fillRect(float x, float y, float w, float h, Rgb color, uint8_t alpha = 255);

  // `n` concentric ellipses at cx, cy, each `opacity` of `color`, blended as
  // one layer per pixel (1 - (1 - opacity)^k where k ellipses cover it), so a
  // faint stack still shows in RGB565 instead of rounding away layer by
  // layer. Radii in scene units, largest first.
  // A solid ellipse centred at cx, cy (scene units).
  void fillEllipse(float cx, float cy, float rx, float ry, Rgb color, uint8_t alpha = 255);

  void glowEllipses(float cx, float cy, const float* rx, const float* ry, int n, Rgb color, float opacity);
};

// Draws a recorded frame into one strip (its buf, width, stripY0, stripH).
void replay(const DrawList& list, Canvas& strip);
