// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
extern f32 D_eu_0027939C;
extern s32 g_letterboxMode;
// PAL lays the object out 0x310 bytes later from color on, calls one more setter
// (func_eu_001374E0), reads a PAL-only float, has a 0xC0 buffer, passes a fourth argument to InitTextReader and uses its own func_eu_0015E7E0.
void SetTextLayoutVerticalPlacement(void* out, s32 flag);
void* InitTextReader(void* out, void* p, void* handle, s32 extra);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* data);

// Draws the completion percent with the cycling glyph in front, dropped with the letterbox's bar
// while its flag is set (US DrawCyclingGlyphElement).
void DrawCyclingGlyphElement(PalCyclingGlyphElement* self)
{
    PalTextBoxLayout layout;
    s32 color[4];
    char text[0x20];
    u8 reader[0xC0];
    f32 dropY;
    f32 age;
    s32 colorBits;
    s32 glyph;
    const char* format;
    char* textStart;
    f32 width;
    f32 height;

    if (self->mode == SCREEN_ELEMENT_MODE_HIDDEN) {
        return;
    }
    // With the letterbox it stays 2 s; otherwise it hides a second after the save job ends
    age = g_elapsedTime - self->since;
    if (self->mode == SCREEN_ELEMENT_MODE_SHOWN) {
        if (g_letterboxMode == self->mode) {
            self->flag = age < 2.0f;
        }
    }
    if (self->flag != 0) {
        dropY = (1.0f - D_eu_0027939C) * PAL_LETTERBOX_HEIGHT;
    } else {
        dropY = 0.0f;
        if (self->mode == SCREEN_ELEMENT_MODE_SHOWN) {
            if (1.0f < age) {
                if (IsBackgroundJobRunning(&g_backgroundJob) == 0) {
                    self->vt->hide((ScreenElement*)self);
                }
            }
        }
    }
    colorBits = self->color;
    width = self->w;
    height = self->h;
    layout.Pos(self->x, self->y + dropY);
    layout.Size(width, height);
    color[0] = colorBits;
    layout.Color(color);
    layout.SetHorizontalAlign(TEXT_ALIGN_START);
    layout.SetVerticalAlign(TEXT_ALIGN_START);
    SetTextLayoutVerticalPlacement(&layout, TEXT_ALIGN_START);
    // the glyph, then the percent in font 1, pale gold, at 0.7
    format = "%c&1^07~b2a83d%d%%&.";
    textStart = text;
    glyph = GetCyclingGlyph();
    FormatToString(textStart, format, glyph, ComputeCompletionPercent(g_saveData));
    PushFontScale(self->font, self->scale, self->scale);
    InitTextReader(reader, textStart, self->font, 0);
    DrawWrappedAlignedText(reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
