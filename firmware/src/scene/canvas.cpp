#include "canvas.h"

#include <math.h>

#include "face.h"

// Round half away from zero without a libm call: the C6 has no FPU, and
// this runs for every corner of every rect.
static inline int roundi(float f) { return f >= 0 ? (int)(f + 0.5f) : -(int)(0.5f - f); }
static int toDevice(int origin, float v, float scale) { return origin + roundi(v * scale); }

// ---- Device-space cores, shared by direct drawing and replay ----

static void rectCore(Canvas& c, int x0, int y0, int x1, int y1, uint16_t color, uint8_t alpha) {
  if (x0 < 0) x0 = 0;
  if (x0 < c.clipX0) x0 = c.clipX0;
  if (y0 < c.stripY0) y0 = c.stripY0;
  if (x1 > c.width) x1 = c.width;
  if (x1 > c.clipX1) x1 = c.clipX1;
  if (y1 > c.stripY0 + c.stripH) y1 = c.stripY0 + c.stripH;
  if (x0 >= x1 || y0 >= y1) return;
  for (int yy = y0; yy < y1; yy++) {
    uint16_t* row = c.buf + (yy - c.stripY0) * c.width;
    if (alpha >= 252) {
      // Two pixels a write where aligned.
      int xx = x0;
      if ((xx & 1) && xx < x1) row[xx++] = color;
      const uint32_t pair = (uint32_t)color | ((uint32_t)color << 16);
      uint32_t* w = (uint32_t*)(row + xx);
      const int pairs = (x1 - xx) / 2;
      for (int i = 0; i < pairs; i++) w[i] = pair;
      xx += pairs * 2;
      if (xx < x1) row[xx] = color;
    } else {
      for (int xx = x0; xx < x1; xx++) row[xx] = blend565(row[xx], color, alpha);
    }
  }
}

static void ellipseCore(Canvas& c, float dcx, float dcy, float drx, float dry, uint16_t color, uint8_t alpha) {
  int yStart = (int)floorf(dcy - dry);
  int yEnd = (int)ceilf(dcy + dry);
  if (yStart < c.stripY0) yStart = c.stripY0;
  if (yEnd > c.stripY0 + c.stripH) yEnd = c.stripY0 + c.stripH;
  for (int yy = yStart; yy < yEnd; yy++) {
    const float dy = yy + 0.5f - dcy;
    const float f = 1 - (dy * dy) / (dry * dry);
    if (f <= 0) continue;
    const float half = drx * sqrtf(f);
    rectCore(c, roundi(dcx - half), yy, roundi(dcx + half), yy + 1, color, alpha);
  }
}

// `n` concentric ellipses (device px, largest first), each blended as one
// ring: between ellipse k's edge and ellipse k+1's, k+1 ellipses cover it.
static void glowCore(Canvas& c, float dcx, float dcy, const float* rx, const float* ry, int n, uint16_t color,
                     float opacity) {
  if (n <= 0 || opacity <= 0) return;
  if (n > 8) n = 8;
  uint8_t alphaFor[9];
  float keep = 1;
  alphaFor[0] = 0;
  for (int k = 1; k <= n; k++) {
    keep *= 1 - opacity;
    alphaFor[k] = (uint8_t)((1 - keep) * 255 + 0.5f);
  }
  const int cx = roundi(dcx);
  int yStart = (int)floorf(dcy - ry[0]);
  int yEnd = (int)ceilf(dcy + ry[0]);
  if (yStart < c.stripY0) yStart = c.stripY0;
  if (yEnd > c.stripY0 + c.stripH) yEnd = c.stripY0 + c.stripH;
  for (int yy = yStart; yy < yEnd; yy++) {
    const float dy = yy + 0.5f - dcy;
    int half[9];
    for (int i = 0; i < n; i++) {
      const float f = 1 - (dy * dy) / (ry[i] * ry[i]);
      half[i] = f > 0 ? roundi(rx[i] * sqrtf(f)) : 0;
    }
    half[n] = 0;
    for (int k = 0; k < n; k++) {
      const int outer = half[k], inner = half[k + 1];
      if (outer <= inner) continue;
      const uint8_t a = alphaFor[k + 1];
      if (inner == 0) {
        rectCore(c, cx - outer, yy, cx + outer, yy + 1, color, a);
      } else {
        rectCore(c, cx - outer, yy, cx - inner, yy + 1, color, a);
        rectCore(c, cx + inner, yy, cx + outer, yy + 1, color, a);
      }
    }
  }
}

// ---- Recording ----

static DrawCmd* push(DrawList& l) {
  if (l.n >= l.cap) {
    l.overflowed = true;
    return nullptr;
  }
  return &l.cmds[l.n++];
}

static float* pushParams(DrawList& l, int count, uint16_t* at) {
  if (l.nParams + count > l.paramCap) {
    l.overflowed = true;
    return nullptr;
  }
  *at = (uint16_t)l.nParams;
  float* p = l.params + l.nParams;
  l.nParams += count;
  return p;
}

