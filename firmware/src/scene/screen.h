// The whole screen: the meter panel, the scene, and Clawd's face over both
// when nothing has happened for a while. What the board draws each frame,
// strip by strip, and what the Mac renders for previews.
#pragma once

#include <stdint.h>

#include "canvas.h"
#include "face.h"
#include "meter.h"
#include "scene.h"
#include "senses.h"
#include "timing.h"

// The most Clawds at the desk at once, one per Claude Code thread.
constexpr int SCREEN_THREADS = 3;

// Everything a frame is drawn from.
struct ScreenInput {
  // The thread the face is about (the only one, with one).
  SceneState scene;
  // With more than one thread, each one's scene, top to bottom, and its
  // short name ("" none). With one, `scene` is drawn as it always was.
  int threads = 1;
  SceneState desk[SCREEN_THREADS];
  char names[SCREEN_THREADS][20] = {};
  // With one Clawd: his name over the desk (Pixelings' agent's title, else
  // his folder; "" none), and from Pixelings how many agents there are,
  // which of them he is, and how many ask you something (0 without it).
  char title[33] = {};
  int agents = 0;
  int place = 0;
  int asking = 0;
  MeterData meter;
  Senses senses;
  // A firmware update arriving over Bluetooth: its percent, -1 none.
  int8_t updating = -1;
};

// The face is up: Claude is not working (idle, or waiting on you) and the
// stretch has lasted FACE_AFTER_MS.
bool faceShowing(const SceneState& state, uint32_t now);

// How long KEY swaps the face and the desk.
constexpr uint32_t PEEK_MS = 15000;

// The face is on screen: as faceShowing, or held up by the power button,
// unless KEY swapped it in or out.
bool faceUp(const ScreenInput& in, uint32_t now);

// The device rows this frame can change: the scene's region, or the whole
// screen while the meter or the face is up.
void screenRows(const ScreenInput& in, uint32_t now, int* y0, int* y1);
void screenRows(const SceneState& state, uint32_t now, int* y0, int* y1);

// Draws into `strip` (its buf, width, stripY0 and stripH; its origin and
// scale are not used): background, meter, scene, and the face sliding up
// over them.
void drawScreen(Canvas& strip, const ScreenInput& in, uint32_t now);
// The same with no meter data and no senses.
void drawScreen(Canvas& strip, const SceneState& state, uint32_t now);

// The meter and the desk drift a couple of pixels every BURN_IN_STEP_MS so
// their still edges do not burn into the AMOLED.
constexpr uint32_t BURN_IN_STEP_MS = 3u * 60u * 1000u;
Vec burnInShift(uint32_t now);

// A tap at device pixel x, y lands on Clawd: on his face while it is up, at
// the desk within reach of him (a finger's width around his hat and body).
// Anywhere else (the desk, the laptop, the empty screen) is not him.
bool tapOnClawd(const ScreenInput& in, uint32_t now, int x, int y);

// The panel's brightness for this frame (asleep: dimmed).
uint8_t screenBrightness(const ScreenInput& in, uint32_t now);

// The face's context for this frame (exposed for tests and previews).
FaceCtx faceContext(const ScreenInput& in, uint32_t now);
