// The director and the life layer: which act plays when, and the blinks,
// glances and breathing that keep the face alive between and under acts.
// Everything is a pure function of (seed, time), so a frame can be redrawn
// at any moment and tests can replay any second of it.
#include <math.h>

#include "face.h"
#include "timing.h"

void playAct(Act act, FaceParams& f, uint32_t t, const FaceCtx& c);
void playQuirk(const QuirkBeat& q, FaceParams& f, const FaceCtx& c);

namespace {

uint32_t mix(uint32_t a, uint32_t b) {
  uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  return h;
}

// ---- Mood ----

enum Tag : uint8_t { HAPPY = 1, BORED = 2, SLEEPY = 4, NERVOUS = 8, RARE = 16 };

uint8_t tagsOf(Act a) {
  switch (a) {
    case Act::Tongue:
    case Act::Wink:
    case Act::HeartEyes:
    case Act::StarStruck:
    case Act::Laugh:
    case Act::Kiss:
    case Act::Proud:
    case Act::Bounce: return HAPPY;
    case Act::Suspicious:
    case Act::Whistle:
    case Act::Pout:
    case Act::FlyChase:
    case Act::Thinking:
    case Act::Disguise: return BORED;
    case Act::Yawn:
    case Act::Dozing: return SLEEPY | BORED;
    case Act::Nervous:
    case Act::Angry: return NERVOUS;
    case Act::MoneyEyes:
    case Act::Glitch:
    case Act::Dizzy: return RARE;
    default: return 0;
  }
}

bool isNight(int todMin) { return todMin >= 0 && (todMin >= 22 * 60 || todMin < 6 * 60); }

float weightOf(Act a, const FaceCtx& c, uint32_t atFaceAgo) {
  const uint8_t tags = tagsOf(a);
  const float happy = (c.from == Mode::Working && atFaceAgo < 120000) ? 1.0f : 0.2f;
  const float bored = fminf(1.0f, atFaceAgo / 600000.0f);
  const float night = isNight(c.todMin) ? 1.0f : 0.0f;
  const float anxious = c.pct >= 80 ? 1.0f : c.pct >= 70 ? 0.5f : 0.0f;
  float w = 1;
  if (tags & HAPPY) w += 2 * happy;
  if (tags & BORED) w += 2 * bored;
  if (tags & SLEEPY) w += 3 * night;
  if (tags & NERVOUS) w = 0.25f + 6 * anxious;
  if (tags & RARE) w = 0.4f;
  return w;
}

// ---- Life ----

constexpr uint32_t BLINK_SLOT = 400;
constexpr uint32_t BLINK_MS = 140;
constexpr uint32_t GAZE_SLOT = 1500;
constexpr uint32_t GAZE_MOVE = 90;

// How open the eyes are this moment, blinks considered.
float blinkOpen(uint32_t now, uint32_t seed) {
  const uint32_t slot = now / BLINK_SLOT;
  float open = 1;
  for (uint32_t k = slot >= 2 ? slot - 2 : 0; k <= slot; k++) {
    Random r(mix(seed ^ 0xB11CB11Cu, k));
    if (r.next() >= 0.1f) continue;
    const uint32_t start = k * BLINK_SLOT + (uint32_t)(r.next() * BLINK_SLOT);
    const bool twice = r.next() < 0.2f;
    for (int i = 0; i < (twice ? 2 : 1); i++) {
      const uint32_t s = start + i * 260;
      if (now >= s && now < s + BLINK_MS) {
        const float p = (float)(now - s) / BLINK_MS;
        const float o = fabsf(p - 0.5f) * 2;
        if (o < open) open = o;
      }
    }
  }
  return open;
}

Vec gazeTarget(uint32_t slot, uint32_t seed) {
  Random r(mix(seed ^ 0x6A2E6A2Eu, slot));
  if (r.next() < 0.45f) return Vec{0, 0};
  return Vec{(r.next() - 0.5f) * 36, (r.next() - 0.5f) * 20};
}

Vec gazeAt(uint32_t now, uint32_t seed) {
  const uint32_t slot = now / GAZE_SLOT;
  const Vec to = gazeTarget(slot, seed);
  const uint32_t into = now % GAZE_SLOT;
  if (into >= GAZE_MOVE || slot == 0) return to;
  const Vec from = gazeTarget(slot - 1, seed);
  const float p = (float)into / GAZE_MOVE;
  return Vec{from.x + (to.x - from.x) * p, from.y + (to.y - from.y) * p};
}

void applyLife(FaceParams& f, const FaceCtx& c) {
  if (f.lifeBlink) {
    const float o = blinkOpen(c.now, c.seed);
    f.left.open *= o;
    f.right.open *= o;
  }
  if (f.lifeGaze) {
    const Vec g = gazeAt(c.now, c.seed);
    // Tilting the board pulls his eyes toward the low side.
    const float tx = c.senses.tiltX * 30, ty = c.senses.tiltY * 22;
    f.left.x += g.x + tx;
    f.right.x += g.x + tx;
    f.left.y += g.y + ty;
    f.right.y += g.y + ty;
  }
  // Breathing: a slow 4 px bob.
  f.faceY += loopPhase(c.now, 3600) < 0.5f ? 0 : 4;
}

}  // namespace

