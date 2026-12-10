// SPDX-License-Identifier: CC0-1.0
// PAL: the text table's entries follow, data only PAL has (LoadTextTable at 0x1DDA10 allocates and
// fills it, GetTextTableEntry at 0x1DDAB0 reads it), which moves the cone volumes' mask 4 bytes on.
f32 g_wheelAttachRamp[4] = { 2000.0f, 0.0f, 0.150000006f, 0.0f };
s32* g_textTableEntries = 0;
