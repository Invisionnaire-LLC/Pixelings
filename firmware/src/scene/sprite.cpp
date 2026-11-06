#include "sprite.h"

const Rgb* Palette::find(char key) const {
  for (int i = 0; i < n; i++)
    if (keys[i] == key) return &colors[i];
  return nullptr;
}

void drawSprite(Canvas& c, const char* const* rows, int nRows, const Palette& palette, float x, float y,
                float size, uint8_t alpha) {
  for (int row = 0; row < nRows; row++) {
    const char* line = rows[row];
    for (int col = 0; line[col] != '\0';) {
      const char key = line[col];
      int run = 1;
      while (line[col + run] == key) run++;
      if (const Rgb* color = palette.find(key)) {
        c.fillRect(x + col * size, y + row * size, run * size, size, *color, alpha);
      }
      col += run;
    }
  }
}

void drawSpriteRotated(Canvas& c, const char* const* rows, int nRows, const Palette& palette, float x, float y,
                       float size, int quarters, uint8_t alpha) {
  quarters = ((quarters % 4) + 4) % 4;
  int nCols = 0;
  while (rows[0][nCols] != '\0') nCols++;
  for (int r = 0; r < nRows; r++) {
    for (int col = 0; col < nCols; col++) {
      const Rgb* color = palette.find(rows[r][col]);
      if (color == nullptr) continue;
      int rr = r, cc = col;
      switch (quarters) {
        case 1: rr = col; cc = nRows - 1 - r; break;
        case 2: rr = nRows - 1 - r; cc = nCols - 1 - col; break;
        case 3: rr = nCols - 1 - col; cc = r; break;
        default: break;
      }
      c.fillRect(x + cc * size, y + rr * size, size, size, *color, alpha);
    }
  }
}
