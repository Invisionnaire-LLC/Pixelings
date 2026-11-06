// A 5x7 pixel font for the few texts in the scene: the code flying off the
// laptop, the "?", the z's.
#pragma once

#include <stdint.h>

#include "canvas.h"

// `px` is the text's size in scene units, as the SVG's font-size: a glyph
// is px/7 units a pixel, 7 pixels tall, in a 6-pixel-wide cell. `baselineY`
// is where the glyphs' bottom row sits. Unknown characters leave a blank cell.
// How wide drawText draws `text` at size `px` (6 px/7 a character).
float textWidth(const char* text, float px);

void drawText(Canvas& c, float x, float baselineY, const char* text, float px, Rgb color, uint8_t alpha = 255);
