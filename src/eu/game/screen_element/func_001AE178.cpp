// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's UpdatePromptElement: when the element stack resumes the title and its two display flags
// have changed (the pads' connection mode equal to 3, and a nonzero field of the resume prompt's
// source), rebuilds its 16-bit text (func_eu_001AED58); then updates the slide.
void RebuildPromptWideText(PalPromptElement* self);
void UpdateScreenElementSlide(PalScreenElement* self);

void UpdatePromptElement(PalPromptElement* self)
{
    s32 controllerConnected = 0;
    s32 offersResume;

    if (ELEMENT_STACK_TITLE == g_elementStack.resumeState) {
        controllerConnected = (g_padConnectionMode == PAD_CONNECTION_READY);
        offersResume = 0;
        if (g_resumePromptSource != 0) {
            if (g_resumePromptSource->offersResume != 0.0f) {
                offersResume = 1;
            }
        }
        if (((controllerConnected == 0) != (self->controllerConnected == 0)) || ((offersResume == 0) != (self->offersResume == 0))) {
            self->controllerConnected = controllerConnected;
            self->offersResume = offersResume;
            RebuildPromptWideText(self);
        }
    }
    UpdateScreenElementSlide(self);
}
