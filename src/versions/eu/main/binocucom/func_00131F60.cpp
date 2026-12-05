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
        l->Size(640.0f, 468.610168f);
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
    BeginGifTag(gs, 0, 1, 0xE);
    AddGifRegisterWrite(gs, 0x47, 0x31001);
    AddGifRegisterWrite(gs, 0x42, 0x44);
    BeginGifTag(gs, 0x84, 5, 0x44441);
    // The zoom gauge: eight bands narrowing upward, lit up to the camera's zoom.
    for (s32 i = 0; i < 8; i++) {
        f32 zoom = g_camera->targetController.zoomFraction;
        const BinocucomColor* const lit = &g_binocucomBlue;
        const BinocucomColor* const dim = &g_binocucomDarkBlue;
        f32 step = 1.0f / 15.0f;
        f32 top = 348.610168f;
        f32 half = 0.5f;
        f32 lo = (f32)i * (1.0f / 9.0f);
        f32 hi = lo + step;
        f32 x0 = (1.0f - lo) * 55.0f - 9.0f;
        f32 x1 = ((1.0f - hi) * 55.0f + 1.0f) - 9.0f;
        f32 y0 = top - lo * 60.0f;
        f32 y1 = top - hi * 60.0f;
        BinocucomColor c = (lo + hi) * half <= zoom ? *lit : *dim;
        AddGifRgbaEntry(gs, *(u32*)&c);
        s32 sx0 = PalScreenToGs::X(320.0f - x0);
        s32 sy0 = PalScreenToGs::Y(y0);
        AddGifXyzfNoDrawEntry(gs, sx0, sy0, 0, 0);
        AddGifXyzfNoDrawEntry(gs, PalScreenToGs::X(x0 + 320.0f), sy0, 0, 0);
        s32 sy1 = PalScreenToGs::Y(y1);
        AddGifXyzfEntry(gs, PalScreenToGs::X(320.0f - x1), sy1, 0, 0);
        AddGifXyzfEntry(gs, PalScreenToGs::X(x1 + 320.0f), sy1, 0, 0);
    }
    if (self->state != BINOCUCOM_STATE_LOOK) {
        return;
    }
    // The two stick glyphs (each larger while its stick is pushed), with "Move" and "Zoom" beside
    // them.
    char buf[16];
    PalTextBoxLayout L;
    f32 row = 366.610168f;
    ControlLabelsLayout::Reset(&L, 0xFF808080);
    PadRecord* pad = (g_padRouting & 2) ? &g_padRecord : &g_blankPadRecord;
    Font* glyphs = GetFontById(1);
    Font* text = GetFontById(0);
    FormatToString(buf, D_eu_0024C520, 0x28);
    PalTextBoxLayout* lay = &L;
    lay->verticalAlign = TEXT_ALIGN_CENTER;
    lay->palVerticalAlign = TEXT_ALIGN_CENTER;
    L.w = 0.0f;
    L.h = 0.0f;
    f32 s = 0.4f;
    if (self->open != 0 && pad->stickMagnitude != 0.0f) {
        s = 0.5f;
    }
    PushFontScale(glyphs, s, s);
    L.x = 265.0f;
    L.y = row;
    DrawFontString(glyphs, buf, (TextBoxLayout*)&L, 0, gs);
    PopFontScale(glyphs);
    FormatToString(buf, D_eu_0024C520, 0x29);
    s = 0.4f;
    if (self->open != 0 && pad->secondStickMagnitude != 0.0f) {
        s = 0.5f;
    }
    PushFontScale(glyphs, s, s);
    L.x = 375.0f;
    L.y = row;
    DrawFontString(glyphs, buf, (TextBoxLayout*)&L, 0, gs);
    PopFontScale(glyphs);
    *(BinocucomColor*)&L.color = BinocucomColor(0x32, 0x84, 0xB0, 0x80);
    PushFontScale(text, 0.6f, 0.6f);
    PalTextBoxLayout& move = L;
    move.verticalAlign = TEXT_ALIGN_END;
    L.x = (f32)(320 - g_binocucomStickLabelOffset[0]);
    L.y = row;
    PalTextReader moveText;
    InitTextReaderFromTextTable(&moveText, 0x4F, text, 0);
    DrawWrappedAlignedText(&moveText, &L, 0, gs);
    L.verticalAlign = TEXT_ALIGN_START;
    L.x = (f32)(g_binocucomStickLabelOffset[0] + 320);
    L.y = row;
    PalTextReader zoomText;
    InitTextReaderFromTextTable(&zoomText, 0x50, text, 0);
    DrawWrappedAlignedText(&zoomText, &L, 0, gs);
    PopFontScale(text);
}
