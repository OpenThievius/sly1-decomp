// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawScreenElementText: builds the layout from the element's fields (0x310 later than US's),
// lets the frame object at 0x520 draw behind it through a virtual call, scales the font and draws
// the 16-bit text through PAL's reader and the line record at 0x408.

void SetTextLayoutVerticalPlacement(void* out, s32 v);
void InitWideTextReader(void* buf, void* name, void* p, s32 zero);
void DrawWrappedAlignedText(void* buf, void* out, s32 zero, void* d);
extern u8 D_eu_00263590[];
// The layout and, after it, the word its colour is passed through.
struct PalElementTextLayout {
    PalTextBoxLayout box;       // 0x00
    s32 color;                  // 0x20
};

void DrawScreenElementText(PalScreenElement* self)
{
    PalElementTextLayout layout;
    PalTextReader reader;
    if (self->text[0] != 0) {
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
        void* frame = self->frame;
        if (frame != 0) {
            Font* frameFont = *(Font**)frame;
            if (frameFont != 0) {
                const FontVt* vt = frameFont->vt;
                // the class's this-adjustment from its vtable, not a field
                vt->drawBox((Font*)((u8*)frameFont + vt->adj9), frame, &layout, D_eu_00263590);
            }
        }
        f32 scale = self->scale;
        PushFontScale(self->font, scale, scale);
        InitWideTextReader(&reader, self->text, self->font, 0);
        DrawWrappedAlignedText(&reader, &layout, 0, D_eu_00263590);
        PopFontScale(self->font);
    }
}
