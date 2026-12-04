// SPDX-License-Identifier: CC0-1.0
// Searches the five entries of each 0xAC-byte record in D_eu_002490F0 for a0 (or one with the same two words) and returns the record, or 0.
extern u8 D_eu_002490F0[];
u8* FindLevelInfoByAnyKey(u8* a0)
{
    s32 v;
    u8* a5 = D_eu_002490F0;
    u8* end = a5 + 0x1EE8;
    do {
        u32 k = 0;
        u8* a2 = a5;
        do {
            if (a0 == a2) {
                v = 1;
            } else if (a0 == 0) {
                v = 0;
            } else if (a2 == 0) {
                v = 0;
            } else {
                s32 x = *(s32*)(a0 + 0x8) ^ *(s32*)(a0 + 0x18);
                s32 y = *(s32*)(a2 + 0x8) ^ *(s32*)(a2 + 0x18);
                v = x == y;
            }
            k++;
            if (v == 0) {
                a2 += 0x20;
                continue;
            }
            return a5;
        } while (k < 5);
        a5 += 0xAC;
    } while (a5 < end);
    return 0;
}
