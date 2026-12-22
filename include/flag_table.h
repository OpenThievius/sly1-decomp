// SPDX-License-Identifier: CC0-1.0
// The flag table at g_flagTable (.data, 0x430 bytes): flags objects take an index of
// (TakeFlagTableIndex) and set, clear and test (SetFlagTableBit, ClearFlagTableBit,
// TestFlagTableBit), with a snapshot SaveFlagTableSnapshot takes and RestoreFlagTableSnapshot puts
// back. signal_repeater.cpp defines its functions; switch.cpp calls them too.
#ifndef FLAG_TABLE_H
#define FLAG_TABLE_H

#include "common.h"
#include "placed_object.h"

// The flags a table holds, one bit each.
#define FLAG_TABLE_FLAG_CAPACITY 4096

struct FlagBits {
    s32 count;              // the flags set (SetFlagTableBit, ClearFlagTableBit, ResetFlagTable); saved and
                            // restored with the table, never read
    u8 bits[FLAG_TABLE_FLAG_CAPACITY / 8];
};

struct FlagTable {
    u8 reserved[4];         // no code reads or writes it
    s32 nextIndex;          // the last index TakeFlagTableIndex gave out (RestoreFlagTableSnapshot clears it)
    FlagBits live;          // the flags (TestFlagTableBit reads bit n of the table's bytes)
    s32 changed;            // set when a bit changes; SaveFlagTableSnapshot and RestoreFlagTableSnapshot clear it
    Vec4 point;             // where the last flag was raised (UpdateSignalRepeater), FLT_MAX when cleared
    FlagBits saved;         // the snapshot
    s32 checkpointArrivalPointId; // the two words SaveFlagTableSnapshot keeps for StartScreenFadeFromFlagTable
    s32 checkpointArrivalScopeId;
    s32 hasCheckpointArrival; // 1 once SaveFlagTableSnapshot has stored them
};

typedef char check_FlagBits[sizeof(FlagBits) == 0x204 ? 1 : -1];
typedef char check_FlagTable[sizeof(FlagTable) == 0x430 ? 1 : -1];

#endif
