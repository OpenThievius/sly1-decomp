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
        l->Size(640.0f, 468.610168f);
        col.w[0] = color;
        l->Color(Words(col));
        l->SetHorizontalAlign(0);
        l->SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(l, 0);
    }
};

void DrawBinocucomCompass(PalBinocucomScreen* self, PacketWriter* gs)
{
    PalTextReader sCur;
    PalTextReader sPrev;
    PalTextReader sNext;
    PalTextBoxLayout L;
    s32 i;
    f32 left = 273.0f;
    f32 bottom = 42.181820f;
    f32 top = 8.0f;
    f32 span = 94.0f;
    f32 step = 0.1f;
    f32 tick = 7.52000046f;

    // The strip's backdrop: a dark sprite and a triangle pointing down at its middle.
    BeginGifTag(gs, 0x46, 6, 0x441EEE);
    AddGifRegisterWrite(gs, 0x47, 0x31001);
    AddGifRegisterWrite(gs, 0x42, 0x5A);
    AddGifRegisterWrite(gs, 0x40, 0x160004016E0111);
    AddGifRgbaEntry(gs, 0);
    AddGifXyzfEntry(gs, 0x7D10, 0x7845, 0, 0);
    AddGifXyzfEntry(gs, 0x82F0, 0x7970, 0, 0);
    BeginGifTag(gs, 0x43, 4, 0x4441);
    AddGifRgbaEntry(gs, 0x80000000);
    AddGifXyzfEntry(gs, 0x7D10, 0x7845, 0, 0);
    AddGifXyzfEntry(gs, 0x82F0, 0x7845, 0, 0);
    AddGifXyzfEntry(gs, 0x8000, 0x7970, 0, 0);
    BeginGifTag(gs, 0, 3, 0x1EE);
    AddGifRegisterWrite(gs, 0x47, 0x3F001);
    AddGifRegisterWrite(gs, 0x42, 0x44);
    AddGifRgbaEntry(gs, *(u32*)&g_binocucomDarkBlue);
    BeginGifTag(gs, 0x84, 1, 4);

    // Eleven tick marks, scrolled by compassScroll.
    for (i = 0; i < 11; i++) {
        f32 x = left + ((f32)i - self->compassScroll) * step * span;
        s32 tickLeft = PalScreenToGs::X(x);
        x += tick;
        AddGifXyzfNoDrawEntry(gs, tickLeft, PalScreenToGs::Y(top), 0, 0);
        s32 tickRight = PalScreenToGs::X(x);
        AddGifXyzfNoDrawEntry(gs, tickRight, PalScreenToGs::Y(top), 0, 0);
        s32 y = PalScreenToGs::Y(bottom);
        AddGifXyzfEntry(gs, tickLeft, y, 0, 0);
        AddGifXyzfEntry(gs, tickRight, y, 0, 0);
    }

    // The three compass points around the camera's heading, sliding with it; the middle one
    // brightens as it comes to the centre.
    s32 grey = 0xFF808080;
    f32 half = 0.5f;
    f32 row = 6.0f;
    f32 heading = WrapModulo(g_camera->targetController.yaw + 0.39269909f, 6.2831855f);
    f32 slotWidth = g_binocucomCompassLabelWidth + 4.0f;
    s32 cur = (s32)(heading / 0.78539819f);
    s32 prev = (cur + 7) & 7;
    s32 next = (cur + 1) & 7;
    f32 frac = WrapModulo(heading, 0.78539819f) / 0.78539819f;
    InitTextReaderFromTextTable(&sCur, ((s32*)g_binocucomCompassPoints)[cur], self->compassFont, 0);
    InitTextReaderFromTextTable(&sPrev, ((s32*)g_binocucomCompassPoints)[prev], self->compassFont, 0);
    InitTextReaderFromTextTable(&sNext, ((s32*)g_binocucomCompassPoints)[next], self->compassFont, 0);
    f32 wCur = SumTextWidth(&sCur);
    f32 off = frac * slotWidth;
    f32 wPrev = SumTextWidth(&sPrev);
    f32 wNext = SumTextWidth(&sNext);
    f32 hPrev = (slotWidth - wPrev) * half;
    f32 hCur = (slotWidth - wCur) * half;
    f32 hNext = (slotWidth - wNext) * half;
    f32 xCur = 320.0f - (off - hCur);
    f32 xPrev = (320.0f - slotWidth) - (off - hPrev);
    f32 xNext = (slotWidth + 320.0f) - (off - hNext);

    CompassStripLayout::Reset(&L, grey);

    L.h = (f32)self->compassFont->height * self->compassFont->sy;
    L.w = g_binocucomCompassLabelWidth;
    *(BinocucomColor*)&L.color = BinocucomColor(g_binocucomBlue);
    L.x = xPrev;
    L.y = row;
    DrawWrappedAlignedText(&sPrev, &L, 0, gs);
    L.x = xNext;
    L.y = row;
    DrawWrappedAlignedText(&sNext, &L, 0, gs);

    {
        Parabola fadeCurve = { 0.0f, 4.0f, -4.0f };
        f32 t = fadeCurve.constant + frac * (fadeCurve.linear + frac * fadeCurve.quadratic);
        *(BinocucomColor*)&L.color = RimColorMix::Mix(g_binocucomBlue, BinocucomColor(0x32, 0x84, 0xB0, 0x80), t);
    }
    L.x = xCur;
    L.y = row;
    DrawWrappedAlignedText(&sCur, &L, 0, gs);

    BeginGifTag(gs, 0, 1, 0xE);
    AddGifRegisterWrite(gs, 0x40, 0xFF0000027F0000);
}
