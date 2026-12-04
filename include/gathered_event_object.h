// SPDX-License-Identifier: CC0-1.0
// The gathered event object record.
#ifndef GATHERED_EVENT_OBJECT_H
#define GATHERED_EVENT_OBJECT_H

#include "common.h"

// An object an animation's events name, as the cone agent reads it: a StateResetObject
// (state_reset_object.h), whose group it creates when there is none.
struct GatheredEventObject {
    u8 pad0[0x328];
    s32 group;              // 0x328: StateResetObject::group, the reset group it is in, 0 for none
};
struct GatheredObjects { s32 count; GatheredEventObject** items; };

#endif
