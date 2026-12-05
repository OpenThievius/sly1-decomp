// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the object's small font and tick scroll sit 0x28C later (0x59C, 0x5A0); each compass point
// is a text id, read into a text reader (0xC0 bytes, func_eu_0015DD18) that is measured
// (SumTextWidth) and drawn (func_eu_0015E7E0); the layout has a fourth word to clear
// (func_eu_001374E0) and the screen is PAL's 512 lines high.
void InitTextReaderFromTextTable(PalTextReader* out, s32 id, Font* font, s32 zero);
f32 SumTextWidth(PalTextReader* reader);
void DrawWrappedAlignedText(PalTextReader* reader, TextBoxLayout* layout, s32 zero, PacketWriter* gs);
void SetTextLayoutVerticalPlacement(TextBoxLayout* layout, s32 value);

// The full-screen layout the compass points are drawn in: the screen's size, a colour written into
// a four-word buffer and passed by the buffer's address, and the other words cleared. Retail forms
// the layout's address again (addiu a0, sp, 0x240) for each of these six calls, as integration
// does with an inline function's unchanged pointer parameter, and passes the buffer from a spilled
// register, as it does with a pointer an inline function returns (docs/TOOLCHAIN.md, "Integration:
// an inline function's parameters and results (DrawBinocucomCompass)").
struct CompassStripLayout {
    static s32* Words(Quad4& q)
    {
        return q.w;
    }

    static void Reset(TextBoxLayout* l, s32 color)
    {
        Quad4 col;
        l->Pos(0.0f, 0.0f);
        l->Size(SCREEN_WIDTH, PAL_SCREEN_HEIGHT);
        col.w[0] = color;
        l->Color(Words(col));
        l->SetHorizontalAlign(0);
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
    }
};

