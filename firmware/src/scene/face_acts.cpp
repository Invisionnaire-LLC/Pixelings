// The acts: each sets FaceParams for a moment `t` ms (fraction `p`) into it.
// Written as small storyboards: what the eyes, mouth and extras do over time.
#include <math.h>
#include <stdio.h>

#include "face.h"
#include "timing.h"

namespace {

struct ActInfo {
  const char* name;
  uint32_t dur;
};

const ActInfo ACTS[] = {
    {"look-around", 9000}, {"tongue", 4000},    {"wink", 3000},       {"surprised", 3000}, {"derp", 4000},
    {"suspicious", 4500},  {"heart-eyes", 4500}, {"star-struck", 4000}, {"dizzy", 4000},     {"yawn", 4500},
    {"sneeze", 3500},      {"whistle", 5000},   {"cool", 5500},       {"laugh", 4000},     {"angry", 3500},
    {"pout", 4000},        {"fly-chase", 6000}, {"peekaboo", 4000},   {"thinking", 4500},  {"disguise", 5000},
    {"kiss", 3000},        {"money-eyes", 3000}, {"glitch", 2000},    {"nervous", 4000},   {"dozing", 5000},
    {"proud", 3500},       {"confused", 4000},  {"bounce", 3000},     {"boop", FACE_BOOP_MS}, {"attention", 2400},
    {"sleep", 6000},
};
static_assert(sizeof(ACTS) / sizeof(ACTS[0]) == (size_t)Act::Count, "one entry per act");

// Piecewise-linear through keys (p, value).
float keys(float p, const float* ps, const float* vs, int n) { return keyed(p, ps, vs, n); }

float ease(float p) { return p * p * (3 - 2 * p); }
float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
// 0 → 1 over [a, b] of p.
float span(float p, float a, float b) { return clamp01((p - a) / (b - a)); }

void both(FaceParams& f, EyeShape s) {
  f.left.shape = s;
  f.right.shape = s;
}

}  // namespace

const char* actName(Act act) { return ACTS[(int)act].name; }
uint32_t actDuration(Act act) { return ACTS[(int)act].dur; }

