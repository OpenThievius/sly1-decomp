// SPDX-License-Identifier: CC0-1.0
// An entry of the keyed walker target tables the trigger zones, the alarms, the patrol stops and
// the transform sets keep (UpsertKeyedEntry adds or updates one, SetGatheredWalkerTargets applies a
// table of them, zone_collider.cpp): an object's id, a key it answers to (-1 any), and the states
// its state walker is set to. Written for this project from what retail's code does.
#ifndef WALKER_TARGET_ENTRY_H
#define WALKER_TARGET_ENTRY_H

#include "common.h"

struct WalkerTargetEntry {
    s32 id;                 // 0x00
    s32 key;                // 0x04: -1 matches any
    s32 onState;            // 0x08: when the flag is set
    s32 offState;           // 0x0C: otherwise
};

#endif