// ---- Director ----

namespace {
// Weighted draws without replacement, the mood taken at the bag's start.
// `prev` (may be null) is the bag before: position i also avoids the acts
// at prev[i+1..], so no act comes back within FACE_BAG of itself even where
// two bags meet (the pool has room: 27 acts, at most 15 excluded).
void dealBag(const FaceCtx& c, uint32_t bag, const Act* prev, Act out[FACE_BAG]) {
  const uint32_t atAgo = bag * FACE_BAG * FACE_BEAT_MS;
  const int n = ACT_POOL_LAST - ACT_POOL_FIRST + 1;
  float weights[ACT_POOL_LAST - ACT_POOL_FIRST + 1];
  for (int i = 0; i < n; i++) weights[i] = weightOf((Act)(ACT_POOL_FIRST + i), c, atAgo);
  Random r(mix(c.seed ^ 0xBA6BA6u, bag));
  for (int k = 0; k < FACE_BAG; k++) {
    float w[ACT_POOL_LAST - ACT_POOL_FIRST + 1];
    for (int i = 0; i < n; i++) w[i] = weights[i];
    if (prev != nullptr)
      for (int j = k + 1; j < FACE_BAG; j++) w[(int)prev[j] - ACT_POOL_FIRST] = 0;
    float total = 0;
    for (int i = 0; i < n; i++) total += w[i];
    float pick = r.next() * total;
    int chosen = -1;
    for (int i = 0; i < n; i++) {
      if (w[i] <= 0) continue;
      chosen = i;
      if (pick < w[i]) break;
      pick -= w[i];
    }
    out[k] = (Act)(ACT_POOL_FIRST + chosen);
    weights[chosen] = 0;
  }
}

// The bag chain for one mood, cached: the face asks for the same or the
// next bag every frame, so dealing is once per bag, not per frame.
struct BagCache {
  bool valid = false;
  uint32_t seed = 0;
  Mode from = Mode::Idle;
  int anxious = 0;
  bool night = false;
  uint32_t bag = 0;
  Act acts[FACE_BAG];
};
BagCache cache;
}  // namespace

void faceBag(const FaceCtx& c, uint32_t bag, Act out[FACE_BAG]) {
  const int anxious = c.pct >= 80 ? 2 : c.pct >= 70 ? 1 : 0;
  const bool night = isNight(c.todMin);
  const bool same = cache.valid && cache.seed == c.seed && cache.from == c.from && cache.anxious == anxious &&
                    cache.night == night && cache.bag <= bag;
  uint32_t at = 0;
  Act acts[FACE_BAG];
  if (same) {
    at = cache.bag;
    for (int i = 0; i < FACE_BAG; i++) acts[i] = cache.acts[i];
  } else {
    dealBag(c, 0, nullptr, acts);
  }
  while (at < bag) {
    Act next[FACE_BAG];
    dealBag(c, at + 1, acts, next);
    for (int i = 0; i < FACE_BAG; i++) acts[i] = next[i];
    at++;
  }
  cache.valid = true;
  cache.seed = c.seed;
  cache.from = c.from;
  cache.anxious = anxious;
  cache.night = night;
  cache.bag = bag;
  for (int i = 0; i < FACE_BAG; i++) {
    cache.acts[i] = acts[i];
    out[i] = acts[i];
  }
}

