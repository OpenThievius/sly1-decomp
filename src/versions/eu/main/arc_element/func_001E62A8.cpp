// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom's state at 0x570, the arc's own layout, radius and screen mapping.

// Writes the vertices of the arc's backing at depth `depth` (DrawArcOutlinePacket): while the
// Binocucom shows a cutscene caption, the element's whole box; otherwise a strip between the arc's
// edge and the shown part of its half circle, one row per point.
void WriteArcOutlineVertices(PalHeldItemSparkle* self, PacketWriter* packet, s32 depth)
{
    if (((PalBinocucomScreen*)&g_binocucomScreen)->state == BINOCUCOM_STATE_CUTSCENE_CAPTION) {
        f32 top = self->shownY;
        f32 left = self->shownX;
        s32 gsLeft = GIF_SCREEN_X(left);
        s32 gsTop = PAL_GIF_SCREEN_Y(top);
        AddGifXyzfNoDrawEntry(packet, gsLeft, gsTop, depth, 0);
        AddGifXyzfNoDrawEntry(packet, gsLeft, PAL_GIF_SCREEN_Y(top + self->h), depth, 0);
        AddGifXyzfEntry(packet, GIF_SCREEN_X(left + self->w), gsTop, depth, 0);
        AddGifXyzfEntry(packet, GIF_SCREEN_X(left + self->w), PAL_GIF_SCREEN_Y(top + self->h), depth, 0);
    } else {
        s32 range[2];
        GetArcVisibleRange(self, &range[0], &range[1]);
        if (range[0] != range[1]) {
            f32 centerY = self->y + PAL_ARC_RADIUS;
            f32 edgeX = self->x + self->edgeTo;
            f32 centerX = self->x + self->edgeFrom;
            s32 gsEdgeX, gsY, i;
            f32 pointX;
            // The first row: the edge and the first shown point
            gsY = PAL_GIF_SCREEN_Y(centerY + self->pts[range[0]].y * PAL_ARC_RADIUS);
            gsEdgeX = GIF_SCREEN_X(edgeX);
            pointX = centerX + self->pts[range[0]].x * PAL_ARC_RADIUS;
            AddGifXyzfNoDrawEntry(packet, gsEdgeX, gsY, depth, 0);
            AddGifXyzfNoDrawEntry(packet, GIF_SCREEN_X(pointX), gsY, depth, 0);
            // Then a row for each shown point's next one
            for (i = range[0]; i < range[1]; i++) {
                SparklePoint* point = &self->pts[i];
                pointX = centerX + point->nextX * PAL_ARC_RADIUS;
                // the edge converted again for each row: reusing gsEdgeX changes retail's code
                s32 rowEdgeX = GIF_SCREEN_X(edgeX);
                gsY = PAL_GIF_SCREEN_Y(centerY + point->nextY * PAL_ARC_RADIUS);
                AddGifXyzfEntry(packet, rowEdgeX, gsY, depth, 0);
                AddGifXyzfEntry(packet, GIF_SCREEN_X(pointX), gsY, depth, 0);
            }
        }
    }
}
