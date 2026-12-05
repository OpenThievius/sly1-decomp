// SPDX-License-Identifier: CC0-1.0
// The completion percentage shown on the pause screen (ComputeCompletionPercent in
// game_progress.cpp). PAL: each entry of the level table is 0xAC bytes, not 0x2C, with its two
// fields 0x80 further on.

s32 ComputeCompletionPercent(GameProgress* progress)
{
    u8* p = (u8*)progress;
    s32 total = 0;
    s32 done = 0;
    u32 i;
    s32 k;
    // A point per level outside episode 0 for its visit, and one per goal it has that is done.
    for (i = 0; i < 0x2E; i++) {
        u8* e = (u8*)g_levelInfos + i * 0xAC;
        u32 v = *(u32*)(e + 0xA0);
        s32 idx = (s32)v >> 8;
        if (idx != 0) {
            u32 flags = *(u32*)(e + 0xA8);
            u32* w = (u32*)(p + (idx * 0x44C + 0x10) + (v & 0xFF) * 0x78);
            u32 bit;
            total++;
            done += *w & 1;
            for (bit = 2; bit & 0xE; bit <<= 1) {
                if (flags & bit) {
                    total++;
                    if (*w & bit) done++;
                }
            }
        }
    }
    // A point per boss beaten.
    for (k = 0; k < 5; k++) {
        total++;
        if (*(u32*)(p + 0x8A4 + k * 0x44C) & 0x20) done++;
    }
    if (done == 0) return 0;
    if (done == total) return 100;
    return PercentClampS32::Of(done * 100 / total, 1, 99);
}
