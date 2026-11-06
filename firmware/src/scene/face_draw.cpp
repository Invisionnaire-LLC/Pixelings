// Draws FaceParams: the eyes, the mouth and the extras, in device pixels on
// the 12 px grid of the 4x scene sprite. Positions snap to 4 px (one CSS px
// at 4x), so movement stays smooth and the pixels stay crisp.
#include <math.h>
#include <stdio.h>

#include "face.h"
#include "clawd.h"
#include "font.h"
#include "sprite.h"
#include "timing.h"

namespace {

constexpr Rgb WHITE{245, 245, 240};
constexpr Rgb BLUSH{245, 140, 150};
constexpr Rgb TONGUE{235, 100, 130};
constexpr Rgb TONGUE_LINE{200, 70, 100};
constexpr Rgb HEART_RED{200, 25, 65};
constexpr Rgb HEART_LIGHT{255, 150, 170};
constexpr Rgb STAR_YELLOW{255, 230, 90};
constexpr Rgb STAR_EDGE{150, 70, 20};
constexpr Rgb DOLLAR_GREEN{35, 140, 70};
constexpr Rgb TEAR{120, 195, 255};
constexpr Rgb SNOT{175, 225, 255};
constexpr Rgb SHADES{14, 14, 18};
constexpr Rgb MUSTACHE{55, 32, 24};
constexpr Rgb VEIN{190, 20, 40};
constexpr Rgb STEAM{240, 240, 240};
constexpr Rgb FLY_WING{220, 230, 240};
constexpr Rgb CONFETTI[] = {{255, 230, 90}, {120, 210, 255}, {140, 230, 150}, {250, 120, 190}, {245, 245, 240}};

float q(float v) { return roundf(v / 4) * 4; }

void rect(Canvas& c, float x, float y, float w, float h, Rgb color, uint8_t alpha = 255) {
  c.fillRect(q(x), q(y), q(w) < 4 ? 4 : q(w), q(h) < 4 ? 4 : q(h), color, alpha);
}

// A sprite centred at cx, cy with `cell` px pixels.
void sprite(Canvas& c, const char* const* rows, int n, const Palette& pal, float cx, float cy, float cell,
            int quarters = 0, uint8_t alpha = 255) {
  int cols = 0;
  while (rows[0][cols] != '\0') cols++;
  const int w = (quarters % 2) ? n : cols;
  const int h = (quarters % 2) ? cols : n;
  drawSpriteRotated(c, rows, n, pal, q(cx - w * cell / 2), q(cy - h * cell / 2), cell, quarters, alpha);
}

// ---- Sprites ----

const char* const HEART[] = {".XX.XX.", "XWXXXXX", "XXXXXXX", ".XXXXX.", "..XXX..", "...X..."};
const Rgb HEART_COLORS[] = {HEART_RED, HEART_LIGHT};
const Palette HEART_PAL{"XW", HEART_COLORS, 2};

const char* const STAR[] = {"...X...", "..XYX..", "XXYYYXX", ".XYYYX.", "..XYX..", ".XX.XX.", "XX...XX"};
const Rgb STAR_COLORS[] = {STAR_EDGE, STAR_YELLOW};
const Palette STAR_PAL{"XY", STAR_COLORS, 2};

const char* const SPIRAL[] = {"XXXXXXX", "......X", ".XXXX.X", ".X..X.X", ".X.XX.X", ".X....X", ".XXXXXX"};
const Rgb DARK[] = {COLOR_EYE};
const Palette DARK_PAL{"X", DARK, 1};

const char* const CROSS[] = {"X...X", ".X.X.", "..X..", ".X.X.", "X...X"};
const char* const DOLLAR[] = {"..X..", ".XXXX", "X.X..", ".XXX.", "..X.X", "XXXX.", "..X.."};
const Rgb GREEN[] = {DOLLAR_GREEN};
const Palette GREEN_PAL{"X", GREEN, 1};
const char* const SQUINT_L[] = {"X....", ".XX..", "...XX", ".XX..", "X...."};
const char* const SQUINT_R[] = {"....X", "..XX.", "XX...", "..XX.", "....X"};

const char* const SMALL_HEART[] = {"X.X", "XXX", ".X."};
const Rgb SMALL_HEART_COLORS[] = {HEART_RED};
const Palette SMALL_HEART_PAL{"X", SMALL_HEART_COLORS, 1};

const char* const NOTE[] = {"..XXX", "..X.X", "..X..", "XXX..", "XXX.."};
const char* const DROP[] = {".X.", "XXX", "XXX", ".X."};
const Rgb DROP_COLORS[] = {TEAR};
const Palette DROP_PAL{"X", DROP_COLORS, 1};
const char* const MUST[] = {".XX....XX.", "XXXX..XXXX", "XXXXXXXXXX", ".XXX..XXX."};
const Rgb MUST_COLORS[] = {MUSTACHE};
const Palette MUST_PAL{"X", MUST_COLORS, 1};
const char* const VEIN_S[] = {"XX.XX", "X...X", ".....", "X...X", "XX.XX"};
const Rgb VEIN_COLORS[] = {VEIN};
const Palette VEIN_PAL{"X", VEIN_COLORS, 1};
const char* const SPARKLE[] = {"..X..", "..X..", "XXXXX", "..X..", "..X.."};
const Rgb SPARKLE_COLORS[] = {WHITE};
const Palette SPARKLE_PAL{"X", SPARKLE_COLORS, 1};
const char* const ORBIT_STAR[] = {".X.", "XXX", ".X."};
const Rgb ORBIT_COLORS[] = {STAR_YELLOW};
const Palette ORBIT_PAL{"X", ORBIT_COLORS, 1};

// ---- Eyes ----

// A block eye with a lid from the top and a slanted lid line: drawn column
// by column, 12 px wide, each covered a little more toward the slanted side.
// Where column `i` (from the left) of a block eye starts below its lid.
float lidTop(float cy, float w, float h, float open, float slant, bool left, int i) {
  const float bottom = cy + h / 2;
  const float visible = fmaxf(4, h * (open < 0 ? 0 : open > 1 ? 1 : open));
  const int cols = (int)fmaxf(1, roundf(w / 12));
  // 0 at the outer edge, cols-1 at the inner edge (toward the nose).
  const int fromOuter = left ? i : cols - 1 - i;
  const int fromInner = cols - 1 - fromOuter;
  float extra = 0;
  if (slant > 0) extra = slant * 10 * fromOuter;
  if (slant < 0) extra = -slant * 10 * fromInner;
  return bottom - visible + extra;
}

void blockEye(Canvas& c, float cx, float cy, float w, float h, float open, float slant, bool left, Rgb color) {
  const float bottom = cy + h / 2;
  const int cols = (int)fmaxf(1, roundf(w / 12));
  const float colW = w / cols;
  for (int i = 0; i < cols; i++) {
    const float top = lidTop(cy, w, h, open, slant, left, i);
    // Each column's edges on the 4 px grid, shared with its neighbours: a
    // width that is not a multiple of 12 must not open a gap between them.
    const float x0 = q(cx - w / 2 + i * colW), x1 = q(cx - w / 2 + (i + 1) * colW);
    if (top >= bottom - 4) {
      rect(c, x0, bottom - 4, x1 - x0, 4, color);
    } else {
      rect(c, x0, top, x1 - x0, bottom - top, color);
    }
  }
}

void drawEye(Canvas& c, const Eye& e, float baseX, float baseY, bool left, uint32_t now) {
  const float cx = baseX + e.x;
  const float cy = baseY + e.y;
  switch (e.shape) {
    case EyeShape::Hidden: break;
    case EyeShape::Block: blockEye(c, cx, cy, e.w, e.h, e.open, e.slant, left, COLOR_EYE); break;
    case EyeShape::Wide:
      blockEye(c, cx, cy, e.w, e.h, e.open, e.slant, left, COLOR_EYE);
      if (e.open > 0.5f) {
        // The glint sits in the eye's top-left, below the lid's lowest point
        // over it (the first two columns), never on the skin above.
        const float top = fmaxf(lidTop(cy, e.w, e.h, e.open, e.slant, left, 0),
                                lidTop(cy, e.w, e.h, e.open, e.slant, left, 1));
        const float gy = q(top) + 8;
        if (gy + 16 < cy + e.h / 2) {
          rect(c, cx - e.w / 2 + 8, gy, 12, 12, WHITE);
          rect(c, cx - e.w / 2 + 24, gy + 16, 4, 4, WHITE);
        }
      }
      break;
    case EyeShape::Caret:
      rect(c, cx - 36, cy, 24, 12, COLOR_EYE);
      rect(c, cx - 12, cy - 12, 24, 12, COLOR_EYE);
      rect(c, cx + 12, cy, 24, 12, COLOR_EYE);
      break;
    case EyeShape::Smile:
      rect(c, cx - 36, cy, 12, 12, COLOR_EYE);
      rect(c, cx - 24, cy + 12, 48, 12, COLOR_EYE);
      rect(c, cx + 24, cy, 12, 12, COLOR_EYE);
      break;
    case EyeShape::Line: rect(c, cx - 30, cy + e.h / 2 - 12, 60, 12, COLOR_EYE); break;
    case EyeShape::Dot: rect(c, cx - 12, cy - 12, 24, 24, COLOR_EYE); break;
    case EyeShape::Heart: sprite(c, HEART, 6, HEART_PAL, cx, cy, 9 * e.scale); break;
    case EyeShape::Star: sprite(c, STAR, 7, STAR_PAL, cx, cy, 9 * e.scale); break;
    case EyeShape::Spiral: {
      // Turns a quarter every 120 ms, the two eyes opposite ways.
      const int quarter = (int)(now / 120) % 4;
      sprite(c, SPIRAL, 7, DARK_PAL, cx, cy, 9 * e.scale, left ? quarter : 4 - quarter);
      break;
    }
    case EyeShape::Cross: sprite(c, CROSS, 5, DARK_PAL, cx, cy, 11 * e.scale); break;
    case EyeShape::Dollar: sprite(c, DOLLAR, 7, GREEN_PAL, cx, cy, 10 * e.scale); break;
    case EyeShape::Squint: sprite(c, left ? SQUINT_L : SQUINT_R, 5, DARK_PAL, cx, cy, 11 * e.scale); break;
  }
}

// ---- Mouth ----

void drawMouth(Canvas& c, const FaceParams& f, uint32_t now) {
  const float x = 240 + f.mouthX + f.faceX;
  const float y = FACE_MOUTH_Y + f.mouthY + f.faceY;
  const float o = f.mouthOpen;
  switch (f.mouth) {
    case Mouth::None: break;
    case Mouth::Smile:
      rect(c, x - 36, y, 12, 12, COLOR_EYE);
      rect(c, x - 24, y + 12, 48, 12, COLOR_EYE);
      rect(c, x + 24, y, 12, 12, COLOR_EYE);
      break;
    case Mouth::Grin:
      rect(c, x - 48, y, 96, 12, COLOR_EYE);
      rect(c, x - 36, y + 12, 72, 24, COLOR_EYE);
      rect(c, x - 32, y + 12, 64, 8, WHITE);
      break;
    case Mouth::O: {
      const float w = 24 + 16 * o, h = 24 + 24 * o;
      rect(c, x - w / 2, y, w, h, COLOR_EYE);
      if (o > 0.3f) rect(c, x - w / 4, y + h / 4, w / 2, h / 2, clawdBody());
      break;
    }
    case Mouth::Flat: rect(c, x - 30, y + 8, 60, 12, COLOR_EYE); break;
    case Mouth::Wavy:
      for (int i = 0; i < 6; i++) rect(c, x - 36 + i * 12, y + ((i % 2) ? 12 : 0), 12, 12, COLOR_EYE);
      break;
    case Mouth::Tongue: {
      rect(c, x - 48, y, 96, 12, COLOR_EYE);
      const float wiggle = loopPhase(now, 600) < 0.5f ? 0 : 8;
      rect(c, x - 8, y + 12, 40, 28 + wiggle, TONGUE);
      rect(c, x + 8, y + 16, 4, 16 + wiggle, TONGUE_LINE);
      break;
    }
    case Mouth::SideTongue:
      rect(c, x - 40, y + 12, 64, 12, COLOR_EYE);
      rect(c, x + 4, y + 24, 32, 36, TONGUE);
      rect(c, x + 16, y + 28, 4, 20, TONGUE_LINE);
      break;
    case Mouth::Frown:
      rect(c, x - 36, y + 12, 12, 12, COLOR_EYE);
      rect(c, x - 24, y, 48, 12, COLOR_EYE);
      rect(c, x + 24, y + 12, 12, 12, COLOR_EYE);
      break;
    case Mouth::Teeth:
      rect(c, x - 48, y, 96, 32, COLOR_EYE);
      rect(c, x - 40, y + 8, 80, 16, WHITE);
      for (int i = 1; i < 5; i++) rect(c, x - 40 + i * 16, y + 8, 4, 16, COLOR_EYE);
      break;
    case Mouth::Whistle:
      rect(c, x - 12, y, 24, 24, COLOR_EYE);
      rect(c, x - 4, y + 8, 8, 8, clawdBody());
      break;
    case Mouth::Cat:
      rect(c, x - 36, y, 12, 12, COLOR_EYE);
      rect(c, x - 24, y + 12, 12, 12, COLOR_EYE);
      rect(c, x - 12, y, 24, 12, COLOR_EYE);
      rect(c, x + 12, y + 12, 12, 12, COLOR_EYE);
      rect(c, x + 24, y, 12, 12, COLOR_EYE);
      break;
    case Mouth::Laugh: {
      const float h = 28 + 20 * o;
      rect(c, x - 48, y, 96, 12, COLOR_EYE);
      rect(c, x - 40, y + 12, 80, h - 12, COLOR_EYE);
      rect(c, x - 24, y + h - 16, 48, 12, TONGUE);
      break;
    }
    case Mouth::Pucker:
      rect(c, x - 12, y, 24, 8, HEART_RED);
      rect(c, x - 16, y + 8, 32, 8, HEART_RED);
      rect(c, x - 12, y + 16, 24, 8, HEART_RED);
      break;
  }
}

// ---- Extras ----

void drawExtras(Canvas& c, const FaceParams& f, uint32_t now) {
  const float fx = f.faceX, fy = f.faceY;
  const float lx = FACE_EYE_LEFT_X + fx, rx = FACE_EYE_RIGHT_X + fx, ey = FACE_EYE_Y + fy;

  if (f.extras & X_BLUSH) {
    rect(c, lx - 36, ey + 52, 48, 12, BLUSH, 200);
    rect(c, rx - 12, ey + 52, 48, 12, BLUSH, 200);
  }
  if (f.extras & X_TEARS) {
    const float len = 20 + 140 * f.t;
    rect(c, lx + 12, ey + 40, 12, len, TEAR, 220);
    rect(c, rx - 24, ey + 40, 12, len, TEAR, 220);
    const float drip = loopPhase(now, 500) * 40;
    rect(c, lx + 12, ey + 40 + len + drip, 12, 12, TEAR, 200);
    rect(c, rx - 24, ey + 40 + len + drip, 12, 12, TEAR, 200);
  }
  if (f.extras & X_SWEAT) {
    const float p = loopPhase(now, 1200);
    sprite(c, DROP, 4, DROP_PAL, 396 + fx, 104 + fy + p * 90, 8, 0, (uint8_t)(255 * (1 - p * 0.6f)));
    if (p > 0.3f) sprite(c, DROP, 4, DROP_PAL, 84 + fx, 120 + fy + (p - 0.3f) * 80, 6, 0, 200);
  }
  if (f.extras & X_DROPLETS) {
    for (int i = 0; i < 8; i++) {
      const float a = i * 0.785f;
      const float r = 40 + 200 * f.t;
      rect(c, 240 + cosf(a) * r, FACE_MOUTH_Y + 10 + sinf(a) * r * 0.6f, 8, 8, TEAR, (uint8_t)(255 * (1 - f.t)));
    }
  }
  if (f.extras & X_ZZZ) {
    for (int i = 0; i < 3; i++) {
      const float p = loopPhase(now, 2400, i * 800);
      const float px = 20 + i * 8.0f;
      const uint8_t a = (uint8_t)(255 * (p < 0.2f ? p / 0.2f : p > 0.8f ? (1 - p) / 0.2f : 1));
      drawText(c, q(330 + p * 70), q(190 - p * 120), i == 2 ? "Z" : "z", px, COLOR_EYE, a);
    }
  }
  if (f.extras & X_SNOT) {
    // A bubble grows from the nose over the act, wobbling, and pops at the end.
    const float grow = f.t < 0.9f ? f.t / 0.9f : 0;
    if (grow > 0) {
      const float r = 6 + 30 * grow + 2 * sinf(now / 90.0f);
      c.fillEllipse(q(262 + fx + r * 0.6f), q(270 + fy), r, r, SNOT, 170);
      rect(c, 262 + fx + r * 0.3f, 270 + fy - r * 0.5f, 8, 8, WHITE, 220);
    } else if (f.t >= 0.9f) {
      for (int i = 0; i < 6; i++) {
        const float a = i * 1.047f;
        rect(c, 280 + fx + cosf(a) * 36, 270 + fy + sinf(a) * 36, 8, 8, SNOT);
      }
    }
  }
  if (f.extras & X_HEARTS) {
    for (int i = 0; i < 5; i++) {
      const float p = loopPhase(now, 2000, i * 400);
      const float x = 60 + (i * 97) % 360 + 12 * sinf((now + i * 300) / 200.0f);
      sprite(c, SMALL_HEART, 3, SMALL_HEART_PAL, x, 440 - p * 380, 8, 0, (uint8_t)(255 * (1 - p)));
    }
  }
  if (f.extras & X_SPARKLES) {
    static const float spots[][2] = {{70, 90}, {410, 96}, {86, 380}, {398, 372}, {240, 60}};
    for (int i = 0; i < 5; i++) {
      const float p = loopPhase(now, 900, i * 180);
      const float cell = p < 0.5f ? 4 + 8 * p : 8 - 8 * (p - 0.5f);
      sprite(c, SPARKLE, 5, SPARKLE_PAL, spots[i][0], spots[i][1], cell);
    }
  }
  if (f.extras & X_ORBIT) {
    for (int i = 0; i < 4; i++) {
      const float a = now / 220.0f + i * 1.571f;
      sprite(c, ORBIT_STAR, 3, ORBIT_PAL, 240 + fx + cosf(a) * 170, 92 + fy + sinf(a) * 36, 8);
    }
  }
  if (f.extras & X_QUESTION) {
    const float bob = 8 * sinf(now / 260.0f);
    drawText(c, q(372 + fx), q(150 + bob + fy), "?", 64, COLOR_EYE);
  }
  if (f.extras & X_EXCLAIM) {
    const float hop = loopPhase(now, 500) < 0.5f ? 0 : -12;
    drawText(c, q(218 + fx), q(124 + hop), "!", 72, COLOR_EYE);
  }
  if (f.extras & X_NOTES) {
    for (int i = 0; i < 3; i++) {
      const float p = loopPhase(now, 1800, i * 600);
      sprite(c, NOTE, 5, DARK_PAL, 300 + fx + p * 110, FACE_MOUTH_Y + fy - p * 160 + 10 * sinf(p * 9), 8, 0,
             (uint8_t)(255 * (1 - p)));
    }
  }
  if (f.extras & X_MUSTACHE) {
    const float wiggle = loopPhase(now, 400) < 0.5f ? 0 : 4;
    sprite(c, MUST, 4, MUST_PAL, 240 + fx, 282 + fy + wiggle, 12);
  }
  if (f.extras & X_SHADES) {
    const float drop = (1 - f.shades) * -300;
    const float y = ey - 28 + drop;
    rect(c, lx - 48, y, 96, 52, SHADES);
    rect(c, rx - 48, y, 96, 52, SHADES);
    rect(c, lx + 48, y + 8, rx - lx - 96, 12, SHADES);
    rect(c, lx - 72, y, 24, 12, SHADES);
    rect(c, rx + 48, y, 24, 12, SHADES);
    rect(c, lx - 32, y + 8, 12, 8, WHITE);
    rect(c, lx - 20, y + 16, 8, 8, WHITE);
    rect(c, rx - 32, y + 8, 12, 8, WHITE);
    rect(c, rx - 20, y + 16, 8, 8, WHITE);
  }
  if (f.extras & X_VEIN) {
    const float s = loopPhase(now, 500) < 0.5f ? 9 : 11;
    sprite(c, VEIN_S, 5, VEIN_PAL, 392 + fx, 100 + fy, s);
  }
  if (f.extras & X_STEAM) {
    for (int i = 0; i < 4; i++) {
      const float p = loopPhase(now, 1000, i * 250);
      const float x = (i % 2 ? 380 : 100) + fx + (i % 2 ? 1 : -1) * p * 30;
      rect(c, x, 140 - p * 110, 20 + p * 16, 20 + p * 16, STEAM, (uint8_t)(200 * (1 - p)));
    }
  }
  if (f.extras & X_FLY) {
    const bool up = (now / 50) % 2;
    rect(c, f.flyX - 4, f.flyY - 4, 8, 8, COLOR_EYE);
    rect(c, f.flyX - 12, f.flyY - (up ? 12 : 4), 8, 8, FLY_WING, 220);
    rect(c, f.flyX + 4, f.flyY - (up ? 12 : 4), 8, 8, FLY_WING, 220);
  }
  if (f.extras & X_THOUGHT) {
    const float p = f.t;
    c.fillEllipse(q(320), q(160), 8, 8, WHITE);
    if (p > 0.15f) c.fillEllipse(q(350), q(124), 12, 12, WHITE);
    if (p > 0.3f) {
      c.fillEllipse(q(400), q(76), 48, 32, WHITE);
      for (int i = 0; i < 3; i++)
        if (loopPhase(now, 1200, i * 300) < 0.6f) rect(c, 376 + i * 20, 72, 8, 8, COLOR_EYE);
    }
  }
  if (f.extras & X_CONFETTI) {
    for (int i = 0; i < 24; i++) {
      const float p = loopPhase(now, 1600 + (i % 5) * 200, i * 137);
      const float x = (i * 53) % 440 + 20 + 10 * sinf(p * 12 + i);
      rect(c, x, -20 + p * 500, 8, i % 3 ? 8 : 12, CONFETTI[i % 5]);
    }
  }
  if (f.text != nullptr) {
    const float w = textWidth(f.text, 28);
    drawText(c, q(240 - w / 2), 440, f.text, 28, COLOR_EYE);
  }
}

}  // namespace

