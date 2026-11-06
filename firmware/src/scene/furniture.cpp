// clawd.ts's "Furniture" section.
#include "furniture.h"

#include "scene.h"

// The glowing logo on the back of the laptop's lid.
static const char* const LOGO[] = {"O.O.O", ".OOO.", "OOOOO", ".OOO.", "O.O.O"};
static const Rgb LOGO_COLORS[] = {COLOR_BODY};
static const Palette LOGO_PALETTE{"O", LOGO_COLORS, 1};

struct Prop {
  const char* const* rows;
  int nRows;
  Palette palette;
};

static const char* const MUG[] = {"WWWWW..", "WCCCW..", "WWWWWWW", "WOOOW.W",
                                  "WWWWW.W", "WWWWWWW", "WWWWW..", ".WWW..."};
static const Rgb MUG_COLORS[] = {{235, 235, 235}, {110, 70, 40}, COLOR_BODY};
static const char* const PLANT[] = {"..G.G..", ".GgGgG.", "GgG.GgG", ".GGgGG.", "..gGg..",
                                    "TTTTTTT", ".TtTTT.", ".TTTTT.", "..TTT.."};
static const Rgb PLANT_COLORS[] = {{90, 180, 90}, {60, 140, 70}, {190, 100, 60}, {220, 140, 95}};
static const char* const DUCK[] = {"...YYY...", "..YYYYY..", ".OOYKYY..", "..YYYYY..",
                                   "...YYY..Y", ".YYYYYYYY", "YYYYYYYYY", ".YYYYYYY."};
static const Rgb DUCK_COLORS[] = {{255, 215, 60}, {255, 140, 40}, COLOR_BLACK};

static const Prop PROPS[] = {
    {MUG, 8, {"WCO", MUG_COLORS, 3}},
    {PLANT, 9, {"GgTt", PLANT_COLORS, 4}},
    {DUCK, 8, {"YOK", DUCK_COLORS, 3}},
};

void desk(const Pen& pen) {
  pen.rect(15, -12, 90, 3, COLOR_WOOD);
  pen.rect(15, -12, 90, 1, COLOR_WOOD_LIGHT);
  pen.rect(15, -10, 90, 1, COLOR_WOOD_DARK);
  pen.rect(18, -9, 3, 9, COLOR_WOOD_DARK);
  pen.rect(99, -9, 3, 9, COLOR_WOOD_DARK);
}

void longDesk(const Pen& pen, float x0, float x1) {
  const float w = x1 - x0;
  pen.rect(x0, -12, w, 3, COLOR_WOOD);
  pen.rect(x0, -12, w, 1, COLOR_WOOD_LIGHT);
  pen.rect(x0, -10, w, 1, COLOR_WOOD_DARK);
  pen.rect(x0 + 3, -9, 3, 9, COLOR_WOOD_DARK);
  pen.rect(x1 - 6, -9, 3, 9, COLOR_WOOD_DARK);
}

void laptop(const Pen& pen, uint32_t now) {
  static const float pulse[] = {0.55f, 1, 0.55f};
  pen.rect(37, -13, 31, 1, COLOR_BASE);
  pen.rect(39, -24, 27, 11, COLOR_LID_EDGE);
  pen.rect(40, -23, 25, 10, COLOR_LID);
  pen.faded(keyed(loopPhase(now, 2400), nullptr, pulse, 3)).sprite(LOGO, 5, LOGO_PALETTE, 50, -21, 1);
}

void prop(const Pen& pen, uint32_t deskSeed, uint32_t now) {
  Random rand(deskSeed + 1);
  const int kind = pick(rand, (const int[]){0, 1, 2}, 3);
  const Prop& p = PROPS[kind];
  int width = 0;
  while (p.rows[0][width] != '\0') width++;
  const float x = 33 - width;
  const float y = -12 - p.nRows;
  pen.sprite(p.rows, p.nRows, p.palette, x, y, 1);

  if (kind == 0) {
    // Steam off the mug.
    static const float fade[] = {0, 0.8f, 0};
    static const Vec rise[] = {{0, 0}, {1, -5}};
    const float dxs[] = {1, 3};
    for (int i = 0; i < 2; i++) {
      const float t = loopPhase(now, 2000, i * 1000);
      pen.at(keyedVec(t, nullptr, rise, 2)).rect(x + dxs[i], y - 4, 1, 3, COLOR_STEAM, keyed(t, nullptr, fade, 3));
    }
  }
}
