#include "desk.h"

#include <stdio.h>
#include <string.h>

void Desk::begin(uint32_t now) {
  for (Slot& s : slots_) s = Slot{};
  n_ = 1;
  slots_[0].link.begin(now);
}

void Desk::claim(Slot& slot, const LinkUpdate& u, uint32_t now) {
  slot = Slot{};
  slot.link.begin(now);
  slot.claimed = true;
  snprintf(slot.sid, sizeof slot.sid, "%s", u.sid);
}

void Desk::applyAlone(const LinkUpdate& u, uint32_t now) {
  agents_ = u.agents;
  place_ = u.place;
  asking_ = u.asking;
  // Still the one shown: he carries on where he was, the rest leave.
  int keep = -1;
  for (int i = 0; i < n_ && keep < 0; i++)
    if (slots_[i].claimed && strcmp(slots_[i].sid, u.sid) == 0) keep = i;
  if (keep > 0) slots_[0] = slots_[keep];
  if (keep < 0) {
    claim(slots_[0], u, now);
    // Nobody shown: the idle Clawd from boot, free for the next one.
    if (u.sid[0] == '\0') slots_[0].claimed = false;
  }
  for (int i = 1; i < MAX; i++) slots_[i] = Slot{};
  n_ = 1;
  Slot& slot = slots_[0];
  snprintf(slot.name, sizeof slot.name, "%s", u.name);
  slot.heardAt = now;
  slot.link.apply(u, now);
}

void Desk::apply(const LinkUpdate& u, uint32_t now) {
  applied_++;
  stopDemo();
  if (u.alone) {
    applyAlone(u, now);
    return;
  }
  agents_ = place_ = asking_ = 0;
  Slot* slot = nullptr;
  for (int i = 0; i < n_ && slot == nullptr; i++)
    if (slots_[i].claimed && strcmp(slots_[i].sid, u.sid) == 0) slot = &slots_[i];
  if (slot == nullptr) {
    if (n_ == 1 && !slots_[0].claimed) {
      // The first thread takes the idle Clawd from boot.
      slots_[0].claimed = true;
      snprintf(slots_[0].sid, sizeof slots_[0].sid, "%s", u.sid);
      slot = &slots_[0];
    } else if (n_ < MAX) {
      slot = &slots_[n_++];
      claim(*slot, u, now);
    } else {
      // Full: the place of the thread quiet longest, if quiet long enough.
      Slot* quiet = &slots_[0];
      for (int i = 1; i < n_; i++)
        if ((int32_t)(slots_[i].heardAt - quiet->heardAt) < 0) quiet = &slots_[i];
      if (now - quiet->heardAt < REPLACE_MS) return;
      slot = quiet;
      claim(*slot, u, now);
    }
  }
  if (u.name[0] != '\0') snprintf(slot->name, sizeof slot->name, "%s", u.name);
  slot->heardAt = now;
  slot->link.apply(u, now);
}

void Desk::tick(uint32_t now) {
  for (int i = 0; i < n_; i++) slots_[i].link.tick(now);
  if (demoRunning()) return;
  for (int i = n_ - 1; i >= 0 && n_ > 1; i--) {
    if (now - slots_[i].heardAt < LEAVE_MS) continue;
    for (int j = i; j + 1 < n_; j++) slots_[j] = slots_[j + 1];
    n_--;
  }
}

void Desk::startDemo(uint32_t now) { slots_[0].link.startDemo(now); }
void Desk::stopDemo() { slots_[0].link.stopDemo(); }
bool Desk::demoRunning() const { return slots_[0].link.demoRunning(); }

int Desk::count() const { return demoRunning() ? 1 : n_; }
const SceneLink& Desk::thread(int i) const { return slots_[i < 0 || i >= count() ? 0 : i].link; }
const char* Desk::name(int i) const { return demoRunning() ? "" : slots_[i < 0 || i >= n_ ? 0 : i].name; }

const char* Desk::sid() const {
  if (demoRunning()) return "";
  const Slot& s = slots_[primary()];
  return s.claimed ? s.sid : "";
}

bool tapLine(const Desk& desk, TapAsk ask, char* out, int size) {
  const char* sid = desk.sid();
  if (sid[0] == '\0') return false;
  snprintf(out, (size_t)size, "{\"v\":2,\"tap\":\"%s\",\"sid\":\"%s\"}", ask == TapAsk::Open ? "open" : "next", sid);
  return true;
}

int Desk::primary() const {
  const int n = count();
  for (int i = 0; i < n; i++)
    if (slots_[i].link.state().ask != Ask::None) return i;
  int latest = 0;
  for (int i = 1; i < n; i++)
    if ((int32_t)(slots_[i].link.state().since - slots_[latest].link.state().since) > 0) latest = i;
  return latest;
}

void Desk::fill(ScreenInput& in) const {
  const SceneLink& p = thread(primary());
  in.scene = p.state();
  in.meter = p.meter();
  in.threads = count();
  in.agents = agents_;
  in.place = place_;
  in.asking = asking_;
  if (in.threads == 1) snprintf(in.title, sizeof in.title, "%s", name(0));
  for (int i = 0; i < in.threads; i++) {
    in.desk[i] = thread(i).state();
    snprintf(in.names[i], sizeof in.names[i], "%s", name(i));
  }
}
