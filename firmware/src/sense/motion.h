// Turns raw readings from the board's accelerometer and touch panel into
// Senses: a smoothed tilt, a shake, a tap. Pure logic, tested on the Mac; the
// drivers in src/board/ feed it.
#pragma once

#include <stdint.h>

#include "../scene/senses.h"

// The accelerometer's x axis against the screen's. Upright on the stand
// gravity reads +Y (measured: -0.05, 0.94, -0.11 g), so +Y is screen-up.
// Clawdmeter's port of this board, checked on hardware, turns the image 90
// degrees clockwise (MADCTL 0x50) when ax > 0: the board's right edge is up,
// so +X is screen-right. Leaning the top to the right drops the right side,
// ax goes negative, and with this sign his eyes move right, to the low side.
// (Not yet checked by hand; flip it if his eyes roll uphill.)
constexpr float TILT_X_SIGN = -1;

class MotionSense {
 public:
  // One reading in g, at board time `now` (about 50 a second).
  void accel(float ax, float ay, float az, uint32_t now, Senses& s);

 private:
  bool primed_ = false;
  float tx_ = 0, ty_ = 0;
  // The resting pose (the stand leans a little): learned over the first
  // second, then drifting slowly so a board moved for good settles again.
  float restX_ = 0, restZ_ = 0;
  uint32_t firstAt_ = 0;
  int restSamples_ = 0;
  // Times of recent big swings, for spotting a shake.
  uint32_t swings_[8] = {0};
  int nSwings_ = 0;
  float lastMag_ = 1;
};

class TouchSense {
 public:
  // The panel's state at `now`: pressed, and where (device pixels).
  void sample(bool pressed, int x, int y, uint32_t now, Senses& s);
  // The panel raised its interrupt. A light tap can start and end between
  // two reads; if the next read finds no finger, it still counts.
  void irq(uint32_t now);

 private:
  bool irq_ = false;
  bool everUp_ = false;
  uint32_t upAt_ = 0;
  bool down_ = false;
  bool moved_ = false;
  uint32_t downAt_ = 0;
  int x0_ = 0, y0_ = 0;
};

// The board's two buttons, debounced: BOOT steps the brightness level, KEY
// records a press (the screen swaps face and desk for a while).
class ButtonSense {
 public:
  // Which buttons are held down at `now`.
  void sample(bool bootDown, bool keyDown, uint32_t now, Senses& s);
  // The power button was pressed briefly (the power chip debounces it, and
  // a long hold turns the board off): the held face goes on or off.
  void powerPressed(uint32_t now, Senses& s);

 private:
  struct Button {
    bool raw = false, stable = false;
    uint32_t rawSince = 0;
  };
  // True on a debounced press.
  static bool pressed(Button& b, bool down, uint32_t now);
  Button boot_, key_;
};
