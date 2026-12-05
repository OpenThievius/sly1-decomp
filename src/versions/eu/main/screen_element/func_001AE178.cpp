// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's UpdatePromptElement: when the element stack resumes state 1 (D_eu_0027F360) and its two
// display flags have changed (D_eu_00263EEC equal to 3, and a nonzero field of the object
// D_eu_0026ABE8 holds), rebuilds its 16-bit text (func_eu_001AED58); then updates the slide.
extern s32 D_eu_0027F360;
extern s32 D_eu_00263EEC;
extern ResumePromptSource* D_eu_0026ABE8[];
void RebuildPromptWideText(PalPromptElement* self);
void UpdateScreenElementSlide(PalScreenElement* self);

void UpdatePromptElement(PalPromptElement* self)
{
    s32 controllerConnected = 0;
    s32 offersResume;

    if (ELEMENT_STACK_TITLE == D_eu_0027F360) {
        controllerConnected = (D_eu_00263EEC == PAD_CONNECTION_READY);
        offersResume = 0;
        if (D_eu_0026ABE8[0] != 0) {
            if (D_eu_0026ABE8[0]->offersResume != 0.0f) {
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
