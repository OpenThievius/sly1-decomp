// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the Binocucom screen's sequence is at 0x5B0 (US 0x324).

void ReceivePlayerNode(Player* self, InteractTarget* node)
{
    if ((u32)(node->mode - 1) < 2) {
        ((PalBinocucomScreen*)&g_binocucomScreen)->sequence = node;
        PushStackElement(&g_elementStack, &g_binocucomScreen);
        return;
    }
    if (self->state != PLAYER_STATE_BINOCUCOM) {
        s32 flags = self->pendingFlags;
        self->pendingSubState = 0x21;
        self->pendingCaption = node;
        self->pendingState = 0xC;
        self->pendingFlags = flags | 1;
    }
}
