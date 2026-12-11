// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitReplayPromptElement: a copy of font 2 at scale 1.0, the text "B" (set through
// func_eu_001AB238) and the flag at 0x570 cleared.

void SetupScreenElementText(PalScreenElement* self);
void SetScreenElementByteText(PalScreenElement* self, const char* s);

void InitReplayPromptElement(PalReplayPromptElement* self)
{
    SetupScreenElementText(self);
    self->font = GetFontById(FONT_ID_COUNTER)->Clone(1.0f, 1.0f);
    SetScreenElementByteText(self, "B");
    self->flag = 0;
}
