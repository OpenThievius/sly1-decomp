// SPDX-License-Identifier: CC0-1.0
// Sends the message 0x5B with no data through SendIopCommandAndWait (PAL address 0011D9D8).
void GetIopRingBlockIndex(void)
{
    SendIopCommandAndWait(IOP_CMD_GET_RING_BLOCK_INDEX, 0, 0);
}
