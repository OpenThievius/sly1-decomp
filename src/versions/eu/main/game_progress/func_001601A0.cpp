// SPDX-License-Identifier: CC0-1.0
// Returns the s32 at +0xA0 of the object func_eu_00160680 gives, or -1 when there is none.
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
