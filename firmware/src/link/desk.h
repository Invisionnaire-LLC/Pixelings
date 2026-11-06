// The desk: one Clawd per Claude Code thread, up to SCREEN_THREADS of them.
//
// Every open thread sends its own state lines (told apart by their sid).
// Each gets its own SceneLink, so its own scene, context bar and animation
// clock, in the order the threads arrived. A thread quiet for LEAVE_MS
// leaves (never the last one); with the desk full, a new thread takes the
// place of one quiet for REPLACE_MS, else it waits. The demo plays alone,
// in the first place.
//
// Pixelings (protocol v2) sends one agent at a time, the one it chose to
// show: his line puts him at the desk alone. The board tells it about taps
// (tapLine below), and Pixelings opens his session or shows the next one.
#pragma once

#include <stdint.h>

#include "../scene/screen.h"
#include "state.h"

class Desk {
 public:
  static constexpr int MAX = SCREEN_THREADS;
  static constexpr uint32_t LEAVE_MS = 10u * 60u * 1000u;
  static constexpr uint32_t REPLACE_MS = 60000;

  // One idle Clawd, as at boot.
  void begin(uint32_t now);
  void apply(const LinkUpdate& update, uint32_t now);
  // Once a frame: each thread's silence timeout, the demo, and leaving.
  void tick(uint32_t now);

  void startDemo(uint32_t now);
  void stopDemo();
  bool demoRunning() const;

  // The Clawds at the desk (1 while the demo plays).
  int count() const;
  const SceneLink& thread(int i) const;
  // The thread's short name, "" if it sent none.
  const char* name(int i) const;
  // The thread the face is about: the first one waiting on you, else the
  // one whose state changed last.
  int primary() const;
  // What the screen draws from: the primary thread's scene and meter (the
  // face), and each thread's scene and name.
  void fill(ScreenInput& in) const;
  // State lines taken since boot.
  uint32_t applied() const { return applied_; }
  // The session the face and a tap are about ("" none, or the demo).
  const char* sid() const;
  // From Pixelings' last line: how many agents there are, which of them is
  // shown, and how many ask you something (0, 0, 0 without Pixelings).
  int agents() const { return agents_; }
  int place() const { return place_; }
  int asking() const { return asking_; }

 private:
  struct Slot {
    char sid[64] = {0};
    char name[33] = {0};
    bool claimed = false;
    uint32_t heardAt = 0;
    SceneLink link;
  };
  void claim(Slot& slot, const LinkUpdate& u, uint32_t now);

  // Pixelings' agent, alone at the desk: the others leave it.
  void applyAlone(const LinkUpdate& u, uint32_t now);

  Slot slots_[MAX];
  int n_ = 1;
  uint32_t applied_ = 0;
  int agents_ = 0, place_ = 0, asking_ = 0;
};

// What a tap on the board asks Pixelings for: to open the shown agent's
// session (a tap on him, or on his face), or to show the next agent (a tap
// on the screen around him).
enum class TapAsk { Open, Next };

// The line the board sends for a tap: {"v":2,"tap":"open","sid":"..."} or
// {"v":2,"tap":"next","sid":"..."}, into `out`. False (nothing to send) with
// no agent shown.
bool tapLine(const Desk& desk, TapAsk ask, char* out, int size);
