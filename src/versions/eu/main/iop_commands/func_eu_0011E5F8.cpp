// SPDX-License-Identifier: CC0-1.0
// Only in PAL: passes two words in a local buffer to SendIopCommandAndWait with id 0x5A and size 8.
s32 SendIopCommandAndWait(s32 id, s32 size, void* data);

void SendIopRingBlockSlot(s32 a, s32 b)
{
    s32 buf[2];
    buf[0] = a;
    buf[1] = b;
    (void)SendIopCommandAndWait(0x5A, 8, buf);
}
