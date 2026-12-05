// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Gives a text element its defaults: the default font (D_eu_0026358C, PAL's g_defaultFont), scale
// 1.0 at 0x51C, no tint at 0x518 and an empty 16-bit text.
extern Font* D_eu_0026358C;
void SetupScreenElementText(PalScreenElement* self)
{
    u32 color = TEXT_COLOR_NO_TINT;
    self->font = D_eu_0026358C;
    self->scale = 1.0f;
    self->color = color;
    self->text[0] = 0;
}
