// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: fields moved (+0x310), the 16-bit text at +8 and its line record at +0x408, the pause
// menu's mode and fade at 0x560/0x594, PAL-only callees, a pointer argument to SetTextLayoutHorizontalAlign and
// a 0xC0-byte reader.
void SetTextLayoutVerticalPlacement(TextBoxLayout* out, s32 flag);
// PAL hands the layout's word at 0x14 an object where the US build passes flags: left as the free
// function it was on that word (a 64-bit hazard for a port), not a cast to the method's s32.
void SetTextLayoutHorizontalAlign(TextBoxLayout* out, void* p);
void DrawWrappedAlignedText(PalTextReader* self, TextBoxLayout* box, Vec4U* clip, PacketWriter* writer);

// Draws the counter caption's text, faded by the pause menu's fade when that is up.
void DrawCounterCaption(CounterCaption* self)
{
    TextBoxLayout layout;
    PackedColor faded;
    Quad4 color;    // its first word is the color Color reads

    if (self->wideText[0] == 0) {
        return;
    }
    PauseMenu* pauseMenu = (PauseMenu*)&g_pauseMenuElement;
    f32 fade = 1.0f;
    if (pauseMenu->mode != SCREEN_ELEMENT_MODE_HIDDEN) {
        fade = pauseMenu->fade;
    }
    faded.word = self->colorWord;
    void* lines = &self->lines;
    faded.bytes.c[3] = (u8)(s32)(fade * 255.0f);
    s32 colorWord = faded.word.v;
    f32 width = self->w;
    f32 height = self->h;
    layout.Pos(self->x, self->y);
    layout.Size(width, height);
    color.w[0] = colorWord;
    layout.Color(&color.w[0]);
    SetTextLayoutHorizontalAlign(&layout, lines);
    layout.SetVerticalAlign(0);
    SetTextLayoutVerticalPlacement(&layout, 0);
    PushFontScale(self->font, self->scale, self->scale);
    PalTextReader reader(self->wideText, self->font, 0);
    DrawWrappedAlignedText(&reader, &layout, 0, &g_gsPacketWriter);
    PopFontScale(self->font);
}
