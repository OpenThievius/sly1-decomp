// SPDX-License-Identifier: CC0-1.0
// PAL: ResetGs is called with the PAL video mode (US NTSC) and the double buffer is 256 lines (US 224).

void InitDisplay(void)
{
    Rgba4 black;
    Rgba4 color;

    ResetGs(GS_RESET_FULL, 1, GS_VIDEO_MODE_PAL, 1);
    u8* registers = (u8*)g_displayRegisters;
    SetUpDoubleBuffer((GsDBuff*)registers, 0, DISPLAY_WIDTH, PAL_DISPLAY_FIELD_HEIGHT, 3, 0x30, 0);
    // Both display buffers show circuit 2 only, with the fixed alpha 0x80 that applies when
    // ApplyFieldDisplayOffset turns circuit 1 on (PMODE's ALP is its second byte)
    u8* pmode = registers;
    s32 end = (s32)registers + sizeof(g_displayRegisters);
    do {
        *(s32*)pmode &= ~GS_PMODE_EN1;
        pmode[1] = 0x80;
        *(s32*)pmode |= GS_PMODE_MMOD;
        pmode += sizeof(DisplayRegs);
    } while ((s32)pmode < end);
    // Three black screen-clear packets, the last with its alpha test on
    black.r = 0;
    black.g = 0;
    black.b = 0;
    black.a = 0x80;
    color = black;
    FillScreenColor(g_screenClearPacketA, &color, 0);
    color = black;
    FillScreenColor(g_screenClearPacketC, &color, 0);
    color = black;
    FillScreenColor(g_screenClearPacketB, &color, 1);
    // The vertical blank and the GS's FINISH signal wake the waits of this file
    g_vblankSemaphore = CreateLockSemaphore(0, 1);
    g_gsFinishSemaphore = CreateLockSemaphore(0, 1);
    AddInterruptHandler(INTC_CAUSE_VBLANK_START, (void (*)(void))HandleVblankStart, 0);
    EnableInterruptCause(INTC_CAUSE_VBLANK_START);
    AddInterruptHandler(INTC_CAUSE_GS, (void (*)(void))HandleGsFinish, 0);
    EnableInterruptCause(INTC_CAUSE_GS);
    InitMeshQueue();
    ResetDisplayBuffers();
}
