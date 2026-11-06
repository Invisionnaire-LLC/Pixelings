#include "timing.h"

float loopPhase(uint32_t now, uint32_t period, uint32_t phase) {
  if (period == 0) return 0;
  return (float)((uint32_t)(now + phase) % period) / (float)period;
}

float oncePos(uint32_t ago, uint32_t dur) {
  if (dur == 0 || ago >= dur) return 1;
  return (float)ago / (float)dur;
}

bool flipOn(const bool* shown, int n, uint32_t period, uint32_t now, uint32_t phase) {
  int slot = (int)(loopPhase(now, period, phase) * n);
  if (slot >= n) slot = n - 1;
  return shown[slot];
}

static float keyAt(const float* keyTimes, int i, int n, bool discrete) {
  if (keyTimes) return keyTimes[i];
  return discrete ? (float)i / n : (n > 1 ? (float)i / (n - 1) : 0);
}

float keyed(float t, const float* keyTimes, const float* values, int n) {
  if (n == 1 || t <= keyAt(keyTimes, 0, n, false)) return values[0];
  for (int i = 0; i < n - 1; i++) {
    const float k0 = keyAt(keyTimes, i, n, false);
    const float k1 = keyAt(keyTimes, i + 1, n, false);
    if (t < k1) {
      const float f = k1 > k0 ? (t - k0) / (k1 - k0) : 1;
      return values[i] + (values[i + 1] - values[i]) * f;
    }
  }
  return values[n - 1];
}

float keyedDiscrete(float t, const float* keyTimes, const float* values, int n) {
  int at = 0;
  for (int i = 0; i < n; i++)
    if (t >= keyAt(keyTimes, i, n, true)) at = i;
  return values[at];
}

Vec keyedVec(float t, const float* keyTimes, const Vec* values, int n, bool discrete) {
  float xs[16], ys[16];
  if (n > 16) n = 16;
  for (int i = 0; i < n; i++) {
    xs[i] = values[i].x;
    ys[i] = values[i].y;
  }
  if (discrete) return Vec{keyedDiscrete(t, keyTimes, xs, n), keyedDiscrete(t, keyTimes, ys, n)};
  return Vec{keyed(t, keyTimes, xs, n), keyed(t, keyTimes, ys, n)};
}

Random::Random(uint32_t seed) : state((uint32_t)((seed ^ 0x9e3779b9u) * 0x85ebca6bu)) {}

float Random::next() {
  state += 0x6d2b79f5u;
  uint32_t t = state;
  t = (t ^ (t >> 15)) * (t | 1u);
  t ^= t + (t ^ (t >> 7)) * (t | 61u);
  return (float)((double)(t ^ (t >> 14)) / 4294967296.0);
}
