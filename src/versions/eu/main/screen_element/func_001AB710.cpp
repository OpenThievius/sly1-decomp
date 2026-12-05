// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields moved (+0x310), 16-bit text at +8, extra func_eu_001374E0 call, PAL-only name lookup
// DrawFontString and the text after the first character drawn through func_eu_0015DCB8 and
// func_eu_0015E7E0.
void SetTextLayoutVerticalPlacement(void* out, s32 v);
void DrawFontString(Font *self, const char *str, TextBoxLayout *par, Vec4U *clip, PacketWriter *s);
void InitWideTextReader(PalTextReader* reader, u16* text, Font* font, s32 zero);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* d);

// Draws the timer: its frame box, the clock icon, then the time text after it,
// in the warning colour once the timer has warned.
void DrawTimerElement(PalTimerElement* self)
{
    PalTextBoxLayout layout;
    Quad4 scratch;  // first the colour word Color reads, then the clock icon's one-character string
    S32P warnColor;
    PalTextReader reader;
    if (self->text[0] != 0) {
        f32 width = self->w;
        f32 height = self->h;
        s32 color = self->color;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        scratch.w[0] = color;
        layout.Color(&scratch.w[0]);
        layout.SetHorizontalAlign(0);
        layout.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&layout, 0);
        FrameStyle* frame = self->frame;
        if (frame != 0) {
            Font* frameFont = frame->font;
            if (frameFont != 0) {
                const FontVt* vt = frameFont->vt;
                // the class's this-adjustment from its vtable, not a field
                vt->drawBox((Font*)((u8*)frameFont + vt->adj9), frame, &layout, &g_gsPacketWriter);
            }
        }
        f32 scale = self->scale;
        u8* writer = (u8*)&g_gsPacketWriter;
        PushFontScale(self->font, scale, scale);
        ((u8*)&scratch)[0] = TIMER_GLYPH_CLOCK;
        ((u8*)&scratch)[1] = 0;
        DrawFontString(self->font, (const char*)&scratch, &layout, 0, (PacketWriter*)writer);
        // The time follows the icon, from the element's top
        f32 iconWidth = MeasureFontString(self->font, (const char*)&scratch);
        f32 textX = self->x + iconWidth;
        layout.y = self->y;
        layout.x = textX;
        if (self->warned != 0) {
            warnColor = self->warnColor;
            *(S32P*)&layout.color = warnColor;
        }
        InitWideTextReader(&reader, &self->text[1], self->font, 0);
        DrawWrappedAlignedText(&reader, &layout, 0, writer);
        PopFontScale(self->font);
    }
}
