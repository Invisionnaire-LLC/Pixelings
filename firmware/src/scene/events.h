// Little things that happen at the desk while Claude works, so the scene
// never settles into a loop: a bug crawls up and gets squished, a paper plane
// lands, Clawd stretches, the prop has a moment, a shooting star, a badge
// pops up over the laptop. And a celebration when a turn finishes.
//
// Drawn in the scene's CSS units, like clawd.ts (ground at 0, up negative).
#pragma once

#include <stdint.h>

#include "pen.h"
#include "scene.h"

enum class DeskEvent : uint8_t { None, Bug, Plane, Stretch, Prop, ShootingStar, Badge, Count };

// One event per slot at most, never in a stretch's first slot.
constexpr uint32_t DESK_EVENT_SLOT_MS = 20000;
// How long the turn-done celebration lasts.
constexpr uint32_t CELEBRATE_MS = 2600;

struct DeskEventNow {
  DeskEvent kind = DeskEvent::None;
  // How far in, and how long it lasts.
  uint32_t t = 0;
  uint32_t dur = 0;
  // Varies the event (which badge, where the plane lands).
  uint32_t seed = 0;
};

uint32_t deskEventDuration(DeskEvent kind);
// The event playing now, if any (only while working).
DeskEventNow deskEventAt(const SceneState& s, uint32_t now);
// Draws it (Stretch draws nothing: the scene changes his pose instead).
void drawDeskEvent(const Pen& pen, const DeskEventNow& e, const SceneState& s, uint32_t now);

// A turn just finished: waiting, having worked, for less than CELEBRATE_MS.
bool celebrating(const SceneState& s, uint32_t now);
void drawCelebration(const Pen& pen, uint32_t t, uint32_t now);
