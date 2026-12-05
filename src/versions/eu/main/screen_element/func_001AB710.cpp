// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields moved (+0x310), 16-bit text at +8, an extra SetTextLayoutVerticalPlacement call, and
// the text after the first character drawn through InitWideTextReader and DrawWrappedAlignedText.
void SetTextLayoutVerticalPlacement(void* out, s32 v);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);
void InitWideTextReader(PalTextReader* reader, u16* text, Font* font, s32 zero);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* d);

// Draws the timer: its frame box, the clock icon, then the time text after it,
// in the warning colour once the timer has warned.
void DrawTimerElement(PalTimerElement* self)
{
    PalTextBoxLayout layout;
    TimerDrawScratch scratch;
    S32P warnColor;
    PalTextReader reader;
    if (self->text[0] != 0) {
        f32 width = self->w;
        f32 height = self->h;
        s32 color = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        scratch.color = color;
        layout.Color(&scratch.color);
        layout.SetHorizontalAlign(0);
        layout.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&layout, 0);
        FrameStyle* frame = self->frame;
        if (frame != 0 && frame->font != 0) {
            const FontVt* vt = frame->font->vt;
            // the class's this-adjustment from its vtable, not a field
            vt->drawBox((Font*)((u8*)frame->font + vt->adj9), frame, &layout, &g_gsPacketWriter);
        }
        PushFontScale(self->font, self->scale, self->scale);
        scratch.icon[0] = TIMER_GLYPH_CLOCK;
        scratch.icon[1] = 0;
        DrawFontString(self->font, scratch.icon, &layout, 0, &g_gsPacketWriter);
        // The time follows the icon, from the element's top
        f32 textX = self->x + MeasureFontString(self->font, scratch.icon);
        layout.y = self->y;
        layout.x = textX;
        if (self->warned != 0) {
            warnColor = self->warnColor;
            *(S32P*)&layout.color = warnColor;
        }
        InitWideTextReader(&reader, &self->text[1], self->font, 0);
        DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
