// SPDX-License-Identifier: CC0-1.0
// Counts the levels of an episode that have a treasure key, a vault and a Master Thief Sprint
// (flag bits 2, 4 and 8), over PAL's 0xAC-byte level entries.
extern u8 D_eu_002490F0[];

void CountEpisodeLevelFlags(s32 key, s32* c1, s32* c2, s32* c3)
{
    *c3 = 0;
    *c2 = 0;
    *c1 = 0;
    u8* p = D_eu_002490F0;
    u8* end = p + 0x1EE8;
    do {
        if ((*(s32*)(p + 0xA0) >> 8) == key) {
            if (*(s32*)(p + 0xA8) & 2) {
                *c1 += 1;
            }
            if (*(s32*)(p + 0xA8) & 4) {
                *c2 += 1;
            }
            if (*(s32*)(p + 0xA8) & 8) {
                *c3 += 1;
            }
        }
        p += 0xAC;
    } while (p < end);
}
