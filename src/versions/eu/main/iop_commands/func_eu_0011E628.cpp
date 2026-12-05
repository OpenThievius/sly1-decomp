// SPDX-License-Identifier: CC0-1.0
// Sends the message 0x5B with no data through SendIopCommandAndWait (PAL address 0011D9D8).
s32 SendIopCommandAndWait(s32 id, s32 size, void* data);

void GetIopRingBlockIndex(void)
{
    SendIopCommandAndWait(0x5B, 0, 0);
}
