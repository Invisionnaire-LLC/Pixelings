#include "events.h"

#include <math.h>
#include <string.h>

#include "font.h"
#include "timing.h"

namespace {

constexpr Rgb BUG_BODY{60, 45, 45};
constexpr Rgb BUG_SPOT{200, 60, 50};
constexpr Rgb SPLAT{140, 210, 90};
constexpr Rgb PAPER{245, 245, 240};
constexpr Rgb CREASE{180, 185, 195};
constexpr Rgb STAR{255, 245, 200};
constexpr Rgb BADGE_GREEN{60, 170, 90};
constexpr Rgb BADGE_TEXT{245, 250, 245};
constexpr Rgb HEART{215, 50, 80};
constexpr Rgb PETAL{250, 140, 190};
constexpr Rgb POLLEN{255, 220, 90};
constexpr Rgb CONFETTI[] = {{255, 230, 90}, {120, 210, 255}, {140, 230, 150}, {250, 120, 190}, {255, 160, 90}};

uint32_t mix(uint32_t a, uint32_t b) {
  uint32_t h = a * 0x9E3779B1u ^ (b * 0x85EBCA6Bu + 0x7F4A7C15u);
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  return h;
}

float span(float p, float a, float b) {
  const float v = (p - a) / (b - a);
  return v < 0 ? 0 : v > 1 ? 1 : v;
}

const char* const BUG_A[] = {".X.X.", "XSXSX", "X.X.X"};
const char* const BUG_B[] = {".X.X.", "XSXSX", ".X.X."};
const Rgb BUG_COLORS[] = {BUG_BODY, BUG_SPOT};
const Palette BUG_PAL{"XS", BUG_COLORS, 2};

const char* const PLANE[] = {"P......", "PPC....", "PPPPPPP", ".PPC..."};
const Rgb PLANE_COLORS[] = {PAPER, CREASE};
const Palette PLANE_PAL{"PC", PLANE_COLORS, 2};

const char* const SMALL_HEART[] = {"X.X", "XXX", ".X."};
const Rgb HEART_COLORS[] = {HEART};
const Palette HEART_PAL{"X", HEART_COLORS, 1};

const char* const FLOWER[] = {".P.", "PYP", ".P."};
const Rgb FLOWER_COLORS[] = {PETAL, POLLEN};
const Palette FLOWER_PAL{"PY", FLOWER_COLORS, 2};

const char* const BADGES[] = {"TESTS PASS", "LGTM", "SHIP IT", "+1", "BUILD OK"};

// The desk prop the scene drew (clawd.ts picks it from deskSince + 1).
int propKind(const SceneState& s) {
  Random rand((s.seedDesk ? s.seedDesk : s.seedSince) + 1);
  const int kinds[] = {0, 1, 2};
  return pick(rand, kinds, 3);
}

void bug(const Pen& pen, const DeskEventNow& e, uint32_t now) {
  const float p = (float)e.t / e.dur;
  if (p < 0.6f) {
    // Crawls in along the desk top from the right, legs scuttling.
    const float x = 100 - 28 * span(p, 0, 0.55f);
    const bool step = (now / 120) % 2;
    pen.sprite(step ? BUG_A : BUG_B, 3, BUG_PAL, x, -18, 2);
  } else {
    // Squished: a splat, and the count goes down.
    const float q = span(p, 0.6f, 1);
    pen.rect(69, -13, 13, 1, SPLAT, 1 - q * 0.6f);
    pen.rect(71, -14, 4, 1, SPLAT, 1 - q * 0.6f);
    pen.rect(78, -14, 2, 1, SPLAT, 1 - q * 0.6f);
    if (q < 0.25f) pen.text(72, -17, "*", 6, SPLAT);
    pen.text(66, -20 - 16 * q, "-1 BUG", 6, SPLAT, 1 - q);
  }
}

void plane(const Pen& pen, const DeskEventNow& e) {
  const float p = (float)e.t / e.dur;
  const float fly = span(p, 0, 0.65f);
  const float x = 1 + (78 + (e.seed % 8)) * fly;
  const float y = -56 + 36 * fly - 8 * sinf(fly * 3.14159f);
  // Fades in at the screen's edge, out once landed.
  const float fade = span(p, 0, 0.08f) * (1 - span(p, 0.85f, 1));
  const Pen at = pen.faded(fade);
  at.sprite(PLANE, 4, PLANE_PAL, x, y, 2);
}

void propMoment(const Pen& pen, const DeskEventNow& e, const SceneState& s, uint32_t now) {
  const float p = (float)e.t / e.dur;
  const int kind = propKind(s);
  if (kind == 0) {
    // The mug's steam turns to hearts.
    for (int i = 0; i < 3; i++) {
      const float q = loopPhase(now, 1400, i * 460);
      pen.faded(1 - q).sprite(SMALL_HEART, 3, HEART_PAL, 24 + i * 3 + q * 3, -26 - q * 24, 2);
    }
  } else if (kind == 1) {
    // The plant blooms.
    const float grow = span(p, 0, 0.3f) * (1 - span(p, 0.85f, 1));
    if (grow > 0) {
      pen.rect(29, -24 - 6 * grow, 1, 6 * grow, Rgb{60, 140, 70});
      pen.faded(grow).sprite(FLOWER, 3, FLOWER_PAL, 26.5f, -36 - 6 * grow + 6, 2);
    }
    if (p > 0.3f && p < 0.85f) {
      const float q = loopPhase(now, 900);
      pen.rect(33 + q * 6, -30 - q * 8, 1, 1, POLLEN, 1 - q);
    }
  } else {
    // The duck quacks.
    if (loopPhase(now, 1000) < 0.7f) pen.text(10, -26, "QUACK!", 5, Rgb{255, 215, 60}, 1 - span(p, 0.85f, 1));
  }
}

void shootingStar(const Pen& pen, const DeskEventNow& e) {
  const float p = (float)e.t / e.dur;
  const float run = span(p, 0, 0.7f);
  const float x = 122 - 128 * run;
  const float y = -57 + 12 * run;
  for (int i = 0; i < 6; i++) {
    const float tx = x + i * 3.5f, ty = y - i * 0.35f;
    if (tx < 116 && tx > 1) pen.rect(tx, ty, 3, 1.5f, STAR, (1 - i / 6.0f) * (1 - span(p, 0.7f, 1)));
  }
  if (run > 0.95f && p < 0.9f) pen.text(0, -40, "*", 6, STAR, 1 - span(p, 0.7f, 0.9f));
}

void badge(const Pen& pen, const DeskEventNow& e) {
  const float p = (float)e.t / e.dur;
  const char* label = BADGES[e.seed % (sizeof BADGES / sizeof BADGES[0])];
  const float w = textWidth(label, 5) + 4;
  const float pop = span(p, 0, 0.1f);
  const float y = -55 - 2 * pop + (p < 0.1f ? 0 : 1 * sinf(p * 12));
  const float x = 52 - w / 2;
  const float a = 1 - span(p, 0.8f, 1);
  pen.rect(x, y, w, 7, BADGE_GREEN, a);
  pen.text(x + 2, y + 6, label, 5, BADGE_TEXT, a);
  if (p > 0.1f && p < 0.6f) {
    const float q = span(p, 0.1f, 0.6f);
    pen.rect(x - 3, y - 2 - 3 * q, 1, 1, STAR, 1 - q);
    pen.rect(x + w + 2, y - 1 - 4 * q, 1, 1, STAR, 1 - q);
  }
}

}  // namespace

