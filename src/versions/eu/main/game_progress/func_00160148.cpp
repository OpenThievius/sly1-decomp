// SPDX-License-Identifier: CC0-1.0
#include "pal_level_info.h"
// The name of the level with the id. PAL: the level's name is a text id (at 0xA4 of PAL's entry),
// and a missing level gives PAL's empty string D_eu_0027F0B0.
extern char D_eu_0027F0B0[];
void* FindLevelInfo(s32 key);
char* GetTextTableEntry(s32 id);

char* GetLevelName(s32 id)
{
    PalLevelInfo* level = (PalLevelInfo*)FindLevelInfo(id);
    if (level != 0) {
        return GetTextTableEntry(level->nameId);
    }
    return D_eu_0027F0B0;
}
