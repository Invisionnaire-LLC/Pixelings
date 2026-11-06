// Clawd and his poses: clawd.ts's "Clawd" section, one function each.
#include "clawd.h"

#include "meter.h"

// ---- Sprite ----

static const char* const HAT[] = {"...hhhhh...", "...hhhhh...", "...bbbbb...", ".hhhhhhhhh."};
static const char* const HEAD[] = {"..XXXXXXX..", "..XXXXXXX..", "..XXXXXXX.."};
// The body below the arms' row; the arms are drawn separately.
static const char* const TORSO[] = {"..XXXXXXX..", "..XXXXXXX..", "..XXXXXXX.."};
static const char* const LEGS[] = {"..X.X.X.X..", "..X...X...."};

static const Rgb HAT_COLORS[] = {COLOR_HAT, COLOR_HAT_BAND};
static const Palette HAT_PALETTE{"hb", HAT_COLORS, 2};
// Not const: setClawdBody() repaints him.
static Rgb BODY_COLORS[] = {COLOR_BODY};
static const Palette BODY_PALETTE{"X", BODY_COLORS, 1};

static const char* const BULB[] = {".YYY.", "YYYYY", "YYYYY", "YYYYY", ".YYY.", ".GGG.", "..G.."};
static const Rgb BULB_COLORS[] = {COLOR_BULB, {160, 160, 160}};
static const Palette BULB_PALETTE{"YG", BULB_COLORS, 2};

static const char* const EXTINGUISHER[] = {".KKK.", ".SKS.", "RRRRR", "RRRRR", "RWWWR",
                                           "RWWWR", "RRRRR", "RRRRR", ".DDD."};
static const Rgb EXT_COLORS[] = {COLOR_BLACK, {190, 190, 200}, {220, 40, 40}, COLOR_BUBBLE, {150, 20, 20}};
static const Palette EXT_PALETTE{"KSRWD", EXT_COLORS, 5};

// Each look as the eye's offset and height within its pixel.
struct EyeShape {
  float dx, dy, height;
};
static EyeShape eyeShape(Eyes eyes) {
  switch (eyes) {
    case Eyes::Down: return {0, 1, 2};
    case Eyes::Up: return {0, 0, 2};
    case Eyes::Left: return {-1, 0, 3};
    case Eyes::Half: return {0, 1.5f, 1.5f};
    case Eyes::Closed: return {0, 2, 1};
    case Eyes::Open:
    default: return {0, 0, 3};
  }
}

static void drawEyes(const Pen& pen, Eyes eyes) {
  const EyeShape s = eyeShape(eyes);
  static const int cols[] = {3, 7};
  for (int col : cols) pen.rect(col * U + s.dx, 2 * U + s.dy, U, s.height, COLOR_EYE);
}

void setClawdBody(Rgb body) { BODY_COLORS[0] = body; }
Rgb clawdBody() { return BODY_COLORS[0]; }

static void arm(const Pen& pen, bool left) { pen.rect(left ? 0 : 9 * U, 3 * U, 2 * U, U, BODY_COLORS[0]); }

void drawClawd(const Pen& pen, const Pose& pose) {
  pen.sprite(HAT, 4, HAT_PALETTE, 0, -4 * U, U);
  pen.sprite(HEAD, 3, BODY_PALETTE, 0, 0, U);
  if (pose.eyesVisible) drawEyes(pen.at(pose.lookDx, 0), pose.eyes);
  pen.sprite(TORSO, 3, BODY_PALETTE, 0, 3 * U, U);
  arm(pen.at(0, pose.leftArmDy), true);
  arm(pen.at(0, pose.rightArmDy), false);
  if (pose.feet) pen.sprite(LEGS, 2, BODY_PALETTE, 0, 6 * U, U);
}

// Eyes that shut for a moment once a `period`, at `shut` of the way through.
static bool eyesOpenAt(uint32_t now, uint32_t period = BLINK_MS, float shut = 0.96f) {
  return loopPhase(now, period) < shut;
}

Doze dozeStage(uint32_t ago) {
  if (ago >= SLEEP_MS) return Doze::Asleep;
  if (ago >= DROWSY_MS) return Doze::Drowsy;
  return Doze::Awake;
}

// ---- Poses ----

// Idle: breathing, glancing left and right, and hopping now and then.
void idling(const Pen& pen, uint32_t now) {
  static const float hopKeys[] = {0, 0.9f, 0.95f, 0.98f, 1};
  static const Vec hop[] = {{0, 0}, {0, 0}, {0, -6}, {0, 0}, {0, 0}};
  static const float glanceKeys[] = {0, 0.3f, 0.45f, 0.7f, 0.85f};
  static const Vec glance[] = {{0, 0}, {-3, 0}, {0, 0}, {3, 0}, {0, 0}};
  static const Vec breath[] = {{0, 0}, {0, 1}};

  const Pen hopped = pen.at(keyedVec(loopPhase(now, HOP_MS), hopKeys, hop, 5));
  const Pen breathing = hopped.at(keyedVec(loopPhase(now, BREATH_MS), nullptr, breath, 2, true));
  Pose pose;
  pose.eyesVisible = eyesOpenAt(now);
  pose.lookDx = keyedVec(loopPhase(now, GLANCE_MS), glanceKeys, glance, 5, true).x;
  drawClawd(breathing, pose);
}

