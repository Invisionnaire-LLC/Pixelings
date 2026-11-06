// What the board's own sensors noticed: touch and motion. Filled in by the
// board's drivers, read by the scene and the face. Times are board millis().
#pragma once

#include <stdint.h>

struct Senses {
  // Smoothed tilt, -1..1: x positive leaning right, y positive leaning
  // toward the viewer (screen top forward). 0 upright.
  float tiltX = 0;
  float tiltY = 0;
  // The last tap and where it landed (device pixels); `tapped` false
  // before the first one.
  bool tapped = false;
  uint32_t tapAt = 0;
  int tapX = 0;
  int tapY = 0;
  // The last shake.
  bool shaken = false;
  uint32_t shakeAt = 0;
  // The KEY button's last press: it swaps the face and the desk for a while.
  bool keyed = false;
  uint32_t keyAt = 0;
  // The power button's short press holds the face up whatever Claude is
  // doing, until the next short press.
  bool faceHeld = false;
  uint32_t faceHeldAt = 0;
  // Brightness level chosen with BOOT: 0 full, 1 dimmer, 2 dimmest.
  uint8_t brightness = 0;
};
