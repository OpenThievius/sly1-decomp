// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: 16-bit text, textSince and charsPerSecond at 0x578/0x57C, a 0xC0-byte reader and a fourth
// argument (0) to the setup call.
s32 IsBinocucomTextTyped(PalBinocucomScreen* self)
{
    if (self->text[0] == 0) {
        return 1;
    }
    PalTextReader reader(self->text, self->font, 0);
    s32 length = CountTextChars((TextReader*)&reader);
    s32 typed = (s32)((g_gameTime - self->textSince) * self->charsPerSecond);
    return typed >= length;
}
