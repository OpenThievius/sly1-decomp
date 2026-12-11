// SPDX-License-Identifier: CC0-1.0
// The 33 LevelEntry records of 0x2C bytes at g_levelEntries (.rodata; global_tables.cpp defines them):
// per level, what InitCommentaryPromptElement gives the world when the level starts: its Master Thief
// Sprint's time (replacing the world's when nonzero), and its commentary stream and credits text (only
// where the world has none of its own; PAL's entries have no commentary).
// FindLevelEntry (commentary_best_time.cpp) looks one up by the level's id. Written for this project
// from what retail's code does (globals.tsv). The label runs 0x5B8 bytes to g_unitXVector: 33 entries
// and the padding to 16 bytes.
#ifndef LEVEL_ENTRY_H
#define LEVEL_ENTRY_H

#include "common.h"

struct LevelEntry {
    s32 levelId;            // 0x00: FindLevelEntry's key, (episode << 8) | level
    f32 timerDuration;      // 0x04: the sprint's time, seconds (World::timerDuration; 0 keeps the world's)
#ifdef VERSION_EU
    // PAL has no record: FindLevelEntry (PAL 0x1E0CB0) steps 12 bytes up to +0x18C.
    const char* credits;    // 0x08
#else
    // 0x08: the key record (KeyRecord's layout) of the level's commentary, streamed as a voice
    // (World::commentaryRecord, StartLockedStreamVoice); its words 1 and 7 differ while there is one
    u32 commentary[8];
    const char* credits;    // 0x28: World::creditsText where the world has none
#endif
};

#ifdef VERSION_EU
typedef char check_LevelEntry[sizeof(LevelEntry) == 0xC ? 1 : -1];
#else
typedef char check_LevelEntry[sizeof(LevelEntry) == 0x2C ? 1 : -1];
#endif

extern const LevelEntry g_levelEntries[33];    // global_tables.cpp

#endif
