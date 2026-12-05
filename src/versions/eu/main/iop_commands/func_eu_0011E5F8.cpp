// SPDX-License-Identifier: CC0-1.0
// Only in PAL: passes two words in a local buffer to SendIopCommandAndWait with id 0x5A and size 8.
void SendIopRingBlockSlot(s32 blockSize, s32 ringPlace)
{
    s32 args[2];
    args[0] = blockSize;
    args[1] = ringPlace;
    (void)SendIopCommandAndWait(IOP_CMD_SET_RING_BLOCK_SLOT, sizeof(args), args);
}
