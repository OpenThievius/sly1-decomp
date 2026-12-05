// SPDX-License-Identifier: CC0-1.0
// PAL: ResetGs is called with 3 where US passes 2.

void ResetDisplayBuffers(void)
{
    g_displayFlipBusy = 1;
    SendDisplayResetPacket();
    SignalDisplaySync();
    g_displayFlipBusy = 0;
    ResetGs(0, 1, 3, 1);
    // Count fields again from the one the GS shows now, and show the cleared buffer
    u32 field = (*(u32*)0x12001000 >> 13) & 1;
    s32 frame = g_displayFrameCounter;
    g_fieldOffsetMode = 0;
    g_displayFieldCountdown = 0;
    g_displayFieldParity = field;
    g_drawFieldParity = (field == 0);
    u8* packet;
    if (frame & 1) {
        packet = g_fieldOffsetPacket0;
    } else {
        packet = g_fieldOffsetPacket1;
    }
    s16 oddField = *(s16*)&g_drawFieldParity;
    SetFieldDrawOffset((GsOffset*)packet, 0x800, 0x800, oddField);
    SyncDataCache(0);
    g_displayFrameCounter = g_displayFrameCounter + 1;
    SwapDoubleBuffer(g_displayRegisters, g_displayFrameCounter);
}
