// SPDX-License-Identifier: CC0-1.0
// PAL: one more argument (six) and size 24 passed to SendIopCommandAndWait
s32 OpenIopRing(s32 a0, s32 a1, s32 a2, s32 a3, s32 a4, s32 a5)
{
    s32 args[6];
    args[0] = a0;
    args[1] = a1;
    args[2] = a2;
    args[3] = a3;
    args[4] = a4;
    args[5] = a5;
    return SendIopCommandAndWait(0x3B, 0x18, args);
}
