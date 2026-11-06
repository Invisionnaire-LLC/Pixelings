#include "screen.h"

#include <math.h>
#include <stdio.h>

#include "clawd.h"
#include "font.h"
#include "furniture.h"
#include "pen.h"
#include "timing.h"

static constexpr int SCREEN_SIZE = 480;
// The rows the scene can touch: from where the desk starts its drop-in (84
// CSS px above the ground: 60 of drop over a 24 px lid) down to just under
// the ground.
static constexpr int REGION_Y0 = LAYOUT_GROUND_Y - 84 * LAYOUT_SCALE;
static constexpr int REGION_Y1 = LAYOUT_GROUND_Y + 2 * LAYOUT_SCALE;
static constexpr uint8_t BRIGHT = 200;
static constexpr uint8_t DIM = 40;

bool faceShowing(const SceneState& state, uint32_t now) {
  if (state.mode != Mode::Idle && state.mode != Mode::Waiting) return false;
  return now - state.since >= FACE_AFTER_MS;
}

static bool swapped(const ScreenInput& in, uint32_t now) {
  return in.senses.keyed && now - in.senses.keyAt < PEEK_MS;
}

// Every thread at the desk is quiet (not working) and has been for
// FACE_AFTER_MS: the face can come up.
static bool allQuiet(const ScreenInput& in, uint32_t now) {
  if (in.threads <= 1) return faceShowing(in.scene, now);
  for (int i = 0; i < in.threads && i < SCREEN_THREADS; i++)
    if (!faceShowing(in.desk[i], now)) return false;
  return true;
}

// When the last thread's quiet stretch began.
static uint32_t quietSince(const ScreenInput& in) {
  if (in.threads <= 1) return in.scene.since;
  uint32_t latest = in.desk[0].since;
  for (int i = 1; i < in.threads && i < SCREEN_THREADS; i++)
    if ((int32_t)(in.desk[i].since - latest) > 0) latest = in.desk[i].since;
  return latest;
}

bool faceUp(const ScreenInput& in, uint32_t now) {
  return (in.senses.faceHeld || allQuiet(in, now)) != swapped(in, now);
}

// Since the face came up: after the quiet stretch's first 30 s, or when the
// power button or KEY brought it up.
static uint32_t faceAgoOf(const ScreenInput& in, uint32_t now) {
  if (!allQuiet(in, now)) return now - (in.senses.faceHeld ? in.senses.faceHeldAt : in.senses.keyAt);
  return now - quietSince(in) - FACE_AFTER_MS;
}

void screenRows(const ScreenInput& in, uint32_t now, int* y0, int* y1) {
  if (in.updating >= 0 || in.threads > 1 || faceUp(in, now)) {
    *y0 = 0;
    *y1 = SCREEN_SIZE;
  } else {
    *y0 = REGION_Y0;
    *y1 = REGION_Y1;
  }
}

void screenRows(const SceneState& state, uint32_t now, int* y0, int* y1) {
  ScreenInput in;
  in.scene = state;
  screenRows(in, now, y0, y1);
}

FaceCtx faceContext(const ScreenInput& in, uint32_t now) {
  FaceCtx ctx;
  ctx.now = now;
  ctx.faceAgo = faceAgoOf(in, now);
  ctx.seed = in.scene.seedSince;
  ctx.pct = in.scene.pct;
  ctx.from = in.scene.from;
  ctx.ask = in.scene.ask;
  ctx.todMin = meterTodMin(in.meter, now);
  ctx.senses = in.senses;
  return ctx;
}

// At night a face still asking for you after this long dims (it keeps
// asking, just not at full brightness all night).
static constexpr uint32_t NIGHT_ASK_DIM_MS = 2u * 60u * 1000u;

Vec burnInShift(uint32_t now) {
  Random r((now / BURN_IN_STEP_MS) * 2654435761u ^ 0xB0B1u);
  const int x = (int)(r.next() * 3) - 1;
  const int y = (int)(r.next() * 3) - 1;
  return Vec{(float)(2 * (x > 1 ? 1 : x)), (float)(2 * (y > 1 ? 1 : y))};
}

static uint8_t level(const ScreenInput& in, uint8_t b) {
  static const uint8_t pct[] = {100, 60, 30};
  return (uint8_t)(b * pct[in.senses.brightness % 3] / 100);
}

static uint8_t brightnessFor(const ScreenInput& in, uint32_t now);

uint8_t screenBrightness(const ScreenInput& in, uint32_t now) { return level(in, brightnessFor(in, now)); }

