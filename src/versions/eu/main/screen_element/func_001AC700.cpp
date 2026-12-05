// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawElementWithFadedFrame: the element's frame and 16-bit text, both faded by multiplying
// their alpha by the element's blend; the fields sit 0x310 later and the layout carries the line
// record at 0x408 and has a fourth word (func_eu_001374E0).
struct PalFadedFrameLayout;
void SetTextLayoutVerticalPlacement(PalFadedFrameLayout* out, s32 v);
// PAL hands the layout's word at 0x14 an object where the US build passes flags: left as the free
// function it was on that word (a 64-bit hazard for a port), not a cast to the method's s32.
void SetTextLayoutHorizontalAlign(PalFadedFrameLayout* out, void* p);
// PAL's layout (PalLayoutBuilder) with its line record and PAL's setter of its vertical alignment.
struct PalFadedFrameLayout : PalLayoutBuilder {
    void Link(void* p) { SetTextLayoutHorizontalAlign(this, p); }
    void SetVerticalPlacement(s32 f) { SetTextLayoutVerticalPlacement(this, f); }
};
// Draws a frame style's box behind a layout through its font's drawBox (US StyleDrawerBuilder).
struct PalFrameStyleDrawer {
    static void Draw(FrameStyle* frame, PalFadedFrameLayout* layout, void* writer)
    {
        Font* frameFont = frame->font;
        if (frameFont != 0) {
            const FontVt* vt = frameFont->vt;
            // the class's this-adjustment from its vtable, not a field
            vt->drawBox((Font*)((u8*)frameFont + vt->adj9), frame, (void*)layout, writer);
        }
    }
};
extern u8 D_eu_00263590[];
void InitWideTextReader(void* buf, void* name, void* p, s32 zero);
void DrawWrappedAlignedText(void* buf, PalFadedFrameLayout* out, s32 zero, void* d);

void DrawElementWithFadedFrame(PalScreenElement* self)
{
    S32P fadedColor;
    PalFadedFrameLayout layout;
    if (self->text[0] != 0) {
        PalTextLines* lines = &self->lines;
        fadedColor = self->colorWord;
        ((u8*)&fadedColor)[3] = (u8)((f32)((u8*)&fadedColor)[3] * self->blend);
        f32 width = self->w;
        f32 height = self->h;
        s32 held = fadedColor.v;
        layout.Pos(self->x, self->y);
        layout.Size(width, height);
        {
            S32P colorWord;
            colorWord.v = held;
            layout.Color(&colorWord.v);
        }
        layout.Link(lines);
        layout.SetVerticalAlign(0);
        layout.SetVerticalPlacement(0);
        FrameStyle* frame = self->frame;
        f32 scale;
        if (frame != 0) {
            S32P saved = *(S32P*)&frame->color;
            ((u8*)&frame->color)[3] = (u8)((f32)((u8*)&frame->color)[3] * self->blend);
            PalFrameStyleDrawer::Draw(self->frame, &layout, D_eu_00263590);
            *(S32P*)&self->frame->color = saved;
        }
        scale = self->scale;
        PushFontScale(self->font, scale, scale);
        PalTextReader reader;
        InitWideTextReader(&reader, self->text, self->font, 0);
        DrawWrappedAlignedText(&reader, &layout, 0, D_eu_00263590);
        PopFontScale(self->font);
    }
}
