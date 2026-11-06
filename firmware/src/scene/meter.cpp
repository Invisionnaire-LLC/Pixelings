#include "meter.h"

#include <math.h>

#include "timing.h"

float meterShownPct(const MeterData& m, uint32_t now) {
  const float p = oncePos(now - m.pctAt, METER_TWEEN_MS);
  const float eased = 1 - (1 - p) * (1 - p) * (1 - p);
  return m.prevPct + (m.pct - m.prevPct) * eased;
}

int meterTodMin(const MeterData& m, uint32_t now) {
  if (!m.hasTod) return -1;
  const uint32_t sec = (m.todSec + (now - m.todAt) / 1000) % 86400u;
  return (int)(sec / 60);
}

Rgb meterHeatColor(float pct) {
  if (pct > 90) return METER_BLAZE;
  if (pct > 80) return METER_HOT;
  if (pct > 70) return METER_HOTTER;
  if (pct > 60) return METER_WARM;
  return METER_COOL;
}
