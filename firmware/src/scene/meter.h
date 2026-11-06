// What the mod reports besides the scene: the context, the account's
// rate-limit windows, cost, model and the time of day. None of it is drawn
// as a panel: the context is the bar over Clawd's hat (clawd.h) and the time
// sets his night mood.
//
// The data arrives from the mod (Claude Code's own $.session.usage()); what
// it never sent is left out, never drawn as zero.
#pragma once

#include <stdint.h>

#include "canvas.h"
#include "scene.h"

// How long the context bar takes to slide to a new value.
constexpr uint32_t METER_TWEEN_MS = 700;

// The context's colours, the band's own: cool below 60, then the heat
// levels of the fire.
constexpr Rgb METER_COOL{130, 230, 210};
constexpr Rgb METER_WARM{255, 220, 120};
constexpr Rgb METER_HOTTER{255, 180, 100};
constexpr Rgb METER_HOT{255, 130, 100};
constexpr Rgb METER_BLAZE{255, 80, 80};
// The colour for a context percent.
Rgb meterHeatColor(float pct);

struct MeterData {
  // The context bar's scaled percent, and where it slides from.
  bool hasPct = false;
  int pct = 0;
  int prevPct = 0;
  uint32_t pctAt = 0;
  // The 5-hour and weekly windows: % used, and when they reset (board ms).
  bool has5 = false;
  float u5 = 0;
  bool hasR5 = false;
  uint32_t reset5At = 0;
  bool has7 = false;
  float u7 = 0;
  bool hasR7 = false;
  uint32_t reset7At = 0;
  bool hasCost = false;
  float cost = 0;
  char model[16] = {0};
  // Local time of day: `todSec` seconds after midnight at board time todAt.
  bool hasTod = false;
  uint32_t todSec = 0;
  uint32_t todAt = 0;
};

// The context % the bar shows now, sliding from the old value to the new.
float meterShownPct(const MeterData& m, uint32_t now);
// Local minutes after midnight now, -1 when unknown.
int meterTodMin(const MeterData& m, uint32_t now);
