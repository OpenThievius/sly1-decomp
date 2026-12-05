// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: draws a gauge box (dark frame, a bar fading from red to grey), then the gauge's letter over
// it that shakes while the timer runs; the fields sit 0x310 later and the layout has a fourth word
// (func_eu_001374E0). D_eu_0027DB10 is PAL's g_gaugeFillRamp.
extern RampProfile D_eu_0027DB10;

void SetTextLayoutVerticalPlacement(PalTextBoxLayout* layout, s32 flag);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);

void DrawGauge(PalGaugeBar* self)
{
    PalTextBoxLayout layout;
    // For a moment after a change the fill flashes and the letter shakes
    f32 flash = 0.0f;  // 1 at the change, falling to 0 over half a second
    s32 shaking = 0;
    if (self->changedAt != flash) {
        f32 sinceChange = g_gameClock.time - self->changedAt;
        if (sinceChange < 0.5f) flash = 1.0f - (sinceChange + sinceChange);
        shaking = sinceChange < 0.75f;
    }
    u32 grey = 0xFF808080;
    // The dark bar, then the fill rising from its bottom, flashing from red to grey
    self->fill = ApproachValueWithRamp(self->fill, self->fillTarget, g_gameClock.dt, &D_eu_0027DB10, 0);
    f32 emptyHeight = self->barH;
    f32 fillHeight = self->fill * emptyHeight;
    emptyHeight -= fillHeight;
    f32 barWidth = self->barW;
    layout.Pos(self->x + self->barX, self->y + self->barY);
    layout.Size(barWidth, emptyHeight);
    {
        Quad4 colorWord;
        colorWord.w[0] = grey;
        layout.Color(colorWord.w);
    }
    layout.SetHorizontalAlign(0);
    layout.SetVerticalAlign(0);
    SetTextLayoutVerticalPlacement(&layout, 0);
    {
    Rgba4 fillColor;
    fillColor.r = 0x20; fillColor.g = 0x20; fillColor.b = 0x20; fillColor.a = 0xC0;
    WriteColoredSpritePacket(0x20, 0x20, 0x20, 0xC0, layout.x, layout.y, layout.x + layout.w, layout.y + layout.h, &g_gsPacketWriter);
    {
        layout.x = self->x + self->barX;
        layout.y = self->y + self->barY + emptyHeight;
        layout.w = self->barW;
        layout.h = fillHeight;
        Rgba4 settled, flashed;
        settled.r = 0x60; settled.g = 0; settled.b = 0; settled.a = 0xC0;
        flashed.r = 0xC0; flashed.g = 0xC0; flashed.b = 0xC0; flashed.a = 0xFF;
        LerpRgba4::Do(&fillColor, &settled, &flashed, flash);
    }
    WriteColoredSpritePacket(fillColor.r, fillColor.g, fillColor.b, fillColor.a, layout.x, layout.y, layout.x + layout.w, layout.y + layout.h, &g_gsPacketWriter);
    }
    // The gauge's icon, then its letter, shaking after a change
    PushFontScale(self->font, self->scale, self->scale);
    GaugeIconFont* iconFont = (GaugeIconFont*)self->font;
    FontMethodEntry* drawGlyph = &iconFont->vtbl[8];
    // the class's this-adjustment from its vtable, not a field
    drawGlyph->fn((u8*)self->font + drawGlyph->delta, self->x, self->y, GAUGE_GLYPH_ICON, layout.color.value, &g_gsPacketWriter);
    f32 dx = 0.0f;
    f32 dy = dx;
    if (shaking) {
        dx = Sine(g_gameClock.elapsed * 40.0f) * 8.0f;
        dy = Cosine(g_gameClock.elapsed * 15.0f) * 4.0f;
    }
    layout.x = self->x + self->letterX + dx;
    layout.y = self->y + self->letterY + dy;
    layout.w = 0.0f;
    layout.h = 0.0f;
    layout.verticalAlign = TEXT_ALIGN_CENTER;
    layout.palVerticalAlign = TEXT_ALIGN_CENTER;
    char letter[2] = { self->letter + GAUGE_GLYPH_FIRST_LETTER, 0 };
    DrawFontString(self->font, letter, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
