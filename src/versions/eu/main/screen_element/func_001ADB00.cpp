// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's DrawLetterboxElement: the two black bands, their height the element's blend (0x54C) times
// PAL's 54.3, on PAL's 512-line screen.
extern u8 D_eu_00263590[];
void DrawLetterboxElement(PalScreenElement* self)
{
    PacketWriter* w = (PacketWriter*)D_eu_00263590;
    f32 f20 = self->blend * 54.305084228515625f;
    f32 f21 = 468.61016845703125f - f20;
    BeginGifTag(w, 6, 7, 0x44441EE);
    AddGifRegisterWrite(w, 0x47, 0x30000);
    AddGifRegisterWrite(w, 0x42, 0x44);
    AddGifRgbaEntry(w, 0x80000000u);
    AddGifXyzfEntry(w, 0x6C00, 0x7800, 0x0FFFFFF0, 0);
    AddGifXyzfEntry(w, 0x9400, (s32)((f20 * 0.5462962985038757f + 1920.0f) * 16.0f), 0x0FFFFFF0, 0);
    AddGifXyzfEntry(w, 0x6C00, (s32)((f21 * 0.5462962985038757f + 1920.0f) * 16.0f), 0x0FFFFFF0, 0);
    AddGifXyzfEntry(w, 0x9400, 0x8800, 0x0FFFFFF0, 0);
}
