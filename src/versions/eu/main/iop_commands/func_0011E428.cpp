// SPDX-License-Identifier: CC0-1.0
// PAL: one more argument (six) and size 24 passed to SendIopCommandAndWait
s32 OpenIopRing(s32 word0, s32 word1, s32 word2, s32 word3, s32 word4, s32 word5)
{
    s32 args[6];
    args[0] = word0;
    args[1] = word1;
    args[2] = word2;
    args[3] = word3;
    args[4] = word4;
    args[5] = word5;
    return SendIopCommandAndWait(IOP_CMD_OPEN_RING, sizeof(args), args);
}
