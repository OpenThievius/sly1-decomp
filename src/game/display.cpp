// SPDX-License-Identifier: CC0-1.0
// The display: showing each frame in step with the television's fields, waiting for the vertical blank and for
// the GS to finish drawing, clearing the screen and fading it to black.
#include "common.h"
#include "system.h"
#include "packet_writer.h"
#include "shapes.h"
#include "functions/draw_requests.h"
#include "functions/system_calls.h"
#include "functions/text_format.h"
#include "functions/texture_upload.h"
#include "gs_display.h"
#include "gs_double_buffer.h"
#include "gs_registers.h"
#include "ee_registers.h"
#include "functions/game_progress.h"
#include "functions/packet_writer.h"
#include "functions/display.h"
#include "functions/dma.h"
#include "dma_mode.h"
#include "functions/graph.h"
#include "screen_to_gs.h"
#include "kernel_calls.h"

// The screen is cleared in sprites as wide as a page of the GS's texture cache, which it fills fastest.
#define SCREEN_CLEAR_STRIP_WIDTH 32
// An XYZ2 value: x and y in the GS's 12.4 fixed point, depth 0.
#define GS_XYZ2_POINT(x, y) ((u64)((x) << 4) | ((u64)((y) << 4) << 16))

// The GS's privileged registers.
#define GS_PRIV ((GsPrivRegs*)GS_REG_PMODE)

// The field the GS is showing now (CSR's FIELD bit, 1 odd).
#define GS_SHOWN_FIELD() ((*(u32*)GS_REG_CSR >> GS_CSR_FIELD_SHIFT) & 1)

// The television's video mode and how many fields it shows a second.
#ifdef VERSION_EU
#define DISPLAY_VIDEO_MODE GS_VIDEO_MODE_PAL
#define DISPLAY_FIELD_RATE 50.0f
#else
#define DISPLAY_VIDEO_MODE GS_VIDEO_MODE_NTSC
#define DISPLAY_FIELD_RATE 59.999996f
#endif

u8 g_blackClearPacket[SCREEN_CLEAR_PACKET_QWORDS * 16] __attribute__((aligned(16)));
u8 g_frameClearPacket[SCREEN_CLEAR_PACKET_QWORDS * 16] __attribute__((aligned(16)));
u8 g_depthClearPacket[SCREEN_CLEAR_PACKET_QWORDS * 16] __attribute__((aligned(16)));

// How many frames are still drawn for the even field, once the render thread is late.
s32 g_evenFieldCountdownStart = 15;
s32 g_evenFieldCountdown = 0;
DisplayDoubleBuffer g_displayDoubleBuffer __attribute__((aligned(16))) = { { { { 0 } } } };
s32 g_displayFrameCounter = 0;
s32 g_drawFieldParity = 0;
s32 g_displayFieldParity = 0;
s32 g_displayFieldMode = 0;

static s32 g_vblankSemaphore;
static s32 g_gsFinishSemaphore;
static s32 g_gsFinishWaiting;
static s32 g_vblankWaiting;
static s32 g_displayFlipBusy;
static s32 g_displayFlipPending;

// Shows the current frame in the field that is due. A frame drawn for the other field is blended with itself
// moved by a line, so that a late frame does not shake the picture.
void ApplyFieldDisplayOffset(void)
{
    s32 buffer = g_displayFrameCounter & 1;
    s32 field = g_displayFieldParity;
    GsPmode pmode = g_displayDoubleBuffer.display[buffer].regs.pmode;

    if (field != (s32)((GS_PRIV->csr >> GS_CSR_FIELD_SHIFT) & 1)) {
        GsDisplay display = g_displayDoubleBuffer.display[buffer].regs.display;
        GsDispFb frameBuffer = g_displayDoubleBuffer.display[buffer].regs.dispfb;
        display.dh--;
        if (field != 0) {
            display.dy++;
        } else {
            frameBuffer.dby++;
        }
        GS_PRIV->display1 = display;
        GS_PRIV->dispfb1 = frameBuffer;
        pmode.en1 = 1;
    }
    GS_PRIV->pmode = pmode;
}

