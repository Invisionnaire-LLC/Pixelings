#include "state.h"

#include "../scene/face.h"

#include <math.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>

void SceneLink::begin(uint32_t now) {
  goIdle(now);
  heard_ = false;
  timedOut_ = false;
}

void SceneLink::goIdle(uint32_t now) {
  state_ = SceneState{};
  state_.mode = Mode::Idle;
  state_.from = Mode::Idle;
  state_.since = now;
}

void SceneLink::anchor(Mode mode, uint32_t sinceMs, uint32_t seed, uint32_t now) {
  // Another stretch of the same mode (two sessions taking turns) keeps the
  // hop Clawd is still making; otherwise he hops from what was shown.
  const uint32_t hopMs = (state_.from == Mode::Idle ? DROP_MS : 0) + MOVE_MS;
  const bool hopping = mode == state_.mode && now - state_.since < hopMs;
  if (!hopping) state_.from = state_.mode;
  state_.mode = mode;
  state_.since = now - sinceMs;
  state_.seedSince = seed;
}

void SceneLink::apply(const LinkUpdate& u, uint32_t now) {
  if (timedOut_ || !heard_ || u.sinceAt != state_.seedSince || u.mode != state_.mode) {
    anchor(u.mode, u.sinceMs, u.sinceAt, now);
  }

  if (u.deskAt == 0) {
    state_.deskSince = 0;
    state_.seedDesk = 0;
  } else if (state_.deskSince == 0) {
    // The board shows no desk (at boot, after a silence): it drops in now,
    // whenever the session's first turn was. Still the session's desk, so
    // the same prop as the band.
    state_.deskSince = now == 0 ? 1 : now;
    state_.seedDesk = u.deskAt;
  } else if (u.deskAt != state_.seedDesk) {
    // Another session's desk, already out.
    state_.deskSince = now - u.deskMs;
    // 0 means "no desk" to the scene; a millisecond off is invisible.
    if (state_.deskSince == 0) state_.deskSince = 1;
    state_.seedDesk = u.deskAt;
  }

  state_.pct = u.pct < 0 ? 0 : u.pct > 100 ? 100 : u.pct;
  state_.ask = u.ask;
  if (u.hasBody) state_.body = u.body;
  applyMeter(u, now);
  heard_ = true;
  timedOut_ = false;
  lastLineAt_ = now;
}

void SceneLink::tick(uint32_t now) {
  if (demo_) {
    int step = 0;
    while (step < 64 && now - demoStart_ >= demoStepStart(step + 1)) step++;
    if (step != demoStep_) enterDemoStep(step, now);
    return;
  }
  const uint32_t silence = state_.ask != Ask::None ? ASK_SILENCE_MS : SILENCE_MS;
  if (heard_ && !timedOut_ && now - lastLineAt_ >= silence) {
    goIdle(now);
    timedOut_ = true;
  }
}

namespace {
struct DemoStep {
  Mode mode;
  int pct;
  Ask ask;
  // How long ago the stretch began (FACE_AFTER_MS brings the face up).
  uint32_t sinceMs;
  uint32_t holdMs;
};
const DemoStep DEMO[] = {
    {Mode::Idle, 0, Ask::None, 0, 5000},
    {Mode::Working, 20, Ask::None, 0, 7000},
    {Mode::Working, 65, Ask::None, 0, 5000},
    {Mode::Working, 85, Ask::None, 0, 5000},
    {Mode::Working, 95, Ask::None, 0, 6000},
    {Mode::Compacting, 95, Ask::None, 0, 5000},
    {Mode::Working, 30, Ask::None, 0, 4000},
    {Mode::Waiting, 30, Ask::None, 0, 5000},
    {Mode::Waiting, 30, Ask::Permission, 0, 6000},
    {Mode::Waiting, 30, Ask::None, FACE_AFTER_MS, 36000},
};
const int DEMO_STEPS = sizeof DEMO / sizeof DEMO[0];
// Seeds far from anything the mod would send, one per step.
const uint32_t DEMO_SEED = 0xC1A3D000u;
}  // namespace

