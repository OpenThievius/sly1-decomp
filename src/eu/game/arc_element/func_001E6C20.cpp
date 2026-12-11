// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields 0x310 further on (0x520 for the tail), and PAL's screen scale and center.

#define PAL_ARC_RADIUS 63.152542f

// Writes the arc's ticks: one blended strip, its color fading in 0.2 s (since fadeSince) to
// g_binocucomBlue while its speaker talks and to g_binocucomDarkBlue otherwise, from a flat cap at
// the edge by the first visible point, a tick pointing out from each visible point, to a cap past
// the last.
void WriteArcTickVertices(PalPortraitArc* self, PacketWriter* buf)
{
    Rgba4 tickColor;
    f32 amount;
    switch (self->fade) {
    case ARC_FADE_DIMMED:
        amount = FadeClamp::Of((g_elapsedTime - self->fadeSince) * ARC_GROW_RATE, 0.0f, 1.0f);
        break;
    case ARC_FADE_SPEAKING:
        amount = FadeClamp::Of(1.0f - (g_elapsedTime - self->fadeSince) * ARC_GROW_RATE, 0.0f, 1.0f);
        break;
    }
    BeginGifTag(buf, 0, 1, GIF_REG_RGBAQ);
    {
        Rgba4 from = g_binocucomBlue;
        Rgba4 to = g_binocucomDarkBlue;
        Rgba4 mixed;
        mixed.r = ColorLerp::Of(from.r, to.r, amount);
        mixed.g = ColorLerp::Of(from.g, to.g, amount);
        mixed.b = ColorLerp::Of(from.b, to.b, amount);
        mixed.a = ColorLerp::Of(from.a, to.a, amount);
        tickColor = mixed;
    }
    AddGifRgbaEntry(buf, *(u32*)&tickColor);
    BeginGifTag(buf, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 1, GIF_REG_XYZF2);
    f32 centerX = self->x + self->centerOffsetX;
    f32 centerY = self->y + PAL_ARC_RADIUS;
    f32 edgeX = self->x + self->edgeOffsetX;
    s32 first, last;
    GetArcVisibleRange(self, &first, &last);
    // The first cap: from the edge to the first point, as tall as a tick
    PortraitArcPoint* point = &self->pts[first];
    f32 tickLength = self->tickLength;
    f32 innerX = centerX + point->x * PAL_ARC_RADIUS;
    f32 outerX = centerX + (tickLength + PAL_ARC_RADIUS) * point->x;
    f32 innerY = centerY + point->y * PAL_ARC_RADIUS;
    f32 outerY = innerY - tickLength;
    AddGifXyzfEntry(buf, PalScreenToGs::X(edgeX), PalScreenToGs::Y(innerY), 0, 0);
    AddGifXyzfEntry(buf, PalScreenToGs::X(edgeX), PalScreenToGs::Y(outerY), 0, 0);
    AddGifXyzfEntry(buf, PalScreenToGs::X(innerX), PalScreenToGs::Y(innerY), 0, 0);
    AddGifXyzfEntry(buf, PalScreenToGs::X(outerX), PalScreenToGs::Y(outerY), 0, 0);
    // A tick from each point straight out from the center
    for (s32 i = first; i < last; i++) {
        point = &self->pts[i];
        innerX = centerX + point->x * PAL_ARC_RADIUS;
        innerY = centerY + point->y * PAL_ARC_RADIUS;
        outerX = centerX + (self->tickLength + PAL_ARC_RADIUS) * point->x;
        outerY = centerY + (self->tickLength + PAL_ARC_RADIUS) * point->y;
        AddGifXyzfEntry(buf, PalScreenToGs::X(innerX), PalScreenToGs::Y(innerY), 0, 0);
        AddGifXyzfEntry(buf, PalScreenToGs::X(outerX), PalScreenToGs::Y(outerY), 0, 0);
    }
    // The last cap: from the place after the last point back to the edge
    innerX = centerX + point->nextX * PAL_ARC_RADIUS;
    innerY = centerY + point->nextY * PAL_ARC_RADIUS;
    outerY = innerY + self->tickLength;
    outerX = centerX + (self->tickLength + PAL_ARC_RADIUS) * point->nextX;
    AddGifXyzfEntry(buf, PalScreenToGs::X(innerX), PalScreenToGs::Y(innerY), 0, 0);
    AddGifXyzfEntry(buf, PalScreenToGs::X(outerX), PalScreenToGs::Y(outerY), 0, 0);
    AddGifXyzfEntry(buf, PalScreenToGs::X(edgeX), PalScreenToGs::Y(innerY), 0, 0);
    AddGifXyzfEntry(buf, PalScreenToGs::X(edgeX), PalScreenToGs::Y(outerY), 0, 0);
}
