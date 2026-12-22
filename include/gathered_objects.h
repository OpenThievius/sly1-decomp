// SPDX-License-Identifier: CC0-1.0
// The patrol stops of a guard's patrol clip, as GatherAnimationEventObjects finds them.
#ifndef GATHERED_OBJECTS_H
#define GATHERED_OBJECTS_H

#include "common.h"

struct PatrolStop;  // patrol_stop.h

struct GatheredPatrolStops {
    s32 count;
    PatrolStop** stops;
};

#endif
