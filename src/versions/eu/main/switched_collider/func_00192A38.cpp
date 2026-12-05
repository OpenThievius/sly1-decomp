// SPDX-License-Identifier: CC0-1.0
// Shows a step sequence on the Binocucom screen. PAL: the packed sequence sits at
// 0x5B0 (not 0x324).
struct __attribute__((packed)) PalBinocucomScreenPacked { u8 pad0[0x5B0]; void* sequence; };

void ShowSequenceOnBinocucomScreen(SwitchedCollider* self, void* value)
{
    PalBinocucomScreenPacked* block = (PalBinocucomScreenPacked*)&g_binocucomScreen;
    block->sequence = value;
    PushStackElement(&g_elementStack, &g_binocucomScreen);
}
