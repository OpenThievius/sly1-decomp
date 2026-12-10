// SPDX-License-Identifier: CC0-1.0
// PAL: the text table's count follows, data only PAL has (LoadTextTable at 0x1DDA10 sets it,
// GetTextTableEntry at 0x1DDAB0 bounds the index by it).
u8* g_bufferedBlockData = 0;
s32 g_textTableCount = 0;
