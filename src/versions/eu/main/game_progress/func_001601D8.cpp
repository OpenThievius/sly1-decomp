// SPDX-License-Identifier: CC0-1.0
#include "pal_level_info.h"
// What the level with the id has (LevelFlag bits: key, vault, sprint), or 0 when no level has it.
// PAL: over PAL's level entries (pal_level_info.h).
u32 GetLevelFlags(s32 id)
{
    PalLevelInfo* level = (PalLevelInfo*)FindLevelInfo(id);
    s32 flags = 0;
    if (level) {
        flags = level->flags;
    }
    return flags;
}
