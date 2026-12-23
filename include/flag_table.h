// SPDX-License-Identifier: CC0-1.0
// The flag table: what a level remembers of its objects across a lost life, one flag each
// (signal_repeater.cpp). A checkpoint takes a snapshot of it, which a reload puts back.
#ifndef FLAG_TABLE_H
#define FLAG_TABLE_H

#include "common.h"
#include "placed_object.h"

#define FLAG_TABLE_FLAG_CAPACITY 4096

struct FlagBits {
    s32 count;              // how many are set; unused
    u8 bits[FLAG_TABLE_FLAG_CAPACITY / 8];
};

struct FlagTable {
    u8 reserved[4];
    s32 nextIndex;          // the last index given to an object
    FlagBits live;
    s32 changed;            // a flag changed since the last snapshot
    Vec4 point;             // the place of the trigger shape Sly last saved in; FLAG_TABLE_NO_POINT for none
    FlagBits saved;         // the snapshot
    s32 checkpointArrivalPointId; // the arrival point of the last checkpoint, and the object it is looked up in
    s32 checkpointArrivalScopeId;
    s32 hasCheckpointArrival;
};

typedef char check_FlagBits[sizeof(FlagBits) == 0x204 ? 1 : -1];
typedef char check_FlagTable[sizeof(FlagTable) == 0x430 ? 1 : -1];

#endif