uint32_t demoStepStart(int step) {
  uint32_t t = 0;
  for (int i = 0; i < step && i < DEMO_STEPS; i++) t += DEMO[i].holdMs;
  return t;
}

void SceneLink::stopDemo() {
  if (!demo_) return;
  demo_ = false;
  clearDemoSamples();
}

// Leaves no made-up numbers behind.
void SceneLink::clearDemoSamples() {
  if (fake5_) meter_.has5 = meter_.hasR5 = false;
  if (fake7_) meter_.has7 = meter_.hasR7 = false;
  if (fakeCost_) meter_.hasCost = false;
  if (fakeModel_) meter_.model[0] = '\0';
  if (fakePct_) meter_.hasPct = false;
  fake5_ = fake7_ = fakeCost_ = fakeModel_ = fakePct_ = false;
}

void SceneLink::startDemo(uint32_t now) {
  fake5_ = !meter_.has5;
  fake7_ = !meter_.has7;
  fakeCost_ = !meter_.hasCost;
  fakeModel_ = meter_.model[0] == '\0';
  fakePct_ = !meter_.hasPct;
  demo_ = true;
  demoStart_ = now;
  demoStep_ = -1;
  goIdle(now);
}

void SceneLink::enterDemoStep(int step, uint32_t now) {
  demoStep_ = step;
  if (step >= DEMO_STEPS) {
    demo_ = false;
    begin(now);
    clearDemoSamples();
    return;
  }
  const DemoStep& d = DEMO[step];
  LinkUpdate u;
  u.mode = d.mode;
  u.sinceMs = d.sinceMs;
  u.sinceAt = DEMO_SEED + (uint32_t)step * 7919u;
  // One desk for the whole demo: it drops in at the first working step.
  u.deskMs = 0;
  u.deskAt = d.mode == Mode::Idle ? 0 : DEMO_SEED;
  u.pct = d.pct;
  u.ask = d.ask;
  // Sample meter numbers where the board had none, so the panel shows.
  if (fake5_) {
    u.has5 = u.hasR5 = true;
    u.u5 = 23;
    u.r5 = 2 * 3600 + 14 * 60;
  }
  if (fake7_) {
    u.has7 = u.hasR7 = true;
    u.u7 = 61;
    u.r7 = 3 * 86400 + 5 * 3600;
  }
  if (fakeCost_) {
    u.hasCost = true;
    u.cost = 3.87f;
  }
  if (fakeModel_) snprintf(u.model, sizeof u.model, "%s", "Opus 5.5");
  apply(u, now);
}

void SceneLink::applyMeter(const LinkUpdate& u, uint32_t now) {
  MeterData& m = meter_;
  const int pct = state_.pct;
  if (!m.hasPct) {
    m.prevPct = pct;
    m.pct = pct;
    m.pctAt = now;
    m.hasPct = true;
  } else if (pct != m.pct) {
    // Slide on from wherever the bar is now.
    m.prevPct = (int)lroundf(meterShownPct(m, now));
    m.pct = pct;
    m.pctAt = now;
  }
  // What a line leaves out keeps its last known value.
  if (u.has5) {
    m.has5 = true;
    m.u5 = u.u5;
  }
  if (u.hasR5) {
    m.hasR5 = true;
    m.reset5At = now + u.r5 * 1000u;
  }
  if (u.has7) {
    m.has7 = true;
    m.u7 = u.u7;
  }
  if (u.hasR7) {
    m.hasR7 = true;
    m.reset7At = now + u.r7 * 1000u;
  }
  if (u.hasCost) {
    m.hasCost = true;
    m.cost = u.cost;
  }
  if (u.model[0] != '\0') {
    for (size_t i = 0; i < sizeof m.model; i++) m.model[i] = u.model[i];
    m.model[sizeof m.model - 1] = '\0';
  }
  if (u.hasTod) {
    m.hasTod = true;
    m.todSec = u.tod % 86400u;
    m.todAt = now;
  }
}