static uint8_t brightnessFor(const ScreenInput& in, uint32_t now) {
  if (!faceUp(in, now)) return BRIGHT;
  const FaceCtx ctx = faceContext(in, now);
  const Act act = faceDirector(ctx).act;
  if (act == Act::Sleep || faceDeepAsleep(ctx)) return DIM;
  const bool night = ctx.todMin >= 0 && (ctx.todMin >= 22 * 60 || ctx.todMin < 6 * 60);
  if (act == Act::Attention && night && ctx.faceAgo >= NIGHT_ASK_DIM_MS) return DIM;
  return BRIGHT;
}

// Several threads at one table: a station each, side by side, the same
// ground line, at 3x for two and 2x for three (a sprite pixel still a whole
// 9 or 6 device pixels); one long desk under them all, and each thread's
// name under its place.
static void drawThreads(Canvas& strip, const ScreenInput& in, uint32_t now, Vec shift) {
  const int n = in.threads < SCREEN_THREADS ? in.threads : SCREEN_THREADS;
  const float scale = n == 2 ? 3.0f : 2.0f;
  const float stationW = (STATION_X1 - STATION_X0) * scale;
  const int left = (int)((SCREEN_SIZE - n * stationW) / 2);
  const int ground = LAYOUT_GROUND_Y + (int)shift.y;

  for (int i = 0; i < n; i++) {
    const int x0 = left + (int)(i * stationW) + (int)shift.x;
    Canvas scene = strip;
    scene.originX = x0 - (int)(STATION_X0 * scale);
    scene.originY = ground;
    scene.scale = scale;
    scene.clipX0 = x0;
    scene.clipX1 = x0 + (int)stationW;
    scene.overflowCount = 0;
    drawScene(scene, in.desk[i], now, &in.senses, true);
    strip.overflowCount += scene.overflowCount;
    if (in.names[i][0] != '\0') {
      // Upper case: the pixel font has no lower case.
      char tag[16];
      int k = 0;
      for (; k < 14 && in.names[i][k]; k++) {
        const char ch = in.names[i][k];
        tag[k] = ch >= 'a' && ch <= 'z' ? (char)(ch - 32) : ch;
      }
      tag[k] = '\0';
      const float w = textWidth(tag, 14);
      drawText(strip, (int)(x0 + stationW / 2 - w / 2), ground + 26, tag, 14, Rgb{140, 140, 136});
    }
  }

  // The table, in station 0's scene units, a little past both ends: drawn
  // over the Clawds as each scene draws its own desk over him (his legs go
  // behind it); nothing on it reaches into its top.
  Canvas table = strip;
  table.originX = left - (int)(STATION_X0 * scale) + (int)shift.x;
  table.originY = ground;
  table.scale = scale;
  table.overflowCount = 0;
  const Pen tablePen{table, 0, 0};
  longDesk(tablePen, STATION_X0 - 4, STATION_X0 + n * (STATION_X1 - STATION_X0) + 2);
}

// How far around him a tap still counts as on him, in device pixels.
static constexpr int TAP_REACH = 40;

bool tapOnClawd(const ScreenInput& in, uint32_t now, int x, int y) {
  if (faceUp(in, now)) return true;
  // At a shared desk they sit close together: any tap is on someone.
  if (in.threads > 1) return true;
  const Spot& spot = spotOf(in.scene.mode);
  const Vec shift = burnInShift(now);
  const float left = LAYOUT_ORIGIN_X + shift.x + (spot.x + cameraX(in.scene, now)) * LAYOUT_SCALE;
  // 11 sprite pixels wide; his hat 4 over the top of his body.
  const float right = left + 11 * U * LAYOUT_SCALE;
  const float top = LAYOUT_GROUND_Y + shift.y - (spot.top + 4) * U * LAYOUT_SCALE;
  const float bottom = LAYOUT_GROUND_Y + shift.y;
  return x >= left - TAP_REACH && x <= right + TAP_REACH && y >= top - TAP_REACH && y <= bottom + TAP_REACH;
}

// Upper case (the pixel font has none lower), at most `max` characters.
static void upper(const char* text, char* out, int max) {
  int k = 0;
  for (; k < max && text[k]; k++) {
    const char ch = text[k];
    out[k] = ch >= 'a' && ch <= 'z' ? (char)(ch - 32) : ch;
  }
  out[k] = '\0';
}

