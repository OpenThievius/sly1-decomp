// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's own definition: draws a rectangle outline, or the visible rows of the outline, with PAL's object layout.

void WriteArcOutlineVertices(PalHeldItemSparkle* self, PacketWriter* c, s32 k)
{
    if (g_displayMode == 4) {
        f32 y = self->shownY;
        f32 x = self->shownX;
        s32 x0 = (s32)((x + 1728.0f) * 16.0f);
        s32 y0 = (s32)((y * 0.5462963f + 1920.0f) * 16.0f);
        AddGifXyzfNoDrawEntry(c, x0, y0, k, 0);
        AddGifXyzfNoDrawEntry(c, x0, (s32)(((y + self->h) * 0.5462963f + 1920.0f) * 16.0f), k, 0);
        AddGifXyzfEntry(c, (s32)(((x + self->w) + 1728.0f) * 16.0f), y0, k, 0);
        y = y + self->h;
        x = x + self->w;
        AddGifXyzfEntry(c, (s32)((x + 1728.0f) * 16.0f), (s32)((y * 0.5462963f + 1920.0f) * 16.0f), k, 0);
    } else {
        s32 r[2];
        GetArcVisibleRange(self, &r[0], &r[1]);
        if (r[0] != r[1]) {
            f32 a = self->y + 63.152542f;
            f32 b = self->x + self->edgeTo;
            f32 bx = self->x + self->edgeFrom;
            s32 x0, y0, i;
            f32 t;
            y0 = (s32)(((a + self->pts[r[0]].y * 63.152542f) * 0.5462963f + 1920.0f) * 16.0f);
            x0 = (s32)((b + 1728.0f) * 16.0f);
            t = bx + self->pts[r[0]].x * 63.152542f;
            AddGifXyzfNoDrawEntry(c, x0, y0, k, 0);
            AddGifXyzfNoDrawEntry(c, (s32)((t + 1728.0f) * 16.0f), y0, k, 0);
            for (i = r[0]; i < r[1]; i++) {
                SparklePoint* p = &self->pts[i];
                t = bx + p->nextX * 63.152542f;
                s32 x = (s32)((b + 1728.0f) * 16.0f);
                y0 = (s32)(((a + p->nextY * 63.152542f) * 0.5462963f + 1920.0f) * 16.0f);
                AddGifXyzfEntry(c, x, y0, k, 0);
                AddGifXyzfEntry(c, (s32)((t + 1728.0f) * 16.0f), y0, k, 0);
            }
        }
    }
}
