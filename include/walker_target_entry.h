// SPDX-License-Identifier: CC0-1.0
// A state walker an object drives, and the states it sends it to when it turns on and off: a door's
// or a lamp's walker, driven by a trigger, an alarm, a patrol stop or an arrival point.
// SetWalkerTarget fills a table of them from the level data, SendWalkersToTargets applies one.
#ifndef WALKER_TARGET_ENTRY_H
#define WALKER_TARGET_ENTRY_H

#include "common.h"

struct WalkerTarget {
    s32 id;                 // the object the walker is on
    s32 graphId;            // the state graph the walker runs on; OBJECT_ID_NONE for any
    s32 onState;            // STATE_WALKER_KEY_NONE leaves the walker alone
    s32 offState;
};

#endif
