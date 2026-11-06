#include "motion.h"

#include <math.h>

namespace {
// Lean (in g along an axis) that reads as a full tilt.
constexpr float FULL_TILT_G = 0.5f;
// Smoothing per reading (~50 Hz): about a fifth of a second to settle.
constexpr float SMOOTH = 0.2f;
// The resting pose: the sensor's first readings after power-up are junk or
// skewed while its filter settles, so the first REST_SETTLE_MS of sane
// readings (about 1 g) are skipped, the next REST_LEARN_MS averaged, and the
// pose then followed with a time constant of about 40 s.
constexpr uint32_t REST_SETTLE_MS = 800;
constexpr uint32_t REST_LEARN_MS = 1500;
constexpr float REST_DRIFT = 0.0005f;
constexpr float SANE_G = 0.25f;
// A swing: the reading's size jumps by this much from the last one.
constexpr float SWING_G = 0.6f;
// This many swings within SHAKE_WINDOW_MS make a shake, at most one per
// SHAKE_GAP_MS.
constexpr int SHAKE_SWINGS = 4;
constexpr uint32_t SHAKE_WINDOW_MS = 600;
constexpr uint32_t SHAKE_GAP_MS = 1500;
// A tap: released within TAP_MS, having moved less than TAP_SLOP px.
constexpr uint32_t TAP_MS = 450;
constexpr int TAP_SLOP = 30;

float clamp1(float v) { return v < -1 ? -1 : v > 1 ? 1 : v; }
}  // namespace

void MotionSense::accel(float ax, float ay, float az, uint32_t now, Senses& s) {
  const float size = sqrtf(ax * ax + ay * ay + az * az);
  const bool sane = fabsf(size - 1) < SANE_G;
  if (sane && !primed_) {
    tx_ = 0;
    ty_ = 0;
    firstAt_ = now;
    restSamples_ = 0;
    primed_ = true;
  }
  if (!primed_) return;
  const uint32_t since = now - firstAt_;
  if (since < REST_SETTLE_MS) {
    // Settling: follow the reading, so there is no tilt yet.
    if (sane) {
      restX_ = ax;
      restZ_ = az;
    }
  } else if (since < REST_SETTLE_MS + REST_LEARN_MS) {
    if (sane) {
      restSamples_++;
      restX_ += (ax - restX_) / restSamples_;
      restZ_ += (az - restZ_) / restSamples_;
    }
  } else if (sane) {
    restX_ += (ax - restX_) * REST_DRIFT;
    restZ_ += (az - restZ_) * REST_DRIFT;
  }
  const float wantX = clamp1(TILT_X_SIGN * (ax - restX_) / FULL_TILT_G);
  const float wantY = clamp1((az - restZ_) / FULL_TILT_G);
  tx_ += (wantX - tx_) * SMOOTH;
  ty_ += (wantY - ty_) * SMOOTH;
  // Snap the last hair so a steady lean reads exactly.
  if (fabsf(wantX - tx_) < 0.005f) tx_ = wantX;
  if (fabsf(wantY - ty_) < 0.005f) ty_ = wantY;
  s.tiltX = tx_;
  s.tiltY = ty_;

  // Shake: count big jumps in the reading's size (or direction along x).
  const float mag = size;
  const bool swing = fabsf(mag - lastMag_) > SWING_G || fabsf(ax) > 1.2f;
  lastMag_ = mag;
  if (swing) {
    if (nSwings_ == 8) {
      for (int i = 1; i < 8; i++) swings_[i - 1] = swings_[i];
      nSwings_ = 7;
    }
    swings_[nSwings_++] = now;
  }
  int recent = 0;
  for (int i = 0; i < nSwings_; i++) recent += now - swings_[i] <= SHAKE_WINDOW_MS;
  if (recent >= SHAKE_SWINGS && (!s.shaken || now - s.shakeAt >= SHAKE_GAP_MS)) {
    // Only a new shake once the last has calmed down.
    bool calmBefore = true;
    if (s.shaken && now - s.shakeAt < SHAKE_GAP_MS + SHAKE_WINDOW_MS) calmBefore = false;
    if (calmBefore) {
      s.shaken = true;
      s.shakeAt = now;
    }
  }
}

void TouchSense::irq(uint32_t now) {
  (void)now;
  irq_ = true;
}

void TouchSense::sample(bool pressed, int x, int y, uint32_t now, Senses& s) {
  // (Not the trailing interrupt many panels send right after a release.)
  const bool missed = irq_ && !pressed && !down_ && !(everUp_ && now - upAt_ < 300);
  irq_ = false;
  if (missed) {
    // A tap that came and went between reads; where is unknown, so the last
    // place touched.
    s.tapped = true;
    s.tapAt = now;
    s.tapX = x0_;
    s.tapY = y0_;
    everUp_ = true;
    upAt_ = now;
    return;
  }
  if (pressed && !down_) {
    down_ = true;
    moved_ = false;
    downAt_ = now;
    x0_ = x;
    y0_ = y;
  } else if (pressed && down_) {
    if (x - x0_ > TAP_SLOP || x0_ - x > TAP_SLOP || y - y0_ > TAP_SLOP || y0_ - y > TAP_SLOP) moved_ = true;
  } else if (!pressed && down_) {
    down_ = false;
    everUp_ = true;
    upAt_ = now;
    if (!moved_ && now - downAt_ <= TAP_MS) {
      s.tapped = true;
      s.tapAt = now;
      s.tapX = x0_;
      s.tapY = y0_;
    }
  }
}

bool ButtonSense::pressed(Button& b, bool down, uint32_t now) {
  // A state counts once it has held for 20 ms (contacts bounce).
  if (down != b.raw) {
    b.raw = down;
    b.rawSince = now;
    return false;
  }
  if (b.stable != b.raw && now - b.rawSince >= 20) {
    b.stable = b.raw;
    return b.stable;
  }
  return false;
}

void ButtonSense::powerPressed(uint32_t now, Senses& s) {
  s.faceHeld = !s.faceHeld;
  s.faceHeldAt = now;
}

void ButtonSense::sample(bool bootDown, bool keyDown, uint32_t now, Senses& s) {
  if (pressed(boot_, bootDown, now)) s.brightness = (uint8_t)((s.brightness + 1) % 3);
  if (pressed(key_, keyDown, now)) {
    s.keyed = true;
    s.keyAt = now;
  }
}
