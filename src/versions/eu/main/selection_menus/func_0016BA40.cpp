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
    Font* titleFont = font->Clone(1.0f, 1.0f);
    self->font = titleFont;
    self->color = SELECTION_TEXT_COLOR;
    height = (f32)titleFont->height * titleFont->sy + height;
    Font* cellFont = GetFontById(4);
    PushFontScale(cellFont, 1.3f, 1.3f);
    f32 cellWidth = cellFont->Width('_');
    width = cellWidth * MOVIE_GRID_SIDE + width;
    height = height + (f32)cellFont->height * cellFont->sy * MOVIE_GRID_SIDE;
    PopFontScale(cellFont);
    SetScreenElementSize((ScreenElement*)self, width, height);
}
