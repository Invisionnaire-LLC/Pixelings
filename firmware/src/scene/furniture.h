// The desk, the laptop seen from behind, and the session's prop.
#pragma once

#include <stdint.h>

#include "pen.h"

void desk(const Pen& pen);
// A longer desk for several Clawds, from x0 to x1 (scene units), legs at
// both ends.
void longDesk(const Pen& pen, float x0, float x1);
void laptop(const Pen& pen, uint32_t now);
// A steaming mug, a plant or a rubber duck, picked by `deskSeed` (the mod's
// deskSince) the way clawd.ts picks it.
void prop(const Pen& pen, uint32_t deskSeed, uint32_t now);
