// SPDX-License-Identifier: CC0-1.0
// PAL: D_002701F8.f324 is at 0x5B0 (US 0x324).
struct Global_177F98_eu { u8 pad0[0x5B0]; void* f5B0; };

void ReceivePlayerNode(Player* self, InteractTarget* node)
{
    if ((u32)(node->mode - 1) < 2) {
        ((Global_177F98_eu*)&g_typedTextCaptionBox)->f5B0 = node;
        PushStackElement(&g_elementStack, &g_typedTextCaptionBox);
        return;
    }
    if (self->state != PLAYER_STATE_BINOCUCOM) {
        s32 f = self->pendingFlags;
        self->pendingSubState = 0x21;
        self->pendingCaption = node;
        self->pendingState = 0xC;
        self->pendingFlags = f | 1;
    }
}

