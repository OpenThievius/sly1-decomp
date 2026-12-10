// SPDX-License-Identifier: CC0-1.0
// PAL only: the level that has the key in any of its five languages (a key the same pointer or
// with the same two words), or 0.
#include "pal_level_info.h"
u8* FindLevelInfoByAnyKey(u8* key)
{
    IdentityKey* wanted = (IdentityKey*)key;
    s32 same;
    PalLevelInfo* level = (PalLevelInfo*)g_levelInfos;
    PalLevelInfo* end = level + LEVEL_INFO_COUNT;
    do {
        u32 language = 0;
        IdentityKey* levelKey = level->keys;
        do {
            if (wanted == levelKey) {
                same = 1;
            } else if (wanted == 0) {
                same = 0;
            } else if (levelKey == 0) {
                same = 0;
            } else {
                s32 wantedWords = wanted->signedWords[2] ^ wanted->signedWords[6];
                s32 levelWords = levelKey->signedWords[2] ^ levelKey->signedWords[6];
                same = wantedWords == levelWords;
            }
            language++;
            if (!same) {
                levelKey++;
                continue;
            }
            return (u8*)level;
        } while (language < PAL_LANGUAGE_COUNT);
        level++;
    } while (level < end);
    return 0;
}
