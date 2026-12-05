// SPDX-License-Identifier: CC0-1.0
// PAL: the same initialiser as US's, its first two array constructions 0x45 entries long where
// US's are 0x39.
// The static initialiser GCC writes for this file's text styles (three empty array
// constructions, then the five styles), written as a function with the loops and stores it
// compiles to, as its _GLOBAL_$I$ below is, until the styles are built by constructors here; then
// the 16 bytes the linker left of two layout setters.
void ConstructScreenTextStyles(s32 initialize, s32 priority)
{
    if (priority == 0xFFFF && initialize) {
        s32 i;
        // the three arrays' element constructions, empty
        for (i = 0x44; i != -1; i--) {
        }
        for (i = 0x44; i != -1; i--) {
        }
        for (i = 3; i != -1; i--) {
        }
        // each style written out, as in US
        FillMemory(&g_framedElementStyle, 0, sizeof(FrameStyle));
        g_framedElementStyle.glyph = '-';
        g_framedElementStyle.paddingX = 2.0f;
        g_framedElementStyle.paddingY = 1.0f;
        g_framedElementStyle.scaleY = g_framedElementStyle.scaleX = 0.3f;
        g_framedElementStyle.color = 0xFF7D4B00;
        FillMemory(&g_pointerCaptionStyle, 0, sizeof(FrameStyle));
        g_pointerCaptionStyle.glyph = '-';
        g_pointerCaptionStyle.paddingX = 2.0f;
        g_pointerCaptionStyle.paddingY = -4.0f;
        g_pointerCaptionStyle.scaleY = g_pointerCaptionStyle.scaleX = 0.3f;
        g_pointerCaptionStyle.color = 0xFF7D4B00;
        FillMemory(&g_copiedCaptionStyle, 0, sizeof(FrameStyle));
        g_copiedCaptionStyle.glyph = '=';
        g_copiedCaptionStyle.paddingX = 2.0f;
        g_copiedCaptionStyle.paddingY = -4.0f;
        g_copiedCaptionStyle.scaleY = g_copiedCaptionStyle.scaleX = 0.3f;
        g_copiedCaptionStyle.color = 0xFF7D4B00;
        FillMemory(&g_titleStyle, 0, sizeof(FrameStyle));
        g_titleStyle.glyph = '-';
        g_titleStyle.paddingX = 2.0f;
        g_titleStyle.paddingY = -4.0f;
        g_titleStyle.scaleY = g_titleStyle.scaleX = 0.3f;
        g_titleStyle.color = 0xFF7D4B00;
        FillMemory(&g_promptStyle, 0, sizeof(FrameStyle));
        g_promptStyle.glyph = '-';
        g_promptStyle.paddingX = 2.0f;
        g_promptStyle.paddingY = -4.0f;
        g_promptStyle.scaleY = g_promptStyle.scaleX = 0.3f;
        g_promptStyle.color = 0xFF7D4B00;
    }
}
