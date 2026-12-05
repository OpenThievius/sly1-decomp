// SPDX-License-Identifier: CC0-1.0
// PAL: ResetGs is called with 3 (US 2) and SetUpDoubleBuffer with 0x100 (US 0xE0).

void InitDisplay(void)
{
    Rgba4 black;
    Rgba4 color;

    ResetGs(0, 1, 3, 1);
    u8* registers = g_displayRegisters;
    SetUpDoubleBuffer((GsDBuff*)registers, 0, 0x280, 0x100, 3, 0x30, 0);
    // Both display buffers show circuit 2 only, with the fixed alpha 0x80 that applies when
    // ApplyFieldDisplayOffset turns circuit 1 on
    u8* display = registers;
    s32 end = (s32)registers + 0x50;
    do {
        *(s32*)display &= -2;
        display[1] = 0x80;
        *(s32*)display |= 0x20;
        display += 0x28;
    } while ((s32)display < end);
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
    AddInterruptHandler(2, (void (*)(void))HandleVblankStart, 0);
    EnableInterruptCause(2);
    AddInterruptHandler(0, (void (*)(void))HandleGsFinish, 0);
    EnableInterruptCause(0);
    InitMeshQueue();
    ResetDisplayBuffers();
}
