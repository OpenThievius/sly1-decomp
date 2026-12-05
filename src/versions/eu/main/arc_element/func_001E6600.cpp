// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's object has its position at 0x52C, its 69 points at 0x590 and its edges at 0x116C; the
// radius is 63.152542 and the screen's y maps by 0.5462963 and 1920.

// Writes the arc's points (DrawArcTickPacket): a quad from the arc's edge to each shown point,
// its colour taken from the point's own toward grey by its level, then sparkle dots scattered at
// random over each point's span, more the brighter the point.
void WriteArcPointVertices(PalHeldItemSparkle* self, PacketWriter* buf)
{
    s32 first, last;
    GetArcVisibleRange(self, &first, &last);
    if (first == last) {
        return;
    }
    f32 centerX = self->x + self->edgeFrom;
    f32 centerY = self->y + PAL_ARC_RADIUS;
    f32 edgeX = self->x + self->edgeTo;
    // A blended strip quad from the edge to each point: its colour, then four corners
    BeginGifTag(buf, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    for (s32 i = first; i < last; i++) {
        SparklePoint* point = &self->pts[i];
        f32 pointX = centerX + point->x * PAL_ARC_RADIUS;
        f32 nextX = centerX + point->nextX * PAL_ARC_RADIUS;
        f32 pointY = centerY + point->y * PAL_ARC_RADIUS;
        f32 nextY = centerY + point->nextY * PAL_ARC_RADIUS;
        Rgba4 color;
        {
            Rgba4 from = *(Rgba4*)&point->colorB;
            Rgba4 to = *(Rgba4*)g_arcGreyColor;
            f32 amount = point->level;
            Rgba4 mixed;
            mixed.r = ColorLerp::Of(from.r, to.r, amount);
            mixed.g = ColorLerp::Of(from.g, to.g, amount);
            mixed.b = ColorLerp::Of(from.b, to.b, amount);
            mixed.a = ColorLerp::Of(from.a, to.a, amount);
            color = mixed;
        }
        AddGifRgbaEntry(buf, *(u32*)&color);
        s32 gsEdgeX = PalScreenToGs::X(edgeX);
        s32 gsPointY = PalScreenToGs::Y(pointY);
        AddGifXyzfEntry(buf, gsEdgeX, gsPointY, 0, 0);
        AddGifXyzfEntry(buf, PalScreenToGs::X(pointX), gsPointY, 0, 0);
        s32 gsNextY = PalScreenToGs::Y(nextY);
        AddGifXyzfEntry(buf, gsEdgeX, gsNextY, 0, 0);
        AddGifXyzfEntry(buf, PalScreenToGs::X(nextX), gsNextY, 0, 0);
    }
    // Then the sparkles: black at alpha 0x80, as points (primitive 0)
    BeginGifTag(buf, 0, 1, GIF_REG_RGBAQ);
    AddGifRgbaEntry(buf, 0x80000000);
    BeginGifTag(buf, 0, 1, GIF_REG_XYZF2);
    for (s32 i = first; i < last; i++) {
        SparklePoint* point = &self->pts[i];
        s32 sparkles = (s32)(point->level * 3.999f) + 2;
        if (sparkles != 0) {
            // Each over the box between the edge, the point and its next one
            f32 pointX = centerX + point->x * PAL_ARC_RADIUS;
            f32 nextX = centerX + point->nextX * PAL_ARC_RADIUS;
            // GNU minimum and maximum: the ternaries alone, or in another order, change retail's code
            f32 left = nextX <? (edgeX < pointX ? edgeX : pointX);
            f32 right = nextX >? (pointX < edgeX ? edgeX : pointX);
            f32 pointY = centerY + point->y * PAL_ARC_RADIUS;
            f32 nextY = centerY + point->nextY * PAL_ARC_RADIUS;
            for (s32 j = 0; j < sparkles; j++) {
                f32 x = RandomFloatInRange(left, right);
                f32 y = RandomFloatInRange(pointY, nextY);
                AddGifXyzfEntry(buf, PalScreenToGs::X(x), PalScreenToGs::Y(y), 0, 0);
            }
        }
    }
}
