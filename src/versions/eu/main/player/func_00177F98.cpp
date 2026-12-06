// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's sequence is at 0x5B0 (US 0x324).

void ReceivePlayerNode(Player* self, InteractTarget* node)
{
    if (node->mode == 1 || node->mode == 2) {
        ((PalBinocucomScreen*)&g_binocucomScreen)->sequence = (StepSequence*)node;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        return;
    }
    if (self->state != PLAYER_STATE_BINOCUCOM) {
        self->pendingSubState = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
        self->pendingCaption = node;
        self->pendingState = PLAYER_STATE_BINOCUCOM;
        self->pendingFlags |= 1;
    }
}
