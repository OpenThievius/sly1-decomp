// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's UpdatePromptElement: when the element stack resumes state 1 (D_eu_0027F360) and its two
// display flags have changed (D_eu_00263EEC equal to 3, and a nonzero field of the object
// D_eu_0026ABE8 holds), rebuilds its 16-bit text (func_eu_001AED58); then updates the slide.
extern s32 D_eu_0027F360;
extern s32 D_eu_00263EEC;
extern PromptFlagSource* D_eu_0026ABE8[];
void RebuildPromptWideText(PalPromptElement* self);
void UpdateScreenElementSlide(PalScreenElement* self);

void UpdatePromptElement(PalPromptElement* self)
{
    s32 a0 = 0;
    s32 a1;

    if (1 == D_eu_0027F360) {
        a0 = (D_eu_00263EEC == 3);
        a1 = 0;
        if (D_eu_0026ABE8[0] != 0) {
            if (D_eu_0026ABE8[0]->f0C != 0.0f) {
                a1 = 1;
            }
        }
        if (((a0 == 0) != (self->flagA == 0)) || ((a1 == 0) != (self->flagB == 0))) {
            self->flagA = a0;
            self->flagB = a1;
            RebuildPromptWideText(self);
        }
    }
    UpdateScreenElementSlide(self);
}
