// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawSlidingGlyphElement (US DrawSlidingGlyphElement): the fields moved (+0x310) for a 16-bit text at
// +8, its length by func_eu_001E3018, and the extra func_eu_001374E0 call on the frame's layout.
void DrawScreenElementText(ScreenElement* self);
u32 GetWideStringLength(const u16* s);
void SetTextLayoutVerticalPlacement(void* out, s32 v);

// Draws a caption whose characters slide in one by one, each blended from its hidden x to its
// shown x as the element's blend rises (character i is in place at blend (i + 1) / length), with
// the frame box stretching along. Shown, it is drawn as plain text.
void DrawSlidingGlyphElement(ScreenElement* self)
{
    LayoutBuilder layout;
    s32 length;
    s32 i;
    f32 progress;  // how far the current character is along its slide, 0 to 1
    f32 rest;
    f32 shownX;
    f32 hiddenX;

    switch (self->mode) {
    case SCREEN_ELEMENT_MODE_SHOWN:
        DrawScreenElementText(self);
        return;
    case SCREEN_ELEMENT_MODE_SLIDING_IN:
    case SCREEN_ELEMENT_MODE_SLIDING_OUT:
        break;
    default:
        return;
    }
    length = GetWideStringLength(self->wideText);
    if (length == 0) {
        return;
    }
    // The frame starts with the first character and stretches from the hidden x as the blend rises
    shownX = self->shownX;
    hiddenX = self->hiddenX;
    progress = ClampFloatSelect::Of(self->blend / (1.0f / (f32)length), 0.0f, 1.0f);
    rest = 1.0f - progress;
    if (self->frame != 0) {
        s32 gray = 0xFF808080;
        f32 width = shownX * self->blend + hiddenX * (1.0f - self->blend) + self->w;
        f32 height = self->h;
        layout.Pos(shownX * progress + hiddenX * rest, self->y);
        layout.Size(width, height);
        layout.Color(gray);
        layout.SetHorizontalAlign(0);
        layout.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&layout, 0);
        Font* frameFont = self->frame->font;
        if (frameFont != 0) {
            frameFont->DrawFrame(self->frame, &layout, &g_gsPacketWriter);
        }
    }
    // Each character slides in a step after the one before it
    self->font->Begin(0, &g_gsPacketWriter);
    for (i = 0; i < length; i++) {
        s32 ch = self->wideText[i];
        f32 advance;
        progress = ClampFloatSelect::Of(self->blend / ((f32)(i + 1) / (f32)length), 0.0f, 1.0f);
        rest = 1.0f - progress;
        self->font->Draw(progress * shownX + rest * hiddenX, self->shownY, ch, self->color, &g_gsPacketWriter);
        advance = self->font->Width(ch);
        shownX += advance;
        hiddenX += advance;
    }
    self->font->End(0, &g_gsPacketWriter);
}
