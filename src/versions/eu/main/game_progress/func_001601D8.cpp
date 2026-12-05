// SPDX-License-Identifier: CC0-1.0
// What the level with the id has (LevelFlag bits: key, vault, sprint), or 0 when no level has it.
// PAL: the flags are at 0xA8 of PAL's entry.
u32 GetLevelFlags(s32 id)
{
    u8* p = (u8*)FindLevelInfo(id);
    s32 v = 0;
    if (p) {
        v = *(s32*)(p + 0xA8);
    }
    return v;
}