uint32_t deskEventDuration(DeskEvent kind) {
  switch (kind) {
    case DeskEvent::Bug: return 6000;
    case DeskEvent::Plane: return 4500;
    case DeskEvent::Stretch: return 2500;
    case DeskEvent::Prop: return 4000;
    case DeskEvent::ShootingStar: return 2000;
    case DeskEvent::Badge: return 3000;
    default: return 0;
  }
}

DeskEventNow deskEventAt(const SceneState& s, uint32_t now) {
  DeskEventNow none;
  if (s.mode != Mode::Working) return none;
  const uint32_t ago = now - s.since;
  const uint32_t slot = ago / DESK_EVENT_SLOT_MS;
  if (slot == 0) return none;
  Random r(mix(s.seedSince ^ 0xE7E7E7u, slot));
  if (r.next() > 0.6f) return none;
  const DeskEvent kind = (DeskEvent)(1 + (int)(r.next() * ((int)DeskEvent::Count - 1)) % ((int)DeskEvent::Count - 1));
  const uint32_t dur = deskEventDuration(kind);
  const uint32_t start = (uint32_t)(r.next() * (DESK_EVENT_SLOT_MS - dur));
  const uint32_t into = ago % DESK_EVENT_SLOT_MS;
  if (into < start || into >= start + dur) return none;
  DeskEventNow e;
  e.kind = kind;
  e.t = into - start;
  e.dur = dur;
  e.seed = (uint32_t)(r.next() * 1000);
  return e;
}

void drawDeskEvent(const Pen& pen, const DeskEventNow& e, const SceneState& s, uint32_t now) {
  switch (e.kind) {
    case DeskEvent::Bug: bug(pen, e, now); break;
    case DeskEvent::Plane: plane(pen, e); break;
    case DeskEvent::Prop: propMoment(pen, e, s, now); break;
    case DeskEvent::ShootingStar: shootingStar(pen, e); break;
    case DeskEvent::Badge: badge(pen, e); break;
    default: break;
  }
}

bool celebrating(const SceneState& s, uint32_t now) {
  return s.mode == Mode::Waiting && s.from == Mode::Working && s.ask == Ask::None && now - s.since < CELEBRATE_MS;
}

void drawCelebration(const Pen& pen, uint32_t t, uint32_t now) {
  (void)now;
  const float p = (float)t / CELEBRATE_MS;
  // Confetti bursts from the laptop and falls.
  for (int i = 0; i < 22; i++) {
    const float angle = -1.57f + (i - 11) * 0.12f;
    const float speed = 34 + (i * 37 % 17);
    const float tt = p * 2.2f;
    const float x = 52 + cosf(angle) * speed * tt;
    float y = -24 + sinf(angle) * speed * tt + 26 * tt * tt;
    if (y > -1) y = -1;
    if (x < 1 || x > 118 || y < -56) continue;
    pen.rect(x, y, 1.5f, i % 3 ? 1 : 2, CONFETTI[i % 5], 1 - span(p, 0.75f, 1));
  }
  // DONE! pops up over the desk.
  const float pop = span(p, 0, 0.12f);
  const float size = 5 + 2 * pop;
  const float w = textWidth("DONE!", size);
  pen.text(60 - w / 2, -46 - 3 * pop, "DONE!", size, Rgb{255, 230, 90}, 1 - span(p, 0.8f, 1));
}