// Interrupt handler for the start of the vertical blank: wakes WaitForVblank and does what the
// DisplayFieldMode asks.
s32 HandleVblankStart(s32 cause)
{
    if (g_vblankWaiting != 0) {
        g_vblankWaiting = 0;
        PostSemaphoreFromInterrupt(g_vblankSemaphore);
    }
    switch (g_displayFieldMode) {
    case DISPLAY_FIELD_MODE_REARM:
        if (g_displayFlipBusy == 0) {
            g_evenFieldCountdown = g_evenFieldCountdownStart;
            ApplyFieldDisplayOffset();
        }
        break;
    case DISPLAY_FIELD_MODE_CORRECT:
        if (g_displayFlipBusy == 0) {
            ApplyFieldDisplayOffset();
        }
        break;
    case DISPLAY_FIELD_MODE_FLIP_IN_VBLANK:
        g_displayFlipPending = 1;
        g_displayFrameCounter++;
        WriteDisplayRegisters(&g_displayDoubleBuffer.display[g_displayFrameCounter & 1].words);
        break;
    }
    SyncAndEnableInterrupts();
    return 0;
}

// Sleeps until the next vertical blank.
void WaitForVblank(void)
{
    g_vblankWaiting = 1;
    AwaitSemaphore(g_vblankSemaphore);
}

// Shows the frame just drawn and sets the other buffer up to be drawn for the field g_drawFieldParity.
static inline void FlipToNextDrawBuffer(void)
{
    DrawRegisterWrites* packet = (g_displayFrameCounter & 1) ? &g_displayDoubleBuffer.draw0.writes : &g_displayDoubleBuffer.draw1;
    SetFieldDrawOffset(packet, GS_DRAW_CENTER, GS_DRAW_CENTER, g_drawFieldParity);
    SyncCache(CACHE_WRITE_BACK_DATA);
    g_displayFrameCounter++;
    FlipDisplayDoubleBuffer(&g_displayDoubleBuffer, g_displayFrameCounter);
}

// Shows the frame just drawn at the next vertical blank. The next one is drawn for the field after the one on
// screen, or for the even field while the countdown runs.
void FlipDisplayFrame(void)
{
    g_displayFlipBusy = 1;
    WaitForVblank();
    g_displayFieldParity = g_drawFieldParity;
    g_displayFlipBusy = 0;
    if (g_evenFieldCountdown > 0) {
        g_drawFieldParity = 0;
        g_evenFieldCountdown--;
    } else {
        u32 field = GS_SHOWN_FIELD();
        g_drawFieldParity = field == 0;
    }
    FlipToNextDrawBuffer();
    if (g_displayFieldMode == DISPLAY_FIELD_MODE_REARM || g_displayFieldMode == DISPLAY_FIELD_MODE_CORRECT) {
        ApplyFieldDisplayOffset();
    }
    WaitGsPaths(0, 0);
}

// Finishes a flip that HandleVblankStart made: turns the GS's drawing to the buffer that is no longer shown.
// From here on the vertical blank only corrects the field.
void ApplyPendingDisplayFlip(void)
{
    if (g_displayFieldMode == DISPLAY_FIELD_MODE_FLIP_IN_VBLANK) {
        g_displayFieldMode = DISPLAY_FIELD_MODE_CORRECT;
    }
    if (g_displayFlipPending != 0) {
        u32 field = GS_SHOWN_FIELD();
        g_displayFlipPending = 0;
        g_drawFieldParity = (field == 0);
        DrawRegisterWrites* packet =
            (g_displayFrameCounter & 1) ? &g_displayDoubleBuffer.draw1 : &g_displayDoubleBuffer.draw0.writes;
        SetFieldDrawOffset(packet, GS_DRAW_CENTER, GS_DRAW_CENTER, g_drawFieldParity);
        SyncCache(CACHE_WRITE_BACK_DATA);
        SendDrawRegisterWrites((g_displayFrameCounter & 1) ? &g_displayDoubleBuffer.drawTag1 : &g_displayDoubleBuffer.drawTag0);
    }
}

