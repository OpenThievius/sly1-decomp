// SPDX-License-Identifier: CC0-1.0
// Allocates a halfword table of the entry count plus one, fills it and zero-terminates it.
u16 ReadBufferedU16(BufferedStream* self);
void ReadBufferedStreamBytes(BufferedStream* self, s32 remaining, void* out);
void ReadBufferedWideString(BufferedStream* a0, void** a1)
{
    s32 n = ReadBufferedU16(a0);
    u16* buf = (u16*)AllocateFrontMemory((n + 1) * 2);
    ReadBufferedStreamBytes(a0, n * 2, buf);
    buf[n] = 0;
    *a1 = buf;
}
