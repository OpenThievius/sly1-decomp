// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the spin at 0x598, and the 512-line screen: other y scale and offset, other line positions.

void DrawTextPanelBorders(PalCaptionBox* self, PacketWriter* gs)
{
    PanelColor c0;
    PanelColor c1;
    PanelColor c2;
    f32 step = 1.0f / 24.0f;
    f32 t;
    // Three colours a quarter turn apart along the spin.
    t = 0.5f - Cosine(self->spin) * 0.5f;
    c0 = BorderColorMix::Mix(g_arcTickColorTo, g_arcTickColorFrom, t);
    t = 0.5f - Cosine(self->spin + 1.5707964f) * 0.5f;
    c1 = BorderColorMix::Mix(g_arcTickColorTo, g_arcTickColorFrom, t);
    t = 0.5f - Cosine(self->spin + 3.1415927f) * 0.5f;
    c2 = BorderColorMix::Mix(g_arcTickColorTo, g_arcTickColorFrom, t);
    s32 i;
    f32 x;

    // The inner strips along curves A (top) and B (bottom).
    BeginGifTag(gs, 0x8C, 2, 0x41);

    AddGifRgbaEntry(gs, *(u32*)&c2);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7ABB, 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&c1);
    AddGifXyzfNoDrawEntry(gs, 0x6C00, 0x7ADE, 0, 0);
    x = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 v = EvalCurveSpan(&g_panelEdgeCurveA, i);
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
        f32 v = EvalCurveSpan(&g_panelEdgeCurveB, i);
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
        f32 r = EvalCurveSpan(&g_panelEdgeCurveA, i);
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
        f32 r = EvalCurveSpan(&g_panelEdgeCurveB, i);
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
