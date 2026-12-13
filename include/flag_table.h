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
    s32 count;              // 0x000: the flags set (SetFlagTableBit, ClearFlagTableBit, ResetFlagTable); saved and
                            // restored with the table, never read
    u8 bits[0x200];         // 0x004
};

struct FlagTable {
    u8 pad000[0x004];       // 0x000: no code reads or writes it
    s32 nextIndex;          // 0x004: the last index TakeFlagTableIndex gave out (RestoreFlagTableSnapshot clears it)
    FlagBits live;          // 0x008: the flags (TestFlagTableBit reads bit n at 0xC + n / 8)
    s32 changed;            // 0x20C: set when a bit changes; SaveFlagTableSnapshot and RestoreFlagTableSnapshot clear it
    f32 point[4] __attribute__((aligned(16))); // 0x210: where the last flag was raised (UpdateSignalRepeater), FLT_MAX when cleared
    FlagBits saved;         // 0x220: the snapshot
    s32 checkpointArrivalKeyA; // 0x424: the two words SaveFlagTableSnapshot keeps for StartScreenFadeFromFlagTable
    s32 checkpointArrivalKeyB; // 0x428
    s32 hasCheckpointArrival; // 0x42C: 1 once SaveFlagTableSnapshot has stored them
};

typedef char check_FlagBits[sizeof(FlagBits) == 0x204 ? 1 : -1];
typedef char check_FlagTable[sizeof(FlagTable) == 0x430 ? 1 : -1];

#endif
