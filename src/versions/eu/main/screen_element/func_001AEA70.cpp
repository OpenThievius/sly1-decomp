// SPDX-License-Identifier: CC0-1.0
// PAL's static initialiser of the file: the same as US's, its first two arrays 0x45 elements long
// where US's are 0x39.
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
        // Each style: zeroed, its glyph, padding, scale 0.3 and the frame colour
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
