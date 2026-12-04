// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the movie selector's font, colour and frame are PalMovieSelector's (the colour and frame 0x310
// later than US's); the code is US's.

void InitMovieSelector(PalMovieSelector* self)
{
    SetupScreenElementText((ScreenElement*)self);
    if (IsFontLoaded(2)) {
        self->frame = (Font**)&g_movieSelectorFrame;
        *self->frame = GetFontById(2);
    }
    Font* a1 = self->font;
    f32 f20 = 60.0f;
    f32 f21 = 90.0f;
    const FontVt* vt = a1->vt;
    // the class's this-adjustment from its vtable, not a field
    Font* n = vt->clone((Font*)((u8*)a1 + vt->adj1), 1.0f, 1.0f);
    self->font = n;
    self->color = 0xDF7F7F7F;
    f20 = (f32)n->height * n->sy + f20;
    Font* s0 = GetFontById(4);
    PushFontScale(s0, 1.3f, 1.3f);
    const FontVt* v = s0->vt;
    // the class's this-adjustment from its vtable, not a field
    f32 r = v->width((Font*)((u8*)s0 + v->adj3), 0x5F);
    f21 = r * 4.0f + f21;
    f20 = f20 + (f32)s0->height * s0->sy * 4.0f;
    PopFontScale(s0);
    SetScreenElementSize((ScreenElement*)self, f21, f20);
}
