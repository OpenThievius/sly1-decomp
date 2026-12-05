// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawSlidingGlyphElement (US DrawSlidingGlyphElement): the fields moved (+0x310) for a 16-bit text at
// +8, its length by func_eu_001E3018, and the extra func_eu_001374E0 call on the frame's layout.
void DrawScreenElementText(PalScreenElement* self);
s32 GetWideStringLength(u16* text);
void SetTextLayoutVerticalPlacement(void* out, s32 v);

// Draws a caption whose characters slide in one by one, each blended from its hidden x to its
// shown x as the element's blend rises (character i is in place at blend (i + 1) / length), with
// the frame box stretching along. Shown, it is drawn as plain text.
void DrawSlidingGlyphElement(PalScreenElement* self)
{
    PalLayoutBuilder layout;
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
    length = GetWideStringLength(self->text);
    if (length == 0) {
        return;
    }
    // The frame starts with the first character and stretches from the hidden x as the blend rises
    shownX = self->shownX;
    hiddenX = self->hiddenX;
    progress = ClampFloatSelect::Of(self->blend / (1.0f / (f32)length), 0.0f, 1.0f);
    rest = 1.0f - progress;
    if (self->frame != 0) {
        s32 grey = 0xFF808080;
        f32 width = shownX * self->blend + hiddenX * (1.0f - self->blend) + self->w;
        f32 height = self->h;
        layout.Pos(shownX * progress + hiddenX * rest, self->y);
        layout.Size(width, height);
        layout.Color(grey);
        layout.SetHorizontalAlign(0);
        layout.SetVerticalAlign(0);
        SetTextLayoutVerticalPlacement(&layout, 0);
        Font* frameFont = self->frame->font;
        if (frameFont != 0) {
            // the class's this-adjustment from its vtable, not a field
            frameFont->vt->drawBox((Font*)((u8*)frameFont + frameFont->vt->adj9), self->frame, &layout, &g_gsPacketWriter);
        }
    }
    // Each character slides in a step after the one before it
    FontCalls::Begin(self->font, 0, &g_gsPacketWriter);
    for (i = 0; i < length; i++) {
        s32 ch = self->text[i];
        f32 advance;
        progress = ClampFloatSelect::Of(self->blend / ((f32)(i + 1) / (f32)length), 0.0f, 1.0f);
        rest = 1.0f - progress;
        FontCalls::Glyph(self->font, ch, self->color, &g_gsPacketWriter, progress * shownX + rest * hiddenX, self->shownY);
        advance = FontCalls::Advance(self->font, ch);
        shownX += advance;
        hiddenX += advance;
    }
    FontCalls::End(self->font, 0, &g_gsPacketWriter);
}
