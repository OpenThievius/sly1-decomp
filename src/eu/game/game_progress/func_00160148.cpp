// SPDX-License-Identifier: CC0-1.0
#include "pal_level_info.h"
// The name of the level with the id. PAL: the level's name is a text id (at 0xA4 of PAL's entry),
// and a missing level gives PAL's empty string.
extern char g_emptyText[];
void* FindLevelInfo(s32 key);
const char* GetTextTableEntry(s32 i);

char* GetLevelName(s32 id)
{
    PalLevelInfo* level = (PalLevelInfo*)FindLevelInfo(id);
    if (level != 0) {
        return (char*)GetTextTableEntry(level->nameId);
    }
    return g_emptyText;
}
