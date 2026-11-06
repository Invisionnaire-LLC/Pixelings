// Pixel art as rows of letters, each letter a colour in a palette: the
// sprite() of clawd.ts. A letter the palette lacks ('.') draws nothing.
#pragma once

#include <stdint.h>

#include "canvas.h"

struct Palette {
  const char* keys;
  const Rgb* colors;
  int n;
  // The colour for a letter, or nullptr.
  const Rgb* find(char key) const;
};

// `size` scene units a sprite pixel, the top-left at x, y. One fillRect per
// run of a colour in a row.
void drawSprite(Canvas& c, const char* const* rows, int nRows, const Palette& palette, float x, float y,
                float size, uint8_t alpha = 255);

// The same, turned `quarters` quarter turns clockwise about its own box
// (an N-row, M-column sprite becomes M rows by N columns).
void drawSpriteRotated(Canvas& c, const char* const* rows, int nRows, const Palette& palette, float x, float y,
                       float size, int quarters, uint8_t alpha = 255);
