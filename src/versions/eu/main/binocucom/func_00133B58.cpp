// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: US's DrawBinocucomRim with the colour phase at 0x598, on PAL's screen (the bottom edge's
// ends at y 256.6).

void DrawBinocucomRim(PalBinocucomScreen* self, PacketWriter* gs)
{
    BinocucomColor outerColor;
    BinocucomColor middleColor;
    BinocucomColor edgeColor;
    f32 stepWidth = 1.0f / 24.0f;
    f32 t;
    // Three colours from the dark blue to the blue, a quarter turn apart along the colour wave.
    t = 0.5f - Cosine(self->colorPhase) * 0.5f;
    outerColor = BinocucomColor::Blend(g_binocucomDarkBlue, g_binocucomBlue, t);
    t = 0.5f - Cosine(self->colorPhase + PI / 2.0f) * 0.5f;
    middleColor = BinocucomColor::Blend(g_binocucomDarkBlue, g_binocucomBlue, t);
    t = 0.5f - Cosine(self->colorPhase + PI) * 0.5f;
    edgeColor = BinocucomColor::Blend(g_binocucomDarkBlue, g_binocucomBlue, t);
    s32 i;
    f32 u;

    // The inner strips, from each notched edge 4 toward the centre (the edges end at y 80 and
    // 256.6), edgeColor to middleColor.
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_GOURAUD | GS_PRIM_ANTIALIAS, 2, GIF_REGS2(GIF_REG_RGBAQ, GIF_REG_XYZF2));

    AddGifRgbaEntry(gs, *(u32*)&edgeColor);
    AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(80.0f), 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&middleColor);
    AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(84.0f), 0, 0);
    u = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY + 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&edgeColor);
        s32 gsX = PalScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, PalScreenToGs::Y(edgeY), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&middleColor);
        AddGifXyzfEntry(gs, gsX, PalScreenToGs::Y(innerY), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&edgeColor);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(80.0f), 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&middleColor);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(84.0f), 0, 0);

    AddGifRgbaEntry(gs, *(u32*)&edgeColor);
    AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(256.61017f), 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&middleColor);
    AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(252.61017f), 0, 0);
    u = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY - 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&edgeColor);
        s32 gsX = PalScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, PalScreenToGs::Y(edgeY), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&middleColor);
        AddGifXyzfEntry(gs, gsX, PalScreenToGs::Y(innerY), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&edgeColor);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(256.61017f), 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&middleColor);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(252.61017f), 0, 0);

    // The outer strips, the next 4 toward the centre, middleColor to outerColor.
    AddGifRgbaEntry(gs, *(u32*)&middleColor);
    AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(84.0f), 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&outerColor);
    AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(88.0f), 0, 0);
    u = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY + 4.0f;
        f32 outerY = innerY + 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&middleColor);
        s32 gsX = PalScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, PalScreenToGs::Y(innerY), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&outerColor);
        AddGifXyzfEntry(gs, gsX, PalScreenToGs::Y(outerY), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&middleColor);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(84.0f), 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&outerColor);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(88.0f), 0, 0);

    AddGifRgbaEntry(gs, *(u32*)&middleColor);
    AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(252.61017f), 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&outerColor);
    AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(0.0f), PalScreenToGs::Y(248.61017f), 0, 0);
    u = 1.0f / 24.0f;
    for (i = 1; i < 24; i++)
    {
        f32 edgeY = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        f32 x = u * SCREEN_WIDTH;
        f32 innerY = edgeY - 4.0f;
        f32 outerY = innerY - 4.0f;
        AddGifRgbaEntry(gs, *(u32*)&middleColor);
        s32 gsX = PalScreenToGs::X(x);
        u += stepWidth;
        AddGifXyzfEntry(gs, gsX, PalScreenToGs::Y(innerY), 0, 0);
        AddGifRgbaEntry(gs, *(u32*)&outerColor);
        AddGifXyzfEntry(gs, gsX, PalScreenToGs::Y(outerY), 0, 0);
    }
    AddGifRgbaEntry(gs, *(u32*)&middleColor);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(252.61017f), 0, 0);
    AddGifRgbaEntry(gs, *(u32*)&outerColor);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(248.61017f), 0, 0);
}
