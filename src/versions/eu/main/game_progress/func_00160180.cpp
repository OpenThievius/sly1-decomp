// SPDX-License-Identifier: CC0-1.0
#include "pal_language.h"
// The level's key for the language being played. PAL: a level has one 32-byte key per language,
// and the lookup advances the pointer from FindLevelInfo by g_languageIndex of them; 0 for no level.

void* LookupLevelInfo(s32 id)
{
    u8* level = (u8*)FindLevelInfo(id);
    if (level == 0) {
        return 0;
    }
    return level + g_languageIndex * sizeof(IdentityKey);  // PalLevelInfo::keys[language]
}
