// SPDX-License-Identifier: CC0-1.0
// PAL: the same pick as US's, reading the table's byte unsigned.
// The glyph of the cycling set to show now: one step every 0.2 s of elapsed time.
GlyphChar GetCyclingGlyph(void)
{
    s32 scaled = (s32)(g_elapsedTime * 5.0f);
    u32 divisor = GetStringLength((const char*)g_cyclingGlyphSet.p);
    return ((u8*)g_cyclingGlyphSet.p)[(u32)scaled % divisor];
}
