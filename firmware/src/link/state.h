// What the board shows, kept from what the mod sends.
//
// The mod sends elapsed times ("this mode began 1234 ms ago"), so neither
// side needs the other's clock. Here they become points on the board's
// millis() clock, re-anchored only when the stretch they belong to changes
// (the mod's own since / deskSince, sent as seeds), so a late message never
// nudges a running animation.
#pragma once

#include <stdint.h>

#include "../scene/meter.h"
#include "../scene/scene.h"

struct LinkUpdate {
  Mode mode = Mode::Idle;
  // The mod's previous mode. The board hops Clawd from whatever it was
  // showing instead, which is the same unless it missed messages.
  Mode from = Mode::Idle;
  uint32_t sinceMs = 0;
  uint32_t sinceAt = 0;
  uint32_t deskMs = 0;
  // 0 before the first turn: no desk.
  uint32_t deskAt = 0;
  int pct = 0;
  // What the session waits on.
  Ask ask = Ask::None;
  // Optional meter fields: each `has` false when the line left it out.
  bool has5 = false;
  float u5 = 0;
  bool hasR5 = false;
  uint32_t r5 = 0;
  bool has7 = false;
  float u7 = 0;
  bool hasR7 = false;
  uint32_t r7 = 0;
  bool hasCost = false;
  float cost = 0;
  char model[16] = {0};
  bool hasTod = false;
  uint32_t tod = 0;
  // The Claude Code session (thread) that sent it ("" from demo.sh), and
  // a short name for it (the session's folder), "" when not sent.
  // Pixelings (v2) sends its agent's title here, else his folder.
  char sid[64] = {0};
  char name[33] = {0};
  // His body's colour in his look (v2), when sent.
  bool hasBody = false;
  Rgb body = COLOR_BODY;
  // From Pixelings (v2): this is the one agent the board shows, alone; the
  // others are not at the desk. `agents` is how many there are, `place`
  // which of them this is (0 first), `asking` how many ask you something.
  bool alone = false;
  int agents = 0;
  int place = 0;
  int asking = 0;
};

// When demo step `step` starts, ms after startDemo (the last step + 1: its end).
uint32_t demoStepStart(int step);

class SceneLink {
 public:
  // With no line for this long the board goes back to Clawd alone, idle.
  static constexpr uint32_t SILENCE_MS = 20u * 60u * 1000u;
  // While a permission prompt or question waits, Claude sends nothing (no
  // hook fires) yet still needs you: keep asking much longer.
  static constexpr uint32_t ASK_SILENCE_MS = 8u * 3600u * 1000u;

  // Idle, as at boot, from `now`.
  void begin(uint32_t now);
  void apply(const LinkUpdate& update, uint32_t now);
  // Once a frame: the silence timeout, and the demo's next step.
  void tick(uint32_t now);

  // Walks through the show, then back to idle: idle; the desk drops in and
  // the meter fills in; the context heats to a blaze; compacting; a turn
  // done (the celebration); a permission prompt; the face. Meter numbers the
  // board never heard get sample values. A state line stops it.
  void startDemo(uint32_t now);
  void stopDemo();
  bool demoRunning() const { return demo_; }

  const SceneState& state() const { return state_; }
  const MeterData& meter() const { return meter_; }
  bool timedOut() const { return timedOut_; }

 protected:
  void goIdle(uint32_t now);
  // A new stretch of `mode` starting `sinceMs` before `now`.
  void anchor(Mode mode, uint32_t sinceMs, uint32_t seed, uint32_t now);
  void enterDemoStep(int step, uint32_t now);
  void clearDemoSamples();

  void applyMeter(const LinkUpdate& u, uint32_t now);

  SceneState state_;
  MeterData meter_;
  bool heard_ = false;
  bool timedOut_ = false;
  uint32_t lastLineAt_ = 0;

  bool demo_ = false;
  // Which meter fields the demo made up (cleared when it ends).
  bool fake5_ = false, fake7_ = false, fakeCost_ = false, fakeModel_ = false, fakePct_ = false;
  uint32_t demoStart_ = 0;
  int demoStep_ = -1;
};