// Sets `f` for `act`, `t` ms in. The life layer is applied afterwards by the
// caller where the act leaves blinks / gaze to it.
void playAct(Act act, FaceParams& f, uint32_t t, const FaceCtx& c) {
  const float p = clamp01((float)t / actDuration(act));
  const uint32_t now = c.now;
  f.t = p;
  switch (act) {
    case Act::LookAround: break;

    case Act::Tongue:
      both(f, EyeShape::Caret);
      f.mouth = Mouth::Tongue;
      f.faceY = loopPhase(now, 700) < 0.5f ? 0 : -6;
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Wink:
      if (p >= 0.15f && p < 0.85f) f.right.shape = EyeShape::Smile;
      f.mouth = Mouth::Smile;
      f.mouthX = 8;
      f.extras = X_BLUSH;
      f.lifeBlink = false;
      break;

    case Act::Surprised: {
      both(f, EyeShape::Wide);
      const float pop = oncePos(t, 250);
      f.left.w = f.right.w = 48 + 12 * pop;
      f.left.h = f.right.h = 72 + 28 * pop;
      f.mouth = Mouth::O;
      f.mouthOpen = 0.4f + pop;
      f.faceY = -16 * (1 - span(p, 0.05f, 0.25f)) * pop;
      f.extras = X_EXCLAIM;
      f.lifeBlink = f.lifeGaze = false;
      break;
    }

    case Act::Derp: {
      const float flip = loopPhase(now, 800) < 0.5f ? 1 : -1;
      f.left.x = 36;
      f.left.y = -20 * flip;
      f.right.x = -36;
      f.right.y = 20 * flip;
      f.mouth = Mouth::SideTongue;
      f.lifeGaze = false;
      break;
    }

    case Act::Suspicious: {
      static const float ps[] = {0, 0.5f, 1};
      static const float xs[] = {-40, 40, -40};
      const float dx = keys(p, ps, xs, 3);
      f.left.open = f.right.open = 0.42f;
      f.left.slant = f.right.slant = 0.4f;
      f.left.x = f.right.x = dx;
      f.mouth = Mouth::Flat;
      f.mouthX = dx / 2;
      f.lifeGaze = false;
      break;
    }

    case Act::HeartEyes: {
      both(f, EyeShape::Heart);
      const float beat = loopPhase(now, 700);
      f.left.scale = f.right.scale = beat < 0.15f ? 1.25f : 1;
      f.mouth = Mouth::Smile;
      f.extras = X_HEARTS | X_BLUSH;
      f.lifeBlink = f.lifeGaze = false;
      break;
    }

    case Act::StarStruck:
      both(f, EyeShape::Star);
      f.left.scale = loopPhase(now, 500) < 0.5f ? 1.1f : 0.9f;
      f.right.scale = loopPhase(now, 500) < 0.5f ? 0.9f : 1.1f;
      f.mouth = Mouth::Grin;
      f.extras = X_SPARKLES;
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Dizzy:
      both(f, EyeShape::Spiral);
      f.faceX = 14 * sinf(now / 110.0f);
      f.faceY = 6 * sinf(now / 170.0f);
      f.mouth = Mouth::Wavy;
      f.extras = X_ORBIT;
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Yawn: {
      static const float ps[] = {0, 0.3f, 0.7f, 1};
      static const float opens[] = {1, 0.15f, 0.08f, 1};
      static const float mouths[] = {0.2f, 1.5f, 1.5f, 0.1f};
      f.left.open = f.right.open = keys(p, ps, opens, 4);
      f.left.slant = f.right.slant = -0.3f;
      f.mouth = p < 0.95f ? Mouth::O : Mouth::None;
      f.mouthOpen = keys(p, ps, mouths, 4);
      f.faceY = -10 * span(p, 0, 0.3f) * (1 - span(p, 0.7f, 1));
      if (p > 0.45f && p < 0.9f) f.extras = X_TEARS;
      f.t = span(p, 0.45f, 0.9f) * 0.4f;
      f.lifeBlink = f.lifeGaze = false;
      break;
    }

    case Act::Sneeze: {
      // "ah... ah..." squinting and tipping back, then CHOO and a jolt.
      if (p < 0.55f) {
        const float build = span(p, 0, 0.55f);
        f.left.open = f.right.open = 1 - 0.75f * build;
        f.left.slant = f.right.slant = -0.4f * build;
        f.mouth = Mouth::O;
        f.mouthOpen = 0.2f + 0.8f * build;
        f.faceY = -16 * build;
        f.text = build > 0.5f ? "AH..AH.." : "AH..";
      } else if (p < 0.75f) {
        both(f, EyeShape::Cross);
        f.mouth = Mouth::Laugh;
        f.mouthOpen = 0.6f;
        f.faceY = 20;
        f.faceX = (loopPhase(now, 80) < 0.5f ? -6 : 6);
        f.extras = X_DROPLETS;
        f.t = span(p, 0.55f, 0.75f);
        f.text = "CHOO!";
      } else {
        f.mouth = Mouth::Flat;
        f.left.open = f.right.open = 0.7f;
      }
      f.lifeBlink = f.lifeGaze = false;
      break;
    }

    case Act::Whistle:
      f.left.x = f.right.x = 20;
      f.left.y = f.right.y = -18;
      f.left.open = f.right.open = 0.85f;
      f.mouth = Mouth::Whistle;
      f.mouthX = 28;
      f.extras = X_NOTES;
      f.lifeGaze = false;
      break;

    case Act::Cool: {
      // The shades drop in, bounce once and stay: deal with it.
      static const float ps[] = {0, 0.22f, 0.3f, 0.36f, 1};
      static const float ys[] = {0, 1.0f, 0.93f, 1.0f, 1.0f};
      f.shades = keys(p, ps, ys, 5);
      f.extras = X_SHADES;
      f.mouth = p > 0.3f ? Mouth::Smile : Mouth::Flat;
      f.mouthX = 20;
      if (p > 0.45f) f.text = "DEAL WITH IT";
      f.lifeGaze = false;
      break;
    }

    case Act::Laugh:
      both(f, EyeShape::Caret);
      f.mouth = Mouth::Laugh;
      f.mouthOpen = 0.6f + 0.4f * fabsf(sinf(now / 90.0f));
      f.faceY = -10 * fabsf(sinf(now / 140.0f));
      f.extras = X_TEARS;
      f.t = 0.15f + 0.2f * p;
      f.text = "HAHA";
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Angry:
      f.left.slant = f.right.slant = 1;
      f.left.open = f.right.open = 0.72f;
      f.mouth = Mouth::Teeth;
      f.faceX = loopPhase(now, 90) < 0.5f ? -4 : 4;
      f.extras = X_VEIN | X_STEAM;
      f.lifeGaze = false;
      break;

    case Act::Pout:
      f.left.slant = f.right.slant = -0.7f;
      f.left.open = f.right.open = 0.78f;
      f.left.y = f.right.y = 8;
      f.mouth = Mouth::Frown;
      if (p > 0.45f) {
        f.extras = X_TEARS;
        f.t = span(p, 0.45f, 1) * 0.5f;
      }
      f.lifeGaze = false;
      break;

    case Act::FlyChase: {
      // A fly buzzes about; his eyes follow it; it lands on his nose; he goes
      // cross-eyed; it flies off.
      const float tt = now / 1000.0f;
      float fx = 240 + 170 * sinf(tt * 1.7f) * (1 - span(p, 0.6f, 0.7f));
      float fy = 150 + 80 * sinf(tt * 2.9f + 1) * (1 - span(p, 0.6f, 0.7f));
      if (p >= 0.7f && p < 0.88f) {
        fx = 244;
        fy = 262;
      } else if (p >= 0.88f) {
        const float away = span(p, 0.88f, 1);
        fx = 244 + 200 * away;
        fy = 262 - 240 * away;
      } else if (p >= 0.6f) {
        const float in = span(p, 0.6f, 0.7f);
        fx = fx + (244 - fx) * in;
        fy = fy + (262 - fy) * in;
      }
      f.flyX = fx;
      f.flyY = fy;
      f.extras = X_FLY;
      if (p >= 0.7f && p < 0.88f) {
        f.left.x = 30;
        f.right.x = -30;
        f.left.y = f.right.y = 12;
      } else {
        const float gx = (fx - 240) / 5, gy = (fy - FACE_EYE_Y) / 6;
        f.left.x = f.right.x = gx < -30 ? -30 : gx > 30 ? 30 : gx;
        f.left.y = f.right.y = gy < -24 ? -24 : gy > 24 ? 24 : gy;
      }
      f.mouth = p >= 0.7f && p < 0.88f ? Mouth::O : Mouth::None;
      f.mouthOpen = 0.3f;
      f.lifeGaze = false;
      break;
    }

    case Act::Peekaboo:
      if (p < 0.2f) {
        f.left.open = f.right.open = 1 - span(p, 0, 0.2f);
      } else if (p < 0.6f) {
        both(f, EyeShape::Hidden);
      } else if (p < 0.8f) {
        both(f, EyeShape::Wide);
        f.left.w = f.right.w = 60;
        f.left.h = f.right.h = 96;
        f.mouth = Mouth::O;
        f.mouthOpen = 1;
        f.faceY = -16 * (1 - span(p, 0.6f, 0.7f));
        f.text = "BOO!";
      } else {
        both(f, EyeShape::Caret);
        f.mouth = Mouth::Laugh;
        f.mouthOpen = 0.5f;
      }
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Thinking:
      f.left.x = f.right.x = -24;
      f.left.y = f.right.y = -24;
      f.left.open = f.right.open = 0.9f;
      f.mouth = Mouth::Flat;
      f.mouthX = 20;
      f.extras = X_THOUGHT;
      if (p > 0.8f) {
        both(f, EyeShape::Wide);
        f.left.x = f.right.x = f.left.y = f.right.y = 0;
        f.extras |= X_EXCLAIM;
        f.mouth = Mouth::Smile;
        f.mouthX = 0;
      }
      f.lifeGaze = false;
      break;

    case Act::Disguise: {
      f.shades = span(p, 0, 0.15f);
      f.extras = X_SHADES | X_MUSTACHE;
      f.faceX = 10 * sinf(now / 300.0f);
      f.text = p > 0.3f ? "NOT CLAWD" : nullptr;
      f.lifeGaze = false;
      break;
    }

    case Act::Kiss:
      both(f, EyeShape::Smile);
      f.mouth = Mouth::Pucker;
      f.extras = X_HEARTS | X_BLUSH;
      f.faceY = -4 * span(p, 0, 0.3f);
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::MoneyEyes:
      both(f, EyeShape::Dollar);
      f.left.scale = f.right.scale = loopPhase(now, 300) < 0.5f ? 1 : 1.1f;
      f.mouth = Mouth::Grin;
      f.extras = X_SPARKLES;
      f.text = c.costText ? c.costText : "KA-CHING";
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Glitch: {
      // Static. His eyes jump about between glitched shapes.
      Random r((uint32_t)(now / 90) * 2654435761u ^ c.seed);
      f.left.x = (r.next() - 0.5f) * 60;
      f.right.x = (r.next() - 0.5f) * 60;
      f.left.y = (r.next() - 0.5f) * 30;
      if (r.next() < 0.3f) both(f, EyeShape::Cross);
      f.glitch = (uint8_t)(1 + 3 * fabsf(sinf(p * 3.14159f)));
      f.mouth = Mouth::Flat;
      f.mouthX = (r.next() - 0.5f) * 40;
      f.lifeBlink = f.lifeGaze = false;
      break;
    }

    case Act::Nervous: {
      const int slot = (int)(now / 280);
      Random r((uint32_t)slot * 2246822519u ^ c.seed);
      const float dart = (r.next() < 0.5f ? -1 : 1) * (14 + r.next() * 18);
      f.left.x = f.right.x = dart;
      f.left.open = f.right.open = 0.9f;
      f.left.slant = f.right.slant = -0.3f;
      f.mouth = Mouth::Wavy;
      f.faceX = loopPhase(now, 70) < 0.5f ? -2 : 2;
      f.extras = X_SWEAT;
      f.lifeGaze = false;
      break;
    }

    case Act::Dozing:
      if (p < 0.62f) {
        const float droop = span(p, 0, 0.6f);
        f.left.open = f.right.open = 1 - 0.92f * droop;
        f.faceY = 18 * droop + 4 * sinf(now / 300.0f);
        if (droop > 0.6f) f.extras = X_ZZZ;
      } else if (p < 0.75f) {
        both(f, EyeShape::Wide);
        f.left.w = f.right.w = 60;
        f.left.h = f.right.h = 96;
        f.faceY = -14;
        f.extras = X_EXCLAIM;
      }
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Proud:
      both(f, EyeShape::Caret);
      f.faceY = -12;
      f.mouth = Mouth::Smile;
      f.extras = X_SPARKLES;
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Confused:
      f.left.open = 0.6f;
      f.left.y = -10;
      f.left.slant = -0.3f;
      f.right.h = 84;
      f.right.y = 10;
      f.mouth = Mouth::Wavy;
      f.mouthX = 12;
      f.extras = X_QUESTION;
      f.lifeGaze = false;
      break;

    case Act::Bounce: {
      // Squash and stretch: two hops.
      static const float ps[] = {0, 0.15f, 0.3f, 0.4f, 0.55f, 0.7f, 0.8f, 1};
      static const float ys[] = {0, -44, 0, 6, -24, 0, 4, 0};
      static const float hs[] = {1, 1.15f, 1, 0.75f, 1.1f, 1, 0.85f, 1};
      f.faceY = keys(p, ps, ys, 8);
      const float stretch = keys(p, ps, hs, 8);
      f.left.h = f.right.h = 72 * stretch;
      f.left.w = f.right.w = 48 * (2 - stretch);
      f.mouth = Mouth::Smile;
      f.lifeGaze = false;
      break;
    }

    case Act::Boop:
      both(f, EyeShape::Squint);
      f.mouth = Mouth::Cat;
      f.extras = X_BLUSH;
      f.faceY = 10 * (1 - span(p, 0, 0.25f)) - 6 * sinf(p * 6.28f);
      f.text = "HEHE";
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Attention: {
      both(f, EyeShape::Wide);
      f.left.slant = f.right.slant = -0.4f;
      f.left.w = f.right.w = 56;
      f.left.h = f.right.h = 84;
      f.mouth = Mouth::O;
      f.mouthOpen = 0.3f;
      f.faceY = loopPhase(now, 600) < 0.5f ? 0 : -10;
      f.extras = X_EXCLAIM;
      f.text = c.ask == Ask::Question ? "QUESTION FOR YOU" : "NEEDS YOU";
      f.lifeGaze = false;
      break;
    }

    case Act::Sleep:
      both(f, EyeShape::Line);
      f.mouth = Mouth::O;
      f.mouthOpen = 0.15f + 0.1f * sinf(now / 600.0f);
      f.faceY = 6 + 4 * sinf(now / 900.0f);
      f.extras = X_ZZZ | X_SNOT;
      f.lifeBlink = f.lifeGaze = false;
      break;

    case Act::Count: break;
  }
}