void drawFaceParams(Canvas& c, const FaceParams& f, uint32_t now) {
  drawEye(c, f.left, FACE_EYE_LEFT_X + f.faceX, FACE_EYE_Y + f.faceY, true, now);
  drawEye(c, f.right, FACE_EYE_RIGHT_X + f.faceX, FACE_EYE_Y + f.faceY, false, now);
  drawMouth(c, f, now);
  drawExtras(c, f, now);
}

void glitchRows(Canvas& c, uint8_t strength, uint32_t now, uint32_t seed) {
  if (strength == 0) return;
  // Bands of 8 rows; which bands tear and how far changes every 70 ms.
  const uint32_t frame = now / 70;
  for (int y = c.stripY0; y < c.stripY0 + c.stripH; y++) {
    Random r((uint32_t)(y / 8) * 2654435761u ^ frame * 2246822519u ^ seed);
    if (r.next() > 0.12f * strength) continue;
    const int shift = (int)((r.next() - 0.5f) * 48 * strength);
    const bool tint = r.next() < 0.5f;
    uint16_t* row = c.buf + (y - c.stripY0) * c.width;
    uint16_t copy[480];
    const int w = c.width > 480 ? 480 : c.width;
    for (int x = 0; x < w; x++) copy[x] = row[x];
    for (int x = 0; x < w; x++) {
      uint16_t p = copy[((x - shift) % w + w) % w];
      // Swap red and blue for a chromatic tear.
      if (tint) p = (uint16_t)(((p & 0x1F) << 11) | (p & 0x07E0) | (p >> 11));
      row[x] = p;
    }
  }
}
