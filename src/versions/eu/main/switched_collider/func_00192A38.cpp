// SPDX-License-Identifier: CC0-1.0
// Shows the typed text caption box with value as its text source. PAL: the packed field sits at
// 0x5B0 (not 0x324).
struct __attribute__((packed)) BlockAt5B0_eu { u8 pad[0x5B0]; void* field; };

void ShowTypedTextCaptionBox(SwitchedCollider* self, void* value)
{
    BlockAt5B0_eu* block = (BlockAt5B0_eu*)&g_typedTextCaptionBox;
    block->field = value;
    PushStackElement(&g_elementStack, &g_typedTextCaptionBox);
}
