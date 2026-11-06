// clawd.ts's "Effects" section.
#include "effects.h"

#include "scene.h"

// Three flickering frames of one flame: r is its edge, o its middle, y its core.
static const char* const FLAME[3][7] = {
    {"..r..", "..rr.", ".ror.", ".rorr", "royor", "ryyyr", ".ryr."},
    {".r...", ".rr..", ".ror.", "rroor", "royor", "ryyor", ".ryr."},
    {"...r.", "..r..", ".rro.", "roor.", "royyr", "royyr", ".ryr."},
};
static const Rgb FIRE_COLORS[] = {{230, 60, 30}, COLOR_FLAME_MID, {255, 225, 100}};
static const Palette FIRE_PALETTE{"roy", FIRE_COLORS, 3};

// The flames at each heat level: each base's centre and the flame's size.
struct FlameSpot {
  float x, y;
  int size;
};
static const FlameSpot FLAMES_2[] = {{66, -24, 2}};
static const FlameSpot FLAMES_3[] = {{38, -24, 2}, {52.5f, -24, 1}, {67, -24, 2}};
static const FlameSpot FLAMES_4[] = {{37.5f, -24, 3}, {52.5f, -24, 1}, {67.5f, -24, 3}, {20.5f, -12, 3},
                                     {30, -12, 2},    {101, -12, 2},   {19.5f, -1, 1},  {100.5f, -1, 1}};
struct FlameLevel {
  const FlameSpot* spots;
  int n;
};
static const FlameLevel FLAMES[] = {{nullptr, 0}, {nullptr, 0}, {FLAMES_2, 1}, {FLAMES_3, 3}, {FLAMES_4, 8}};

static const char* const GLYPHS[] = {"{ }", "( )", "</>", "=>", ";", "//", "01", "#", "[ ]", "&&", "++", "fn"};

static void flame(const Pen& pen, const FlameSpot& spot, uint32_t now, int i) {
  const float width = 5.0f * spot.size;
  const float height = 7.0f * spot.size;
  int frame = (int)(loopPhase(now, FLICKER_MS * 3, i * 137) * 3);
  if (frame > 2) frame = 2;
  pen.sprite(FLAME[frame], 7, FIRE_PALETTE, spot.x - width / 2, spot.y - height, spot.size);
}

// Puffs rising off the lid's corners and drifting outward; more and darker
// as it heats.
static void smoke(const Pen& pen, int level, uint32_t now, const Rgb* color) {
  if (level == 0) return;
  struct Puff {
    float x, dx;
  };
  static const Puff PUFFS[] = {{63, 7}, {38, -7}, {66, 10}, {35, -10}, {61, 4}};
  static const float fadeKeys[] = {0, 0.2f, 1};
  static const float fade[] = {0, 0.75f, 0};
  const int count = level + 1;
  const float size = level >= 3 ? 5 : 4;
  const Rgb tint = color ? *color : level >= 3 ? COLOR_SMOKE_DARK : COLOR_SMOKE;
  for (int i = 0; i < count && i < 5; i++) {
    const float t = loopPhase(now, SMOKE_MS, (uint32_t)(i * SMOKE_MS / count));
    const Vec drift[] = {{0, 0}, {PUFFS[i].dx, -20}};
    pen.at(keyedVec(t, nullptr, drift, 2)).rect(PUFFS[i].x, -26, size, size, tint, keyed(t, fadeKeys, fade, 3));
  }
}

static void embers(const Pen& pen, int level, uint32_t now) {
  const int count = level >= 4 ? 6 : level >= 3 ? 3 : 0;
  static const float fade[] = {1, 1, 0};
  for (int i = 0; i < count; i++) {
    const float t = loopPhase(now, 1600, (uint32_t)(i * 1600 / count));
    const Vec rise[] = {{0, 0}, {i % 2 == 0 ? 4.0f : -4.0f, -20}};
    pen.at(keyedVec(t, nullptr, rise, 2)).rect(40 + ((i * 37) % 28), -26, 1.5f, 1.5f, COLOR_EMBER, keyed(t, nullptr, fade, 3));
  }
}