namespace {
uint32_t sleepAfter(const FaceCtx& c) { return isNight(c.todMin) ? FACE_SLEEP_NIGHT_MS : FACE_SLEEP_MS; }

// How long he had been left alone at board time `at` (<= now): since the
// quiet stretch began, or since he was last touched or shaken before `at`.
uint32_t aloneAt(const FaceCtx& c, uint32_t at) {
  const uint32_t back = c.now - at;
  const uint32_t stretch = c.faceAgo + FACE_AFTER_MS;
  uint32_t alone = stretch > back ? stretch - back : 0;
  if (c.senses.tapped && (int32_t)(at - c.senses.tapAt) >= 0 && at - c.senses.tapAt < alone) alone = at - c.senses.tapAt;
  if (c.senses.shaken && (int32_t)(at - c.senses.shakeAt) >= 0 && at - c.senses.shakeAt < alone)
    alone = at - c.senses.shakeAt;
  return alone;
}

// Touched (`at`) while asleep: he starts awake.
bool startled(const FaceCtx& c, uint32_t at) { return aloneAt(c, at - 1) >= sleepAfter(c); }
}  // namespace

bool faceAsleep(const FaceCtx& c) { return aloneAt(c, c.now) >= sleepAfter(c); }
bool faceDeepAsleep(const FaceCtx& c) { return aloneAt(c, c.now) >= sleepAfter(c) + FACE_DEEP_SLEEP_MS; }

FaceBeat faceDirector(const FaceCtx& c) {
  if (c.ask != Ask::None) return FaceBeat{Act::Attention, c.faceAgo % actDuration(Act::Attention)};
  const uint32_t startle = actDuration(Act::Surprised);
  if (c.senses.shaken && c.now - c.senses.shakeAt < FACE_DIZZY_MS) {
    if (startled(c, c.senses.shakeAt) && c.now - c.senses.shakeAt < startle)
      return FaceBeat{Act::Surprised, c.now - c.senses.shakeAt};
    return FaceBeat{Act::Dizzy, c.now - c.senses.shakeAt};
  }
  if (c.senses.tapped && c.now - c.senses.tapAt < startle && startled(c, c.senses.tapAt))
    return FaceBeat{Act::Surprised, c.now - c.senses.tapAt};
  if (c.senses.tapped && c.now - c.senses.tapAt < FACE_BOOP_MS) return FaceBeat{Act::Boop, c.now - c.senses.tapAt};
  if (faceAsleep(c)) return FaceBeat{Act::Sleep, c.now % actDuration(Act::Sleep)};

  const uint32_t beat = c.faceAgo / FACE_BEAT_MS;
  const uint32_t into = c.faceAgo % FACE_BEAT_MS;
  Act acts[FACE_BAG];
  faceBag(c, beat / FACE_BAG, acts);
  const Act act = acts[beat % FACE_BAG];
  const uint32_t dur = actDuration(act);
  const uint32_t start = FACE_BEAT_MS - dur;
  if (into < start) return FaceBeat{Act::LookAround, into};
  return FaceBeat{act, into - start};
}

// ---- Quirks ----

