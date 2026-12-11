// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Gives a text element its defaults: the default font, scale 1.0 at 0x51C, no tint at 0x518 and
// an empty 16-bit text.
void SetupScreenElementText(ScreenElement* self)
{
    u32 color = TEXT_COLOR_NO_TINT;
    self->font = g_defaultFont;
    self->scale = 1.0f;
    self->color = color;
    self->wideText[0] = 0;
}
