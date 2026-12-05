// SPDX-License-Identifier: CC0-1.0
// The id of the level that has this key in any language (FindLevelInfoByAnyKey), or -1.
u8* FindLevelInfoByAnyKey(u8* a0);

s32 GetLevelIdByKey(LevelInfo* key)
{
    u8* o = FindLevelInfoByAnyKey((u8*)key);
    s32 r;

    if (o != 0) {
        r = *(s32*)(o + 0xA0);
    } else {
        r = -1;
    }
    return r;
}
