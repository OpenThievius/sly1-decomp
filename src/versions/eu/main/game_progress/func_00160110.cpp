// SPDX-License-Identifier: CC0-1.0
// The level with the id ((episode << 8) | level), or 0. PAL: the level table's entries are 0xAC
// bytes, the id at 0xA0.
extern u8 D_eu_002490F0[];

void* FindLevelInfo(s32 key)
{
    u8* p = D_eu_002490F0;
    u8* end = p + 0x1EE8;
    for (;;) {
        if (key != *(s32*)(p + 0xA0)) {
            p += 0xAC;
            if (p < end) {
                continue;
            }
            return 0;
        }
        return p;
    }
}