namespace {
constexpr int QUIRKS = (int)Quirk::Count - 1;
// Two quirk slots a beat, each half of the calm before the act.
constexpr uint32_t QUIRK_SLOTS = 2;
// Kept this far from a slot's edges (the act, the other quirk).
constexpr uint32_t QUIRK_GAP_MS = 200;
// None while the face is still rising and settling.
constexpr uint32_t QUIRK_FIRST_MS = 1500;

// Cycle `cycle` of quirk kinds: all of them, shuffled.
void quirkCycle(uint32_t seed, uint32_t cycle, Quirk out[QUIRKS]) {
  for (int i = 0; i < QUIRKS; i++) out[i] = (Quirk)(i + 1);
  Random r(mix(seed ^ 0x0C1A0C1Au, cycle));
  for (int i = QUIRKS - 1; i > 0; i--) {
    int j = (int)(r.next() * (i + 1));
    if (j > i) j = i;
    const Quirk t = out[i];
    out[i] = out[j];
    out[j] = t;
  }
}

// The kind for slot `slot`: the cycles laid end to end, a cycle never
// starting on the kind the one before ended on.
Quirk quirkKind(uint32_t seed, uint32_t slot) {
  const uint32_t cycle = slot / QUIRKS;
  Quirk q[QUIRKS];
  quirkCycle(seed, cycle, q);
  if (cycle > 0) {
    Quirk prev[QUIRKS];
    quirkCycle(seed, cycle - 1, prev);
    if (q[0] == prev[QUIRKS - 1]) {
      const Quirk t = q[0];
      q[0] = q[1];
      q[1] = t;
    }
  }
  return q[slot % QUIRKS];
}

QuirkBeat quirkIn(const FaceCtx& c, const FaceBeat& b) {
  QuirkBeat none;
  if (b.act != Act::LookAround) return none;
  const uint32_t beat = c.faceAgo / FACE_BEAT_MS;
  Act acts[FACE_BAG];
  faceBag(c, beat / FACE_BAG, acts);
  const uint32_t calm = FACE_BEAT_MS - actDuration(acts[beat % FACE_BAG]);
  const uint32_t half = calm / QUIRK_SLOTS;
  const uint32_t into = c.faceAgo % FACE_BEAT_MS;
  const uint32_t h = into / half;
  if (h >= QUIRK_SLOTS) return none;
  const uint32_t slot = beat * QUIRK_SLOTS + h;
  Random r(mix(c.seed ^ 0x9A1C9A1Cu, slot));
  const uint32_t room = half - 2 * QUIRK_GAP_MS;
  uint32_t dur = 1000 + (uint32_t)(r.next() * 700);
  if (dur > room) dur = room;
  uint32_t start = beat * FACE_BEAT_MS + h * half + QUIRK_GAP_MS + (uint32_t)(r.next() * (room - dur));
  const bool flip = r.next() < 0.5f;
  const float amount = 0.75f + 0.5f * r.next();
  if (start < QUIRK_FIRST_MS) {
    const uint32_t end = beat * FACE_BEAT_MS + (h + 1) * half - QUIRK_GAP_MS;
    if (QUIRK_FIRST_MS + dur > end) return none;
    start = QUIRK_FIRST_MS;
  }
  if (c.faceAgo < start || c.faceAgo >= start + dur) return none;
  QuirkBeat q;
  q.quirk = quirkKind(c.seed, slot);
  q.t = c.faceAgo - start;
  q.dur = dur;
  q.flip = flip;
  q.amount = amount;
  return q;
}
}  // namespace

QuirkBeat faceQuirk(const FaceCtx& c) { return quirkIn(c, faceDirector(c)); }

FaceParams faceWithQuirk(const QuirkBeat& q, const FaceCtx& c) {
  FaceParams f;
  playAct(Act::LookAround, f, 0, c);
  playQuirk(q, f, c);
  applyLife(f, c);
  return f;
}

FaceParams faceAct(Act act, uint32_t t, const FaceCtx& c) {
  FaceParams f;
  playAct(act, f, t, c);
  applyLife(f, c);
  return f;
}

FaceParams faceFrame(const FaceCtx& c) {
  const FaceBeat b = faceDirector(c);
  FaceParams f;
  playAct(b.act, f, b.t, c);
  const QuirkBeat q = quirkIn(c, b);
  if (q.quirk != Quirk::None) playQuirk(q, f, c);
  applyLife(f, c);
  return f;
}
