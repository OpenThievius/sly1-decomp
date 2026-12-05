// SPDX-License-Identifier: CC0-1.0
// PAL: ResetGs is called with the PAL video mode where US passes NTSC.

void ResetDisplayBuffers(void)
{
    g_displayFlipBusy = 1;
    SendDisplayResetPacket();
    SignalDisplaySync();
    g_displayFlipBusy = 0;
    ResetGs(GS_RESET_FULL, 1, GS_VIDEO_MODE_PAL, 1);
    // Count fields again from the one the GS shows now, and show the cleared buffer
    u32 field = GS_SHOWN_FIELD();
    s32 frame = g_displayFrameCounter;
    g_fieldOffsetMode = DISPLAY_FIELD_MODE_OFF;
    g_displayFieldCountdown = 0;
    g_displayFieldParity = field;
    g_drawFieldParity = (field == 0);
    u8* packet;
    if (frame & 1) {
        packet = g_fieldOffsetPacket0;
    } else {
        packet = g_fieldOffsetPacket1;
    }
    s16 oddField = (s16)g_drawFieldParity;
    SetFieldDrawOffset((GsOffset*)packet, GS_DRAW_CENTRE, GS_DRAW_CENTRE, oddField);
    SyncDataCache(0);
    g_displayFrameCounter = g_displayFrameCounter + 1;
    SwapDoubleBuffer(g_displayRegisters, g_displayFrameCounter);
}
