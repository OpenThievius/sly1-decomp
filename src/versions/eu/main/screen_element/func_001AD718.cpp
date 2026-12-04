// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's UpdateHintGlyphElement: shown while its flag (0x570) is set, the player is not in state 6
// and the element stack is in state 3 with fewer than 2 entries, hidden otherwise.
void UpdateScreenElementSlide(PalScreenElement* self);

void UpdateHintGlyphElement(PalHintGlyphElement* self)
{
    UpdateScreenElementSlide(self);
    if (self->flag != 0) {
        Player* c = g_player;
        if (c == 0 || c->state != 6) {
            ElementStack* m = &g_elementStack;
            if (m->state == 3 && m->count < 2) {
                self->vt->show((ScreenElement*)self);
                return;
            }
        }
    }
    self->vt->hide((ScreenElement*)self);
}
