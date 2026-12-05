// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's overlay height is 468.61017 where US has 492.80002.
void DrawScreenFade(ScreenFade* self)
{
    if (g_currentWorld != 0 && g_screenFade.mode != SCREEN_FADE_MODE_IDLE) {
        // Only the quick and slow styles draw; the slow one uses the triangle set when there is one.
        // (Written with a jump into the sprite step: the if/else and switch forms reorder retail's
        // style tests.)
        s32 style = self->style;
        if (style != SCREEN_FADE_STYLE_SLOW) {
            if (style < SCREEN_FADE_STYLE_MAP) {
                if (style == SCREEN_FADE_STYLE_QUICK) goto drawSprite;
            }
            return;
        }
        if (g_coloredTriangleSet != 0) {
            DrawColoredTriangles(g_coloredTriangleSet, self->opacity);
            return;
        }
    drawSprite:
        // A black sprite over the whole screen.
        f32 alpha = self->opacity * 255.0f;
        WriteColoredSpritePacket(0, 0, 0, (s32)alpha, 0.0f, 0.0f, SCREEN_WIDTH, PAL_SCREEN_HEIGHT, &g_gsPacketWriter);
    }
}
