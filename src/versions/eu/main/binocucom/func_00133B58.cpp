// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the colour phase at 0x598, and the 512-line screen: other y scale and offset, other line positions.

void DrawBinocucomRim(PalBinocucomScreen* self, PacketWriter* gs)
{
    BinocucomColor c0;
    BinocucomColor c1;
    BinocucomColor c2;
    f32 step = 1.0f / 24.0f;
    f32 t;
    // Three colours a quarter turn apart along the colour wave.
    t = 0.5f - Cosine(self->colorPhase) * 0.5f;
    c0 = RimColorMix::Mix(g_binocucomDarkBlue, g_binocucomBlue, t);
    t = 0.5f - Cosine(self->colorPhase + 1.5707964f) * 0.5f;
    c1 = RimColorMix::Mix(g_binocucomDarkBlue, g_binocucomBlue, t);
    t = 0.5f - Cosine(self->colorPhase + 3.1415927f) * 0.5f;
    c2 = RimColorMix::Mix(g_binocucomDarkBlue, g_binocucomBlue, t);
    s32 i;
    f32 x;

    // The inner strips along the top and bottom notched edges.
    BeginGifTag(gs, 0x8C, 2, 0x41);

    AddGifRgbaEntry(gs, *(u32*)&c2);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7ABB, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7ADE, 0, 0);
    x = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 v = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 sx = x * 640.0f;
        f32 shifted = v + 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&c2);
        s32 px = (s32)((sx + 1728.0f) * 16.0f);
        x += step;
        AddGifXyzfEntry(gs, px, (s32)((v * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&c1);
        AddGifXyzfEntry(gs, px, (s32)((shifted * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&c2);
    AddGifXyzfEntry(gs, 0x9400, 0x7ABB, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfEntry(gs, 0x9400, 0x7ADE, 0, 0);

    AddGifRgbaEntry(gs, *(u32*)&c2);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x80C2, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x80A0, 0, 0);
    x = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 v = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 sx = x * 640.0f;
        f32 shifted = v - 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&c2);
        s32 px = (s32)((sx + 1728.0f) * 16.0f);
        x += step;
        AddGifXyzfEntry(gs, px, (s32)((v * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&c1);
        AddGifXyzfEntry(gs, px, (s32)((shifted * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&c2);
    AddGifXyzfEntry(gs, 0x9400, 0x80C2, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfEntry(gs, 0x9400, 0x80A0, 0, 0);

    // The outer strips, 4 further from the centre.
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7ADE, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c0);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7B01, 0, 0);
    x = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 r = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 sx = x * 640.0f;
        f32 v = r + 4.0f;
        f32 shifted = v + 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&c1);
        s32 px = (s32)((sx + 1728.0f) * 16.0f);
        x += step;
        AddGifXyzfEntry(gs, px, (s32)((v * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&c0);
        AddGifXyzfEntry(gs, px, (s32)((shifted * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfEntry(gs, 0x9400, 0x7ADE, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c0);
    AddGifXyzfEntry(gs, 0x9400, 0x7B01, 0, 0);

    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x80A0, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c0);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x807D, 0, 0);
    x = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 r = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 sx = x * 640.0f;
        f32 v = r - 4.0f;
        f32 shifted = v - 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&c1);
        s32 px = (s32)((sx + 1728.0f) * 16.0f);
        x += step;
        AddGifXyzfEntry(gs, px, (s32)((v * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&c0);
        AddGifXyzfEntry(gs, px, (s32)((shifted * 0.5462963f + 1920.0f) * 16.0f), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfEntry(gs, 0x9400, 0x80A0, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c0);
    AddGifXyzfEntry(gs, 0x9400, 0x807D, 0, 0);
}
