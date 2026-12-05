// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's fields 0x28C later (the compass font at 0x59C, the frame cell at 0x520, the
// state at 0x570, the bands' packet at 0x5A4, the sequence at 0x5B0); the compass points are text ids,
// read into a text reader (0xC0 bytes) and measured from it, the widest starting from 0; and
// the bands sit lower and are scaled for PAL's 512 lines.
void SetupScreenElementText(PalScreenElement* self);
void ClearBinocucomScreen(PalBinocucomScreen* self);
void SetBinocucomState(PalBinocucomScreen* self, s32 mode);
void InitTextReaderFromTextTable(PalTextReader* out, s32 id, Font* font, s32 zero);
f32 SumTextWidth(PalTextReader* reader);


void SetupBinocucomScreen(PalBinocucomScreen* self)
{
    // The compass's smaller clone of the font, drawn only inside the compass's window, the text's
    // clone, and the frame style when its font is loaded.
    SetupScreenElementText(self);
    ClearBinocucomScreen(self);
    f32 heightScale = 0.8f;
    Font* compassFont = self->font->Clone(0.7f, heightScale);
    self->compassFont = compassFont;
    compassFont->useTestWord = 1;
    compassFont->testWord = BINOCUCOM_TEST_COMPASS_WINDOW;
    self->font = self->font->Clone(0.75f, heightScale);
    if (IsFontLoaded(2) != 0) {
        self->frame = &g_binocucomTextFrameStyle;
        self->frame->font = GetFontById(2);
    }
    // The widest compass point (read from the text table) sets the compass's label width.
    g_binocucomCompassLabelWidth = 0.0f;
    for (u32 i = 0; i < 8; i++) {
        PalTextReader reader;
        InitTextReaderFromTextTable(&reader, ((s32*)g_binocucomCompassPoints)[i], self->compassFont, 0);
        g_binocucomCompassLabelWidth = SumTextWidth(&reader) >? g_binocucomCompassLabelWidth;
    }
    self->state = -1;
    self->sequence = 0;
    SetBinocucomState(self, BINOCUCOM_STATE_OFF);

    // The lens mask, as US builds it (SetupBinocucomScreen) on PAL's screen.
    PushBackMemoryMark();
    f32 stepWidth = 1.0f / 24.0f;
    PacketWriter gs;
    InitGifPacket(&gs);
    UsePacketBufferMemory(&gs, 0x800, AllocateBackMemory(0x8000));
    BeginGifTag(&gs, 0, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ));
    AddGifRegisterWrite(&gs, GS_TEST_1, GS_TEST(0, 0, 0, 0, 0, 0, 1, GS_ZTEST_GREATER));
    AddGifRegisterWrite(&gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    BinocucomColor maskColor = g_binocucomMaskColor;
    maskColor.a = 0x60;
    AddGifRgbaEntry(&gs, *(u32*)&maskColor);
    BeginGifTag(&gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_BLEND, 1, GIF_REG_XYZF2);
    InitNotchedEdge(&g_binocucomTopEdge, &g_binocucomTopEdgeParabola, 0.171875f, 40.0f, 24);
    InitNotchedEdge(&g_binocucomBottomEdge, &g_binocucomBottomEdgeParabola, 0.171875f, -60.0f, 24);
    InitNotchedEdge(&g_binocucomReticleEdge, &g_binocucomReticleParabola, 0.2857143f, 8.0f, 24);
    s32 i;
    f32 u;
    // The top band: from the screen's top down to the top edge (its ends at y 80).
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), PalScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), PalScreenToGs::Y(80.0f), GS_DEPTH_NEAREST, 0);
    for (u = stepWidth, i = 1; i < 24; i++) {
        f32 x = u * SCREEN_WIDTH;
        f32 y = EvaluateNotchedEdge(&g_binocucomTopEdge, i);
        u += stepWidth;
        s32 gsX = ScreenToGs::X(x);
        AddGifXyzfEntry(&gs, gsX, PalScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
        AddGifXyzfEntry(&gs, gsX, PalScreenToGs::Y(y), GS_DEPTH_NEAREST, 0);
    }
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(0.0f), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(80.0f), GS_DEPTH_NEAREST, 0);
    // The bottom band: from the screen's bottom up to the bottom edge (its ends at y 256.6).
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), PalScreenToGs::Y(PAL_SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
    AddGifXyzfNoDrawEntry(&gs, ScreenToGs::X(0.0f), PalScreenToGs::Y(256.61017f), GS_DEPTH_NEAREST, 0);
    u = 1.0f / 24.0f;
    for (i = 1; i < 24; i++) {
        f32 x = u * SCREEN_WIDTH;
        f32 y = EvaluateNotchedEdge(&g_binocucomBottomEdge, i);
        u += stepWidth;
        s32 gsX = ScreenToGs::X(x);
        AddGifXyzfEntry(&gs, gsX, PalScreenToGs::Y(PAL_SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
        AddGifXyzfEntry(&gs, gsX, PalScreenToGs::Y(y), GS_DEPTH_NEAREST, 0);
    }
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(PAL_SCREEN_HEIGHT), GS_DEPTH_NEAREST, 0);
    AddGifXyzfEntry(&gs, ScreenToGs::X(SCREEN_WIDTH), PalScreenToGs::Y(256.61017f), GS_DEPTH_NEAREST, 0);
    DetachPacketBufferCopy(&gs, &self->lensMaskQwc, 0, &self->lensMaskPacket, 0x15);
    PopBackMemoryMark();
}