// Over the desk, with one Clawd: whose he is (his agent's title), and with
// Pixelings' others, which of them he is ("2/5") with a red "!" when someone
// he is not asks you something.
static void drawHeader(Canvas& strip, const ScreenInput& in, Vec shift) {
  if (in.title[0] != '\0') {
    char tag[24];
    upper(in.title, tag, 22);
    const float w = textWidth(tag, 21);
    drawText(strip, (int)(240 - w / 2 + shift.x), 64 + (int)shift.y, tag, 21, Rgb{170, 170, 166});
  }
  if (in.agents > 1) {
    char count[16];
    snprintf(count, sizeof count, "%d/%d", in.place + 1, in.agents);
    const bool othersAsk = in.asking > (in.scene.ask != Ask::None ? 1 : 0);
    const float w = textWidth(count, 14) + (othersAsk ? textWidth(" !", 14) : 0);
    const int x = (int)(240 - w / 2 + shift.x);
    drawText(strip, x, 92 + (int)shift.y, count, 14, Rgb{110, 110, 106});
    if (othersAsk) drawText(strip, x + (int)textWidth(count, 14), 92 + (int)shift.y, " !", 14, Rgb{235, 70, 60});
  }
}

// A firmware update arriving: just that, and how far it has got.
static void drawUpdating(Canvas& strip, int percent) {
  const char* title = "UPDATING";
  drawText(strip, (int)(240 - textWidth(title, 28) / 2), 216, title, 28, COLOR_BODY);
  strip.fillRect(80, 240, 320, 24, METER_COOL, 45);
  strip.fillRect(80, 240, 320.0f * percent / 100, 24, METER_COOL);
  char pct[8];
  snprintf(pct, sizeof pct, "%d%%", percent);
  drawText(strip, (int)(240 - textWidth(pct, 21) / 2), 300, pct, 21, METER_COOL);
}

void drawScreen(Canvas& strip, const ScreenInput& in, uint32_t now) {
  // As a rect, so a recording canvas records it too.
  strip.fillRect(0, (float)strip.stripY0, (float)strip.width, (float)strip.stripH, COLOR_BACKGROUND);
  if (in.updating >= 0) {
    drawUpdating(strip, in.updating > 100 ? 100 : in.updating);
    return;
  }

  const bool face = faceUp(in, now);
  // Under a risen face nothing else shows; skip drawing it.
  const uint32_t faceAgo = face ? faceAgoOf(in, now) : 0;
  const bool covered = face && faceAgo >= FACE_RISE_MS;

  // Strips the scene cannot reach skip it (no FPU on the C6: even rejecting
  // every rect costs).
  const bool sceneHere = strip.stripY0 + strip.stripH > REGION_Y0 && strip.stripY0 < REGION_Y1;
  const Vec shift = burnInShift(now);
  if (!covered && in.threads > 1) {
    drawThreads(strip, in, now, shift);
  } else if (!covered) {
    drawHeader(strip, in, shift);
  }
  if (!covered && in.threads <= 1 && sceneHere) {
    Canvas scene = strip;
    scene.originX = LAYOUT_ORIGIN_X + (int)shift.x;
    scene.originY = LAYOUT_GROUND_Y + (int)shift.y;
    scene.scale = LAYOUT_SCALE;
    scene.overflowCount = 0;
    drawScene(scene, in.scene, now, &in.senses);
    strip.overflowCount += scene.overflowCount;
  }

  if (!face) return;

  // The face slides up from the bottom, then comes alive.
  const float p = oncePos(faceAgo, FACE_RISE_MS);
  const float eased = 1 - (1 - p) * (1 - p);
  Canvas canvas = strip;
  canvas.originX = 0;
  canvas.originY = (int)(SCREEN_SIZE * (1 - eased));
  canvas.scale = 1;
  canvas.overflowCount = 0;
  const FaceCtx ctx = faceContext(in, now);
  if (faceDeepAsleep(ctx)) {
    // Long asleep: dark, just a small dim z wandering slowly about.
    canvas.fillRect(0, 0, SCREEN_SIZE, SCREEN_SIZE, Rgb{0, 0, 0});
    const float x = 240 + 160 * sinf(now / 23000.0f), y = 250 + 140 * sinf(now / 31000.0f + 1);
    drawText(canvas, (float)(int)x, (float)(int)y, "z", 21, COLOR_DREAM, 150);
    drawText(canvas, (float)(int)(x + 22), (float)(int)(y - 20), "z", 14, COLOR_DREAM, 110);
    strip.overflowCount += canvas.overflowCount;
    return;
  }
  setClawdBody(in.scene.body);
  canvas.fillRect(0, 0, SCREEN_SIZE, SCREEN_SIZE, in.scene.body);
  const FaceParams f = faceFrame(ctx);
  drawFaceParams(canvas, f, now);
  if (strip.record != nullptr) {
    strip.record->glitch = f.glitch;
    strip.record->glitchNow = now;
    strip.record->glitchSeed = in.scene.seedSince;
  } else {
    glitchRows(strip, f.glitch, now, in.scene.seedSince);
  }
  strip.overflowCount += canvas.overflowCount;
}

void drawScreen(Canvas& strip, const SceneState& state, uint32_t now) {
  ScreenInput in;
  in.scene = state;
  drawScreen(strip, in, now);
}