// ---- Canvas ----

void Canvas::fillRect(float x, float y, float w, float h, Rgb color, uint8_t alpha) {
  if (alpha == 0 || w <= 0 || h <= 0) return;

  // Most rects miss a given strip: decide that from y alone first.
  const int y0 = toDevice(originY, y, scale);
  const int y1 = toDevice(originY, y + h, scale);
  const int x0 = toDevice(originX, x, scale);
  const int x1 = toDevice(originX, x + w, scale);
  if (x0 < 0 || x1 > width) overflowCount++;
  if (y1 <= stripY0 || y0 >= stripY0 + stripH || x1 <= 0 || x0 >= width) return;
  if (x1 <= clipX0 || x0 >= clipX1) return;

  if (record != nullptr) {
    DrawCmd* cmd = push(*record);
    if (cmd == nullptr) return;
    const int cx0 = x0 < clipX0 ? clipX0 : x0, cx1 = x1 > clipX1 ? clipX1 : x1;
    *cmd = DrawCmd{(int16_t)cx0, (int16_t)y0, (int16_t)cx1, (int16_t)y1, rgb565(color), alpha, 0, 0};
    return;
  }
  rectCore(*this, x0, y0, x1, y1, rgb565(color), alpha);
}

void Canvas::fillEllipse(float cx, float cy, float rx, float ry, Rgb color, uint8_t alpha) {
  if (rx <= 0 || ry <= 0 || alpha == 0) return;
  const float dcx = originX + cx * scale;
  const float dcy = originY + cy * scale;
  const float drx = rx * scale, dry = ry * scale;
  if (dcx - drx < 0 || dcx + drx > width) overflowCount++;
  if (record != nullptr) {
    DrawCmd* cmd = push(*record);
    if (cmd == nullptr) return;
    uint16_t at = 0;
    float* p = pushParams(*record, 4, &at);
    if (p == nullptr) {
      record->n--;
      return;
    }
    p[0] = dcx;
    p[1] = dcy;
    p[2] = drx;
    p[3] = dry;
    *cmd = DrawCmd{(int16_t)clipX0, (int16_t)(dcy - dry), (int16_t)clipX1, (int16_t)(dcy + dry + 1), rgb565(color),
                   alpha, 1, at};
    return;
  }
  ellipseCore(*this, dcx, dcy, drx, dry, rgb565(color), alpha);
}

void Canvas::glowEllipses(float cx, float cy, const float* rx, const float* ry, int n, Rgb color, float opacity) {
  if (n <= 0 || opacity <= 0) return;
  if (n > 8) n = 8;
  float drx[8], dry[8];
  for (int i = 0; i < n; i++) {
    drx[i] = rx[i] * scale;
    dry[i] = ry[i] * scale;
  }
  const float dcx = originX + cx * scale;
  const float dcy = originY + cy * scale;
  if (record != nullptr) {
    DrawCmd* cmd = push(*record);
    if (cmd == nullptr) return;
    uint16_t at = 0;
    float* p = pushParams(*record, 4 + 2 * n, &at);
    if (p == nullptr) {
      record->n--;
      return;
    }
    p[0] = dcx;
    p[1] = dcy;
    p[2] = (float)n;
    p[3] = opacity;
    for (int i = 0; i < n; i++) {
      p[4 + i] = drx[i];
      p[4 + n + i] = dry[i];
    }
    *cmd = DrawCmd{(int16_t)clipX0, (int16_t)(dcy - dry[0]), (int16_t)clipX1, (int16_t)(dcy + dry[0] + 1),
                   rgb565(color), 255, 2, at};
    return;
  }
  glowCore(*this, dcx, dcy, drx, dry, n, rgb565(color), opacity);
}

void replay(const DrawList& list, Canvas& strip) {
  const int top = strip.stripY0, bottom = strip.stripY0 + strip.stripH;
  for (int i = 0; i < list.n; i++) {
    const DrawCmd& c = list.cmds[i];
    if (c.y1 <= top || c.y0 >= bottom) continue;
    switch (c.kind) {
      case 0: rectCore(strip, c.x0, c.y0, c.x1, c.y1, c.color, c.alpha); break;
      case 1: {
        const float* p = list.params + c.param;
        Canvas clipped = strip;
        clipped.clipX0 = c.x0;
        clipped.clipX1 = c.x1;
        ellipseCore(clipped, p[0], p[1], p[2], p[3], c.color, c.alpha);
        break;
      }
      case 2: {
        const float* p = list.params + c.param;
        const int n = (int)p[2];
        Canvas clipped = strip;
        clipped.clipX0 = c.x0;
        clipped.clipX1 = c.x1;
        glowCore(clipped, p[0], p[1], p + 4, p + 4 + n, n, c.color, p[3]);
        break;
      }
      default: break;
    }
  }
  if (list.glitch) glitchRows(strip, list.glitch, list.glitchNow, list.glitchSeed);
}
