// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's sequence is at 0x5B0 (US 0x324).

void ReceivePlayerNode(Player* self, InteractTarget* node)
{
    // (u32)(mode - 1) < 2: mode 1 or 2.
    if ((u32)(node->mode - 1) < 2) {
        ((PalBinocucomScreen*)&g_binocucomScreen)->sequence = node;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        return;
    }
    if (self->state != PLAYER_STATE_BINOCUCOM) {
        s32 flags = self->pendingFlags;
        self->pendingSubState = PLAYER_SUBSTATE_BINOCUCOM_RAISE;
        self->pendingCaption = node;
        self->pendingState = PLAYER_STATE_BINOCUCOM;
        self->pendingFlags = flags | 1;
    }
}
