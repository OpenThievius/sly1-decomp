// SPDX-License-Identifier: CC0-1.0
#include "pal_level_info.h"
// The id of the level that has this key in any language (FindLevelInfoByAnyKey), or -1.
u8* FindLevelInfoByAnyKey(u8* a0);

s32 GetLevelIdByKey(LevelInfo* worldKey)
{
    PalLevelInfo* level = (PalLevelInfo*)FindLevelInfoByAnyKey((u8*)worldKey);
    s32 id;

    if (level != 0) {
        id = level->id;
    } else {
        id = -1;
    }
    return id;
}
