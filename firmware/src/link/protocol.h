// One line on the serial port: a JSON line from Pixelings (protocol v2, the
// agent to show), a state line from the old mod (protocol v1), or a plain
// command typed into a serial monitor.
//
//   {"v":2,"sid":"...","kind":"ask","ask":"question","sinceMs":1234,"sinceAt":...,
//    "pct":42,"title":"...","folder":"...","body":"d97757","place":0,"agents":3,"asking":1}
//   {"v":1,"mode":"working","sinceMs":1234,"sinceAt":1760800000000,"from":"idle",
//    "deskMs":56789,"deskAt":1760799944445,"pct":42,"sid":"..."}
//   demo                       walk through every scene
//   mode <idle|working|waiting|compacting> [pct]
//   info                       print firmware and scene as one JSON line
//   history                    the last minute, second by second (main.cpp)
//   restart                    hang up Bluetooth and restart the board
#pragma once

#include "state.h"

enum class LineKind { Ignored, State, Demo, SetMode, Info, History, Restart };

struct LinkMessage {
  LineKind kind = LineKind::Ignored;
  // For State and SetMode.
  LinkUpdate update;
};

// Anything not understood (boot noise, another protocol version, a broken
// line) comes back Ignored and must leave the scene alone.
LinkMessage parseLine(const char* line);

const char* modeName(Mode mode);
// False for an unknown name.
bool modeFromName(const char* name, Mode* mode);
// A Pixelings agent kind (working, ask, done, waiting, compacting, idle) as
// a mode and what he asks; false for an unknown kind.
bool modeFromKind(const char* kind, Mode* mode, Ask* ask);
