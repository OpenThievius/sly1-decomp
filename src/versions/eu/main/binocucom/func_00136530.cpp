// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: 16-bit text, textSince and charsPerSecond at 0x578/0x57C, a 0xC0-byte reader and a fourth
// argument (0) to the setup call.
void* InitWideTextReader(void* buf, void* name, Font* font, s32 zero);  // returns buf

s32 IsBinocucomTextTyped(PalBinocucomScreen* self)
{
    PalTextReader buf;

    if (self->text[0] == 0) {
        return 1;
    }
    InitWideTextReader(&buf, self->text, self->font, 0);
    s32 n = CountTextChars(&buf);
    s32 v = (s32)((g_gameTime - self->textSince) * self->charsPerSecond);
    return v >= n;
}
