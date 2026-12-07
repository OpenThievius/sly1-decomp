// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's InitPromptElement: a copy of the font at the prompt's scales, the frame font, the two
// display flags (the pads' connection mode equal to 3, and a nonzero field of the resume prompt's
// source) and the 16-bit text built by func_eu_001AED58.
void SetupScreenElementText(PalScreenElement* self);
void RebuildPromptWideText(PalPromptElement* self);

void InitPromptElement(PalPromptElement* self)
{
    SetupScreenElementText(self);
    self->font = self->font->Clone(g_promptFontScaleX, g_promptFontScaleY[0]);
    if (GetFontById(FONT_ID_COUNTER) != 0) {
        self->frame = &g_promptStyle;
        self->frame->font = GetFontById(FONT_ID_COUNTER);
    }
    self->controllerConnected = g_padConnectionMode == PAD_CONNECTION_READY;
    self->offersResume = 0;
    s32 offersResume = 0;
    ResumePromptSource** source = &g_resumePromptSource;
    if (*source != 0) {
        if ((*source)->offersResume != 0.0f) {
            offersResume = 1;
        }
    }
    self->offersResume = offersResume;
    RebuildPromptWideText(self);
}