// Typing behind the laptop: arms tapping, the screen lighting his face. Looks
// up at you, or gets an idea, at two beats of the loop picked per stretch.
void typing(const Pen& pen, uint32_t now, int level, int glanceAt, int ideaAt, bool stretch, bool lookAside) {
  const uint32_t tap = level >= 4 ? TAP_MS / 2 : TAP_MS;
  const uint32_t period = BEATS * BEAT_MS;
  int beat = (int)(loopPhase(now, period) * BEATS);
  if (beat >= BEATS) beat = BEATS - 1;
  const bool glancing = beat == glanceAt || beat == glanceAt + 1;
  const bool idea = beat == ideaAt || beat == ideaAt + 1;
  static const Vec bob[] = {{0, 0}, {0, 1}};
  static const Vec press[] = {{0, 0}, {0, -2}};

  const Pen body = pen.at(keyedVec(loopPhase(now, tap * 4), nullptr, bob, 2, true));
  Pose pose;
  pose.eyes = glancing ? Eyes::Open : idea ? Eyes::Up : Eyes::Down;
  pose.eyesVisible = eyesOpenAt(now);
  pose.leftArmDy = keyedVec(loopPhase(now, tap * 2), nullptr, press, 2, true).y;
  pose.rightArmDy = keyedVec(loopPhase(now, tap * 2, tap), nullptr, press, 2, true).y;
  if (stretch) {
    // Arms up to his eyes, eyes shut, a long breath.
    pose.leftArmDy = pose.rightArmDy = -2 * U;
    pose.eyes = Eyes::Closed;
  } else if (lookAside) {
    pose.eyes = Eyes::Open;
    pose.lookDx = 1;
  }
  drawClawd(stretch ? pen.at(0, -1) : body, pose);
  if (stretch) pen.text(36, -12, "~", 5, COLOR_DREAM);

  // The screen's glow on his face.
  static const float glowValues[] = {0.08f, 0.18f, 0.08f};
  body.rect(2 * U, 0, 7 * U, 3 * U, COLOR_GLOW, keyed(loopPhase(now, 2600), nullptr, glowValues, 3));

  if (idea) {
    pen.sprite(BULB, 7, BULB_PALETTE, 35, -15, 1);
    pen.rect(33, -14, 1, 1, COLOR_BULB);
    pen.rect(42, -14, 1, 1, COLOR_BULB);
    pen.rect(37.5f, -17, 1, 1, COLOR_BULB);
  }
  sweat(pen, level, now);
}

// Leaning out from behind the laptop, looking at you: waving, wondering (?)
// or making a point (...).
void peeking(const Pen& pen, uint32_t now, int level, Gesture gesture, bool landed) {
  static const Vec breath[] = {{0, 0}, {0, 1}};
  static const Vec wave[] = {{0, -3}, {0, 0}, {0, -3}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}};
  static const bool shownFor[] = {false, false, true, true, true, true, false, false};

  const Pen body = pen.at(keyedVec(loopPhase(now, BREATH_MS), nullptr, breath, 2, true));
  Pose pose;
  pose.eyesVisible = eyesOpenAt(now, 3500);
  if (gesture == Gesture::Wave) pose.rightArmDy = keyedVec(loopPhase(now, 4000), nullptr, wave, 8, true).y;
  if (gesture == Gesture::Alert) {
    // Both arms going, in turn, fast.
    pose.leftArmDy = loopPhase(now, 500) < 0.5f ? -3 : 0;
    pose.rightArmDy = loopPhase(now, 500) < 0.5f ? 0 : -3;
  }
  drawClawd(body, pose);
  if (gesture == Gesture::Alert && landed) {
    const float pulse = 0.7f + 0.3f * (loopPhase(now, 600) < 0.5f ? 1 : 0);
    pen.rect(34, -16, 10, 13, Rgb{255, 130, 100}, pulse);
    pen.rect(35, -4, 2, 2, Rgb{255, 130, 100}, pulse);
    pen.text(36, -5, "!", 10, COLOR_EYE);
  }

  if (landed && (gesture == Gesture::Question || gesture == Gesture::Dots) && flipOn(shownFor, 8, 4000, now)) {
    if (gesture == Gesture::Question) {
      pen.text(36, -4, "?", 10, COLOR_BUBBLE);
    } else {
      // A speech bubble with three dots pulsing in turn.
      pen.rect(34, -13, 15, 8, COLOR_BUBBLE);
      pen.rect(35, -6, 2, 2, COLOR_BUBBLE);
      static const float pulse[] = {0.3f, 1, 0.3f};
      const float xs[] = {37, 41, 45};
      for (int i = 0; i < 3; i++)
        pen.rect(xs[i], -10, 2, 2, COLOR_EYE, keyed(loopPhase(now, 1200, i * 400), nullptr, pulse, 3));
    }
  }
  sweat(pen, level, now);
}

