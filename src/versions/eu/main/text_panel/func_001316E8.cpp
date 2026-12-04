// SPDX-License-Identifier: CC0-1.0
// PAL: the object's font and scroll position sit 0x28C later (0x59C, 0x5A0); each compass point is
// a text id, read into a text reader (0xC0 bytes, func_eu_0015DD18) that is measured
// (SumTextWidth) and drawn (func_eu_0015E7E0); the layout has a fourth word to clear
// (func_eu_001374E0) and the screen is PAL's 512 lines high.
struct Obj_eu_1316E8 {
    u8 pad0[0x59C];
    Font* font;
    f32 f5A0;
};

struct TextReader_eu_1316E8 { u8 bytes[0xC0]; };

void InitTextReaderFromTextTable(TextReader_eu_1316E8* out, s32 id, Font* font, s32 zero);
f32 SumTextWidth(TextReader_eu_1316E8* reader);
void DrawWrappedAlignedText(TextReader_eu_1316E8* reader, TextBoxLayout* layout, s32 zero, PacketWriter* gs);
void SetTextLayoutVerticalPlacement(TextBoxLayout* layout, s32 value);

struct Gfx_eu_1316E8 {
    static s32 ScreenX(f32 x)
    {
        return (s32)((x + 1728.0f) * 16.0f);
    }

    static s32 ScreenY(f32 y)
    {
        return (s32)((y * 0.5462963f + 1920.0f) * 16.0f);
    }
};

// The full-screen layout the compass points are drawn in: the screen's size, a colour written into
// a four-word buffer and passed by the buffer's address, and the other words cleared. Retail forms
// the layout's address again (addiu a0, sp, 0x240) for each of these six calls, as integration
// does with an inline function's unchanged pointer parameter, and passes the buffer from a spilled
// register, as it does with a pointer an inline function returns (docs/TOOLCHAIN.md, "Integration:
// an inline function's parameters and results (func_001316E8)").
struct ScreenLayout_eu_1316E8 {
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

void DrawCompassStrip(Obj_eu_1316E8* self, PacketWriter* gs)
{
    TextReader_eu_1316E8 sCur;
    TextReader_eu_1316E8 sPrev;
    TextReader_eu_1316E8 sNext;
    TextBoxLayout L;
    s32 i;
    f32 left = 273.0f;
    f32 bottom = 42.181820f;
    f32 top = 8.0f;
    f32 span = 94.0f;
    f32 step = 0.1f;
    f32 tick = 7.52000046f;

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
    AddGifRgbaEntry(gs, *(u32*)&g_arcTickColorTo);
    BeginGifTag(gs, 0x84, 1, 4);

    for (i = 0; i < 11; i++) {
        f32 x = left + ((f32)i - self->f5A0) * step * span;
        s32 x0 = Gfx_eu_1316E8::ScreenX(x);
        x += tick;
        AddGifXyzfNoDrawEntry(gs, x0, Gfx_eu_1316E8::ScreenY(top), 0, 0);
        s32 x1 = Gfx_eu_1316E8::ScreenX(x);
        AddGifXyzfNoDrawEntry(gs, x1, Gfx_eu_1316E8::ScreenY(top), 0, 0);
        s32 y = Gfx_eu_1316E8::ScreenY(bottom);
        AddGifXyzfEntry(gs, x0, y, 0, 0);
        AddGifXyzfEntry(gs, x1, y, 0, 0);
    }

    s32 grey = 0xFF808080;
    f32 half = 0.5f;
    f32 row = 6.0f;
    f32 a = WrapModulo(g_camera->ctl460.g08 + 0.39269909f, 6.2831855f);
    f32 w = g_compassLabelWidth + 4.0f;
    s32 cur = (s32)(a / 0.78539819f);
    s32 prev = (cur + 7) & 7;
    s32 next = (cur + 1) & 7;
    f32 frac = WrapModulo(a, 0.78539819f) / 0.78539819f;
    InitTextReaderFromTextTable(&sCur, ((s32*)g_compassDirectionNames)[cur], self->font, 0);
    InitTextReaderFromTextTable(&sPrev, ((s32*)g_compassDirectionNames)[prev], self->font, 0);
    InitTextReaderFromTextTable(&sNext, ((s32*)g_compassDirectionNames)[next], self->font, 0);
    f32 wCur = SumTextWidth(&sCur);
    f32 off = frac * w;
    f32 wPrev = SumTextWidth(&sPrev);
    f32 wNext = SumTextWidth(&sNext);
    f32 hPrev = (w - wPrev) * half;
    f32 hCur = (w - wCur) * half;
    f32 hNext = (w - wNext) * half;
    f32 xCur = 320.0f - (off - hCur);
    f32 xPrev = (320.0f - w) - (off - hPrev);
    f32 xNext = (w + 320.0f) - (off - hNext);

    ScreenLayout_eu_1316E8::Reset(&L, grey);

    L.h = (f32)self->font->height * self->font->sy;
    L.w = g_compassLabelWidth;
    *(PanelColor*)&L.color = PanelColor(g_arcTickColorFrom);
    L.x = xPrev;
    L.y = row;
    DrawWrappedAlignedText(&sPrev, &L, 0, gs);
    L.x = xNext;
    L.y = row;
    DrawWrappedAlignedText(&sNext, &L, 0, gs);

    {
        SpanHead q = { 0.0f, 4.0f, -4.0f };
        f32 t = q.c0 + frac * (q.c1 + frac * q.c2);
        *(PanelColor*)&L.color = BorderColorMix::Mix(g_arcTickColorFrom, PanelColor(0x32, 0x84, 0xB0, 0x80), t);
    }
    L.x = xCur;
    L.y = row;
    DrawWrappedAlignedText(&sCur, &L, 0, gs);

    BeginGifTag(gs, 0, 1, 0xE);
    AddGifRegisterWrite(gs, 0x40, 0xFF0000027F0000);
}
