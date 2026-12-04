// SPDX-License-Identifier: CC0-1.0
// Draws a pulsing centred text label (scale follows a sine of the clock) at an offset from the owner's position.
struct Font_eu_1AE500 { u8 pad0[8]; s32 units; u8 pad1[0x3C]; f32 scale; };
struct Obj_eu_1AE500 { u8 pad0[0x52C]; f32 f52C; f32 f530; u8 pad1[0x544 - 0x534]; f32 f544; f32 f548; };
extern f32 D_eu_00262B68;
extern char D_eu_0024E350[];
extern u8 D_eu_00263590[];
void DrawScreenElementText(void* self);
f32 WrapAngle(f32 x);
extern "C" f32 Cosine(f32 x);
f32 MeasureFontString(Font* self, const char* s);
void SetTextLayoutVerticalPlacement(void* out, s32 v);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);

void DrawHintGlyphElement(Obj_eu_1AE500* self)
{
    u8 out[0x20];
    s32 tmp[4];
    Font_eu_1AE500* font;
    f32 s;
    f32 w;
    f32 h;
    s32 color = (s32)0xFF808080;
    DrawScreenElementText(self);
    f32 half = 0.5f;
    f32 s1 = Cosine(WrapAngle(D_eu_00262B68 * 8.0f)) * half + half;
    font = (Font_eu_1AE500*)GetFontById(1);
    s = s1 * 0.1f + 0.5f;
    PushFontScale((Font*)font, s, s);
    w = MeasureFontString((Font*)font, D_eu_0024E350);
    h = (f32)font->units * font->scale;
    ((TextBoxLayout*)out)->Pos(((self->f52C + 2.0f) + self->f544 * half) - w * half, ((self->f530 + 14.0f) + self->f548 * half) - h * half);
    ((TextBoxLayout*)out)->Size(w, h);
    tmp[0] = color;
    ((TextBoxLayout*)out)->Color(tmp);
    ((TextBoxLayout*)out)->SetHorizontalAlign(0);
    ((TextBoxLayout*)out)->SetVerticalAlign(0);
    SetTextLayoutVerticalPlacement(out, 0);
    DrawFontString((Font*)font, D_eu_0024E350, (TextBoxLayout*)out, 0, (PacketWriter*)D_eu_00263590);
    PopFontScale((Font*)font);
}
