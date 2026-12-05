// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the packet comes before the rectangle, and positions are on PAL's field.
void DrawFontQuad(Font* self, u32 color, PacketWriter* writer, f32 x0, f32 y0, f32 x1, f32 y1,
                   f32 u0, f32 v0, f32 u1, f32 v1)
{
    color = FontColorToGs(color);
    AddGifRegListFloat(writer, color, 0.0f);
    AddGifUvRegListEntry(writer, (s32)(u0 * FONT_GS_SUBPIXELS), (s32)(v0 * FONT_GS_SUBPIXELS));
    AddGifXyzfRegListEntry(writer, PalScreenToGs::X(x0), PalScreenToGs::Y(y0), self->drawZ, 0);
    AddGifUvRegListEntry(writer, (s32)(u1 * FONT_GS_SUBPIXELS), (s32)(v1 * FONT_GS_SUBPIXELS));
    AddGifXyzfRegListEntry(writer, PalScreenToGs::X(x1), PalScreenToGs::Y(y1), self->drawZ, 0);
}
