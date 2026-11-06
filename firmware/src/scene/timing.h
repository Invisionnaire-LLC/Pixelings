// SMIL in C++: the timing helpers clawd.ts's SVG gets from its animations.
//
// Every frame is drawn from scratch for the current time, the way the mod
// redraws its SVG: a looping animation's position is the clock modulo its
// period, a one-off's is the time since it began, held at its end.
#pragma once

#include <stdint.h>

struct Vec {
  float x, y;
};

// How far through a loop of `period` ms we are, 0..1 (SMIL `begin` at minus
// the clock modulo the period). `phase` staggers copies of one animation.
float loopPhase(uint32_t now, uint32_t period, uint32_t phase = 0);

// How far through a one-off of `dur` ms that began `ago` ms back, 0..1,
// held at 1 once played (`fill="freeze"`).
float oncePos(uint32_t ago, uint32_t dur);

// Whether the loop is in a slot where `shown` is true, each of the `n` slots
// an equal share of `period` (clawd.ts's flip()).
bool flipOn(const bool* shown, int n, uint32_t period, uint32_t now, uint32_t phase = 0);

// A SMIL `values` list at position t (0..1). `keyTimes` may be null for even
// spacing. Linear interpolates between keys; discrete holds the last key
// passed.
float keyed(float t, const float* keyTimes, const float* values, int n);
float keyedDiscrete(float t, const float* keyTimes, const float* values, int n);
Vec keyedVec(float t, const float* keyTimes, const Vec* values, int n, bool discrete = false);

// clawd.ts's seeded generator (mulberry32), bit for bit, so a stretch varies
// the same way the mod's does for the same seed.
struct Random {
  uint32_t state;
  explicit Random(uint32_t seed);
  float next();
};

template <class T>
const T& pick(Random& rand, const T* items, int n) {
  int i = (int)(rand.next() * n);
  if (i >= n) i = n - 1;
  return items[i];
}

// 0..255 alpha from an SVG opacity.
inline uint8_t alphaOf(float opacity) {
  if (opacity <= 0) return 0;
  if (opacity >= 1) return 255;
  return (uint8_t)(opacity * 255 + 0.5f);
}
