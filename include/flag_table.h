// SPDX-License-Identifier: CC0-1.0
// The flag table at g_flagTable (.data, 0x430 bytes): flags objects
// take an index of (TakeFlagTableIndex) and set, clear and test (SetFlagTableBit,
// ClearFlagTableBit, TestFlagTableBit), with a snapshot SaveFlagTableSnapshot takes and
// RestoreFlagTableSnapshot puts back. signal_repeater.cpp defines its functions; switch.cpp
// calls them too. Written for this project from what the game's code does.
#ifndef FLAG_TABLE_H
#define FLAG_TABLE_H

#include "common.h"

struct FlagBits {
    s32 count;              // the flags set (SetFlagTableBit, ClearFlagTableBit, ResetFlagTable); saved and
                            // restored with the table, never read
    u8 bits[0x200];
};

struct FlagTable {
    u8 reserved[0x004];     // no code reads or writes it
    s32 nextIndex;          // the last index TakeFlagTableIndex gave out (RestoreFlagTableSnapshot clears it)
    FlagBits live;          // the flags (TestFlagTableBit reads bit n at 0xC + n / 8)
    s32 changed;            // set when a bit changes; SaveFlagTableSnapshot and RestoreFlagTableSnapshot clear it
    f32 point[4] __attribute__((aligned(16))); // where the last flag was raised (UpdateSignalRepeater), FLT_MAX when cleared
    FlagBits saved;         // the snapshot
    s32 checkpointArrivalKeyA; // the two words SaveFlagTableSnapshot keeps for StartScreenFadeFromFlagTable
    s32 checkpointArrivalKeyB;
    s32 hasCheckpointArrival; // 1 once SaveFlagTableSnapshot has stored them
};

typedef char check_FlagBits[sizeof(FlagBits) == 0x204 ? 1 : -1];
typedef char check_FlagTable[sizeof(FlagTable) == 0x430 ? 1 : -1];

#endif
