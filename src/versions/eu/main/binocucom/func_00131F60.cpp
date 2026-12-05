// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's open flag and state sit 0x310 later (0x56C, 0x570); the gauge's top and the
// label row are 24.19 less and the screen is PAL's 512 lines high (the screen y scale); the layout
// has a fourth word (0x1C, func_eu_001374E0), and the words US writes at 0x14 and 0x18 are at 0x18
// and 0x1C; "%c" is at an address the tools do not pair; and "Move" and "Zoom" are text ids (0x4F,
// 0x50) read into text readers (0xC0 bytes, func_eu_0015DD18) and drawn with func_eu_0015E7E0, in
// the player's language.
extern const char D_eu_0024C520[]; // "%c", US g_characterFormat

void InitTextReaderFromTextTable(PalTextReader* out, s32 id, Font* font, s32 zero);
void DrawWrappedAlignedText(PalTextReader* reader, TextBoxLayout* layout, s32 zero, PacketWriter* gs);
void SetTextLayoutVerticalPlacement(TextBoxLayout* layout, s32 value);

// The full-screen layout, its colour written into a four-word buffer. The buffer is the inline
// function's own frame, which is allocated when the inline is expanded (so before the text readers,
// at 0x40) and whose address integration keeps in a pseudo with the address as its equivalent: a
// first reference that copies it (`word`) lets the store and the argument take the address itself,
// so retail forms it again (addiu a1, sp, 0x40) and stores at 0x40(sp); with `col.w` at each use
// the pseudo carries the address across Pos and Size in a saved register.
struct ControlLabelsLayout {
    static void Reset(TextBoxLayout* l, s32 color)
    {
        Quad4 col;
        l->Pos(0.0f, 0.0f);
        l->Size(SCREEN_WIDTH, PAL_SCREEN_HEIGHT);
        s32* word = col.w;
        *word = color;
        l->Color(word);
        l->SetHorizontalAlign(0);
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
    }
};

void DrawBinocucomZoomGaugeAndLabels(PalBinocucomScreen* self, PacketWriter* gs)
{
    BeginGifTag(gs, 0, 1, GIF_REG_AD);
    AddGifRegisterWrite(gs, GS_TEST_1, BINOCUCOM_TEST_COLOR_ONLY);
    AddGifRegisterWrite(gs, GS_ALPHA_1, GS_ALPHA_NORMAL);
    BeginGifTag(gs, GS_PRIM_TRIANGLE_STRIP | GS_PRIM_ANTIALIAS, 5, GIF_REGS5(GIF_REG_RGBAQ, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2, GIF_REG_XYZF2));
    // The zoom gauge, as US draws it (DrawBinocucomZoomGaugeAndLabels), above PAL's y 348.6.
    for (s32 i = 0; i < 8; i++) {
        f32 zoom = g_camera->targetController.zoomFraction;
        const BinocucomColor* const lit = &g_binocucomBlue;
        const BinocucomColor* const dim = &g_binocucomDarkBlue;
        f32 bandHeight = 1.0f / 15.0f;
        f32 gaugeBottom = 348.610168f;
        f32 half = 0.5f;
        f32 bandStart = (f32)i * (1.0f / 9.0f);
        f32 bandEnd = bandStart + bandHeight;
        f32 bottomHalfWidth = (1.0f - bandStart) * 55.0f - 9.0f;
        f32 topHalfWidth = ((1.0f - bandEnd) * 55.0f + 1.0f) - 9.0f;
        f32 bottomY = gaugeBottom - bandStart * 60.0f;
        f32 topY = gaugeBottom - bandEnd * 60.0f;
        BinocucomColor color = (bandStart + bandEnd) * half <= zoom ? *lit : *dim;
        AddGifRgbaEntry(gs, *(u32*)&color);
        s32 bottomLeft = PalScreenToGs::X(SCREEN_CENTER_X - bottomHalfWidth);
        s32 gsBottomY = PalScreenToGs::Y(bottomY);
        AddGifXyzfNoDrawEntry(gs, bottomLeft, gsBottomY, 0, 0);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(bottomHalfWidth + SCREEN_CENTER_X), gsBottomY, 0, 0);
        s32 gsTopY = PalScreenToGs::Y(topY);
        AddGifXyzfEntry(gs, PalScreenToGs::X(SCREEN_CENTER_X - topHalfWidth), gsTopY, 0, 0);
        AddGifXyzfEntry(gs, PalScreenToGs::X(topHalfWidth + SCREEN_CENTER_X), gsTopY, 0, 0);
    }
    if (self->state != BINOCUCOM_STATE_LOOK) {
        return;
    }
    // The two stick glyphs and the "Move" and "Zoom" labels, as US's, the labels read from the
    // text table (ids 0x4F and 0x50).
    char glyph[16];
    PalTextBoxLayout layout;
    f32 rowY = 366.610168f;
    ControlLabelsLayout::Reset(&layout, 0xFF808080);
    PadRecord* pad = (g_padRouting & PAD_ROUTING_HUD) ? &g_padRecord : &g_blankPadRecord;
    Font* glyphFont = GetFontById(1);
    Font* textFont = GetFontById(0);
    FormatToString(glyph, D_eu_0024C520, GLYPH_LEFT_STICK);
    PalTextBoxLayout* centred = &layout;
    centred->verticalAlign = TEXT_ALIGN_CENTER;
    centred->palVerticalAlign = TEXT_ALIGN_CENTER;
    layout.w = 0.0f;
    layout.h = 0.0f;
    f32 glyphScale = 0.4f;
    if (self->open != 0 && pad->stickMagnitude != 0.0f) {
        glyphScale = 0.5f;
    }
    PushFontScale(glyphFont, glyphScale, glyphScale);
    layout.x = 265.0f;
    layout.y = rowY;
    DrawFontString(glyphFont, glyph, (TextBoxLayout*)&layout, 0, gs);
    PopFontScale(glyphFont);
    FormatToString(glyph, D_eu_0024C520, GLYPH_RIGHT_STICK);
    glyphScale = 0.4f;
    if (self->open != 0 && pad->secondStickMagnitude != 0.0f) {
        glyphScale = 0.5f;
    }
    PushFontScale(glyphFont, glyphScale, glyphScale);
    layout.x = 375.0f;
    layout.y = rowY;
    DrawFontString(glyphFont, glyph, (TextBoxLayout*)&layout, 0, gs);
    PopFontScale(glyphFont);
    *(BinocucomColor*)&layout.color = BINOCUCOM_LIGHT_BLUE;
    PushFontScale(textFont, 0.6f, 0.6f);
    PalTextBoxLayout& moveLabel = layout;
    moveLabel.verticalAlign = TEXT_ALIGN_END;
    layout.x = (f32)(320 - g_binocucomStickLabelOffset[0]);
    layout.y = rowY;
    PalTextReader moveText;
    InitTextReaderFromTextTable(&moveText, 0x4F, textFont, 0);
    DrawWrappedAlignedText(&moveText, &layout, 0, gs);
    layout.verticalAlign = TEXT_ALIGN_START;
    layout.x = (f32)(g_binocucomStickLabelOffset[0] + 320);
    layout.y = rowY;
    PalTextReader zoomText;
    InitTextReaderFromTextTable(&zoomText, 0x50, textFont, 0);
    DrawWrappedAlignedText(&zoomText, &layout, 0, gs);
    PopFontScale(textFont);
}
