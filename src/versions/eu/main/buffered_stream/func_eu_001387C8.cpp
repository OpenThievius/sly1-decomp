// SPDX-License-Identifier: CC0-1.0
// Reads a 16-bit count and that many halfwords into freshly allocated front memory, zero-
// terminated, and gives its address through *out.
void ReadBufferedWideString(BufferedStream* self, void** out)
{
    s32 count = ReadBufferedU16(self);
    u16* text = (u16*)AllocateFrontMemory((count + 1) * sizeof(u16));
    ReadBufferedStreamBytes(self, count * sizeof(u16), text);
    text[count] = 0;
    *out = text;
}
