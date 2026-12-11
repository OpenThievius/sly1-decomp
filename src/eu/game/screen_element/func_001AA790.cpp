// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawScreenElementText: builds the layout from the element's fields (0x310 later than US's),
// lets the frame object at 0x520 draw behind it through a virtual call, scales the font and draws
// the 16-bit text through PAL's reader and the line record at 0x408.

void SetTextLayoutVerticalPlacement(void* out, s32 v);
void DrawWrappedAlignedText(PalTextReader* self, TextBoxLayout* box, Vec4U* clip, PacketWriter* writer);
// The layout and, after it, the word its color is passed through.
struct PalElementTextLayout {
    TextBoxLayout box;       // 0x00
    s32 color;                  // 0x20
};

void DrawScreenElementText(ScreenElement* self)
{
    PalElementTextLayout layout;
    if (self->wideText[0] != 0) {
        PalTextLines* lines = &self->lines;
        f32 width = self->w;
        f32 height = self->h;
        s32 color = self->color;
        layout.box.Pos(self->x, self->y);
        layout.box.Size(width, height);
        layout.color = color;
        layout.box.Color(&layout.color);
        layout.box.SetHorizontalAlign((s32)lines);
        layout.box.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&layout, 0);
        FrameStyle* frame = self->frame;
        if (frame != 0) {
            Font* frameFont = frame->font;
            if (frameFont != 0) {
                frameFont->DrawFrame(frame, (TextBoxLayout*)&layout, &g_gsPacketWriter);
            }
        }
        f32 scale = self->scale;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader(self->wideText, self->font, 0);
        DrawWrappedAlignedText(&reader, (TextBoxLayout*)&layout, 0, &g_gsPacketWriter);
        PopFontScale(self->font);
    }
}