// ---- Quirks ----

namespace {
const char* const QUIRK_NAMES[] = {
    "none",  "brow-raise", "unimpressed", "smirk",  "look-up", "puff",       "squish", "lean", "big-eyes",
    "hum",   "awkward",    "sparkle",     "wobble", "cross-eyed", "sniff",   "blank",  "hop",
};
static_assert(sizeof(QUIRK_NAMES) / sizeof(QUIRK_NAMES[0]) == (size_t)Quirk::Count, "one name per quirk");

// Ramps in and out over QUIRK_EASE_MS so it eases off the calm face.
constexpr uint32_t QUIRK_EASE_MS = 180;
}  // namespace

const char* quirkName(Quirk q) { return QUIRK_NAMES[(int)q]; }

// Lays quirk `q` over the calm face `f` (the life layer comes after).
void playQuirk(const QuirkBeat& q, FaceParams& f, const FaceCtx& c) {
  const float in = clamp01((float)q.t / QUIRK_EASE_MS);
  const float out = clamp01((float)(q.dur - q.t) / QUIRK_EASE_MS);
  const float e = ease(in < out ? in : out);
  const float a = q.amount;
  const float s = q.flip ? -1 : 1;
  const bool on = e > 0.5f;
  const float p = clamp01((float)q.t / q.dur);
  // The eye on the quirk's side, and the other one.
  Eye& near = q.flip ? f.right : f.left;
  Eye& far = q.flip ? f.left : f.right;
  switch (q.quirk) {
    case Quirk::None:
    case Quirk::Count: break;

    case Quirk::BrowRaise:  // "hm?": one eye up and tall, the other narrowed
      near.y -= 16 * e * a;
      near.h += 14 * e;
      far.open = 1 - 0.4f * e;
      far.slant = 0.3f * e;
      if (on) f.mouth = Mouth::Flat;
      f.mouthX = 12 * s * e;
      break;

    case Quirk::Unimpressed:
      f.left.open = f.right.open = 1 - 0.5f * e * a;
      if (on) f.mouth = Mouth::Flat;
      f.lifeGaze = false;
      break;

    case Quirk::Smirk:
      if (on) f.mouth = Mouth::Smile;
      f.mouthX = 30 * s * e * a;
      near.open = 1 - 0.3f * e;
      near.slant = 0.2f * e;
      break;

    case Quirk::LookUp:
      f.left.y -= 28 * e * a;
      f.right.y -= 28 * e * a;
      f.left.x += 12 * s * e;
      f.right.x += 12 * s * e;
      if (on) f.mouth = Mouth::Flat;
      f.mouthX = 14 * s * e;
      f.lifeGaze = false;
      break;

    case Quirk::Puff:  // cheeks full of air
      if (on) f.mouth = Mouth::Pucker;
      f.left.x -= 10 * e * a;
      f.right.x += 10 * e * a;
      f.left.h -= 12 * e;
      f.right.h -= 12 * e;
      if (on) f.extras |= X_BLUSH;
      break;

    case Quirk::Squish:  // a happy scrunch
      f.left.w += 14 * e * a;
      f.right.w += 14 * e * a;
      f.left.h -= 32 * e * a;
      f.right.h -= 32 * e * a;
      if (on) f.mouth = Mouth::Cat;
      break;

    case Quirk::Lean:  // leans in to look at you
      f.faceX += 36 * s * e * a;
      f.faceY += 8 * e;
      f.left.x += 10 * s * e;
      f.right.x += 10 * s * e;
      if (on) f.mouth = Mouth::Smile;
      break;

    case Quirk::BigEyes:
      if (on) both(f, EyeShape::Wide);
      f.left.w += 8 * e * a;
      f.right.w += 8 * e * a;
      f.left.h += 18 * e * a;
      f.right.h += 18 * e * a;
      if (on) f.mouth = Mouth::O;
      f.mouthOpen = 0.35f;
      break;

    case Quirk::Hum:  // eyes shut, content, a little tune
      if (on) {
        both(f, EyeShape::Smile);
        f.mouth = Mouth::Flat;
        f.extras |= X_NOTES;
      }
      f.faceX += 8 * sinf(q.t / 260.0f) * e;
      f.lifeBlink = false;
      break;

    case Quirk::Awkward:  // looks away, a bead of sweat
      f.left.x += 18 * s * e * a;
      f.right.x += 18 * s * e * a;
      if (on) {
        f.mouth = Mouth::Wavy;
        f.extras |= X_SWEAT;
      }
      f.lifeGaze = false;
      break;

    case Quirk::Sparkle:
      if (on) {
        both(f, EyeShape::Caret);
        f.mouth = Mouth::Grin;
        f.extras |= X_SPARKLES;
      }
      f.lifeBlink = false;
      break;

    case Quirk::Wobble:  // a jelly shiver
      f.faceX += 10 * sinf(p * 6.2832f * 5) * e * a;
      f.left.h -= 6 * e;
      f.right.h -= 6 * e;
      if (on) f.mouth = Mouth::Wavy;
      break;

    case Quirk::CrossEyed:
      f.left.x += 22 * e * a;
      f.right.x -= 22 * e * a;
      if (on) f.mouth = Mouth::O;
      f.mouthOpen = 0.25f;
      f.lifeGaze = false;
      break;

    case Quirk::Sniff:  // sniffs the air
      f.faceY -= (loopPhase(c.now, 320) < 0.5f ? 0 : 6) * e;
      f.left.y -= 8 * e;
      f.right.y -= 8 * e;
      if (on) f.mouth = Mouth::Cat;
      break;

    case Quirk::Blank:  // "..."
      if (on) {
        both(f, EyeShape::Dot);
        f.mouth = Mouth::Flat;
        f.text = "...";
      }
      f.lifeGaze = f.lifeBlink = false;
      break;

    case Quirk::Hop:
      f.faceY -= 30 * sinf(p * 3.1416f) * a;
      if (on) {
        both(f, EyeShape::Caret);
        f.mouth = Mouth::Smile;
      }
      break;
  }
}