// Clears the screen, resets the GS and starts counting its fields from the one it shows.
void ResetDisplayBuffers(void)
{
    g_displayFlipBusy = 1;
    ClearBothFrameBuffers();
    WaitForVblank();
    g_displayFlipBusy = 0;
    ResetGs(GS_RESET_FULL, 1, DISPLAY_VIDEO_MODE, 1);
    u32 field = GS_SHOWN_FIELD();
    g_displayFieldMode = DISPLAY_FIELD_MODE_OFF;
    g_evenFieldCountdown = 0;
    g_displayFieldParity = field;
    g_drawFieldParity = (field == 0);
    FlipToNextDrawBuffer();
}

// Interrupt handler for the GS: wakes SendGsPacketAndWait once the GS has finished drawing.
s32 HandleGsFinish(s32 cause)
{
    if (g_gsFinishWaiting != 0 && (*(volatile u64*)GS_REG_CSR & GS_CSR_FINISH)) {
        g_gsFinishWaiting = 0;
        PostSemaphoreFromInterrupt(g_gsFinishSemaphore);
    }
    SyncAndEnableInterrupts();
    return -1;
}

// Sends a DMA chain and sleeps until the GS has drawn it. The chain must end with a write to FINISH.
void SendGsPacketAndWait(DmaChannel* channel, void* chain)
{
    g_gsFinishWaiting = 1;
    *(volatile u64*)GS_REG_CSR |= GS_CSR_FINISH;
    s32 mask = GetGsInterruptMask();
    SwapGsInterruptMask(mask & ~GS_IMR_FINISH_MASK);
    SyncCache(CACHE_WRITE_BACK_DATA);
    StartDmaChain(channel, chain);
    AwaitSemaphore(g_gsFinishSemaphore);
}

// Builds in buffer a GIF packet of SCREEN_CLEAR_PACKET_QWORDS that fills the screen with a color, blended when
// its alpha is below 0x80, and clears the depth; with depthOnly it only clears the depth.
void BuildScreenClearPacket(u8* buffer, Rgba* color, s32 depthOnly)
{
    GifWriter packet;

    UsePacketBufferMemory(&packet, SCREEN_CLEAR_PACKET_QWORDS, buffer);
    BeginGifTag(&packet, (s8)color->a >= 0 ? GS_PRIM_SPRITE | GS_PRIM_BLEND : GS_PRIM_SPRITE, 1, GIF_REG_AD);
    AddGifRegisterWrite(&packet, GS_RGBAQ, (u64)color->r | ((u64)color->g << 8) | ((u64)color->b << 16) | ((u64)color->a << 24));
    AddGifRegisterWrite(&packet, GS_TEST_1,
                        depthOnly != 0 ? GS_TEST(1, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS)
                                       : GS_TEST(0, GS_ATEST_NEVER, 0, GS_AFAIL_DEPTH_ONLY, 0, 0, 1, GS_ZTEST_ALWAYS));
    for (s32 x = 0; x < GS_FIELD_WIDTH; x += SCREEN_CLEAR_STRIP_WIDTH) {
        AddGifRegisterWrite(&packet, GS_XYZ2,
                            GS_XYZ2_POINT(GS_DRAW_CENTER - GS_FIELD_WIDTH / 2 + x, GS_DRAW_CENTER - GS_FIELD_HEIGHT / 2));
        AddGifRegisterWrite(&packet, GS_XYZ2,
                            GS_XYZ2_POINT(GS_DRAW_CENTER - GS_FIELD_WIDTH / 2 + SCREEN_CLEAR_STRIP_WIDTH + x,
                                          GS_DRAW_CENTER + GS_FIELD_HEIGHT / 2));
    }
    AddGifRegisterWrite(&packet, GS_TEST_1, GS_TEST(0, GS_ATEST_NEVER, 0, 0, 0, 0, 1, GS_ZTEST_GREATER));
    EndGifPacket(&packet);
}

