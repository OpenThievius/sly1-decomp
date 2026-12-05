// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Sets the movie selector up and sizes it for its title and 4x4 grid (InitMovieSelector in
// selection_menus.cpp). PAL: the movie selector's font, colour and frame are PalMovieSelector's
// (the colour and frame 0x310 later than US's); the code is US's.

void InitMovieSelector(PalMovieSelector* self)
{
    SetupScreenElementText((ScreenElement*)self);
    if (IsFontLoaded(2)) {
        self->frame = &g_movieSelectorFrame;
        self->frame->font = GetFontById(2);
    }
    Font* font = self->font;
    f32 height = 60.0f;
    f32 width = 90.0f;
    const FontVt* vt = font->vt;
    // the class's this-adjustment from its vtable, not a field
    Font* n = vt->clone((Font*)((u8*)font + vt->adj1), 1.0f, 1.0f);
    self->font = n;
    self->color = 0xDF7F7F7F;
    height = (f32)n->height * n->sy + height;
    Font* cellFont = GetFontById(4);
    PushFontScale(cellFont, 1.3f, 1.3f);
    const FontVt* v = cellFont->vt;
    // the class's this-adjustment from its vtable, not a field
    f32 r = v->width((Font*)((u8*)cellFont + v->adj3), 0x5F);
    width = r * 4.0f + width;
    height = height + (f32)cellFont->height * cellFont->sy * 4.0f;
    PopFontScale(cellFont);
    SetScreenElementSize((ScreenElement*)self, width, height);
}
