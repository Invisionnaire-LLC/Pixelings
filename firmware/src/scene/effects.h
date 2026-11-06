// Smoke, fire, flying code, the extinguisher's foam: clawd.ts's "Effects".
#pragma once

#include <stdint.h>

#include "pen.h"
#include "timing.h"

// Smoke, flames and embers for the heat level. While compacting (`doused`,
// `dousedAgo` the time since it began) the flames die down and steam rises.
// At a `station` only the flames from STATION_X0 to STATION_X1 burn.
void fire(const Pen& pen, int level, uint32_t now, bool doused, uint32_t dousedAgo, bool station = false);
// Code flying off the lid while he types; three glyphs picked from `rand`.
void code(const Pen& pen, uint32_t now, Random& rand);
// Bursts of foam from the nozzle to the lid, Clawd standing at `spotX`.
void spray(const Pen& pen, uint32_t now, float spotX);
// Foam piling up on the lid, `ago` since the spraying began.
void foam(const Pen& pen, uint32_t ago);