// Sets the display up when the game starts: two frame buffers of a field each and a depth buffer, all of 32
// bits a pixel, and the interrupts that keep time with them.
//
// GS memory, in pages of 8 KB: the frame buffers are at 0 and 70 (PAL: 0 and 80) and the depth buffer at 140 to
// 210 (PAL: 160 to 240). The level's images go from 240 to the end (texture_upload.cpp), and the masked images
// from 160 to 240, over the depth buffer.
void InitDisplay(void)
{
    Rgba black;
    Rgba color;

    ResetGs(GS_RESET_FULL, 1, DISPLAY_VIDEO_MODE, 1);
    FillDisplayDoubleBuffer(&g_displayDoubleBuffer, GS_PSMCT32, GS_FIELD_WIDTH, GS_FIELD_HEIGHT, GS_ZTEST_GREATER, GS_PSMZ32, 0);
    // Show circuit 2 alone, and half of each when ApplyFieldDisplayOffset turns circuit 1 on
    for (s32 i = 0; i < 2; i++) {
        GsPmode* pmode = &g_displayDoubleBuffer.display[i].regs.pmode;
        pmode->en1 = 0;
        pmode->alp = 0x80;
        pmode->mmod = 1;
    }
    black.r = 0;
    black.g = 0;
    black.b = 0;
    black.a = 0x80;
    color = black;
    BuildScreenClearPacket(g_frameClearPacket, &color, 0);
    color = black;
    BuildScreenClearPacket(g_blackClearPacket, &color, 0);
    color = black;
    BuildScreenClearPacket(g_depthClearPacket, &color, 1);
    g_vblankSemaphore = CreateLockSemaphore(0, 1);
    g_gsFinishSemaphore = CreateLockSemaphore(0, 1);
    AddInterruptHandler(INTC_CAUSE_VBLANK_START, (void (*)(void))HandleVblankStart, 0);
    EnableInterruptCause(INTC_CAUSE_VBLANK_START);
    AddInterruptHandler(INTC_CAUSE_GS, (void (*)(void))HandleGsFinish, 0);
    EnableInterruptCause(INTC_CAUSE_GS);
    InitPacketCopies();
    ResetDisplayBuffers();
}

// Draws a DMA chain into both frame buffers.
void SendPacketToBothBuffers(void* chain)
{
    SyncCache(CACHE_WRITE_BACK_DATA);
    for (s32 i = 0; i < 2; i++) {
        SendDrawRegisterWrites(((i + g_displayFrameCounter) & 1) ? &g_displayDoubleBuffer.drawTag0
                                                                 : &g_displayDoubleBuffer.drawTag1);
        StartDmaChain(g_gifChannel, chain);
    }
    WaitDmaChannel(g_gifChannel, DMA_WAIT_BLOCK, 0);
}

// Clears both frame buffers to black.
void ClearBothFrameBuffers(void)
{
    PacketWriter writer;
    Quad16 chain[2];

    UsePacketBufferMemory(&writer, 2, chain);
    AddDmaRefTag(&writer, SCREEN_CLEAR_PACKET_QWORDS, g_blackClearPacket);
    AddDmaEndTag(&writer);
    DetachPacketBuffer(&writer, NULL, NULL);
    SendPacketToBothBuffers(chain);
}

// Fades the screen to black in the given seconds, a step each field, and returns when it is done.
void FadeScreenToBlack(f32 seconds)
{
    GifWriter writer;
    Quad16 packet[64];
    s32 steps = (s32)(seconds * DISPLAY_FIELD_RATE);
    WaitForVblank();
    g_displayFieldMode = DISPLAY_FIELD_MODE_OFF;
    for (s32 i = 0; i < steps; i++) {
        f32 fraction = ((f32)i + 1.0f) / (f32)steps;
        s32 alpha = (s32)(fraction * (fraction * 255.0f));
        UsePacketBufferMemory(&writer, ARRAY_COUNT(packet), packet);
        BeginDmaTag(&writer);
        WriteColoredSpritePacket(0, 0, 0, alpha, 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, &writer);
        BeginGifTag(&writer, 0, 1, GIF_REG_AD);
        AddGifRegisterWrite(&writer, GS_FINISH, 0);
        EndGifPacket(&writer);
        AddDmaEndTag(&writer);
        DetachPacketBuffer(&writer, NULL, NULL);
        SendGsPacketAndWait(g_gifChannel, packet);
        FlipDisplayFrame();
    }
}
