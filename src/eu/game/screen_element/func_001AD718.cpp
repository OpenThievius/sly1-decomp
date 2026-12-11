// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL's UpdateReplayPromptElement: shown while its flag (0x570) is set, during play with no menu over
// it, and while Sly is not in a Circle move on a target, hidden otherwise.
void UpdateScreenElementSlide(PalScreenElement* self);

void UpdateReplayPromptElement(PalReplayPromptElement* self)
{
    UpdateScreenElementSlide(self);
    if (self->flag != 0) {
        Player* player = g_player;
        if (player == 0 || player->state != PLAYER_STATE_CONTEXT) {
            ElementStack* stack = &g_elementStack;
            if (stack->state == ELEMENT_STACK_PLAY && stack->count < 2) {
                self->vt->show((ScreenElement*)self);
                return;
            }
        }
    }
    self->vt->hide((ScreenElement*)self);
}
