// A position and opacity to draw at: what nested SVG <g transform> and
// opacity give clawd.ts. Each nested group is a Pen moved and faded from its
// parent's.
#pragma once

#include <stdint.h>

#include "canvas.h"
#include "font.h"
#include "sprite.h"
#include "timing.h"

struct Pen {
  Canvas& c;
  float x = 0;
  float y = 0;
  uint8_t alpha = 255;

  Pen at(float dx, float dy) const { return Pen{c, x + dx, y + dy, alpha}; }
  Pen at(Vec v) const { return at(v.x, v.y); }
  // The same place, with the group's opacity multiplied in.
  Pen faded(float opacity) const {
    return Pen{c, x, y, (uint8_t)((alpha * alphaOf(opacity) + 127) / 255)};
  }

  void rect(float rx, float ry, float w, float h, Rgb color, float opacity = 1) const {
    const uint8_t a = (uint8_t)((alpha * alphaOf(opacity) + 127) / 255);
    c.fillRect(x + rx, y + ry, w, h, color, a);
  }
  void sprite(const char* const* rows, int nRows, const Palette& palette, float sx, float sy, float size) const {
    drawSprite(c, rows, nRows, palette, x + sx, y + sy, size, alpha);
  }
  void text(float tx, float baselineY, const char* str, float px, Rgb color, float opacity = 1) const {
    const uint8_t a = (uint8_t)((alpha * alphaOf(opacity) + 127) / 255);
    drawText(c, x + tx, y + baselineY, str, px, color, a);
  }
};
