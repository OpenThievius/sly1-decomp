// SPDX-License-Identifier: CC0-1.0
// The 33 LevelEntry records of 0x2C bytes at g_levelEntries (.rodata; global_tables.cpp defines them): a level, a
// float, eight words and a name, which FindLevelEntry (commentary_best_time.cpp) looks up by the first word.
// Written for this project from what retail's code does (globals.tsv). The label runs 0x5B8
// bytes to g_unitXVector: 33 entries and the padding to 16 bytes.
#ifndef LEVEL_ENTRY_H
#define LEVEL_ENTRY_H

#include "common.h"

struct LevelEntry {
    s32 levelId;            // 0x00: FindLevelEntry's key
    f32 timerDuration;      // 0x04: the timer length of the level
#ifdef VERSION_EU
    // PAL has no record: FindLevelEntry (PAL 0x1E0CB0) steps 12 bytes up to +0x18C.
    const char* credits;    // 0x08
#else
    u32 record[8];          // 0x08
    const char* credits;    // 0x28
#endif
};

#ifdef VERSION_EU
typedef char check_LevelEntry[sizeof(LevelEntry) == 0xC ? 1 : -1];
#else
typedef char check_LevelEntry[sizeof(LevelEntry) == 0x2C ? 1 : -1];
#endif

extern const LevelEntry g_levelEntries[33];    // global_tables.cpp

#endif