// As US's (DrawBinocucomCompass), on PAL's screen: the window at y 8 to 42.2 is lines 4 to 22.
void DrawBinocucomCompass(PalBinocucomScreen* self, PacketWriter* gs)
{
    PalTextReader facedText;
    PalTextReader previousText;
    PalTextReader nextText;
    PalTextBoxLayout layout;
    s32 i;
    f32 windowLeft = 273.0f;
    f32 tickBottom = 42.181820f;
    f32 tickTop = 8.0f;
    f32 windowWidth = 94.0f;
    f32 tickSpacing = 0.1f;     // of the window's width
    f32 tickWidth = 7.52000046f;

    // The window: the compass's strip, its destination alpha cleared, then set inside a triangle
    // pointing down; what follows is drawn only there.
    BeginGifTag(gs, GS_PRIM_SPRITE | GS_PRIM_BLEND, 6, GIF_REGS6(GIF_REG_AD, GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA(GS_BLEND_ZERO, GS_BLEND_ZERO, GS_BLEND_DEST, GS_BLEND_DEST));
    AddGifRegisterWrite(gs, GS_SCISSOR_1, GS_SCISSOR(273, 366, 4, 22));
    AddGifRgbaEntry(gs, 0);
    AddGifXyzfEntry(gs, PalScreenToGs::X(273.0f), PalScreenToGs::Y(8.0f), 0, 0);
    AddGifXyzfEntry(gs, PalScreenToGs::X(367.0f), PalScreenToGs::Y(42.181820f), 0, 0);
    BeginGifTag(gs, GS_PRIM_TRIANGLE | GS_PRIM_BLEND, 4, GIF_REGS4(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    AddGifRgbaEntry(gs, 0x80000000);
    AddGifXyzfEntry(gs, PalScreenToGs::X(273.0f), PalScreenToGs::Y(8.0f), 0, 0);
    AddGifXyzfEntry(gs, PalScreenToGs::X(367.0f), PalScreenToGs::Y(8.0f), 0, 0);
    AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_CENTER_X), PalScreenToGs::Y(42.181820f), 0, 0);

    // Eleven tick marks in the dark blue, scrolled left by compassScroll spacings.
    BeginGifTag(gs, 0, 3, GIF_REGS3(GIF_REG_AD, GIF_REG_AD, GIF_REG_RGBAQ));
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COMPASS_WINDOW);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    AddGifRgbaEntry(gs, *(u32*)&g_binocucomDarkBlue);
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_ANTIALIAS, 1, GIF_REG_XYZF2);
    for (i = 0; i < 11; i++) {
        f32 x = windowLeft + ((f32)i - self->compassScroll) * tickSpacing * windowWidth;
        s32 tickLeft = PalScreenToGs::X(x);
        x += tickWidth;
        AddGifXyzfNoDrawEntry(gs, tickLeft, PalScreenToGs::Y(tickTop), 0, 0);
        s32 tickRight = PalScreenToGs::X(x);
        AddGifXyzfNoDrawEntry(gs, tickRight, PalScreenToGs::Y(tickTop), 0, 0);
        s32 bottomY = PalScreenToGs::Y(tickBottom);
        AddGifXyzfEntry(gs, tickLeft, bottomY, 0, 0);
        AddGifXyzfEntry(gs, tickRight, bottomY, 0, 0);
    }

    // The faced compass point and its neighbours, each centred in its slot, sliding with the
    // heading (US's comment).
    s32 grey = 0xFF808080;
    f32 half = 0.5f;
    f32 labelTop = 6.0f;
    f32 heading = WrapModulo(g_camera->targetController.yaw + PI / 8.0f, 2.0f * PI);
    f32 slotWidth = g_binocucomCompassLabelWidth + 4.0f;
    s32 faced = (s32)(heading / (PI / 4.0f));
    s32 previous = (faced + 7) & 7;
    s32 next = (faced + 1) & 7;
    f32 acrossSector = WrapModulo(heading, PI / 4.0f) / (PI / 4.0f);
    InitTextReaderFromTextTable(&facedText, ((s32*)g_binocucomCompassPoints)[faced], self->compassFont, 0);
    InitTextReaderFromTextTable(&previousText, ((s32*)g_binocucomCompassPoints)[previous], self->compassFont, 0);
    InitTextReaderFromTextTable(&nextText, ((s32*)g_binocucomCompassPoints)[next], self->compassFont, 0);
    f32 facedWidth = SumTextWidth(&facedText);
    f32 slide = acrossSector * slotWidth;
    f32 previousWidth = SumTextWidth(&previousText);
    f32 nextWidth = SumTextWidth(&nextText);
    f32 previousMargin = (slotWidth - previousWidth) * half;
    f32 facedMargin = (slotWidth - facedWidth) * half;
    f32 nextMargin = (slotWidth - nextWidth) * half;
    f32 facedX = SCREEN_CENTER_X - (slide - facedMargin);
    f32 previousX = (SCREEN_CENTER_X - slotWidth) - (slide - previousMargin);
    f32 nextX = (slotWidth + SCREEN_CENTER_X) - (slide - nextMargin);

    CompassStripLayout::Reset(&layout, grey);

    // The neighbours in blue.
    layout.h = (f32)self->compassFont->height * self->compassFont->sy;
    layout.w = g_binocucomCompassLabelWidth;
    *(BinocucomColor*)&layout.color = BinocucomColor(g_binocucomBlue);
    layout.x = previousX;
    layout.y = labelTop;
    DrawWrappedAlignedText(&previousText, &layout, 0, gs);
    layout.x = nextX;
    layout.y = labelTop;
    DrawWrappedAlignedText(&nextText, &layout, 0, gs);

    // The faced point from blue toward light blue along 4f - 4f^2 (written out, as US's).
    {
        Parabola brightness = { 0.0f, 4.0f, -4.0f };
        f32 t = brightness.constant + acrossSector * (brightness.linear + acrossSector * brightness.quadratic);
        *(BinocucomColor*)&layout.color = BinocucomColor::Blend(g_binocucomBlue, BINOCUCOM_LIGHT_BLUE, t);
    }
    layout.x = facedX;
    layout.y = labelTop;
    DrawWrappedAlignedText(&facedText, &layout, 0, gs);

    // The drawing rectangle back over PAL's whole field.
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_SCISSOR_1, GS_SCISSOR(0, 639, 0, 255));
}
