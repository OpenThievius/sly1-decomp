// SPDX-License-Identifier: CC0-1.0
// The patrol stops an animation's object-callback events name, as GatherAnimationEventObjects
// hands them back to the cone guard.
#ifndef GATHERED_EVENT_OBJECT_H
#define GATHERED_EVENT_OBJECT_H

#include "common.h"

struct PatrolStop;  // patrol_stop.h
struct GatheredObjects { s32 count; PatrolStop** items; };

#endif
