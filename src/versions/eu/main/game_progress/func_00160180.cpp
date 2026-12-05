// SPDX-License-Identifier: CC0-1.0
// The level's key for the language being played. PAL: a level has one 32-byte key per language,
// and the lookup advances the pointer from FindLevelInfo by D_eu_00263710 of them; 0 for no level.
extern s32 D_eu_00263710;

void* LookupLevelInfo(s32 id)
{
    u8* level = (u8*)FindLevelInfo(id);
    if (level == 0) {
        return 0;
    }
    return level + D_eu_00263710 * sizeof(IdentityKey);  // PalLevelInfo::keys[language]
}
