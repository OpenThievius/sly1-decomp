// SPDX-License-Identifier: CC0-1.0
// PAL's lookup advances the pointer from FindLevelInfo by D_eu_00263710 32-byte entries, or 0.
extern s32 D_eu_00263710;

void* LookupLevelInfo(s32 id)
{
    u8* p = (u8*)FindLevelInfo(id);
    if (p == 0) {
        return 0;
    }
    return p + (D_eu_00263710 << 5);
}
