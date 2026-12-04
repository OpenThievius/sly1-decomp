// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// Gives a text element the defaults: the default font (D_eu_0026358C, PAL's g_defaultFont), scale
// 1.0 at 0x51C, colour 0xFF808080 at 0x518 and an empty 16-bit text.
extern Font* D_eu_0026358C;
void SetupScreenElementText(PalScreenElement* self)
{
    Font* value = D_eu_0026358C;
    u32 flags = 0xFF808080;
    self->font = value;
    self->scale = 1.0f;
    self->color = flags;
    self->text[0] = 0;
}
