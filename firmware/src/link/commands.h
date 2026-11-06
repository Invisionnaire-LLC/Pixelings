// What a line does, whichever link it came over (USB serial or Bluetooth):
// a state line or a demo/mode command changes the scene; `info` and `demo`
// answer on the link they came from.
#pragma once

#include <stdint.h>

#include "desk.h"

// Sends one line of reply (no newline) back over the link a line came from.
using LinkReply = void (*)(const char* line);

// What the info command reports besides the scene.
struct InfoExtra {
  uint32_t fps = 0;
  // The face's act, "" when the face is down.
  const char* act = "";
  float tiltX = 0, tiltY = 0;
  bool imu = false, touch = false;
  float ax = 0, ay = 0, az = 0;
  // Bluetooth: a Mac is connected.
  bool ble = false;
  // Main-loop passes slower than a stall (main.cpp) since boot, and the
  // worst one: how long, and which part of the loop took it.
  uint32_t stalls = 0, worstMs = 0;
  const char* worstPhase = "";
  // Replies with the last minute, second by second (the board's main.cpp).
  void (*history)(LinkReply reply) = nullptr;
  // Restarts the board, the way an update does (link/ble.h).
  void (*restart)() = nullptr;
  // Seconds since boot, and why the board last started ("power", "software",
  // "panic", "watchdog", "brownout"...).
  uint32_t upSec = 0;
  const char* boot = "";
};


// Parses `text` and acts on it.
void linkHandleLine(Desk& link, const char* text, uint32_t now, const InfoExtra& extra, LinkReply reply);
