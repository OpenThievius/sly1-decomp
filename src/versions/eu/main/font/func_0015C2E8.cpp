// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the same scissor, its rows converted to PAL's 256-line field.
void SetFontClipRect(Font* unused, Vec4U* rect, PacketWriter* writer)
{
    if (rect != 0) {
        s32 right = (s32)(rect->x + rect->z) - 1;
        s32 bottom = (s32)((rect->y + rect->w) * PAL_GS_LINES_PER_UNIT) - 1;
        s32 top = (s32)(rect->y * PAL_GS_LINES_PER_UNIT);
        s32 left = (s32)rect->x;
        BeginGifTag(writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(writer, GS_SCISSOR_1, GS_SCISSOR(left, right, top, bottom));
    }
}
