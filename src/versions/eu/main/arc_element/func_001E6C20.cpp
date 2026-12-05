// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields 0x310 further on (0x520 for the tail), and PAL's screen scale and centre.

#define PAL_GS_X(x) ((s32)(((x) + 1728.0f) * 16.0f))
#define PAL_GS_Y(y) ((s32)(((y) * 0.5462963f + 1920.0f) * 16.0f))

// Writes the GIF vertex data for the arc's tick marks: the colour is blended from
// g_arcTickColorFrom to g_arcTickColorTo by a fade value that moves over 0.2 s (fade 0 up, fade 1
// down) since fadeSince, then each visible tick's vertices are added.
void WriteArcTickVertices(PalHeldItemSparkle* self, PacketWriter* buf)
{
    Rgba4 c;
    f32 t;
    // Fade 0 brightens over 0.2 s, fade 1 dims
    switch (self->fade) {
    case 0:
        t = FadeClamp::Of((g_elapsedTime - self->fadeSince) * 5.0f, 0.0f, 1.0f);
        break;
    case 1:
        t = FadeClamp::Of(1.0f - (g_elapsedTime - self->fadeSince) * 5.0f, 0.0f, 1.0f);
        break;
    }
    BeginGifTag(buf, 0, 1, 1);
    {
        Rgba4 a = g_arcTickColorFrom;
        Rgba4 b = g_arcTickColorTo;
        Rgba4 r;
        r.r = ColorLerp::Of(a.r, b.r, t);
        r.g = ColorLerp::Of(a.g, b.g, t);
        r.b = ColorLerp::Of(a.b, b.b, t);
        r.a = ColorLerp::Of(a.a, b.a, t);
        c = r;
    }
    AddGifRgbaEntry(buf, *(u32*)&c);
    // A strip: the cap at the first point, a tick out from each point, the cap past the last
    BeginGifTag(buf, 0x44, 1, 4);
    f32 x0 = self->x + self->edgeFrom;
    f32 y0 = self->y + 63.152542f;
    f32 xe = self->x + self->edgeTo;
    s32 first, last;
    GetArcVisibleRange(self, &first, &last);
    SparklePoint* e = &self->pts[first];
    f32 len = self->lineLen;
    f32 xa = x0 + e->x * 63.152542f;
    f32 xb = x0 + (len + 63.152542f) * e->x;
    f32 ya = y0 + e->y * 63.152542f;
    f32 yb = ya - len;
    AddGifXyzfEntry(buf, PAL_GS_X(xe), PAL_GS_Y(ya), 0, 0);
    AddGifXyzfEntry(buf, PAL_GS_X(xe), PAL_GS_Y(yb), 0, 0);
    AddGifXyzfEntry(buf, PAL_GS_X(xa), PAL_GS_Y(ya), 0, 0);
    AddGifXyzfEntry(buf, PAL_GS_X(xb), PAL_GS_Y(yb), 0, 0);
    for (s32 i = first; i < last; i++) {
        e = &self->pts[i];
        xa = x0 + e->x * 63.152542f;
        ya = y0 + e->y * 63.152542f;
        xb = x0 + (self->lineLen + 63.152542f) * e->x;
        yb = y0 + (self->lineLen + 63.152542f) * e->y;
        AddGifXyzfEntry(buf, PAL_GS_X(xa), PAL_GS_Y(ya), 0, 0);
        AddGifXyzfEntry(buf, PAL_GS_X(xb), PAL_GS_Y(yb), 0, 0);
    }
    xa = x0 + e->nextX * 63.152542f;
    ya = y0 + e->nextY * 63.152542f;
    yb = ya + self->lineLen;
    xb = x0 + (self->lineLen + 63.152542f) * e->nextX;
    AddGifXyzfEntry(buf, PAL_GS_X(xa), PAL_GS_Y(ya), 0, 0);
    AddGifXyzfEntry(buf, PAL_GS_X(xb), PAL_GS_Y(yb), 0, 0);
    AddGifXyzfEntry(buf, PAL_GS_X(xe), PAL_GS_Y(ya), 0, 0);
    AddGifXyzfEntry(buf, PAL_GS_X(xe), PAL_GS_Y(yb), 0, 0);
}
