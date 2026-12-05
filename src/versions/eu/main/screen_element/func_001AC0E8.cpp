// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: draws a gauge box (dark frame, a bar fading from red to grey), then the gauge's letter over
// it that shakes while the timer runs; the fields sit 0x310 later and the layout has a fourth word
// (func_eu_001374E0). D_eu_0027DB10 is PAL's g_gaugeFillRamp.
extern RampProfile D_eu_0027DB10;

void SetTextLayoutVerticalPlacement(PalTextBoxLayout* out, s32 flag);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);

void DrawGauge(PalGaugeBar* self)
{
    PalTextBoxLayout out;
    // For a moment after a change the fill flashes and the letter shakes
    f32 t = 0.0f;
    s32 flag = 0;
    if (self->changedAt != t) {
        f32 d = g_gameClock.time - self->changedAt;
        if (d < 0.5f) t = 1.0f - (d + d);
        flag = d < 0.75f;
    }
    u32 grey = 0xFF808080;
    // The dark bar, then the fill rising from its bottom, flashing from red to grey
    self->fill = ApproachValueWithRamp(self->fill, self->fillTarget, g_gameClock.dt, &D_eu_0027DB10, 0);
    f32 y = self->barH;
    f32 h = self->fill * y;
    y -= h;
    f32 w = self->barW;
    out.Pos(self->x + self->barX, self->y + self->barY);
    out.Size(w, y);
    {
        Quad4 tmp;
        tmp.w[0] = grey;
        out.Color(tmp.w);
    }
    out.SetHorizontalAlign(0);
    out.SetVerticalAlign(0);
    SetTextLayoutVerticalPlacement(&out, 0);
    {
    Rgba4 col;
    col.r = 0x20; col.g = 0x20; col.b = 0x20; col.a = 0xC0;
    WriteColoredSpritePacket(0x20, 0x20, 0x20, 0xC0, out.x, out.y, out.x + out.w, out.y + out.h, &g_gsPacketWriter);
    {
        out.x = self->x + self->barX;
        out.y = self->y + self->barY + y;
        out.w = self->barW;
        out.h = h;
        Rgba4 a, b;
        a.r = 0x60; a.g = 0; a.b = 0; a.a = 0xC0;
        b.r = 0xC0; b.g = 0xC0; b.b = 0xC0; b.a = 0xFF;
        LerpRgba4::Do(&col, &a, &b, t);
    }
    WriteColoredSpritePacket(col.r, col.g, col.b, col.a, out.x, out.y, out.x + out.w, out.y + out.h, &g_gsPacketWriter);
    }
    // The gauge's icon (glyph 0x7A), then its letter, shaking after a change
    PushFontScale(self->font, self->scale, self->scale);
    ElementFontView* text = (ElementFontView*)self->font;
    FontMethodEntry* ve = &text->vtbl[8];
    // the class's this-adjustment from its vtable, not a field
    ve->fn((u8*)self->font + ve->delta, self->x, self->y, 0x7A, out.color.value, &g_gsPacketWriter);
    f32 dx = 0.0f;
    f32 dy = dx;
    if (flag) {
        dx = Sine(g_gameClock.elapsed * 40.0f) * 8.0f;
        dy = Cosine(g_gameClock.elapsed * 15.0f) * 4.0f;
    }
    out.x = self->x + self->letterX + dx;
    out.y = self->y + self->letterY + dy;
    out.w = 0.0f;
    out.h = 0.0f;
    out.verticalAlign = TEXT_ALIGN_CENTER;
    out.palVerticalAlign = TEXT_ALIGN_CENTER;
    char str[2] = { self->letter + 0x72, 0 };
    DrawFontString(self->font, str, &out, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