void fire(const Pen& pen, int level, uint32_t now, bool doused, uint32_t dousedAgo, bool station) {
  if (level < 0) level = 0;
  if (level > 4) level = 4;

  // A flickering orange glow around the desk when it is ablaze.
  if (level >= 4 && !doused) {
    static const float flicker[] = {0.6f, 1, 0.7f, 0.95f};
    static const float ks[] = {1, 0.85f, 0.7f, 0.55f, 0.4f};
    float rx[5], ry[5];
    for (int i = 0; i < 5; i++) {
      rx[i] = 62 * ks[i];
      ry[i] = 30 * ks[i];
    }
    const float groupOpacity = keyed(loopPhase(now, 700), nullptr, flicker, 4) * pen.alpha / 255.0f;
    pen.c.glowEllipses(pen.x + 58, pen.y - 20, rx, ry, 5, COLOR_FLAME_MID, 0.04f * groupOpacity);
  }

  const FlameLevel& lv = FLAMES[level];
  const bool burning = (lv.n > 0 || level >= 3) && !(doused && dousedAgo >= DOUSE_MS);
  if (burning) {
    // While doused the flames die down and sink as the foam lands.
    const float p = doused ? oncePos(dousedAgo, DOUSE_MS) : 0;
    const Pen flames = pen.at(0, 5 * p).faded(1 - p);
    for (int i = 0; i < lv.n; i++) {
      if (station && (lv.spots[i].x < STATION_X0 || lv.spots[i].x > STATION_X1)) continue;
      flame(flames, lv.spots[i], now, i);
    }
    embers(flames, level, now);
  }

  if (doused) {
    smoke(pen, 3, now, &COLOR_STEAM);
  } else {
    smoke(pen, level, now, nullptr);
  }
}

void code(const Pen& pen, uint32_t now, Random& rand) {
  struct Fly {
    float x, dx;
  };
  static const Fly FLIES[] = {{30, -6}, {64, 6}, {30, -8}};
  static const float fadeKeys[] = {0, 0.15f, 0.7f, 1};
  static const float fade[] = {0, 1, 1, 0};
  for (int i = 0; i < 3; i++) {
    const char* glyph = pick(rand, GLYPHS, 12);
    const float t = loopPhase(now, 2100, i * 700);
    const Vec fly[] = {{0, 0}, {FLIES[i].dx, -14}};
    pen.at(keyedVec(t, nullptr, fly, 2)).text(FLIES[i].x, -24, glyph, 6, COLOR_CODE, keyed(t, fadeKeys, fade, 4));
  }
}

void spray(const Pen& pen, uint32_t now, float spotX) {
  static const bool on[] = {true, true, true, true, true, true, true, false, false, false};
  if (!flipOn(on, 10, 2000, now)) return;
  // From the nozzle, which spraying() draws.
  const float x = spotX - 19;
  const float y = -SPOT_SPRAY.top * U + 5;
  static const float fade[] = {0.95f, 0.9f, 0};
  for (int i = 0; i < 7; i++) {
    const float t = loopPhase(now, 500, (uint32_t)(i * 500 / 7));
    const Vec fly[] = {{0, 0}, {62 - x, -27 - y + ((i % 3) - 1) * 3.0f}};
    pen.at(keyedVec(t, nullptr, fly, 2)).rect(x, y, 3, 3, COLOR_FOAM, keyed(t, nullptr, fade, 3));
  }
}

void foam(const Pen& pen, uint32_t ago) {
  static const float keys[] = {0, 0.4f, 1};
  static const float appear[] = {0, 0, 1};
  const float opacity = keyed(oncePos(ago, 1600), keys, appear, 3);
  if (opacity <= 0) return;
  static const float blobs[][4] = {{40, -27, 5, 3}, {45, -28, 6, 4}, {51, -27, 5, 3},
                                   {56, -28, 6, 4}, {62, -27, 4, 3}, {43, -25, 20, 2}};
  const Pen faded = pen.faded(opacity);
  for (const auto& b : blobs) faded.rect(b[0], b[1], b[2], b[3], COLOR_FOAM);
}
