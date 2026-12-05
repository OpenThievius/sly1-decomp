// SPDX-License-Identifier: CC0-1.0
// PAL's level table entry (US LevelInfo, level_info.h): PAL's table (D_eu_002490F0) holds 46
// entries of 0xAC bytes. Only PAL's own definitions use it. Written for this project from what
// PAL's code does.
#ifndef PAL_LEVEL_INFO_H
#define PAL_LEVEL_INFO_H

#include "identity_key.h"
#include "level_info.h"

// The languages PAL plays in: a level has a world key for each.
#define PAL_LANGUAGE_COUNT 5

struct PalLevelInfo {
    IdentityKey keys[PAL_LANGUAGE_COUNT];    // 0x00: five keys of the level's world, any of which finds it
                            // (FindLevelInfoByAnyKey); one per language [inference]
    s32 id;                 // 0xA0: (episode << 8) | level
    s32 nameId;             // 0xA4: the level's name, as a text id (GetLevelName)
    u32 flags;              // 0xA8: LevelFlag bits: what the level has
};

typedef char check_PalLevelInfo[sizeof(PalLevelInfo) == 0xAC ? 1 : -1];

extern PalLevelInfo D_eu_002490F0[LEVEL_INFO_COUNT];  // PAL's level table

#endif