// Heavy-lidded and nodding off, a stray z now and then.
void drowsy(const Pen& pen, uint32_t now) {
  static const float nodKeys[] = {0, 0.6f, 0.85f, 1};
  static const Vec nod[] = {{0, 0}, {0, 0}, {0, 2}, {0, 0}};
  static const float zShown[] = {0, 0, 1, 1, 0};

  const Pen body = pen.at(keyedVec(loopPhase(now, 3200), nodKeys, nod, 4));
  Pose pose;
  pose.eyes = Eyes::Half;
  pose.eyesVisible = eyesOpenAt(now, 3200, 0.8f);
  drawClawd(body, pose);
  body.text(35, -2, "z", 6, COLOR_DREAM, keyedDiscrete(loopPhase(now, 3200), nullptr, zShown, 5));
}

// Asleep, breathing slowly, Zzz drifting off his head.
void sleeping(const Pen& pen, uint32_t now) {
  static const Vec breathe[] = {{0, 0}, {0, 1}, {0, 0}};
  static const float zKeys[] = {0, 0.2f, 0.7f, 1};
  static const float zFade[] = {0, 1, 1, 0};
  static const Vec drift[] = {{0, 0}, {10, -16}};
  static const char* const Z[] = {"z", "z", "Z"};

  Pose pose;
  pose.eyes = Eyes::Closed;
  pose.feet = false;
  drawClawd(pen.at(keyedVec(loopPhase(now, 3000), nullptr, breathe, 3)), pose);
  for (int i = 0; i < 3; i++) {
    const float t = loopPhase(now, 3000, i * 1000);
    pen.at(keyedVec(t, nullptr, drift, 2)).text(32, 3, Z[i], 6 + 2 * i, COLOR_DREAM, keyed(t, zKeys, zFade, 4));
  }
}

// On the floor right of the desk with the extinguisher, braced against it.
void spraying(const Pen& pen, uint32_t now) {
  static const Vec shake[] = {{0, 0}, {1, 0}};
  const Pen body = pen.at(keyedVec(loopPhase(now, 120), nullptr, shake, 2, true));
  Pose pose;
  pose.eyes = Eyes::Left;
  pose.eyesVisible = eyesOpenAt(now);
  drawClawd(body, pose);
  body.sprite(EXTINGUISHER, 9, EXT_PALETTE, -10, 6, 2);
  body.rect(-15, 6, 9, 2, COLOR_BLACK);
  body.rect(-18, 5, 4, 4, COLOR_BLACK);
}

// Sweat running down his head when it gets hot; two drops when it is ablaze.
void sweat(const Pen& pen, int level, uint32_t now) {
  if (level < 3) return;
  static const Vec run[] = {{0, 0}, {0, 6}};
  static const float fade[] = {1, 1, 0};
  auto drop = [&](float x, uint32_t phase) {
    const float t = loopPhase(now, 1400, phase);
    pen.at(keyedVec(t, nullptr, run, 2)).rect(x, 3, 2, 3, COLOR_SWEAT, keyed(t, nullptr, fade, 3));
  };
  drop(5, 0);
  if (level >= 4) drop(26, 700);
}

Vec moveFrom(const Spot& from, const Spot& to, uint32_t ago, uint32_t delay) {
  const uint32_t dur = delay + MOVE_MS;
  if ((from.x == to.x && from.top == to.top) || ago >= dur) return Vec{0, 0};
  const float dx = from.x - to.x;
  const float dy = (float)(to.top - from.top) * U;
  const float hold = (float)delay / dur;
  const float keys[] = {0, hold, (hold + 1) / 2, 1};
  const Vec values[] = {{dx, dy}, {dx, dy}, {dx / 2, dy / 2 - 2 * U}, {0, 0}};
  return keyedVec(oncePos(ago, dur), keys, values, 4);
}

void contextBar(const Pen& pen, int pct, uint32_t now) {
  const int p = pct < 0 ? 0 : pct > 100 ? 100 : pct;
  Rgb col = meterHeatColor((float)p);
  if (heat(p) >= 4) col = loopPhase(now, 700) < 0.5f ? METER_BLAZE : METER_HOT;
  // Over the hat's brim (columns 1-9), a gap above its crown.
  const float x = U, y = -4 * U - 5, w = 9 * U, h = 2;
  pen.rect(x - 0.5f, y - 0.5f, w + 1, h + 1, COLOR_BLACK);
  pen.rect(x, y, w, h, col, 0.22f);
  pen.rect(x, y, w * p / 100.0f, h, col);
}
