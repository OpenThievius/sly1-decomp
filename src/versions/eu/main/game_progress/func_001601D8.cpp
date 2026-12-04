// SPDX-License-Identifier: CC0-1.0
// Returns the field at 0xA8 of the object FindLevelInfo gives, or 0 when it gives none.
u32 GetLevelFlags(s32 id)
{
    u8* p = (u8*)FindLevelInfo(id);
    s32 v = 0;
    if (p) {
        v = *(s32*)(p + 0xA8);
    }
    return v;
}
