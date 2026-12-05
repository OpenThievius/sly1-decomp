// SPDX-License-Identifier: CC0-1.0
// Shows a step sequence on the Binocucom screen. PAL: the screen's sequence sits at
// 0x5B0 (not 0x324); the packed view keeps retail's unaligned store (swl/swr).
struct __attribute__((packed)) PalBinocucomScreenPacked { u8 pad0[0x5B0]; void* sequence; };

void ShowSequenceOnBinocucomScreen(SwitchedCollider* self, void* value)
{
    PalBinocucomScreenPacked* screen = (PalBinocucomScreenPacked*)&g_binocucomScreen;
    screen->sequence = value;
    PushStackElement(&g_elementStack, &g_binocucomScreen);
}
